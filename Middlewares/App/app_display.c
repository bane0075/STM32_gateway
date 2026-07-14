/*
 * app_display.c
 *
 * 显示应用层 — 各画面绘制
 *
 * 画面:
 *   监控画面     — 传感器数据 + 诊断状态 + 报警状态
 *   检测项列表   — 温度/湿度/光照/报警延时/蜂鸣时长 (旋转滚动)
 *   子项选择     — 大阈值/小阈值/回差 (旋转滚动)
 *   阈值修改     — 当前值 + 单位 (旋转调值)
 *   阈值摘要     — 检测项名称 + 大阈值 + 小阈值 + 回差 (5秒自动退出)
 */

#include "app_display.h"
#include "app_menu.h"
#include "bsp_oled.h"
#include "app_sensor.h"
#include "app_threshold.h"
#include "app_alert.h"
#include <stdio.h>
#include <string.h>

/* ============================================================
 * 阈值查找表 — 消除重复 if-switch
 *
 * 每个检测项最多 3 个子项 (高/低/回差), 每个子项对应:
 *   - 阈值变量指针 (用于读取当前值)
 *   - 单位字符串
 * ============================================================ */
typedef struct {
    volatile int16_t *p_val;   /* 指向阈值变量 */
    const char       *unit;    /* 单位字符串 */
} SubItemInfo;

/* [item][sub] 查找表 */
static const SubItemInfo _sub_info[MENU_ITEM_COUNT][MENU_SUB_COUNT_MAX] = {
    /* MENU_ITEM_TEMP: 高/低/回差 */
    { { &g_thresh_temp_high,   "C"   },
      { &g_thresh_temp_low,    "C"   },
      { &g_hysteresis_temp,    "C"   } },
    /* MENU_ITEM_HUMID: 高/低/回差 */
    { { &g_thresh_humid_high,  "%"   },
      { &g_thresh_humid_low,   "%"   },
      { &g_hysteresis_humid,   "%"   } },
    /* MENU_ITEM_LIGHT: 高/低/回差 */
    { { &g_thresh_light_high,  "lux" },
      { &g_thresh_light_low,   "lux" },
      { &g_hysteresis_light,   "lux" } },
    /* MENU_ITEM_ALARM: 只有1个子项(Delay) */
    { { &g_thresh_alarm_delay, "x100ms" },
      { &g_thresh_alarm_delay, "x100ms" },
      { NULL,                   ""       } },
    /* MENU_ITEM_BUZZER: 只有1个子项(Length) */
    { { &g_thresh_buzzer_len,  "x100ms" },
      { &g_thresh_buzzer_len,  "x100ms" },
      { NULL,                   ""       } },
};

/* ============================================================
 * 显示全局变量 (DisplayTask 写)
 * ============================================================ */
volatile uint8_t g_disp_page = 0;

/* ============================================================
 * 子项名称 / 检测项名称 — 查找表
 * ============================================================ */
static const char * const _item_short_name[MENU_ITEM_COUNT] = {
    "TEMP", "HUMID", "LIGHT", "ALARM-D", "BUZZER"
};

static const char * const _item_full_name[MENU_ITEM_COUNT] = {
    "Temperature", "Humidity", "Light", "Alarm Delay", "Buzzer Len"
};

static const char * const _sub_name[MENU_SUB_COUNT_MAX] = {
    "High:", "Low:", "Hyst:"
};

/* 每个检测项的子项数量 (和 app_menu.c 一致) */
static const uint8_t _sub_count[MENU_ITEM_COUNT] = { 3, 3, 3, 1, 1 };

/* ============================================================
 * 内部辅助函数 — 全部查表, 无重复 if-switch
 * ============================================================ */

/** @brief  获取检测项短名 (如 "TEMP") */
static const char *_get_item_name(uint8_t item)
{
    if (item >= MENU_ITEM_COUNT) return "----";
    return _item_short_name[item];
}

/** @brief  获取检测项全名 (如 "Temperature") */
static const char *_get_item_full_name(uint8_t item)
{
    if (item >= MENU_ITEM_COUNT) return "----";
    return _item_full_name[item];
}

/** @brief  获取子项名称 (如 "High:") */
static const char *_get_sub_name(uint8_t sub)
{
    if (sub >= MENU_SUB_COUNT_MAX) return "----";
    return _sub_name[sub];
}

/** @brief  获取子项当前值 (通过查找表解引用) */
static int16_t _get_sub_value(uint8_t item, uint8_t sub)
{
    if (item >= MENU_ITEM_COUNT || sub >= MENU_SUB_COUNT_MAX)
        return 0;
    const SubItemInfo *info = &_sub_info[item][sub];
    if (info->p_val == NULL)
        return 0;
    return *(info->p_val);
}

/** @brief  获取子项单位 (如 "C", "%", "lux", "x100ms") */
static const char *_get_sub_unit(uint8_t item, uint8_t sub)
{
    if (item >= MENU_ITEM_COUNT || sub >= MENU_SUB_COUNT_MAX)
        return "";
    return _sub_info[item][sub].unit;
}

/* 前向声明 (static 函数需在使用前声明) */
static void _Draw_Monitor(void);
static void _Draw_MenuList(void);
static void _Draw_MenuSub(void);
static void _Draw_MenuEdit(void);
static void _Draw_MenuSummary(void);

/* ============================================================
 * 显示任务主循环
 * ============================================================ */

void DisplayTask_Run(void)
{
    OLED_Clear();

    switch (g_menu_state)
    {
    case MENU_STATE_MONITOR:
        _Draw_Monitor();
        break;
    case MENU_STATE_LIST:
        _Draw_MenuList();
        break;
    case MENU_STATE_SUB:
        _Draw_MenuSub();
        break;
    case MENU_STATE_EDIT:
        _Draw_MenuEdit();
        break;
    case MENU_STATE_SUMMARY:
        _Draw_MenuSummary();
        break;
    default:
        _Draw_Monitor();
        break;
    }

    OLED_Refresh();
}

/* ============================================================
 * 各画面绘制
 * ============================================================ */

/**
 * @brief  监控画面 — 传感器数据 + 诊断 + 报警状态
 *
 * 布局 (128×64, 8行):
 *   Row 0: 标题
 *   Row 2: 诊断状态 (SHT30 / Light / RS485)
 *   Row 3: 光照度
 *   Row 4-5: 温度 / 湿度
 *   Row 6: 报警状态
 *   Row 7: 提示
 */
static void _Draw_Monitor(void)
{
    char buf[22];

    OLED_ShowString(0, 0, "Gateway v1.0");

    /* 诊断状态行 */
    sprintf(buf, "TH:%s L:%s RS485:%s",
            g_diag_sht30  ? "OK" : "FAIL",
            g_diag_light  ? "OK" : "FAIL",
            g_diag_rs485  ? "OK" : "FAIL");
    OLED_ShowString(0, 2, buf);

    /* 光照度行 */
    if (g_diag_light)
    {
        uint32_t lux_int  = g_light_raw / 1000U;
        uint32_t lux_frac = (g_light_raw % 1000U) / 100U;
        sprintf(buf, "L:%lu.%01ulux", lux_int, (unsigned int)lux_frac);
        OLED_ShowString(0, 3, buf);
    }
    else
    {
        OLED_ShowString(0, 3, "L: FAIL");
    }

    /* 温湿度行 */
    if (g_sensor_ok == SENSOR_OK)
    {
        OLED_ShowString(0, 4, "T: ");
        OLED_ShowNum(16, 4, g_temp_raw / 10, 3);
        OLED_ShowChar(40, 4, '.');
        OLED_ShowChar(46, 4, '0' + (g_temp_raw % 10));
        OLED_ShowString(52, 4, "C");

        OLED_ShowString(0, 5, "H: ");
        OLED_ShowNum(16, 5, g_humid_raw / 10, 3);
        OLED_ShowChar(40, 5, '.');
        OLED_ShowChar(46, 5, '0' + (g_humid_raw % 10));
        OLED_ShowString(52, 5, "%");
    }
    else if (g_sensor_ok == SENSOR_INVALID)
    {
        OLED_ShowString(0, 4, "TH: INVALID!");
    }
    else
    {
        OLED_ShowString(0, 4, "TH Sensor: FAIL");
    }

    /* 报警状态行 */
    sprintf(buf, "Status:%s", g_alarm_active ? "ALARM!" : "NORMAL");
    OLED_ShowString(0, 6, buf);

    OLED_ShowString(0, 7, "Press: menu");
}

/**
 * @brief  检测项列表画面 — 旋转滚动, 选中项前加 ">"
 */
static void _Draw_MenuList(void)
{
    char buf[22];

    OLED_ShowString(0, 0, ">> Select Item");

    /* 最多3行, 以当前选中项为中心滚动 */
    for (uint8_t i = 0; i < 3; i++)
    {
        uint8_t idx = (uint8_t)(g_menu_scroll + i);
        if (idx >= MENU_ITEM_COUNT) break;

        uint8_t row = (uint8_t)(2 + i);
        if (idx == g_menu_item)
            sprintf(buf, "> %s", _get_item_name(idx));
        else
            sprintf(buf, "  %s", _get_item_name(idx));
        OLED_ShowString(0, row, buf);
    }

    OLED_ShowString(0, 7, "Rotate:scroll");
}

/**
 * @brief  子项选择画面 — 大阈值/小阈值/回差
 */
static void _Draw_MenuSub(void)
{
    char buf[22];

    sprintf(buf, "[%s] SubItem", _get_item_name(g_menu_item));
    OLED_ShowString(0, 0, buf);

    uint8_t cnt = _sub_count[g_menu_item];

    for (uint8_t i = 0; i < cnt; i++)
    {
        uint8_t row = (uint8_t)(2 + i);
        if (i == g_menu_sub)
            sprintf(buf, "> %s %d %s",
                    _get_sub_name(i),
                    _get_sub_value(g_menu_item, i),
                    _get_sub_unit(g_menu_item, i));
        else
            sprintf(buf, "  %s %d %s",
                    _get_sub_name(i),
                    _get_sub_value(g_menu_item, i),
                    _get_sub_unit(g_menu_item, i));
        OLED_ShowString(0, row, buf);
    }

    OLED_ShowString(0, 7, "Press:select");
}

/**
 * @brief  阈值修改画面 — 大字显示当前值
 */
static void _Draw_MenuEdit(void)
{
    char buf[22];

    sprintf(buf, "[%s] %s",
            _get_item_name(g_menu_item),
            _get_sub_name(g_menu_sub));
    OLED_ShowString(0, 0, buf);

    sprintf(buf, "%d %s",
            _get_sub_value(g_menu_item, g_menu_sub),
            _get_sub_unit(g_menu_item, g_menu_sub));
    OLED_ShowString(0, 3, buf);

    OLED_ShowString(0, 6, "Rotate:adjust");
    OLED_ShowString(0, 7, "Press:confirm");
}

/**
 * @brief  阈值摘要画面 — 展示最终阈值, 5秒自动退出
 */
static void _Draw_MenuSummary(void)
{
    char buf[22];

    /* 检测项名称 */
    sprintf(buf, "[%s]", _get_item_full_name(g_menu_item));
    OLED_ShowString(0, 0, buf);

    /* 高阈值 */
    sprintf(buf, "High: %d %s",
            _get_sub_value(g_menu_item, MENU_SUB_HIGH),
            _get_sub_unit(g_menu_item, MENU_SUB_HIGH));
    OLED_ShowString(0, 2, buf);

    /* 低阈值 */
    sprintf(buf, "Low:  %d %s",
            _get_sub_value(g_menu_item, MENU_SUB_LOW),
            _get_sub_unit(g_menu_item, MENU_SUB_LOW));
    OLED_ShowString(0, 3, buf);

    /* 回差 (仅温湿度/光照有) */
    if (_sub_count[g_menu_item] >= 3)
    {
        sprintf(buf, "Hyst: %d %s",
                _get_sub_value(g_menu_item, MENU_SUB_HYSTERESIS),
                _get_sub_unit(g_menu_item, MENU_SUB_HYSTERESIS));
        OLED_ShowString(0, 5, buf);
    }

    OLED_ShowString(0, 7, "Back in 5s...");
}
