#ifndef USER_CONFIG_H
#define USER_CONFIG_H

#define BSP_I2C_NUM             (I2C_NUM_0)
#define BSP_LCD_SPI_NUM         (SPI2_HOST)

#define BSP_I2C_SCL             (GPIO_NUM_7)
#define BSP_I2C_SDA             (GPIO_NUM_8)

#define BSP_I2S_SCLK            (GPIO_NUM_20)
#define BSP_I2S_MCLK            (GPIO_NUM_19)
#define BSP_I2S_LCLK            (GPIO_NUM_22)
#define BSP_I2S_DOUT            (GPIO_NUM_23)
#define BSP_I2S_DSIN            (GPIO_NUM_21)
#define BSP_POWER_AMP_IO        (GPIO_NUM_NC)

#define BSP_LCD_H_RES           (480)
#define BSP_LCD_V_RES           (480)
#define BSP_LCD_CS              (GPIO_NUM_15)
#define BSP_LCD_PCLK            (GPIO_NUM_0)
#define BSP_LCD_DATA0           (GPIO_NUM_1)
#define BSP_LCD_DATA1           (GPIO_NUM_2)
#define BSP_LCD_DATA2           (GPIO_NUM_3)
#define BSP_LCD_DATA3           (GPIO_NUM_4)
#define BSP_LCD_BITS_PER_PIXEL  (16)
#define BSP_LCD_DMASIZE         (BSP_LCD_H_RES * BSP_LCD_V_RES)

#define BSP_LCD_BACKLIGHT       (GPIO_NUM_NC)
#define BSP_LCD_RST             (GPIO_NUM_NC)
#define BSP_LCD_TOUCH_RST       (GPIO_NUM_11)
#define BSP_LCD_TOUCH_INT       (GPIO_NUM_5)


#define BSP_SD_MOSI             (GPIO_NUM_1)
#define BSP_SD_MISO             (GPIO_NUM_2)
#define BSP_SD_CLK              (GPIO_NUM_0)
#define BSP_SD_CS               (GPIO_NUM_6)

#define LVGL_TICK_PERIOD_MS    2
#define LVGL_TASK_MAX_DELAY_MS 33
#define LVGL_TASK_MIN_DELAY_MS 1
#define LVGL_TASK_STACK_SIZE   (8 * 1024)
#define LVGL_TASK_PRIORITY     2

/* ---------- WiFi / 网络对时（烧录前修改 SSID 与密码） ---------- */
#define WIFI_STA_SSID           "LoveAndPeace"
#define WIFI_STA_PASSWORD       "1752824169"
/** 1=上电自动连 WiFi 并尝试 NTP；0=仅在下拉面板打开 WiFi 后连网 */
#define WIFI_AUTO_CONNECT_ON_BOOT  1

#define NTP_GMT_OFFSET_SEC      (8 * 3600)
#define NTP_DAYLIGHT_OFFSET_SEC 0
#define NTP_SERVER_PRIMARY      "ntp.aliyun.com"
#define NTP_SERVER_SECONDARY    "pool.ntp.org"
#define NTP_RETRY_INTERVAL_MS   10000

/* ---------- Weather (Open-Meteo, free, no API key) ---------- */
/** 纬度 / 经度：在 open-meteo.com 或地图查城市坐标 */
#define WEATHER_LAT             22.6570f
#define WEATHER_LON             114.0290f
#define WEATHER_CITY_NAME       "Longhua"
/** 每天该时刻（本地时间）后自动更新一次 */
#define WEATHER_AUTO_HOUR       8


#endif // !USER_CONFIG_H