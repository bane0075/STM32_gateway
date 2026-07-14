/*
 * app_display.h
 *
 * 显示应用层 — 各画面绘制
 *
 * 提供:
 *   DisplayTask_Run() — 显示任务主循环 (在 freertos.c 中调用)
 *   g_disp_page       — 当前显示页 (extern)
 */

#ifndef __APP_DISPLAY_H
#define __APP_DISPLAY_H

#include <stdint.h>

/* 显示参数 (定义在 app_display.c) */
extern volatile uint8_t g_disp_page;   /* 当前显示页 */

/* 显示任务主循环体 (在 FreeRTOS 任务中调用) */
void DisplayTask_Run(void);

#endif
