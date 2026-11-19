#ifndef LILYGO_UI_CELLULAR_MODEL_HPP
#define LILYGO_UI_CELLULAR_MODEL_HPP

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "platform_paths.hpp"

enum class CellularTab { Overview, Modem, Gnss, AtLogs };
enum class CellularCommand {
    Refresh,
    CheckSim,
    CheckNetwork,
    StartGnss,
    StopGnss,
    RefreshGnss,
    CheckSignal,
    ClearLog,
    ActivateData,
    DeactivateData,
    Ping,
    SetApn
};

struct CellularFields {
    std::string apn;
    std::string ping_host = "223.5.5.5";
};

struct CellularSatellite {
    int id        = 0;
    int elevation = 0;
    int azimuth   = 0;
    int cn0       = 0;
};

struct CellularAtLogEntry {
    std::uint64_t id = 0;
    std::string timestamp;
    std::string command;
    std::string response;
    std::string error;
};

struct CellularState {
    bool demo            = false;
    bool busy            = false;
    bool connected       = false;
    bool sim_ready       = false;
    bool registered      = false;
    bool packet_attached = false;
    bool pdp_active      = false;
    bool gnss_running    = false;
    bool gnss_fix        = false;
    int signal_dbm       = 0;
    int signal_bars      = 0;
    std::optional<int> rsrp_dbm;
    std::optional<double> rsrq_db;
    std::optional<int> physical_cell_id;
    std::optional<int> earfcn;
    std::optional<int> lte_band;
    std::string mcc                = "—";
    std::string mnc                = "—";
    std::string tracking_area_code = "—";
    std::string cell_id            = "—";
    std::vector<int> rsrp_history;
    int satellites         = 0;
    double latitude        = 0;
    double longitude       = 0;
    double altitude        = 0;
    double hdop            = 0;
    std::uint64_t revision = 0;
    std::string port;
    int battery_percent = -1;
    bool battery_charging = false;
    std::string status = "Ready";
    std::string error;
    std::string operator_name = "Not connected";
    std::string technology    = "—";
    std::string imei          = "—";
    std::string firmware      = "—";
    std::string iccid         = "—";
    std::string imsi          = "—";
    std::string registration  = "Not checked";
    std::string ip            = "—";
    std::string apn           = "—";
    std::string utc           = "—";
    std::string ping_result;
    std::string nmea;
    std::string log;
    std::vector<CellularAtLogEntry> at_log;
    std::vector<CellularSatellite> sky;
};

struct CellularConfig {
    bool demo              = false;
    std::string port       = LILYGO_UI_DEFAULT_MODEM_PATH;
    int command_timeout_ms = 3000;
    static CellularConfig from_environment();
};

// Main-thread model. Its worker owns the serial descriptor and never calls LVGL.
class CellularModel {
public:
    explicit CellularModel(CellularConfig config = CellularConfig::from_environment());
    ~CellularModel();
    CellularModel(const CellularModel&)            = delete;
    CellularModel& operator=(const CellularModel&) = delete;
    [[nodiscard]] const CellularState& state() const noexcept;
    [[nodiscard]] const CellularState& snapshot() const noexcept
    {
        return state();
    }
    [[nodiscard]] std::uint64_t revision() const noexcept
    {
        return state().revision;
    }
    bool execute(CellularCommand command, const CellularFields& fields = {});
    bool poll();
    static std::string validate(CellularCommand command, const CellularFields& fields);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

#endif
