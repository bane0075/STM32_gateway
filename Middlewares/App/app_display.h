/*
 * app_display.h
 *
 * 显示应用层 — 菜单/监控画面绘制
 *
 * 提供:
 *   DisplayTask_Run() — 显示任务主循环 (在 freertos.c 中调用)
 *   Display_Menu()    — 菜单画面
 *   Display_Monitor() — 监控画面
 */

#ifndef __APP_DISPLAY_H
#define __APP_DISPLAY_H

#include <stdint.h>

/* 菜单项索引 (共享给 app_menu.c) */
#define MENU_TEMP_HIGH      0
#define MENU_TEMP_LOW       1
#define MENU_HUMID_HIGH     2
#define MENU_HUMID_LOW      3
#define MENU_ALARM_DELAY    4
#define MENU_BUZZER_LEN     5
#define MENU_HYSTERESIS_TEMP   6
#define MENU_HYSTERESIS_HUMID  7
#define MENU_COUNT             8

/* 显示参数 (定义在 app_display.c) */
extern volatile uint8_t g_disp_page;   /* 当前显示页 */

/* 显示任务主循环体 (在 FreeRTOS 任务中调用) */
void DisplayTask_Run(void);

/* 画面绘制 (内部使用, 被 DisplayTask_Run 调用) */
void Display_Menu(void);
void Display_Monitor(void);

#endif
