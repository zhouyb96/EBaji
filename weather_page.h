#ifndef WEATHER_PAGE_H
#define WEATHER_PAGE_H

#include "lvgl.h"

void create_weather_page(lv_obj_t * parent);
void weather_page_set_active(bool active);
void weather_page_destroy(void);

#endif
