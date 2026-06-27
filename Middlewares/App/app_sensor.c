/*
 * app_sensor.c
 *
 * 传感器应用层 — 温湿度采集 + 数据校验 + 自诊断
 *
 * 逻辑提取自原 freertos.c 的 StartDefaultTask
 */

#include "app_sensor.h"
#include "modbus.h"
#include "app_alert.h"
#include "bsp_buzzer.h"
#include "cmsis_os.h"

/* 传感器数据定义 */
volatile uint16_t g_temp_raw    = 0;
volatile uint16_t g_humid_raw   = 0;
volatile uint8_t  g_sensor_ok   = 0;

/* 自诊断状态定义 */
volatile uint8_t g_diag_sht30   = 0;  /* SHT30 传感器状态: 0=异常, 1=正常 */
volatile uint8_t g_diag_rs485  = 0;  /* RS485 通信状态: 0=异常, 1=正常 */

/* 连续失败计数 (模块内部使用) */
static uint8_t _rs485_fail_count = 0;

/**
 * @brief  传感器采集任务主循环体
 *         在 FreeRTOS 任务中循环调用: while(1) { SensorTask_Run(); osDelay(2000); }
 * @note   内部完成: Modbus读取 → 数据校验 → 自诊断更新 → 报警检测 → 蜂鸣器驱动
 */
void SensorTask_Run(void)
{
    uint16_t temp_raw, humid_raw;

    g_sensor_ok = Modbus_Get_TempHumid(&temp_raw, &humid_raw);  /* 成功返回1, 失败返回0 */

    if (g_sensor_ok == SENSOR_OK)  /* 读取成功 */
    {
        if ((int16_t)temp_raw < -400 || (int16_t)temp_raw > 1000 ||
            humid_raw > 1000)  /* 数据超硬件限度 */
        {
            g_sensor_ok = SENSOR_INVALID;  /* 设备状态设置为数值超硬件限 */
            _rs485_fail_count = 0;         /* 清空连续失败计数 */
            g_diag_sht30 = 1;              /* 自诊断状态正常 */
            g_diag_rs485 = 1;
        }
        else  /* 未超硬件限制 */
        {
            g_temp_raw  = temp_raw;   /* 更新全局变量为当前读取值 */
            g_humid_raw = humid_raw;
            _rs485_fail_count = 0;    /* 清空连续失败计数 */
            g_diag_sht30 = 1;        /* 自诊断状态正常 */
            g_diag_rs485 = 1;
        }
    }
    else  /* 读取失败 (g_sensor_ok 被返回了 0) */
    {
        g_sensor_ok = SENSOR_FAIL;   /* 明确设置失败状态 */
        _rs485_fail_count++;          /* 连续失败计数+1 */
        if (_rs485_fail_count >= 3)   /* 连续失败达 3 次, 认为设备失效 */
        {
            g_diag_sht30 = 0;         /* 自诊断状态异常 */
            g_diag_rs485 = 0;
        }
    }

    /* 报警检测 + 蜂鸣器驱动 (封装在 app_alert 模块中) */
    Alert_Process();
}
