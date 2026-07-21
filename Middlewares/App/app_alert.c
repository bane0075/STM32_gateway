/*
 * app_alert.c
 *
 * 报警检测模块 — 温湿度/光照度越限检测（蜂鸣器由 DisplayTask 控制）
 *
 * 通信机制: 队列(AlarmStateQueue) + 信号量(AlarmStateSem)
 *   Alert_Process/Alert_Clear → 填充 AlarmState_t → 队列发送 + 信号量通知
 *
 * 回差机制: 已报警时高阈值降低/低阈值提高回差, 避免阈值附近频繁切换
 */

#include "app_alert.h"
#include "app_sensor.h"
#include "app_threshold.h"
#include "cmsis_os.h"

/* ============================================================
 * 报警状态 (SensorTask 写, 通过队列传递给 DisplayTask)
 * ============================================================ */
static volatile uint8_t alarm_mode   = ALARM_MODE_OFF;
static volatile uint8_t alarm_active = 0;     /* 1=有任何报警 */

/* ============================================================
 * 内部函数 — 报警检测
 * ============================================================ */

/**
 * @brief  报警检测 — 设置 alarm_mode 和 alarm_active
 *
 * 优先级: 传感器失效(长响) > 越限(断续响) > 正常(不响)
 * 回差:   已报警时阈值自动内缩, 避免频繁切换
 *
 * 光照度单位转换:
 *   light_raw 单位: mlux (×1000)
 *   阈值单位:    dlux (×10)
 *   比较时 l_val = light_raw / 1000 (转为 dlux 级别)
 *
 * @param  p_data  本次采集结果
 */
static void _Alert_Check(const SensorData_t *p_data)
{
    /* ---- 1) 传感器失效 → 长响 (最高优先级) ---- */
    if (p_data->sensor_ok == SENSOR_FAIL || p_data->sensor_ok == SENSOR_INVALID)
    {
        alarm_mode   = ALARM_MODE_SOLID;
        alarm_active = 1;
        return;
    }

    /* ---- 2) 越限检测 (带回差, 加锁读取阈值) ---- */
    int16_t t_high, t_low, h_high, h_low;
    int32_t l_high, l_low;

    if (osMutexWait(ThreshMutexHandle, 50) == osOK)
    {
        /* 已报警: 高阈值降低回差, 低阈值提高回差 → 阈值内缩, 防止频繁切换 */
        t_high = alarm_active
            ? (g_thresh.temp_high - g_thresh.hysteresis_temp)
            : g_thresh.temp_high;
        t_low  = alarm_active
            ? (g_thresh.temp_low  + g_thresh.hysteresis_temp)
            : g_thresh.temp_low;

        h_high = alarm_active
            ? (g_thresh.humid_high - g_thresh.hysteresis_humid)
            : g_thresh.humid_high;
        h_low  = alarm_active
            ? (g_thresh.humid_low  + g_thresh.hysteresis_humid)
            : g_thresh.humid_low;

        l_high = alarm_active
            ? (g_thresh.light_high - g_thresh.hysteresis_light)
            : g_thresh.light_high;
        l_low  = alarm_active
            ? (g_thresh.light_low  + g_thresh.hysteresis_light)
            : g_thresh.light_low;

        osMutexRelease(ThreshMutexHandle);
    }
    else
    {
        /* 加锁失败, 用当前快照 (volatile 保证可见性) */
        t_high = alarm_active ? (g_thresh.temp_high - g_thresh.hysteresis_temp) : g_thresh.temp_high;
        t_low  = alarm_active ? (g_thresh.temp_low  + g_thresh.hysteresis_temp) : g_thresh.temp_low;
        h_high = alarm_active ? (g_thresh.humid_high - g_thresh.hysteresis_humid) : g_thresh.humid_high;
        h_low  = alarm_active ? (g_thresh.humid_low  + g_thresh.hysteresis_humid) : g_thresh.humid_low;
        l_high = alarm_active ? (g_thresh.light_high - g_thresh.hysteresis_light) : g_thresh.light_high;
        l_low  = alarm_active ? (g_thresh.light_low  + g_thresh.hysteresis_light) : g_thresh.light_low;
    }

    int32_t l_val = (int32_t)(p_data->light_raw / 1000U);

    /* 任意一项越限 → 断续响 */
    if ((int16_t)p_data->temp_raw > t_high || (int16_t)p_data->temp_raw < t_low ||
        (int16_t)p_data->humid_raw > h_high || (int16_t)p_data->humid_raw < h_low ||
        l_val > l_high || l_val < l_low)
    {
        alarm_mode   = ALARM_MODE_LIMIT;
        alarm_active = 1;
    }
    else
    {
        alarm_mode   = ALARM_MODE_OFF;
        alarm_active = 0;
    }
}

/* ============================================================
 * 对外接口
 * ============================================================ */

/* ---- 发送报警状态到队列 ---- */
static void _Alert_SendState(void)
{
    AlarmState_t data;
    data.active = alarm_active;
    data.mode   = alarm_mode;
    if (osMessagePut(AlarmStateQueueHandle, (uint32_t)&data, 0) == osOK) {
        osSemaphoreRelease(AlarmStateSemHandle);
    }
}

/**
 * @brief  报警处理 — 检测 + 蜂鸣器驱动
 *         在 SensorTask 中每次采集后调用
 * @param  p_data  本次采集结果
 */
void Alert_Process(const SensorData_t *p_data)
{
    _Alert_Check(p_data);
    _Alert_SendState();
}

/**
 * @brief  强制清除报警 + 关蜂鸣器
 *         在 MenuTask 中长按2s时调用
 */
void Alert_Clear(void)
{
    alarm_active = 0;
    alarm_mode   = ALARM_MODE_OFF;
    _Alert_SendState();
}
