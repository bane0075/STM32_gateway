/*
 * app_alert.h
 *
 * 报警检测模块 — 温湿度越限检测 + 蜂鸣器控制
 *
 * 提供:
 *   Alert_Process()  — 报警检测+蜂鸣器驱动 (在 SensorTask 中周期调用)
 *   Alert_Check()    — 仅报警检测 (内部使用)
 *   Alert_Clear()    — 外部强制清除报警
 *   g_alarm_active / g_alarm_mode 的 extern 声明
 */

#ifndef __APP_ALERT_H
#define __APP_ALERT_H

#include <stdint.h>

/* 报警模式 (g_alarm_mode 取值) */
#define ALARM_MODE_OFF     0   /* 在阈值内，不响 */
#define ALARM_MODE_LIMIT   1   /* 越限，断续响 */
#define ALARM_MODE_SOLID   2   /* 设备/数值失效，长响 */

/* 报警变量 (定义在 app_alert.c) */
extern volatile uint8_t g_alarm_active;   /* 0=无报警, 1=报警中 */
extern volatile uint8_t g_alarm_mode;     /* ALARM_MODE_OFF/LIMIT/SOLID */

/* 报警检测 + 蜂鸣器驱动 (在 SensorTask 中每次采集后调用) */
void Alert_Process(void);

/* 仅报警检测 (内部使用, 被 Alert_Process 调用) */
void Alert_Check(void);

/* 强制清除报警 + 关蜂鸣器 */
void Alert_Clear(void);

#endif
