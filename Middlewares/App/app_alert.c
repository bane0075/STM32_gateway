/*
 * app_alert.c
 *
 * 报警检测模块 — 温湿度越限检测 + 蜂鸣器驱动
 */

#include "app_alert.h"
#include "app_sensor.h"
#include "app_threshold.h"
#include "bsp_buzzer.h"

/* 报警模式变量定义 */
volatile uint8_t g_alarm_mode = ALARM_MODE_OFF;
volatile uint8_t g_alarm_active = 0;  /* 1=有任何报警 */

/**
 * @brief  报警检测 — 设置 g_alarm_mode 和 g_alarm_active
 *         内部函数, 被 Alert_Process() 调用
 */
void Alert_Check(void)
{
    /* 1) 设备/数值失效 → 长响 */
    if (g_sensor_ok == SENSOR_FAIL || g_sensor_ok == SENSOR_INVALID) {
        g_alarm_mode   = ALARM_MODE_SOLID;
        g_alarm_active = 1;
        return;
    }

    /* 2) 越限检测 (带回差) */
    /* 如果当前已在报警, 高温阈值降低回差, 低温阈值提高回差, 湿度同理 */
    /* 避免温湿度在阈值附近徘徊时报警状态频繁切换 */
    int16_t t_high = g_alarm_active ? (g_thresh_temp_high - g_hysteresis_temp) : g_thresh_temp_high;
    int16_t t_low  = g_alarm_active ? (g_thresh_temp_low  + g_hysteresis_temp) : g_thresh_temp_low;
    int16_t h_high = g_alarm_active ? (g_thresh_humid_high - g_hysteresis_humid) : g_thresh_humid_high;
    int16_t h_low  = g_alarm_active ? (g_thresh_humid_low  + g_hysteresis_humid) : g_thresh_humid_low;

    if ((int16_t)g_temp_raw > t_high || (int16_t)g_temp_raw < t_low ||
        (int16_t)g_humid_raw > h_high || (int16_t)g_humid_raw < h_low)
    {
        g_alarm_mode  = ALARM_MODE_LIMIT;  /* 越限 → 断续响 */
        g_alarm_active = 1;
    }
    else
    {
        g_alarm_mode  = ALARM_MODE_OFF;    /* 阈值内 → 不响 */
        g_alarm_active = 0;
    }
}

/**
 * @brief  报警处理 — 检测 + 蜂鸣器驱动
 *         在 SensorTask 中每次采集后调用
 */
void Alert_Process(void)
{
    Alert_Check();

    /* 蜂鸣器驱动 — 3种模式: 不响/断续/长响 */
    if (g_alarm_mode == ALARM_MODE_LIMIT) {
        BUZZER_TOGGLE;  /* 越限: 断续响 */
    } else if (g_alarm_mode == ALARM_MODE_SOLID) {
        BUZZER_ON;      /* 失效: 长响 */
    } else {
        BUZZER_OFF;     /* 正常: 不响 */
    }
}

/* 强制清除报警 + 关蜂鸣器 */
void Alert_Clear(void)
{
    g_alarm_active = 0;
    g_alarm_mode  = ALARM_MODE_OFF;
    BUZZER_OFF;
}
