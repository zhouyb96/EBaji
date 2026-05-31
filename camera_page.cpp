#include "camera_page.h"
#include "ble_hid_remote.h"

static const int PAGE_W = 480;
static const int PAGE_H = 480;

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

static void shutter_btn_cb(lv_event_t * e)
{
    LV_UNUSED(e);
    if(!ble_hid_is_connected()) {
        refresh_status_text();
        return;
    }
    ble_hid_send_shutter();
}

void camera_page_set_active(bool active)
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

void create_camera_page(lv_obj_t * parent)
{
    lv_obj_set_size(parent, PAGE_W, PAGE_H);
    lv_obj_set_style_bg_color(parent, lv_color_hex(0x111111), 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(parent, 0, 0);
    lv_obj_set_style_pad_all(parent, 0, 0);
    lv_obj_clear_flag(parent, LV_OBJ_FLAG_SCROLLABLE);

    status_label = lv_label_create(parent);
    lv_obj_set_style_text_color(status_label, lv_color_hex(0xCCCCCC), 0);
    lv_obj_set_style_text_font(status_label, &lv_font_montserrat_28, 0);
    lv_obj_align(status_label, LV_ALIGN_TOP_MID, 0, 20);

    lv_obj_t * ring = lv_obj_create(parent);
    lv_obj_set_size(ring, 260, 260);
    lv_obj_align(ring, LV_ALIGN_CENTER, 0, 16);
    lv_obj_set_style_bg_opa(ring, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(ring, 5, 0);
    lv_obj_set_style_border_color(ring, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_radius(ring, 130, 0);
    lv_obj_clear_flag(ring, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(ring, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t * btn_shutter = lv_button_create(parent);
    lv_obj_set_size(btn_shutter, 200, 200);
    lv_obj_align(btn_shutter, LV_ALIGN_CENTER, 0, 16);
    lv_obj_set_style_bg_color(btn_shutter, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_radius(btn_shutter, 100, 0);
    lv_obj_set_style_border_width(btn_shutter, 0, 0);
    lv_obj_set_style_shadow_width(btn_shutter, 0, 0);
    lv_obj_add_event_cb(btn_shutter, shutter_btn_cb, LV_EVENT_CLICKED, NULL);

    refresh_status_text();
}

void camera_page_destroy(void)
{
    camera_page_set_active(false);
    status_label = nullptr;
}
