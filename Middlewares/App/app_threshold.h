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

/* 阈值结构体 — 集中管理所有阈值和回差参数 */
typedef struct {
    int16_t temp_high;          /* 温度高阈值 */
    int16_t temp_low;           /* 温度低阈值 */
    int16_t humid_high;         /* 湿度高阈值 */
    int16_t humid_low;          /* 湿度低阈值 */
    int16_t light_high;         /* 光照高阈值 */
    int16_t light_low;          /* 光照低阈值 */
    int16_t alarm_delay;        /* 报警延时 */
    int16_t buzzer_len;         /* 蜂鸣时长 */
    int16_t reserved;           /* 对齐占位 (Flash 布局兼容), 永远为 0 */
    int16_t hysteresis_temp;    /* 温度回差 */
    int16_t hysteresis_humid;   /* 湿度回差 */
    int16_t hysteresis_light;   /* 光照回差 */
} Thresh_t;

/* 全局阈值实例 (EncoderTask 写, AlertTask/DisplayTask 读, 受 ThreshMutex 保护) */
extern volatile Thresh_t g_thresh;

/* 恢复所有阈值为出厂默认值 */
void Threshold_Reset(void);

/* ============================================================
 * 互斥量定义（用于保护阈值参数）
 * ============================================================ */
#include "cmsis_os.h"
extern osMutexId ThreshMutexHandle; // 保护所有阈值参数

#endif

