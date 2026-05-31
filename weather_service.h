#ifndef WEATHER_SERVICE_H
#define WEATHER_SERVICE_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool valid;
    bool fetching;
    int temp_c;
    int feels_c;
    int humidity_pct;
    int wind_kmh;
    char condition[24];
    char updated_hm[8];
} weather_info_t;

void weather_init(void);
void weather_poll(void);
void weather_request_refresh(void);
bool weather_get_info(weather_info_t * out);

#endif
