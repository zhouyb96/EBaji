#include <Arduino.h>
#include "bsp_lvgl_port.h"
#include "./src/port_bsp/i2c_bsp.h"
#include "./src/port_bsp/axp2101_bsp.h"
#include "app_ui.h"
#include "net_time.h"
#include "weather_service.h"
#include "clock_page.h"
#include "dice_page.h"
#include "ble_hid_remote.h"

I2cMasterBus I2cMasterBus_(GPIO_NUM_7, GPIO_NUM_8, I2C_NUM_0);

static bool s_was_time_synced = false;

void setup() {
  Serial.begin(115200);
  unsigned long t0 = millis();
  while (!Serial && (millis() - t0 < 3000)) {
    delay(10);
  }
  delay(200);
  Serial.println("[boot] LVGL V9 Test");
  Serial.flush();

  net_time_init();
  weather_init();

  Custom_PmicPortInit(&I2cMasterBus_, 0x34);
  bsp_lvgl_init(I2cMasterBus_);
  dice_sensor_init(&I2cMasterBus_);

  if(bsp_lvgl_lock(0)) {
    app_ui_init();
    bsp_lvgl_unlock();
  }
}

void loop() {
  net_time_poll();
  weather_poll();
  ble_hid_poll();

  const bool synced = net_time_synced();
  if(synced && !s_was_time_synced) {
    s_was_time_synced = true;
    if(bsp_lvgl_lock(0)) {
      clock_page_refresh_now();
      bsp_lvgl_unlock();
    }
    Serial.println("[NTP] clock updated");
  }
  if(!synced) {
    s_was_time_synced = false;
  }

  vTaskDelay(pdMS_TO_TICKS(20));
}
