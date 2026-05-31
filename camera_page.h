#ifndef CAMERA_PAGE_H
#define CAMERA_PAGE_H

#include "lvgl.h"

void create_camera_page(lv_obj_t * parent);
void camera_page_set_active(bool active);
void camera_page_destroy(void);

#endif
