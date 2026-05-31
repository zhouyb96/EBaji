#ifndef NET_TIME_H
#define NET_TIME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** 初始化 WiFi/NTP 模块（不自动连网，除非 user_config 开启 AUTO_CONNECT） */
void net_time_init(void);

/** 在 loop 中周期调用：连网、NTP 同步、失败每 10s 重试 */
void net_time_poll(void);

/** 与状态栏 WiFi 开关同步 */
void net_time_set_wifi_enabled(bool enabled);
bool net_time_wifi_enabled(void);

/** 已获取 IP */
bool net_time_wifi_connected(void);

/** 已成功同步网络时间 */
bool net_time_synced(void);

/** 未同步时用开机秒数（仅作占位） */
uint32_t net_time_boot_seconds(void);

/* ---------- WiFi 设置页：扫描 / 连接 / NVS 保存 ---------- */
#define NET_WIFI_SCAN_MAX 16

typedef struct {
    char ssid[33];
    int8_t rssi;
    bool secure;
} net_wifi_scan_item_t;

bool net_wifi_start_scan(void);
bool net_wifi_scan_busy(void);
int net_wifi_scan_count(void);
bool net_wifi_scan_get(int index, net_wifi_scan_item_t * out);

void net_wifi_connect(const char * ssid, const char * password);
bool net_wifi_connect_busy(void);

/** 停止自动重连并断开，便于重新扫描或改密码 */
void net_wifi_stop_connect(void);

void net_wifi_get_status(char * buf, size_t buf_len);
void net_wifi_get_saved_ssid(char * buf, size_t buf_len);

#endif
