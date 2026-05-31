#include "wifi_page.h"
#include "net_time.h"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

static const int PAGE_W = 480;
static const int PAGE_H = 480;

static lv_obj_t * status_label = nullptr;
static lv_obj_t * list_box = nullptr;
static lv_obj_t * pwd_overlay = nullptr;
static lv_obj_t * pwd_title = nullptr;
static lv_obj_t * pwd_ta = nullptr;
static lv_obj_t * pwd_kb = nullptr;
static lv_timer_t * ui_timer = nullptr;
static bool page_active = false;

static char selected_ssid[33] = {};

static void refresh_status(void)
{
    if(!status_label) return;
    char buf[64];
    net_wifi_get_status(buf, sizeof(buf));
    lv_label_set_text(status_label, buf);
}

static void ssid_btn_cb(lv_event_t * e)
{
    if(lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    const int idx = (int)(intptr_t)lv_event_get_user_data(e);
    net_wifi_scan_item_t item = {};
    if(!net_wifi_scan_get(idx, &item)) return;

    strncpy(selected_ssid, item.ssid, sizeof(selected_ssid) - 1);
    selected_ssid[sizeof(selected_ssid) - 1] = '\0';

    if(pwd_title) {
        lv_label_set_text(pwd_title, selected_ssid);
    }
    if(pwd_ta) {
        lv_textarea_set_text(pwd_ta, "");
    }
    if(pwd_overlay) {
        lv_obj_clear_flag(pwd_overlay, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(pwd_overlay);
    }
    if(pwd_kb) {
        lv_obj_add_flag(pwd_kb, LV_OBJ_FLAG_HIDDEN);
    }
}

static void rebuild_list(void)
{
    if(!list_box) return;
    lv_obj_clean(list_box);

    const int count = net_wifi_scan_count();
    if(count <= 0) {
        lv_obj_t * empty = lv_label_create(list_box);
        lv_label_set_text(empty, net_wifi_scan_busy() ? "Scanning..." : "No networks");
        lv_obj_set_style_text_color(empty, lv_color_hex(0x888888), 0);
        lv_obj_set_style_text_font(empty, &lv_font_montserrat_28, 0);
        lv_obj_align(empty, LV_ALIGN_TOP_MID, 0, 24);
        return;
    }

    for(int i = 0; i < count; i++) {
        net_wifi_scan_item_t item = {};
        if(!net_wifi_scan_get(i, &item)) continue;

        lv_obj_t * btn = lv_button_create(list_box);
        lv_obj_set_width(btn, lv_pct(100));
        lv_obj_set_height(btn, 52);
        lv_obj_set_style_radius(btn, 8, 0);
        lv_obj_set_style_bg_color(btn, lv_color_hex(0x151515), 0);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_set_style_border_color(btn, lv_color_hex(0x2A2A2A), 0);

        char line[48];
        snprintf(line, sizeof(line), "%s  %ddB%s",
                 item.ssid,
                 (int)item.rssi,
                 item.secure ? " *" : "");

        lv_obj_t * lbl = lv_label_create(btn);
        lv_label_set_text(lbl, line);
        lv_obj_set_style_text_color(lbl, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_28, 0);
        lv_obj_align(lbl, LV_ALIGN_LEFT_MID, 8, 0);
        lv_obj_add_event_cb(btn, ssid_btn_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
}

static void hide_pwd_overlay(void)
{
    if(pwd_overlay) {
        lv_obj_add_flag(pwd_overlay, LV_OBJ_FLAG_HIDDEN);
    }
    if(pwd_kb) {
        lv_obj_add_flag(pwd_kb, LV_OBJ_FLAG_HIDDEN);
    }
}

bool wifi_page_overlay_open(void)
{
    return pwd_overlay && !lv_obj_has_flag(pwd_overlay, LV_OBJ_FLAG_HIDDEN);
}

void wifi_page_close_overlay(void)
{
    hide_pwd_overlay();
}

static void stop_btn_cb(lv_event_t * e)
{
    LV_UNUSED(e);
    net_wifi_stop_connect();
    refresh_status();
    rebuild_list();
}

static void scan_btn_cb(lv_event_t * e)
{
    LV_UNUSED(e);
    if(net_wifi_start_scan()) {
        refresh_status();
        rebuild_list();
    }
}

static void connect_btn_cb(lv_event_t * e)
{
    LV_UNUSED(e);
    if(selected_ssid[0] == '\0' || !pwd_ta) return;

    const char * pass = lv_textarea_get_text(pwd_ta);
    net_wifi_connect(selected_ssid, pass ? pass : "");
    hide_pwd_overlay();
    refresh_status();
}

static void cancel_btn_cb(lv_event_t * e)
{
    LV_UNUSED(e);
    hide_pwd_overlay();
}

static void pwd_ta_event_cb(lv_event_t * e)
{
    if(lv_event_get_code(e) != LV_EVENT_FOCUSED && lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    if(pwd_kb) {
        lv_obj_clear_flag(pwd_kb, LV_OBJ_FLAG_HIDDEN);
        lv_keyboard_set_textarea(pwd_kb, pwd_ta);
    }
}

static void ui_timer_cb(lv_timer_t * t)
{
    LV_UNUSED(t);
    if(!page_active) return;

    static bool last_scan_busy = false;
    const bool scan_busy = net_wifi_scan_busy();
    if(last_scan_busy && !scan_busy) {
        rebuild_list();
    }
    last_scan_busy = scan_busy;

    refresh_status();
}

void wifi_page_set_active(bool active)
{
    page_active = active;
    if(active) {
        refresh_status();
        net_wifi_start_scan();
        rebuild_list();
        if(!ui_timer) {
            ui_timer = lv_timer_create(ui_timer_cb, 400, NULL);
        }
    }
    else {
        hide_pwd_overlay();
        if(ui_timer) {
            lv_timer_delete(ui_timer);
            ui_timer = nullptr;
        }
    }
}

void create_wifi_page(lv_obj_t * parent)
{
    selected_ssid[0] = '\0';

    lv_obj_set_size(parent, PAGE_W, PAGE_H);
    lv_obj_set_style_bg_color(parent, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(parent, 0, 0);
    lv_obj_set_style_pad_all(parent, 0, 0);
    lv_obj_clear_flag(parent, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t * title = lv_label_create(parent);
    lv_label_set_text(title, "WiFi");
    lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 12);

    status_label = lv_label_create(parent);
    lv_label_set_text(status_label, "Tap Scan");
    lv_obj_set_style_text_color(status_label, lv_color_hex(0x888888), 0);
    lv_obj_set_style_text_font(status_label, &lv_font_montserrat_28, 0);
    lv_obj_align(status_label, LV_ALIGN_TOP_MID, 0, 44);

    list_box = lv_obj_create(parent);
    lv_obj_set_size(list_box, PAGE_W - 40, 300);
    lv_obj_align(list_box, LV_ALIGN_TOP_MID, 0, 80);
    lv_obj_set_style_bg_opa(list_box, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(list_box, 0, 0);
    lv_obj_set_style_pad_all(list_box, 0, 0);
    lv_obj_set_style_pad_row(list_box, 8, 0);
    lv_obj_set_flex_flow(list_box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(list_box, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list_box, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_remove_flag(list_box, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);

    lv_obj_t * btn_row = lv_obj_create(parent);
    lv_obj_set_size(btn_row, PAGE_W - 80, 48);
    lv_obj_align(btn_row, LV_ALIGN_BOTTOM_MID, 0, -16);
    lv_obj_set_style_bg_opa(btn_row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(btn_row, 0, 0);
    lv_obj_set_style_pad_column(btn_row, 16, 0);
    lv_obj_set_flex_flow(btn_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(btn_row, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t * stop_btn = lv_button_create(btn_row);
    lv_obj_set_size(stop_btn, 180, 48);
    lv_obj_set_style_bg_color(stop_btn, lv_color_hex(0x442222), 0);
    lv_obj_set_style_radius(stop_btn, 10, 0);
    lv_obj_add_event_cb(stop_btn, stop_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t * stop_lbl = lv_label_create(stop_btn);
    lv_label_set_text(stop_lbl, "Stop");
    lv_obj_set_style_text_font(stop_lbl, &lv_font_montserrat_28, 0);
    lv_obj_center(stop_lbl);

    lv_obj_t * scan_btn = lv_button_create(btn_row);
    lv_obj_set_size(scan_btn, 180, 48);
    lv_obj_set_style_bg_color(scan_btn, lv_color_hex(0x1A2838), 0);
    lv_obj_set_style_radius(scan_btn, 10, 0);
    lv_obj_add_event_cb(scan_btn, scan_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t * scan_lbl = lv_label_create(scan_btn);
    lv_label_set_text(scan_lbl, "Scan");
    lv_obj_set_style_text_font(scan_lbl, &lv_font_montserrat_28, 0);
    lv_obj_center(scan_lbl);

    pwd_overlay = lv_obj_create(parent);
    lv_obj_set_size(pwd_overlay, PAGE_W, PAGE_H);
    lv_obj_set_pos(pwd_overlay, 0, 0);
    lv_obj_set_style_bg_color(pwd_overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(pwd_overlay, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(pwd_overlay, 0, 0);
    lv_obj_set_style_pad_all(pwd_overlay, 0, 0);
    lv_obj_clear_flag(pwd_overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(pwd_overlay, LV_OBJ_FLAG_HIDDEN);

    pwd_title = lv_label_create(pwd_overlay);
    lv_label_set_text(pwd_title, "Network");
    lv_obj_set_style_text_color(pwd_title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(pwd_title, &lv_font_montserrat_28, 0);
    lv_obj_align(pwd_title, LV_ALIGN_TOP_MID, 0, 56);

    pwd_ta = lv_textarea_create(pwd_overlay);
    lv_obj_set_size(pwd_ta, PAGE_W - 80, 48);
    lv_obj_align(pwd_ta, LV_ALIGN_TOP_MID, 0, 110);
    lv_textarea_set_one_line(pwd_ta, true);
    lv_textarea_set_password_mode(pwd_ta, true);
    lv_textarea_set_placeholder_text(pwd_ta, "Password");
    lv_obj_add_event_cb(pwd_ta, pwd_ta_event_cb, LV_EVENT_FOCUSED, NULL);
    lv_obj_add_event_cb(pwd_ta, pwd_ta_event_cb, LV_EVENT_CLICKED, NULL);

    pwd_kb = lv_keyboard_create(pwd_overlay);
    lv_obj_set_size(pwd_kb, PAGE_W, 200);
    lv_obj_align(pwd_kb, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_keyboard_set_mode(pwd_kb, LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_keyboard_set_textarea(pwd_kb, pwd_ta);
    lv_obj_add_flag(pwd_kb, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t * row = lv_obj_create(pwd_overlay);
    lv_obj_set_size(row, PAGE_W - 80, 52);
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, 170);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_column(row, 16, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t * cancel_btn = lv_button_create(row);
    lv_obj_set_size(cancel_btn, 160, 44);
    lv_obj_set_style_bg_color(cancel_btn, lv_color_hex(0x222222), 0);
    lv_obj_add_event_cb(cancel_btn, cancel_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t * cancel_lbl = lv_label_create(cancel_btn);
    lv_label_set_text(cancel_lbl, "Cancel");
    lv_obj_set_style_text_font(cancel_lbl, &lv_font_montserrat_28, 0);
    lv_obj_center(cancel_lbl);

    lv_obj_t * ok_btn = lv_button_create(row);
    lv_obj_set_size(ok_btn, 160, 44);
    lv_obj_set_style_bg_color(ok_btn, lv_color_hex(0x2E7D32), 0);
    lv_obj_add_event_cb(ok_btn, connect_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t * ok_lbl = lv_label_create(ok_btn);
    lv_label_set_text(ok_lbl, "Connect");
    lv_obj_set_style_text_font(ok_lbl, &lv_font_montserrat_28, 0);
    lv_obj_center(ok_lbl);

    refresh_status();
}

void wifi_page_destroy(void)
{
    wifi_page_set_active(false);
    status_label = nullptr;
    list_box = nullptr;
    pwd_overlay = nullptr;
    pwd_title = nullptr;
    pwd_ta = nullptr;
    pwd_kb = nullptr;
    selected_ssid[0] = '\0';
}
