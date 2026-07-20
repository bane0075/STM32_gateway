/*
 * app_threshold.h
 *
 * 阈值管理模块 — 集中管理所有报警阈值变量
 *
 * 通信机制: 互斥量(ThreshMutex) 保护阈值变量
 *   EncoderTask 写 → osMutexWait → 修改 → osMutexRelease
 *   AlertTask/DisplayTask 读 → osMutexWait → 读取 → osMutexRelease
 *
 * 提供:
 *   所有阈值变量的 extern 声明
 *   默认值宏定义
 *   恢复出厂设置函数
 */

#ifndef __APP_THRESHOLD_H
#define __APP_THRESHOLD_H

#include <stdint.h>

/* 默认阈值 */
#define DEFAULT_TEMP_HIGH        400   /* 40.0℃ */
#define DEFAULT_TEMP_LOW         50    /* 5.0℃  */
#define DEFAULT_HUMID_HIGH       800   /* 80.0% */
#define DEFAULT_HUMID_LOW        200   /* 20.0% */
#define DEFAULT_ALARM_DELAY      30    /* 30 * 100ms = 3s */
#define DEFAULT_BUZZER_LEN       5     /* 5 * 100ms = 0.5s */

/* 光照度阈值 (原始值即 300 = 300lux) */
#define DEFAULT_LIGHT_HIGH       800   /* 800 lux */
#define DEFAULT_LIGHT_LOW        10    /* 10 lux */

/* 默认回差 */
#define DEFAULT_HYSTERESIS_TEMP   10    /* 1.0℃ */
#define DEFAULT_HYSTERESIS_HUMID  20    /* 2.0% */
#define DEFAULT_HYSTERESIS_LIGHT  10    /* 10 lux */

/* 阈值变量 (EncoderTask 写, AlertTask/DisplayTask 读) */
extern volatile int16_t thresh_temp_high;
extern volatile int16_t thresh_temp_low;
extern volatile int16_t thresh_humid_high;
extern volatile int16_t thresh_humid_low;
extern volatile int16_t thresh_alarm_delay;
extern volatile int16_t thresh_buzzer_len;
extern volatile int16_t thresh_light_high;
extern volatile int16_t thresh_light_low;

/* 回差变量 (EncoderTask 写, AlertTask/DisplayTask 读) */
extern volatile int16_t hysteresis_temp;
extern volatile int16_t hysteresis_humid;
extern volatile int16_t hysteresis_light;

/* 恢复所有阈值为出厂默认值 */
void Threshold_Reset(void);

/* ============================================================
 * 互斥量定义（用于保护阈值参数）
 * ============================================================ */
#include "cmsis_os.h"
extern osMutexId ThreshMutexHandle; // 保护所有阈值参数

#endif