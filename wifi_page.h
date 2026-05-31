#ifndef WIFI_PAGE_H
#define WIFI_PAGE_H

#include "lvgl.h"

void create_wifi_page(lv_obj_t * parent);
void wifi_page_set_active(bool active);
void wifi_page_destroy(void);
bool wifi_page_overlay_open(void);
void wifi_page_close_overlay(void);

#endif
