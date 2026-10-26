#ifndef LILYGO_UI_AT_LOG_VIEW_HPP
#define LILYGO_UI_AT_LOG_VIEW_HPP

#include "pages/cellular/cellular_view_model.hpp"

#include <array>

class AtLogView {
public:
    explicit AtLogView(CellularViewModel &cellular) noexcept;
    ~AtLogView();
    lv_obj_t *create(lv_obj_t *parent);
    void destroy() noexcept;
    [[nodiscard]] lv_obj_t *query_input() const noexcept;

private:
    struct EntryWidgets {
        lv_obj_t *card         = nullptr;
        lv_obj_t *time         = nullptr;
        lv_obj_t *command      = nullptr;
        lv_obj_t *response_box = nullptr;
        lv_obj_t *response     = nullptr;
        lv_obj_t *error        = nullptr;
        std::uint64_t id       = 0;
    };
    static void query_event(lv_event_t *event);
    static void button_event(lv_event_t *event);
    static void size_event(lv_event_t *event);
    static void logs_changed(lv_observer_t *observer, lv_subject_t *subject);
    static void state_changed(lv_observer_t *observer, lv_subject_t *subject);
    void update();
    void apply_layout();
    void reset_scroll();

    CellularViewModel &cellular_;
    AtLogViewModel &view_model_;
    lv_obj_t *root_     = nullptr;
    lv_obj_t *search_   = nullptr;
    lv_obj_t *query_    = nullptr;
    lv_obj_t *reset_    = nullptr;
    lv_obj_t *clear_    = nullptr;
    lv_obj_t *count_    = nullptr;
    lv_obj_t *page_     = nullptr;
    lv_obj_t *previous_ = nullptr;
    lv_obj_t *next_     = nullptr;
    lv_obj_t *results_  = nullptr;
    lv_obj_t *empty_    = nullptr;
    std::array<EntryWidgets, AtLogViewModel::page_size> entries_{};
};

#endif
