#include "ppt_page.h"
#include "ble_hid_remote.h"

static const int PAGE_W = 480;
static const int PAGE_H = 480;
static const int BTN_W = 400;
static const int BTN_H = 168;
static const int BTN_GAP = 28;

static lv_obj_t * status_label = nullptr;
static lv_timer_t * status_timer = nullptr;
static lv_timer_t * ble_defer_timer = nullptr;
static bool page_active = false;

static void refresh_status_text(void)
{
    if(!status_label) return;

    if(!ble_hid_is_active()) {
        lv_label_set_text(status_label, "Off");
    }
    else if(ble_hid_is_connected()) {
        lv_label_set_text(status_label, "OK");
    }
    else {
        lv_label_set_text(status_label, "Pair");
    }
}

static void status_timer_cb(lv_timer_t * t)
{
    LV_UNUSED(t);
    refresh_status_text();
}

static void ble_defer_cb(lv_timer_t * t)
{
    LV_UNUSED(t);
    ble_defer_timer = nullptr;
    if(!page_active) return;
    if(!ble_hid_is_active()) {
        ble_hid_begin();
    }
    refresh_status_text();
}

static void request_ble_start(void)
{
    if(ble_hid_is_active() || ble_defer_timer) return;
    ble_defer_timer = lv_timer_create(ble_defer_cb, 150, NULL);
    lv_timer_set_repeat_count(ble_defer_timer, 1);
}

static void prev_btn_cb(lv_event_t * e)
{
    LV_UNUSED(e);
    if(!ble_hid_is_connected()) {
        refresh_status_text();
        return;
    }
    ble_hid_send_page_up();
}

static void next_btn_cb(lv_event_t * e)
{
    LV_UNUSED(e);
    if(!ble_hid_is_connected()) {
        refresh_status_text();
        return;
    }
    ble_hid_send_page_down();
}

void ppt_page_set_active(bool active)
{
    page_active = active;

    if(active) {
        request_ble_start();
        refresh_status_text();
        if(!status_timer) {
            status_timer = lv_timer_create(status_timer_cb, 600, NULL);
        }
    }
    else {
        if(ble_defer_timer) {
            lv_timer_delete(ble_defer_timer);
            ble_defer_timer = nullptr;
        }
        if(status_timer) {
            lv_timer_delete(status_timer);
            status_timer = nullptr;
        }
    }
}

void create_ppt_page(lv_obj_t * parent)
{
    const int btn_prev_y = 72;
    const int btn_next_y = btn_prev_y + BTN_H + BTN_GAP;

    lv_obj_set_size(parent, PAGE_W, PAGE_H);
    lv_obj_set_style_bg_color(parent, lv_color_hex(0x0D1B2A), 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(parent, 0, 0);
    lv_obj_set_style_pad_all(parent, 0, 0);
    lv_obj_clear_flag(parent, LV_OBJ_FLAG_SCROLLABLE);

    status_label = lv_label_create(parent);
    lv_obj_set_style_text_color(status_label, lv_color_hex(0x90E0EF), 0);
    lv_obj_set_style_text_font(status_label, &lv_font_montserrat_28, 0);
    lv_obj_align(status_label, LV_ALIGN_TOP_MID, 0, 20);

    lv_obj_t * btn_prev = lv_button_create(parent);
    lv_obj_set_size(btn_prev, BTN_W, BTN_H);
    lv_obj_align(btn_prev, LV_ALIGN_TOP_MID, 0, btn_prev_y);
    lv_obj_set_style_bg_color(btn_prev, lv_color_hex(0x1B4965), 0);
    lv_obj_set_style_radius(btn_prev, 20, 0);
    lv_obj_add_event_cb(btn_prev, prev_btn_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t * prev_lbl = lv_label_create(btn_prev);
    lv_label_set_text(prev_lbl, "Prev");
    lv_obj_set_style_text_font(prev_lbl, &lv_font_montserrat_28, 0);
    lv_obj_center(prev_lbl);

    lv_obj_t * btn_next = lv_button_create(parent);
    lv_obj_set_size(btn_next, BTN_W, BTN_H);
    lv_obj_align(btn_next, LV_ALIGN_TOP_MID, 0, btn_next_y);
    lv_obj_set_style_bg_color(btn_next, lv_color_hex(0xE09F3E), 0);
    lv_obj_set_style_radius(btn_next, 20, 0);
    lv_obj_add_event_cb(btn_next, next_btn_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t * next_lbl = lv_label_create(btn_next);
    lv_label_set_text(next_lbl, "Next");
    lv_obj_set_style_text_font(next_lbl, &lv_font_montserrat_28, 0);
    lv_obj_center(next_lbl);

    refresh_status_text();
}

void ppt_page_destroy(void)
{
    ppt_page_set_active(false);
    status_label = nullptr;
}
