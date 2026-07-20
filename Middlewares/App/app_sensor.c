/*
 * app_sensor.c
 *
 * 传感器应用层 — 温湿度/光照度采集 + 数据校验 + 自诊断
 *
 * 通信机制: 队列(SensorDataQueue) + 信号量(SensorDataSem)
 *   采集完成后填充 SensorData_t → osMessagePut → osSemaphoreRelease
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
 * 采集结果 (SensorTask 内部使用, 通过队列传递给 DisplayTask)
 * 不再使用全局变量, 避免多任务数据竞争
 * ============================================================ */
static SensorData_t _sensor_data;   /* 采集结果 (SensorTask 独占) */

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
        _sensor_data.sensor_ok = SENSOR_FAIL;
        _sht30_fail_count++;
        if (_sht30_fail_count >= FAIL_COUNT_MAX)
        {
            _sensor_data.diag_sht30  = 0;
            _sensor_data.diag_rs485 = 0;
        }
        return;
    }

    /* ---- 通信成功, 校验数据范围 ---- */
    _sht30_fail_count = 0;
    _sensor_data.diag_sht30  = 1;
    _sensor_data.diag_rs485 = 1;

    if ((int16_t)temp_raw < TEMP_RAW_MIN ||
        (int16_t)temp_raw > TEMP_RAW_MAX ||
        humid_raw > HUMID_RAW_MAX)
    {
        _sensor_data.sensor_ok = SENSOR_INVALID;   /* 数值超硬件限度 */
        return;
    }

    /* ---- 数据合法, 更新采集结果 ---- */
    _sensor_data.sensor_ok   = SENSOR_OK;
    _sensor_data.temp_raw    = temp_raw;
    _sensor_data.humid_raw   = humid_raw;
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
            _sensor_data.diag_light = 0;
        }
        return;
    }

    /* ---- 通信成功 ---- */
    _light_fail_count = 0;
    _sensor_data.diag_light = 1;

    /* 极简滤波: 抛弃干扰值, 沿用上次有效值 */
    if (lux_raw > LIGHT_VALID_MIN)
    {
        _sensor_data.light_raw = lux_raw;
        _last_valid_light = lux_raw;
    }
    /* else: _sensor_data.light_raw 保持不变, 等效于沿用 _last_valid_light */
}

/* ============================================================
 * 对外接口
 * ============================================================ */

/**
 * @brief  传感器采集任务主循环体
 *         在 FreeRTOS 任务中循环调用: while(1) { SensorTask_Run(); osDelay(2000); }
 * @note   内部完成: Modbus读取 → 数据校验 → 自诊断更新
 *         → 填充 SensorData_t → 队列发送 + 信号量通知 → 报警检测
 */
void SensorTask_Run(void) {

    // 1. 采集数据（结果写入 _sensor_data）
    _Sensor_ReadTempHumid();
    _Sensor_ReadLight();

    // 2. 发送到队列（队列存指针, _sensor_data 为 static 保证生命周期）
    //    队列深度 2, 但 DisplayTask 500ms 取一次, SensorTask 2000ms 发一次, 不会覆盖未取走的项
    if (osMessagePut(SensorDataQueueHandle, (uint32_t)&_sensor_data, 0) == osOK) {
        // 3. 释放信号量（通知 DisplayTask 有新数据）
        osSemaphoreRelease(SensorDataSemHandle);
    }
    // 如果队列满，丢弃数据（不会阻塞 SensorTask）

    // 4. 报警检测（直接传入采集结果, 无需全局变量）
    Alert_Process(&_sensor_data);
}
