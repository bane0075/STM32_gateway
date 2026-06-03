/*
 * bsp_hcsr04.c
 *
 * 标准 HC-SR04 超声波测距模块驱动实现 (普通 IC + 中断方式)
 *
 * 硬件连接:
 *   Trig — PB0 (GPIO 推挽输出)
 *   Echo — PA6 (TIM3_CH1 输入捕获, CH1=direct Rising, CH2=indirect Falling)
 *   VCC  — 5V
 *   GND  — GND
 *
 * 测距原理 (普通 IC + 中断):
 *   1. Trig 输出 10us 高电平触发测距
 *   2. Echo 上升沿 → TIM3_CH1 捕获 (CC1 中断)
 *   3. Echo 下降沿 → TIM3_CH2 捕获 (CC2 中断)
 *   4. CaptureCallback 读 CCR2 - CCR1 = 脉宽(us)
 *   5. 距离 = 脉宽(us) / 58
 *
 * 来源: 通用 HC-SR04 驱动, 网上可下载的原始版本
 */

#include "bsp_hcsr04.h"
#include "bsp_delay.h"
#include "tim.h"

static volatile uint32_t _pulse_width = 0;  // 单位: us
static volatile uint8_t _capture_valid = 0; // 1 = 有新数据, 读后清零

void HCSR04_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    __HAL_RCC_GPIOB_CLK_ENABLE();

    /* Trig 配置为推挽输出 */
    GPIO_InitStruct.Pin = HCSR04_TRIG_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(HCSR04_TRIG_PORT, &GPIO_InitStruct);

    /* Trig 初始为低电平 */
    HAL_GPIO_WritePin(HCSR04_TRIG_PORT, HCSR04_TRIG_PIN, GPIO_PIN_RESET);

     /* 启动 TIM3 输入捕获中断 (CH1 + CH2 都需要手动启) */
    HAL_TIM_IC_Start_IT(&htim3, TIM_CHANNEL_1);
    HAL_TIM_IC_Start_IT(&htim3, TIM_CHANNEL_2);
}

static void HCSR04_Trig(void)
{
    /* 发送 10us 高电平触发脉冲 */
    HAL_GPIO_WritePin(HCSR04_TRIG_PORT, HCSR04_TRIG_PIN, GPIO_PIN_SET);
    delay_us(10);
    HAL_GPIO_WritePin(HCSR04_TRIG_PORT, HCSR04_TRIG_PIN, GPIO_PIN_RESET);
}

/*
 * HCSR04_OnCapture — 输入捕获中断回调
 * 由 stm32f1xx_it.c 中的 HAL_TIM_IC_CaptureCallback 调用
 */
void HCSR04_OnCapture(uint32_t rise, uint32_t fall)
{
    /*
     * 普通 IC + 中断方式:
     *   CH1 (direct) 捕获上升沿 → rise = CNT1
     *   CH2 (indirect) 捕获下降沿 → fall = CNT2
     *   脉宽 = fall - rise
     */
    if (fall >= rise)
    {
        _pulse_width = fall - rise;
    }
    else
    {
        /* 计数器溢出处理 (16位最大 65535us = 65.5ms) */
        _pulse_width = 0;
    }
    _capture_valid = 1;
}

float HCSR04_GetDistance(void)
{
    /* 主动触发一次测距 */
    HCSR04_Trig();

    /* 等待测量完成 (超时 50ms) */
    uint32_t tick = 0;
    while (_capture_valid == 0)
    {
        delay_ms(1);
        tick++;
        if (tick > 50) return -1.0f;  // 超时
    }

    _capture_valid = 0;

    if (_pulse_width == 0) return -2.0f;  // 溢出

    return (float)_pulse_width / 58.0f;  // cm
}

uint32_t HCSR04_GetPulseWidth(void)
{
    return _pulse_width;
}

uint8_t HCSR04_IsMeasuring(void)
{
    return _capture_valid;
}

