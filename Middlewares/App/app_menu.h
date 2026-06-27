/*
 * app_menu.h
 *
 * 菜单应用层 — 菜单状态管理 + 编码器交互
 *
 * 提供:
 *   g_menu_active / g_menu_index 的 extern 声明
 *   MenuTask_Run()    — 编码器任务主循环 (在 freertos.c 中调用)
 */

#ifndef __APP_MENU_H
#define __APP_MENU_H

#include <stdint.h>

/* 菜单状态 (定义在 app_menu.c, EncoderTask 写, DisplayTask 读) */
extern volatile uint8_t g_menu_active;  /* 0=正常显示, 1=菜单显示 */
extern volatile uint8_t g_menu_index;   /* 当前菜单项索引 */

/* 编码器任务主循环体 (在 FreeRTOS 任务中调用) */
void MenuTask_Run(void);

/* 编码器按键长按处理后的回调 (内部使用, 由 MenuTask_Run 调用) */
void Menu_Init(void);

#endif
