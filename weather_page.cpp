#include "weather_page.h"
#include "weather_service.h"
#include "net_time.h"
#include "user_config.h"

static const int PAGE_W = 480;
static const int PAGE_H = 480;

static lv_obj_t * city_label = nullptr;
static lv_obj_t * temp_label = nullptr;
static lv_obj_t * cond_label = nullptr;
static lv_obj_t * feel_val = nullptr;
static lv_obj_t * humid_val = nullptr;
static lv_obj_t * wind_val = nullptr;
static lv_obj_t * status_label = nullptr;
static lv_timer_t * ui_timer = nullptr;
static bool page_active = false;

#ifndef WEATHER_CITY_NAME
#define WEATHER_CITY_NAME "City"
#endif

static lv_obj_t * make_stat_card(lv_obj_t * parent, const char * title, lv_obj_t ** val_out)
{
    lv_obj_t * card = lv_obj_create(parent);
    lv_obj_set_size(card, 128, 88);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x111820), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0x243040), 0);
    lv_obj_set_style_radius(card, 12, 0);
    lv_obj_set_style_pad_all(card, 8, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t * t = lv_label_create(card);
    lv_label_set_text(t, title);
    lv_obj_set_style_text_color(t, lv_color_hex(0x8899AA), 0);
    lv_obj_set_style_text_font(t, &lv_font_montserrat_28, 0);
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 0);

    lv_obj_t * v = lv_label_create(card);
    lv_label_set_text(v, "--");
    lv_obj_set_style_text_color(v, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(v, &lv_font_montserrat_28, 0);
    lv_obj_align(v, LV_ALIGN_BOTTOM_MID, 0, 0);
    *val_out = v;
    return card;
}

static void refresh_ui(void)
{
    weather_info_t info = {};
    weather_get_info(&info);

    if(!net_time_wifi_connected()) {
        lv_label_set_text(status_label, "Offline");
    }
    else if(info.fetching) {
        lv_label_set_text(status_label, "Updating...");
    }
    else if(info.valid) {
        lv_label_set_text_fmt(status_label, "Updated %s", info.updated_hm);
    }
    else {
        lv_label_set_text(status_label, "No data");
    }

    if(!info.valid) {
        lv_label_set_text(temp_label, "-- C");
        lv_label_set_text(cond_label, info.fetching ? "Loading" : "Waiting");
        lv_label_set_text(feel_val, "--");
        lv_label_set_text(humid_val, "--");
        lv_label_set_text(wind_val, "--");
        return;
    }

    lv_label_set_text_fmt(temp_label, "%d C", info.temp_c);
    lv_label_set_text(cond_label, info.condition);
    lv_label_set_text_fmt(feel_val, "%d", info.feels_c);
    lv_label_set_text_fmt(humid_val, "%d%%", info.humidity_pct);
    lv_label_set_text_fmt(wind_val, "%d", info.wind_kmh);
}

static void ui_timer_cb(lv_timer_t * t)
{
    LV_UNUSED(t);
    if(!page_active) return;
    refresh_ui();
}

static void refresh_btn_cb(lv_event_t * e)
{
    LV_UNUSED(e);
    weather_request_refresh();
    refresh_ui();
}

void weather_page_set_active(bool active)
{
    page_active = active;
    if(active) {
        refresh_ui();
        if(!ui_timer) {
            ui_timer = lv_timer_create(ui_timer_cb, 1000, NULL);
        }
    }
    else if(ui_timer) {
        lv_timer_delete(ui_timer);
        ui_timer = nullptr;
    }
}

void create_weather_page(lv_obj_t * parent)
{
    lv_obj_set_size(parent, PAGE_W, PAGE_H);
    lv_obj_set_style_bg_color(parent, lv_color_hex(0x071018), 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(parent, 0, 0);
    lv_obj_set_style_pad_all(parent, 0, 0);
    lv_obj_clear_flag(parent, LV_OBJ_FLAG_SCROLLABLE);

    city_label = lv_label_create(parent);
    lv_label_set_text(city_label, WEATHER_CITY_NAME);
    lv_obj_set_style_text_color(city_label, lv_color_hex(0xA8C4E0), 0);
    lv_obj_set_style_text_font(city_label, &lv_font_montserrat_28, 0);
    lv_obj_align(city_label, LV_ALIGN_TOP_MID, 0, 24);

    temp_label = lv_label_create(parent);
    lv_label_set_text(temp_label, "-- C");
    lv_obj_set_style_text_color(temp_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(temp_label, &lv_font_montserrat_28, 0);
    lv_obj_align(temp_label, LV_ALIGN_TOP_MID, 0, 96);

    cond_label = lv_label_create(parent);
    lv_label_set_text(cond_label, "Loading");
    lv_obj_set_style_text_color(cond_label, lv_color_hex(0x7EB6FF), 0);
    lv_obj_set_style_text_font(cond_label, &lv_font_montserrat_28, 0);
    lv_obj_align(cond_label, LV_ALIGN_TOP_MID, 0, 156);

    lv_obj_t * stats = lv_obj_create(parent);
    lv_obj_set_size(stats, PAGE_W - 48, 96);
    lv_obj_align(stats, LV_ALIGN_CENTER, 0, 24);
    lv_obj_set_style_bg_opa(stats, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(stats, 0, 0);
    lv_obj_set_style_pad_all(stats, 0, 0);
    lv_obj_set_style_pad_column(stats, 12, 0);
    lv_obj_set_flex_flow(stats, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(stats, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(stats, LV_OBJ_FLAG_SCROLLABLE);

    make_stat_card(stats, "Feel", &feel_val);
    make_stat_card(stats, "Humid", &humid_val);
    make_stat_card(stats, "Wind", &wind_val);

    status_label = lv_label_create(parent);
    lv_label_set_text(status_label, "Updating...");
    lv_obj_set_style_text_color(status_label, lv_color_hex(0x667788), 0);
    lv_obj_set_style_text_font(status_label, &lv_font_montserrat_28, 0);
    lv_obj_align(status_label, LV_ALIGN_BOTTOM_MID, 0, -88);

    lv_obj_t * btn = lv_button_create(parent);
    lv_obj_set_size(btn, 180, 48);
    lv_obj_align(btn, LV_ALIGN_BOTTOM_MID, 0, -24);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x1A2838), 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x243448), LV_STATE_PRESSED);
    lv_obj_set_style_radius(btn, 12, 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_set_style_border_color(btn, lv_color_hex(0x334455), 0);
    lv_obj_add_event_cb(btn, refresh_btn_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t * btn_lbl = lv_label_create(btn);
    lv_label_set_text(btn_lbl, "Refresh");
    lv_obj_set_style_text_font(btn_lbl, &lv_font_montserrat_28, 0);
    lv_obj_center(btn_lbl);

    refresh_ui();
}

void weather_page_destroy(void)
{
    weather_page_set_active(false);
    city_label = nullptr;
    temp_label = nullptr;
    cond_label = nullptr;
    feel_val = nullptr;
    humid_val = nullptr;
    wind_val = nullptr;
    status_label = nullptr;
}
