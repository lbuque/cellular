#include "app.hpp"

#include <cm0/typography.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr int kPartialRows = 80;
std::vector<lv_color32_t> framebuffer;
int display_width     = 0;
int display_height    = 0;
lv_display_t *display = nullptr;
lv_obj_t *root        = nullptr;

void flush_display(lv_display_t *target, const lv_area_t *area, std::uint8_t *pixels)
{
    const int width    = area->x2 - area->x1 + 1;
    const auto *source = reinterpret_cast<const lv_color32_t *>(pixels);
    assert(area->x1 >= 0 && area->y1 >= 0 && area->x2 < display_width && area->y2 < display_height);
    for (int y = area->y1; y <= area->y2; ++y) {
        const auto source_offset = static_cast<std::size_t>(y - area->y1) * static_cast<std::size_t>(width);
        const auto destination_offset =
            static_cast<std::size_t>(y) * static_cast<std::size_t>(display_width) + static_cast<std::size_t>(area->x1);
        std::copy_n(source + source_offset, width, framebuffer.begin() + destination_offset);
    }
    lv_display_flush_ready(target);
}

lv_obj_t *object(const char *name)
{
    auto *result = lv_obj_find_by_name(root, name);
    if (!result) std::cerr << "Missing UI object: " << name << '\n';
    assert(result);
    return result;
}

std::string label_text(const char *name)
{
    return lv_label_get_text(object(name));
}

lv_area_t bounds(lv_obj_t *obj)
{
    lv_area_t result;
    lv_obj_get_coords(obj, &result);
    return result;
}

void assert_inside(lv_obj_t *child, lv_obj_t *parent, const char *name)
{
    const auto a      = bounds(child);
    const auto b      = bounds(parent);
    const bool inside = a.x1 >= b.x1 && a.y1 >= b.y1 && a.x2 <= b.x2 && a.y2 <= b.y2;
    if (!inside)
        std::cerr << name << " outside parent: " << a.x1 << ',' << a.y1 << '-' << a.x2 << ',' << a.y2 << " parent "
                  << b.x1 << ',' << b.y1 << '-' << b.x2 << ',' << b.y2 << '\n';
    assert(inside);
}

void check_shell()
{
    lv_obj_update_layout(root);
    auto *surface    = object("app_surface");
    auto *header     = object("app_header");
    auto *content    = object("page_content");
    auto *status     = object("operation_status");
    auto *navigation = object("tab_bar");
    assert_inside(surface, root, "surface");
    assert_inside(header, surface, "header");
    assert_inside(content, surface, "content");
    assert_inside(status, surface, "operation status");
    assert_inside(navigation, surface, "tab bar");
    assert_inside(object("app_title"), header, "page title");
    assert_inside(object("app_title"), lv_obj_get_parent(object("app_title")), "title heading");
    assert_inside(object("connection_mode"), header, "mode badge");
    assert(bounds(header).y2 < bounds(content).y1);
    assert(bounds(content).y2 < bounds(status).y1);
    assert(bounds(status).y2 < bounds(navigation).y1);
    assert(lv_obj_get_height(content) >= 60);
    assert(!lv_obj_has_flag(navigation, LV_OBJ_FLAG_HIDDEN));
    assert(lv_obj_has_flag(object("input_keyboard"), LV_OBJ_FLAG_HIDDEN));
    const std::array<const char *, 3> names = {"tab_overview", "tab_modem", "tab_gnss"};
    assert(lv_obj_get_child_count(navigation) == names.size());
    assert(!lv_obj_find_by_name(root, "tab_http"));
    assert(!lv_obj_find_by_name(root, "tab_mqtt"));
    int previous_right = -1;
    for (const auto *name : names) {
        auto *tab = object(name);
        assert_inside(tab, navigation, name);
        assert(lv_obj_get_width(tab) >= 44 && lv_obj_get_height(tab) >= 44);
        assert(bounds(tab).x1 > previous_right);
        previous_right = bounds(tab).x2;
    }
}

void pump()
{
    lv_tick_inc(25);
    lv_timer_handler();
}

void finish_command(bool expect_success = true)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (lv_obj_has_state(object("refresh_connection"), LV_STATE_DISABLED) &&
           std::chrono::steady_clock::now() < deadline) {
        pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    assert(!lv_obj_has_state(object("refresh_connection"), LV_STATE_DISABLED));
    if (expect_success) {
        assert(label_text("operation_status") == "Demo · monitoring");
    } else {
        assert(!label_text("operation_status").empty());
        assert(label_text("operation_status") != "Working…");
        assert(
            lv_color_eq(lv_obj_get_style_text_color(object("operation_status"), LV_PART_MAIN), lv_color_hex(0xff3b30)));
    }
    lv_obj_update_layout(root);
}

void select_tab(std::size_t index)
{
    const std::array<const char *, 3> tabs   = {"tab_overview", "tab_modem", "tab_gnss"};
    const std::array<const char *, 3> pages  = {"page_overview", "page_modem", "page_gnss"};
    const std::array<const char *, 3> titles = {"Cellular", "Modem", "Location"};
    assert(index < tabs.size());
    lv_obj_send_event(object(tabs[index]), LV_EVENT_CLICKED, nullptr);
    lv_obj_update_layout(root);
    assert(label_text("app_title") == titles[index]);
    for (std::size_t i = 0; i < pages.size(); ++i)
        assert(lv_obj_has_flag(object(pages[i]), LV_OBJ_FLAG_HIDDEN) == (i != index));
    check_shell();
}

void click_action(const char *name, bool expect_success = true)
{
    auto *button = object(name);
    assert(!lv_obj_has_state(button, LV_STATE_DISABLED));
    lv_obj_scroll_to_view_recursive(button, LV_ANIM_OFF);
    lv_obj_update_layout(root);
    assert_inside(button, object("page_content"), name);
    assert(lv_obj_get_width(button) >= 44 && lv_obj_get_height(button) >= 44);
    lv_obj_send_event(button, LV_EVENT_CLICKED, nullptr);
    finish_command(expect_success);
}

void edit_field(const char *name, const char *text)
{
    auto *field = object(name);
    lv_obj_send_event(field, LV_EVENT_FOCUSED, nullptr);
    auto *keyboard = object("input_keyboard");
    assert(!lv_obj_has_flag(keyboard, LV_OBJ_FLAG_HIDDEN));
    assert(lv_keyboard_get_textarea(keyboard) == field);
    lv_textarea_set_text(field, text);
    lv_obj_send_event(keyboard, LV_EVENT_READY, nullptr);
    assert(lv_obj_has_flag(keyboard, LV_OBJ_FLAG_HIDDEN));
    assert(std::string(lv_textarea_get_text(field)) == text);
    check_shell();
}

void capture(const std::string &path, bool reset_scroll = true)
{
    if (reset_scroll) lv_obj_scroll_to_y(object("page_content"), 0, LV_ANIM_OFF);
    lv_obj_update_layout(root);
    check_shell();
    // Let button state transitions finish before recording the settled UI.
    lv_tick_inc(250);
    lv_timer_handler();
    lv_refr_now(display);
    const auto &first = framebuffer.front();
    assert(std::any_of(framebuffer.cbegin() + 1, framebuffer.cend(), [&first](const auto &pixel) {
        return pixel.red != first.red || pixel.green != first.green || pixel.blue != first.blue;
    }));
    std::ofstream file(path, std::ios::binary);
    assert(file);
    file << "P6\n" << display_width << ' ' << display_height << "\n255\n";
    for (const auto &pixel : framebuffer) {
        file.put(static_cast<char>(pixel.red));
        file.put(static_cast<char>(pixel.green));
        file.put(static_cast<char>(pixel.blue));
    }
    assert(file.good());
}

std::string page_path(const std::string &base, const char *page)
{
    const auto extension = base.find_last_of('.');
    return base.substr(0, extension) + '-' + page + ".ppm";
}

void resize_display(int width, int height)
{
    display_width  = width;
    display_height = height;
    framebuffer.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), {});
    lv_display_set_resolution(display, width, height);
    lv_obj_update_layout(root);
}

std::size_t signal_history_points()
{
    auto *chart = object("signal_chart");
    assert(lv_obj_check_type(chart, &lv_chart_class));
    auto *series = lv_chart_get_series_next(chart, nullptr);
    assert(series);
    const auto *points = lv_chart_get_series_y_array(chart, series);
    assert(points);
    std::size_t samples = 0;
    for (std::uint32_t i = 0; i < lv_chart_get_point_count(chart); ++i) {
        if (points[i] != LV_CHART_POINT_NONE) {
            assert(points[i] >= -156 && points[i] <= -30);
            ++samples;
        }
    }
    assert(samples <= 60);
    return samples;
}

}  // namespace

int main(int argc, char **argv)
{
    assert(argc == 4);
    const int width  = std::atoi(argv[1]);
    const int height = std::atoi(argv[2]);
    assert(width >= 320 && height >= 240);
    // Render tests must remain deterministic on hosts with real serial devices.
    assert(setenv("CELLULAR_DEMO", "1", 1) == 0);
    display_width  = width;
    display_height = height;
    framebuffer.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    std::vector<lv_color32_t> draw_buffer(static_cast<std::size_t>(std::max(width, height)) * kPartialRows);

    lv_init();
    display = lv_display_create(width, height);
    assert(display);
    lv_display_set_buffers(display, draw_buffer.data(), nullptr,
                           static_cast<std::uint32_t>(draw_buffer.size() * sizeof(lv_color32_t)),
                           LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, flush_display);
    lv_display_set_default(display);
    root = lv_screen_active();
    cm0_app_context_t context{};
    context.root           = root;
    const auto *descriptor = cm0_app_get_descriptor();
    descriptor->open(&context);
    finish_command();
    check_shell();

    auto *surface = object("app_surface");
    assert(lv_color_eq(lv_obj_get_style_bg_color(surface, LV_PART_MAIN), lv_color_hex(0xf2f2f7)));
    assert(lv_obj_get_style_bg_opa(surface, LV_PART_MAIN) == LV_OPA_COVER);
    assert(lv_obj_get_style_bg_grad_dir(surface, LV_PART_MAIN) == LV_GRAD_DIR_NONE);
    assert(lv_color_eq(lv_obj_get_style_bg_color(object("connection_card"), LV_PART_MAIN), lv_color_hex(0xffffff)));
    assert(lv_color_eq(lv_obj_get_style_bg_color(object("refresh_connection"), LV_PART_MAIN), lv_color_hex(0x20262d)));
    assert(label_text("connection_mode") == "DEMO");
    assert(label_text("overview_sim") == "Ready");
    assert(label_text("overview_network") == "Registered");
    assert(label_text("signal_strength") != "—");
    click_action("refresh_connection");
    assert(label_text("rsrq_value") != "—");
    for (const auto *name : {"cell_plmn", "cell_tac", "cell_id", "cell_pci", "cell_earfcn", "cell_band"})
        assert(label_text(name) != "—");
    const auto initial_samples = signal_history_points();
    const auto sample_caption  = label_text("signal_samples");
    assert(initial_samples > 0);
    for (int sample = 0; sample < 6; ++sample) {
        lv_tick_inc(5000);
        pump();
        finish_command();
    }
    assert(signal_history_points() > initial_samples);
    assert(label_text("signal_samples") != sample_caption);
    capture(argv[3]);

    select_tab(1);
    click_action("check_sim");
    click_action("check_network");
    assert(label_text("sim_status") == "Ready");
    assert(label_text("imei") != "—");
    assert(label_text("modem_log").find("OK") != std::string::npos);
    click_action("data_disconnect");
    assert(label_text("pdp_status") == "Inactive");
    assert(label_text("ip") == "—");
    const char *custom_apn = "cellular.ui-test.apn";
    edit_field("apn_input", custom_apn);
    click_action("apn_apply");
    assert(label_text("apn") == custom_apn);
    assert(label_text("overview_apn") == custom_apn);
    click_action("data_connect");
    assert(label_text("pdp_status") == "Active");
    assert(label_text("ip") != "—");
    // An invalid custom host detects accidental use of the model's default host.
    edit_field("ping_host", "invalid/host");
    click_action("ping_send", false);
    assert(label_text("operation_status") == "Enter a valid ping hostname or IPv4 address.");
    check_shell();
    edit_field("ping_host", "example.com");
    click_action("ping_send");
    assert(label_text("ping_result").find("3 received") != std::string::npos);
    capture(page_path(argv[3], "modem"));

    select_tab(2);
    click_action("gnss_start");
    assert(label_text("gnss_status") == "Location found");
    assert(label_text("latitude") != "—");
    assert(label_text("longitude") != "—");
    assert(label_text("satellites") != "0");
    click_action("gnss_refresh");
    auto *sky = object("gnss_sky");
    assert_inside(sky, lv_obj_get_parent(sky), "GNSS sky diagram");
    for (std::uint32_t i = 0; i < lv_obj_get_child_count(sky); ++i) {
        auto *child = lv_obj_get_child(sky, i);
        if (!lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN)) assert_inside(child, sky, "GNSS sky marker");
    }
    capture(page_path(argv[3], "gnss"));
    lv_obj_scroll_to_view_recursive(sky, LV_ANIM_OFF);
    lv_obj_update_layout(root);
    assert_inside(sky, object("page_content"), "GNSS sky visibility");
    capture(page_path(argv[3], "sky"), false);

    // Resize the same view while editing: preserve objects, focus, form data and modem state.
    select_tab(1);
    auto *apn_input = object("apn_input");
    lv_obj_send_event(apn_input, LV_EVENT_FOCUSED, nullptr);
    assert(lv_keyboard_get_textarea(object("input_keyboard")) == apn_input);
    const auto ping_result = label_text("ping_result");
    resize_display(height, width);
    assert(object("app_surface") == surface);
    assert(object("apn_input") == apn_input);
    assert(lv_keyboard_get_textarea(object("input_keyboard")) == apn_input);
    assert(std::string(lv_textarea_get_text(apn_input)) == custom_apn);
    assert(std::string(lv_textarea_get_text(object("ping_host"))) == "example.com");
    assert(label_text("apn") == custom_apn);
    assert(label_text("ping_result") == ping_result);
    assert(label_text("pdp_status") == "Active");
    lv_obj_send_event(object("input_keyboard"), LV_EVENT_CANCEL, nullptr);
    check_shell();
    click_action("ping_send");
    select_tab(2);
    assert(label_text("gnss_status") == "Location found");
    click_action("gnss_stop");
    assert(label_text("gnss_status") == "Location is off");
    resize_display(width, height);
    select_tab(0);

    descriptor->close();
    descriptor->close();
    assert(!lv_obj_find_by_name(root, "app_surface"));
    pump();
    descriptor->open(&context);
    finish_command();
    check_shell();
    descriptor->close();
    assert(!lv_obj_find_by_name(root, "app_surface"));

    // A real backend failure must remain visible, with no simulated success data.
    assert(setenv("CELLULAR_DEMO", "0", 1) == 0);
    assert(setenv("CELLULAR_PORT", "/dev/lilygo-cellular-test-no-device", 1) == 0);
    descriptor->open(&context);
    finish_command(false);
    assert(label_text("connection_mode") == "LIVE");
    assert(label_text("connection_badge").find("Not connected") != std::string::npos);
    assert(label_text("signal_strength") == "—");
    assert(label_text("operation_status").find("Cannot open") != std::string::npos);
    check_shell();
    capture(page_path(argv[3], "error"));
    descriptor->close();
    lv_display_delete(display);
    lilygo_ui_fonts_deinit();
    lv_deinit();
    return 0;
}
