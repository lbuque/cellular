#include "pages/at_log/at_log_view.hpp"
#include "components/components.hpp"

#include <cm0/typography.h>

#include <algorithm>
#include <string>

namespace {
using namespace components;

void font(lv_obj_t *obj, int size)
{
    if (const auto *face = lilygo_ui_font_get(size)) lv_obj_set_style_text_font(obj, face, 0);
}

lv_obj_t *box(lv_obj_t *parent, lv_flex_flow_t flow = LV_FLEX_FLOW_COLUMN, int gap = 12)
{
    auto *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(obj, flow);
    lv_obj_set_style_pad_gap(obj, gap, 0);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

lv_obj_t *card(lv_obj_t *parent)
{
    auto *obj = box(parent);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color_container_background), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, 22, 0);
    lv_obj_set_style_pad_all(obj, 18, 0);
    return obj;
}

lv_obj_t *label(lv_obj_t *parent, const char *name, const char *text, int size, uint32_t color)
{
    auto *obj = lv_label_create(parent);
    lv_obj_set_name_static(obj, name);
    lv_obj_set_width(obj, LV_PCT(100));
    lv_label_set_long_mode(obj, LV_LABEL_LONG_WRAP);
    lv_label_set_text(obj, text);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    font(obj, size);
    return obj;
}

lv_obj_t *button(lv_obj_t *parent, const char *name, const char *text, lv_event_cb_t callback, void *data,
                 uint32_t color = color_accent)
{
    auto *obj = lv_button_create(parent);
    lv_obj_set_name_static(obj, name);
    lv_obj_set_size(obj, 44, 44);
    lv_obj_set_style_radius(obj, 12, 0);
    lv_obj_set_style_shadow_width(obj, 0, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color_accent_surface), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_50, LV_STATE_DISABLED);
    auto *text_obj = lv_label_create(obj);
    lv_label_set_text(text_obj, text);
    lv_obj_set_style_text_color(text_obj, lv_color_hex(color), 0);
    font(text_obj, 18);
    lv_obj_center(text_obj);
    lv_obj_add_event_cb(obj, callback, LV_EVENT_CLICKED, data);
    return obj;
}

void enabled(lv_obj_t *obj, bool value)
{
    if (value)
        lv_obj_remove_state(obj, LV_STATE_DISABLED);
    else
        lv_obj_add_state(obj, LV_STATE_DISABLED);
}

void set_text(lv_obj_t *obj, const std::string &value)
{
    if (value != lv_label_get_text(obj)) lv_label_set_text(obj, value.c_str());
}

std::string display_response(const std::string &raw)
{
    std::string text = raw;
    text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
    const auto first = text.find_first_not_of('\n');
    if (first == std::string::npos) return "No response received.";
    const auto last = text.find_last_not_of('\n');
    return text.substr(first, last - first + 1);
}
}  // namespace

AtLogView::AtLogView(CellularViewModel &cellular) noexcept
    : cellular_(cellular), view_model_(cellular.at_log_view_model())
{
}

AtLogView::~AtLogView()
{
    destroy();
}

lv_obj_t *AtLogView::create(lv_obj_t *parent)
{
    if (root_) return root_;
    root_   = box(parent, LV_FLEX_FLOW_COLUMN, 18);
    search_ = card(root_);
    lv_obj_set_name_static(search_, "at_log_search");
    auto *search_row = box(search_, LV_FLEX_FLOW_ROW, 8);
    lv_obj_set_flex_align(search_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    query_ = lv_textarea_create(search_row);
    lv_obj_set_name_static(query_, "at_log_query");
    lv_obj_set_size(query_, 0, 54);
    lv_obj_set_flex_grow(query_, 1);
    lv_textarea_set_one_line(query_, true);
    lv_textarea_set_max_length(query_, 256);
    lv_textarea_set_placeholder_text(query_, "AT+CESQ or response text");
    lv_textarea_set_text(query_, view_model_.query().c_str());
    lv_obj_set_style_bg_color(query_, lv_color_hex(color_page_background), 0);
    lv_obj_set_style_border_width(query_, 0, 0);
    lv_obj_set_style_radius(query_, 12, 0);
    lv_obj_set_style_pad_all(query_, 14, 0);
    font(query_, 18);
    lv_obj_add_event_cb(query_, query_event, LV_EVENT_VALUE_CHANGED, this);
    reset_       = button(search_row, "at_log_reset", LV_SYMBOL_CLOSE, button_event, this);
    count_       = label(search_, "at_log_count", "", 16, color_secondary);
    auto *paging = box(search_, LV_FLEX_FLOW_ROW, 8);
    lv_obj_set_flex_align(paging, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    previous_ = button(paging, "at_log_previous", LV_SYMBOL_LEFT, button_event, this);
    page_     = label(paging, "at_log_page", "", 14, color_secondary);
    lv_obj_set_width(page_, 0);
    lv_obj_set_flex_grow(page_, 1);
    lv_obj_set_style_text_align(page_, LV_TEXT_ALIGN_CENTER, 0);
    next_  = button(paging, "at_log_next", LV_SYMBOL_RIGHT, button_event, this);
    clear_ = button(paging, "clear_log", LV_SYMBOL_TRASH, button_event, this, color_danger);

    results_   = box(root_, LV_FLEX_FLOW_COLUMN, 16);
    empty_     = label(results_, "at_log_empty", "No AT commands recorded yet.", 18, color_secondary);
    auto *list = box(results_, LV_FLEX_FLOW_COLUMN, 16);
    lv_obj_set_name_static(list, "at_log_entries");
    for (auto &entry : entries_) {
        entry.card = card(list);
        lv_obj_set_name_static(entry.card, "at_log_entry");
        entry.time         = label(entry.card, "at_log_time", "", 14, color_secondary);
        entry.command      = label(entry.card, "at_log_command", "", 22, color_accent);
        entry.response_box = box(entry.card);
        lv_obj_set_name_static(entry.response_box, "at_log_response_scroll");
        lv_obj_set_style_max_height(entry.response_box, 360, 0);
        lv_obj_add_flag(entry.response_box, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scroll_dir(entry.response_box, LV_DIR_VER);
        lv_obj_set_scrollbar_mode(entry.response_box, LV_SCROLLBAR_MODE_AUTO);
        lv_obj_set_style_pad_right(entry.response_box, 8, 0);
        entry.response = label(entry.response_box, "at_log_response", "", 16, color_text);
        lv_obj_set_style_text_line_space(entry.response, 5, 0);
        entry.error = label(entry.card, "at_log_error", "", 16, color_danger);
    }
    lv_obj_add_event_cb(root_, size_event, LV_EVENT_SIZE_CHANGED, this);
    lv_subject_add_observer_obj(view_model_.revision_subject(), logs_changed, root_, this);
    lv_subject_add_observer_obj(cellular_.revision_subject(), state_changed, root_, this);
    return root_;
}

lv_obj_t *AtLogView::query_input() const noexcept
{
    return query_;
}

void AtLogView::update()
{
    set_text(count_, std::to_string(view_model_.match_count()) + " of " + std::to_string(view_model_.total_count()) +
                         " commands");
    set_text(page_, "Page " + std::to_string(view_model_.page_count() ? view_model_.page_index() + 1 : 0) + " / " +
                        std::to_string(view_model_.page_count()));
    enabled(previous_, view_model_.page_index() > 0);
    enabled(next_, view_model_.page_index() + 1 < view_model_.page_count());
    enabled(reset_, *lv_textarea_get_text(query_) != '\0');
    enabled(clear_, !cellular_.state().busy && view_model_.total_count() > 0);
    const auto &records = view_model_.visible_entries();
    if (records.empty()) {
        set_text(empty_, view_model_.total_count() == 0 ? "No AT commands recorded yet."
                                                        : "No matching commands. Try another search.");
        lv_obj_remove_flag(empty_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(empty_, LV_OBJ_FLAG_HIDDEN);
    }
    for (size_t i = 0; i < entries_.size(); ++i) {
        auto &entry = entries_[i];
        if (i >= records.size()) {
            lv_obj_add_flag(entry.card, LV_OBJ_FLAG_HIDDEN);
            entry.id = 0;
            continue;
        }
        const auto &record = records[i];
        set_text(entry.time, "#" + std::to_string(record.id) + "  ·  " + record.timestamp +
                                 (cellular_.state().demo ? "  ·  DEMO" : ""));
        set_text(entry.command, record.command);
        set_text(entry.response, display_response(record.response));
        set_text(entry.error, record.error);
        if (record.error.empty())
            lv_obj_add_flag(entry.error, LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_remove_flag(entry.error, LV_OBJ_FLAG_HIDDEN);
        if (entry.id != record.id) lv_obj_scroll_to_y(entry.response_box, 0, LV_ANIM_OFF);
        entry.id = record.id;
        lv_obj_remove_flag(entry.card, LV_OBJ_FLAG_HIDDEN);
    }
}

void AtLogView::apply_layout()
{
    const bool wide = lv_obj_get_content_width(root_) >= 790;
    lv_obj_set_flex_flow(root_, wide ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);
    lv_obj_set_width(search_, wide ? LV_PCT(34) : LV_PCT(100));
    lv_obj_set_width(results_, wide ? 0 : LV_PCT(100));
    lv_obj_set_flex_grow(results_, wide ? 1 : 0);
}

void AtLogView::reset_scroll()
{
    // The application owns the outer scrolling page; bring the fixed search panel back into view.
    lv_obj_scroll_to_view_recursive(search_, LV_ANIM_OFF);
}

void AtLogView::query_event(lv_event_t *event)
{
    auto *self = static_cast<AtLogView *>(lv_event_get_user_data(event));
    self->view_model_.set_query(lv_textarea_get_text(self->query_));
    enabled(self->reset_, *lv_textarea_get_text(self->query_) != '\0');
}

void AtLogView::button_event(lv_event_t *event)
{
    auto *self   = static_cast<AtLogView *>(lv_event_get_user_data(event));
    auto *target = lv_event_get_target_obj(event);
    lv_obj_send_event(self->query_, LV_EVENT_READY, nullptr);
    if (target == self->reset_)
        lv_textarea_set_text(self->query_, "");
    else if (target == self->clear_)
        self->cellular_.execute(CellularCommand::ClearLog);
    else if (target == self->previous_)
        self->view_model_.previous_page();
    else if (target == self->next_)
        self->view_model_.next_page();
    self->reset_scroll();
}

void AtLogView::size_event(lv_event_t *event)
{
    static_cast<AtLogView *>(lv_event_get_user_data(event))->apply_layout();
}

void AtLogView::logs_changed(lv_observer_t *observer, lv_subject_t *)
{
    static_cast<AtLogView *>(lv_observer_get_user_data(observer))->update();
}

void AtLogView::state_changed(lv_observer_t *observer, lv_subject_t *)
{
    auto *self = static_cast<AtLogView *>(lv_observer_get_user_data(observer));
    enabled(self->clear_, !self->cellular_.state().busy && self->view_model_.total_count() > 0);
}

void AtLogView::destroy() noexcept
{
    if (root_) lv_obj_delete(root_);
    root_ = search_ = query_ = reset_ = clear_ = count_ = page_ = previous_ = next_ = results_ = empty_ = nullptr;
    entries_                                                                                            = {};
}
