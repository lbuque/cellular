#ifndef LILYGO_UI_CELLULAR_VIEW_MODEL_HPP
#define LILYGO_UI_CELLULAR_VIEW_MODEL_HPP

#include "components/lv_subject.hpp"
#include "pages/at_log/at_log_view_model.hpp"
#include "pages/cellular/cellular_model.hpp"

#include <cstdint>

// Owned by the application so navigation and modem state outlive all view bindings.
// Commands, polling and Subject notifications run on the LVGL thread.
class CellularViewModel {
public:
    explicit CellularViewModel(CellularConfig config = CellularConfig::from_environment());

    [[nodiscard]] const CellularState &state() const noexcept;
    [[nodiscard]] lv_subject_t *revision_subject() noexcept;
    [[nodiscard]] lv_subject_t *navigation_subject() noexcept;
    [[nodiscard]] CellularTab selected_tab() const noexcept;
    [[nodiscard]] AtLogViewModel &at_log_view_model() noexcept;

    void select_tab(CellularTab tab) noexcept;
    bool refresh();
    bool poll();
    bool execute(CellularCommand command, const CellularFields &fields = {});

private:
    bool publish_if_changed() noexcept;

    CellularModel model_;
    AtLogViewModel at_log_;
    std::uint64_t last_revision_;
    std::uint32_t last_activity_tick_;
    IntSubject revision_{0};
    IntSubject navigation_{static_cast<int>(CellularTab::Overview), static_cast<int>(CellularTab::Overview),
                           static_cast<int>(CellularTab::AtLogs)};
};

#endif
