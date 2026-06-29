/*
 * app_menu.c
 *
 * 菜单应用层 — 三级菜单状态机 + 编码器交互
 *
 * 交互流程:
 *   监控模式 → 按键 → 检测项列表(旋转滚动) → 按键 → 大/小阈值选择(旋转滚动)
 *           → 按键 → 修改阈值(旋转调值) → 按键 → 阈值摘要(2秒后回监控)
 *
 * 旋转方向: 左扭=向下(索引+1), 右扭=向上(索引-1)
 */

#include "app_menu.h"
#include "app_display.h"
#include "app_threshold.h"
#include "app_alert.h"
#include "bsp_encoder.h"
#include "bsp_buzzer.h"
#include "cmsis_os.h"
#include "main.h"
#include <stdio.h>

/* ---- 全局变量 ---- */
volatile uint8_t  g_menu_state  = MENU_STATE_MONITOR;
volatile uint8_t  g_menu_item   = 0;
volatile uint8_t  g_menu_sub    = 0;
volatile int16_t  g_menu_scroll = 0;

/* ---- 模块内部状态 ---- */
static int32_t   _enc_val = 0;
static uint32_t  _btn_press_tick = 0;
static uint8_t   _btn_last = 1;
static uint32_t  _summary_tick = 0;

/* 每个检测项的子项数量 */
static const uint8_t _sub_count[] = { 3, 3, 1, 1 };
/* 温度: 高/低/回差=3, 湿度: 高/低/回差=3, 报警延时: 1, 蜂鸣时长: 1 */

/* ---- 内部辅助函数 ---- */

/** 获取检测项 item 的子项数量 */
static uint8_t get_sub_count(uint8_t item)
{
    if (item >= MENU_ITEM_COUNT) return 2;
    return _sub_count[item];
}

/** 获取当前选中子项的阈值指针 */
static int16_t *get_thresh_ptr(void)
{
    if (g_menu_item == MENU_ITEM_TEMP)
    {
        switch (g_menu_sub)
        {
            case MENU_SUB_HIGH:       return (int16_t *)&g_thresh_temp_high;
            case MENU_SUB_LOW:        return (int16_t *)&g_thresh_temp_low;
            case MENU_SUB_HYSTERESIS: return (int16_t *)&g_hysteresis_temp;
        }
    }
    else if (g_menu_item == MENU_ITEM_HUMID)
    {
        switch (g_menu_sub)
        {
            case MENU_SUB_HIGH:       return (int16_t *)&g_thresh_humid_high;
            case MENU_SUB_LOW:        return (int16_t *)&g_thresh_humid_low;
            case MENU_SUB_HYSTERESIS: return (int16_t *)&g_hysteresis_humid;
        }
    }
    else if (g_menu_item == MENU_ITEM_ALARM)
    {
        switch (g_menu_sub)
        {
            case MENU_SUB_HIGH: return (int16_t *)&g_thresh_alarm_delay;
            case MENU_SUB_LOW:  return (int16_t *)&g_thresh_alarm_delay;
        }
    }
    else if (g_menu_item == MENU_ITEM_BUZZER)
    {
        switch (g_menu_sub)
        {
            case MENU_SUB_HIGH: return (int16_t *)&g_thresh_buzzer_len;
            case MENU_SUB_LOW:  return (int16_t *)&g_thresh_buzzer_len;
        }
    }
    return (int16_t *)&g_thresh_temp_high;
}

/** 阈值限幅 */
static void clamp_thresh(int16_t *p)
{
    if (g_menu_item == MENU_ITEM_TEMP)
    {
        switch (g_menu_sub)
        {
            case MENU_SUB_HIGH:
                if (*p > 1000) *p = 1000; if (*p < -400) *p = -400; break;
            case MENU_SUB_LOW:
                if (*p > 500) *p = 500; if (*p < -400) *p = -400; break;
            case MENU_SUB_HYSTERESIS:
                if (*p > 200) *p = 200; if (*p < 0) *p = 0; break;
        }
    }
    else if (g_menu_item == MENU_ITEM_HUMID)
    {
        switch (g_menu_sub)
        {
            case MENU_SUB_HIGH:
                if (*p > 1000) *p = 1000; if (*p < 0) *p = 0; break;
            case MENU_SUB_LOW:
                if (*p > 500) *p = 500; if (*p < 0) *p = 0; break;
            case MENU_SUB_HYSTERESIS:
                if (*p > 200) *p = 200; if (*p < 0) *p = 0; break;
        }
    }
    else if (g_menu_item == MENU_ITEM_ALARM)
    {
        if (*p > 100) *p = 100; if (*p < 1) *p = 1;
    }
    else if (g_menu_item == MENU_ITEM_BUZZER)
    {
        if (*p > 50) *p = 50; if (*p < 1) *p = 1;
    }
}

/* ---- 公共函数 ---- */

void Menu_Init(void)
{
    BUZZER_OFF;
    Encoder_Init();
    osDelay(100);
    _enc_val = (int32_t)Encoder_GetCount();
    g_menu_state  = MENU_STATE_MONITOR;
    g_menu_item   = 0;
    g_menu_sub    = 0;
    g_menu_scroll = 0;
}

void MenuTask_Run(void)
{
    int32_t new_val = (int32_t)Encoder_GetCount();
    int32_t delta   = new_val - _enc_val;
    _enc_val = new_val;

    /* ---- 摘要自动退出 ---- */
    if (g_menu_state == MENU_STATE_SUMMARY)
    {
        if ((osKernelSysTick() - _summary_tick) >= 5000U)
        {
            g_menu_state = MENU_STATE_MONITOR;
        }
        /* 摘要期间也检测按键(用于提前退出) */
    }

    /* ---- 旋转编码器处理 ---- */
    if (delta != 0)
    {
        switch (g_menu_state)
        {
        case MENU_STATE_LIST:
            /* 旋转: 滚动检测项 */
            if (delta < 0) /* 左扭=向下 */
                g_menu_scroll++;
            else            /* 右扭=向上 */
                g_menu_scroll--;

            if (g_menu_scroll < 0)                g_menu_scroll = 0;
            if (g_menu_scroll >= MENU_ITEM_COUNT) g_menu_scroll = MENU_ITEM_COUNT - 1;
            g_menu_item = (uint8_t)g_menu_scroll;
            break;

        case MENU_STATE_SUB:
            /* 旋转: 滚动子项 */
        {
            uint8_t cnt = get_sub_count(g_menu_item);
            if (delta < 0)
                g_menu_sub++;
            else
                g_menu_sub--;

            if (g_menu_sub >= cnt)
            {
                if (delta < 0) g_menu_sub = (uint8_t)(cnt - 1);
                else           g_menu_sub = 0;
            }
            break;
        }

        case MENU_STATE_EDIT:
            /* 旋转: 修改阈值 */
        {
            int16_t *p = get_thresh_ptr();
            if (delta < 0)
                *p -= 1;
            else
                *p += 1;
            clamp_thresh(p);
            break;
        }

        default:
            break;
        }
    }

    /* ---- 按键检测(沿沿检测) ---- */
    uint8_t btn_now = HAL_GPIO_ReadPin(ENC_BTN_GPIO_Port, ENC_BTN_Pin);

    /* 按下沿 */
    if (btn_now == 0 && _btn_last == 1)
    {
        _btn_press_tick = osKernelSysTick();
    }

    /* 释放沿 — 短按判定 */
    if (btn_now == 1 && _btn_last == 0)
    {
        uint32_t held_ms = (osKernelSysTick() - _btn_press_tick);

        if (held_ms < 2000U)
        {
            /* 短按: 状态切换 */
            switch (g_menu_state)
            {
            case MENU_STATE_SUMMARY:
                g_menu_state = MENU_STATE_MONITOR;
                break;

            case MENU_STATE_MONITOR:
                g_menu_state  = MENU_STATE_LIST;
                g_menu_scroll = 0;
                g_menu_item   = 0;
                break;

            case MENU_STATE_LIST:
                g_menu_state = MENU_STATE_SUB;
                g_menu_sub   = 0;
                break;

            case MENU_STATE_SUB:
                g_menu_state = MENU_STATE_EDIT;
                break;

            case MENU_STATE_EDIT:
                /* 修改完成 → 进入摘要 */
                g_menu_state    = MENU_STATE_SUMMARY;
                _summary_tick   = osKernelSysTick();
                break;

            default:
                break;
            }
        }
        else if (held_ms < 10000U)
        {
            /* 长按2s: 清除报警 */
            Alert_Clear();
            g_menu_state = MENU_STATE_MONITOR;
        }
        else
        {
            /* 超长按10s: 恢复出厂阈值 */
            Threshold_Reset();
            g_menu_state = MENU_STATE_MONITOR;
        }
    }

    _btn_last = btn_now;
}
