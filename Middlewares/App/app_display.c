/*
 * app_display.c
 *
 * 显示应用层 — 菜单/监控画面绘制
 */

#include "app_display.h"
#include "bsp_oled.h"
#include "app_sensor.h"
#include "app_menu.h"
#include "app_threshold.h"
#include "app_alert.h"
#include <stdio.h>

/* 显示参数定义 */
volatile uint8_t g_disp_page = 0;

/* ---- 菜单辅助 ---- */

/* 获取第 index 项的名称 */
static const char *menu_label(uint8_t index)
{
    static const char * const labels[] = {
        "T High:", "T Low:", "H High:", "H Low:",
        "AlarmD:", "BuzLen:", "Hys T:", "Hys H:"
    };
    return labels[index];
}

/* 获取第 index 项的当前值 */
static int16_t menu_value(uint8_t index)
{
    switch (index) {
        case MENU_TEMP_HIGH:      return g_thresh_temp_high;
        case MENU_TEMP_LOW:       return g_thresh_temp_low;
        case MENU_HUMID_HIGH:     return g_thresh_humid_high;
        case MENU_HUMID_LOW:      return g_thresh_humid_low;
        case MENU_ALARM_DELAY:    return g_thresh_alarm_delay;
        case MENU_BUZZER_LEN:     return g_thresh_buzzer_len;
        case MENU_HYSTERESIS_TEMP:  return g_hysteresis_temp;
        case MENU_HYSTERESIS_HUMID: return g_hysteresis_humid;
        default: return 0;
    }
}

/* 获取第 index 项的单位 */
static const char *menu_unit(uint8_t index)
{
    static const char * const units[] = {
        "C", "C", "%", "%", "x100ms", "x100ms", "C", "%"
    };
    return units[index];
}

/* ---- 显示任务主循环 ---- */

void DisplayTask_Run(void)
{
    OLED_Clear();

    if (g_menu_active)
        Display_Menu();
    else
        Display_Monitor();

    OLED_Refresh();
}

/* ---- 画面绘制 ---- */

/* 菜单画面 */
void Display_Menu(void)
{
    char buf[22];

    sprintf(buf, ">> Menu [%d/%d]", g_menu_index + 1, MENU_COUNT);
    OLED_ShowString(0, 0, buf);

    OLED_ShowString(0, 2, (char *)menu_label(g_menu_index));
    sprintf(buf, "%d %s", menu_value(g_menu_index), menu_unit(g_menu_index));
    OLED_ShowString(0, 3, buf);

    OLED_ShowString(0, 6, "Rotate:adjust");
    OLED_ShowString(0, 7, "Press:next");
}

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
