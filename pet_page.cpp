#include "pet_page.h"
#include <Arduino.h>

static const int PAGE_W = 480;
static const int PAGE_H = 480;

enum class PetExpr : uint8_t {
    Normal = 0,
    Happy,
    Blink,
    Sleepy,
    Surprise,
    Shy,
    Yummy,
    Wink,
    COUNT,
};

struct ExprDef {
    const char * mouth;
    lv_opa_t blush_opa;
    bool show_pupils;
    bool show_sleep_z;
    bool wink_left;
};

static const ExprDef EXPR_TABLE[] = {
    { "u", LV_OPA_40, true,  false, false },
    { "w", LV_OPA_60, true,  false, false },
    { "u", LV_OPA_40, false, false, false },
    { "~", LV_OPA_30, false, true,  false },
    { "o", LV_OPA_50, true,  false, false },
    { ".", LV_OPA_70, true,  false, false },
    { "3", LV_OPA_50, true,  false, false },
    { "u", LV_OPA_40, true,  false, true  },
};

static lv_obj_t * pet_hit = nullptr;
static lv_obj_t * mouth = nullptr;
static lv_obj_t * blush_l = nullptr;
static lv_obj_t * blush_r = nullptr;
static lv_obj_t * eye_l = nullptr;
static lv_obj_t * eye_r = nullptr;
static lv_obj_t * lid_l = nullptr;
static lv_obj_t * lid_r = nullptr;
static lv_obj_t * pupil_l = nullptr;
static lv_obj_t * pupil_r = nullptr;
static lv_obj_t * shine_l = nullptr;
static lv_obj_t * shine_r = nullptr;
static lv_obj_t * sleep_z = nullptr;
static lv_obj_t * bubble = nullptr;
static lv_timer_t * bubble_timer = nullptr;
static lv_timer_t * expr_timer = nullptr;
static lv_timer_t * blink_timer = nullptr;

static bool page_built = false;
static bool page_active = false;
static bool tap_busy = false;
static PetExpr current_expr = PetExpr::Normal;
static int32_t pet_base_y = 0;
static int32_t press_x = 0;
static int32_t press_y = 0;

static const char * TAP_MSGS[] = {
    "Meow~",
    "So soft!",
    "Hehe!",
    "Purr purr",
    "Boing!",
    "Hi hi~",
    "Mlem!",
    "Nyaa~",
};

static void clear_chrome(lv_obj_t * obj)
{
    if(!obj) return;
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_shadow_width(obj, 0, 0);
    lv_obj_set_style_outline_width(obj, 0, 0);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_CLICKABLE);
}

static lv_obj_t * make_dot(lv_obj_t * parent, int w, int h, lv_color_t c, int x, int y)
{
    lv_obj_t * o = lv_obj_create(parent);
    lv_obj_set_size(o, w, h);
    lv_obj_set_pos(o, x, y);
    clear_chrome(o);
    lv_obj_set_style_radius(o, (w > h ? w : h), 0);
    lv_obj_set_style_bg_color(o, c, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    return o;
}

static void apply_expression(PetExpr expr)
{
    if(!mouth) return;

    if((uint8_t)expr >= (uint8_t)PetExpr::COUNT) expr = PetExpr::Normal;
    current_expr = expr;

    const ExprDef & def = EXPR_TABLE[(uint8_t)expr];
    lv_label_set_text(mouth, def.mouth);

    if(blush_l) lv_obj_set_style_bg_opa(blush_l, def.blush_opa, 0);
    if(blush_r) lv_obj_set_style_bg_opa(blush_r, def.blush_opa, 0);

    const bool closed_l = !def.show_pupils || def.wink_left;
    const bool closed_r = !def.show_pupils;
    const bool open_l = !closed_l;
    const bool open_r = !closed_r;

    if(eye_l) {
        if(open_l) lv_obj_clear_flag(eye_l, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(eye_l, LV_OBJ_FLAG_HIDDEN);
    }
    if(eye_r) {
        if(open_r) lv_obj_clear_flag(eye_r, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(eye_r, LV_OBJ_FLAG_HIDDEN);
    }
    if(lid_l) {
        if(closed_l) lv_obj_clear_flag(lid_l, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(lid_l, LV_OBJ_FLAG_HIDDEN);
    }
    if(lid_r) {
        if(closed_r) lv_obj_clear_flag(lid_r, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(lid_r, LV_OBJ_FLAG_HIDDEN);
    }

    const bool show_pupil_l = open_l;
    const bool show_pupil_r = open_r;

    if(pupil_l) {
        if(show_pupil_l) lv_obj_clear_flag(pupil_l, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(pupil_l, LV_OBJ_FLAG_HIDDEN);
    }
    if(pupil_r) {
        if(show_pupil_r) lv_obj_clear_flag(pupil_r, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(pupil_r, LV_OBJ_FLAG_HIDDEN);
    }
    if(shine_l) {
        if(show_pupil_l) lv_obj_clear_flag(shine_l, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(shine_l, LV_OBJ_FLAG_HIDDEN);
    }
    if(shine_r) {
        if(show_pupil_r) lv_obj_clear_flag(shine_r, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(shine_r, LV_OBJ_FLAG_HIDDEN);
    }
    if(sleep_z) {
        if(def.show_sleep_z) lv_obj_clear_flag(sleep_z, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(sleep_z, LV_OBJ_FLAG_HIDDEN);
    }
}

static PetExpr pick_random_expression(bool allow_blink)
{
    const int count = (int)PetExpr::COUNT;
    PetExpr next;
    do {
        next = (PetExpr)random(0, count);
    } while(next == current_expr || (!allow_blink && next == PetExpr::Blink));
    return next;
}

static void blink_restore_cb(lv_timer_t * t)
{
    LV_UNUSED(t);
    if(blink_timer) {
        lv_timer_delete(blink_timer);
        blink_timer = nullptr;
    }
    if(!page_active || tap_busy) return;
    apply_expression(pick_random_expression(true));
}

static void show_blink_moment(void)
{
    apply_expression(PetExpr::Blink);
    if(blink_timer) lv_timer_delete(blink_timer);
    blink_timer = lv_timer_create(blink_restore_cb, 160, NULL);
    lv_timer_set_repeat_count(blink_timer, 1);
}

static void expr_timer_cb(lv_timer_t * t)
{
    LV_UNUSED(t);
    if(!page_active || tap_busy) return;

    PetExpr next = pick_random_expression(true);
    if(next == PetExpr::Blink) {
        show_blink_moment();
        return;
    }
    apply_expression(next);
}

static void anim_set_y(void * obj, int32_t v)
{
    lv_obj_set_y((lv_obj_t *)obj, v);
}

static void hide_bubble_timer_cb(lv_timer_t * t)
{
    LV_UNUSED(t);
    if(bubble) lv_obj_add_flag(bubble, LV_OBJ_FLAG_HIDDEN);
    tap_busy = false;
    if(bubble_timer) {
        lv_timer_delete(bubble_timer);
        bubble_timer = nullptr;
    }
    if(page_active) apply_expression(pick_random_expression(true));
}

static void bounce_down_ready_cb(lv_anim_t * a)
{
    LV_UNUSED(a);
    tap_busy = false;
}

static void bounce_up_ready_cb(lv_anim_t * a)
{
    if(!pet_hit) return;

    lv_anim_t down;
    lv_anim_init(&down);
    lv_anim_set_var(&down, pet_hit);
    lv_anim_set_values(&down, pet_base_y - 14, pet_base_y);
    lv_anim_set_time(&down, 160);
    lv_anim_set_path_cb(&down, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&down, anim_set_y);
    lv_anim_set_ready_cb(&down, bounce_down_ready_cb);
    lv_anim_start(&down);
}

static void play_tap_feedback(const char * msg)
{
    if(!pet_hit || !bubble) return;

    tap_busy = true;

    PetExpr face = pick_random_expression(false);
    if(face == PetExpr::Blink) face = PetExpr::Happy;
    apply_expression(face);

    lv_label_set_text(bubble, msg);
    lv_obj_clear_flag(bubble, LV_OBJ_FLAG_HIDDEN);

    lv_anim_t up;
    lv_anim_init(&up);
    lv_anim_set_var(&up, pet_hit);
    lv_anim_set_values(&up, pet_base_y, pet_base_y - 14);
    lv_anim_set_time(&up, 120);
    lv_anim_set_path_cb(&up, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&up, anim_set_y);
    lv_anim_set_ready_cb(&up, bounce_up_ready_cb);
    lv_anim_start(&up);

    if(bubble_timer) lv_timer_delete(bubble_timer);
    bubble_timer = lv_timer_create(hide_bubble_timer_cb, 1400, NULL);
    lv_timer_set_repeat_count(bubble_timer, 1);
}

static void pet_press_cb(lv_event_t * e)
{
    if(lv_event_get_code(e) != LV_EVENT_PRESSED) return;

    lv_indev_t * indev = lv_indev_active();
    if(!indev) return;

    lv_point_t p;
    lv_indev_get_point(indev, &p);
    press_x = p.x;
    press_y = p.y;
}

static void pet_release_cb(lv_event_t * e)
{
    if(lv_event_get_code(e) != LV_EVENT_RELEASED) return;
    if(tap_busy) return;

    lv_indev_t * indev = lv_indev_active();
    if(!indev) return;

    lv_point_t p;
    lv_indev_get_point(indev, &p);
    if(LV_ABS(p.x - press_x) > 24 || LV_ABS(p.y - press_y) > 24) {
        return;
    }

    const int n = (int)(sizeof(TAP_MSGS) / sizeof(TAP_MSGS[0]));
    play_tap_feedback(TAP_MSGS[random(0, n)]);
}

static void build_pet_face(lv_obj_t * parent)
{
    make_dot(parent, 52, 52, lv_color_hex(0xFF9EC5), 58, 8);
    make_dot(parent, 52, 52, lv_color_hex(0xFF9EC5), 190, 8);
    make_dot(parent, 28, 28, lv_color_hex(0xFFB8D6), 70, 20);
    make_dot(parent, 28, 28, lv_color_hex(0xFFB8D6), 202, 20);

    lv_obj_t * body = lv_obj_create(parent);
    lv_obj_set_size(body, 210, 190);
    lv_obj_set_pos(body, 45, 52);
    clear_chrome(body);
    lv_obj_set_style_radius(body, 95, 0);
    lv_obj_set_style_bg_color(body, lv_color_hex(0xFFC4DB), 0);
    lv_obj_set_style_bg_opa(body, LV_OPA_COVER, 0);

    make_dot(parent, 120, 90, lv_color_hex(0xFFD6E8), 90, 118);

    blush_l = make_dot(parent, 36, 20, lv_color_hex(0xFF8FAB), 62, 168);
    blush_r = make_dot(parent, 36, 20, lv_color_hex(0xFF8FAB), 202, 168);

    eye_l = make_dot(parent, 46, 54, lv_color_hex(0xFFFFFF), 88, 118);
    eye_r = make_dot(parent, 46, 54, lv_color_hex(0xFFFFFF), 166, 118);
    pupil_l = make_dot(parent, 20, 24, lv_color_hex(0x3D2433), 104, 136);
    pupil_r = make_dot(parent, 20, 24, lv_color_hex(0x3D2433), 176, 136);
    shine_l = make_dot(parent, 10, 10, lv_color_hex(0xFFFFFF), 108, 140);
    shine_r = make_dot(parent, 10, 10, lv_color_hex(0xFFFFFF), 180, 140);

    lid_l = make_dot(parent, 42, 12, lv_color_hex(0x5A3344), 90, 140);
    lid_r = make_dot(parent, 42, 12, lv_color_hex(0x5A3344), 168, 140);
    lv_obj_set_style_radius(lid_l, 6, 0);
    lv_obj_set_style_radius(lid_r, 6, 0);
    lv_obj_add_flag(lid_l, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(lid_r, LV_OBJ_FLAG_HIDDEN);

    mouth = lv_label_create(parent);
    lv_obj_set_style_text_color(mouth, lv_color_hex(0x5A3344), 0);
    lv_obj_set_style_text_font(mouth, &lv_font_montserrat_28, 0);
    lv_obj_set_pos(mouth, 138, 182);

    sleep_z = lv_label_create(parent);
    lv_label_set_text(sleep_z, "Z z z");
    lv_obj_set_style_text_color(sleep_z, lv_color_hex(0x997788), 0);
    lv_obj_set_style_text_font(sleep_z, &lv_font_montserrat_28, 0);
    lv_obj_set_pos(sleep_z, 210, 24);
    lv_obj_add_flag(sleep_z, LV_OBJ_FLAG_HIDDEN);

    apply_expression(PetExpr::Normal);
}

void pet_page_set_active(bool active)
{
    page_active = active && page_built;
    if(!page_built) return;

    if(page_active) {
        apply_expression(pick_random_expression(true));
        if(expr_timer) lv_timer_resume(expr_timer);
    }
    else {
        tap_busy = false;
        if(bubble_timer) {
            lv_timer_delete(bubble_timer);
            bubble_timer = nullptr;
        }
        if(blink_timer) {
            lv_timer_delete(blink_timer);
            blink_timer = nullptr;
        }
        if(expr_timer) lv_timer_pause(expr_timer);
        if(bubble) lv_obj_add_flag(bubble, LV_OBJ_FLAG_HIDDEN);
        apply_expression(PetExpr::Normal);
        if(pet_hit) lv_obj_set_y(pet_hit, pet_base_y);
    }
}

void create_pet_page(lv_obj_t * parent)
{
    if(!parent || page_built) return;

    lv_obj_set_size(parent, PAGE_W, PAGE_H);
    clear_chrome(parent);
    lv_obj_set_style_bg_color(parent, lv_color_hex(0xFFF5FA), 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);
    lv_obj_clear_flag(parent, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(parent, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(parent, LV_OBJ_FLAG_GESTURE_BUBBLE);

    lv_obj_t * title = lv_label_create(parent);
    lv_label_set_text(title, "Momo");
    lv_obj_set_style_text_color(title, lv_color_hex(0xFF6B9D), 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 24);

    lv_obj_t * sub = lv_label_create(parent);
    lv_label_set_text(sub, "Tap the kitty!");
    lv_obj_set_style_text_color(sub, lv_color_hex(0xAA7799), 0);
    lv_obj_set_style_text_font(sub, &lv_font_montserrat_28, 0);
    lv_obj_align(sub, LV_ALIGN_TOP_MID, 0, 56);

    bubble = lv_label_create(parent);
    lv_obj_set_width(bubble, 320);
    lv_label_set_long_mode(bubble, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(bubble, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(bubble, lv_color_hex(0xBB6688), 0);
    lv_obj_set_style_text_font(bubble, &lv_font_montserrat_28, 0);
    lv_obj_align(bubble, LV_ALIGN_TOP_MID, 0, 96);
    lv_obj_add_flag(bubble, LV_OBJ_FLAG_HIDDEN);

    pet_hit = lv_obj_create(parent);
    lv_obj_set_size(pet_hit, 300, 280);
    lv_obj_align(pet_hit, LV_ALIGN_CENTER, 0, 36);
    clear_chrome(pet_hit);
    lv_obj_set_style_bg_opa(pet_hit, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(pet_hit, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(pet_hit, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(pet_hit, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);
    lv_obj_add_event_cb(pet_hit, pet_press_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(pet_hit, pet_release_cb, LV_EVENT_RELEASED, NULL);
    pet_base_y = lv_obj_get_y(pet_hit);

    build_pet_face(pet_hit);

    if(expr_timer) lv_timer_delete(expr_timer);
    expr_timer = lv_timer_create(expr_timer_cb, 3800, NULL);
    lv_timer_pause(expr_timer);

    page_built = true;
    page_active = false;
    Serial.println("[pet] page created");
}
