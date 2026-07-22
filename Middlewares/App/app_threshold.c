/*
 * app_threshold.c
 *
 * 阈值管理模块 — 变量定义 + 恢复出厂
 */

#include "app_threshold.h"
#include "cmsis_os.h"

/* 全局阈值实例定义 */
volatile Thresh_t g_thresh = {
    .temp_high       = DEFAULT_TEMP_HIGH,
    .temp_low        = DEFAULT_TEMP_LOW,
    .humid_high      = DEFAULT_HUMID_HIGH,
    .humid_low       = DEFAULT_HUMID_LOW,
    .light_high      = DEFAULT_LIGHT_HIGH,
    .light_low       = DEFAULT_LIGHT_LOW,
    .alarm_delay     = DEFAULT_ALARM_DELAY,
    .buzzer_len      = DEFAULT_BUZZER_LEN,
    .reserved        = 0,
    .hysteresis_temp = DEFAULT_HYSTERESIS_TEMP,
    .hysteresis_humid= DEFAULT_HYSTERESIS_HUMID,
    .hysteresis_light= DEFAULT_HYSTERESIS_LIGHT
};

/* 恢复所有阈值为出厂默认值 (加锁保护) */
void Threshold_Reset(void)
{
    const Thresh_t defaults = {
        .temp_high       = DEFAULT_TEMP_HIGH,
        .temp_low        = DEFAULT_TEMP_LOW,
        .humid_high      = DEFAULT_HUMID_HIGH,
        .humid_low       = DEFAULT_HUMID_LOW,
        .light_high      = DEFAULT_LIGHT_HIGH,
        .light_low       = DEFAULT_LIGHT_LOW,
        .alarm_delay     = DEFAULT_ALARM_DELAY,
        .buzzer_len      = DEFAULT_BUZZER_LEN,
        .reserved        = 0,
        .hysteresis_temp = DEFAULT_HYSTERESIS_TEMP,
        .hysteresis_humid= DEFAULT_HYSTERESIS_HUMID,
        .hysteresis_light= DEFAULT_HYSTERESIS_LIGHT
    };
    if (osMutexWait(ThreshMutexHandle, 100) == osOK) {
        g_thresh = defaults;
        osMutexRelease(ThreshMutexHandle);
    }
}


