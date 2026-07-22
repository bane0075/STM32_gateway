/*
 * app_display.c
 *
 * 显示应用层 — 各画面绘制
 *
 * 通信机制: 接收 SensorDataQueue、MenuStateQueue、AlarmStateQueue
 *   通过信号量(SensorDataSem/MenuStateSem/AlarmStateSem) 等待数据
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
#include "bsp_buzzer.h"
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
    { { &g_thresh.temp_high,   "C"   },
      { &g_thresh.temp_low,    "C"   },
      { &g_thresh.hysteresis_temp,    "C"   } },
    /* MENU_ITEM_HUMID: 高/低/回差 */
    { { &g_thresh.humid_high,  "%"   },
      { &g_thresh.humid_low,   "%"   },
      { &g_thresh.hysteresis_humid,   "%"   } },
    /* MENU_ITEM_LIGHT: 高/低/回差 */
    { { &g_thresh.light_high,  "lux" },
      { &g_thresh.light_low,   "lux" },
      { &g_thresh.hysteresis_light,   "lux" } },
    /* MENU_ITEM_ALARM: 只有1个子项(Delay) */
    { { &g_thresh.alarm_delay, "x100ms" },
      { &g_thresh.alarm_delay, "x100ms" },
      { NULL,                   ""       } },
    /* MENU_ITEM_BUZZER: 只有1个子项(Length) */
    { { &g_thresh.buzzer_len,  "x100ms" },
      { &g_thresh.buzzer_len,  "x100ms" },
      { NULL,                   ""       } },
};

/* ============================================================
 * DisplayTask 本地缓存 (从队列解包后存此, 不再写回全局变量)
 * ============================================================ */
static SensorData_t  _disp_sensor;   /* 最新传感器数据 */
static MenuState_t   _disp_menu;      /* 最新菜单状态 */
static AlarmState_t  _disp_alarm;     /* 最新报警状态 */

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
 * 显示初始化 (FreeRTOS 启动前调用)
 * ============================================================ */
void Display_Init(void)
{
    OLED_Init();
    OLED_Clear();
    OLED_Refresh();
}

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

/** @brief  获取子项当前值 (通过查找表解引用, 加锁读取) */
static int16_t _get_sub_value(uint8_t item, uint8_t sub)
{
    int16_t val = 0;
    if (item >= MENU_ITEM_COUNT || sub >= MENU_SUB_COUNT_MAX)
        return 0;
    const SubItemInfo *info = &_sub_info[item][sub];
    if (info->p_val == NULL)
        return 0;
    if (osMutexWait(ThreshMutexHandle, 50) == osOK) {
        val = *(info->p_val);
        osMutexRelease(ThreshMutexHandle);
    } else {
        val = *(info->p_val);  /* 加锁失败, 直接读 volatile 快照 */
    }
    return val;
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

static uint32_t _run_cnt = 0;
void DisplayTask_Run(void) {
    osEvent evt;
    _run_cnt++;
    if (_run_cnt % 10 == 0) {
        printf("[DISP] Run %lu, state=%d\n", (unsigned long)_run_cnt, _disp_menu.state);
    }

    // 1. 处理传感器数据（阻塞等待 100ms）
    if (osSemaphoreWait(SensorDataSemHandle, 100) == osOK) {
        evt = osMessageGet(SensorDataQueueHandle, 0);
        if (evt.status == osEventMessage) {
            SensorData_t *p_data = (SensorData_t *)evt.value.p;
            if (p_data) {
                _disp_sensor = *p_data;   /* 拷贝到本地缓存 */
            }
        }
    }

    // 2. 处理菜单状态（非阻塞）
    if (osSemaphoreWait(MenuStateSemHandle, 0) == osOK) {
        evt = osMessageGet(MenuStateQueueHandle, 0);
        if (evt.status == osEventMessage) {
            MenuState_t *p_state = (MenuState_t *)evt.value.p;
            if (p_state) {
                _disp_menu = *p_state;   /* 拷贝到本地缓存 */
            }
        }
    }

    // 3. 处理报警状态（非阻塞）
    if (osSemaphoreWait(AlarmStateSemHandle, 0) == osOK) {
        evt = osMessageGet(AlarmStateQueueHandle, 0);
        if (evt.status == osEventMessage) {
            AlarmState_t *p_alarm = (AlarmState_t *)evt.value.p;
            if (p_alarm) {
                _disp_alarm = *p_alarm;   /* 拷贝到本地缓存 */
            }
        }
    }

    // 3.5 根据报警模式驱动蜂鸣器（输出动作归输出层）
    if (_disp_alarm.mode == ALARM_MODE_LIMIT)
    {
        BUZZER_TOGGLE;     /* 越限: 断续响 */
    }
    else if (_disp_alarm.mode == ALARM_MODE_SOLID)
    {
        BUZZER_ON;         /* 失效: 长响 */
    }
    else
    {
        BUZZER_OFF;        /* 正常: 不响 */
    }

    // 4. 根据菜单状态绘制对应画面（使用本地缓存）
    OLED_Clear();  /* 清空显示缓存，防止旧数据残留 */
    switch (_disp_menu.state) {
    case MENU_STATE_MONITOR:  _Draw_Monitor();  break;
    case MENU_STATE_LIST:     _Draw_MenuList(); break;
    case MENU_STATE_SUB:      _Draw_MenuSub();  break;
    case MENU_STATE_EDIT:     _Draw_MenuEdit(); break;
    case MENU_STATE_SUMMARY:  _Draw_MenuSummary(); break;
    default:                  _Draw_Monitor();  break;
    }
    OLED_Refresh(); /* 将显存推送到屏幕，必须调用否则不显示 */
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
    char buf[32];

    OLED_ShowString(0, 0, "Gateway v1.0");

    /* 诊断状态行 */
    snprintf(buf, sizeof(buf), "TH:%s L:%s RS485:%s",
            _disp_sensor.diag_sht30  ? "OK" : "FAIL",
            _disp_sensor.diag_light  ? "OK" : "FAIL",
            _disp_sensor.diag_rs485  ? "OK" : "FAIL");
    OLED_ShowString(0, 2, buf);

    /* 光照度行 */
    if (_disp_sensor.diag_light)
    {
        uint32_t lux_int  = _disp_sensor.light_raw / 1000U;
        uint32_t lux_frac = (_disp_sensor.light_raw % 1000U) / 100U;
        snprintf(buf, sizeof(buf), "L:%lu.%01ulux", lux_int, (unsigned int)lux_frac);
        OLED_ShowString(0, 3, buf);
    }
    else
    {
        OLED_ShowString(0, 3, "L: FAIL");
    }

    /* 温湿度行 */
    if (_disp_sensor.sensor_ok == SENSOR_OK)
    {
        OLED_ShowString(0, 4, "T: ");
        OLED_ShowNum(16, 4, _disp_sensor.temp_raw / 10, 3);
        OLED_ShowChar(40, 4, '.');
        OLED_ShowChar(46, 4, '0' + (_disp_sensor.temp_raw % 10));
        OLED_ShowString(52, 4, "C");

        OLED_ShowString(0, 5, "H: ");
        OLED_ShowNum(16, 5, _disp_sensor.humid_raw / 10, 3);
        OLED_ShowChar(40, 5, '.');
        OLED_ShowChar(46, 5, '0' + (_disp_sensor.humid_raw % 10));
        OLED_ShowString(52, 5, "%");
    }
    else if (_disp_sensor.sensor_ok == SENSOR_INVALID)
    {
        OLED_ShowString(0, 4, "TH: INVALID!");
    }
    else
    {
        OLED_ShowString(0, 4, "TH Sensor: FAIL");
    }

    /* 报警状态行 */
    snprintf(buf, sizeof(buf), "Status:%s", _disp_alarm.active ? "ALARM!" : "NORMAL");
    OLED_ShowString(0, 6, buf);

    OLED_ShowString(0, 7, "Press: menu");
}

/**
 * @brief  检测项列表画面 — 旋转滚动, 选中项前加 ">"
 */
static void _Draw_MenuList(void)
{
    char buf[32];

    OLED_ShowString(0, 0, ">> Select Item");

    /* 最多3行, 以当前选中项为中心滚动 */
    for (uint8_t i = 0; i < 3; i++)
    {
        uint8_t idx = (uint8_t)(_disp_menu.scroll + i);
        if (idx >= MENU_ITEM_COUNT) break;

        uint8_t row = (uint8_t)(2 + i);
        if (idx == _disp_menu.item)
            snprintf(buf, sizeof(buf), "> %s", _get_item_name(idx));
        else
            snprintf(buf, sizeof(buf), "  %s", _get_item_name(idx));
        OLED_ShowString(0, row, buf);
    }

    OLED_ShowString(0, 7, "Rotate:scroll");
}

/**
 * @brief  子项选择画面 — 大阈值/小阈值/回差
 */
static void _Draw_MenuSub(void)
{
    char buf[32];

    snprintf(buf, sizeof(buf), "[%s] SubItem", _get_item_name(_disp_menu.item));
    OLED_ShowString(0, 0, buf);

    uint8_t cnt = _sub_count[_disp_menu.item];

    for (uint8_t i = 0; i < cnt; i++)
    {
        uint8_t row = (uint8_t)(2 + i);
        if (i == _disp_menu.sub)
            snprintf(buf, sizeof(buf), "> %s %d %s",
                    _get_sub_name(i),
                    _get_sub_value(_disp_menu.item, i),
                    _get_sub_unit(_disp_menu.item, i));
        else
            snprintf(buf, sizeof(buf), "  %s %d %s",
                    _get_sub_name(i),
                    _get_sub_value(_disp_menu.item, i),
                    _get_sub_unit(_disp_menu.item, i));
        OLED_ShowString(0, row, buf);
    }

    OLED_ShowString(0, 7, "Press:select");
}

/**
 * @brief  阈值修改画面 — 大字显示当前值
 */
static void _Draw_MenuEdit(void)
{
    char buf[32];

    snprintf(buf, sizeof(buf), "[%s] %s",
            _get_item_name(_disp_menu.item),
            _get_sub_name(_disp_menu.sub));
    OLED_ShowString(0, 0, buf);

    snprintf(buf, sizeof(buf), "%d %s",
            _get_sub_value(_disp_menu.item, _disp_menu.sub),
            _get_sub_unit(_disp_menu.item, _disp_menu.sub));
    OLED_ShowString(0, 3, buf);

    OLED_ShowString(0, 6, "Rotate:adjust");
    OLED_ShowString(0, 7, "Press:confirm");
}

/**
 * @brief  阈值摘要画面 — 展示最终阈值, 5秒自动退出
 */
static void _Draw_MenuSummary(void)
{
    char buf[32];

    /* 检测项名称 */
    snprintf(buf, sizeof(buf), "[%s]", _get_item_full_name(_disp_menu.item));
    OLED_ShowString(0, 0, buf);

    /* 高阈值 */
    snprintf(buf, sizeof(buf), "High: %d %s",
            _get_sub_value(_disp_menu.item, MENU_SUB_HIGH),
            _get_sub_unit(_disp_menu.item, MENU_SUB_HIGH));
    OLED_ShowString(0, 2, buf);

    /* 低阈值 */
    snprintf(buf, sizeof(buf), "Low:  %d %s",
            _get_sub_value(_disp_menu.item, MENU_SUB_LOW),
            _get_sub_unit(_disp_menu.item, MENU_SUB_LOW));
    OLED_ShowString(0, 3, buf);

    /* 回差 (仅温湿度/光照有) */
    if (_sub_count[_disp_menu.item] >= 3)
    {
        snprintf(buf, sizeof(buf), "Hyst: %d %s",
                _get_sub_value(_disp_menu.item, MENU_SUB_HYSTERESIS),
                _get_sub_unit(_disp_menu.item, MENU_SUB_HYSTERESIS));
        OLED_ShowString(0, 5, buf);
    }

    OLED_ShowString(0, 7, "Back in 5s...");
}
