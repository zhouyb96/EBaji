#ifndef __SETTINGS_PAGE_H__
#define __SETTINGS_PAGE_H__

#include "lvgl.h"

typedef void (*settings_ui_lock_cb_t)(bool lock);

void create_settings_page(lv_obj_t * parent);
void settings_leave(void);
void settings_on_tile_active(bool active);
void settings_set_ui_lock_cb(settings_ui_lock_cb_t cb);
bool settings_sub_page_open(void);

#endif