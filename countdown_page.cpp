#include "countdown_page.h"
#include <Arduino.h>

static const int PAGE_W = 480;
static const int PAGE_H = 480;

static lv_obj_t * time_label = nullptr;
static lv_obj_t * status_label = nullptr;
static lv_obj_t * start_btn_label = nullptr;
static lv_obj_t * bottom_bar = nullptr;
static lv_obj_t * set_overlay = nullptr;
static lv_obj_t * set_card = nullptr;
static lv_obj_t * minute_slider = nullptr;
static lv_obj_t * second_slider = nullptr;
static lv_obj_t * minute_val_label = nullptr;
static lv_obj_t * second_val_label = nullptr;
static lv_timer_t * tick_timer = nullptr;

static uint32_t countdown_secs = 5 * 60;
static bool countdown_running = false;

static uint32_t clamp_total(uint32_t m, uint32_t s)
{
    if(m > 59) m = 59;
    if(s > 59) s = 59;
    return m * 60 + s;
}

static void refresh_time_label(void)
{
    if(!time_label) return;
    uint32_t m = countdown_secs / 60;
    uint32_t s = countdown_secs % 60;
    lv_label_set_text_fmt(time_label, "%02u:%02u", (unsigned)m, (unsigned)s);
}

static void refresh_status_label(void)
{
    if(!status_label) return;
    if(countdown_running) {
        lv_label_set_text(status_label, "Running");
    }
    else if(countdown_secs == 0) {
        lv_label_set_text(status_label, "Done");
    }
    else {
        lv_label_set_text(status_label, "Tap time to set");
    }
}

static void sync_sliders_from_secs(void)
{
    if(!minute_slider || !second_slider) return;
    lv_slider_set_value(minute_slider, (int)(countdown_secs / 60), LV_ANIM_OFF);
    lv_slider_set_value(second_slider, (int)(countdown_secs % 60), LV_ANIM_OFF);
    if(minute_val_label) {
        lv_label_set_text_fmt(minute_val_label, "%02u", (unsigned)(countdown_secs / 60));
    }
    if(second_val_label) {
        lv_label_set_text_fmt(second_val_label, "%02u", (unsigned)(countdown_secs % 60));
    }
}

static void show_set_panel(bool show)
{
    if(!set_overlay) return;
    if(show) {
        sync_sliders_from_secs();
        lv_obj_clear_flag(set_overlay, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(set_overlay);
        if(bottom_bar) lv_obj_add_flag(bottom_bar, LV_OBJ_FLAG_HIDDEN);
    }
    else {
        lv_obj_add_flag(set_overlay, LV_OBJ_FLAG_HIDDEN);
        if(bottom_bar) lv_obj_clear_flag(bottom_bar, LV_OBJ_FLAG_HIDDEN);
    }
}

static void apply_slider_values(void)
{
    if(!minute_slider || !second_slider) return;
    int m = lv_slider_get_value(minute_slider);
    int s = lv_slider_get_value(second_slider);
    countdown_secs = clamp_total((uint32_t)m, (uint32_t)s);
    if(minute_val_label) {
        lv_label_set_text_fmt(minute_val_label, "%02u", (unsigned)m);
    }
    if(second_val_label) {
        lv_label_set_text_fmt(second_val_label, "%02u", (unsigned)s);
    }
    refresh_time_label();
}

static void slider_event_cb(lv_event_t * e)
{
    if(lv_event_get_code(e) != LV_EVENT_VALUE_CHANGED) return;
    apply_slider_values();
}

static void tick_timer_cb(lv_timer_t * t)
{
    LV_UNUSED(t);
    if(!countdown_running) return;
    if(countdown_secs > 0) {
        countdown_secs--;
        refresh_time_label();
        if(countdown_secs == 0) {
            countdown_running = false;
            if(start_btn_label) lv_label_set_text(start_btn_label, "Start");
        }
        refresh_status_label();
    }
}

static void time_tap_cb(lv_event_t * e)
{
    if(lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    if(countdown_running) return;
    show_set_panel(true);
}

static void done_btn_cb(lv_event_t * e)
{
    if(lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    apply_slider_values();
    show_set_panel(false);
    refresh_status_label();
}

static void overlay_cancel_cb(lv_event_t * e)
{
    if(lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    if(lv_event_get_target(e) == set_card) return;
    show_set_panel(false);
}

static void start_btn_cb(lv_event_t * e)
{
    if(lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    if(countdown_secs == 0) return;

    show_set_panel(false);
    countdown_running = !countdown_running;
    if(start_btn_label) {
        lv_label_set_text(start_btn_label, countdown_running ? "Pause" : "Start");
    }
    refresh_status_label();
}

static void reset_btn_cb(lv_event_t * e)
{
    if(lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    countdown_running = false;
    countdown_secs = clamp_total(5, 0);
    show_set_panel(false);
    sync_sliders_from_secs();
    refresh_time_label();
    if(start_btn_label) lv_label_set_text(start_btn_label, "Start");
    refresh_status_label();
}

static lv_obj_t * make_outline_btn(lv_obj_t * parent, const char * text, lv_event_cb_t cb)
{
    lv_obj_t * btn = lv_button_create(parent);
    lv_obj_set_size(btn, 120, 44);
    lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(btn, 2, 0);
    lv_obj_set_style_border_color(btn, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_radius(btn, 12, 0);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t * lbl = lv_label_create(btn);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(lbl);
    return btn;
}

static void style_slider_row(lv_obj_t * row, const char * title, lv_obj_t ** val_lbl, lv_obj_t ** slider)
{
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 12, 0);
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_height(row, 56);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t * t = lv_label_create(row);
    lv_label_set_text(t, title);
    lv_obj_set_style_text_color(t, lv_color_hex(0xAAAAAA), 0);
    lv_obj_set_width(t, 48);

    *val_lbl = lv_label_create(row);
    lv_obj_set_style_text_font(*val_lbl, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(*val_lbl, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_width(*val_lbl, 44);

    *slider = lv_slider_create(row);
    lv_obj_set_flex_grow(*slider, 1);
    lv_slider_set_range(*slider, 0, 59);
}

void create_countdown_page(lv_obj_t * parent)
{
    lv_obj_t * page = parent ? parent : lv_screen_active();
    lv_obj_set_size(page, PAGE_W, PAGE_H);
    lv_obj_set_style_bg_color(page, lv_color_hex(0x111111), 0);
    lv_obj_set_style_bg_opa(page, LV_OPA_COVER, 0);
    lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t * title = lv_label_create(page);
    lv_label_set_text(title, "Countdown");
    lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 28);

    lv_obj_t * time_btn = lv_button_create(page);
    lv_obj_set_size(time_btn, 300, 72);
    lv_obj_align(time_btn, LV_ALIGN_CENTER, 0, -50);
    lv_obj_set_style_bg_opa(time_btn, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(time_btn, 0, 0);
    lv_obj_set_style_shadow_width(time_btn, 0, 0);
    lv_obj_add_event_cb(time_btn, time_tap_cb, LV_EVENT_CLICKED, NULL);

    time_label = lv_label_create(time_btn);
    lv_obj_set_style_text_color(time_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(time_label, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_letter_space(time_label, 6, 0);
    lv_obj_center(time_label);
    lv_obj_clear_flag(time_label, LV_OBJ_FLAG_CLICKABLE);
    refresh_time_label();

    status_label = lv_label_create(page);
    lv_obj_set_style_text_color(status_label, lv_color_hex(0x888888), 0);
    lv_obj_set_style_text_font(status_label, &lv_font_montserrat_28, 0);
    lv_obj_align(status_label, LV_ALIGN_CENTER, 0, 0);
    refresh_status_label();

    /* 底部操作栏：固定在最下方，与设置层分离 */
    bottom_bar = lv_obj_create(page);
    lv_obj_set_size(bottom_bar, PAGE_W - 48, 64);
    lv_obj_align(bottom_bar, LV_ALIGN_BOTTOM_MID, 0, -36);
    lv_obj_set_style_bg_opa(bottom_bar, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(bottom_bar, 0, 0);
    lv_obj_set_style_pad_all(bottom_bar, 0, 0);
    lv_obj_set_flex_flow(bottom_bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bottom_bar, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(bottom_bar, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t * start_btn = make_outline_btn(bottom_bar, "Start", start_btn_cb);
    start_btn_label = lv_obj_get_child(start_btn, 0);
    make_outline_btn(bottom_bar, "Reset", reset_btn_cb);

    /* 全屏半透明遮罩 + 居中卡片（设置时盖住主界面，避免和按钮叠在一起难看） */
    set_overlay = lv_obj_create(page);
    lv_obj_set_size(set_overlay, PAGE_W, PAGE_H);
    lv_obj_set_pos(set_overlay, 0, 0);
    lv_obj_set_style_bg_color(set_overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(set_overlay, LV_OPA_60, 0);
    lv_obj_set_style_border_width(set_overlay, 0, 0);
    lv_obj_clear_flag(set_overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(set_overlay, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(set_overlay, overlay_cancel_cb, LV_EVENT_CLICKED, NULL);

    set_card = lv_obj_create(set_overlay);
    lv_obj_set_size(set_card, 400, 260);
    lv_obj_align(set_card, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(set_card, lv_color_hex(0x1E1E1E), 0);
    lv_obj_set_style_bg_opa(set_card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(set_card, 2, 0);
    lv_obj_set_style_border_color(set_card, lv_color_hex(0x505050), 0);
    lv_obj_set_style_radius(set_card, 16, 0);
    lv_obj_set_style_pad_all(set_card, 20, 0);
    lv_obj_set_flex_flow(set_card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(set_card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(set_card, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t * set_title = lv_label_create(set_card);
    lv_label_set_text(set_title, "Set Time");
    lv_obj_set_style_text_color(set_title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(set_title, &lv_font_montserrat_28, 0);

    lv_obj_t * row_min = lv_obj_create(set_card);
    lv_obj_set_style_bg_opa(row_min, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row_min, 0, 0);
    style_slider_row(row_min, "Min", &minute_val_label, &minute_slider);
    lv_slider_set_value(minute_slider, (int)(countdown_secs / 60), LV_ANIM_OFF);
    lv_obj_add_event_cb(minute_slider, slider_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

    lv_obj_t * row_sec = lv_obj_create(set_card);
    lv_obj_set_style_bg_opa(row_sec, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row_sec, 0, 0);
    style_slider_row(row_sec, "Sec", &second_val_label, &second_slider);
    lv_slider_set_value(second_slider, (int)(countdown_secs % 60), LV_ANIM_OFF);
    lv_obj_add_event_cb(second_slider, slider_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

    lv_obj_t * btn_row = lv_obj_create(set_card);
    lv_obj_set_size(btn_row, lv_pct(100), 52);
    lv_obj_set_style_bg_opa(btn_row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(btn_row, 0, 0);
    lv_obj_set_flex_flow(btn_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn_row, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t * done_btn = make_outline_btn(btn_row, "Done", done_btn_cb);
    lv_obj_set_size(done_btn, 120, 44);

    sync_sliders_from_secs();

    if(tick_timer) {
        lv_timer_delete(tick_timer);
    }
    tick_timer = lv_timer_create(tick_timer_cb, 1000, NULL);
}

void countdown_page_destroy(void)
{
    countdown_running = false;
    if(tick_timer) {
        lv_timer_delete(tick_timer);
        tick_timer = nullptr;
    }
    time_label = nullptr;
    status_label = nullptr;
    start_btn_label = nullptr;
    bottom_bar = nullptr;
    set_overlay = nullptr;
    set_card = nullptr;
    minute_slider = nullptr;
    second_slider = nullptr;
    minute_val_label = nullptr;
    second_val_label = nullptr;
}
