/*
 * app_sensor.h
 *
 * 传感器应用层 — 温湿度/光照度采集 + 数据校验 + 自诊断
 *
 * 提供:
 *   SensorTask_Run()    — 传感器采集任务主循环 (在 freertos.c 中调用)
 *   传感器数据 / 自诊断状态的 extern 声明
 */

#ifndef __APP_SENSOR_H
#define __APP_SENSOR_H

#include <stdint.h>

/* 传感器状态码 */
#define SENSOR_FAIL     0   /* 通信失败（无响应/CRC错/连续3次失败） */
#define SENSOR_OK       1   /* 读取成功，数据合法 */
#define SENSOR_INVALID  2   /* 读取成功，但数据超范围 */

/* 传感器数据 (定义在 app_sensor.c, SensorTask 写) */
extern volatile uint16_t g_temp_raw;
extern volatile uint16_t g_humid_raw;
extern volatile uint8_t  g_sensor_ok;
extern volatile uint32_t g_light_raw;     /* 光照原始值 (实际照度 = g_light_raw / 1000.0) */

/* 自诊断状态 (定义在 app_sensor.c, SensorTask 写) */
extern volatile uint8_t g_diag_sht30;
extern volatile uint8_t g_diag_rs485;
extern volatile uint8_t g_diag_light;    /* 光照传感器诊断: 0=异常, 1=正常 */

/* 传感器采集任务主循环 (在 FreeRTOS 任务中调用) */
void SensorTask_Run(void);

#endif
