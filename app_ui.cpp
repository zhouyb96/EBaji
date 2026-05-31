#include "app_ui.h"
#include "clock_page.h"
#include "settings.h"
#include "pet_page.h"
#include "cyber_tank_page.h"
#include "weather_page.h"
#include "ble_hid_remote.h"
#include "bsp_lvgl_port.h"
#include "./src/port_bsp/axp2101_bsp.h"
#include "net_time.h"
#include <Arduino.h>

LV_IMAGE_DECLARE(wifi);
LV_IMAGE_DECLARE(wifi_enable);
LV_IMAGE_DECLARE(bt);
LV_IMAGE_DECLARE(bt_enable);

static const int SCREEN_W = 480;
static const int SCREEN_H = 480;
static const int PULL_ZONE_H = 56;

static lv_obj_t * status_panel = nullptr;
static lv_obj_t * wifi_button = nullptr;
static lv_obj_t * bt_button = nullptr;
static lv_obj_t * wifi_icon = nullptr;
static lv_obj_t * bt_icon = nullptr;
static lv_obj_t * tileview = nullptr;
static lv_obj_t * tile_weather = nullptr;
static lv_obj_t * tile_clock = nullptr;
static lv_obj_t * tile_pet = nullptr;
static lv_obj_t * tile_cyber = nullptr;
static lv_obj_t * tile_settings = nullptr;
static lv_obj_t * pull_zone = nullptr;
static lv_obj_t * battery_bar = nullptr;
static lv_obj_t * battery_label = nullptr;
static lv_obj_t * charge_label = nullptr;
static lv_obj_t * brightness_slider = nullptr;
static lv_obj_t * brightness_value_label = nullptr;
static lv_timer_t * status_refresh_timer = nullptr;

static bool wifi_enabled = false;
static bool bt_enabled = false;
static bool panel_open = false;

static int gesture_start_x = 0;
static int gesture_start_y = 0;
static int gesture_current_x = 0;
static int gesture_current_y = 0;
static bool gesture_active = false;
static bool pet_page_built = false;
static bool cyber_page_built = false;
static lv_timer_t * lazy_cyber_timer = nullptr;

static void update_status_buttons(void);

static void lazy_create_cyber_cb(lv_timer_t * t)
{
    LV_UNUSED(t);
    lazy_cyber_timer = nullptr;
    if(!cyber_page_built && tile_cyber) {
        Serial.println("[ui] lazy load cyber tank page");
        create_cyber_tank_page(tile_cyber);
        cyber_page_built = true;
    }
    lv_obj_t * active = tileview ? lv_tileview_get_tile_active(tileview) : nullptr;
    cyber_tank_page_set_active(active == tile_cyber);
}

static void request_lazy_cyber(void)
{
    if(cyber_page_built || lazy_cyber_timer) return;
    lazy_cyber_timer = lv_timer_create(lazy_create_cyber_cb, 80, NULL);
    lv_timer_set_repeat_count(lazy_cyber_timer, 1);
}

static void sync_lazy_tile_state(void)
{
    if(!tileview) {
        weather_page_set_active(false);
        pet_page_set_active(false);
        cyber_tank_page_set_active(false);
        return;
    }

    lv_obj_t * active = lv_tileview_get_tile_active(tileview);
    const bool on_weather = (tile_weather && active == tile_weather);
    const bool on_pet = (tile_pet && active == tile_pet);
    const bool on_cyber = (tile_cyber && active == tile_cyber);
    const bool on_settings = (tile_settings && active == tile_settings);

    weather_page_set_active(on_weather);

    if(tileview) {
        lv_obj_set_scroll_dir(tileview, LV_DIR_HOR);
    }

    pet_page_set_active(on_pet);

    if(on_cyber && !cyber_page_built) {
        request_lazy_cyber();
    }
    else {
        cyber_tank_page_set_active(on_cyber);
    }
}

static void tileview_changed_cb(lv_event_t * e)
{
    const lv_event_code_t code = lv_event_get_code(e);
    if(code != LV_EVENT_VALUE_CHANGED && code != LV_EVENT_SCROLL_END) return;

    if(code == LV_EVENT_VALUE_CHANGED && tileview) {
        lv_obj_t * active = lv_tileview_get_tile_active(tileview);
        settings_on_tile_active(tile_settings && active == tile_settings);
    }

    sync_lazy_tile_state();
    if(code != LV_EVENT_VALUE_CHANGED) return;

    if(!tileview) return;
    lv_obj_t * active = lv_tileview_get_tile_active(tileview);
    if(active == tile_weather) Serial.println("[ui] page: weather");
    else if(active == tile_clock) Serial.println("[ui] page: clock");
    else if(active == tile_cyber) Serial.println("[ui] page: cyber");
    else if(active == tile_pet) Serial.println("[ui] page: pet");
    else if(active == tile_settings) Serial.println("[ui] page: settings");
}

static void apply_home_tile_cb(lv_timer_t * t)
{
    LV_UNUSED(t);
    if(tileview && tile_clock) {
        lv_tileview_set_tile(tileview, tile_clock, LV_ANIM_OFF);
        sync_lazy_tile_state();
    }
}

static void settings_ui_lock_cb(bool lock)
{
    LV_UNUSED(lock);
    if(!tileview) return;
    lv_obj_add_flag(tileview, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(tileview, LV_DIR_HOR);
}

static void sync_panel_touchable(void)
{
    if(!status_panel) return;
    if(panel_open) {
        lv_obj_clear_flag(status_panel, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(status_panel, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_move_foreground(status_panel);
        if(pull_zone) lv_obj_add_flag(pull_zone, LV_OBJ_FLAG_HIDDEN);
    }
    else {
        lv_obj_clear_flag(status_panel, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(status_panel, LV_OBJ_FLAG_CLICKABLE);
        if(pull_zone) {
            lv_obj_clear_flag(pull_zone, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(pull_zone);
        }
    }
}

static void status_panel_anim_cb(void * var, int32_t v)
{
    lv_obj_set_y((lv_obj_t *)var, v);
}

static void status_panel_anim_completed_cb(lv_anim_t * a)
{
    LV_UNUSED(a);
    sync_panel_touchable();
}

static void refresh_battery_ui(void)
{
    if(!battery_label || !battery_bar) return;

    const int pct = Axp2101_GetBatteryPercent();
    if(pct < 0) {
        lv_label_set_text(battery_label, "--");
        lv_bar_set_value(battery_bar, 0, LV_ANIM_OFF);
        if(charge_label) lv_obj_add_flag(charge_label, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    lv_label_set_text_fmt(battery_label, "%d%%", pct);
    lv_bar_set_value(battery_bar, pct, LV_ANIM_OFF);

    if(charge_label) {
        if(Axp2101_IsCharging()) {
            lv_label_set_text(charge_label, "CHG");
            lv_obj_clear_flag(charge_label, LV_OBJ_FLAG_HIDDEN);
        }
        else {
            lv_obj_add_flag(charge_label, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void brightness_slider_cb(lv_event_t * e)
{
    const lv_event_code_t code = lv_event_get_code(e);
    if(code != LV_EVENT_VALUE_CHANGED && code != LV_EVENT_RELEASED) return;
    if(!brightness_slider) return;

    const int v = lv_slider_get_value(brightness_slider);
    Lcd_SetBacklight((uint8_t)v);
    if(brightness_value_label) {
        lv_label_set_text_fmt(brightness_value_label, "%d%%", v);
    }
    if(code == LV_EVENT_RELEASED) {
        Lcd_SaveBacklight();
    }
}

static void status_refresh_timer_cb(lv_timer_t * t)
{
    LV_UNUSED(t);
    refresh_battery_ui();
    update_status_buttons();
}

static void update_status_buttons(void)
{
    if(wifi_icon) {
        const bool on = net_time_wifi_connected();
        lv_image_set_src(wifi_icon, on ? &wifi_enable : &wifi);
        lv_obj_center(wifi_icon);
    }
    if(bt_icon) {
        const bool on = ble_hid_is_active();
        lv_image_set_src(bt_icon, on ? &bt_enable : &bt);
        lv_obj_center(bt_icon);
    }
}

static void animate_status_panel(bool show)
{
    if(!status_panel) return;

    lv_anim_delete(status_panel, status_panel_anim_cb);

    const int32_t from_y = lv_obj_get_y(status_panel);
    const int32_t to_y = show ? 0 : -SCREEN_H;

    panel_open = show;

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, status_panel);
    lv_anim_set_exec_cb(&a, status_panel_anim_cb);
    lv_anim_set_values(&a, from_y, to_y);
    lv_anim_set_time(&a, 220);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_completed_cb(&a, status_panel_anim_completed_cb);
    lv_anim_start(&a);

    if(show) {
        lv_obj_clear_flag(status_panel, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(status_panel, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_move_foreground(status_panel);
        if(pull_zone) lv_obj_add_flag(pull_zone, LV_OBJ_FLAG_HIDDEN);
    }
}

static void wifi_toggle_cb(lv_event_t * e)
{
    LV_UNUSED(e);
    wifi_enabled = !wifi_enabled;
    Serial.printf("[UI] WiFi toggle -> %s\n", wifi_enabled ? "ON" : "OFF");
    Serial.flush();
    net_time_set_wifi_enabled(wifi_enabled);
    update_status_buttons();
}

static void bt_toggle_cb(lv_event_t * e)
{
    LV_UNUSED(e);
    bt_enabled = !bt_enabled;
    if(bt_enabled) {
        if(!ble_hid_begin()) {
            bt_enabled = false;
        }
    }
    else {
        ble_hid_end();
    }
    update_status_buttons();
}

static void handle_drag_release(void)
{
    int delta_x = gesture_current_x - gesture_start_x;
    int delta_y = gesture_current_y - gesture_start_y;

    if(panel_open) {
        if(delta_y < -40 && abs(delta_y) > abs(delta_x)) {
            animate_status_panel(false);
        }
        return;
    }

    /* 横向滑动交给 tileview；仅顶部区域下拉打开状态面板 */
    if(gesture_start_y < PULL_ZONE_H && delta_y > 50 && abs(delta_y) > abs(delta_x)) {
        animate_status_panel(true);
    }
}

static void pull_gesture_cb(lv_event_t * e)
{
    const lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t * indev = lv_event_get_indev(e);
    if(!indev) return;

    if(code == LV_EVENT_PRESSED) {
        lv_point_t p;
        lv_indev_get_point(indev, &p);
        gesture_start_x = p.x;
        gesture_start_y = p.y;
        gesture_current_x = p.x;
        gesture_current_y = p.y;
        gesture_active = true;
    }
    else if(code == LV_EVENT_PRESSING) {
        if(!gesture_active) return;
        lv_point_t p;
        lv_indev_get_point(indev, &p);
        gesture_current_x = p.x;
        gesture_current_y = p.y;
    }
    else if(code == LV_EVENT_RELEASED) {
        if(!gesture_active) return;
        handle_drag_release();
        gesture_active = false;
    }
}

static void create_status_panel(lv_obj_t * scr)
{
    status_panel = lv_obj_create(scr);
    lv_obj_set_size(status_panel, SCREEN_W, SCREEN_H);
    lv_obj_set_pos(status_panel, 0, -SCREEN_H);
    lv_obj_set_style_bg_color(status_panel, lv_color_hex(0x111111), 0);
    lv_obj_set_style_bg_opa(status_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(status_panel, 0, 0);
    /* 滑动时阴影易闪烁，关闭 */
    lv_obj_set_style_shadow_width(status_panel, 0, 0);

    lv_obj_add_event_cb(status_panel, pull_gesture_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(status_panel, pull_gesture_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(status_panel, pull_gesture_cb, LV_EVENT_RELEASED, NULL);

    lv_obj_t * title = lv_label_create(status_panel);
    lv_label_set_text(title, "Status");
    lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 24, 16);

    /* 电量 */
    battery_bar = lv_bar_create(status_panel);
    lv_obj_set_size(battery_bar, 120, 14);
    lv_obj_align(battery_bar, LV_ALIGN_TOP_RIGHT, -24, 22);
    lv_bar_set_range(battery_bar, 0, 100);
    lv_obj_set_style_bg_color(battery_bar, lv_color_hex(0x333333), LV_PART_MAIN);
    lv_obj_set_style_bg_color(battery_bar, lv_color_hex(0x4CAF50), LV_PART_INDICATOR);

    battery_label = lv_label_create(status_panel);
    lv_obj_set_style_text_color(battery_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(battery_label, &lv_font_montserrat_28, 0);
    lv_obj_align(battery_label, LV_ALIGN_TOP_RIGHT, -152, 12);

    charge_label = lv_label_create(status_panel);
    lv_label_set_text(charge_label, "CHG");
    lv_obj_set_style_text_color(charge_label, lv_color_hex(0xFFCC00), 0);
    lv_obj_set_style_text_font(charge_label, &lv_font_montserrat_28, 0);
    lv_obj_align(charge_label, LV_ALIGN_TOP_RIGHT, -24, 40);
    lv_obj_add_flag(charge_label, LV_OBJ_FLAG_HIDDEN);

    /* 亮度 */
    lv_obj_t * bl_title = lv_label_create(status_panel);
    lv_label_set_text(bl_title, "Brightness");
    lv_obj_set_style_text_color(bl_title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(bl_title, &lv_font_montserrat_28, 0);
    lv_obj_align(bl_title, LV_ALIGN_TOP_LEFT, 24, 200);

    brightness_value_label = lv_label_create(status_panel);
    lv_obj_set_style_text_color(brightness_value_label, lv_color_hex(0xAAAAAA), 0);
    lv_obj_set_style_text_font(brightness_value_label, &lv_font_montserrat_28, 0);
    lv_obj_align(brightness_value_label, LV_ALIGN_TOP_RIGHT, -24, 200);

    brightness_slider = lv_slider_create(status_panel);
    lv_obj_set_size(brightness_slider, 400, 24);
    lv_obj_align(brightness_slider, LV_ALIGN_TOP_MID, 0, 248);
    lv_slider_set_range(brightness_slider, 10, 100);
    lv_slider_set_value(brightness_slider, Lcd_GetBacklight(), LV_ANIM_OFF);
    lv_label_set_text_fmt(brightness_value_label, "%d%%", Lcd_GetBacklight());
    lv_obj_add_event_cb(brightness_slider, brightness_slider_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(brightness_slider, brightness_slider_cb, LV_EVENT_RELEASED, NULL);

    wifi_button = lv_button_create(status_panel);
    lv_obj_set_size(wifi_button, 100, 100);
    lv_obj_align(wifi_button, LV_ALIGN_TOP_LEFT, 50, 72);
    lv_obj_add_event_cb(wifi_button, wifi_toggle_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_set_style_bg_opa(wifi_button, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(wifi_button, 2, 0);
    lv_obj_set_style_border_color(wifi_button, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_radius(wifi_button, 12, 0);
    wifi_icon = lv_image_create(wifi_button);
    lv_image_set_src(wifi_icon, &wifi);
    lv_obj_center(wifi_icon);

    bt_button = lv_button_create(status_panel);
    lv_obj_set_size(bt_button, 100, 100);
    lv_obj_align(bt_button, LV_ALIGN_TOP_RIGHT, -50, 72);
    lv_obj_add_event_cb(bt_button, bt_toggle_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_set_style_bg_opa(bt_button, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(bt_button, 2, 0);
    lv_obj_set_style_border_color(bt_button, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_radius(bt_button, 12, 0);
    bt_icon = lv_image_create(bt_button);
    lv_image_set_src(bt_icon, &bt);
    lv_obj_center(bt_icon);

    lv_obj_t * hint = lv_label_create(status_panel);
    lv_label_set_text(hint, "Swipe up to close");
    lv_obj_set_style_text_color(hint, lv_color_hex(0xAAAAAA), 0);
    lv_obj_set_style_text_font(hint, &lv_font_montserrat_28, 0);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -40);

    update_status_buttons();
    refresh_battery_ui();
    sync_panel_touchable();

    if(status_refresh_timer) {
        lv_timer_delete(status_refresh_timer);
    }
    status_refresh_timer = lv_timer_create(status_refresh_timer_cb, 2000, NULL);
}

void app_ui_init(void)
{
    lv_obj_t * scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    tileview = lv_tileview_create(scr);
    lv_obj_set_size(tileview, SCREEN_W, SCREEN_H);
    lv_obj_set_pos(tileview, 0, 0);
    lv_obj_set_scroll_dir(tileview, LV_DIR_HOR);
    lv_obj_set_scroll_snap_x(tileview, LV_SCROLL_SNAP_CENTER);
    lv_obj_set_scroll_snap_y(tileview, LV_SCROLL_SNAP_NONE);
    lv_obj_set_scrollbar_mode(tileview, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_style_anim_duration(tileview, 180, LV_PART_MAIN);
    lv_obj_add_flag(tileview, LV_OBJ_FLAG_SCROLL_MOMENTUM);

    /* 左→右：时钟 | 天气 | 鱼缸 | 宠物 | 设置；上电默认时钟 */
    tile_clock = lv_tileview_add_tile(tileview, 0, 0, LV_DIR_HOR);
    tile_weather = lv_tileview_add_tile(tileview, 1, 0, LV_DIR_HOR);
    tile_cyber = lv_tileview_add_tile(tileview, 2, 0, LV_DIR_HOR);
    tile_pet = lv_tileview_add_tile(tileview, 3, 0, LV_DIR_HOR);
    tile_settings = lv_tileview_add_tile(tileview, 4, 0, LV_DIR_LEFT);

    lv_obj_set_scroll_dir(tileview, LV_DIR_HOR);
    lv_obj_add_flag(tile_pet, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_clear_flag(tile_pet, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(tile_settings, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_clear_flag(tile_settings, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_set_style_bg_opa(tile_clock, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_color(tile_weather, lv_color_hex(0x071018), 0);
    lv_obj_set_style_bg_color(tile_cyber, lv_color_hex(0x030712), 0);
    lv_obj_set_style_bg_opa(tile_cyber, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(tile_pet, lv_color_hex(0xFFF3F8), 0);
    lv_obj_set_style_bg_opa(tile_pet, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(tile_settings, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(tile_settings, LV_OPA_COVER, 0);

    create_clock(tile_clock, nullptr);
    create_weather_page(tile_weather);
    create_pet_page(tile_pet);
    pet_page_built = true;
    create_settings_page(tile_settings);
    settings_set_ui_lock_cb(settings_ui_lock_cb);

    lv_obj_add_event_cb(tileview, tileview_changed_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(tileview, tileview_changed_cb, LV_EVENT_SCROLL_END, NULL);

    create_status_panel(scr);

    wifi_enabled = net_time_wifi_enabled();
    update_status_buttons();

    /* 顶部透明条：专门接收下拉手势（子页面会挡住 tileview 的事件） */
    pull_zone = lv_obj_create(scr);
    lv_obj_set_size(pull_zone, SCREEN_W, PULL_ZONE_H);
    lv_obj_align(pull_zone, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_bg_opa(pull_zone, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(pull_zone, 0, 0);
    lv_obj_clear_flag(pull_zone, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(pull_zone, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(pull_zone, pull_gesture_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(pull_zone, pull_gesture_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(pull_zone, pull_gesture_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_move_foreground(pull_zone);

    lv_obj_update_layout(tileview);
    lv_tileview_set_tile_by_index(tileview, 0, 0, LV_ANIM_OFF);
    lv_tileview_set_tile(tileview, tile_clock, LV_ANIM_OFF);
    sync_lazy_tile_state();

    lv_timer_t * home_timer = lv_timer_create(apply_home_tile_cb, 50, NULL);
    lv_timer_set_repeat_count(home_timer, 1);

    Serial.println("[ui] init done, home=clock (idx 0)");
}
