#include "settings.h"
#include "settings_icons.h"
#include "countdown_page.h"
#include "answer_book.h"
#include "dice_page.h"
#include "ppt_page.h"
#include "camera_page.h"
#include "music_page.h"
#include "wifi_page.h"
#include <Arduino.h>

static const int PAGE_W = 480;
static const int PAGE_H = 480;
static const int SWIPE_BACK_DX = 50;

static const int MENU_ROW_H = 92;
static const int MENU_ICON_BOX = 56;
static const int MENU_LIST_H = 400;
static const int MENU_TEXT_LINE_SPACE = 10;

enum class SubPage : uint8_t {
    None = 0,
    Wifi,
    Countdown,
    AnswerBook,
    Dice,
    Ppt,
    Camera,
    Music,
};

static lv_obj_t * s_tile = nullptr;
static lv_obj_t * s_menu_layer = nullptr;
static lv_obj_t * s_sub_layer = nullptr;
static lv_obj_t * s_sub_content = nullptr;
static lv_obj_t * s_menu_list = nullptr;
static SubPage s_current = SubPage::None;
static settings_ui_lock_cb_t s_ui_lock_cb = nullptr;

static bool s_tile_active = false;
static bool s_menu_built = false;
static int s_menu_build_idx = 0;

struct MenuItemDef {
    const char * title;
    const char * subtitle;
    const lv_image_dsc_t * icon;
    uint32_t icon_bg;
    SubPage page;
};

static const MenuItemDef k_menu_items[] = {
    { "WiFi",         "Network",      &ic_wifi,  0x1A3A52, SubPage::Wifi },
    { "Countdown",    "Timer",        &countdown, 0x3A2E14, SubPage::Countdown },
    { "Answer Book",  "Oracle",       &book,  0x4A2A52, SubPage::AnswerBook },
    { "Dice",         "Random",       &dice,     0x1E4D2E, SubPage::Dice },
    { "PPT Remote",   "Presenter",    &remote,   0x4A3520, SubPage::Ppt },
    { "Camera",       "Shutter",      &camera,   0x333333, SubPage::Camera },
    { "Music",        "Playback",     &music,    0x5C1E38, SubPage::Music },
};

static const int MENU_ITEM_COUNT = (int)(sizeof(k_menu_items) / sizeof(k_menu_items[0]));

static lv_timer_t * s_gesture_timer = nullptr;
static lv_timer_t * s_menu_build_timer = nullptr;
static int s_gesture_start_x = 0;
static int s_gesture_start_y = 0;
static int s_gesture_current_x = 0;
static int s_gesture_current_y = 0;
static bool s_gesture_tracking = false;

static void close_sub_page(bool animate);
static lv_obj_t * make_menu_row(lv_obj_t * parent, const MenuItemDef * item);

static void cancel_menu_build_timer(void)
{
    if(s_menu_build_timer) {
        lv_timer_delete(s_menu_build_timer);
        s_menu_build_timer = nullptr;
    }
}

static void notify_ui_lock(bool lock)
{
    if(!lock && s_ui_lock_cb) {
        s_ui_lock_cb(false);
    }
}

static lv_indev_t * get_pointer_indev(void)
{
    for(lv_indev_t * indev = lv_indev_get_next(NULL); indev; indev = lv_indev_get_next(indev)) {
        if(lv_indev_get_type(indev) == LV_INDEV_TYPE_POINTER) {
            return indev;
        }
    }
    return nullptr;
}

static bool try_swipe_back(void)
{
    const int dx = s_gesture_current_x - s_gesture_start_x;
    const int dy = s_gesture_current_y - s_gesture_start_y;
    if(dx <= SWIPE_BACK_DX || LV_ABS(dx) <= LV_ABS(dy)) {
        return false;
    }

    if(s_current == SubPage::Wifi && wifi_page_overlay_open()) {
        wifi_page_close_overlay();
        return true;
    }

    close_sub_page(true);
    return true;
}

static void gesture_timer_cb(lv_timer_t * t)
{
    LV_UNUSED(t);
    if(s_current == SubPage::None) return;

    lv_indev_t * indev = get_pointer_indev();
    if(!indev) return;

    lv_point_t p;
    lv_indev_get_point(indev, &p);
    const lv_indev_state_t state = lv_indev_get_state(indev);

    if(state == LV_INDEV_STATE_PRESSED) {
        if(!s_gesture_tracking) {
            s_gesture_tracking = true;
            s_gesture_start_x = p.x;
            s_gesture_start_y = p.y;
        }
        s_gesture_current_x = p.x;
        s_gesture_current_y = p.y;
    }
    else if(s_gesture_tracking) {
        s_gesture_current_x = p.x;
        s_gesture_current_y = p.y;
        s_gesture_tracking = false;
        try_swipe_back();
    }
}

static void start_gesture_timer(void)
{
    if(!s_gesture_timer) {
        s_gesture_timer = lv_timer_create(gesture_timer_cb, 20, NULL);
    }
    s_gesture_tracking = false;
}

static void stop_gesture_timer(void)
{
    if(s_gesture_timer) {
        lv_timer_delete(s_gesture_timer);
        s_gesture_timer = nullptr;
    }
    s_gesture_tracking = false;
}

static void destroy_current_sub(void)
{
    switch(s_current) {
    case SubPage::Wifi:
        wifi_page_destroy();
        break;
    case SubPage::Countdown:
        countdown_page_destroy();
        break;
    case SubPage::Dice:
        dice_page_destroy();
        break;
    case SubPage::Ppt:
        ppt_page_destroy();
        break;
    case SubPage::Camera:
        camera_page_destroy();
        break;
    case SubPage::Music:
        music_page_destroy();
        break;
    case SubPage::AnswerBook:
        answer_book_destroy();
        break;
    default:
        break;
    }

    if(s_sub_content) {
        lv_obj_clean(s_sub_content);
    }
    s_current = SubPage::None;
}

static void close_sub_page(bool animate)
{
    LV_UNUSED(animate);
    stop_gesture_timer();
    destroy_current_sub();

    if(s_sub_layer) {
        lv_obj_add_flag(s_sub_layer, LV_OBJ_FLAG_HIDDEN);
    }
    if(s_menu_layer && s_menu_built) {
        lv_obj_clear_flag(s_menu_layer, LV_OBJ_FLAG_HIDDEN);
    }
    notify_ui_lock(false);
}

static void activate_sub(SubPage page)
{
    switch(page) {
    case SubPage::Wifi:
        wifi_page_set_active(true);
        break;
    case SubPage::Dice:
        dice_page_set_active(true);
        break;
    case SubPage::Ppt:
        ppt_page_set_active(true);
        break;
    case SubPage::Camera:
        camera_page_set_active(true);
        break;
    case SubPage::Music:
        music_page_set_active(true);
        break;
    default:
        break;
    }
}

static void open_sub_page(SubPage page)
{
    if(!s_sub_layer || !s_menu_layer || !s_sub_content) return;

    cancel_menu_build_timer();
    close_sub_page(false);

    s_current = page;
    switch(page) {
    case SubPage::Wifi:
        create_wifi_page(s_sub_content);
        break;
    case SubPage::Countdown:
        create_countdown_page(s_sub_content);
        break;
    case SubPage::AnswerBook:
        create_answer_book_page(s_sub_content);
        break;
    case SubPage::Dice:
        create_dice_page(s_sub_content);
        break;
    case SubPage::Ppt:
        create_ppt_page(s_sub_content);
        break;
    case SubPage::Camera:
        create_camera_page(s_sub_content);
        break;
    case SubPage::Music:
        create_music_page(s_sub_content);
        break;
    default:
        s_current = SubPage::None;
        return;
    }

    activate_sub(page);
    start_gesture_timer();
    lv_obj_add_flag(s_menu_layer, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(s_sub_layer, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_sub_layer);
    Serial.printf("[ui] settings sub open %u\n", (unsigned)page);
}

static void menu_item_cb(lv_event_t * e)
{
    if(lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    const SubPage page = (SubPage)(intptr_t)lv_event_get_user_data(e);
    open_sub_page(page);
}

static void style_menu_label(lv_obj_t * label)
{
    if(!label) return;
    lv_obj_set_style_text_line_space(label, MENU_TEXT_LINE_SPACE, 0);
}

static void style_menu_icon(lv_obj_t * img, const lv_image_dsc_t * icon)
{
    if(!img || !icon) return;
    lv_image_set_src(img, icon);
    const int32_t box = MENU_ICON_BOX - 10;
    const int32_t iw = icon->header.w > 0 ? icon->header.w : 1;
    const int32_t ih = icon->header.h > 0 ? icon->header.h : 1;
    const int32_t scale_w = (box * 256) / iw;
    const int32_t scale_h = (box * 256) / ih;
    const int32_t scale = scale_w < scale_h ? scale_w : scale_h;
    lv_image_set_scale(img, scale);
    lv_obj_center(img);
}

static lv_obj_t * make_menu_row(lv_obj_t * parent, const MenuItemDef * item)
{
    lv_obj_t * row = lv_button_create(parent);
    lv_obj_set_size(row, PAGE_W - 40, MENU_ROW_H);
    lv_obj_set_style_radius(row, 20, 0);
    lv_obj_set_style_bg_color(row, lv_color_hex(0x1C1C1E), 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(row, lv_color_hex(0x48484A), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_shadow_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(row, menu_item_cb, LV_EVENT_CLICKED, (void *)(intptr_t)item->page);

    lv_obj_t * icon_box = lv_obj_create(row);
    lv_obj_set_size(icon_box, MENU_ICON_BOX, MENU_ICON_BOX);
    lv_obj_align(icon_box, LV_ALIGN_LEFT_MID, 14, 0);
    lv_obj_set_style_radius(icon_box, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(icon_box, lv_color_hex(item->icon_bg), 0);
    lv_obj_set_style_bg_opa(icon_box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(icon_box, 0, 0);
    lv_obj_clear_flag(icon_box, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t * icon = lv_image_create(icon_box);
    style_menu_icon(icon, item->icon);

    lv_obj_t * title = lv_label_create(row);
    lv_label_set_text(title, item->title);
    lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
    style_menu_label(title);
    lv_obj_align(title, LV_ALIGN_LEFT_MID, 84, -14);

    lv_obj_t * sub = lv_label_create(row);
    lv_label_set_text(sub, item->subtitle);
    lv_obj_set_style_text_color(sub, lv_color_hex(0x8E8E93), 0);
    lv_obj_set_style_text_font(sub, &lv_font_montserrat_28, 0);
    style_menu_label(sub);
    lv_obj_align(sub, LV_ALIGN_LEFT_MID, 84, 16);

    return row;
}

static void menu_build_step_cb(lv_timer_t * t)
{
    LV_UNUSED(t);
    if(!s_menu_list) return;

    if(s_menu_build_idx < MENU_ITEM_COUNT) {
        make_menu_row(s_menu_list, &k_menu_items[s_menu_build_idx]);
        s_menu_build_idx++;
        return;
    }

    cancel_menu_build_timer();
    s_menu_built = true;
    if(s_tile_active && s_current == SubPage::None && s_menu_layer) {
        lv_obj_clear_flag(s_menu_layer, LV_OBJ_FLAG_HIDDEN);
    }
    Serial.println("[ui] settings menu ready");
}

static void start_menu_build(void)
{
    if(s_menu_built) {
        if(s_menu_layer && s_current == SubPage::None) {
            lv_obj_clear_flag(s_menu_layer, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }

    cancel_menu_build_timer();
    if(s_menu_list) {
        lv_obj_clean(s_menu_list);
    }
    s_menu_build_idx = 0;
    if(s_menu_layer) {
        lv_obj_clear_flag(s_menu_layer, LV_OBJ_FLAG_HIDDEN);
    }
    s_menu_build_timer = lv_timer_create(menu_build_step_cb, 80, NULL);
}

static void hide_settings_tile(void)
{
    cancel_menu_build_timer();
    close_sub_page(false);

    if(s_tile) {
        lv_obj_set_style_bg_opa(s_tile, LV_OPA_TRANSP, 0);
        lv_obj_clear_flag(s_tile, LV_OBJ_FLAG_CLICKABLE);
    }
    if(s_menu_layer) {
        lv_obj_add_flag(s_menu_layer, LV_OBJ_FLAG_HIDDEN);
    }
    if(s_sub_layer) {
        lv_obj_add_flag(s_sub_layer, LV_OBJ_FLAG_HIDDEN);
    }
    notify_ui_lock(false);
}

void settings_set_ui_lock_cb(settings_ui_lock_cb_t cb)
{
    s_ui_lock_cb = cb;
}

bool settings_sub_page_open(void)
{
    return s_current != SubPage::None;
}

void settings_leave(void)
{
    close_sub_page(false);
}

void settings_on_tile_active(bool active)
{
    if(active == s_tile_active) return;
    s_tile_active = active;

    if(active) {
        if(s_tile) {
            lv_obj_set_style_bg_opa(s_tile, LV_OPA_COVER, 0);
            lv_obj_clear_flag(s_tile, LV_OBJ_FLAG_CLICKABLE);
        }

        if(s_current != SubPage::None) {
            if(s_menu_layer) {
                lv_obj_add_flag(s_menu_layer, LV_OBJ_FLAG_HIDDEN);
            }
            if(s_sub_layer) {
                lv_obj_clear_flag(s_sub_layer, LV_OBJ_FLAG_HIDDEN);
            }
            return;
        }

        if(s_sub_layer) {
            lv_obj_add_flag(s_sub_layer, LV_OBJ_FLAG_HIDDEN);
        }
        start_menu_build();
    }
    else {
        hide_settings_tile();
    }
}

void create_settings_page(lv_obj_t * parent)
{
    s_tile = parent;
    s_tile_active = false;
    s_menu_built = false;
    s_menu_build_idx = 0;

    lv_obj_set_size(parent, PAGE_W, PAGE_H);
    lv_obj_set_style_bg_color(parent, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(parent, 0, 0);
    lv_obj_set_style_pad_all(parent, 0, 0);
    lv_obj_clear_flag(parent, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(parent, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(parent, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);

    s_menu_layer = lv_obj_create(parent);
    lv_obj_set_size(s_menu_layer, PAGE_W, PAGE_H);
    lv_obj_set_pos(s_menu_layer, 0, 0);
    lv_obj_set_style_bg_color(s_menu_layer, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s_menu_layer, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_menu_layer, 0, 0);
    lv_obj_set_style_pad_all(s_menu_layer, 0, 0);
    lv_obj_clear_flag(s_menu_layer, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_menu_layer, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);
    lv_obj_add_flag(s_menu_layer, LV_OBJ_FLAG_HIDDEN);

    s_sub_layer = lv_obj_create(parent);
    lv_obj_set_size(s_sub_layer, PAGE_W, PAGE_H);
    lv_obj_set_pos(s_sub_layer, 0, 0);
    lv_obj_set_style_bg_color(s_sub_layer, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s_sub_layer, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_sub_layer, 0, 0);
    lv_obj_set_style_pad_all(s_sub_layer, 0, 0);
    lv_obj_clear_flag(s_sub_layer, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_sub_layer, LV_OBJ_FLAG_HIDDEN);

    s_sub_content = lv_obj_create(s_sub_layer);
    lv_obj_set_size(s_sub_content, PAGE_W, PAGE_H);
    lv_obj_set_pos(s_sub_content, 0, 0);
    lv_obj_set_style_bg_opa(s_sub_content, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_sub_content, 0, 0);
    lv_obj_set_style_pad_all(s_sub_content, 0, 0);
    lv_obj_clear_flag(s_sub_content, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_sub_content, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);

    lv_obj_t * title = lv_label_create(s_menu_layer);
    lv_label_set_text(title, "Settings");
    lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
    style_menu_label(title);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 16);

    s_menu_list = lv_obj_create(s_menu_layer);
    lv_obj_set_size(s_menu_list, PAGE_W, MENU_LIST_H);
    lv_obj_align(s_menu_list, LV_ALIGN_BOTTOM_MID, 0, -8);
    lv_obj_set_style_bg_opa(s_menu_list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_menu_list, 0, 0);
    lv_obj_set_style_pad_left(s_menu_list, 0, 0);
    lv_obj_set_style_pad_right(s_menu_list, 0, 0);
    lv_obj_set_style_pad_top(s_menu_list, 10, 0);
    lv_obj_set_style_pad_bottom(s_menu_list, 10, 0);
    lv_obj_set_style_pad_row(s_menu_list, 12, 0);
    lv_obj_set_flex_flow(s_menu_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_menu_list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scroll_dir(s_menu_list, LV_DIR_VER);
    lv_obj_set_scroll_snap_y(s_menu_list, LV_SCROLL_SNAP_NONE);
    lv_obj_set_scrollbar_mode(s_menu_list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_flag(s_menu_list, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);

    s_current = SubPage::None;
}
