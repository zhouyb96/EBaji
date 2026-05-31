#include "music_page.h"
#include "ble_hid_remote.h"

static const int PAGE_W = 480;
static const int PAGE_H = 480;
static const int BTN_W = 400;
static const int BTN_H = 110;
static const int BTN_GAP = 20;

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

static void media_btn_cb(lv_event_t * e)
{
    if(!ble_hid_is_connected()) {
        refresh_status_text();
        return;
    }

    const lv_obj_t * btn = (lv_obj_t *)lv_event_get_target(e);
    const intptr_t id = (intptr_t)lv_event_get_user_data(e);

    LV_UNUSED(btn);
    LV_UNUSED(id);

    switch(id) {
    case 0:
        ble_hid_send_media_prev();
        break;
    case 1:
        ble_hid_send_media_play_pause();
        break;
    case 2:
        ble_hid_send_media_next();
        break;
    default:
        break;
    }
}

void music_page_set_active(bool active)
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

void create_music_page(lv_obj_t * parent)
{
    const int y0 = 72;

    lv_obj_set_size(parent, PAGE_W, PAGE_H);
    lv_obj_set_style_bg_color(parent, lv_color_hex(0x141414), 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(parent, 0, 0);
    lv_obj_set_style_pad_all(parent, 0, 0);
    lv_obj_clear_flag(parent, LV_OBJ_FLAG_SCROLLABLE);

    status_label = lv_label_create(parent);
    lv_obj_set_style_text_color(status_label, lv_color_hex(0xBBBBBB), 0);
    lv_obj_set_style_text_font(status_label, &lv_font_montserrat_28, 0);
    lv_obj_align(status_label, LV_ALIGN_TOP_MID, 0, 20);

    static const struct {
        const char * text;
        uint32_t color;
        intptr_t id;
    } defs[] = {
        { "Prev",  0x2D3436, 0 },
        { "Pause", 0x6C5CE7, 1 },
        { "Next",  0x2D3436, 2 },
    };

    for(int i = 0; i < 3; i++) {
        lv_obj_t * btn = lv_button_create(parent);
        lv_obj_set_size(btn, BTN_W, BTN_H);
        lv_obj_align(btn, LV_ALIGN_TOP_MID, 0, y0 + i * (BTN_H + BTN_GAP));
        lv_obj_set_style_bg_color(btn, lv_color_hex(defs[i].color), 0);
        lv_obj_set_style_radius(btn, 18, 0);
        lv_obj_add_event_cb(btn, media_btn_cb, LV_EVENT_CLICKED, (void *)defs[i].id);

        lv_obj_t * lbl = lv_label_create(btn);
        lv_label_set_text(lbl, defs[i].text);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_28, 0);
        lv_obj_center(lbl);
    }

    refresh_status_text();
}

void music_page_destroy(void)
{
    music_page_set_active(false);
    status_label = nullptr;
}
