#ifndef BLE_HID_REMOTE_H
#define BLE_HID_REMOTE_H

#include <stdint.h>
#include <stdbool.h>

/** 在 Arduino IDE 中：工具 → Bluetooth → Enabled */
bool ble_hid_begin(void);
void ble_hid_end(void);
bool ble_hid_is_active(void);
bool ble_hid_is_connected(void);
void ble_hid_send_page_down(void);
void ble_hid_send_page_up(void);
void ble_hid_send_shutter(void);
void ble_hid_send_media_prev(void);
void ble_hid_send_media_next(void);
void ble_hid_send_media_play_pause(void);
void ble_hid_poll(void);

#endif
