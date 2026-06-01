#include "bsp_delay.h"

/* 微秒延时 - 空循环实现(72MHz主频) */
void delay_us(uint32_t us)
{
    while (us--)
        for (volatile int i = 0; i < 72; i++)
            __NOP();
}

/* 毫秒延时 - 包装 HAL_Delay */
void delay_ms(uint32_t ms)
{
    HAL_Delay(ms);
}

/* 初始化(目前不需要,但保留扩展) */
void delay_init(void)
{
    /* 未来如果要改成 SysTick 精确计时,在这里初始化 */
}
