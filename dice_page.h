#ifndef DICE_PAGE_H
#define DICE_PAGE_H

#include "lvgl.h"
#include "./src/port_bsp/i2c_bsp.h"

/** 仅初始化 QMI8658（不创建后台 I2C 任务） */
void dice_sensor_init(I2cMasterBus * i2c_bus);

/** 创建电子骰子页面（建议滑到该页时再调用） */
void create_dice_page(lv_obj_t * parent);

/** 页面可见时开启甩动检测，离开则停止读 I2C */
void dice_page_set_active(bool active);
void dice_page_destroy(void);

#endif
