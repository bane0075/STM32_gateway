/*
 * app_sensor.c
 *
 * 传感器应用层 — 温湿度/光照度采集 + 数据校验 + 自诊断
 *
 * 逻辑提取自原 freertos.c 的 StartDefaultTask
 */

#include "app_sensor.h"
#include "modbus.h"
#include "app_alert.h"
#include "cmsis_os.h"

/* ============================================================
 * 数据有效性阈值
 * ============================================================ */
#define TEMP_RAW_MIN       (-400)   /* -40.0 °C */
#define TEMP_RAW_MAX       1000     /* 100.0 °C */
#define HUMID_RAW_MAX      1000     /* 100.0 %  */
#define FAIL_COUNT_MAX     3        /* 连续失败 N 次标记异常    */
#define LIGHT_VALID_MIN    10U      /* 光照滤波下限 (0.01 lux)  */

/* ============================================================
 * 传感器数据 (SensorTask 写, 其他任务读)
 * ============================================================ */
volatile uint16_t g_temp_raw    = 0;
volatile uint16_t g_humid_raw   = 0;
volatile uint8_t  g_sensor_ok   = 0;
volatile uint32_t g_light_raw   = 0;     /* 光照原始值 (实际照度 / 1000.0) */

/* ============================================================
 * 自诊断状态 (SensorTask 写, DisplayTask 读)
 * ============================================================ */
volatile uint8_t g_diag_sht30   = 0;  /* 0=异常, 1=正常 */
volatile uint8_t g_diag_rs485  = 0;  /* 0=异常, 1=正常 */
volatile uint8_t g_diag_light  = 0;  /* 0=异常, 1=正常 */

/* ============================================================
 * 模块内部变量
 * ============================================================ */
static uint8_t  _sht30_fail_count  = 0;
static uint8_t  _light_fail_count  = 0;
static uint32_t _last_valid_light  = 0;      /* 光照滤波上次有效值 */

/* ============================================================
 * 内部函数 (温湿度采集 / 光照度采集)
 * ============================================================ */

/**
 * @brief  温湿度采集 + 校验 + 自诊断更新
 *
 * 流程: Modbus读取 → 范围校验 → 更新全局变量 / 失败计数
 */
static void _Sensor_ReadTempHumid(void)
{
    uint16_t temp_raw, humid_raw;

    if (!Modbus_Get_TempHumid(&temp_raw, &humid_raw))
    {
        /* ---- 通信失败 ---- */
        g_sensor_ok = SENSOR_FAIL;
        _sht30_fail_count++;
        if (_sht30_fail_count >= FAIL_COUNT_MAX)
        {
            g_diag_sht30 = 0;
            g_diag_rs485 = 0;
        }
        return;
    }

    /* ---- 通信成功, 校验数据范围 ---- */
    _sht30_fail_count = 0;
    g_diag_sht30 = 1;
    g_diag_rs485 = 1;

    if ((int16_t)temp_raw < TEMP_RAW_MIN ||
        (int16_t)temp_raw > TEMP_RAW_MAX ||
        humid_raw > HUMID_RAW_MAX)
    {
        g_sensor_ok = SENSOR_INVALID;   /* 数值超硬件限度 */
        return;
    }

    /* ---- 数据合法, 更新全局变量 ---- */
    g_sensor_ok = SENSOR_OK;
    g_temp_raw  = temp_raw;
    g_humid_raw = humid_raw;
}

/**
 * @brief  光照度采集 + 极简滤波 + 自诊断更新
 *
 * 滤波规则: 读到 ≤0.01lux (原始值≤10) 时沿用上次有效值,
 *           避免总线干扰导致的跳零
 */
static void _Sensor_ReadLight(void)
{
    uint32_t lux_raw;

    if (!Modbus_Get_Light(&lux_raw))
    {
        /* ---- 通信失败 ---- */
        _light_fail_count++;
        if (_light_fail_count >= FAIL_COUNT_MAX)
        {
            g_diag_light = 0;
        }
        return;
    }

    /* ---- 通信成功 ---- */
    _light_fail_count = 0;
    g_diag_light = 1;

    /* 极简滤波: 抛弃干扰值, 沿用上次有效值 */
    if (lux_raw > LIGHT_VALID_MIN)
    {
        g_light_raw = lux_raw;
        _last_valid_light = lux_raw;
    }
    /* else: g_light_raw 保持不变, 等效于沿用 _last_valid_light */
}

/* ============================================================
 * 对外接口
 * ============================================================ */

/**
 * @brief  传感器采集任务主循环体
 *         在 FreeRTOS 任务中循环调用: while(1) { SensorTask_Run(); osDelay(2000); }
 * @note   内部完成: Modbus读取 → 数据校验 → 自诊断更新 → 报警检测 → 蜂鸣器驱动
 */
void SensorTask_Run(void)
{
    _Sensor_ReadTempHumid();
    _Sensor_ReadLight();
    Alert_Process();
}
