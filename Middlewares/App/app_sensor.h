/*
 * app_sensor.h
 *
 * 传感器应用层 — 温湿度/光照度采集 + 数据校验 + 自诊断
 *
 * 通信机制: 队列(SensorDataQueue) + 信号量(SensorDataSem)
 *   SensorTask → [队列+信号量] → DisplayTask
 *
 * 提供:
 *   SensorTask_Run()    — 传感器采集任务主循环 (在 freertos.c 中调用)
 *   SensorData_t        — 传感器数据结构体 (12 字节)
 *   队列/信号量句柄      — extern 声明
 */

#ifndef __APP_SENSOR_H
#define __APP_SENSOR_H

#include <stdint.h>
#include "cmsis_os.h"

/* 传感器状态码 */
#define SENSOR_FAIL 0 /* 通信失败（无响应/CRC错/连续3次失败） */
#define SENSOR_OK 1 /* 读取成功，数据合法 */
#define SENSOR_INVALID 2 /* 读取成功，但数据超范围 */

/* 传感器采集任务主循环 (在 FreeRTOS 任务中调用) */
void SensorTask_Run(void);

/* ============================================================
 * 队列和信号量定义（用于任务间通信）
 * ============================================================ */

// 传感器数据结构（12 字节，与 CubeMX 配置的 Item Size 匹配）
typedef struct {
    uint16_t temp_raw;    // 温度原始值（2 字节）
    uint16_t humid_raw;   // 湿度原始值（2 字节）
    uint32_t light_raw;   // 光照原始值（4 字节）
    uint8_t sensor_ok;    // 传感器状态（1 字节）
    uint8_t diag_sht30;   // SHT30 诊断状态（1 字节）
    uint8_t diag_rs485;   // RS485 诊断状态（1 字节）
    uint8_t diag_light;   // 光照传感器诊断状态（1 字节）
} SensorData_t;

// 外部引用（CubeMX 在 freertos.c 中已定义）
extern osMessageQId SensorDataQueueHandle;
extern osSemaphoreId SensorDataSemHandle;

/* 传感器数据通过队列传递，不再使用全局变量 */
/* Alert_Process() 由 SensorTask 调用，直接传入采集结果指针 */

#endif


