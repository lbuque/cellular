#include "pages/cellular/cellular_model.hpp"
#include "services/cellular_protocol.hpp"
#include "services/serial_transport.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cctype>
#include <functional>
#include <cstdlib>
#include <mutex>
#include <optional>
#include <thread>

using namespace std::chrono_literals;
namespace {
void append_log(CellularState& state, const std::string& text)
{
    state.log += text + (text.empty() || text.back() != '\n' ? "\n" : "");
    if (state.log.size() > 12000) state.log.erase(0, state.log.size() - 12000);
}
void demo_network(CellularState& s)
{
    s.connected          = true;
    s.sim_ready          = true;
    s.registered         = true;
    s.packet_attached    = true;
    s.pdp_active         = true;
    s.operator_name      = "LILYGO Mobile";
    s.signal_dbm         = -83;
    s.signal_bars        = 4;
    s.rsrp_dbm           = -83;
    s.rsrq_db            = -9.5;
    s.physical_cell_id   = 276;
    s.earfcn             = 6350;
    s.lte_band           = 20;
    s.mcc                = "460";
    s.mnc                = "00";
    s.tracking_area_code = "0x0901";
    s.cell_id            = "0x020B0780";
    s.technology         = "LTE-M";
    s.imei               = "359762081234567";
    s.firmware           = "nRF9151 · SLM demo";
    s.iccid              = "89860012345678901234";
    s.imsi               = "460001234567890";
    s.registration       = "Registered · home";
    s.ip                 = "10.42.0.18";
    s.apn                = "iot.example";
}
}  // namespace

CellularConfig CellularConfig::from_environment()
{
    CellularConfig config;
#if !defined(__linux__) || !defined(__aarch64__)
    config.demo = true;
#endif
    if (const char* port = std::getenv("CELLULAR_PORT"); port && *port) {
        config.port = port;
        config.demo = false;
    }
    if (const char* demo = std::getenv("CELLULAR_DEMO")) config.demo = std::string(demo) == "1";
    return config;
}

struct CellularModel::Impl {
    struct Job {
        CellularCommand command;
        CellularFields fields;
    };
    CellularConfig config;
    CellularState state;
    CellularState worker_state;
    std::atomic<bool> stopped{false};
    std::atomic<bool> clear_log_requested{false};
    std::mutex mutex;
    std::condition_variable ready;
    std::optional<Job> job;
    std::optional<CellularState> result;
    std::thread worker;
    SerialTransport transport;
    cellular_protocol::StreamParser parser;
    std::size_t demo_sample_index = 0;

    explicit Impl(CellularConfig cfg) : config(std::move(cfg)), transport(stopped)
    {
        state.demo = config.demo;
        state.port = config.port;
        if (config.demo) {
            demo_network(state);
            state.rsrp_history = {*state.rsrp_dbm};
            state.status       = "Demo · ready to explore";
            append_log(state, "Demo mode — simulated nRF9151 responses. No data is transmitted.");
        } else {
            state.status = "Ready to connect";
            append_log(state, "nRF9151 UART · " + config.port + " · 115200 8N1");
        }
        worker_state = state;
        worker       = std::thread([this] { run(); });
    }
    ~Impl()
    {
        stopped = true;
        ready.notify_all();
        if (worker.joinable()) worker.join();
    }
    void publish()
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (clear_log_requested.exchange(false)) worker_state.log.clear();
        if (!job) result = worker_state;
    }
    void mark_disconnected()
    {
        worker_state.connected = worker_state.registered = worker_state.packet_attached = worker_state.pdp_active =
            false;
        worker_state.gnss_running = worker_state.gnss_fix = false;
        cellular_protocol::clear_cell_measurements(worker_state);
        worker_state.registration = "Disconnected";
        worker_state.ip           = "—";
        parser                    = cellular_protocol::StreamParser{};
    }
    bool send(const std::string& cmd)
    {
        std::string response, error;
        append_log(worker_state, "> " + cmd);
        const bool network_command = cmd == "AT+CFUN=1";
        const int timeout = network_command ? std::max(config.command_timeout_ms, 12000) : config.command_timeout_ms;
        const bool ok     = transport.exchange(cmd, response, timeout, error);
        append_log(worker_state, response);
        parser.feed(worker_state, response, cmd);
        if (!ok) {
            worker_state.error = error;
            if (!transport.is_open()) mark_disconnected();
        }
        return ok;
    }
    bool sequence(std::initializer_list<const char*> commands)
    {
        for (const auto* cmd : commands)
            if (!send(cmd)) return false;
        return true;
    }
    std::string receive(int timeout_ms, const std::function<bool()>& done, int quiet_ms = 0)
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
        std::string all, error;
        auto last_data = std::chrono::steady_clock::now();
        while (!stopped && std::chrono::steady_clock::now() < deadline) {
            const auto bytes = transport.read_available(50, error);
            if (!error.empty()) {
                worker_state.error = error;
                mark_disconnected();
                break;
            }
            all += bytes;
            if (all.size() > 32768) {
                worker_state.error = "Modem response exceeds 32 KiB";
                break;
            }
            if (!bytes.empty()) {
                last_data = std::chrono::steady_clock::now();
                parser.feed(worker_state, bytes);
                append_log(worker_state, bytes);
            }
            if (done() && std::chrono::steady_clock::now() - last_data >= std::chrono::milliseconds(quiet_ms)) break;
        }
        return all;
    }
    bool read_monitor()
    {
        if (send("AT%XMONITOR")) return true;
        // An older modem may reject this optional diagnostic. The basic CEREG/CESQ
        // measurements remain useful; a lost UART is still a real failure.
        if (!transport.is_open()) return false;
        append_log(worker_state, "XMONITOR unavailable; showing basic network measurements.");
        worker_state.error.clear();
        return true;
    }
    void record_signal()
    {
        if (!worker_state.rsrp_dbm) return;
        worker_state.rsrp_history.push_back(*worker_state.rsrp_dbm);
        if (worker_state.rsrp_history.size() > 60) worker_state.rsrp_history.erase(worker_state.rsrp_history.begin());
    }
    bool real_action(CellularCommand cmd, const CellularFields& fields)
    {
        std::string error;
        if (!transport.open(config.port, error)) {
            mark_disconnected();
            worker_state.error = error;
            return false;
        }
        if (!worker_state.connected) {
            if (!send("AT")) return false;
            worker_state.connected = true;
        }
        switch (cmd) {
            case CellularCommand::Refresh:
                cellular_protocol::clear_cell_measurements(worker_state);
                if (!sequence({"AT+CMEE=1", "AT+CGSN", "AT+CGMR", "AT+CPIN?", "AT%XICCID", "AT+CIMI", "AT+CEREG?",
                               "AT+CESQ", "AT+COPS?", "AT+CGATT?", "AT+CGACT?", "AT+CGPADDR", "AT+CGDCONT?"}))
                    return false;
                return read_monitor();
            case CellularCommand::CheckSim:
                return sequence({"AT+CMEE=1", "AT%XSIM=1", "AT%XSIM?", "AT+CPIN?", "AT%XICCID", "AT+CIMI"});
            case CellularCommand::CheckNetwork:
                cellular_protocol::clear_cell_measurements(worker_state);
                if (!sequence(
                        {"AT+CEREG?", "AT+CESQ", "AT+COPS?", "AT+CGATT?", "AT+CGACT?", "AT+CGPADDR", "AT+CGDCONT?"}))
                    return false;
                return read_monitor();
            case CellularCommand::CheckSignal:
                cellular_protocol::clear_cell_measurements(worker_state);
                if (!sequence({"AT+CEREG?", "AT+CESQ"})) return false;
                return read_monitor();
            case CellularCommand::ActivateData:
                if (!sequence({"AT+CFUN=1", "AT+CGATT=1", "AT+CGACT=1,0", "AT+CGACT?", "AT+CGPADDR"})) return false;
                return true;
            case CellularCommand::DeactivateData:
                if (!sequence({"AT+CGACT=0,0", "AT+CGACT?"})) return false;
                worker_state.pdp_active = false;
                worker_state.ip         = "—";
                return true;
            case CellularCommand::SetApn:
                if (!send("AT+CGDCONT=0,\"IP\"," + cellular_protocol::quote(fields.apn))) return false;
                worker_state.apn = fields.apn;
                return true;
            case CellularCommand::Ping:
                worker_state.ping_result.clear();
                if (!send("AT#XPING=" + cellular_protocol::quote(fields.ping_host) + ",32,5000,3,1000")) return false;
                receive(18000, [this] { return worker_state.ping_result.find("average") != std::string::npos; });
                if (worker_state.ping_result.find("average") == std::string::npos) {
                    worker_state.error = "Ping did not return a complete result";
                    return false;
                }
                return true;
            case CellularCommand::StartGnss:
                worker_state.gnss_fix = false;
                worker_state.sky.clear();
                worker_state.nmea.clear();
                if (!sequence({"AT%XSYSTEMMODE=1,0,1,0", "AT+CFUN=1", "AT#XNMEA=1"})) return false;
                if (!send("AT#XGNSS=1,0,1")) {
                    if (!transport.is_open()) return false;
                    worker_state.error.clear();
                    if (!send("AT#XGNSS=1,0,0,0")) return false;
                }
                worker_state.gnss_running = true;
                return true;
            case CellularCommand::StopGnss:
                if (!sequence({"AT#XGNSS=0", "AT#XNMEA=0"})) return false;
                worker_state.gnss_running = worker_state.gnss_fix = false;
                return true;
            case CellularCommand::RefreshGnss:
                return sequence({"AT#XGNSS?", "AT#XNMEA?"});
            case CellularCommand::ClearLog:
                return true;
        }
        return false;
    }
    void demo_action(CellularCommand cmd, const CellularFields& fields)
    {
        append_log(worker_state, "[demo] " + std::to_string(static_cast<int>(cmd)));
        switch (cmd) {
            case CellularCommand::Refresh:
            case CellularCommand::CheckSim:
            case CellularCommand::CheckNetwork:
                demo_network(worker_state);
                append_log(worker_state, "+CEREG: 5,1\n+CESQ: 99,99,255,255,25,57\nOK");
                break;
            case CellularCommand::CheckSignal: {
                static constexpr int samples[] = {-84, -82, -85, -87, -83, -81, -86, -84};
                const auto sample              = samples[demo_sample_index++ % 8];
                worker_state.rsrp_dbm          = sample;
                worker_state.signal_dbm        = sample;
                worker_state.signal_bars       = sample >= -85 ? 4 : 3;
                append_log(worker_state, "+CESQ: 99,99,255,255,21," + std::to_string(sample + 141) + "\nOK");
                break;
            }
            case CellularCommand::ActivateData:
                worker_state.pdp_active = worker_state.packet_attached = true;
                worker_state.ip                                        = "10.42.0.18";
                break;
            case CellularCommand::DeactivateData:
                worker_state.pdp_active = false;
                worker_state.ip         = "—";
                break;
            case CellularCommand::SetApn:
                worker_state.apn = fields.apn;
                break;
            case CellularCommand::Ping:
                worker_state.ping_result = "3 packets sent · 3 received\nMinimum 42 ms · average 58 ms · maximum 76 ms";
                break;
            case CellularCommand::StartGnss:
            case CellularCommand::RefreshGnss:
                if (cmd == CellularCommand::StartGnss) worker_state.gnss_running = true;
                if (worker_state.gnss_running) {
                    worker_state.gnss_fix   = true;
                    worker_state.latitude   = 22.54310;
                    worker_state.longitude  = 114.05790;
                    worker_state.altitude   = 18.6;
                    worker_state.hdop       = 0.8;
                    worker_state.utc        = "09:41:08 UTC";
                    worker_state.satellites = 8;
                    worker_state.sky = {{3, 64, 32, 42},   {7, 46, 105, 37},  {11, 28, 194, 31}, {16, 58, 278, 40},
                                        {19, 20, 340, 26}, {22, 42, 232, 35}, {26, 76, 155, 46}, {31, 32, 70, 33}};
                }
                append_log(worker_state, "#XGNSS: " + std::to_string(worker_state.gnss_running) + "\nOK");
                break;
            case CellularCommand::StopGnss:
                worker_state.gnss_running = worker_state.gnss_fix = false;
                append_log(worker_state, "#XGNSS: 0\nOK");
                break;
            case CellularCommand::ClearLog:
                break;
        }
    }
    void run()
    {
        while (!stopped) {
            std::optional<Job> next;
            {
                std::unique_lock<std::mutex> lock(mutex);
                ready.wait_for(lock, 100ms, [this] { return stopped || job.has_value(); });
                if (stopped) break;
                if (clear_log_requested.exchange(false)) worker_state.log.clear();
                if (job) {
                    next = std::move(job);
                    job.reset();
                }
            }
            if (next) {
                worker_state.error.clear();
                worker_state.busy = true;
                bool ok           = true;
                if (config.demo)
                    demo_action(next->command, next->fields);
                else
                    ok = real_action(next->command, next->fields);
                if (ok &&
                    (next->command == CellularCommand::Refresh || next->command == CellularCommand::CheckNetwork ||
                     next->command == CellularCommand::CheckSignal))
                    record_signal();
                worker_state.busy = false;
                worker_state.status =
                    ok ? (config.demo ? "Demo · monitoring" : "Measurements updated") : "Action failed";
                if (!ok) append_log(worker_state, "! " + worker_state.error);
                publish();
            } else if (!config.demo && transport.is_open()) {
                std::string error;
                const auto bytes = transport.read_available(0, error);
                if (!bytes.empty()) {
                    parser.feed(worker_state, bytes);
                    append_log(worker_state, bytes);
                    publish();
                }
                if (!error.empty()) {
                    mark_disconnected();
                    worker_state.error  = error;
                    worker_state.status = "Disconnected";
                    publish();
                }
            }
        }
        transport.close();
    }
};

CellularModel::CellularModel(CellularConfig config) : impl_(std::make_unique<Impl>(std::move(config)))
{
}
CellularModel::~CellularModel() = default;
const CellularState& CellularModel::state() const noexcept
{
    return impl_->state;
}
bool CellularModel::poll()
{
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (!impl_->result) return false;
    const auto revision = impl_->state.revision + 1;
    impl_->state        = std::move(*impl_->result);
    impl_->result.reset();
    impl_->state.revision = revision;
    return true;
}
std::string CellularModel::validate(CellularCommand command, const CellularFields& fields)
{
    if (command == CellularCommand::SetApn &&
        (fields.apn.empty() || !cellular_protocol::safe_at_field(fields.apn, 100) ||
         fields.apn.find(' ') != std::string::npos))
        return "Enter a valid APN.";
    if (command == CellularCommand::Ping &&
        (fields.ping_host.empty() || fields.ping_host.size() > 253 ||
         !std::all_of(fields.ping_host.begin(), fields.ping_host.end(),
                      [](unsigned char c) { return std::isalnum(c) || c == '.' || c == '-'; })))
        return "Enter a valid ping hostname or IPv4 address.";
    return {};
}
bool CellularModel::execute(CellularCommand command, const CellularFields& fields)
{
    if (impl_->state.busy) return false;
    if (command == CellularCommand::ClearLog) {
        impl_->state.log.clear();
        ++impl_->state.revision;
        {
            std::lock_guard<std::mutex> lock(impl_->mutex);
            if (impl_->result) impl_->result->log.clear();
            impl_->clear_log_requested = true;
        }
        impl_->ready.notify_one();
        return true;
    }
    auto error = validate(command, fields);
    if (!error.empty()) {
        impl_->state.error  = error;
        impl_->state.status = "Check your settings";
        ++impl_->state.revision;
        return false;
    }
    impl_->state.error.clear();
    impl_->state.busy   = true;
    impl_->state.status = "Working…";
    ++impl_->state.revision;
    {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        impl_->result.reset();
        impl_->job = Impl::Job{command, fields};
    }
    impl_->ready.notify_one();
    return true;
}
