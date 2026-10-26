#ifndef LILYGO_UI_AT_LOG_MODEL_HPP
#define LILYGO_UI_AT_LOG_MODEL_HPP

#include "pages/cellular/cellular_model.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

// Search and pagination operate on complete AT transactions and never alter the
// source log. Input entries are chronological; results show the newest first.
class AtLogModel {
public:
    static constexpr std::size_t page_size = 10;

    [[nodiscard]] const std::string &query() const noexcept;
    bool set_query(std::string query);
    bool update(const std::vector<CellularAtLogEntry> &entries);
    [[nodiscard]] std::size_t match_count() const noexcept;
    [[nodiscard]] std::size_t total_count() const noexcept;
    [[nodiscard]] std::size_t page_index() const noexcept;
    [[nodiscard]] std::size_t page_count() const noexcept;
    [[nodiscard]] const std::vector<CellularAtLogEntry> &visible_entries() const noexcept;
    bool previous_page();
    bool next_page();

private:
    void filter();
    void refresh_visible();

    std::string query_;
    std::string folded_query_;
    std::vector<CellularAtLogEntry> entries_;
    std::vector<std::size_t> matches_;
    std::vector<CellularAtLogEntry> visible_;
    std::size_t page_index_ = 0;
    std::optional<std::uint64_t> browsing_anchor_;
};

#endif
