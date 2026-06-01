/*
 * bsp_encoder.h
 *
 * 标准 EC11 旋转编码器驱动头文件
 *
 * 硬件连接:
 *   A 相 — PA0 (TIM2_CH1)
 *   B 相 — PA1 (TIM2_CH2)
 *   按键 — 暂未分配 (EC11 内部按键)
 *   VCC  — 3.3V
 *   GND  — GND
 *
 * 工作原理:
 *   TIM2 配置为 Encoder Mode, 硬件自动计数
 *   正转时计数器增加, 反转时计数器减少
 *   通过读取 TIM2->CNT 获取当前位置
 *
 * 来源: 通用 EC11 编码器驱动, 网上可下载的原始版本
 */

#ifndef __BSP_ENCODER_H
#define __BSP_ENCODER_H

#include "main.h"
#include <stdio.h>

#define ENCODER_TIM          TIM2

#define ENCODER_MAX_COUNT    1000
#define ENCODER_MIN_COUNT    -1000

void Encoder_Init(void);
int16_t Encoder_GetCount(void);
void Encoder_SetCount(int16_t val);
void Encoder_Reset(void);

#endif
