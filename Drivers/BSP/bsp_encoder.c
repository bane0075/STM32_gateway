/*
 * bsp_encoder.c
 *
 * 标准 EC11 旋转编码器驱动实现
 *
 * TIM2 配置为 Encoder Mode 后, 硬件自动处理
 * 正转 → TIM2->CNT 增加
 * 反转 → TIM2->CNT 减少
 *
 * 来源: 通用 EC11 编码器驱动, 网上可下载的原始版本
 */

#include "bsp_encoder.h"
#include "tim.h" 

void Encoder_Init(void)
{
    /* TIM2 的编码器模式初始化已在 CubeMX 中完成 */
    /* 这里只清零计数器 */
    __HAL_TIM_SET_COUNTER(&htim2, 0);
    HAL_TIM_Encoder_Start(&htim2, TIM_CHANNEL_ALL);
}

int16_t Encoder_GetCount(void)
{
    return (int16_t)__HAL_TIM_GET_COUNTER(&htim2);
}

void Encoder_SetCount(int16_t val)
{
    __HAL_TIM_SET_COUNTER(&htim2, val);
}

void Encoder_Reset(void)
{
    __HAL_TIM_SET_COUNTER(&htim2, 0);
}
