/*
 * bsp_buzzer.h
 *
 * 标准有源蜂鸣器驱动头文件
 *
 * 硬件连接:
 *   信号线 — PB3 (GPIO 推挽输出)
 *   VCC    — 3.3V 或 5V (视模块规格)
 *   GND    — GND
 *
 * 低电平触发蜂鸣器 (S8050 NPN 驱动, VCC=3.3V)
 * 低电平响 (RESET=ON), 高电平不响 (SET=OFF)
 * 注意: 有源蜂鸣器内部自带振荡电路, 不需要 PWM
 *
 * 来源: 通用有源蜂鸣器驱动, 网上可下载的原始版本
 */

#ifndef __BSP_BUZZER_H
#define __BSP_BUZZER_H

#include <stdint.h>
#include "main.h"

#define BUZZER_PORT    GPIOB
#define BUZZER_PIN     GPIO_PIN_3

#define BUZZER_ON      HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN, GPIO_PIN_RESET)
#define BUZZER_OFF     HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN, GPIO_PIN_SET)
#define BUZZER_TOGGLE  HAL_GPIO_TogglePin(BUZZER_PORT, BUZZER_PIN)

void Buzzer_Init(void);
void Buzzer_On(void);
void Buzzer_Off(void);
void Buzzer_Beep(uint16_t duration_ms);

#endif
