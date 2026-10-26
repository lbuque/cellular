#include "services/cellular_protocol.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace cellular_protocol {
namespace {
std::string trim(std::string s)
{
    auto a = s.find_first_not_of(" \r\n\t\"");
    if (a == std::string::npos) return {};
    return s.substr(a, s.find_last_not_of(" \r\n\t\"") - a + 1);
}
bool number(const std::string& text, double& value)
{
    if (text.empty()) return false;
    char* end = nullptr;
    value     = std::strtod(text.c_str(), &end);
    return end != text.c_str() && *end == '\0' && std::isfinite(value);
}
int integer(const std::string& text, int fallback = -1)
{
    double value = 0;
    return number(text, value) && value >= -10000000 && value <= 10000000 && std::floor(value) == value
               ? static_cast<int>(value)
               : fallback;
}
std::optional<int> ranged_integer(const std::string& text, int low, int high)
{
    const int value = integer(text, low - 1);
    return value >= low && value <= high ? std::optional<int>(value) : std::nullopt;
}
std::string hexadecimal(const std::string& text, std::size_t length, unsigned long maximum)
{
    if (text.empty() || text.size() > length ||
        !std::all_of(text.begin(), text.end(), [](unsigned char ch) { return std::isxdigit(ch); }))
        return "—";
    if (std::strtoul(text.c_str(), nullptr, 16) > maximum) return "—";
    std::string result = text;
    std::transform(result.begin(), result.end(), result.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
    return "0x" + result;
}
void plmn(CellularState& state, const std::string& value)
{
    const bool valid = (value.size() == 5 || value.size() == 6) &&
                       std::all_of(value.begin(), value.end(), [](unsigned char ch) { return std::isdigit(ch); });
    state.mcc = valid ? value.substr(0, 3) : "—";
    state.mnc = valid ? value.substr(3) : "—";
}
void access_technology(CellularState& state, const std::string& value)
{
    const int act    = integer(value);
    state.technology = act == 7 ? "LTE-M" : act == 9 ? "NB-IoT" : "—";
}
void rsrp(CellularState& state, const std::string& value)
{
    const auto index = ranged_integer(value, -17, 97);
    // Nordic modem_info.h RSRP_IDX_TO_DBM: report the lower edge of the encoded bin.
    state.rsrp_dbm    = index ? std::optional<int>(*index < 0 ? *index - 140 : *index - 141) : std::nullopt;
    state.signal_dbm  = state.rsrp_dbm.value_or(0);
    state.signal_bars = !state.rsrp_dbm           ? 0
                        : *state.rsrp_dbm >= -85  ? 4
                        : *state.rsrp_dbm >= -100 ? 3
                        : *state.rsrp_dbm >= -110 ? 2
                                                  : 1;
}
void registration(CellularState& state, int stat)
{
    state.registered           = stat == 1 || stat == 5;
    const char* descriptions[] = {"Not registered",      "Registered · home", "Searching",
                                  "Registration denied", "Unknown",           "Registered · roaming"};
    state.registration         = stat >= 0 && stat <= 5 ? descriptions[stat] : "Unknown";
    if (!state.registered) {
        state.packet_attached = state.pdp_active = false;
        state.ip                                 = "—";
        clear_cell_measurements(state);
    }
}
void monitor(CellularState& state, const std::vector<std::string>& fields)
{
    // Nordic XMONITOR: reg,full_name,short_name,PLMN,TAC,AcT,band,cell_id,PCI,EARFCN,RSRP,SNR,...
    if (fields.empty()) return;
    registration(state, integer(fields[0]));
    state.physical_cell_id.reset();
    state.earfcn.reset();
    state.lte_band.reset();
    if (fields.size() > 1 && !fields[1].empty())
        state.operator_name = fields[1];
    else if (fields.size() > 2 && !fields[2].empty())
        state.operator_name = fields[2];
    if (fields.size() > 3) plmn(state, fields[3]);
    if (fields.size() > 4) state.tracking_area_code = hexadecimal(fields[4], 4, 0xFFFE);
    if (fields.size() > 5) access_technology(state, fields[5]);
    if (fields.size() > 6) state.lte_band = ranged_integer(fields[6], 1, 88);
    if (fields.size() > 7) state.cell_id = hexadecimal(fields[7], 8, 0x0FFFFFFF);
    if (fields.size() > 8) state.physical_cell_id = ranged_integer(fields[8], 0, 503);
    if (fields.size() > 9) state.earfcn = ranged_integer(fields[9], 0, 262143);
    if (fields.size() > 10) rsrp(state, fields[10]);
}
bool coordinates(const std::string& source, const std::string& direction, double& out)
{
    double raw = 0;
    if (!number(source, raw) || raw < 0 || direction.size() != 1) return false;
    const bool lat = direction == "N" || direction == "S";
    if (!lat && direction != "E" && direction != "W") return false;
    const double degrees = std::floor(raw / 100.0);
    const double minutes = raw - degrees * 100.0;
    if (minutes >= 60) return false;
    out = degrees + minutes / 60.0;
    if (out > (lat ? 90.0 : 180.0)) return false;
    if (direction == "S" || direction == "W") out = -out;
    return true;
}
void parse_nmea(CellularState& state, const std::string& line)
{
    const auto star = line.find('*');
    if (line.size() < 9 || line[0] != '$' || star == std::string::npos || star + 3 != line.size()) return;
    unsigned checksum = 0;
    for (std::size_t i = 1; i < star; ++i) checksum ^= static_cast<unsigned char>(line[i]);
    const auto hex = line.substr(star + 1);
    if (!std::all_of(hex.begin(), hex.end(), [](unsigned char c) { return std::isxdigit(c); })) return;
    if (checksum != std::strtoul(hex.c_str(), nullptr, 16)) return;
    const auto fields = csv(line.substr(1, star - 1));
    if (fields.empty() || fields[0].size() != 5) return;
    const auto type = fields[0].substr(2);
    if (type == "GGA" && fields.size() > 9) {
        state.utc        = fields[1];
        state.satellites = std::max(0, integer(fields[7], 0));
        double lat = 0, lon = 0;
        state.gnss_fix = integer(fields[6], 0) > 0 && coordinates(fields[2], fields[3], lat) &&
                         coordinates(fields[4], fields[5], lon);
        if (state.gnss_fix) {
            state.latitude  = lat;
            state.longitude = lon;
        }
        number(fields[8], state.hdop);
        number(fields[9], state.altitude);
    } else if (type == "RMC" && fields.size() > 6) {
        state.utc  = fields[1];
        double lat = 0, lon = 0;
        state.gnss_fix =
            fields[2] == "A" && coordinates(fields[3], fields[4], lat) && coordinates(fields[5], fields[6], lon);
        if (state.gnss_fix) {
            state.latitude  = lat;
            state.longitude = lon;
        }
    } else if (type == "GSV" && fields.size() > 3) {
        // Each GSV cycle replaces the preceding sky view; do not accumulate stale satellites.
        if (integer(fields[2]) == 1) state.sky.clear();
        for (std::size_t i = 4; i + 3 < fields.size() && state.sky.size() < 48; i += 4) {
            CellularSatellite sat{integer(fields[i], 0), integer(fields[i + 1], 0), integer(fields[i + 2], 0),
                                  integer(fields[i + 3], 0)};
            if (sat.id > 0) state.sky.push_back(sat);
        }
        state.satellites = std::max(0, integer(fields[3], 0));
    }
}
}  // namespace

std::vector<std::string> csv(const std::string& text)
{
    std::vector<std::string> result;
    bool quoted = false;
    std::string part;
    for (char ch : text) {
        if (ch == '"') quoted = !quoted;
        if (ch == ',' && !quoted) {
            result.push_back(trim(part));
            part.clear();
        } else
            part += ch;
    }
    result.push_back(trim(part));
    return result;
}
bool safe_at_field(const std::string& text, std::size_t limit)
{
    return text.size() <= limit && std::none_of(text.begin(), text.end(), [](unsigned char ch) {
               return ch < 32 || ch == 127 || ch == '"' || ch == '\\';
           });
}
std::string quote(const std::string& text)
{
    return "\"" + text + "\"";
}
void clear_cell_measurements(CellularState& state)
{
    state.rsrp_dbm.reset();
    state.rsrq_db.reset();
    state.physical_cell_id.reset();
    state.earfcn.reset();
    state.lte_band.reset();
    state.signal_dbm = state.signal_bars = 0;
    state.mcc = state.mnc = state.tracking_area_code = state.cell_id = "—";
    state.technology                                                 = "—";
}
void parse(CellularState& state, const std::string& response, const std::string& command)
{
    std::istringstream stream(response);
    std::string line;
    while (std::getline(stream, line)) {
        line = trim(line);
        if (line.empty()) continue;
        if (line.rfind("#XGNSSNMEA:", 0) == 0) {
            const auto dollar = line.find('$');
            if (dollar != std::string::npos) line.erase(0, dollar);
        }
        if (line[0] == '$') {
            state.nmea += line + "\n";
            if (state.nmea.size() > 4096) state.nmea.erase(0, state.nmea.size() - 4096);
            parse_nmea(state, line);
            continue;
        }
        const auto colon  = line.find(':');
        const auto name   = line.substr(0, colon);
        const auto fields = colon == std::string::npos ? std::vector<std::string>{} : csv(line.substr(colon + 1));
        if (name == "+CPIN" && !fields.empty())
            state.sim_ready = fields[0] == "READY";
        else if (name == "%XICCID" && !fields.empty())
            state.iccid = fields[0];
        else if (name == "+CEREG" && !fields.empty()) {
            // Query replies include <n>,<stat>; unsolicited reports begin with <stat>.
            const auto comma  = line.find(',', colon + 1);
            const auto second = comma == std::string::npos ? comma : line.find_first_not_of(" \t", comma + 1);
            const bool query  = command == "AT+CEREG?" && fields.size() > 1 && second != std::string::npos &&
                               line[second] != '"' && integer(fields[1]) >= 0 && integer(fields[1]) <= 5;
            const std::size_t index = query ? 1 : 0;
            registration(state, integer(fields[index]));
            state.tracking_area_code = fields.size() > index + 1 ? hexadecimal(fields[index + 1], 4, 0xFFFE) : "—";
            state.cell_id            = fields.size() > index + 2 ? hexadecimal(fields[index + 2], 8, 0x0FFFFFFF) : "—";
            if (fields.size() > index + 3) access_technology(state, fields[index + 3]);
        } else if (name == "%XMONITOR") {
            monitor(state, fields);
        } else if (name == "+CESQ" && fields.size() >= 6) {
            rsrp(state, fields[5]);
            const auto index = ranged_integer(fields[4], -30, 46);
            state.rsrq_db    = index ? std::optional<double>((*index < 0    ? *index - 39
                                                              : *index < 35 ? *index - 40
                                                                            : *index - 41) *
                                                             0.5)
                                     : std::nullopt;
        } else if (name == "+CSQ" && !fields.empty()) {
            const int rssi = integer(fields[0]);
            if (rssi >= 0 && rssi <= 31 && !state.rsrp_dbm) {
                state.signal_dbm  = -113 + 2 * rssi;
                state.signal_bars = rssi >= 20 ? 4 : rssi >= 14 ? 3 : rssi >= 7 ? 2 : 1;
            }
        } else if (name == "+COPS" && fields.size() > 2) {
            if (fields[1] == "2")
                plmn(state, fields[2]);
            else
                state.operator_name = fields[2];
            if (fields.size() > 3) access_technology(state, fields[3]);
        } else if (name == "+CGATT" && !fields.empty())
            state.packet_attached = fields[0] == "1";
        else if (name == "+CGACT" && fields.size() > 1)
            state.pdp_active = fields[1] == "1";
        else if (name == "#XPING") {
            state.ping_result += line + "\n";
            if (state.ping_result.size() > 2048) state.ping_result.erase(0, state.ping_result.size() - 2048);
        } else if (name == "+CGPADDR" && fields.size() > 1)
            state.ip = fields[1];
        else if (name == "+CGDCONT" && fields.size() > 2)
            state.apn = fields[2];
        else if (name == "#XGNSS") {
            // SLM reports <service>,<status>; service 1 alone does not mean
            // positioning is active. Do not interpret older coordinate reports
            // with more fields as a status notification.
            if (fields.size() == 2 && integer(fields[0]) == 1) {
                const int status = integer(fields[1]);
                if (status >= 0 && status <= 4) {
                    state.gnss_running = status == 1 || status == 2;
                    if (status == 0 || status == 3) state.gnss_fix = false;
                    // Status 4 ends a single-fix session; keep its coordinates.
                }
            } else if (fields.size() == 2 && integer(fields[0]) == 0 && integer(fields[1]) == 0) {
                state.gnss_running = state.gnss_fix = false;
            } else if (fields.size() == 1 && (fields[0] == "0" || fields[0] == "1")) {
                state.gnss_running = fields[0] == "1";
                if (!state.gnss_running) state.gnss_fix = false;
            }
        } else if (name == "#XGNSSPOS" && fields.size() >= 2) {
            double lat = 0, lon = 0;
            if (number(fields[0], lat) && number(fields[1], lon) && std::abs(lat) <= 90 && std::abs(lon) <= 180) {
                state.latitude  = lat;
                state.longitude = lon;
                state.gnss_fix  = true;
                if (fields.size() > 2) number(fields[2], state.altitude);
                if (fields.size() > 6) state.utc = fields[6];
            }
        } else if (line != "OK" && line != "ERROR" && line.rfind("AT", 0) != 0) {
            const bool numeric = std::all_of(line.begin(), line.end(), [](unsigned char c) { return std::isdigit(c); });
            if (command == "AT+CGSN" && numeric) state.imei = line;
            if (command == "AT+CIMI" && numeric) state.imsi = line;
            if (command == "AT+CGMR" && line[0] != '+') state.firmware = line;
        }
    }
}
void StreamParser::feed(CellularState& state, const std::string& bytes, const std::string& command)
{
    buffer_ += bytes;
    if (buffer_.size() > 65536) {
        buffer_.clear();
        state.error = "Modem input exceeds 64 KiB";
        return;
    }
    for (;;) {
        const auto newline = buffer_.find('\n');
        if (newline == std::string::npos) return;
        const auto line = trim(buffer_.substr(0, newline));
        parse(state, line + "\n", command);
        buffer_.erase(0, newline + 1);
    }
}
}  // namespace cellular_protocol
