#ifndef PPT_PAGE_H
#define PPT_PAGE_H

#include "lvgl.h"

void create_ppt_page(lv_obj_t * parent);
void ppt_page_set_active(bool active);
void ppt_page_destroy(void);

#endif
