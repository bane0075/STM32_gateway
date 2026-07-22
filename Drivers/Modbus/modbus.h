/*
 * modbus.h
 *
 * Modbus RTU 主站驱动模板
 *
 * 硬件连接:
 *   USART2: PA2(TX), PA3(RX) — 9600-8-N-1
 *   RS485_DIR: PB1 — 收发切换 (High=发, Low=收)
 *
 * 温湿度传感器 (Modbus 从机):
 *   地址: 0x01
 *   功能码: 0x03 (读取保持寄存器)
 *   起始寄存器: 0x0001
 *   读取数量: 2 (温度 + 湿度)
 *
 * ===== 使用说明 =====
 * 1. 确保 CubeMX 已配置好 USART2 (9600, None parity) 和 RS485_DIR(PB1, GPIO_OUTPUT)
 * 2. 调用 Modbus_Get_TempHumid() / Modbus_Get_Light() 读取传感器
 *
 * 如果传感器地址或寄存器不同，修改下方宏定义即可
 */

#ifndef __MODBUS_H
#define __MODBUS_H

#include <stdint.h>
#include "main.h"       /* GPIO_PIN_SET/RESET, RS485_DIR 引脚宏 */


/* ============================================================
 * 用户需根据实际传感器修改的参数
 * ============================================================ */

/* ---- UART 波特率 ---- */
#define MODBUS_UART_BAUDRATE     9600   /* 与 CubeMX 配置保持一致 */

/* ---- t3.5 字符间隔 (标准 Modbus RTU) ---- */
/* 1 个字符 = 10 bits (1起始 + 8数据 + 1停止) */
/* t3.5 = 3.5 * 字符时间 = 3.5 * (10 / baudrate) 秒 = (35 * 1000) / baudrate 毫秒 */
/* 向上取整确保至少 1ms，避免小于 1ms 导致 HAL_GetTick 无法识别 */
#define MODBUS_T35_MS            (((35 * 1000) + (MODBUS_UART_BAUDRATE - 1)) / MODBUS_UART_BAUDRATE)

/* B-RS-L30 光照度传感器 (从机 ID=2) */
#define MODBUS_LIGHT_ADDR        0x02

/* 光照起始寄存器地址 (高字节在前) */
/* 0x0002 起, 读2个寄存器拼接为32位值 */
#define MODBUS_LIGHT_REG_START_H   0x00
#define MODBUS_LIGHT_REG_START_L   0x02

/* 读取的寄存器数量 (高字节在前) */
#define MODBUS_LIGHT_REG_COUNT_H   0x00
#define MODBUS_LIGHT_REG_COUNT_L   0x02

#define MODBUS_LIGHT_RESP_LEN    9        /* 响应9字节 */

/* 从机地址 */
#define MODBUS_SLAVE_ADDR    0x01

/* 读取的起始寄存器地址 (高字节在前) */
/* 0x0001 = 温度, 0x0002 = 湿度 (SHT30 转 Modbus) */
#define MODBUS_REG_START_H   0x00
#define MODBUS_REG_START_L   0x00

/* 读取的寄存器数量 (高字节在前) */
#define MODBUS_REG_COUNT_H   0x00
#define MODBUS_REG_COUNT_L   0x02

/* 期望的响应字节数 (不含CRC) */
#define MODBUS_RESP_LEN      9

/* RS485 收发切换 GPIO (已在 main.h 中定义: PB1) */
#define RS485_TX()  HAL_GPIO_WritePin(RS485_DIR_GPIO_Port, RS485_DIR_Pin, GPIO_PIN_SET)
#define RS485_RX()  HAL_GPIO_WritePin(RS485_DIR_GPIO_Port, RS485_DIR_Pin, GPIO_PIN_RESET)

/* ============================================================
 * CRC 函数
 * ============================================================ */
uint16_t CRC16_Modbus(uint8_t *data, uint8_t len, uint8_t method);

/* ============================================================
 * 高层读取函数
 * ============================================================
 * 发送 03 功能码问询帧 → 等待响应 → 解析温湿度
 *
 * 成功返回 1，失败返回 0
 * temp/ humid: 输出参数，实际值 = 返回值 / 10.0f
 */
int Modbus_Get_TempHumid(uint16_t *temp_raw, uint16_t *humid_raw);

int Modbus_Get_Light(uint32_t *lux_raw);  /* 成功返回1, 失败返回0 */

/* ============================================================
 * 底层收发函数 (如需自定义协议可调用)
 * ============================================================ */

/**
 * 发送问询帧并接收响应
 * @param tx_buf: 待发送的字节数组
 * @param tx_len: 发送字节数
 * @param rx_buf: 接收缓冲区
 * @param rx_max: 缓冲区大小
 * @return       接收到的字节数, 超时返回 0
 */
uint8_t Modbus_Transceive(uint8_t *tx_buf, uint8_t tx_len,
                          uint8_t *rx_buf, uint8_t rx_max);

void Modbus_ScanAddr(const uint8_t *addr_list, uint8_t count,
                     uint16_t reg_start, uint8_t reg_num);

#endif /* __MODBUS_H */
