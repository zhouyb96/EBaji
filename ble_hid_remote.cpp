#include "ble_hid_remote.h"
#include <Arduino.h>

#if defined(CONFIG_BT_ENABLED) && (defined(CONFIG_NIMBLE_ENABLED) || defined(CONFIG_BLUEDROID_ENABLED))

#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEHIDDevice.h>
#include <BLESecurity.h>

static const uint8_t HID_KEY_PAGE_UP = 0x4B;
static const uint8_t HID_KEY_PAGE_DOWN = 0x4E;

static const uint16_t HID_USAGE_VOLUME_UP = 0x00E9;
static const uint16_t HID_USAGE_SCAN_PREV = 0x00B6;
static const uint16_t HID_USAGE_SCAN_NEXT = 0x00B5;
static const uint16_t HID_USAGE_PLAY_PAUSE = 0x00CD;

static const size_t HID_KB_LEN = 8;
static const size_t HID_FULL_LEN = 10;

static const uint8_t kHidReportMap[] = {
    0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, 0x01,
    0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00,
    0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
    0x95, 0x01, 0x75, 0x08, 0x81, 0x01, 0x95, 0x06,
    0x75, 0x08, 0x15, 0x00, 0x25, 0x65, 0x05, 0x07,
    0x19, 0x00, 0x29, 0x65, 0x81, 0x00,
    0x05, 0x0C, 0x15, 0x00, 0x26, 0xFF, 0x03,
    0x19, 0x00, 0x2A, 0xFF, 0x03, 0x75, 0x10,
    0x95, 0x01, 0x81, 0x00, 0xC0,
};

enum class HidPhase : uint8_t {
    Idle = 0,
    WaitRelease,
};

static BLEHIDDevice * s_hid = nullptr;
static BLECharacteristic * s_input = nullptr;
static bool s_active = false;
static bool s_connected = false;

static HidPhase s_phase = HidPhase::Idle;
static uint32_t s_phase_ms = 0;
static bool s_full_report = false;
static volatile uint16_t s_consumer_pending = 0;
static volatile uint8_t s_key_pending = 0;

class PptServerCb : public BLEServerCallbacks {
    void onConnect(BLEServer * server) override
    {
        (void)server;
        s_connected = true;
        Serial.println("[ble] connected");
    }

    void onDisconnect(BLEServer * server) override
    {
        (void)server;
        s_connected = false;
        s_phase = HidPhase::Idle;
        s_consumer_pending = 0;
        s_key_pending = 0;
        Serial.println("[ble] disconnected");
        if(s_active) {
            BLEDevice::startAdvertising();
        }
    }
};

class PptSecurityCb : public BLESecurityCallbacks {
    bool onSecurityRequest() override { return true; }
    uint32_t onPassKeyRequest() override { return 0; }
    void onPassKeyNotify(uint32_t pass_key) override { (void)pass_key; }
    bool onConfirmPIN(uint32_t pass_key) override { (void)pass_key; return true; }

#if defined(CONFIG_BLUEDROID_ENABLED)
    void onAuthenticationComplete(esp_ble_auth_cmpl_t auth_cmpl) override
    {
        if(auth_cmpl.success) Serial.println("[ble] pairing ok");
    }
#elif defined(CONFIG_NIMBLE_ENABLED)
    void onAuthenticationComplete(ble_gap_conn_desc * desc) override
    {
        if(desc && desc->sec_state.encrypted) Serial.println("[ble] pairing ok");
    }
#endif
};

static bool can_send(void)
{
    if(!s_active || !s_connected || !s_input) return false;
    BLEServer * server = BLEDevice::getServer();
    return server && server->getConnectedCount() > 0;
}

static bool notify_report(const uint8_t * data, size_t len)
{
    if(!can_send() || !data || len == 0) return false;
    s_input->setValue((uint8_t *)data, len);
    s_input->notify();
    return true;
}

static void begin_consumer(uint16_t usage)
{
    if(usage == 0) return;

    uint8_t report[HID_FULL_LEN] = {0};
    report[8] = (uint8_t)(usage & 0xFF);
    report[9] = (uint8_t)(usage >> 8);
    if(!notify_report(report, HID_FULL_LEN)) return;

    s_full_report = true;
    s_phase = HidPhase::WaitRelease;
    s_phase_ms = millis();
}

static void begin_key(uint8_t key)
{
    if(!key) return;

    uint8_t report[HID_KB_LEN] = {0};
    report[2] = key;
    if(!notify_report(report, HID_KB_LEN)) return;

    s_full_report = false;
    s_phase = HidPhase::WaitRelease;
    s_phase_ms = millis();
}

static void release_now(void)
{
    if(s_full_report) {
        uint8_t report[HID_FULL_LEN] = {0};
        notify_report(report, HID_FULL_LEN);
    }
    else {
        uint8_t report[HID_KB_LEN] = {0};
        notify_report(report, HID_KB_LEN);
    }
}

bool ble_hid_begin(void)
{
    if(s_active) return true;

    BLEDevice::init("ESP32 Remote");
    BLEDevice::setPower(ESP_PWR_LVL_P9);

    BLESecurity * security = new BLESecurity();
    security->setCapability(ESP_IO_CAP_NONE);
    security->setAuthenticationMode(true, false, true);
    BLEDevice::setSecurityCallbacks(new PptSecurityCb());

    BLEServer * server = BLEDevice::createServer();
    server->setCallbacks(new PptServerCb());

    s_hid = new BLEHIDDevice(server);
    s_hid->manufacturer()->setValue("Waveshare");
    s_hid->pnp(0x02, 0x05ac, 0x82ac, 0x0210);
    s_hid->hidInfo(0x00, 0x02);
    s_hid->reportMap((uint8_t *)kHidReportMap, sizeof(kHidReportMap));
    s_input = s_hid->inputReport(1);
    s_hid->setBatteryLevel(100);
    s_hid->startServices();

    BLEAdvertising * adv = BLEDevice::getAdvertising();
    adv->setAppearance(HID_KEYBOARD);
    adv->addServiceUUID(s_hid->hidService()->getUUID());
    adv->setScanResponse(true);
    adv->setMinPreferred(0x06);
    adv->setMaxPreferred(0x12);
    BLEDevice::startAdvertising();

    s_active = true;
    s_connected = false;
    s_phase = HidPhase::Idle;
    Serial.println("[ble] HID advertising");
    return true;
}

void ble_hid_end(void)
{
    if(!s_active) return;

    s_consumer_pending = 0;
    s_key_pending = 0;
    s_phase = HidPhase::Idle;

    BLEDevice::getAdvertising()->stop();
    BLEDevice::deinit(true);
    s_hid = nullptr;
    s_input = nullptr;
    s_active = false;
    s_connected = false;
    Serial.println("[ble] HID stopped");
}

bool ble_hid_is_active(void)
{
    return s_active;
}

bool ble_hid_is_connected(void)
{
    return s_active && s_connected;
}

void ble_hid_send_page_down(void)
{
    s_key_pending = HID_KEY_PAGE_DOWN;
}

void ble_hid_send_page_up(void)
{
    s_key_pending = HID_KEY_PAGE_UP;
}

void ble_hid_send_shutter(void)
{
    s_consumer_pending = HID_USAGE_VOLUME_UP;
}

void ble_hid_send_media_prev(void)
{
    s_consumer_pending = HID_USAGE_SCAN_PREV;
}

void ble_hid_send_media_next(void)
{
    s_consumer_pending = HID_USAGE_SCAN_NEXT;
}

void ble_hid_send_media_play_pause(void)
{
    s_consumer_pending = HID_USAGE_PLAY_PAUSE;
}

void ble_hid_poll(void)
{
    if(!can_send()) {
        s_phase = HidPhase::Idle;
        return;
    }

    const uint32_t now = millis();

    if(s_phase == HidPhase::WaitRelease) {
        if(now - s_phase_ms < 30) return;
        release_now();
        s_phase = HidPhase::Idle;
        return;
    }

    if(s_consumer_pending) {
        const uint16_t usage = s_consumer_pending;
        s_consumer_pending = 0;
        begin_consumer(usage);
        return;
    }

    if(s_key_pending) {
        const uint8_t key = s_key_pending;
        s_key_pending = 0;
        begin_key(key);
    }
}

#else

bool ble_hid_begin(void)
{
    Serial.println("[ble] BT disabled: enable Bluetooth in Arduino IDE Tools menu");
    return false;
}

void ble_hid_end(void) {}
bool ble_hid_is_active(void) { return false; }
bool ble_hid_is_connected(void) { return false; }
void ble_hid_send_page_down(void) {}
void ble_hid_send_page_up(void) {}
void ble_hid_send_shutter(void) {}
void ble_hid_send_media_prev(void) {}
void ble_hid_send_media_next(void) {}
void ble_hid_send_media_play_pause(void) {}
void ble_hid_poll(void) {}

#endif
