/*
 * app_display.h
 *
 * 显示应用层 — 各画面绘制
 *
 * 提供:
 *   DisplayTask_Run() — 显示任务主循环 (在 freertos.c 中调用)
 *   Display_Monitor()       — 监控画面
 *   Display_MenuList()      — 检测项列表画面
 *   Display_MenuSub()       — 大/小阈值子项画面
 *   Display_MenuEdit()      — 阈值修改画面
 *   Display_MenuSummary()   — 阈值摘要画面
 */

#ifndef __APP_DISPLAY_H
#define __APP_DISPLAY_H

#include <stdint.h>

/* 显示参数 (定义在 app_display.c) */
extern volatile uint8_t g_disp_page;   /* 当前显示页 */

/* 显示任务主循环体 (在 FreeRTOS 任务中调用) */
void DisplayTask_Run(void);

/* 画面绘制 (各层级画面, 被 DisplayTask_Run 调用) */
void Display_Monitor(void);
void Display_MenuList(void);
void Display_MenuSub(void);
void Display_MenuEdit(void);
void Display_MenuSummary(void);

#endif
