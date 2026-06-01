/*
 * bsp_hcsr04.h
 *
 * 标准 HC-SR04 超声波测距模块驱动头文件
 *
 * 硬件连接:
 *   Trig — PB0 (GPIO 输出)
 *   Echo — PA6 (TIM3_CH1 输入捕获, PWM Input 模式)
 *   VCC  — 5V
 *   GND  — GND
 *
 * 测距原理:
 *   1. Trig 输出 10us 高电平触发测距
 *   2. Echo 接收高电平脉冲, 脉宽与距离成正比
 *   3. 距离(cm) = 脉宽(us) / 58
 *
 * 量程: 2cm ~ 400cm
 * 精度: 0.3cm
 *
 * 来源: 通用 HC-SR04 驱动, 网上可下载的原始版本
 */

#ifndef __BSP_HCSR04_H
#define __BSP_HCSR04_H

#include "main.h"

#define HCSR04_TRIG_PORT   GPIOB
#define HCSR04_TRIG_PIN    GPIO_PIN_0

void HCSR04_Init(void);
float HCSR04_GetDistance(void);
uint32_t HCSR04_GetPulseWidth(void);
uint8_t HCSR04_IsMeasuring(void);

/* 输入捕获中断回调 - 由 stm32f1xx_it.c 调用 */
void HCSR04_OnCapture(uint32_t rise, uint32_t fall);

#endif
