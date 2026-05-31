#include "cyber_tank_page.h"
#include <Arduino.h>
#include <esp_random.h>

static const int PAGE_W = 480;
static const int PAGE_H = 480;
static const int TANK_X = 14;
static const int TANK_Y = 36;
static const int TANK_W = 452;
static const int TANK_H = 428;
static const int SAND_H = 22;
static const int WATER_TOP = 82;
static const int FISH_N = 5;
static const int BUBBLE_N = 14;
static const int PLANT_N = 8;

struct FishState {
    lv_obj_t * grp;
    lv_obj_t * body;
    lv_obj_t * tail;
    lv_obj_t * eye;
    int16_t x;
    int16_t y;
    int8_t vx;
    int8_t vy;
    lv_color_t color;
    uint8_t steer_cd;
};

struct BubbleState {
    lv_obj_t * dot;
    int16_t x;
    int16_t y;
    int8_t speed;
};

struct PlantState {
    lv_obj_t * grp;
    int16_t base_x;
    uint8_t phase;
};

static lv_obj_t * tank_inner = nullptr;
static lv_obj_t * scan_line = nullptr;
static lv_timer_t * anim_timer = nullptr;
static FishState s_fish[FISH_N];
static BubbleState s_bubbles[BUBBLE_N];
static PlantState s_plants[PLANT_N];
static bool page_built = false;
static bool page_active = false;

static int water_bottom(void) { return TANK_H - SAND_H; }
static int water_h(void) { return water_bottom() - WATER_TOP; }

static int fish_min_x(void) { return 6; }
static int fish_max_x(void) { return TANK_W - 56; }
static int fish_min_y(void) { return WATER_TOP + 12; }
static int fish_max_y(void) { return water_bottom() - 34; }

static void clear_chrome(lv_obj_t * obj)
{
    if(!obj) return;
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_shadow_width(obj, 0, 0);
    lv_obj_set_style_outline_width(obj, 0, 0);
}

static lv_obj_t * make_part(lv_obj_t * parent, int w, int h, lv_color_t c, int x, int y, int radius)
{
    lv_obj_t * o = lv_obj_create(parent);
    lv_obj_set_size(o, w, h);
    lv_obj_set_pos(o, x, y);
    clear_chrome(o);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_style_bg_color(o, c, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE);
    return o;
}

static void layout_fish(FishState * f)
{
    if(!f || !f->grp) return;

    const bool face_right = (f->vx >= 0);
    if(face_right) {
        lv_obj_set_pos(f->body, 12, 4);
        lv_obj_set_pos(f->tail, 0, 6);
        lv_obj_set_pos(f->eye, 36, 8);
    }
    else {
        lv_obj_set_pos(f->body, 4, 4);
        lv_obj_set_pos(f->tail, 38, 6);
        lv_obj_set_pos(f->eye, 8, 8);
    }
    lv_obj_set_pos(f->grp, f->x, f->y);
}

static void init_fish(FishState * f, lv_color_t color, int idx)
{
    f->color = color;
    f->grp = lv_obj_create(tank_inner);
    lv_obj_set_size(f->grp, 52, 26);
    clear_chrome(f->grp);
    lv_obj_set_style_bg_opa(f->grp, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(f->grp, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(f->grp, LV_OBJ_FLAG_CLICKABLE);

    f->body = make_part(f->grp, 34, 18, color, 12, 4, 9);
    f->tail = make_part(f->grp, 12, 14, color, 0, 6, 4);
    lv_obj_set_style_bg_opa(f->tail, LV_OPA_70, 0);
    f->eye = make_part(f->grp, 5, 5, lv_color_hex(0xE0FFFF), 36, 8, 3);

    const int span_x = fish_max_x() - fish_min_x();
    const int span_y = fish_max_y() - fish_min_y();
    f->x = (int16_t)(fish_min_x() + (esp_random() % (span_x > 0 ? span_x : 1)));
    f->y = (int16_t)(fish_min_y() + ((esp_random() + idx * 37) % (span_y > 0 ? span_y : 1)));
    f->vx = (int8_t)(((esp_random() % 3) + 1) * ((esp_random() & 1) ? 1 : -1));
    f->vy = (int8_t)(((esp_random() % 3) + 1) * ((esp_random() & 1) ? 1 : -1));
    if(f->vx == 0) f->vx = 2;
    if(f->vy == 0) f->vy = 1;
    f->steer_cd = (uint8_t)(esp_random() % 40);
    layout_fish(f);
}

static void init_plant(PlantState * p, int base_x, int height, int stem_w, lv_color_t stem_c, lv_color_t leaf_c)
{
    p->base_x = (int16_t)base_x;
    p->phase = (uint8_t)(esp_random() % 24);

    const int grp_w = stem_w + 28;
    p->grp = lv_obj_create(tank_inner);
    lv_obj_set_size(p->grp, grp_w, height);
    lv_obj_set_pos(p->grp, base_x, water_bottom() - height);
    clear_chrome(p->grp);
    lv_obj_set_style_bg_opa(p->grp, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(p->grp, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(p->grp, LV_OBJ_FLAG_CLICKABLE);

    const int stem_x = (grp_w - stem_w) / 2;
    make_part(p->grp, stem_w, height - 10, stem_c, stem_x, 10, stem_w);
    make_part(p->grp, 18, 8, leaf_c, stem_x - 14, height / 2, 4);
    make_part(p->grp, 16, 7, leaf_c, stem_x + stem_w, height / 2 + 8, 4);
    make_part(p->grp, 14, 6, leaf_c, stem_x - 4, height / 3, 3);
    make_part(p->grp, 12, 6, leaf_c, stem_x + stem_w - 6, height / 3 + 6, 3);
}

static void reset_bubble(BubbleState * b, int16_t x, int16_t y)
{
    if(y < WATER_TOP + 4) y = (int16_t)(WATER_TOP + 8);
    if(y > water_bottom() - 6) y = (int16_t)(water_bottom() - 10);

    b->x = x;
    b->y = y;
    b->speed = (int8_t)(1 + (esp_random() % 3));
    if(b->dot) {
        lv_obj_set_pos(b->dot, b->x, b->y);
        lv_obj_clear_flag(b->dot, LV_OBJ_FLAG_HIDDEN);
    }
}

static void spawn_bubbles_at(int16_t x, int16_t y)
{
    int16_t local_x = (int16_t)(x - TANK_X);
    int16_t local_y = (int16_t)(y - TANK_Y);
    if(local_y < WATER_TOP) local_y = (int16_t)(WATER_TOP + 8);

    for(int i = 0; i < 4; i++) {
        BubbleState * b = &s_bubbles[(esp_random() + i) % BUBBLE_N];
        reset_bubble(b,
                     (int16_t)(local_x + (int)(esp_random() % 24) - 12),
                     (int16_t)(local_y + (int)(esp_random() % 16) - 8));
    }
}

static void anim_timer_cb(lv_timer_t * t)
{
    LV_UNUSED(t);
    if(!page_active || !tank_inner) return;

    for(int i = 0; i < PLANT_N; i++) {
        PlantState * p = &s_plants[i];
        if(!p->grp) continue;
        p->phase++;
        const int sway = ((p->phase % 16) - 8) / 4;
        lv_obj_set_x(p->grp, p->base_x + sway);
    }

    for(int i = 0; i < FISH_N; i++) {
        FishState * f = &s_fish[i];
        f->x = (int16_t)(f->x + f->vx);
        f->y = (int16_t)(f->y + f->vy);

        if(f->x <= fish_min_x()) {
            f->x = fish_min_x();
            f->vx = (int8_t)(2 + (esp_random() % 2));
        }
        else if(f->x >= fish_max_x()) {
            f->x = fish_max_x();
            f->vx = (int8_t)(-(2 + (esp_random() % 2)));
        }

        if(f->y <= fish_min_y()) {
            f->y = fish_min_y();
            f->vy = (int8_t)(1 + (esp_random() % 2));
        }
        else if(f->y >= fish_max_y()) {
            f->y = fish_max_y();
            f->vy = (int8_t)(-(1 + (esp_random() % 2)));
        }

        if(f->steer_cd == 0) {
            f->steer_cd = (uint8_t)(20 + (esp_random() % 30));
            if(esp_random() & 1) f->vx = (int8_t)(f->vx + ((esp_random() & 1) ? 1 : -1));
            if(esp_random() & 1) f->vy = (int8_t)(f->vy + ((esp_random() & 1) ? 1 : -1));
            if(f->vx > 3) f->vx = 3;
            if(f->vx < -3) f->vx = -3;
            if(f->vy > 2) f->vy = 2;
            if(f->vy < -2) f->vy = -2;
            if(f->vx == 0) f->vx = (esp_random() & 1) ? 2 : -2;
        }
        else {
            f->steer_cd--;
        }

        layout_fish(f);
    }

    for(int i = 0; i < BUBBLE_N; i++) {
        BubbleState * b = &s_bubbles[i];
        b->y = (int16_t)(b->y - b->speed);
        if(b->y < WATER_TOP + 4) {
            reset_bubble(b,
                         (int16_t)(8 + (esp_random() % (TANK_W - 16))),
                         (int16_t)(water_bottom() - 8 - (esp_random() % 40)));
        }
        else if(b->dot) {
            lv_obj_set_pos(b->dot, b->x, b->y);
        }
    }

    if(scan_line) {
        int32_t sy = lv_obj_get_y(scan_line) + 2;
        if(sy > water_bottom() - 4) sy = WATER_TOP;
        lv_obj_set_y(scan_line, sy);
    }
}

static void tank_tap_cb(lv_event_t * e)
{
    if(lv_event_get_code(e) != LV_EVENT_CLICKED) return;

    lv_indev_t * indev = lv_indev_active();
    if(!indev) return;

    lv_point_t p;
    lv_indev_get_point(indev, &p);
    spawn_bubbles_at(p.x, p.y);
}

static void add_grid_lines(lv_obj_t * parent)
{
    static const int xs[] = {90, 180, 270, 360};
    const int grid_h = water_h();
    for(int i = 0; i < 4; i++) {
        lv_obj_t * line = lv_obj_create(parent);
        lv_obj_set_size(line, 1, grid_h);
        lv_obj_set_pos(line, xs[i], WATER_TOP);
        clear_chrome(line);
        lv_obj_set_style_bg_color(line, lv_color_hex(0x00E5FF), 0);
        lv_obj_set_style_bg_opa(line, LV_OPA_20, 0);
        lv_obj_clear_flag(line, LV_OBJ_FLAG_CLICKABLE);
    }

    lv_obj_t * hline = lv_obj_create(parent);
    lv_obj_set_size(hline, TANK_W, 1);
    lv_obj_set_pos(hline, 0, WATER_TOP + grid_h / 2);
    clear_chrome(hline);
    lv_obj_set_style_bg_color(hline, lv_color_hex(0xFF00AA), 0);
    lv_obj_set_style_bg_opa(hline, LV_OPA_20, 0);
    lv_obj_clear_flag(hline, LV_OBJ_FLAG_CLICKABLE);
}

static void create_water_layer(lv_obj_t * parent)
{
    lv_obj_t * water = lv_obj_create(parent);
    lv_obj_set_size(water, TANK_W - 4, water_h());
    lv_obj_set_pos(water, 2, WATER_TOP);
    clear_chrome(water);
    lv_obj_set_style_bg_color(water, lv_color_hex(0x0C4A6E), 0);
    lv_obj_set_style_bg_opa(water, LV_OPA_50, 0);
    lv_obj_set_style_radius(water, 0, 0);
    lv_obj_clear_flag(water, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(water, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t * surface = lv_obj_create(parent);
    lv_obj_set_size(surface, TANK_W - 4, 2);
    lv_obj_set_pos(surface, 2, WATER_TOP);
    clear_chrome(surface);
    lv_obj_set_style_bg_color(surface, lv_color_hex(0x67E8F9), 0);
    lv_obj_set_style_bg_opa(surface, LV_OPA_70, 0);
    lv_obj_clear_flag(surface, LV_OBJ_FLAG_CLICKABLE);
}

static void create_plants(void)
{
    static const struct {
        int x;
        int h;
        int w;
        uint32_t stem;
        uint32_t leaf;
    } defs[] = {
        { 18,  72, 5, 0x0D9488, 0x2DD4BF },
        { 62,  96, 6, 0x059669, 0x34D399 },
        { 118, 58, 4, 0x0F766E, 0x5EEAD4 },
        { 168, 110, 7, 0x047857, 0x6EE7B7 },
        { 238, 68, 5, 0x0D9488, 0x2DD4BF },
        { 296, 104, 6, 0x059669, 0x34D399 },
        { 352, 54, 4, 0x0F766E, 0x5EEAD4 },
        { 402, 88, 5, 0x047857, 0x6EE7B7 },
    };

    for(int i = 0; i < PLANT_N; i++) {
        init_plant(&s_plants[i],
                   defs[i].x,
                   defs[i].h,
                   defs[i].w,
                   lv_color_hex(defs[i].stem),
                   lv_color_hex(defs[i].leaf));
    }
}

void cyber_tank_page_set_active(bool active)
{
    page_active = active && page_built;
    if(!page_built) return;

    if(page_active) {
        if(anim_timer) lv_timer_resume(anim_timer);
    }
    else {
        if(anim_timer) lv_timer_pause(anim_timer);
    }
}

void create_cyber_tank_page(lv_obj_t * parent)
{
    if(!parent || page_built) return;

    lv_obj_set_size(parent, PAGE_W, PAGE_H);
    clear_chrome(parent);
    lv_obj_set_style_bg_color(parent, lv_color_hex(0x030712), 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);
    lv_obj_clear_flag(parent, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(parent, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t * tag = lv_label_create(parent);
    lv_label_set_text(tag, "CYBER");
    lv_obj_set_style_text_color(tag, lv_color_hex(0x00E5FF), 0);
    lv_obj_set_style_text_font(tag, &lv_font_montserrat_28, 0);
    lv_obj_align(tag, LV_ALIGN_TOP_LEFT, 18, 8);

    lv_obj_t * tank_frame = lv_obj_create(parent);
    lv_obj_set_size(tank_frame, TANK_W, TANK_H);
    lv_obj_set_pos(tank_frame, TANK_X, TANK_Y);
    clear_chrome(tank_frame);
    lv_obj_set_style_bg_color(tank_frame, lv_color_hex(0x020617), 0);
    lv_obj_set_style_bg_opa(tank_frame, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(tank_frame, 2, 0);
    lv_obj_set_style_border_color(tank_frame, lv_color_hex(0x00E5FF), 0);
    lv_obj_set_style_radius(tank_frame, 8, 0);
    lv_obj_clear_flag(tank_frame, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(tank_frame, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(tank_frame, tank_tap_cb, LV_EVENT_CLICKED, NULL);

    tank_inner = lv_obj_create(tank_frame);
    lv_obj_set_size(tank_inner, TANK_W, TANK_H);
    lv_obj_set_pos(tank_inner, 0, 0);
    clear_chrome(tank_inner);
    lv_obj_set_style_bg_opa(tank_inner, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(tank_inner, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(tank_inner, LV_OBJ_FLAG_CLICKABLE);

    create_water_layer(tank_inner);
    add_grid_lines(tank_inner);
    create_plants();

    scan_line = lv_obj_create(tank_inner);
    lv_obj_set_size(scan_line, TANK_W, 2);
    lv_obj_set_pos(scan_line, 0, WATER_TOP);
    clear_chrome(scan_line);
    lv_obj_set_style_bg_color(scan_line, lv_color_hex(0x00E5FF), 0);
    lv_obj_set_style_bg_opa(scan_line, LV_OPA_40, 0);
    lv_obj_clear_flag(scan_line, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t * sand = lv_obj_create(tank_frame);
    lv_obj_set_size(sand, TANK_W - 4, SAND_H);
    lv_obj_set_pos(sand, 2, TANK_H - SAND_H - 2);
    clear_chrome(sand);
    lv_obj_set_style_bg_color(sand, lv_color_hex(0x0B2A44), 0);
    lv_obj_set_style_bg_opa(sand, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(sand, 1, 0);
    lv_obj_set_style_border_color(sand, lv_color_hex(0xFF00AA), 0);
    lv_obj_set_style_border_side(sand, LV_BORDER_SIDE_TOP, 0);
    lv_obj_clear_flag(sand, LV_OBJ_FLAG_CLICKABLE);

    static const uint32_t fish_colors[] = {
        0x00FFCC, 0xFF00AA, 0xFFE600, 0x7B68FF, 0x00AAFF,
    };
    for(int i = 0; i < FISH_N; i++) {
        init_fish(&s_fish[i], lv_color_hex(fish_colors[i]), i);
    }

    for(int i = 0; i < BUBBLE_N; i++) {
        s_bubbles[i].dot = make_part(tank_inner, 6, 6, lv_color_hex(0x88EEFF), 0, 0, 3);
        lv_obj_set_style_bg_opa(s_bubbles[i].dot, LV_OPA_60, 0);
        reset_bubble(&s_bubbles[i],
                     (int16_t)(12 + (esp_random() % (TANK_W - 24))),
                     (int16_t)(WATER_TOP + 20 + (esp_random() % (water_h() - 40))));
    }

    anim_timer = lv_timer_create(anim_timer_cb, 55, NULL);
    lv_timer_pause(anim_timer);

    page_built = true;
    Serial.println("[ui] cyber tank page ready");
}
