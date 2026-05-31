#include "weather_service.h"
#include "net_time.h"
#include "user_config.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <time.h>
#include <math.h>
#include <string.h>

#ifndef WEATHER_LAT
#define WEATHER_LAT 31.23f
#endif
#ifndef WEATHER_LON
#define WEATHER_LON 121.47f
#endif
#ifndef WEATHER_AUTO_HOUR
#define WEATHER_AUTO_HOUR 8
#endif

static weather_info_t s_info = {};
static SemaphoreHandle_t s_mux = nullptr;
static volatile bool s_fetch_running = false;
static bool s_boot_fetch_sent = false;
static int s_last_daily_fetch_ymd = 0;

static int ymd_from_tm(const struct tm * ti)
{
    return (ti->tm_year + 1900) * 10000 + (ti->tm_mon + 1) * 100 + ti->tm_mday;
}

static const char * wmo_to_text(int code)
{
    if(code == 0) return "Clear";
    if(code <= 3) return "Cloudy";
    if(code == 45 || code == 48) return "Fog";
    if(code >= 51 && code <= 57) return "Drizzle";
    if(code >= 61 && code <= 67) return "Rain";
    if(code >= 71 && code <= 77) return "Snow";
    if(code >= 80 && code <= 82) return "Showers";
    if(code >= 95) return "Storm";
    return "Unknown";
}

static bool json_find_float(const char * json, const char * key, float * out)
{
    if(!json || !key || !out) return false;

    char needle[32];
    snprintf(needle, sizeof(needle), "\"%s\":", key);
    const char * p = strstr(json, needle);
    if(!p) return false;

    p += strlen(needle);
    while(*p == ' ') p++;
    *out = strtof(p, nullptr);
    return !isnan(*out);
}

static bool json_find_int(const char * json, const char * key, int * out)
{
    float v = 0.0f;
    if(!json_find_float(json, key, &v)) return false;
    *out = (int)lroundf(v);
    return true;
}

static void stamp_updated_hm(void)
{
    struct tm ti;
    if(net_time_synced() && getLocalTime(&ti)) {
        snprintf(s_info.updated_hm, sizeof(s_info.updated_hm), "%02d:%02d", ti.tm_hour, ti.tm_min);
    }
    else {
        snprintf(s_info.updated_hm, sizeof(s_info.updated_hm), "--:--");
    }
}

static void mark_daily_after_auto_hour(void)
{
    struct tm ti;
    if(!net_time_synced() || !getLocalTime(&ti)) return;
    if(ti.tm_hour >= WEATHER_AUTO_HOUR) {
        s_last_daily_fetch_ymd = ymd_from_tm(&ti);
    }
}

static bool parse_weather_json(const char * body)
{
    const char * cur = strstr(body, "\"current\"");
    if(!cur) return false;

    int code = 0;
    float temp = 0.0f;
    float feels = 0.0f;
    float humid = 0.0f;
    float wind = 0.0f;

    if(!json_find_float(cur, "temperature_2m", &temp)) return false;
    if(!json_find_float(cur, "apparent_temperature", &feels)) feels = temp;
    if(!json_find_float(cur, "relative_humidity_2m", &humid)) humid = 0.0f;
    if(!json_find_float(cur, "wind_speed_10m", &wind)) wind = 0.0f;
    if(!json_find_int(cur, "weather_code", &code)) code = 0;

    s_info.temp_c = (int)lroundf(temp);
    s_info.feels_c = (int)lroundf(feels);
    s_info.humidity_pct = (int)lroundf(humid);
    s_info.wind_kmh = (int)lroundf(wind);
    strncpy(s_info.condition, wmo_to_text(code), sizeof(s_info.condition) - 1);
    s_info.condition[sizeof(s_info.condition) - 1] = '\0';
    s_info.valid = true;
    stamp_updated_hm();
    return true;
}

static void fetch_task(void * arg)
{
    (void)arg;

    if(!net_time_wifi_connected()) {
        s_fetch_running = false;
        vTaskDelete(nullptr);
        return;
    }

    char url[256];
    snprintf(url, sizeof(url),
             "http://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
             "&current=temperature_2m,relative_humidity_2m,apparent_temperature,weather_code,wind_speed_10m"
             "&wind_speed_unit=kmh",
             (double)WEATHER_LAT, (double)WEATHER_LON);

    HTTPClient http;
    http.setTimeout(12000);
    http.begin(url);

    const int code = http.GET();
    String body = http.getString();
    http.end();

    if(s_mux) xSemaphoreTake(s_mux, portMAX_DELAY);
    s_info.fetching = false;

    if(code == HTTP_CODE_OK) {
        if(parse_weather_json(body.c_str())) {
            mark_daily_after_auto_hour();
            Serial.printf("[weather] OK %dC %s\n", s_info.temp_c, s_info.condition);
        }
        else {
            Serial.println("[weather] parse failed");
        }
    }
    else {
        Serial.printf("[weather] HTTP %d\n", code);
    }

    if(s_mux) xSemaphoreGive(s_mux);
    s_fetch_running = false;
    vTaskDelete(nullptr);
}

void weather_init(void)
{
    memset(&s_info, 0, sizeof(s_info));
    s_boot_fetch_sent = false;
    s_last_daily_fetch_ymd = 0;
    s_fetch_running = false;

    if(!s_mux) {
        s_mux = xSemaphoreCreateMutex();
    }
}

void weather_request_refresh(void)
{
    if(s_fetch_running || !net_time_wifi_connected()) return;

    s_fetch_running = true;
    if(s_mux) xSemaphoreTake(s_mux, portMAX_DELAY);
    s_info.fetching = true;
    if(s_mux) xSemaphoreGive(s_mux);

    if(xTaskCreate(fetch_task, "weather", 10240, nullptr, 1, nullptr) != pdPASS) {
        s_fetch_running = false;
        if(s_mux) xSemaphoreTake(s_mux, portMAX_DELAY);
        s_info.fetching = false;
        if(s_mux) xSemaphoreGive(s_mux);
        Serial.println("[weather] task create failed");
    }
}

void weather_poll(void)
{
    if(!net_time_wifi_connected()) {
        s_boot_fetch_sent = false;
        return;
    }

    if(!s_boot_fetch_sent) {
        weather_request_refresh();
        s_boot_fetch_sent = true;
    }

    if(!net_time_synced() || s_fetch_running) return;

    struct tm ti;
    if(!getLocalTime(&ti)) return;

    const int ymd = ymd_from_tm(&ti);
    if(ti.tm_hour >= WEATHER_AUTO_HOUR && ymd != s_last_daily_fetch_ymd) {
        weather_request_refresh();
    }
}

bool weather_get_info(weather_info_t * out)
{
    if(!out || !s_mux) return false;

    xSemaphoreTake(s_mux, portMAX_DELAY);
    *out = s_info;
    xSemaphoreGive(s_mux);
    return true;
}
