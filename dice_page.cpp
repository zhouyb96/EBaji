#include "dice_page.h"
#include "src/externLib/qmi8658.h"

#include <Arduino.h>
#include <math.h>
#include <string.h>
#include <esp_random.h>

static const int PAGE_W = 480;
static const int PAGE_H = 480;
static const int DICE_SIZE = 220;
static const int DOT_SIZE = 26;

static const float SHAKE_ACCEL_MS2 = 17.0f;
static const float STILL_ACCEL_MS2 = 12.5f;

/** 判定停稳：连续静止时长 */
static const uint32_t STILL_HOLD_MS = 450;
/** 至少甩动时长，避免轻碰就开摇 */
static const uint32_t MIN_SHAKE_MS = 220;
/** 从开摇到出结果的最短总时长 */
static const uint32_t MIN_ROLL_TOTAL_MS = 2400;
/** 停稳后继续翻滚减速的时长 */
static const uint32_t SETTLE_PHASE_MS = 1600;
static const uint32_t ROLL_COOLDOWN_MS = 1200;

static const uint32_t ANIM_FAST_MS = 50;
static const uint32_t ANIM_SLOW_MS = 260;

enum class RollPhase : uint8_t {
    Idle = 0,
    Shaking,
    Settling,
};

static lv_obj_t * dice_box = nullptr;
static lv_obj_t * dot_objs[9] = {};
static lv_obj_t * big_num_label = nullptr;
static lv_obj_t * hint_label = nullptr;
static lv_obj_t * status_label = nullptr;
static lv_timer_t * ui_timer = nullptr;

static qmi8658_dev_t s_qmi8658;
static bool s_sensor_ok = false;
static bool s_page_active = false;
static bool s_page_built = false;

static volatile bool s_animating = false;
static volatile uint8_t s_display_value = 1;
static volatile bool s_value_dirty = false;

static RollPhase s_phase = RollPhase::Idle;
static uint32_t s_roll_start_ms = 0;
static uint32_t s_settle_start_ms = 0;
static uint32_t s_last_motion_ms = 0;
static uint32_t s_last_roll_ms = 0;
static uint32_t s_last_anim_ms = 0;
static bool s_manual_roll = false;

static const uint8_t kPatternCount[6] = {1, 2, 3, 4, 5, 6};
static const uint8_t kPatterns[6][6] = {
    {4},
    {0, 8},
    {0, 4, 8},
    {0, 2, 6, 8},
    {0, 2, 4, 6, 8},
    {0, 3, 6, 2, 5, 8},
};

static void clear_obj_chrome(lv_obj_t * obj)
{
    if(!obj) return;
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_radius(obj, 0, 0);
}

static void roll_random_value(void)
{
    s_display_value = (uint8_t)((esp_random() % 6U) + 1U);
    s_value_dirty = true;
}

static void set_dice_value_ui(uint8_t value)
{
    if(value < 1 || value > 6) value = 1;

    if(big_num_label) {
        lv_label_set_text_fmt(big_num_label, "%u", (unsigned)value);
    }

    for(int i = 0; i < 9; i++) {
        if(dot_objs[i]) lv_obj_add_flag(dot_objs[i], LV_OBJ_FLAG_HIDDEN);
    }

    const uint8_t idx = (uint8_t)(value - 1);
    for(uint8_t i = 0; i < kPatternCount[idx]; i++) {
        const uint8_t slot = kPatterns[idx][i];
        if(slot < 9 && dot_objs[slot]) {
            lv_obj_clear_flag(dot_objs[slot], LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static uint32_t current_anim_interval_ms(void)
{
    if(s_phase != RollPhase::Settling) {
        return ANIM_FAST_MS;
    }

    const uint32_t now = millis();
    const uint32_t elapsed = now - s_settle_start_ms;
    if(elapsed >= SETTLE_PHASE_MS) {
        return ANIM_SLOW_MS;
    }

    return ANIM_FAST_MS +
           ((ANIM_SLOW_MS - ANIM_FAST_MS) * elapsed) / SETTLE_PHASE_MS;
}

static void begin_roll(bool manual)
{
    const uint32_t now = millis();
    s_phase = RollPhase::Shaking;
    s_roll_start_ms = now;
    s_settle_start_ms = 0;
    s_last_motion_ms = now;
    s_last_anim_ms = now;
    s_manual_roll = manual;
    s_animating = true;
    roll_random_value();
}

static void finish_roll(void)
{
    roll_random_value();
    s_phase = RollPhase::Idle;
    s_animating = false;
    s_manual_roll = false;
    s_last_roll_ms = millis();
}

static void enter_settling_phase(void)
{
    if(s_phase == RollPhase::Settling) return;
    s_phase = RollPhase::Settling;
    s_settle_start_ms = millis();
}

static bool motion_detected(float mag)
{
    return mag >= STILL_ACCEL_MS2;
}

static void tick_roll_animation(uint32_t now)
{
    if(!s_animating) return;

    const uint32_t interval = current_anim_interval_ms();
    if((now - s_last_anim_ms) >= interval) {
        roll_random_value();
        s_last_anim_ms = now;
    }
}

static void try_finish_settling(uint32_t now)
{
    if(s_phase != RollPhase::Settling) return;

    const bool settle_done = (now - s_settle_start_ms) >= SETTLE_PHASE_MS;
    const bool total_done = (now - s_roll_start_ms) >= MIN_ROLL_TOTAL_MS;

    if(settle_done && total_done) {
        finish_roll();
    }
}

static void poll_shake_sensor(void)
{
    if(!s_page_active) return;

    const uint32_t now = millis();

    if(s_manual_roll && s_phase == RollPhase::Shaking) {
        if((now - s_roll_start_ms) >= MIN_SHAKE_MS) {
            enter_settling_phase();
        }
        tick_roll_animation(now);
        try_finish_settling(now);
        return;
    }

    if(!s_sensor_ok) return;

    bool ready = false;
    if(qmi8658_is_data_ready(&s_qmi8658, &ready) != ESP_OK || !ready) return;

    qmi8658_data_t data = {};
    if(qmi8658_read_sensor_data(&s_qmi8658, &data) != ESP_OK) return;

    const float mag = sqrtf(data.accelX * data.accelX +
                            data.accelY * data.accelY +
                            data.accelZ * data.accelZ);

    if(s_phase == RollPhase::Idle) {
        if(mag >= SHAKE_ACCEL_MS2 && (now - s_last_roll_ms) >= ROLL_COOLDOWN_MS) {
            begin_roll(false);
        }
        return;
    }

    if(motion_detected(mag)) {
        s_last_motion_ms = now;
        if(s_phase == RollPhase::Settling && mag >= SHAKE_ACCEL_MS2) {
            /* 停稳阶段再次甩动：重新进入激烈滚动 */
            s_phase = RollPhase::Shaking;
            s_roll_start_ms = now;
        }
    }

    tick_roll_animation(now);

    if(s_phase == RollPhase::Shaking) {
        const bool held_still = (now - s_last_motion_ms) >= STILL_HOLD_MS;
        const bool shook_enough = (now - s_roll_start_ms) >= MIN_SHAKE_MS;
        if(held_still && shook_enough) {
            enter_settling_phase();
        }
    }

    try_finish_settling(now);
}

static void ui_timer_cb(lv_timer_t * timer)
{
    LV_UNUSED(timer);

    poll_shake_sensor();

    if(s_value_dirty) {
        s_value_dirty = false;
        set_dice_value_ui(s_display_value);
    }

    if(status_label) {
        if(s_animating) {
            if(s_phase == RollPhase::Settling) {
                lv_label_set_text(status_label, "Settling...");
            }
            else {
                lv_label_set_text(status_label, "Rolling...");
            }
        }
        else {
            lv_label_set_text_fmt(status_label, "No. %u", (unsigned)s_display_value);
        }
    }
}

static void manual_roll_cb(lv_event_t * e)
{
    if(lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    if(s_animating) return;
    if((millis() - s_last_roll_ms) < ROLL_COOLDOWN_MS) return;

    begin_roll(true);
}

static void create_dot_grid(lv_obj_t * dice_parent)
{
    const int pos[3] = {DICE_SIZE / 4, DICE_SIZE / 2, (DICE_SIZE * 3) / 4};

    for(int row = 0; row < 3; row++) {
        for(int col = 0; col < 3; col++) {
            const int idx = row * 3 + col;
            lv_obj_t * dot = lv_obj_create(dice_parent);
            lv_obj_set_size(dot, DOT_SIZE, DOT_SIZE);
            clear_obj_chrome(dot);
            lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_color(dot, lv_color_hex(0x222222), 0);
            lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
            lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_pos(dot, pos[col] - DOT_SIZE / 2, pos[row] - DOT_SIZE / 2);
            lv_obj_add_flag(dot, LV_OBJ_FLAG_HIDDEN);
            dot_objs[idx] = dot;
        }
    }
}

void dice_sensor_init(I2cMasterBus * i2c_bus)
{
    if(!i2c_bus) return;

    memset(&s_qmi8658, 0, sizeof(s_qmi8658));
    esp_err_t ret = qmi8658_init(&s_qmi8658, i2c_bus->Get_I2cBusHandle(), QMI8658_ADDRESS_HIGH);
    if(ret != ESP_OK) {
        memset(&s_qmi8658, 0, sizeof(s_qmi8658));
        ret = qmi8658_init(&s_qmi8658, i2c_bus->Get_I2cBusHandle(), QMI8658_ADDRESS_LOW);
    }

    if(ret != ESP_OK) {
        Serial.printf("[dice] QMI8658 init failed: %d\n", (int)ret);
        s_sensor_ok = false;
        return;
    }

    qmi8658_set_accel_range(&s_qmi8658, QMI8658_ACCEL_RANGE_8G);
    qmi8658_set_accel_odr(&s_qmi8658, QMI8658_ACCEL_ODR_250HZ);
    qmi8658_set_gyro_range(&s_qmi8658, QMI8658_GYRO_RANGE_512DPS);
    qmi8658_set_gyro_odr(&s_qmi8658, QMI8658_GYRO_ODR_250HZ);
    qmi8658_set_accel_unit_mps2(&s_qmi8658, true);
    qmi8658_set_gyro_unit_rads(&s_qmi8658, true);

    s_sensor_ok = true;
    s_display_value = (uint8_t)((esp_random() % 6U) + 1U);
    s_value_dirty = true;
    Serial.println("[dice] QMI8658 ready (poll on dice page only)");
}

void dice_page_set_active(bool active)
{
    s_page_active = active && s_page_built;
    if(active && s_page_built) {
        s_phase = RollPhase::Idle;
        s_animating = false;
        s_manual_roll = false;
    }
}

void create_dice_page(lv_obj_t * parent)
{
    if(!parent || s_page_built) return;

    lv_obj_set_size(parent, PAGE_W, PAGE_H);
    clear_obj_chrome(parent);
    lv_obj_set_style_bg_color(parent, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);
    lv_obj_clear_flag(parent, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t * title = lv_label_create(parent);
    lv_label_set_text(title, "Dice");
    lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 28);

    hint_label = lv_label_create(parent);
    lv_label_set_text(hint_label, s_sensor_ok ? "Shake hard" : "IMU offline");
    lv_obj_set_style_text_color(hint_label, lv_color_hex(0x888888), 0);
    lv_obj_set_style_text_font(hint_label, &lv_font_montserrat_28, 0);
    lv_obj_align(hint_label, LV_ALIGN_TOP_MID, 0, 66);

    dice_box = lv_obj_create(parent);
    lv_obj_set_size(dice_box, DICE_SIZE, DICE_SIZE);
    lv_obj_align(dice_box, LV_ALIGN_CENTER, 0, 0);
    clear_obj_chrome(dice_box);
    lv_obj_set_style_bg_color(dice_box, lv_color_hex(0xEEEEEE), 0);
    lv_obj_set_style_bg_opa(dice_box, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(dice_box, 20, 0);
    lv_obj_clear_flag(dice_box, LV_OBJ_FLAG_SCROLLABLE);

    big_num_label = lv_label_create(dice_box);
    lv_label_set_text(big_num_label, "1");
    lv_obj_set_style_text_color(big_num_label, lv_color_hex(0x333333), 0);
    lv_obj_set_style_text_font(big_num_label, &lv_font_montserrat_28, 0);
    lv_obj_align(big_num_label, LV_ALIGN_CENTER, 0, 0);
    lv_obj_add_flag(big_num_label, LV_OBJ_FLAG_HIDDEN);

    create_dot_grid(dice_box);

    // status_label = lv_label_create(parent);
    // lv_label_set_text(status_label, "No. 1");
    // lv_obj_set_style_text_color(status_label, lv_color_hex(0xFFFFFF), 0);
    // lv_obj_set_style_text_font(status_label, &lv_font_montserrat_28, 0);
    // lv_obj_align(status_label, LV_ALIGN_BOTTOM_MID, 0, -108);

    // lv_obj_t * roll_btn = lv_button_create(parent);
    // lv_obj_set_size(roll_btn, 160, 48);
    // lv_obj_align(roll_btn, LV_ALIGN_BOTTOM_MID, 0, -40);
    // lv_obj_set_style_bg_color(roll_btn, lv_color_hex(0x333333), 0);
    // lv_obj_set_style_radius(roll_btn, 10, 0);
    // lv_obj_add_event_cb(roll_btn, manual_roll_cb, LV_EVENT_CLICKED, NULL);

    // lv_obj_t * roll_lbl = lv_label_create(roll_btn);
    // lv_label_set_text(roll_lbl, "Tap");
    // lv_obj_set_style_text_color(roll_lbl, lv_color_hex(0xFFFFFF), 0);
    // lv_obj_center(roll_lbl);

    if(ui_timer) {
        lv_timer_delete(ui_timer);
    }
    ui_timer = lv_timer_create(ui_timer_cb, 50, NULL);

    set_dice_value_ui(s_display_value);
    s_page_built = true;
    Serial.println("[dice] page created");
}

void dice_page_destroy(void)
{
    dice_page_set_active(false);
    if(ui_timer) {
        lv_timer_delete(ui_timer);
        ui_timer = nullptr;
    }
    dice_box = nullptr;
    big_num_label = nullptr;
    hint_label = nullptr;
    status_label = nullptr;
    for(int i = 0; i < 9; i++) {
        dot_objs[i] = nullptr;
    }
    s_page_built = false;
    s_page_active = false;
    s_animating = false;
    s_phase = RollPhase::Idle;
}
