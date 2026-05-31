#include "clock_page.h"
#include "net_time.h"
#include <Arduino.h>
#include <math.h>
#include <time.h>

static const int SCREEN_W = 480;
static const int SCREEN_H = 480;
static const int SCREEN_CX = SCREEN_W / 2;
static const int SCREEN_CY = SCREEN_H / 2;

static lv_obj_t *hour_line = nullptr;
static lv_obj_t *minute_line = nullptr;
static lv_obj_t *second_line = nullptr;
static lv_obj_t *center_dot = nullptr;
static lv_obj_t *day_label = nullptr;

static lv_point_precise_t hour_points[2];
static lv_point_precise_t minute_points[2];
static lv_point_precise_t second_points[2];

static lv_timer_t *page_timer = nullptr;

static void clear_obj_chrome(lv_obj_t * obj)
{
    if(!obj) return;
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_style_pad_row(obj, 0, 0);
    lv_obj_set_style_pad_column(obj, 0, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_radius(obj, 0, 0);
}

static void setup_hand_line(lv_obj_t * line, lv_point_precise_t * pts)
{
    lv_line_set_points_mutable(line, pts, 2);
    lv_obj_set_size(line, SCREEN_W, SCREEN_H);
    lv_obj_set_pos(line, 0, 0);
    lv_obj_add_flag(line, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_clear_flag(line, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_opa(line, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(line, 0, LV_PART_MAIN);
}

/* 与官方 Demo 相同：角度 0=12 点，圆心 (cx,cy)，整屏坐标 */
static void update_hand(lv_obj_t * line, lv_point_precise_t * pts, int cx, int cy, int length,
                        float angle_deg, lv_color_t color, int width)
{
    if(!line || !pts || length <= 0) return;

    const float rad = (angle_deg - 90.0f) * (float)M_PI / 180.0f;
    pts[0].x = (lv_value_precise_t)cx;
    pts[0].y = (lv_value_precise_t)cy;
    pts[1].x = (lv_value_precise_t)(cx + (float)length * cosf(rad));
    pts[1].y = (lv_value_precise_t)(cy + (float)length * sinf(rad));

    lv_obj_set_style_line_width(line, width, LV_PART_MAIN);
    lv_obj_set_style_line_color(line, color, LV_PART_MAIN);
    lv_obj_set_style_line_rounded(line, true, LV_PART_MAIN);
    lv_obj_set_style_line_opa(line, LV_OPA_COVER, LV_PART_MAIN);

    lv_line_set_points_mutable(line, pts, 2);
    /* set_points 会缩小控件，必须恢复整屏尺寸，圆心才对准 240,240 */
    lv_obj_set_size(line, SCREEN_W, SCREEN_H);
    lv_obj_set_pos(line, 0, 0);
    lv_obj_invalidate(line);
}

static void update_clock_hands(int sec, int minute, int hour12, int wday)
{
    const int cx = SCREEN_CX;
    const int cy = SCREEN_CY;
    const char *day_names[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

    const float hour_angle = (hour12 + minute / 60.0f) * 30.0f;
    const float minute_angle = (minute + sec / 60.0f) * 6.0f;
    const float second_angle = (float)sec * 6.0f;

    update_hand(hour_line, hour_points, cx, cy, SCREEN_CX - 120, hour_angle, lv_color_hex(0xFFFFFF), 10);
    update_hand(minute_line, minute_points, cx, cy, SCREEN_CX - 80, minute_angle, lv_color_hex(0xFFFFFF), 8);
    update_hand(second_line, second_points, cx, cy, SCREEN_CX - 30, second_angle, lv_color_hex(0xFF0000), 5);

    if(second_line) lv_obj_move_foreground(second_line);
    if(center_dot) {
        lv_obj_align(center_dot, LV_ALIGN_CENTER, 0, 0);
        lv_obj_move_foreground(center_dot);
    }

    if(day_label && wday >= 0 && wday <= 6) {
        lv_label_set_text(day_label, day_names[wday]);
    }
}

static void refresh_clock_display(void)
{
    if(net_time_synced()) {
        const time_t now = time(nullptr);
        struct tm * tp = localtime(&now);
        if(tp) {
            const int hour12 = tp->tm_hour % 12;
            update_clock_hands(tp->tm_sec, tp->tm_min, hour12, tp->tm_wday);
            return;
        }
    }

    const uint32_t boot_sec = net_time_boot_seconds();
    const int sec = (int)(boot_sec % 60U);
    const int minute = (int)((boot_sec / 60U) % 60U);
    const int hour12 = (int)((boot_sec / 3600U) % 12U);
    const int wday = (int)((boot_sec / 86400U) % 7U);
    update_clock_hands(sec, minute, hour12, wday);
}

void clock_page_refresh_now(void)
{
    refresh_clock_display();
}

void create_clock(lv_obj_t *parent, lv_event_cb_t scr_gesture_cb)
{
    lv_obj_t * page = parent ? parent : lv_screen_active();
    if(!parent) {
        lv_obj_clean(page);
    }
    lv_obj_set_size(page, SCREEN_W, SCREEN_H);
    lv_obj_set_pos(page, 0, 0);
    clear_obj_chrome(page);
    lv_obj_set_style_bg_color(page, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(page, LV_OPA_COVER, 0);
    lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(page, LV_OBJ_FLAG_OVERFLOW_VISIBLE);

    LV_IMAGE_DECLARE(bp);
    lv_obj_t * img = lv_image_create(page);
    lv_image_set_src(img, &bp);
    lv_image_set_antialias(img, false);
    lv_obj_align(img, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(img, LV_OBJ_FLAG_CLICKABLE);

    hour_line = lv_line_create(page);
    setup_hand_line(hour_line, hour_points);

    minute_line = lv_line_create(page);
    setup_hand_line(minute_line, minute_points);

    second_line = lv_line_create(page);
    setup_hand_line(second_line, second_points);

    center_dot = lv_obj_create(page);
    lv_obj_set_size(center_dot, 8, 8);
    clear_obj_chrome(center_dot);
    lv_obj_set_style_bg_color(center_dot, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(center_dot, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(center_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_clear_flag(center_dot, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(center_dot, LV_ALIGN_CENTER, 0, 0);

    day_label = lv_label_create(page);
    lv_label_set_text(day_label, "Sun");
    lv_obj_set_style_text_color(day_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_opa(day_label, LV_OPA_COVER, 0);
    lv_obj_set_style_text_font(day_label, &lv_font_montserrat_28, 0);
    lv_obj_set_pos(day_label, SCREEN_CX - 25, SCREEN_H - 180);
    lv_obj_clear_flag(day_label, LV_OBJ_FLAG_CLICKABLE);

    if(scr_gesture_cb) {
        lv_obj_add_event_cb(page, scr_gesture_cb, LV_EVENT_PRESSED, NULL);
        lv_obj_add_event_cb(page, scr_gesture_cb, LV_EVENT_PRESSING, NULL);
        lv_obj_add_event_cb(page, scr_gesture_cb, LV_EVENT_RELEASED, NULL);
    }

    if(page_timer) {
        lv_timer_delete(page_timer);
        page_timer = nullptr;
    }

    refresh_clock_display();
    lv_obj_move_foreground(second_line);
    lv_obj_move_foreground(center_dot);

    page_timer = lv_timer_create([](lv_timer_t *timer) {
        LV_UNUSED(timer);
        refresh_clock_display();
    }, 1000, NULL);
}
