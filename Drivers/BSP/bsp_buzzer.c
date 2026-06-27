/*
 * bsp_buzzer.c
 *
 * 有源蜂鸣器驱动 — 低电平触发 (S8050 NPN 驱动)
 *
 * 硬件连接:
 *   信号线 — PB3 (GPIO 推挽输出)
 *   VCC    — 3.3V
 *   GND    — GND
 */

#include "bsp_buzzer.h"
#include "main.h"

void Buzzer_Init(void)
{
    BUZZER_OFF;
}

void Buzzer_On(void)
{
    BUZZER_ON;
}

void Buzzer_Off(void)
{
    BUZZER_OFF;
}

void Buzzer_Beep(uint16_t duration_ms)
{
    BUZZER_ON;
    HAL_Delay(duration_ms);
    BUZZER_OFF;
}
