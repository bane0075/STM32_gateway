/*
 * app_display.c
 *
 * 显示应用层 — 各画面绘制
 *
 * 画面:
 *   监控画面     — 传感器数据 + 诊断状态 + 报警状态
 *   检测项列表   — 温度/湿度/报警延时/蜂鸣时长 (旋转滚动)
 *   子项选择     — 大阈值/小阈值/回差 (旋转滚动)
 *   阈值修改     — 当前值 + 单位 (旋转调值)
 *   阈值摘要     — 检测项名称 + 大阈值 + 小阈值 (2秒自动退出)
 */

#include "app_display.h"
#include "app_menu.h"
#include "bsp_oled.h"
#include "app_sensor.h"
#include "app_threshold.h"
#include "app_alert.h"
#include <stdio.h>
#include <string.h>

/* 显示参数定义 */
volatile uint8_t g_disp_page = 0;

/* ---- 辅助: 获取检测项名称 ---- */
static const char *item_name(uint8_t item)
{
    static const char * const names[] = {
        "TEMP", "HUMID", "ALARM-D", "BUZZER"
    };
    if (item >= MENU_ITEM_COUNT) return "----";
    return names[item];
}

static const char *item_name_cn(uint8_t item)
{
    static const char * const names[] = {
        "Temperature", "Humidity", "Alarm Delay", "Buzzer Len"
    };
    if (item >= MENU_ITEM_COUNT) return "----";
    return names[item];
}

/* ---- 辅助: 获取子项名称 ---- */
static const char *sub_name(uint8_t item, uint8_t sub)
{
    /* 温度和湿度有3个子项(高/低/回差) */
    if (item == MENU_ITEM_TEMP || item == MENU_ITEM_HUMID)
    {
        switch (sub)
        {
            case MENU_SUB_HIGH:       return "High:";
            case MENU_SUB_LOW:        return "Low:";
            case MENU_SUB_HYSTERESIS: return "Hyst:";
        }
    }
    else if (item == MENU_ITEM_ALARM)
    {
        return "Delay:";
    }
    else if (item == MENU_ITEM_BUZZER)
    {
        return "Length:";
    }
    return "----";
}

/* ---- 辅助: 获取子项当前值 ---- */
static int16_t sub_value(uint8_t item, uint8_t sub)
{
    if (item == MENU_ITEM_TEMP)
    {
        switch (sub)
        {
            case MENU_SUB_HIGH:       return g_thresh_temp_high;
            case MENU_SUB_LOW:        return g_thresh_temp_low;
            case MENU_SUB_HYSTERESIS: return g_hysteresis_temp;
        }
    }
    else if (item == MENU_ITEM_HUMID)
    {
        switch (sub)
        {
            case MENU_SUB_HIGH:       return g_thresh_humid_high;
            case MENU_SUB_LOW:        return g_thresh_humid_low;
            case MENU_SUB_HYSTERESIS: return g_hysteresis_humid;
        }
    }
    else if (item == MENU_ITEM_ALARM)
    {
        switch (sub)
        {
            case MENU_SUB_HIGH: return g_thresh_alarm_delay;
            case MENU_SUB_LOW:  return g_thresh_alarm_delay;
        }
    }
    else if (item == MENU_ITEM_BUZZER)
    {
        switch (sub)
        {
            case MENU_SUB_HIGH: return g_thresh_buzzer_len;
            case MENU_SUB_LOW:  return g_thresh_buzzer_len;
        }
    }
    return 0;
}

/* ---- 辅助: 获取子项单位 ---- */
static const char *sub_unit(uint8_t item, uint8_t sub)
{
    if (item == MENU_ITEM_TEMP)
    {
        switch (sub)
        {
            case MENU_SUB_HIGH:       return "C";
            case MENU_SUB_LOW:        return "C";
            case MENU_SUB_HYSTERESIS: return "C";
        }
    }
    else if (item == MENU_ITEM_HUMID)
    {
        switch (sub)
        {
            case MENU_SUB_HIGH:       return "%";
            case MENU_SUB_LOW:        return "%";
            case MENU_SUB_HYSTERESIS: return "%";
        }
    }
    else if (item == MENU_ITEM_ALARM)
    {
        return "x100ms";
    }
    else if (item == MENU_ITEM_BUZZER)
    {
        return "x100ms";
    }
    return "";
}

/* ---- 辅助: 获取高阈值值(摘要用) ---- */
static int16_t item_high_val(uint8_t item)
{
    switch (item)
    {
        case MENU_ITEM_TEMP:   return g_thresh_temp_high;
        case MENU_ITEM_HUMID:  return g_thresh_humid_high;
        case MENU_ITEM_ALARM:  return g_thresh_alarm_delay;
        case MENU_ITEM_BUZZER: return g_thresh_buzzer_len;
        default: return 0;
    }
}

/* ---- 辅助: 获取低阈值值(摘要用) ---- */
static int16_t item_low_val(uint8_t item)
{
    switch (item)
    {
        case MENU_ITEM_TEMP:   return g_thresh_temp_low;
        case MENU_ITEM_HUMID:  return g_thresh_humid_low;
        case MENU_ITEM_ALARM:  return g_thresh_alarm_delay;
        case MENU_ITEM_BUZZER: return g_thresh_buzzer_len;
    }
    return 0;
}

/* ======================== 显示任务主循环 ======================== */

void DisplayTask_Run(void)
{
    OLED_Clear();

    switch (g_menu_state)
    {
    case MENU_STATE_MONITOR:
        Display_Monitor();
        break;
    case MENU_STATE_LIST:
        Display_MenuList();
        break;
    case MENU_STATE_SUB:
        Display_MenuSub();
        break;
    case MENU_STATE_EDIT:
        Display_MenuEdit();
        break;
    case MENU_STATE_SUMMARY:
        Display_MenuSummary();
        break;
    default:
        Display_Monitor();
        break;
    }

    OLED_Refresh();
}

/* ======================== 各画面绘制 ======================== */

/* 监控画面 */
void Display_Monitor(void)
{
    char buf[22];

    OLED_ShowString(0, 0, "Gateway v1.0");

    sprintf(buf, "TH:%s RS485:%s",
            g_diag_sht30 ? "OK" : "FAIL",
            g_diag_rs485 ? "OK" : "FAIL");
    OLED_ShowString(0, 2, buf);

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

    sprintf(buf, "Status:%s", g_alarm_active ? "ALARM!" : "NORMAL");
    OLED_ShowString(0, 6, buf);

    OLED_ShowString(0, 7, "Press: menu");
}

/* 检测项列表画面 */
void Display_MenuList(void)
{
    char buf[22];
    uint8_t i;

    OLED_ShowString(0, 0, ">> Select Item");

    /* 显示最多3行, 以当前选中项为中心滚动 */
    for (i = 0; i < 3; i++)
    {
        uint8_t idx = (uint8_t)(g_menu_scroll + i);
        if (idx >= MENU_ITEM_COUNT) break;

        uint8_t row = (uint8_t)(2 + i);
        if (idx == g_menu_item)
        {
            /* 选中项前面加 > */
            sprintf(buf, "> %s", item_name(idx));
        }
        else
        {
            sprintf(buf, "  %s", item_name(idx));
        }
        OLED_ShowString(0, row, buf);
    }

    OLED_ShowString(0, 7, "Rotate:scroll");
}

/* 大/小阈值子项选择画面 */
void Display_MenuSub(void)
{
    char buf[22];

    sprintf(buf, "[%s] SubItem", item_name(g_menu_item));
    OLED_ShowString(0, 0, buf);

    /* 获取该检测项的子项数量 */
    uint8_t cnt;
    if (g_menu_item == MENU_ITEM_TEMP || g_menu_item == MENU_ITEM_HUMID)
        cnt = 3;
    else
        cnt = 1;

    /* 列出所有子项 */
    uint8_t i;
    for (i = 0; i < cnt; i++)
    {
        uint8_t row = (uint8_t)(2 + i);
        if (i == g_menu_sub)
        {
            sprintf(buf, "> %s %d %s",
                    sub_name(g_menu_item, i),
                    sub_value(g_menu_item, i),
                    sub_unit(g_menu_item, i));
        }
        else
        {
            sprintf(buf, "  %s %d %s",
                    sub_name(g_menu_item, i),
                    sub_value(g_menu_item, i),
                    sub_unit(g_menu_item, i));
        }
        OLED_ShowString(0, row, buf);
    }

    OLED_ShowString(0, 7, "Press:select");
}

/* 阈值修改画面 */
void Display_MenuEdit(void)
{
    char buf[22];

    sprintf(buf, "[%s] %s", item_name(g_menu_item), sub_name(g_menu_item, g_menu_sub));
    OLED_ShowString(0, 0, buf);

    /* 大字显示当前值 + 单位 */
    sprintf(buf, "%d %s", sub_value(g_menu_item, g_menu_sub), sub_unit(g_menu_item, g_menu_sub));
    OLED_ShowString(0, 3, buf);

    OLED_ShowString(0, 6, "Rotate:adjust");
    OLED_ShowString(0, 7, "Press:confirm");
}

/* 阈值摘要画面 (2秒后自动回监控) */
void Display_MenuSummary(void)
{
    char buf[22];

    /* 第0行: 检测项名称 */
    sprintf(buf, "[%s]", item_name_cn(g_menu_item));
    OLED_ShowString(0, 0, buf);

    /* 第2行: 高阈值 */
    sprintf(buf, "High: %d %s", item_high_val(g_menu_item), sub_unit(g_menu_item, MENU_SUB_HIGH));
    OLED_ShowString(0, 2, buf);

    /* 第3行: 低阈值 */
    sprintf(buf, "Low:  %d %s", item_low_val(g_menu_item), sub_unit(g_menu_item, MENU_SUB_LOW));
    OLED_ShowString(0, 3, buf);

    /* 第5行: 回差(仅温湿度有) */
    if (g_menu_item == MENU_ITEM_TEMP)
    {
        sprintf(buf, "Hyst: %d C", g_hysteresis_temp);
        OLED_ShowString(0, 5, buf);
    }
    else if (g_menu_item == MENU_ITEM_HUMID)
    {
        sprintf(buf, "Hyst: %d %%", g_hysteresis_humid);
        OLED_ShowString(0, 5, buf);
    }

    OLED_ShowString(0, 7, "Back in 5s...");
}
