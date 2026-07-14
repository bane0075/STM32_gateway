/*
 * app_threshold.c
 *
 * 阈值管理模块 — 变量定义 + 恢复出厂
 */

#include "app_threshold.h"

/* 阈值变量定义 */
volatile int16_t g_thresh_temp_high   = DEFAULT_TEMP_HIGH;
volatile int16_t g_thresh_temp_low    = DEFAULT_TEMP_LOW;
volatile int16_t g_thresh_humid_high  = DEFAULT_HUMID_HIGH;
volatile int16_t g_thresh_humid_low   = DEFAULT_HUMID_LOW;
volatile int16_t g_thresh_alarm_delay = DEFAULT_ALARM_DELAY;
volatile int16_t g_thresh_buzzer_len  = DEFAULT_BUZZER_LEN;
volatile int16_t g_thresh_light_high  = DEFAULT_LIGHT_HIGH;
volatile int16_t g_thresh_light_low   = DEFAULT_LIGHT_LOW;

/* 回差变量定义 */
volatile int16_t g_hysteresis_temp  = DEFAULT_HYSTERESIS_TEMP;
volatile int16_t g_hysteresis_humid = DEFAULT_HYSTERESIS_HUMID;
volatile int16_t g_hysteresis_light = DEFAULT_HYSTERESIS_LIGHT;

/* 恢复所有阈值为出厂默认值 */
void Threshold_Reset(void)
{
    g_thresh_temp_high   = DEFAULT_TEMP_HIGH;
    g_thresh_temp_low    = DEFAULT_TEMP_LOW;
    g_thresh_humid_high  = DEFAULT_HUMID_HIGH;
    g_thresh_humid_low   = DEFAULT_HUMID_LOW;
    g_thresh_alarm_delay = DEFAULT_ALARM_DELAY;
    g_thresh_buzzer_len  = DEFAULT_BUZZER_LEN;
    g_thresh_light_high  = DEFAULT_LIGHT_HIGH;
    g_thresh_light_low   = DEFAULT_LIGHT_LOW;
    g_hysteresis_temp    = DEFAULT_HYSTERESIS_TEMP;
    g_hysteresis_humid   = DEFAULT_HYSTERESIS_HUMID;
    g_hysteresis_light   = DEFAULT_HYSTERESIS_LIGHT;
}
