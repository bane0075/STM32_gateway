/*
 * app_threshold.h
 *
 * 阈值管理模块 — 集中管理所有报警阈值变量
 *
 * 提供:
 *   所有 g_thresh_* 变量的 extern 声明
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
extern volatile int16_t g_thresh_temp_high;
extern volatile int16_t g_thresh_temp_low;
extern volatile int16_t g_thresh_humid_high;
extern volatile int16_t g_thresh_humid_low;
extern volatile int16_t g_thresh_alarm_delay;
extern volatile int16_t g_thresh_buzzer_len;
extern volatile int16_t g_thresh_light_high;
extern volatile int16_t g_thresh_light_low;

/* 回差变量 (EncoderTask 写, AlertTask/DisplayTask 读) */
extern volatile int16_t g_hysteresis_temp;
extern volatile int16_t g_hysteresis_humid;
extern volatile int16_t g_hysteresis_light;

/* 恢复所有阈值为出厂默认值 */
void Threshold_Reset(void);

#endif
