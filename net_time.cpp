#include "net_time.h"
#include "user_config.h"

#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>
#include <time.h>
#include <string.h>

#if __has_include(<esp_sntp.h>)
#include <esp_sntp.h>
#define NET_TIME_HAS_SNTP 1
#endif

#ifndef NTP_GMT_OFFSET_SEC
#define NTP_GMT_OFFSET_SEC (8 * 3600)
#endif
#ifndef NTP_DAYLIGHT_OFFSET_SEC
#define NTP_DAYLIGHT_OFFSET_SEC 0
#endif
#ifndef NTP_SERVER_PRIMARY
#define NTP_SERVER_PRIMARY "ntp.aliyun.com"
#endif
#ifndef NTP_SERVER_SECONDARY
#define NTP_SERVER_SECONDARY "pool.ntp.org"
#endif
#ifndef NTP_RETRY_INTERVAL_MS
#define NTP_RETRY_INTERVAL_MS 10000
#endif
#ifndef WIFI_AUTO_CONNECT_ON_BOOT
#define WIFI_AUTO_CONNECT_ON_BOOT 1
#endif

static const time_t kMinValidEpoch = 1700000000;

static bool want_wifi = false;
static bool time_synced = false;
static bool sntp_started = false;
static uint32_t last_ntp_attempt_ms = 0;
static uint32_t boot_ms = 0;
static wl_status_t last_logged_status = (wl_status_t)255;
static uint32_t last_status_log_ms = 0;
static uint32_t wifi_begin_ms = 0;

static char stored_ssid[33] = {};
static char stored_pass[65] = {};

static bool scan_busy = false;
static int scan_result_count = 0;
static net_wifi_scan_item_t scan_results[NET_WIFI_SCAN_MAX] = {};

static bool connect_pending = false;
static char pending_ssid[33] = {};
static char pending_pass[65] = {};

static bool reconnect_paused = false;
static char last_error_msg[48] = {};

static const char * PREF_WIFI_NS = "wifi";
static const char * PREF_WIFI_SSID = "ssid";
static const char * PREF_WIFI_PASS = "pass";

static void load_wifi_credentials(void)
{
    Preferences prefs;
    prefs.begin(PREF_WIFI_NS, true);
    const String ssid = prefs.getString(PREF_WIFI_SSID, "");
    const String pass = prefs.getString(PREF_WIFI_PASS, "");
    prefs.end();

    if(ssid.length() > 0) {
        strncpy(stored_ssid, ssid.c_str(), sizeof(stored_ssid) - 1);
        strncpy(stored_pass, pass.c_str(), sizeof(stored_pass) - 1);
        return;
    }

    strncpy(stored_ssid, WIFI_STA_SSID, sizeof(stored_ssid) - 1);
    strncpy(stored_pass, WIFI_STA_PASSWORD, sizeof(stored_pass) - 1);
}

static void save_wifi_credentials(void)
{
    Preferences prefs;
    prefs.begin(PREF_WIFI_NS, false);
    prefs.putString(PREF_WIFI_SSID, stored_ssid);
    prefs.putString(PREF_WIFI_PASS, stored_pass);
    prefs.end();
}

static bool wifi_credentials_ok(void)
{
    return (stored_ssid[0] != '\0') && (strcmp(stored_ssid, "your_wifi_name") != 0);
}

static bool epoch_valid(time_t t)
{
    return t >= kMinValidEpoch;
}

static const char * wifi_status_str(wl_status_t st)
{
    switch(st) {
        case WL_IDLE_STATUS: return "IDLE";
        case WL_NO_SSID_AVAIL: return "NO_SSID";
        case WL_SCAN_COMPLETED: return "SCAN_DONE";
        case WL_CONNECTED: return "CONNECTED";
        case WL_CONNECT_FAILED: return "CONNECT_FAILED";
        case WL_CONNECTION_LOST: return "LOST";
        case WL_DISCONNECTED: return "DISCONNECTED";
        default: return "UNKNOWN";
    }
}

static void log_wifi_status_if_changed(wl_status_t st)
{
    const uint32_t now = millis();
    if(st != last_logged_status || (now - last_status_log_ms) >= 5000U) {
        last_logged_status = st;
        last_status_log_ms = now;
        Serial.printf("[WiFi] status=%s(%d) want=%d sntp=%d synced=%d\n",
                      wifi_status_str(st), (int)st, want_wifi, sntp_started, time_synced);
    }
}

static void wifi_halt_connect(void)
{
    WiFi.setAutoReconnect(false);
    connect_pending = false;
    WiFi.disconnect(true);
    wifi_begin_ms = 0;
    delay(50);
}

static void wifi_begin_connect(void)
{
    reconnect_paused = false;
    last_error_msg[0] = '\0';
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false);
    WiFi.disconnect(true);
    delay(100);
    WiFi.begin(stored_ssid, stored_pass);
    wifi_begin_ms = millis();
    connect_pending = false;
    Serial.printf("[WiFi] connecting \"%s\"...\n", stored_ssid);
}

static void start_sntp(void)
{
    configTime(NTP_GMT_OFFSET_SEC, NTP_DAYLIGHT_OFFSET_SEC,
               NTP_SERVER_PRIMARY, NTP_SERVER_SECONDARY);
    sntp_started = true;
    last_ntp_attempt_ms = millis();
    Serial.printf("[NTP] start %s / %s (GMT+%d)\n",
                  NTP_SERVER_PRIMARY, NTP_SERVER_SECONDARY, NTP_GMT_OFFSET_SEC / 3600);
}

static void retry_sntp(void)
{
#if NET_TIME_HAS_SNTP
    if(esp_sntp_enabled()) {
        esp_sntp_restart();
        Serial.println("[NTP] retry esp_sntp_restart");
    }
    else
#endif
    {
        start_sntp();
        Serial.println("[NTP] retry configTime");
    }
    last_ntp_attempt_ms = millis();
}

static bool try_read_local_time(struct tm * out)
{
    if(!out) return false;
    return getLocalTime(out, 500);
}

static bool ip_ready(void)
{
    return WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0);
}

static void on_wifi_connected(void)
{
    if(!ip_ready()) {
        Serial.println("[WiFi] connected but no IP yet");
        return;
    }

    reconnect_paused = false;
    last_error_msg[0] = '\0';
    WiFi.setAutoReconnect(true);

    Serial.print("[WiFi] IP ");
    Serial.println(WiFi.localIP());

    if(!sntp_started) {
        start_sntp();
    }
    else if(!time_synced &&
            (millis() - last_ntp_attempt_ms >= (uint32_t)NTP_RETRY_INTERVAL_MS)) {
        retry_sntp();
    }
}

static void on_wifi_disconnected(void)
{
    if(sntp_started || time_synced) {
        Serial.println("[WiFi] disconnected, reset NTP state");
    }
    time_synced = false;
    sntp_started = false;
    last_ntp_attempt_ms = 0;
}

static void start_wifi_if_requested(void)
{
    want_wifi = true;
    wifi_begin_connect();
}

void net_time_init(void)
{
    boot_ms = millis();
    want_wifi = false;
    time_synced = false;
    sntp_started = false;
    last_ntp_attempt_ms = 0;
    last_logged_status = (wl_status_t)255;
    last_status_log_ms = 0;
    wifi_begin_ms = 0;

    Serial.println("[net_time] init");
    Serial.flush();

    WiFi.persistent(false);
    WiFi.setAutoReconnect(false);

    load_wifi_credentials();

    if(!wifi_credentials_ok()) {
        Serial.println("[net_time] ERROR: edit WIFI_STA_SSID/PASSWORD in user_config.h");
        Serial.flush();
        return;
    }

    Serial.printf("[net_time] SSID=\"%s\" auto_connect=%d\n",
                  stored_ssid, (int)WIFI_AUTO_CONNECT_ON_BOOT);
    Serial.flush();

#if WIFI_AUTO_CONNECT_ON_BOOT
    start_wifi_if_requested();
#endif
}

void net_time_set_wifi_enabled(bool enabled)
{
    Serial.printf("[net_time] wifi %s\n", enabled ? "ON" : "OFF");
    Serial.flush();

    if(!wifi_credentials_ok()) {
        Serial.println("[net_time] ERROR: WiFi credentials not set");
        Serial.flush();
        return;
    }

    want_wifi = enabled;

    if(enabled) {
        reconnect_paused = false;
        last_error_msg[0] = '\0';
        if(ip_ready()) {
            on_wifi_connected();
            return;
        }
        wifi_begin_connect();
    }
    else {
        reconnect_paused = true;
        wifi_halt_connect();
        on_wifi_disconnected();
        last_logged_status = (wl_status_t)255;
    }
}

bool net_time_wifi_enabled(void)
{
    return want_wifi;
}

bool net_time_wifi_connected(void)
{
    return want_wifi && ip_ready();
}

bool net_time_synced(void)
{
    return time_synced;
}

uint32_t net_time_boot_seconds(void)
{
    return (uint32_t)((millis() - boot_ms) / 1000U);
}

static int find_scan_slot(const char * ssid)
{
    for(int i = 0; i < scan_result_count; i++) {
        if(strcmp(scan_results[i].ssid, ssid) == 0) return i;
    }
    return -1;
}

static void sort_scan_results(void)
{
    for(int i = 0; i < scan_result_count - 1; i++) {
        for(int j = i + 1; j < scan_result_count; j++) {
            if(scan_results[j].rssi > scan_results[i].rssi) {
                const net_wifi_scan_item_t tmp = scan_results[i];
                scan_results[i] = scan_results[j];
                scan_results[j] = tmp;
            }
        }
    }
}

static void poll_wifi_scan(void)
{
    if(!scan_busy) return;

    const int n = WiFi.scanComplete();
    if(n == WIFI_SCAN_RUNNING) return;

    scan_busy = false;
    scan_result_count = 0;

    if(n < 0) {
        Serial.println("[WiFi] scan failed");
        return;
    }

    for(int i = 0; i < n && scan_result_count < NET_WIFI_SCAN_MAX; i++) {
        const String ssid = WiFi.SSID(i);
        if(ssid.length() == 0) continue;

        const int8_t rssi = (int8_t)WiFi.RSSI(i);
        const bool secure = (WiFi.encryptionType(i) != WIFI_AUTH_OPEN);

        const int slot = find_scan_slot(ssid.c_str());
        if(slot >= 0) {
            if(rssi > scan_results[slot].rssi) {
                scan_results[slot].rssi = rssi;
            }
            if(secure) {
                scan_results[slot].secure = true;
            }
        }
        else {
            strncpy(scan_results[scan_result_count].ssid, ssid.c_str(), sizeof(scan_results[scan_result_count].ssid) - 1);
            scan_results[scan_result_count].rssi = rssi;
            scan_results[scan_result_count].secure = secure;
            scan_result_count++;
        }
    }

    sort_scan_results();
    WiFi.scanDelete();
    Serial.printf("[WiFi] scan done, %d networks\n", scan_result_count);
}

bool net_wifi_start_scan(void)
{
    const int prev = WiFi.scanComplete();
    if(prev == WIFI_SCAN_RUNNING) {
        scan_busy = true;
        return false;
    }
    if(prev >= 0) {
        WiFi.scanDelete();
    }
    scan_busy = false;

    wifi_halt_connect();
    reconnect_paused = true;
    want_wifi = false;
    last_error_msg[0] = '\0';

    scan_result_count = 0;
    WiFi.mode(WIFI_STA);
    scan_busy = true;
    WiFi.scanNetworks(true);
    Serial.println("[WiFi] scan start");
    return true;
}

void net_wifi_stop_connect(void)
{
    reconnect_paused = true;
    want_wifi = false;
    connect_pending = false;
    strncpy(last_error_msg, "Stopped", sizeof(last_error_msg) - 1);
    wifi_halt_connect();
    Serial.println("[WiFi] connect stopped by user");
}

bool net_wifi_scan_busy(void)
{
    return scan_busy;
}

int net_wifi_scan_count(void)
{
    return scan_result_count;
}

bool net_wifi_scan_get(int index, net_wifi_scan_item_t * out)
{
    if(!out || index < 0 || index >= scan_result_count) return false;
    *out = scan_results[index];
    return true;
}

void net_wifi_connect(const char * ssid, const char * password)
{
    if(!ssid || ssid[0] == '\0') return;

    reconnect_paused = false;
    last_error_msg[0] = '\0';

    strncpy(pending_ssid, ssid, sizeof(pending_ssid) - 1);
    pending_ssid[sizeof(pending_ssid) - 1] = '\0';
    if(password) {
        strncpy(pending_pass, password, sizeof(pending_pass) - 1);
    }
    else {
        pending_pass[0] = '\0';
    }
    pending_pass[sizeof(pending_pass) - 1] = '\0';
    connect_pending = true;
    Serial.printf("[WiFi] connect request \"%s\"\n", pending_ssid);
}

bool net_wifi_connect_busy(void)
{
    if(connect_pending) return true;
    if(!want_wifi) return false;
    if(ip_ready()) return false;

    const wl_status_t st = WiFi.status();
    return (st != WL_CONNECTED && st != WL_CONNECT_FAILED && st != WL_NO_SSID_AVAIL);
}

void net_wifi_get_status(char * buf, size_t buf_len)
{
    if(!buf || buf_len == 0) return;

    if(scan_busy) {
        snprintf(buf, buf_len, "Scanning...");
        return;
    }
    if(last_error_msg[0]) {
        snprintf(buf, buf_len, "%s", last_error_msg);
        return;
    }
    if(connect_pending) {
        snprintf(buf, buf_len, "Connecting %s", pending_ssid);
        return;
    }
    if(want_wifi && !ip_ready()) {
        const wl_status_t st = WiFi.status();
        if(st == WL_CONNECT_FAILED) {
            snprintf(buf, buf_len, "Wrong password?");
            return;
        }
        if(st != WL_DISCONNECTED) {
            snprintf(buf, buf_len, "Connecting %s", stored_ssid);
            return;
        }
    }
    if(net_time_wifi_connected()) {
        snprintf(buf, buf_len, "Connected: %s", stored_ssid);
        return;
    }
    if(stored_ssid[0]) {
        snprintf(buf, buf_len, "Saved: %s", stored_ssid);
        return;
    }
    snprintf(buf, buf_len, "Tap Scan");
}

void net_wifi_get_saved_ssid(char * buf, size_t buf_len)
{
    if(!buf || buf_len == 0) return;
    strncpy(buf, stored_ssid, buf_len - 1);
    buf[buf_len - 1] = '\0';
}

void net_time_poll(void)
{
    poll_wifi_scan();

    if(connect_pending && !scan_busy) {
        strncpy(stored_ssid, pending_ssid, sizeof(stored_ssid) - 1);
        strncpy(stored_pass, pending_pass, sizeof(stored_pass) - 1);
        save_wifi_credentials();
        want_wifi = true;
        on_wifi_disconnected();
        wifi_begin_connect();
    }

    if(!want_wifi) return;

    const wl_status_t st = WiFi.status();
    log_wifi_status_if_changed(st);

    if(reconnect_paused) {
        return;
    }

    if(st == WL_CONNECTED) {
        if(!ip_ready()) {
            if(wifi_begin_ms != 0 && (millis() - wifi_begin_ms) > 20000U) {
                Serial.println("[WiFi] timeout waiting for IP, reconnect");
                wifi_begin_connect();
            }
            return;
        }

        if(!sntp_started) {
            on_wifi_connected();
        }

        if(!time_synced) {
            struct tm ti;
            if(try_read_local_time(&ti)) {
                const time_t now = mktime(&ti);
                if(epoch_valid(now)) {
                    time_synced = true;
                    Serial.printf("[NTP] OK %04d-%02d-%02d %02d:%02d:%02d\n",
                                  ti.tm_year + 1900, ti.tm_mon + 1, ti.tm_mday,
                                  ti.tm_hour, ti.tm_min, ti.tm_sec);
                    Serial.flush();
                }
            }
            else if(sntp_started &&
                    (millis() - last_ntp_attempt_ms >= (uint32_t)NTP_RETRY_INTERVAL_MS)) {
                Serial.println("[NTP] wait timeout, retry");
                retry_sntp();
            }
        }
        return;
    }

    if(st == WL_CONNECT_FAILED || st == WL_NO_SSID_AVAIL) {
        if(!reconnect_paused) {
            reconnect_paused = true;
            strncpy(last_error_msg, (st == WL_CONNECT_FAILED) ? "Wrong password?" : "SSID not found",
                    sizeof(last_error_msg) - 1);
            wifi_halt_connect();
            Serial.printf("[WiFi] %s, auto-retry off\n", wifi_status_str(st));
        }
        return;
    }

    if(st == WL_DISCONNECTED || st == WL_CONNECTION_LOST) {
        if(sntp_started || time_synced) {
            on_wifi_disconnected();
        }
        if(wifi_begin_ms != 0 && (millis() - wifi_begin_ms) >= (uint32_t)NTP_RETRY_INTERVAL_MS) {
            Serial.println("[WiFi] reconnect");
            wifi_begin_connect();
        }
    }
}
