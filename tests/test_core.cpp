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
void test_environment_config()
{
    unsetenv("CELLULAR_PORT");
    unsetenv("CELLULAR_DEMO");
    const auto defaults = CellularConfig::from_environment();
    assert(defaults.port == LILYGO_UI_DEFAULT_MODEM_PATH);
#if defined(__linux__)
    assert(defaults.demo == static_cast<bool>(LILYGO_CELLULAR_TEST_SIMULATOR));
#else
    assert(defaults.demo);
#endif
    setenv("CELLULAR_PORT", "/dev/cellular-test-port", 1);
    const auto custom = CellularConfig::from_environment();
    assert(custom.port == "/dev/cellular-test-port" && !custom.demo);
    setenv("CELLULAR_DEMO", "1", 1);
    assert(CellularConfig::from_environment().demo);
    setenv("CELLULAR_DEMO", "0", 1);
    assert(!CellularConfig::from_environment().demo);
    unsetenv("CELLULAR_PORT");
    unsetenv("CELLULAR_DEMO");
}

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

void test_demo_at_log()
{
    CellularModel model(CellularConfig{true, "demo", 100});
    std::uint64_t last_id = 0;
    CellularFields fields;
    fields.apn = "log.example";
    for (const auto command : {CellularCommand::Refresh, CellularCommand::CheckSim, CellularCommand::CheckNetwork,
                               CellularCommand::CheckSignal, CellularCommand::ActivateData,
                               CellularCommand::DeactivateData, CellularCommand::SetApn, CellularCommand::Ping,
                               CellularCommand::StartGnss, CellularCommand::RefreshGnss, CellularCommand::StopGnss}) {
        execute(model, command, fields);
        assert(!model.state().at_log.empty() && model.state().at_log.back().id > last_id);
        last_id = model.state().at_log.back().id;
        for (const auto& entry : model.state().at_log) {
            assert(entry.command.rfind("AT", 0) == 0);
            assert(entry.timestamp.size() == 8 && entry.timestamp[2] == ':' && entry.timestamp[5] == ':');
            assert(entry.response.find("OK") != std::string::npos && entry.error.empty());
        }
    }
    for (int i = 0; i < 70; ++i) execute(model, CellularCommand::CheckSignal);
    assert(model.state().at_log.size() == 200);
    for (std::size_t i = 1; i < model.state().at_log.size(); ++i)
        assert(model.state().at_log[i].id == model.state().at_log[i - 1].id + 1);
    last_id = model.state().at_log.back().id;
    assert(model.execute(CellularCommand::ClearLog));
    assert(model.state().at_log.empty() && model.state().log.empty());
    execute(model, CellularCommand::Ping, fields);
    assert(model.state().at_log.size() == 1 && model.state().at_log.front().id > last_id);
    assert(model.state().at_log.front().command == "AT#XPING=\"223.5.5.5\",32,5000,3,1000");
    assert(model.state().at_log.front().response.find("average") != std::string::npos);
    assert(model.state().log.find("AT+CGSN") == std::string::npos);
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

void test_gnss_status()
{
    CellularState state;
    state.gnss_running = state.gnss_fix = true;
    cellular_protocol::parse(state, "#XGNSS: 1,0\r\n");
    assert(!state.gnss_running && !state.gnss_fix);
    state.gnss_running = state.gnss_fix = true;
    cellular_protocol::parse(state, "#XGNSS: 0,0\r\n");
    assert(!state.gnss_running && !state.gnss_fix);
    cellular_protocol::parse(state, "#XGNSS: 1,1\r\n");
    assert(state.gnss_running);
    cellular_protocol::parse(state, "#XGNSSPOS: 22.5431,114.0579\r\n#XGNSS: 1,2\r\n");
    assert(state.gnss_running && state.gnss_fix);
    cellular_protocol::parse(state, "#XGNSS: 1,4\r\n");
    assert(!state.gnss_running && state.gnss_fix);
    assert(std::abs(state.latitude - 22.5431) < 0.00001);
    cellular_protocol::parse(state, "#XGNSS: 1,3\r\n");
    assert(!state.gnss_running && !state.gnss_fix);
    // Old position reports and malformed/other-service reports are not states.
    cellular_protocol::parse(state, "#XGNSS: 22.5431,114.0579,18.6\r\n#XGNSS: 1,2,3,4\r\n"
                                    "#XGNSS: 2,1\r\n#XGNSS: 1,9\r\n#XGNSS: 1,invalid\r\n");
    assert(!state.gnss_running);
    cellular_protocol::parse(state, "#XGNSS: 1\r\n");
    assert(state.gnss_running);
    cellular_protocol::parse(state, "#XGNSS: 0\r\n");
    assert(!state.gnss_running);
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

void test_at_log_uart()
{
    FakeModem modem;
    std::atomic<bool> reject_monitor{false}, timeout_signal{false}, large_monitor{false};
    const std::string ping_packets = "#XPING: 3 packets transmitted, 3 received\r\n";
    const std::string ping_times = "#XPING: min/average/max = 42/58/76 ms\r\n";
    const std::string long_response = std::string(24000, 'x') + "\r\n" + monitor_response + "\r\nOK\r\n";
    modem.handler = [&](const std::string& command) {
        if (command.rfind("AT#XPING=", 0) == 0) {
            modem.send("\r\nOK\r\n");
            std::this_thread::sleep_for(20ms);
            modem.send(ping_packets);
            std::this_thread::sleep_for(20ms);
            modem.send(ping_times);
        } else if (command == "AT+CEREG?") {
            modem.send("+CEREG: 5,1\r\n");
            if (!timeout_signal) modem.send("\r\nOK\r\n");
        } else if (command == "AT+CESQ") {
            modem.send("+CESQ: 99,99,255,255,25,57\r\n\r\nOK\r\n");
        } else if (command == "AT%XMONITOR") {
            if (reject_monitor) modem.send("\r\n+CME ERROR: 4\r\n");
            else modem.send(large_monitor ? long_response : monitor_response + "\r\nOK\r\n");
        } else {
            modem.send("\r\nOK\r\n");
        }
    };
    modem.start();
    CellularModel model(CellularConfig{false, modem.path, 200});
    execute(model, CellularCommand::CheckSignal);
    assert(model.state().at_log.size() == 4);
    assert(model.state().at_log[0].command == "AT" && model.state().at_log[0].response == "\r\nOK\r\n");
    assert(model.state().at_log[1].command == "AT+CEREG?");
    assert(model.state().at_log[1].response == "+CEREG: 5,1\r\n\r\nOK\r\n");
    assert(model.state().at_log[2].command == "AT+CESQ");
    assert(model.state().at_log[2].response.find("+CEREG") == std::string::npos);
    execute(model, CellularCommand::Ping);
    const auto ping = model.state().at_log.back();
    assert(ping.command == "AT#XPING=\"223.5.5.5\",32,5000,3,1000");
    assert(ping.response == "\r\nOK\r\n" + ping_packets + ping_times && ping.error.empty());

    const std::string idle = "#XGNSSPOS: 22.5431,114.0579,18.6,2,0,0,\"idle-report\"\r\n";
    modem.send(idle);
    const auto end = std::chrono::steady_clock::now() + 1s;
    while (model.state().log.find("idle-report") == std::string::npos && std::chrono::steady_clock::now() < end) {
        model.poll();
        std::this_thread::sleep_for(2ms);
    }
    assert(model.state().log.find("idle-report") != std::string::npos);
    assert(model.state().at_log.back().response == ping.response); // Idle reports have no initiating command.
    assert(model.state().at_log.size() == 5);

    reject_monitor = true;
    execute(model, CellularCommand::CheckSignal); // Optional diagnostic failure is still retained in the log.
    assert(model.state().error.empty());
    assert(model.state().at_log.back().command == "AT%XMONITOR");
    assert(model.state().at_log.back().response == "\r\n+CME ERROR: 4\r\n");
    assert(model.state().at_log.back().error == "Modem rejected the command");
    const auto last_id = model.state().at_log.back().id;
    modem.send(idle);
    std::this_thread::sleep_for(160ms); // Leave an idle publication pending before the clear.
    assert(model.execute(CellularCommand::ClearLog));
    model.poll();
    assert(model.state().at_log.empty() && model.state().log.empty());
    std::this_thread::sleep_for(120ms);
    model.poll();
    assert(model.state().at_log.empty() && model.state().log.empty());

    reject_monitor = false;
    large_monitor = true;
    for (int i = 0; i < 8; ++i) execute(model, CellularCommand::CheckSignal);
    assert(model.state().at_log.front().id > last_id + 1);
    std::size_t bytes = 0;
    for (const auto& entry : model.state().at_log) {
        bytes += entry.timestamp.size() + entry.command.size() + entry.response.size() + entry.error.size();
        if (entry.command == "AT%XMONITOR") assert(entry.response == long_response);
    }
    assert(bytes <= 128 * 1024);
    assert(model.state().at_log.back().response == long_response);

    timeout_signal = true;
    assert(model.execute(CellularCommand::CheckSignal));
    complete(model);
    assert(!model.state().connected && !model.state().error.empty());
    assert(model.state().at_log.back().command == "AT+CEREG?");
    assert(model.state().at_log.back().response == "+CEREG: 5,1\r\n");
    assert(model.state().at_log.back().error == "Modem response timed out");
}

void test_gnss_uart(const std::string& system_mode, int functionality, bool success, bool fallback = false,
                    int initial_status = 0)
{
    FakeModem modem;
    std::atomic<int> mode_writes{0}, lte_activations{0}, gnss_activations{0}, nmea_enables{0}, start_attempts{0}, stops{0};
    std::atomic<bool> started{false};
    modem.handler = [&](const std::string& command) {
        std::string response;
        if (command == "AT%XSYSTEMMODE?")
            response = "%XSYSTEMMODE: " + system_mode + "\r\n";
        else if (command == "AT+CFUN?")
            response = "+CFUN: " + std::to_string(functionality) + "\r\n";
        else if (command.rfind("AT%XSYSTEMMODE=", 0) == 0) {
            ++mode_writes;
            // The real CM0 rejects system-mode writes while LTE is active.
            if (functionality == 1) {
                modem.send("\r\n+CME ERROR: 518\r\n");
                return;
            }
            assert(command == "AT%XSYSTEMMODE=0,1,1,2");
        } else if (command == "AT+CFUN=1")
            ++lte_activations;
        else if (command == "AT+CFUN=31")
            ++gnss_activations;
        else if (command == "AT#XNMEA=1")
            ++nmea_enables;
        else if (command == "AT#XGNSS?")
            response = "#XGNSS: 1," + std::to_string(started ? 2 : initial_status) + "\r\n";
        else if (command == "AT#XNMEA?")
            response = "#XNMEA: 1\r\n";
        else if (command == "AT#XGNSS=0") {
            ++stops;
            response = "#XGNSS: 1,0\r\n";
        } else if (command == "AT#XGNSS=1,0,1" || command == "AT#XGNSS=1,0,0,0") {
            ++start_attempts;
            assert(nmea_enables == 1 && gnss_activations == 1);
            assert(stops == (initial_status == 3 || initial_status == 4 ? 1 : 0));
            if (fallback && command == "AT#XGNSS=1,0,1") {
                modem.send("\r\nERROR\r\n");
                return;
            }
            started = true;
            response = "#XGNSS: 1,2\r\n";
        }
        modem.send(response + "\r\nOK\r\n");
    };
    modem.start();
    CellularModel model(CellularConfig{false, modem.path, 100});
    execute(model, CellularCommand::RefreshGnss);
    assert(!model.state().gnss_running && !model.state().gnss_fix);
    assert(model.execute(CellularCommand::StartGnss));
    complete(model);
    assert(lte_activations == 0);
    if (!success) {
        assert(!model.state().error.empty());
        assert(!model.state().gnss_running && !model.state().gnss_fix);
        assert(mode_writes == 0 && gnss_activations == 0 && nmea_enables == 0 && start_attempts == 0);
        return;
    }
    assert(model.state().error.empty() && model.state().gnss_running);
    assert(mode_writes == (functionality == 4 ? 1 : 0));
    assert(start_attempts == (fallback ? 2 : 1));
    // Coordinates arrive asynchronously after the Start action has completed.
    modem.send("#XGNSSNMEA: $GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47\r\n");
    const auto end = std::chrono::steady_clock::now() + 1s;
    while (!model.state().gnss_fix && std::chrono::steady_clock::now() < end) {
        model.poll();
        std::this_thread::sleep_for(2ms);
    }
    assert(model.state().gnss_fix && model.state().satellites == 8);
    assert(std::abs(model.state().latitude - 48.1173) < 0.00001);
    assert(std::abs(model.state().longitude - 11.5166667) < 0.00001);
    execute(model, CellularCommand::RefreshGnss);
    assert(model.state().gnss_running && model.state().gnss_fix);
    // A second button click reuses the running session and keeps its valid fix.
    // This scenario has no XSYSTEMMODE change, matching the connected CM0.
    if (system_mode == "1,1,1,0") {
        execute(model, CellularCommand::StartGnss);
        assert(model.state().gnss_running && model.state().gnss_fix);
        assert(nmea_enables == 2 && start_attempts == (fallback ? 2 : 1));
    }
}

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

void test_gnss_stop_tail()
{
    FakeModem modem;
    std::atomic<bool> running{false};
    const std::string fix = "#XGNSSPOS: 22.5431,114.0579,18.6,2,0,0,\"2026-10-16T09:41:00\"\r\n"
                            "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47\r\n"
                            "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6A\r\n";
    modem.handler = [&](const std::string& command) {
        std::string response;
        if (command == "AT%XSYSTEMMODE?")
            response = "%XSYSTEMMODE: 1,1,1,0\r\n";
        else if (command == "AT#XGNSS?")
            response = std::string("#XGNSS: 1,") + (running ? "2\r\n" : "0\r\n") + fix;
        else if (command == "AT#XGNSS=1,0,1") {
            running = true;
            response = "#XGNSS: 1,2\r\n" + fix;
        } else if (command == "AT#XGNSS=0") {
            running = false;
            response = "#XGNSS: 1,0\r\n" + fix;
        } else
            response = fix;  // Tail frames can interleave with unrelated AT replies too.
        modem.send(response + "\r\nOK\r\n");
    };
    modem.start();
    CellularModel model(CellularConfig{false, modem.path, 100});
    execute(model, CellularCommand::StartGnss);
    assert(model.state().gnss_running && model.state().gnss_fix);
    execute(model, CellularCommand::StopGnss);
    assert(!model.state().gnss_running && !model.state().gnss_fix);
    // Deliver the real-device ordering after the Stop action has completed.
    const std::string late = "#XGNSS: 1,0\r\n" + fix + "#XGNSSPOS: 22.5431,114.0579,18.6,2,0,0,\"late-idle\"\r\n";
    modem.send(late);
    const auto end = std::chrono::steady_clock::now() + 1s;
    while (model.state().log.find("late-idle") == std::string::npos && std::chrono::steady_clock::now() < end) {
        model.poll();
        std::this_thread::sleep_for(2ms);
    }
    assert(model.state().log.find("late-idle") != std::string::npos);
    assert(!model.state().gnss_running && !model.state().gnss_fix);
    execute(model, CellularCommand::CheckSignal);
    assert(!model.state().gnss_running && !model.state().gnss_fix);
    execute(model, CellularCommand::RefreshGnss);
    assert(!model.state().gnss_running && !model.state().gnss_fix);
    // A successful Start response may contain the only fix; retain that frame.
    execute(model, CellularCommand::StartGnss);
    assert(model.state().gnss_running && model.state().gnss_fix);
    execute(model, CellularCommand::StopGnss);
    running = true;  // A different client starts the modem's GNSS session.
    execute(model, CellularCommand::RefreshGnss);
    assert(model.state().gnss_running && model.state().gnss_fix);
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
    test_environment_config();
    test_demo_and_validation();
    test_demo_at_log();
    test_protocol();
    test_gnss_status();
    test_at_log_uart();
    test_gnss_uart("1,1,1,0", 1, true);
    test_gnss_uart("1,1,1,0", 1, true, true);
    test_gnss_uart("1,1,1,0", 1, true, false, 3);
    test_gnss_uart("1,1,1,0", 1, true, false, 4);
    test_gnss_uart("0,1,0,2", 4, true);
    test_gnss_uart("1,1,0,0", 1, false);
    test_real_uart();
    test_gnss_stop_tail();
    test_missing_uart_and_cancellation();
    return 0;
}
