/*
 * app_menu.c
 *
 * 菜单应用层 — 菜单状态管理 + 编码器交互
 *
 * 逻辑提取自原 freertos.c 的 StartEncoderTask
 */

#include "app_menu.h"
#include "app_display.h"
#include "app_threshold.h"
#include "app_alert.h"
#include "bsp_encoder.h"
#include "bsp_buzzer.h"
#include "cmsis_os.h"
#include "main.h"

/* 菜单状态定义 */
volatile uint8_t g_menu_active = 0;  /* 0=正常显示, 1=菜单显示 */
volatile uint8_t g_menu_index  = 0;  /* 当前菜单项索引 */

/* 编码器状态 (模块内部) */
static int32_t  _enc_val = 0;
static uint32_t _btn_press_tick = 0;
static uint8_t  _btn_last = 1;

/**
 * @brief  菜单/编码器初始化 (在任务启动前调用一次)
 */
void Menu_Init(void)
{
    BUZZER_OFF;
    Encoder_Init();
    osDelay(100);
    _enc_val = (int32_t)Encoder_GetCount();
}

/**
 * @brief  编码器任务主循环体
 *         在 FreeRTOS 任务中循环调用: while(1) { MenuTask_Run(); osDelay(10); }
 * @note   内部完成: 旋转调节阈值 + 按键检测(短按/长按/超长按)
 */
void MenuTask_Run(void)
{
    int32_t new_val = (int32_t)Encoder_GetCount();
    int32_t delta   = new_val - _enc_val;
    _enc_val = new_val;

    /* 旋转编码器 — 调节当前菜单项的阈值 */
    if (g_menu_active && delta != 0)
    {
        switch (g_menu_index)
        {
            case MENU_TEMP_HIGH:
                g_thresh_temp_high += delta;
                if (g_thresh_temp_high > 1000) g_thresh_temp_high = 1000;
                if (g_thresh_temp_high < -400) g_thresh_temp_high = -400;
                break;
            case MENU_TEMP_LOW:
                g_thresh_temp_low += delta;
                if (g_thresh_temp_low > 500)  g_thresh_temp_low = 500;
                if (g_thresh_temp_low < -400) g_thresh_temp_low = -400;
                break;
            case MENU_HUMID_HIGH:
                g_thresh_humid_high += delta;
                if (g_thresh_humid_high > 1000) g_thresh_humid_high = 1000;
                if (g_thresh_humid_high < 0)    g_thresh_humid_high = 0;
                break;
            case MENU_HUMID_LOW:
                g_thresh_humid_low += delta;
                if (g_thresh_humid_low > 500) g_thresh_humid_low = 500;
                if (g_thresh_humid_low < 0)   g_thresh_humid_low = 0;
                break;
            case MENU_ALARM_DELAY:
                g_thresh_alarm_delay += delta;
                if (g_thresh_alarm_delay > 100) g_thresh_alarm_delay = 100;
                if (g_thresh_alarm_delay < 1)   g_thresh_alarm_delay = 1;
                break;
            case MENU_BUZZER_LEN:
                g_thresh_buzzer_len += delta;
                if (g_thresh_buzzer_len > 50) g_thresh_buzzer_len = 50;
                if (g_thresh_buzzer_len < 1)  g_thresh_buzzer_len = 1;
                break;
            case MENU_HYSTERESIS_TEMP:
                g_hysteresis_temp += delta;
                if (g_hysteresis_temp > 200)  g_hysteresis_temp = 200;
                if (g_hysteresis_temp < 0)    g_hysteresis_temp = 0;
                break;
            case MENU_HYSTERESIS_HUMID:
                g_hysteresis_humid += delta;
                if (g_hysteresis_humid > 200) g_hysteresis_humid = 200;
                if (g_hysteresis_humid < 0)   g_hysteresis_humid = 0;
                break;
            default:
                break;
        }
    }

    /* 按键检测 — 沿沿检测 */
    uint8_t btn_now = HAL_GPIO_ReadPin(ENC_BTN_GPIO_Port, ENC_BTN_Pin);

    if (btn_now == 0 && _btn_last == 1)
    {
        _btn_press_tick = osKernelSysTick();
    }

    if (btn_now == 1 && _btn_last == 0)
    {
        uint32_t held_ms = (osKernelSysTick() - _btn_press_tick) / 1;

        if (held_ms < 2000)
        {
            /* 短按: 进入/切换菜单 */
            if (g_menu_active)
            {
                g_menu_index++;
                if (g_menu_index >= MENU_COUNT)
                {
                    g_menu_index = 0;
                    g_menu_active = 0;
                }
            }
            else
            {
                g_menu_active = 1;
                g_menu_index  = 0;
            }
        }
        else if (held_ms < 5000)
        {
            /* 长按: 清除报警 */
            Alert_Clear();
        }
        else if (held_ms < 10000)
        {
            /* 超长按: 重启系统 */
            HAL_Delay(50);
            NVIC_SystemReset();
        }
        else
        {
            /* 极长按: 恢复出厂阈值 */
            Threshold_Reset();
        }
    }

    _btn_last = btn_now;
}
