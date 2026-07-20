/*
 * app_display.h
 *
 * 显示应用层 — 各画面绘制
 *
 * 提供:
 *   DisplayTask_Run() — 显示任务主循环 (在 freertos.c 中调用)
 *   disp_page       — 当前显示页 (extern)
 */

#ifndef __APP_DISPLAY_H
#define __APP_DISPLAY_H

#include <stdint.h>

/* 显示初始化 (在 main.c 的 USER CODE 中调用, FreeRTOS 启动前) */
void Display_Init(void);

/* 显示任务主循环体 (在 FreeRTOS 任务中调用) */
void DisplayTask_Run(void);

#endif
