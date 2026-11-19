#include "pages/cellular/cellular_view.hpp"
#include "components/components.hpp"
#include "pages/at_log/at_log_view.hpp"
#include <cm0/typography.h>
#include <algorithm>
#include <cstdio>
#include <cmath>

namespace {
using namespace components;
constexpr const char *icon_signal   = "\xef\x80\x92";
constexpr const char *icon_chip     = "\xef\x8b\x9b";
constexpr const char *icon_location = "\xef\x84\xa4";
const char *titles[]                = {"Cellular", "Modem", "Location", "Debug"};
const char *tab_titles[]            = {"Cellular", "Modem", "Location", "Debug"};
const char *subtitles[]             = {"Signal, serving cell & network insight.", "Your module and SIM, in detail.",
                                       "Satellites, signals & your position.", "Find commands and their responses."};
const char *icons[]                 = {icon_signal, icon_chip, icon_location, LV_SYMBOL_LIST};

void font(lv_obj_t *obj, int size)
{
    if (const auto *f = lilygo_ui_font_get(size)) lv_obj_set_style_text_font(obj, f, 0);
}
lv_obj_t *label(lv_obj_t *parent, const char *text, int size = 22, uint32_t color = color_text)
{
    auto *obj = lv_label_create(parent);
    lv_label_set_text(obj, text);
    font(obj, size);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    return obj;
}
lv_obj_t *box(lv_obj_t *parent, lv_flex_flow_t flow = LV_FLEX_FLOW_COLUMN, int gap = 16)
{
    auto *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(obj, flow);
    lv_obj_set_style_pad_gap(obj, gap, 0);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}
lv_obj_t *card(lv_obj_t *parent, int padding = 24)
{
    auto *obj = box(parent);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color_container_background), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, 22, 0);
    lv_obj_set_style_pad_all(obj, padding, 0);
    return obj;
}
void caption(lv_obj_t *parent, const char *text)
{
    auto *obj = label(parent, text, 14, color_secondary);
    lv_obj_set_style_text_letter_space(obj, 1, 0);
    lv_obj_set_style_margin_left(obj, 6, 0);
}
void note(lv_obj_t *parent, const char *text)
{
    auto *obj = label(parent, text, 16, color_secondary);
    lv_obj_set_width(obj, LV_PCT(100));
    lv_label_set_long_mode(obj, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(obj, 5, 0);
}
lv_obj_t *row(lv_obj_t *parent, const char *text, const char *icon = nullptr)
{
    auto *r = box(parent, LV_FLEX_FLOW_ROW, 12);
    lv_obj_set_style_min_height(r, 48, 0);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    if (icon) label(r, icon, 20, color_accent);
    auto *name = label(r, text, 18, color_secondary);
    lv_obj_set_flex_grow(name, 1);
    lv_obj_set_width(name, 80);
    return r;
}
void divider(lv_obj_t *parent)
{
    auto *obj = box(parent);
    lv_obj_set_height(obj, 1);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color_separator), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
}
void named(lv_obj_t *obj, const char *name)
{
    lv_obj_set_name_static(obj, name);
}
void set_text(lv_obj_t *obj, const std::string &text)
{
    if (text != lv_label_get_text(obj)) lv_label_set_text(obj, text.c_str());
}
}  // namespace

CellularView::CellularView(CellularViewModel &view_model) noexcept : view_model_(view_model)
{
}
CellularView::~CellularView()
{
    destroy();
}

lv_obj_t *CellularView::create(lv_obj_t *parent, const char *application_name)
{
    (void)application_name;
    if (surface_) return surface_;
    surface_ = components::create_page(parent);
    lv_obj_set_style_pad_row(surface_, 0, 0);
    font(surface_, 22);
    header_ = box(surface_, LV_FLEX_FLOW_ROW, 12);
    named(header_, "app_header");
    lv_obj_set_style_pad_hor(header_, 28, 0);
    lv_obj_set_style_pad_top(header_, 24, 0);
    lv_obj_set_style_pad_bottom(header_, 20, 0);
    lv_obj_set_flex_align(header_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    auto *heading = box(header_, LV_FLEX_FLOW_COLUMN, 7);
    named(heading, "app_heading");
    lv_obj_set_width(heading, 0);
    lv_obj_set_flex_grow(heading, 1);
    title_ = label(heading, "Cellular", 40, color_container_title);
    named(title_, "app_title");
    subtitle_ = label(heading, subtitles[0], 16, color_secondary);
    lv_obj_set_width(subtitle_, LV_PCT(100));
    mode_ = label(header_, "DEMO", 14, color_warning);
    named(mode_, "connection_mode");
    lv_obj_set_style_bg_color(mode_, lv_color_hex(color_warning_surface), 0);
    lv_obj_set_style_bg_opa(mode_, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(mode_, 14, 0);
    lv_obj_set_style_pad_ver(mode_, 8, 0);
    lv_obj_set_style_radius(mode_, 16, 0);

    auto *refresh = action(header_, LV_SYMBOL_REFRESH, "header_refresh", CellularCommand::Refresh);
    lv_obj_set_size(refresh, 44, 44);
    lv_obj_set_style_radius(refresh, LV_RADIUS_CIRCLE, 0);

    body_ = box(surface_, LV_FLEX_FLOW_COLUMN, 0);
    named(body_, "page_content");
    lv_obj_set_height(body_, 0);
    lv_obj_set_flex_grow(body_, 1);
    lv_obj_add_flag(body_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(body_, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(body_, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_pad_hor(body_, 24, 0);
    lv_obj_set_style_pad_bottom(body_, 20, 0);
    const char *page_names[] = {"page_overview", "page_modem", "page_gnss", "page_at_logs"};
    for (size_t i = 0; i < pages_.size(); ++i) {
        pages_[i] = box(body_, LV_FLEX_FLOW_COLUMN, 22);
        named(pages_[i], page_names[i]);
    }
    create_overview(pages_[0]);
    create_modem(pages_[1]);
    create_gnss(pages_[2]);
    at_log_view_ = std::make_unique<AtLogView>(view_model_);
    at_log_view_->create(pages_[3]);
    lv_obj_add_event_cb(at_log_view_->query_input(), input_event, LV_EVENT_FOCUSED, this);
    lv_obj_add_event_cb(at_log_view_->query_input(), input_event, LV_EVENT_CLICKED, this);
    lv_obj_add_event_cb(at_log_view_->query_input(), keyboard_event, LV_EVENT_READY, this);

    feedback_ = label(surface_, "", 14, color_secondary);
    named(feedback_, "operation_status");
    lv_obj_set_width(feedback_, LV_PCT(100));
    lv_obj_set_style_pad_hor(feedback_, 28, 0);
    lv_obj_set_style_pad_ver(feedback_, 10, 0);
    lv_label_set_long_mode(feedback_, LV_LABEL_LONG_WRAP);

    // Keep the bottom navigation available while the keyboard is open. The
    // keyboard sits immediately above it and can shrink the scrollable body.
    keyboard_ = lv_keyboard_create(surface_);
    named(keyboard_, "input_keyboard");
    lv_obj_set_width(keyboard_, LV_PCT(100));
    font(keyboard_, 18);
    lv_obj_add_flag(keyboard_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(keyboard_, keyboard_event, LV_EVENT_READY, this);
    lv_obj_add_event_cb(keyboard_, keyboard_event, LV_EVENT_CANCEL, this);

    navigation_ = box(surface_, LV_FLEX_FLOW_ROW, 0);
    named(navigation_, "tab_bar");
    lv_obj_set_style_bg_color(navigation_, lv_color_hex(color_container_background), 0);
    lv_obj_set_style_bg_opa(navigation_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_side(navigation_, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_width(navigation_, 1, 0);
    lv_obj_set_style_border_color(navigation_, lv_color_hex(color_border), 0);
    lv_obj_set_style_pad_top(navigation_, 10, 0);
    lv_obj_set_style_pad_bottom(navigation_, 18, 0);
    const char *names[] = {"tab_overview", "tab_modem", "tab_gnss", "tab_at_logs"};
    for (size_t i = 0; i < tabs_.size(); ++i) {
        auto *button = box(navigation_, LV_FLEX_FLOW_COLUMN, 7);
        named(button, names[i]);
        lv_obj_set_width(button, 0);
        lv_obj_set_height(button, 64);
        lv_obj_set_flex_grow(button, 1);
        lv_obj_set_flex_align(button, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
        label(button, icons[i], 24, color_secondary);
        label(button, tab_titles[i], 14, color_secondary);
        nav_bindings_[i] = {this, static_cast<CellularTab>(i)};
        lv_obj_add_event_cb(button, navigation_event, LV_EVENT_CLICKED, &nav_bindings_[i]);
        tabs_[i] = button;
    }
    lv_obj_add_event_cb(surface_, size_event, LV_EVENT_SIZE_CHANGED, this);
    apply_layout();
    lv_subject_add_observer_obj(view_model_.revision_subject(), state_changed, surface_, this);
    lv_subject_add_observer_obj(view_model_.navigation_subject(), navigation_changed, surface_, this);
    return surface_;
}

lv_obj_t *CellularView::value(lv_obj_t *parent, const char *key, const char *initial, int size)
{
    auto *obj = label(parent, initial, size);
    named(obj, key);
    values_[key] = obj;
    if (lv_obj_get_style_flex_flow(parent, LV_PART_MAIN) == LV_FLEX_FLOW_ROW) {
        lv_obj_set_style_max_width(obj, LV_PCT(64), 0);
        lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_RIGHT, 0);
        lv_label_set_long_mode(obj, LV_LABEL_LONG_WRAP);
    } else
        lv_obj_set_width(obj, LV_PCT(100));
    return obj;
}

lv_obj_t *CellularView::field(lv_obj_t *parent, const char *key, const char *title, const char *initial, bool multiline)
{
    label(parent, title, 16, color_secondary);
    auto *input = lv_textarea_create(parent);
    named(input, key);
    lv_obj_set_width(input, LV_PCT(100));
    lv_obj_set_height(input, multiline ? 108 : 54);
    lv_textarea_set_one_line(input, !multiline);
    lv_textarea_set_max_length(input, multiline ? 1024 : 256);
    lv_textarea_set_text(input, initial);
    lv_obj_set_style_bg_color(input, lv_color_hex(color_page_background), 0);
    lv_obj_set_style_border_width(input, 0, 0);
    lv_obj_set_style_radius(input, 12, 0);
    lv_obj_set_style_pad_all(input, 14, 0);
    font(input, 18);
    lv_obj_add_event_cb(input, input_event, LV_EVENT_FOCUSED, this);
    lv_obj_add_event_cb(input, input_event, LV_EVENT_CLICKED, this);
    inputs_[key] = input;
    return input;
}

lv_obj_t *CellularView::action(lv_obj_t *parent, const char *title, const char *name, CellularCommand command,
                               bool primary)
{
    auto *button = lv_button_create(parent);
    named(button, name);
    lv_obj_set_size(button, LV_PCT(100), 54);
    lv_obj_set_style_radius(button, 13, 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(primary ? color_action : color_accent_surface), 0);
    lv_obj_set_style_bg_opa(button, LV_OPA_50, LV_STATE_DISABLED);
    auto *text = label(button, title, 18, primary ? color_container_background : color_accent);
    lv_obj_center(text);
    actions_.push_back({this, command});
    lv_obj_add_event_cb(button, action_event, LV_EVENT_CLICKED, &actions_.back());
    command_buttons_.push_back(button);
    return button;
}

void CellularView::create_overview(lv_obj_t *page)
{
    auto *left  = box(page, LV_FLEX_FLOW_COLUMN, 18);
    auto *right = box(page, LV_FLEX_FLOW_COLUMN, 18);
    columns_.push_back(left);
    columns_.push_back(right);
    auto *hero = card(left, 24);
    named(hero, "connection_card");
    lv_obj_set_style_pad_row(hero, 14, 0);
    auto *top = box(hero, LV_FLEX_FLOW_ROW, 14);
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    auto *icon = box(top);
    lv_obj_set_size(icon, 52, 52);
    lv_obj_set_style_radius(icon, 16, 0);
    lv_obj_set_style_bg_color(icon, lv_color_hex(color_success_surface), 0);
    lv_obj_set_style_bg_opa(icon, LV_OPA_COVER, 0);
    lv_obj_set_flex_align(icon, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    label(icon, icon_signal, 28, color_success);
    auto *names = box(top, LV_FLEX_FLOW_COLUMN, 5);
    lv_obj_set_width(names, 0);
    lv_obj_set_flex_grow(names, 1);
    value(names, "operator_name", "Not connected", 28);
    auto *type = value(names, "network_type", "—", 16);
    lv_obj_set_style_text_color(type, lv_color_hex(color_secondary), 0);
    auto *badge = value(hero, "connection_badge", "Not connected", 16);
    lv_obj_set_style_text_color(badge, lv_color_hex(color_success), 0);
    auto *metrics = box(hero, LV_FLEX_FLOW_ROW, 16);
    for (const auto &item :
         {std::pair<const char *, const char *>{"signal_strength", "RSRP · dBm"}, {"rsrq_value", "RSRQ · dB"}}) {
        auto *metric = box(metrics, LV_FLEX_FLOW_COLUMN, 4);
        lv_obj_set_width(metric, 0);
        lv_obj_set_flex_grow(metric, 1);
        label(metric, item.second, 14, color_secondary);
        auto *reading = value(metric, item.first, "—", 40);
        lv_obj_set_style_text_color(reading, lv_color_hex(color_container_title), 0);
    }
    signal_quality_ = lv_bar_create(hero);
    named(signal_quality_, "signal_quality");
    lv_obj_set_size(signal_quality_, LV_PCT(100), 5);
    lv_bar_set_range(signal_quality_, -140, -44);
    lv_obj_set_style_bg_color(signal_quality_, lv_color_hex(color_success_surface), LV_PART_MAIN);
    lv_obj_set_style_bg_color(signal_quality_, lv_color_hex(color_success), LV_PART_INDICATOR);
    lv_obj_set_style_radius(signal_quality_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    value(hero, "signal_description", "Signal not measured", 16);
    divider(hero);
    auto *stats = box(hero, LV_FLEX_FLOW_ROW, 8);
    for (const auto &item : {std::pair<const char *, const char *>{"overview_sim", "SIM"},
                             {"overview_network", "NETWORK"},
                             {"overview_data", "DATA"}}) {
        auto *stat = box(stats, LV_FLEX_FLOW_COLUMN, 5);
        lv_obj_set_width(stat, 0);
        lv_obj_set_flex_grow(stat, 1);
        label(stat, item.second, 12, color_secondary);
        value(stat, item.first, "—", 16);
    }
    auto *history = card(left, 20);
    named(history, "signal_history_card");
    auto *chart_heading = row(history, "RSRP HISTORY");
    auto *sample_count  = value(chart_heading, "signal_samples", "0 / 60 readings", 14);
    lv_obj_set_style_text_color(sample_count, lv_color_hex(color_secondary), 0);
    auto *plot  = box(history, LV_FLEX_FLOW_ROW, 10);
    auto *scale = box(plot, LV_FLEX_FLOW_COLUMN, 0);
    lv_obj_set_size(scale, 32, 128);
    lv_obj_set_flex_align(scale, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER);
    for (const char *tick : {"−40", "−100", "−160"}) label(scale, tick, 12, color_secondary);
    signal_chart_ = lv_chart_create(plot);
    named(signal_chart_, "signal_chart");
    lv_obj_set_size(signal_chart_, 0, 128);
    lv_obj_set_flex_grow(signal_chart_, 1);
    lv_obj_remove_flag(signal_chart_, LV_OBJ_FLAG_SCROLLABLE);
    lv_chart_set_type(signal_chart_, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(signal_chart_, 60);
    lv_chart_set_axis_range(signal_chart_, LV_CHART_AXIS_PRIMARY_Y, -160, -40);
    lv_chart_set_div_line_count(signal_chart_, 3, 5);
    lv_obj_set_style_border_width(signal_chart_, 0, 0);
    lv_obj_set_style_radius(signal_chart_, 0, 0);
    lv_obj_set_style_pad_all(signal_chart_, 0, 0);
    lv_obj_set_style_bg_opa(signal_chart_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_line_color(signal_chart_, lv_color_hex(color_separator), LV_PART_MAIN);
    lv_obj_set_style_line_width(signal_chart_, 3, LV_PART_ITEMS);
    lv_obj_set_style_size(signal_chart_, 4, 4, LV_PART_INDICATOR);
    signal_series_ = lv_chart_add_series(signal_chart_, lv_color_hex(color_accent), LV_CHART_AXIS_PRIMARY_Y);
    auto *axis     = box(history, LV_FLEX_FLOW_ROW, 4);
    auto *older    = label(axis, "OLDER", 12, color_secondary);
    lv_obj_set_flex_grow(older, 1);
    label(axis, "LATEST", 12, color_secondary);
    note(history, "Updates every 5 s while connected. Unknown readings are not plotted.");

    caption(right, "SERVING CELL");
    auto *cell = card(right, 20);
    named(cell, "serving_cell_card");
    lv_obj_set_style_pad_row(cell, 4, 0);
    const std::pair<const char *, const char *> rows[] = {
        {"MCC / MNC", "cell_plmn"},          {"Tracking area · TAC", "cell_tac"}, {"Cell ID · ECI", "cell_id"},
        {"Physical cell · PCI", "cell_pci"}, {"Channel · EARFCN", "cell_earfcn"}, {"LTE band", "cell_band"}};
    for (size_t i = 0; i < 6; ++i) {
        if (i) divider(cell);
        auto *r = row(cell, rows[i].first);
        lv_obj_set_style_min_height(r, 38, 0);
        value(r, rows[i].second, "—", 18);
    }
    caption(right, "NETWORK CONNECTION");
    auto *network = card(right, 20);
    lv_obj_set_style_pad_row(network, 6, 0);
    value(row(network, "Registration"), "overview_registration", "Not checked", 18);
    divider(network);
    value(row(network, "IP address"), "overview_ip", "—", 18);
    divider(network);
    value(row(network, "Access point"), "overview_apn", "—", 18);
    divider(network);
    value(row(network, "Device battery"), "device_battery", "—", 18);
    action(right, "Refresh all information", "refresh_connection", CellularCommand::Refresh, true);
    auto *hint_text = value(right, "mode_hint", "", 14);
    lv_obj_set_style_text_color(hint_text, lv_color_hex(color_secondary), 0);
}

void CellularView::create_modem(lv_obj_t *page)
{
    auto *left  = box(page, LV_FLEX_FLOW_COLUMN, 18);
    auto *right = box(page, LV_FLEX_FLOW_COLUMN, 18);
    columns_.push_back(left);
    columns_.push_back(right);
    caption(left, "SIM & IDENTITY");
    auto *identity = card(left, 22);
    value(row(identity, "SIM status"), "sim_status", "—", 18);
    divider(identity);
    value(row(identity, "IMEI"), "imei", "—", 16);
    divider(identity);
    value(row(identity, "ICCID"), "iccid", "—", 16);
    divider(identity);
    value(row(identity, "IMSI"), "imsi", "—", 16);
    action(identity, "Check SIM", "check_sim", CellularCommand::CheckSim);
    caption(left, "MODULE");
    auto *module = card(left, 20);
    value(row(module, "Module", icon_chip), "module_type", "Nordic nRF9151", 18);
    divider(module);
    value(row(module, "Interface"), "serial_port", "—", 18);
    divider(module);
    value(row(module, "Firmware"), "firmware", "—", 18);
    caption(left, "LTE NETWORK");
    auto *network = card(left, 22);
    value(row(network, "Registration"), "registration", "—", 18);
    divider(network);
    value(row(network, "Packet service"), "packet_service", "—", 18);
    divider(network);
    value(row(network, "APN"), "apn", "—", 18);
    divider(network);
    value(row(network, "IP address"), "ip", "—", 18);
    action(network, "Run network check", "check_network", CellularCommand::CheckNetwork, true);
    caption(right, "CELLULAR DATA");
    auto *data = card(right, 22);
    value(row(data, "Data session"), "pdp_status", "Inactive", 18);
    action(data, "Connect data", "data_connect", CellularCommand::ActivateData, true);
    action(data, "Disconnect data", "data_disconnect", CellularCommand::DeactivateData);
    field(data, "apn_input", "Access point name", "");
    lv_textarea_set_placeholder_text(inputs_["apn_input"], "APN from your SIM provider");
    action(data, "Apply APN", "apn_apply", CellularCommand::SetApn);
    note(data, "Use the APN supplied by your carrier. Disconnect data before changing it, then reconnect.");
    caption(right, "NETWORK DIAGNOSTICS");
    auto *ping = card(right, 22);
    field(ping, "ping_host", "Ping host", "223.5.5.5");
    action(ping, "Ping", "ping_send", CellularCommand::Ping);
    value(ping, "ping_result", "No ping yet.", 16);
    caption(right, "ACTIVITY");
    auto *activity = card(right, 22);
    auto *log      = value(activity, "modem_log", "Connect a module to see activity.", 16);
    lv_obj_set_style_min_height(log, 180, 0);
    lv_obj_set_style_text_line_space(log, 5, 0);
    action(activity, "Clear activity", "clear_activity", CellularCommand::ClearLog);
    note(right,
         "Network checks read the current registration and data session. Use Connect data to enable cellular data.");
}

void CellularView::create_gnss(lv_obj_t *page)
{
    auto *left  = box(page, LV_FLEX_FLOW_COLUMN, 18);
    auto *right = box(page, LV_FLEX_FLOW_COLUMN, 18);
    columns_.push_back(left);
    columns_.push_back(right);
    auto *position = card(left, 26);
    label(position, icon_location, 36, color_accent);
    value(position, "gnss_status", "Location is off", 28);
    note(position, "GNSS positioning");
    divider(position);
    caption(position, "LATITUDE");
    value(position, "latitude", "—", 36);
    caption(position, "LONGITUDE");
    value(position, "longitude", "—", 36);
    action(position, "Start location", "gnss_start", CellularCommand::StartGnss, true);
    action(position, "Stop location", "gnss_stop", CellularCommand::StopGnss);
    note(left, "For the best fix, connect a GNSS antenna and move into an open area with a clear view of the sky.");
    caption(left, "SKY VIEW");
    auto *sky_card = card(left, 22);
    lv_obj_set_flex_align(sky_card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    sky_plot_ = lv_obj_create(sky_card);
    named(sky_plot_, "gnss_sky");
    lv_obj_remove_style_all(sky_plot_);
    lv_obj_set_size(sky_plot_, 216, 216);
    lv_obj_remove_flag(sky_plot_, LV_OBJ_FLAG_SCROLLABLE);
    // This bounded polar diagram uses elevation as radius and azimuth clockwise from north.
    for (int diameter : {180, 120, 60}) {
        auto *ring = lv_obj_create(sky_plot_);
        lv_obj_remove_style_all(ring);
        lv_obj_set_size(ring, diameter, diameter);
        lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(ring, 1, 0);
        lv_obj_set_style_border_color(ring, lv_color_hex(color_border), 0);
        lv_obj_center(ring);
    }
    const char *directions[]  = {"N", "E", "S", "W"};
    const lv_align_t aligns[] = {LV_ALIGN_TOP_MID, LV_ALIGN_RIGHT_MID, LV_ALIGN_BOTTOM_MID, LV_ALIGN_LEFT_MID};
    for (size_t i = 0; i < 4; ++i) lv_obj_align(label(sky_plot_, directions[i], 12, color_secondary), aligns[i], 0, 0);
    for (auto &dot : sky_dots_) {
        dot = label(sky_plot_, "", 12, color_container_background);
        lv_obj_set_size(dot, 22, 22);
        lv_obj_set_style_text_align(dot, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_pad_top(dot, 3, 0);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_add_flag(dot, LV_OBJ_FLAG_HIDDEN);
    }
    note(sky_card, "Center = overhead · outer ring = horizon");
    caption(right, "SATELLITE DETAILS");
    auto *details = card(right, 22);
    value(row(details, "Satellites"), "satellites", "—", 22);
    divider(details);
    value(row(details, "Altitude"), "altitude", "—", 22);
    divider(details);
    value(row(details, "HDOP"), "hdop", "—", 22);
    divider(details);
    value(row(details, "UTC"), "gnss_utc", "—", 18);
    action(details, "Refresh location", "gnss_refresh", CellularCommand::RefreshGnss);
    caption(right, "SIGNAL QUALITY");
    auto *sky = card(right, 22);
    value(sky, "satellite_signals", "Satellite signal details appear when available.", 16);
    note(sky, "C/N0 measures satellite signal strength. A higher value usually means a clearer signal.");
    caption(right, "NMEA FEED");
    auto *nmea = card(right, 22);
    value(nmea, "nmea_feed", "NMEA sentences appear while location is running.", 14);
}

void CellularView::update_state()
{
    const auto &s = view_model_.state();
    auto put      = [this](const char *key, const std::string &text) { set_text(values_.at(key), text); };
    set_text(mode_, s.demo ? "DEMO" : "LIVE");
    lv_obj_set_style_text_color(mode_, lv_color_hex(s.demo ? color_warning : color_success), 0);
    lv_obj_set_style_bg_color(mode_, lv_color_hex(s.demo ? color_warning_surface : color_success_surface), 0);
    put("connection_badge", s.connected ? (s.registered ? "●  Connected" : "●  Module online") : "○  Not connected");
    lv_obj_set_style_text_color(values_["connection_badge"],
                                lv_color_hex(s.connected ? color_success : color_secondary), 0);
    put("operator_name", s.operator_name);
    put("signal_strength", s.rsrp_dbm ? std::to_string(*s.rsrp_dbm) : "—");
    char quality[32];
    if (s.rsrq_db) std::snprintf(quality, sizeof(quality), "%.1f", *s.rsrq_db);
    put("rsrq_value", s.rsrq_db ? quality : "—");
    put("signal_description", !s.rsrp_dbm           ? "Signal not measured"
                              : *s.rsrp_dbm >= -90  ? "Strong signal"
                              : *s.rsrp_dbm >= -105 ? "Good signal"
                              : *s.rsrp_dbm >= -115 ? "Fair signal"
                                                    : "Weak signal");
    lv_bar_set_value(signal_quality_, s.rsrp_dbm.value_or(-140), LV_ANIM_OFF);
    put("cell_plmn", s.mcc == "—" && s.mnc == "—" ? "—" : s.mcc + " / " + s.mnc);
    put("cell_tac", s.tracking_area_code);
    put("cell_id", s.cell_id);
    put("cell_pci", s.physical_cell_id ? std::to_string(*s.physical_cell_id) : "—");
    put("cell_earfcn", s.earfcn ? std::to_string(*s.earfcn) : "—");
    put("cell_band", s.lte_band ? "Band " + std::to_string(*s.lte_band) : "—");
    const size_t samples = std::min<size_t>(60, s.rsrp_history.size());
    put("signal_samples", std::to_string(samples) + " / 60 readings");
    const size_t points = std::max<size_t>(2, samples);
    lv_chart_set_point_count(signal_chart_, static_cast<uint32_t>(points));
    for (size_t i = 0; i < points; ++i) {
        const auto offset = points - samples;
        const int reading =
            i < offset ? LV_CHART_POINT_NONE : s.rsrp_history[s.rsrp_history.size() - samples + i - offset];
        lv_chart_set_series_value_by_id(signal_chart_, signal_series_, static_cast<uint32_t>(i), reading);
    }
    lv_chart_refresh(signal_chart_);
    put("overview_sim", s.sim_ready ? "Ready" : "Not ready");
    put("overview_network", s.registered ? "Registered" : "Offline");
    put("overview_data", s.packet_attached ? "Attached" : "Inactive");
    put("serial_port", s.port);
    put("firmware", s.firmware);
    put("network_type", s.technology);
    put("overview_registration", s.registration);
    put("registration", s.registration);
    put("overview_ip", s.ip);
    put("ip", s.ip);
    put("overview_apn", s.apn);
    if (s.battery_percent >= 0) {
        put("device_battery", std::to_string(s.battery_percent) + "%" +
                                  (s.battery_charging ? " · charging" : ""));
    } else {
        put("device_battery", "Unavailable");
    }
    put("apn", s.apn);
    put("mode_hint", s.demo ? "Demo mode uses sample data. Connect a module in live mode for real measurements."
                            : "Live measurements from your connected cellular module.");
    put("sim_status", s.sim_ready ? "Ready" : "Not ready");
    put("imei", s.imei);
    put("iccid", s.iccid);
    put("imsi", s.imsi);
    put("packet_service", s.packet_attached ? "Attached" : "Detached");
    put("pdp_status", s.pdp_active ? "Active" : "Inactive");
    put("ping_result", s.ping_result.empty() ? "No ping yet." : s.ping_result);
    put("nmea_feed", s.nmea.empty() ? "NMEA sentences appear while location is running." : s.nmea);
    put("modem_log", s.log.empty() ? "No activity yet." : s.log);
    put("gnss_status", s.gnss_fix ? "Location found" : s.gnss_running ? "Finding your location…" : "Location is off");
    char buffer[128];
    std::snprintf(buffer, sizeof(buffer), "%.6f°", s.latitude);
    put("latitude", s.gnss_fix ? buffer : "—");
    std::snprintf(buffer, sizeof(buffer), "%.6f°", s.longitude);
    put("longitude", s.gnss_fix ? buffer : "—");
    for (size_t i = 0; i < sky_dots_.size(); ++i) {
        auto *dot = sky_dots_[i];
        if (!s.gnss_running || i >= s.sky.size()) {
            lv_obj_add_flag(dot, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        const auto &sat     = s.sky[i];
        const double angle  = sat.azimuth * 3.14159265358979323846 / 180.0;
        const double radius = 85.0 * (90 - std::clamp(sat.elevation, 0, 90)) / 90.0;
        lv_obj_set_pos(dot, 97 + static_cast<int>(radius * std::sin(angle)),
                       97 - static_cast<int>(radius * std::cos(angle)));
        lv_label_set_text_fmt(dot, "%d", sat.id);
        lv_obj_set_style_bg_color(dot, lv_color_hex(sat.cn0 >= 30 ? color_success : color_secondary), 0);
        lv_obj_remove_flag(dot, LV_OBJ_FLAG_HIDDEN);
    }
    put("satellites", s.gnss_running ? std::to_string(s.satellites) : "—");
    std::snprintf(buffer, sizeof(buffer), "%.1f m", s.altitude);
    put("altitude", s.gnss_fix ? buffer : "—");
    std::snprintf(buffer, sizeof(buffer), "%.1f", s.hdop);
    put("hdop", s.gnss_fix ? buffer : "—");
    put("gnss_utc", s.gnss_running ? s.utc : "—");
    std::string satellites;
    for (const auto &sat : s.sky) {
        std::snprintf(buffer, sizeof(buffer), "PRN %02d    %d dB-Hz    %d° elevation\n", sat.id, sat.cn0,
                      sat.elevation);
        satellites += buffer;
    }
    if (!s.gnss_running) satellites.clear();
    if (!satellites.empty()) satellites.pop_back();
    put("satellite_signals", satellites.empty() ? "Satellite signal details appear when available." : satellites);
    set_text(feedback_, s.error.empty() ? s.status : s.error);
    lv_obj_set_style_text_color(feedback_, lv_color_hex(s.error.empty() ? color_secondary : color_danger), 0);
    for (auto *button : command_buttons_) {
        if (s.busy)
            lv_obj_add_state(button, LV_STATE_DISABLED);
        else
            lv_obj_remove_state(button, LV_STATE_DISABLED);
    }
}

void CellularView::update_navigation()
{
    const auto current = static_cast<size_t>(view_model_.selected_tab());
    for (size_t i = 0; i < pages_.size(); ++i) {
        if (i == current)
            lv_obj_remove_flag(pages_[i], LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_add_flag(pages_[i], LV_OBJ_FLAG_HIDDEN);
        for (uint32_t j = 0; j < lv_obj_get_child_count(tabs_[i]); ++j)
            lv_obj_set_style_text_color(lv_obj_get_child(tabs_[i], j),
                                        lv_color_hex(i == current ? color_accent : color_secondary), 0);
    }
    set_text(title_, titles[current]);
    set_text(subtitle_, subtitles[current]);
    hide_keyboard();
    lv_obj_scroll_to_y(body_, 0, LV_ANIM_OFF);
}

void CellularView::apply_layout()
{
    if (!surface_ || !keyboard_ || layout_active_) return;
    layout_active_     = true;
    const int width    = lv_obj_get_content_width(surface_);
    const int height   = lv_obj_get_content_height(surface_);
    const bool wide    = width >= 840;
    const bool compact = width < 420;
    auto *heading      = lv_obj_find_by_name(header_, "app_heading");
    lv_obj_set_flex_flow(header_, compact ? LV_FLEX_FLOW_ROW_WRAP : LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(header_, compact ? LV_FLEX_ALIGN_END : LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(header_, compact ? 4 : 12, 0);
    lv_obj_set_width(heading, compact ? LV_PCT(100) : 0);
    lv_obj_set_flex_grow(heading, compact ? 0 : 1);
    lv_obj_move_to_index(heading, compact ? 2 : 0);
    if (auto *hero = lv_obj_find_by_name(surface_, "connection_card")) {
        lv_obj_set_style_pad_all(hero, wide ? 20 : 26, 0);
        lv_obj_set_style_pad_row(hero, wide ? 8 : 16, 0);
    }
    lv_obj_set_style_pad_hor(body_, compact ? 14 : 24, 0);
    lv_obj_set_style_pad_hor(header_, compact ? 18 : 28, 0);
    lv_obj_set_style_pad_top(header_, height < 650 ? 12 : 24, 0);
    lv_obj_set_style_pad_bottom(header_, height < 650 ? 12 : 20, 0);
    if (height < 650)
        lv_obj_add_flag(subtitle_, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_remove_flag(subtitle_, LV_OBJ_FLAG_HIDDEN);
    for (auto *page : pages_) lv_obj_set_flex_flow(page, wide ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);
    for (auto *column : columns_) {
        lv_obj_set_width(column, wide ? 0 : LV_PCT(100));
        lv_obj_set_flex_grow(column, wide ? 1 : 0);
    }
    lv_obj_set_height(keyboard_, height < 650 ? 190 : 270);
    lv_obj_set_style_pad_bottom(navigation_, height < 650 ? 8 : 18, 0);
    layout_active_ = false;
}

CellularFields CellularView::fields() const
{
    CellularFields f;
    const auto text = [this](const char *key) { return std::string(lv_textarea_get_text(inputs_.at(key))); };
    f.apn           = text("apn_input");
    f.ping_host     = text("ping_host");
    return f;
}
void CellularView::action_event(lv_event_t *event)
{
    auto &a      = *static_cast<Action *>(lv_event_get_user_data(event));
    auto command = a.command;
    a.view->hide_keyboard();
    a.view->view_model_.execute(command, a.view->fields());
}
void CellularView::navigation_event(lv_event_t *event)
{
    auto &nav = *static_cast<Navigation *>(lv_event_get_user_data(event));
    nav.view->view_model_.select_tab(nav.tab);
}
void CellularView::input_event(lv_event_t *event)
{
    auto *self = static_cast<CellularView *>(lv_event_get_user_data(event));
    lv_keyboard_set_textarea(self->keyboard_, lv_event_get_target_obj(event));
    lv_obj_remove_flag(self->keyboard_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(self->navigation_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_update_layout(self->surface_);
    lv_obj_scroll_to_view_recursive(lv_event_get_target_obj(event), LV_ANIM_OFF);
}
void CellularView::keyboard_event(lv_event_t *event)
{
    static_cast<CellularView *>(lv_event_get_user_data(event))->hide_keyboard();
}
void CellularView::hide_keyboard()
{
    if (!keyboard_) return;
    lv_keyboard_set_textarea(keyboard_, nullptr);
    lv_obj_add_flag(keyboard_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(navigation_, LV_OBJ_FLAG_HIDDEN);
}
void CellularView::size_event(lv_event_t *event)
{
    static_cast<CellularView *>(lv_event_get_user_data(event))->apply_layout();
}
void CellularView::state_changed(lv_observer_t *observer, lv_subject_t *)
{
    static_cast<CellularView *>(lv_observer_get_user_data(observer))->update_state();
}
void CellularView::navigation_changed(lv_observer_t *observer, lv_subject_t *)
{
    static_cast<CellularView *>(lv_observer_get_user_data(observer))->update_navigation();
}
void CellularView::destroy() noexcept
{
    at_log_view_.reset();
    if (surface_) lv_obj_delete(surface_);
    surface_ = header_ = title_ = subtitle_ = mode_ = body_ = navigation_ = feedback_ = keyboard_ = nullptr;
    sky_plot_                                                                                     = nullptr;
    signal_chart_ = signal_quality_ = nullptr;
    signal_series_                  = nullptr;
    sky_dots_.fill(nullptr);
    pages_.fill(nullptr);
    tabs_.fill(nullptr);
    actions_.clear();
    values_.clear();
    inputs_.clear();
    columns_.clear();
    command_buttons_.clear();
}
