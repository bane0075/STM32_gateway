/*
 * bsp_oled.h
 *
 * 标准 SSD1306 OLED 128x64 I2C 驱动头文件
 * 适用于 0.96 寸 I2C OLED 模块
 *
 * 硬件连接:
 *   PB6(SCL) — OLED SCL
 *   PB7(SDA) — OLED SDA
 *   VCC(3.3V) — OLED VCC
 *   GND — OLED GND
 *
 * I2C 地址: 0x3C (7位) / 0x78 (8位)
 *
 * 来源: 通用 SSD1306 驱动, 网上可下载的原始版本
 */

#ifndef __BSP_OLED_H
#define __BSP_OLED_H

#include "main.h"
#include <string.h>
#include <stdio.h>

#define OLED_WIDTH     128
#define OLED_HEIGHT     64
#define OLED_PAGES       8
#define OLED_BUFFER_SIZE 1024

#define OLED_I2C_ADDR   0x78
#define OLED_CTRL_CMD   0x00
#define OLED_CTRL_DATA  0x40

extern I2C_HandleTypeDef hi2c1;

void OLED_Init(void);
void OLED_Clear(void);
void OLED_Fill(void);
void OLED_Refresh(void);
void OLED_ShowChar(uint8_t col, uint8_t page, char ch);
void OLED_ShowString(uint8_t col, uint8_t page, char *str);
void OLED_ShowNum(uint8_t col, uint8_t page, uint32_t num, uint8_t len);

#endif
