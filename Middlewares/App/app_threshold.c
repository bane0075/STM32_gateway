/*
 * app_threshold.c
 *
 * 阈值管理模块 — 变量定义 + 恢复出厂
 */

#include "app_threshold.h"
#include "cmsis_os.h"

/* 阈值变量定义 */
volatile int16_t thresh_temp_high   = DEFAULT_TEMP_HIGH;
volatile int16_t thresh_temp_low    = DEFAULT_TEMP_LOW;
volatile int16_t thresh_humid_high  = DEFAULT_HUMID_HIGH;
volatile int16_t thresh_humid_low   = DEFAULT_HUMID_LOW;
volatile int16_t thresh_alarm_delay = DEFAULT_ALARM_DELAY;
volatile int16_t thresh_buzzer_len  = DEFAULT_BUZZER_LEN;
volatile int16_t thresh_light_high  = DEFAULT_LIGHT_HIGH;
volatile int16_t thresh_light_low   = DEFAULT_LIGHT_LOW;

/* 回差变量定义 */
volatile int16_t hysteresis_temp  = DEFAULT_HYSTERESIS_TEMP;
volatile int16_t hysteresis_humid = DEFAULT_HYSTERESIS_HUMID;
volatile int16_t hysteresis_light = DEFAULT_HYSTERESIS_LIGHT;

/* 恢复所有阈值为出厂默认值 (加锁保护) */
void Threshold_Reset(void)
{
    if (osMutexWait(ThreshMutexHandle, 100) == osOK) {
        thresh_temp_high   = DEFAULT_TEMP_HIGH;
        thresh_temp_low    = DEFAULT_TEMP_LOW;
        thresh_humid_high  = DEFAULT_HUMID_HIGH;
        thresh_humid_low   = DEFAULT_HUMID_LOW;
        thresh_alarm_delay = DEFAULT_ALARM_DELAY;
        thresh_buzzer_len  = DEFAULT_BUZZER_LEN;
        thresh_light_high  = DEFAULT_LIGHT_HIGH;
        thresh_light_low   = DEFAULT_LIGHT_LOW;
        hysteresis_temp    = DEFAULT_HYSTERESIS_TEMP;
        hysteresis_humid   = DEFAULT_HYSTERESIS_HUMID;
        hysteresis_light   = DEFAULT_HYSTERESIS_LIGHT;
        osMutexRelease(ThreshMutexHandle);
    }
}
