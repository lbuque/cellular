#ifndef LILYGO_UI_CELLULAR_PROTOCOL_HPP
#define LILYGO_UI_CELLULAR_PROTOCOL_HPP
#include "pages/cellular/cellular_model.hpp"
#include <string>
#include <vector>
namespace cellular_protocol {
std::vector<std::string> csv(const std::string& text);
bool safe_at_field(const std::string& text, std::size_t limit = 512);
std::string quote(const std::string& text);
void clear_cell_measurements(CellularState& state);
void parse(CellularState& state, const std::string& response, const std::string& command = {});
class StreamParser {
public:
    void feed(CellularState& state, const std::string& bytes, const std::string& command = {});

private:
    std::string buffer_;
};
}  // namespace cellular_protocol
#endif
