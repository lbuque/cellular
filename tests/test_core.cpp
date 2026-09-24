#include "pages/cellular/cellular_model.hpp"
#include "services/cellular_protocol.hpp"
#include "services/serial_transport.hpp"

#include <atomic>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fcntl.h>
#include <functional>
#include <poll.h>
#include <string>
#include <thread>
#include <unistd.h>

using namespace std::chrono_literals;
namespace {
void complete(CellularModel& model)
{
    const auto end = std::chrono::steady_clock::now() + 3s;
    while (model.state().busy && std::chrono::steady_clock::now() < end) {
        model.poll();
        std::this_thread::sleep_for(1ms);
    }
    assert(!model.state().busy);
}
void execute(CellularModel& model, CellularCommand command, CellularFields fields = {})
{
    assert(model.execute(command, fields));
    assert(model.state().busy);
    assert(!model.execute(command, fields));
    complete(model);
    assert(model.state().error.empty());
}

void test_demo_and_validation()
{
    CellularModel model(CellularConfig{true, "demo", 100});
    assert(model.state().demo && model.state().rsrp_history.size() == 1);
    execute(model, CellularCommand::Refresh);
    assert(model.state().registered && model.state().sim_ready);
    const auto samples = model.state().rsrp_history.size();
    execute(model, CellularCommand::StartGnss);
    assert(model.state().gnss_fix && !model.state().sky.empty());
    assert(model.state().rsrp_history.size() == samples);
    execute(model, CellularCommand::StopGnss);
    assert(!model.state().gnss_fix && !model.state().gnss_running);
    execute(model, CellularCommand::CheckSignal);
    assert(model.state().rsrp_history.size() == samples + 1);
    assert(model.state().rsrp_dbm == model.state().rsrp_history.back());
    for (int i = 0; i < 65; ++i) execute(model, CellularCommand::CheckSignal);
    assert(model.state().rsrp_history.size() == 60);
    CellularFields fields;
    fields.apn = "iot.test";
    execute(model, CellularCommand::SetApn, fields);
    assert(model.state().apn == "iot.test");
    execute(model, CellularCommand::DeactivateData);
    assert(!model.state().pdp_active);
    execute(model, CellularCommand::ActivateData);
    assert(model.state().pdp_active);
    execute(model, CellularCommand::Ping);
    assert(!model.state().ping_result.empty());
    fields.apn = "bad\"\r\nAT+CFUN=0";
    assert(!model.execute(CellularCommand::SetApn, fields));
    fields.ping_host = "example.com\r\nAT";
    assert(!CellularModel::validate(CellularCommand::Ping, fields).empty());
}

const std::string monitor_response =
    "%XMONITOR: 1,\"Test, Mobile\",\"Test\",\"310260\",\"0901\",7,20,\"020B0780\",276,6350,57,13,\"00000000\"\r\n";

void test_protocol()
{
    CellularState state;
    assert(!state.rsrp_dbm && !state.rsrq_db && !state.physical_cell_id && state.mcc == "—");
    cellular_protocol::parse(state, "+CEREG: 5,1,\"ABCD\",\"1234\",7\r\n", "AT+CEREG?");
    assert(state.registered && state.tracking_area_code == "0xABCD" && state.cell_id == "0x1234");
    // A URC interleaved with a query still begins with <stat>, even for an all-numeric TAC.
    cellular_protocol::parse(state, "+CEREG: 5,\"0001\",\"1234\",9\r\n", "AT+CEREG?");
    assert(state.registered && state.registration == "Registered · roaming" && state.technology == "NB-IoT");
    cellular_protocol::parse(state, "+CESQ: 99,99,255,255,25,57\r\n");
    assert(state.rsrp_dbm == -84 && state.rsrq_db == -7.5 && state.signal_bars == 4);
    cellular_protocol::parse(state, monitor_response);
    assert(state.operator_name == "Test, Mobile" && state.technology == "LTE-M");
    assert(state.mcc == "310" && state.mnc == "260" && state.tracking_area_code == "0x0901");
    assert(state.cell_id == "0x020B0780" && state.physical_cell_id == 276 && state.earfcn == 6350 &&
           state.lte_band == 20);
    assert(state.rsrp_dbm == -84 && state.rsrq_db == -7.5);
    cellular_protocol::parse(state, "+COPS: 0,2,\"00101\",9\r\n");
    assert(state.mcc == "001" && state.mnc == "01");
    cellular_protocol::parse(state, "+CESQ: 99,99,255,255,255,255\r\n");
    assert(!state.rsrp_dbm && !state.rsrq_db && state.signal_bars == 0);
    cellular_protocol::parse(state, "+CESQ: 99,99,255,255,-1,-2\r\n");
    assert(state.rsrp_dbm == -142 && state.rsrq_db == -20.0);
    cellular_protocol::parse(
        state, "%XMONITOR: 1,\"\",\"\",\"invalid\",\"FFFF\",0,0,\"FFFFFFFF\",65535,4294967295,255,127\r\n");
    assert(!state.rsrp_dbm && !state.physical_cell_id && !state.earfcn && !state.lte_band);
    assert(state.cell_id == "—" && state.tracking_area_code == "—" && state.mcc == "—");
    cellular_protocol::parse(state, "%XMONITOR: 0\r\n");
    assert(!state.registered && !state.rsrq_db && state.technology == "—");
    cellular_protocol::parse(state, "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*00\r\n");
    assert(!state.gnss_fix);
    cellular_protocol::parse(state,
                             "#XGNSSNMEA: $GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47\r\n");
    assert(state.gnss_fix && std::abs(state.latitude - 48.1173) < 0.00001);
    assert(std::abs(state.longitude - 11.5166667) < 0.00001 && state.satellites == 8);
    cellular_protocol::StreamParser parser;
    const std::string bytes = "#XGNSSPOS: 22.5431,114.0579,18.6,2,0,0,\"2026-09-22T09:41:00\"\r\n" + monitor_response;
    for (const auto ch : bytes) parser.feed(state, std::string(1, ch));
    assert(std::abs(state.latitude - 22.5431) < 0.00001 && state.utc == "2026-09-22T09:41:00");
    assert(state.rsrp_dbm == -84 && state.lte_band == 20);
}

class FakeModem {
public:
    std::string path;
    std::function<void(const std::string&)> handler;
    FakeModem()
    {
        master_ = posix_openpt(O_RDWR | O_NOCTTY | O_NONBLOCK);
        assert(master_ >= 0);
        assert(grantpt(master_) == 0 && unlockpt(master_) == 0);
        path   = ptsname(master_);
        slave_ = ::open(path.c_str(), O_RDWR | O_NOCTTY);
        assert(slave_ >= 0);
    }
    ~FakeModem()
    {
        stop_ = true;
        if (thread_.joinable()) thread_.join();
        ::close(master_);
        ::close(slave_);
    }
    void start()
    {
        thread_ = std::thread([this] {
            std::string buffer;
            while (!stop_) {
                pollfd item{master_, POLLIN, 0};
                if (::poll(&item, 1, 20) <= 0) continue;
                char bytes[1024];
                const auto count = ::read(master_, bytes, sizeof(bytes));
                if (count <= 0) continue;
                buffer.append(bytes, static_cast<std::size_t>(count));
                std::size_t newline;
                while ((newline = buffer.find('\n')) != std::string::npos) {
                    auto command = buffer.substr(0, newline);
                    buffer.erase(0, newline + 1);
                    if (!command.empty() && command.back() == '\r') command.pop_back();
                    if (handler) handler(command);
                }
            }
        });
    }
    void send(const std::string& bytes)
    {
        std::size_t sent = 0;
        while (sent < bytes.size()) {
            const auto count = ::write(master_, bytes.data() + sent, bytes.size() - sent);
            if (count > 0)
                sent += static_cast<std::size_t>(count);
            else
                std::this_thread::sleep_for(1ms);
        }
    }

private:
    int master_ = -1;
    int slave_  = -1;
    std::atomic<bool> stop_{false};
    std::thread thread_;
};

void test_real_uart()
{
    FakeModem modem;
    std::atomic<bool> monitor_available{true};
    std::atomic<bool> signal_available{true};
    std::atomic<bool> answer_commands{true};
    std::atomic<int> writes{0};
    modem.handler = [&](const std::string& command) {
        if (!answer_commands) return;
        if (command.find('=') != std::string::npos) ++writes;
        std::string response;
        if (command == "AT+CGSN")
            response = "359762081234567\r\n";
        else if (command == "AT+CGMR")
            response = "SLM 2.9.0\r\n";
        else if (command == "AT+CPIN?")
            response = "+CPIN: READY\r\n";
        else if (command == "AT%XICCID")
            response = "%XICCID: 89860012345678901234\r\n";
        else if (command == "AT+CIMI")
            response = "460001234567890\r\n";
        else if (command == "AT+CEREG?")
            response = "+CEREG: 5,1,\"0901\",\"020B0780\",7\r\n";
        else if (command == "AT+CESQ")
            response = signal_available ? "+CESQ: 99,99,255,255,25,57\r\n" : "+CESQ: 99,99,255,255,255,255\r\n";
        else if (command == "AT%XMONITOR") {
            if (!monitor_available) {
                modem.send("\r\nERROR\r\n");
                return;
            }
            modem.send(monitor_response.substr(0, 28));
            std::this_thread::sleep_for(5ms);
            response = monitor_response.substr(28);
        } else if (command == "AT+COPS?")
            response = "+COPS: 0,0,\"Test Mobile\",7\r\n";
        else if (command == "AT+CGATT?")
            response = "+CGATT: 1\r\n";
        else if (command == "AT+CGACT?")
            response = "+CGACT: 0,1\r\n";
        else if (command == "AT+CGPADDR")
            response = "+CGPADDR: 0,\"10.0.0.2\"\r\n";
        else if (command == "AT+CGDCONT?")
            response = "+CGDCONT: 0,\"IP\",\"test.apn\"\r\n";
        modem.send(response + "\r\nOK\r\n");
    };
    modem.start();
    CellularModel model(CellularConfig{false, modem.path, 100});
    execute(model, CellularCommand::Refresh);
    assert(!model.state().demo && model.state().connected && model.state().registered);
    assert(model.state().operator_name == "Test, Mobile");
    assert(model.state().imei == "359762081234567" && model.state().apn == "test.apn");
    assert(model.state().rsrp_dbm == -84 && model.state().rsrq_db == -7.5 && model.state().physical_cell_id == 276);
    const int initial_writes = writes;
    execute(model, CellularCommand::CheckSignal);
    assert(writes == initial_writes);  // Periodic monitoring never writes radio configuration.
    assert(model.state().rsrp_history.size() == 2);
    monitor_available = false;
    execute(model, CellularCommand::CheckSignal);
    assert(model.state().rsrp_dbm == -84 && !model.state().physical_cell_id && !model.state().lte_band);
    assert(model.state().rsrp_history.size() == 3 && model.state().error.empty());
    signal_available = false;
    execute(model, CellularCommand::CheckSignal);
    assert(!model.state().rsrp_dbm && !model.state().rsrq_db && model.state().rsrp_history.size() == 3);
    assert(model.execute(CellularCommand::ClearLog));
    std::this_thread::sleep_for(120ms);
    modem.send("#XGNSSPOS: 22.5431,114.0579,18.6,2,0,0,\"2026-09-22T09:41:00\"\r\n");
    const auto end = std::chrono::steady_clock::now() + 1s;
    while (!model.state().gnss_fix && std::chrono::steady_clock::now() < end) {
        model.poll();
        std::this_thread::sleep_for(2ms);
    }
    assert(model.state().gnss_fix && model.state().log.find("AT+CGSN") == std::string::npos);
    answer_commands = false;
    assert(model.execute(CellularCommand::CheckSignal));
    complete(model);
    assert(!model.state().connected && !model.state().registered && !model.state().gnss_fix);
    assert(!model.state().rsrp_dbm && !model.state().rsrq_db && !model.state().physical_cell_id);
}
void test_missing_uart_and_cancellation()
{
    CellularModel missing(CellularConfig{false, "/tmp/lilygo-cellular-no-such-uart", 50});
    assert(missing.execute(CellularCommand::Refresh));
    complete(missing);
    assert(!missing.state().connected && !missing.state().error.empty() && !missing.state().demo);
    FakeModem modem;
    std::atomic<bool> received{false};
    modem.handler = [&](const std::string&) { received = true; };
    modem.start();
    const auto start = std::chrono::steady_clock::now();
    {
        CellularModel waiting(CellularConfig{false, modem.path, 10000});
        assert(waiting.execute(CellularCommand::Refresh));
        for (int i = 0; i < 500 && !received; ++i) std::this_thread::sleep_for(1ms);
        assert(received);
    }
    assert(std::chrono::steady_clock::now() - start < 1s);
}
}  // namespace
int main()
{
    test_demo_and_validation();
    test_protocol();
    test_real_uart();
    test_missing_uart_and_cancellation();
    return 0;
}
