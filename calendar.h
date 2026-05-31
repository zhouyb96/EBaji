// calendar.h
// LVGL 日历页面头文件
// 简化的日历页面接口，适用于 LVGL v9
#include "lvgl.h"
#ifndef __CALENDAR_H__
#define __CALENDAR_H__


// 初始化日历页面，parent 为父对象，返回创建的页面对象
void create_calendar(lv_obj_t *parent);

// // 更新当前显示的日期（年、月），如果 day 为 0 则不选中任何日
// void calendar_update_date(lv_obj_t *cal, int year, int month, int day);

// // 选择日期回调，用户可以注册此函数来处理选择事件
// typedef void (*calendar_select_cb_t)(int year, int month, int day);
// void calendar_set_select_cb(lv_obj_t *cal, calendar_select_cb_t cb);

// // 获取日历当前年月日
// void calendar_get_date(lv_obj_t *cal, int *year, int *month, int *day);

#endif // __CALENDAR_H__
