#ifndef LILYGO_UI_TEMPLATE_COMPONENTS_HPP
#define LILYGO_UI_TEMPLATE_COMPONENTS_HPP

#include <lvgl.h>

#include <cstdint>

namespace components {

inline constexpr std::uint32_t color_page_background      = 0xf2f2f7;
inline constexpr std::uint32_t color_container_background = 0xffffff;
inline constexpr std::uint32_t color_container_title      = 0x1a1a1a;
inline constexpr std::uint32_t color_text                 = 0x000000;
inline constexpr std::uint32_t color_border               = 0xd8dde3;
inline constexpr std::uint32_t color_action               = 0x20262d;
// Cellular semantic accents (opaque): navigation/actions, healthy connection,
// secondary text, quiet separators, and tinted icon/status surfaces.
inline constexpr std::uint32_t color_accent          = 0x007aff;
inline constexpr std::uint32_t color_success         = 0x248a3d;
inline constexpr std::uint32_t color_secondary       = 0x737780;
inline constexpr std::uint32_t color_separator       = 0xeeeef2;
inline constexpr std::uint32_t color_success_surface = 0xeaf7ef;
inline constexpr std::uint32_t color_accent_surface  = 0xeaf3ff;
inline constexpr std::uint32_t color_warning         = 0xb86e00;
inline constexpr std::uint32_t color_warning_surface = 0xfff4df;
inline constexpr std::uint32_t color_danger          = 0xff3b30;

lv_obj_t *create_page(lv_obj_t *parent);
lv_obj_t *create_header(lv_obj_t *parent, const char *title);
lv_obj_t *create_card(lv_obj_t *parent);
lv_obj_t *create_button(lv_obj_t *parent, const char *text, lv_event_cb_t callback, void *user_data);

}  // namespace components

#endif
