/*
 * app_menu.c
 *
 * 菜单应用层 — 三级菜单状态机 + 编码器交互
 *
 * 通信机制: 队列(MenuStateQueue) + 信号量(MenuStateSem)
 *   状态变化时填充 MenuState_t → osMessagePut → osSemaphoreRelease
 *
 * 交互流程:
 *   监控 → 按 → 检测项列表(旋转滚动) → 按 → 子项选择(旋转滚动)
 *        → 按 → 修改阈值(旋转调值) → 按 → 摘要(5秒自动回监控)
 *
 * 长按: 2s清除报警, 10s恢复出厂阈值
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
#include "app_flash.h" 
#include <stdio.h>

/* ============================================================
 * 阈值范围定义 — 每个检测项每个子项的最小/最大值
 * ============================================================ */
typedef struct {
    int16_t min;
    int16_t max;
} ThreshRange;

/* 阈值范围表 [item][sub] — 和 get_thresh_ptr 里的指针顺序严格对应 */
static const ThreshRange _thresh_range[MENU_ITEM_COUNT][MENU_SUB_COUNT_MAX] = {
    /* MENU_ITEM_TEMP */
    { { -400, 1000 }, { -400, 500 }, { 0, 200 } },
    /* MENU_ITEM_HUMID */
    { {    0, 1000 }, {    0, 500 }, { 0, 200 } },
    /* MENU_ITEM_LIGHT */
    { {    0,10000 }, {    0,5000 }, { 0, 200 } },
    /* MENU_ITEM_ALARM */
    { {    1,  100 }, {    1, 100 }, { 0,   0 } },
    /* MENU_ITEM_BUZZER */
    { {    1,   50 }, {    1,  50 }, { 0,   0 } },
};

/* 每个检测项的子项数量 */
static const uint8_t _sub_count[MENU_ITEM_COUNT] = { 3, 3, 3, 1, 1 };
/* 温度:3, 湿度:3, 光照:3, 报警延时:1, 蜂鸣时长:1 */

/* 按键长按判定时间 */
#define BTN_SHORT_MS    2000U    /* <2s 短按 */
#define BTN_CLEAR_MS    10000U   /* <10s 长按2s: 清除报警 */
                                  /* ≥10s 超长按: 恢复出厂 */

/* 摘要自动退出时间 */
#define SUMMARY_TIMEOUT_MS  5000U

/* ============================================================
 * 全局变量 (DisplayTask 读)
 * ============================================================ */
static volatile uint8_t  menu_state  = MENU_STATE_MONITOR;
static volatile uint8_t  menu_item   = 0;
static volatile uint8_t  menu_sub    = 0;
static volatile int16_t  menu_scroll = 0;

/* ============================================================
 * 模块内部状态
 * ============================================================ */
static int32_t   _enc_val        = 0;
static uint32_t  _btn_press_tick = 0;
static uint8_t   _btn_last       = 1;
static uint32_t  _summary_tick   = 0;

/* ============================================================
 * 内部辅助函数
 * ============================================================ */

/**
 * @brief  获取检测项的子项数量
 */
static uint8_t _get_sub_count(uint8_t item)
{
    if (item >= MENU_ITEM_COUNT) return 0;
    return _sub_count[item];
}

/**
 * @brief  获取当前选中子项的阈值指针
 *
 * 根据 (menu_item, menu_sub) 查找对应的全局阈值变量地址,
 * 返回的指针可直接读写。
 */
static volatile int16_t *_get_thresh_ptr(void)
{
    if (menu_item == MENU_ITEM_TEMP)
    {
        switch (menu_sub)
        {
            case MENU_SUB_HIGH:       return &g_thresh.temp_high;
            case MENU_SUB_LOW:        return &g_thresh.temp_low;
            case MENU_SUB_HYSTERESIS: return &g_thresh.hysteresis_temp;
        }
    }
    else if (menu_item == MENU_ITEM_HUMID)
    {
        switch (menu_sub)
        {
            case MENU_SUB_HIGH:       return &g_thresh.humid_high;
            case MENU_SUB_LOW:        return &g_thresh.humid_low;
            case MENU_SUB_HYSTERESIS: return &g_thresh.hysteresis_humid;
        }
    }
    else if (menu_item == MENU_ITEM_LIGHT)
    {
        switch (menu_sub)
        {
            case MENU_SUB_HIGH:       return &g_thresh.light_high;
            case MENU_SUB_LOW:        return &g_thresh.light_low;
            case MENU_SUB_HYSTERESIS: return &g_thresh.hysteresis_light;
        }
    }
    else if (menu_item == MENU_ITEM_ALARM)
    {
        return &g_thresh.alarm_delay;
    }
    else if (menu_item == MENU_ITEM_BUZZER)
    {
        return &g_thresh.buzzer_len;
    }

    /* 默认安全返回 */
    return &g_thresh.temp_high;
}

/**
 * @brief  阈值限幅 — 根据 _thresh_range 查表裁剪
 */
static void _clamp_thresh(volatile int16_t *p)
{
    uint8_t item = menu_item;
    uint8_t sub  = menu_sub;

    if (item >= MENU_ITEM_COUNT || sub >= MENU_SUB_COUNT_MAX)
        return;

    int16_t val = *p;
    int16_t lo  = _thresh_range[item][sub].min;
    int16_t hi  = _thresh_range[item][sub].max;

    if (val < lo) val = lo;
    if (val > hi) val = hi;
    *p = val;
}

/* ============================================================
 * 编码器旋转处理
 * ============================================================ */

/**
 * @brief  处理编码器旋转 — 根据当前菜单层级执行不同操作
 * @param  delta  旋转步数 (负=左扭向下, 正=右扭向上)
 */
static void _Menu_HandleRotate(int32_t delta)
{
    switch (menu_state)
    {
    case MENU_STATE_LIST:
        /* 旋转: 滚动检测项 */
        if (delta < 0)   menu_scroll++;       /* 左扭=向下 */
        else              menu_scroll--;

        if (menu_scroll < 0)                 menu_scroll = 0;
        if (menu_scroll >= MENU_ITEM_COUNT)  menu_scroll = MENU_ITEM_COUNT - 1;
        menu_item = (uint8_t)menu_scroll;
        break;

    case MENU_STATE_SUB:
    {
        /* 旋转: 滚动子项 */
        uint8_t cnt = _get_sub_count(menu_item);
        if (delta < 0)   menu_sub++;
        else              menu_sub--;

        if (menu_sub >= cnt)
        {
            menu_sub = (delta < 0) ? (uint8_t)(cnt - 1) : 0;
        }
        break;
    }

    case MENU_STATE_EDIT:
    {
        /* 旋转: 修改阈值 (加锁保护) */
        volatile int16_t *p = _get_thresh_ptr();
        if (osMutexWait(ThreshMutexHandle, 50) == osOK) {
            if (delta < 0)   *p -= 1;
            else              *p += 1;
            _clamp_thresh(p);
            osMutexRelease(ThreshMutexHandle);
        }
        break;
    }

    default:
        break;
    }
}

/* ============================================================
 * 按键处理
 * ============================================================ */

/**
 * @brief  处理短按 — 菜单状态切换
 *
 * 状态流转: MONITOR → LIST → SUB → EDIT → SUMMARY → MONITOR
 */
static void _Menu_HandleShortPress(void)
{
    switch (menu_state)
    {
    case MENU_STATE_SUMMARY:
        menu_state = MENU_STATE_MONITOR;
        break;

    case MENU_STATE_MONITOR:
        menu_state  = MENU_STATE_LIST;
        menu_scroll = 0;
        menu_item   = 0;
        break;

    case MENU_STATE_LIST:
        menu_state = MENU_STATE_SUB;
        menu_sub   = 0;
        break;

    case MENU_STATE_SUB:
        menu_state = MENU_STATE_EDIT;
        break;

    case MENU_STATE_EDIT:
        /* 修改完成 → 进入摘要 */
        Flash_Save();
        menu_state  = MENU_STATE_SUMMARY;
        _summary_tick = osKernelSysTick();
        break;

    default:
        break;
    }
}

/**
 * @brief  处理长按 — 清除报警 / 恢复出厂阈值
 * @param  held_ms  按键持续毫秒数
 */
static void _Menu_HandleLongPress(uint32_t held_ms)
{
    if (held_ms < BTN_CLEAR_MS)
    {
        /* 长按2s: 清除报警 */
        Alert_Clear();
        menu_state = MENU_STATE_MONITOR;
    }
    else
    {
        /* 超长按10s: 恢复出厂阈值 */
        Flash_Reset(); 
        menu_state = MENU_STATE_MONITOR;
    }
}

/* ============================================================
 * 对外接口
 * ============================================================ */

void Menu_Init(void)
{
    osDelay(100);

    _enc_val      = (int32_t)Encoder_GetCount();
    menu_state  = MENU_STATE_MONITOR;
    menu_item   = 0;
    menu_sub    = 0;
    menu_scroll = 0;
}

/* ---- 发送菜单状态到队列 ---- */
static void _Menu_SendState(void)
{
    MenuState_t data;
    data.state    = menu_state;
    data.item     = menu_item;
    data.sub      = menu_sub;
    data.reserved = 0;
    data.scroll   = menu_scroll;
    if (osMessagePut(MenuStateQueueHandle, (uint32_t)&data, 0) == osOK) {
        osSemaphoreRelease(MenuStateSemHandle);
    }
}

void MenuTask_Run(void)
{
    /* ---- 读取编码器 ---- */
    int32_t new_val = (int32_t)Encoder_GetCount();
    int32_t delta   = new_val - _enc_val;
    _enc_val = new_val;

    /* ---- 摘要自动退出 ---- */
    if (menu_state == MENU_STATE_SUMMARY)
    {
        if ((osKernelSysTick() - _summary_tick) >= SUMMARY_TIMEOUT_MS)
        {
            menu_state = MENU_STATE_MONITOR;
            _Menu_SendState();
        }
    }

    /* ---- 旋转处理 ---- */
    if (delta != 0)
    {
        _Menu_HandleRotate(delta);
        _Menu_SendState();
    }

    /* ---- 按键检测 (边沿检测) ---- */
    uint8_t btn_now = HAL_GPIO_ReadPin(ENC_BTN_GPIO_Port, ENC_BTN_Pin);

    /* 按下沿 */
    if (btn_now == 0 && _btn_last == 1)
    {
        _btn_press_tick = osKernelSysTick();
    }

    /* 释放沿 — 按键动作判定 */
    if (btn_now == 1 && _btn_last == 0)
    {
        uint32_t held_ms = osKernelSysTick() - _btn_press_tick;

        /* 软件消抖：按压时间小于 50ms 视为抖动，忽略 */
        if (held_ms >= 50)
        {
            if (held_ms < BTN_SHORT_MS)
                _Menu_HandleShortPress();
            else
                _Menu_HandleLongPress(held_ms);
            _Menu_SendState();
        }
    }

    _btn_last = btn_now;
}
