/*
 * app_alert.c
 *
 * 报警检测模块 — 温湿度/光照度越限检测 + 蜂鸣器驱动
 *
 * 报警模式:
 *   ALARM_MODE_OFF   — 正常, 不响
 *   ALARM_MODE_LIMIT — 越限, 断续响
 *   ALARM_MODE_SOLID — 传感器失效, 长响
 *
 * 回差机制: 已报警时高阈值降低/低阈值提高回差, 避免阈值附近频繁切换
 */

#include "app_alert.h"
#include "app_sensor.h"
#include "app_threshold.h"
#include "bsp_buzzer.h"

/* ============================================================
 * 全局变量 (AlarmTask 写, DisplayTask 读)
 * ============================================================ */
volatile uint8_t g_alarm_mode   = ALARM_MODE_OFF;
volatile uint8_t g_alarm_active = 0;     /* 1=有任何报警 */

/* ============================================================
 * 内部函数 — 报警检测
 * ============================================================ */

/**
 * @brief  报警检测 — 设置 g_alarm_mode 和 g_alarm_active
 *
 * 优先级: 传感器失效(长响) > 越限(断续响) > 正常(不响)
 * 回差:   已报警时阈值自动内缩, 避免频繁切换
 *
 * 光照度单位转换:
 *   g_light_raw 单位: mlux (×1000)
 *   阈值单位:    dlux (×10)
 *   比较时 l_val = g_light_raw / 1000 (转为 dlux 级别)
 */
static void _Alert_Check(void)
{
    /* ---- 1) 传感器失效 → 长响 (最高优先级) ---- */
    if (g_sensor_ok == SENSOR_FAIL || g_sensor_ok == SENSOR_INVALID)
    {
        g_alarm_mode   = ALARM_MODE_SOLID;
        g_alarm_active = 1;
        return;
    }

    /* ---- 2) 越限检测 (带回差) ---- */
    /* 已报警: 高阈值降低回差, 低阈值提高回差 → 阈值内缩, 防止频繁切换 */
    int16_t t_high = g_alarm_active
        ? (g_thresh_temp_high - g_hysteresis_temp)
        : g_thresh_temp_high;
    int16_t t_low  = g_alarm_active
        ? (g_thresh_temp_low  + g_hysteresis_temp)
        : g_thresh_temp_low;

    int16_t h_high = g_alarm_active
        ? (g_thresh_humid_high - g_hysteresis_humid)
        : g_thresh_humid_high;
    int16_t h_low  = g_alarm_active
        ? (g_thresh_humid_low  + g_hysteresis_humid)
        : g_thresh_humid_low;

    int32_t l_high = g_alarm_active
        ? (g_thresh_light_high - g_hysteresis_light)
        : g_thresh_light_high;
    int32_t l_low  = g_alarm_active
        ? (g_thresh_light_low  + g_hysteresis_light)
        : g_thresh_light_low;
    int32_t l_val  = (int32_t)(g_light_raw / 1000U);

    /* 任意一项越限 → 断续响 */
    if ((int16_t)g_temp_raw > t_high || (int16_t)g_temp_raw < t_low ||
        (int16_t)g_humid_raw > h_high || (int16_t)g_humid_raw < h_low ||
        l_val > l_high || l_val < l_low)
    {
        g_alarm_mode   = ALARM_MODE_LIMIT;
        g_alarm_active = 1;
    }
    else
    {
        g_alarm_mode   = ALARM_MODE_OFF;
        g_alarm_active = 0;
    }
}

/* ============================================================
 * 蜂鸣器驱动
 * ============================================================ */

/**
 * @brief  根据报警模式驱动蜂鸣器
 *
 * OFF   → 关闭
 * LIMIT → 翻转 (断续响, 需要周期性调用)
 * SOLID → 常开 (长响)
 */
static void _Buzzer_Drive(void)
{
    if (g_alarm_mode == ALARM_MODE_LIMIT)
    {
        BUZZER_TOGGLE;     /* 越限: 断续响 */
    }
    else if (g_alarm_mode == ALARM_MODE_SOLID)
    {
        BUZZER_ON;         /* 失效: 长响 */
    }
    else
    {
        BUZZER_OFF;        /* 正常: 不响 */
    }
}

/* ============================================================
 * 对外接口
 * ============================================================ */

/**
 * @brief  报警处理 — 检测 + 蜂鸣器驱动
 *         在 SensorTask 中每次采集后调用
 */
void Alert_Process(void)
{
    _Alert_Check();
    _Buzzer_Drive();
}

/**
 * @brief  强制清除报警 + 关蜂鸣器
 *         在 MenuTask 中长按2s时调用
 */
void Alert_Clear(void)
{
    g_alarm_active = 0;
    g_alarm_mode   = ALARM_MODE_OFF;
    BUZZER_OFF;
}
