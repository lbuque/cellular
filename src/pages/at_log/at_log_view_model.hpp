#ifndef LILYGO_UI_AT_LOG_VIEW_MODEL_HPP
#define LILYGO_UI_AT_LOG_VIEW_MODEL_HPP

#include "components/lv_subject.hpp"
#include "pages/at_log/at_log_model.hpp"

// Owned by the application and kept alive until its View bindings are removed.
// Updates and Subject notifications run on the LVGL thread.
class AtLogViewModel {
public:
    static constexpr std::size_t page_size = AtLogModel::page_size;

    [[nodiscard]] const std::string &query() const noexcept;
    void set_query(std::string query);
    void update(const std::vector<CellularAtLogEntry> &entries);
    [[nodiscard]] std::size_t match_count() const noexcept;
    [[nodiscard]] std::size_t total_count() const noexcept;
    [[nodiscard]] std::size_t page_index() const noexcept;
    [[nodiscard]] std::size_t page_count() const noexcept;
    [[nodiscard]] const std::vector<CellularAtLogEntry> &visible_entries() const noexcept;
    bool previous_page();
    bool next_page();
    [[nodiscard]] lv_subject_t *revision_subject() noexcept;

private:
    void publish();

    AtLogModel model_;
    IntSubject revision_{0};
};

#endif
