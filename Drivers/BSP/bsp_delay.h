#ifndef __BSP_DELAY_H
#define __BSP_DELAY_H

#include "main.h"

/* 微秒延时(用空操作实现,72MHz主频下约 1us) */
void delay_us(uint32_t us);

/* 毫秒延时(基于 HAL_Delay 包装) */
void delay_ms(uint32_t ms);

/* 初始化(可选,记录 SysTick 频率) */
void delay_init(void);

#endif
