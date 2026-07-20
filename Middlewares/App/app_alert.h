/*
 * app_alert.h
 *
 * 报警检测模块 — 温湿度/光照度越限检测 + 蜂鸣器控制
 *
 * 通信机制: 队列(AlarmStateQueue) + 信号量(AlarmStateSem)
 *   SensorTask → [队列+信号量] → DisplayTask
 *
 * 提供:
 *   Alert_Process()  — 报警检测+蜂鸣器驱动 (在 SensorTask 中周期调用)
 *   Alert_Clear()    — 外部强制清除报警 (MenuTask 长按调用)
 *   AlarmState_t     — 报警状态结构体 (2 字节)
 */

#ifndef __APP_ALERT_H
#define __APP_ALERT_H

#include <stdint.h>

/* 报警模式 (alarm_mode 取值) */
#define ALARM_MODE_OFF     0   /* 在阈值内，不响 */
#define ALARM_MODE_LIMIT   1   /* 越限，断续响 */
#define ALARM_MODE_SOLID   2   /* 设备/数值失效，长响 */

/* 报警状态 (定义在 app_alert.c, 通过队列传递给 DisplayTask) */
extern volatile uint8_t alarm_active;   /* 0=无报警, 1=报警中 */
extern volatile uint8_t alarm_mode;     /* ALARM_MODE_OFF/LIMIT/SOLID */

/* 前向声明 SensorData_t (定义在 app_sensor.h) */
struct SensorData_t;

/* 报警检测 + 蜂鸣器驱动 (在 SensorTask 中每次采集后调用)
 * 参数 p_data: 本次采集结果, 用于越限判断 */
void Alert_Process(const struct SensorData_t *p_data);
/* 强制清除报警 + 关蜂鸣器 (MenuTask 长按2s时调用) */
void Alert_Clear(void);

/* ============================================================
 * 队列和信号量定义（用于任务间通信）
 * ============================================================ */
#include "cmsis_os.h"

// 报警状态结构（2 字节，与 CubeMX 配置的 Item Size 匹配）
typedef struct {
    uint8_t active;    // 0=无报警, 1=报警中
    uint8_t mode;      // ALARM_MODE_OFF/LIMIT/SOLID
} AlarmState_t;

// 外部引用（CubeMX 在 freertos.c 中已定义）
extern osMessageQId AlarmStateQueueHandle;
extern osSemaphoreId AlarmStateSemHandle;

#endif
