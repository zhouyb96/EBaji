#include "answer_book.h"
#include <Arduino.h>
#include <esp_random.h>

extern const lv_font_t lv_font_cn_36;

static const uint32_t ASK_COOLDOWN_MS = 600;

static lv_obj_t * s_title = nullptr;
static lv_obj_t * s_ask_btn = nullptr;
static lv_timer_t * s_apply_timer = nullptr;
static lv_timer_t * s_cooldown_timer = nullptr;
static bool s_busy = false;
static int s_next_index = 0;

static void cooldown_timer_cb(lv_timer_t * t)
{
    LV_UNUSED(t);
    s_busy = false;
    if(s_ask_btn) {
        lv_obj_remove_state(s_ask_btn, LV_STATE_DISABLED);
    }
    lv_timer_pause(s_cooldown_timer);
}

static void apply_timer_cb(lv_timer_t * t)
{
    LV_UNUSED(t);
    if(s_title) {
        const char * text = get_answer_by_index(s_next_index);
        if(text) {
            lv_label_set_text_static(s_title, text);
        }
    }
    lv_timer_pause(s_apply_timer);
}

static void ask_btn_cb(lv_event_t * e)
{
    if(lv_event_get_code(e) != LV_EVENT_PRESSED) return;

    if(s_busy) {
        lv_indev_t * indev = lv_indev_active();
        if(indev) {
            lv_indev_wait_release(indev);
        }
        return;
    }

    s_busy = true;
    s_next_index = (int)(esp_random() % ANSWER_COUNT);

    if(s_ask_btn) {
        lv_obj_add_state(s_ask_btn, LV_STATE_DISABLED);
    }

    if(s_apply_timer) {
        lv_timer_reset(s_apply_timer);
        lv_timer_resume(s_apply_timer);
    }
    if(s_cooldown_timer) {
        lv_timer_set_period(s_cooldown_timer, ASK_COOLDOWN_MS);
        lv_timer_reset(s_cooldown_timer);
        lv_timer_resume(s_cooldown_timer);
    }
}

static void delete_page_timers(void)
{
    if(s_apply_timer) {
        lv_timer_delete(s_apply_timer);
        s_apply_timer = nullptr;
    }
    if(s_cooldown_timer) {
        lv_timer_delete(s_cooldown_timer);
        s_cooldown_timer = nullptr;
    }
}

void answer_book_destroy(void)
{
    delete_page_timers();
    s_title = nullptr;
    s_ask_btn = nullptr;
    s_busy = false;
    s_next_index = 0;
}

void create_answer_book_page(lv_obj_t *parent)
{
    answer_book_destroy();

    lv_obj_t * page = parent ? parent : lv_screen_active();
    lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t * cont = lv_obj_create(page);
    lv_obj_set_style_bg_color(cont, lv_color_hex(0x111111), 0);
    lv_obj_set_size(cont, lv_pct(100), lv_pct(100));
    lv_obj_set_pos(cont, 0, 0);
    lv_obj_set_style_bg_opa(cont, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(cont, 0, 0);
    lv_obj_set_style_shadow_width(cont, 0, 0);
    lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(cont, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);

    s_title = lv_label_create(cont);
    lv_obj_set_style_text_color(s_title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(s_title, &lv_font_cn_36, 0);
    lv_obj_set_size(s_title, 420, 180);
    lv_obj_align(s_title, LV_ALIGN_TOP_MID, 0, 80);
    lv_obj_set_style_text_align(s_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text_static(s_title, "答案是什么");
    lv_label_set_long_mode(s_title, LV_LABEL_LONG_WRAP);

    s_ask_btn = lv_button_create(cont);
    lv_obj_set_size(s_ask_btn, 200, 100);
    lv_obj_set_style_border_width(s_ask_btn, 2, 0);
    lv_obj_set_style_border_color(s_ask_btn, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_radius(s_ask_btn, 12, 0);
    lv_obj_align(s_ask_btn, LV_ALIGN_BOTTOM_MID, 0, -50);
    lv_obj_set_style_bg_opa(s_ask_btn, LV_OPA_TRANSP, 0);
    lv_obj_remove_flag(s_ask_btn, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t * reset_label = lv_label_create(s_ask_btn);
    lv_obj_set_style_text_font(reset_label, &lv_font_montserrat_28, 0);
    lv_label_set_text(reset_label, "Ask");
    lv_obj_center(reset_label);

    s_apply_timer = lv_timer_create(apply_timer_cb, 1, NULL);
    lv_timer_pause(s_apply_timer);
    s_cooldown_timer = lv_timer_create(cooldown_timer_cb, ASK_COOLDOWN_MS, NULL);
    lv_timer_pause(s_cooldown_timer);

    lv_obj_add_event_cb(s_ask_btn, ask_btn_cb, LV_EVENT_PRESSED, NULL);
}
