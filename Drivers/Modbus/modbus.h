/*
 * modbus.h
 *
 * Modbus RTU 主站驱动模板
 *
 * 硬件连接:
 *   USART2: PA2(TX), PA3(RX) — 9600-8-E-1
 *   RS485_DIR: PB1 — 收发切换 (High=发, Low=收)
 *
 * 温湿度传感器 (Modbus 从机):
 *   地址: 0x01
 *   功能码: 0x03 (读取保持寄存器)
 *   起始寄存器: 0x0001
 *   读取数量: 2 (温度 + 湿度)
 *
 * ===== 使用说明 =====
 * 1. 确保 CubeMX 已配置好 USART2 (9600, Even parity) 和 RS485_DIR(PB1, GPIO_OUTPUT)
 * 2. 在 main.c 的 USER CODE Includes 中: #include "modbus.h"
 * 3. 在 main.c 的 USER CODE 2 中调用 Modbus_Init()
 * 4. 在 while(1) 中调用 Modbus_Get_TempHumid() 即可读取
 *
 * 如果传感器地址或寄存器不同，修改下方宏定义即可
 */

#ifndef __MODBUS_H
#define __MODBUS_H

#include "main.h"
#include <string.h>
#include <stdio.h>

/* ============================================================
 * 用户需根据实际传感器修改的参数
 * ============================================================ */

/* 从机地址 */
#define MODBUS_SLAVE_ADDR    0x01

/* 读取的起始寄存器地址 (高字节在前) */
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

#endif /* __MODBUS_H */
