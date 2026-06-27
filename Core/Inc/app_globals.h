/*
 * app_globals.h
 *
 * 全局共享宏定义 + 编码器按键引脚定义
 *
 * 注意: 各模块的变量声明已迁移到对应的头文件中:
 *   传感器数据  → app_sensor.h
 *   报警状态    → app_alert.h
 *   阈值参数    → app_threshold.h
 *   菜单状态    → app_menu.h
 *   显示参数    → app_display.h
 *
 * 使用方式: 谁用哪个模块的变量, 就 include 那个模块的头文件
 */

#ifndef __APP_GLOBALS_H
#define __APP_GLOBALS_H

#include "main.h"

/* 编码器按键引脚 (被 app_menu.c 使用) */
#define ENC_BTN_GPIO_Port  GPIOA
#define ENC_BTN_Pin        GPIO_PIN_7

#endif