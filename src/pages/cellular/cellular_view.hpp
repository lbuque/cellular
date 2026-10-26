#ifndef LILYGO_UI_CELLULAR_VIEW_HPP
#define LILYGO_UI_CELLULAR_VIEW_HPP

#include "pages/cellular/cellular_view_model.hpp"
#include <array>
#include <deque>
#include <map>
#include <memory>
#include <string>

class AtLogView;

class CellularView {
public:
    explicit CellularView(CellularViewModel &view_model) noexcept;
    ~CellularView();
    lv_obj_t *create(lv_obj_t *parent, const char *application_name);
    void destroy() noexcept;

private:
    struct Action {
        CellularView *view;
        CellularCommand command;
    };
    struct Navigation {
        CellularView *view;
        CellularTab tab;
    };
    static void action_event(lv_event_t *event);
    static void navigation_event(lv_event_t *event);
    static void input_event(lv_event_t *event);
    static void keyboard_event(lv_event_t *event);
    static void size_event(lv_event_t *event);
    static void state_changed(lv_observer_t *observer, lv_subject_t *subject);
    static void navigation_changed(lv_observer_t *observer, lv_subject_t *subject);
    void apply_layout();
    void update_state();
    void update_navigation();
    void hide_keyboard();
    CellularFields fields() const;
    lv_obj_t *value(lv_obj_t *parent, const char *key, const char *initial, int size = 22);
    lv_obj_t *field(lv_obj_t *parent, const char *key, const char *title, const char *initial, bool multiline = false);
    lv_obj_t *action(lv_obj_t *parent, const char *title, const char *name, CellularCommand command,
                     bool primary = false);
    void create_overview(lv_obj_t *page);
    void create_modem(lv_obj_t *page);
    void create_gnss(lv_obj_t *page);
    CellularViewModel &view_model_;
    lv_obj_t *surface_    = nullptr;
    lv_obj_t *header_     = nullptr;
    lv_obj_t *title_      = nullptr;
    lv_obj_t *subtitle_   = nullptr;
    lv_obj_t *mode_       = nullptr;
    lv_obj_t *body_       = nullptr;
    lv_obj_t *navigation_ = nullptr;
    lv_obj_t *feedback_   = nullptr;
    lv_obj_t *keyboard_   = nullptr;
    lv_obj_t *sky_plot_   = nullptr;
    std::array<lv_obj_t *, 24> sky_dots_{};
    lv_obj_t *signal_chart_           = nullptr;
    lv_chart_series_t *signal_series_ = nullptr;
    lv_obj_t *signal_quality_         = nullptr;
    std::array<lv_obj_t *, 4> pages_{};
    std::array<lv_obj_t *, 4> tabs_{};
    std::array<Navigation, 4> nav_bindings_{};
    std::unique_ptr<AtLogView> at_log_view_;
    std::deque<Action> actions_;
    std::map<std::string, lv_obj_t *> values_;
    std::map<std::string, lv_obj_t *> inputs_;
    std::deque<lv_obj_t *> columns_;
    std::deque<lv_obj_t *> command_buttons_;
    bool layout_active_ = false;
};
#endif
