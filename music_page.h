#ifndef MUSIC_PAGE_H
#define MUSIC_PAGE_H

#include "lvgl.h"

void create_music_page(lv_obj_t * parent);
void music_page_set_active(bool active);
void music_page_destroy(void);

#endif
