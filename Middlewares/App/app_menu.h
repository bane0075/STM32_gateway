/*
 * app_menu.h
 *
 * 菜单应用层 — 三级菜单状态机 + 编码器交互
 *
 * 通信机制: 队列(MenuStateQueue) + 信号量(MenuStateSem)
 *   EncoderTask → [队列+信号量] → DisplayTask
 *
 * 菜单层级:
 *   Level 0: 监控模式 (正常显示)
 *   Level 1: 检测项列表 (旋转滚动, 按键选中)
 *   Level 2: 阈值子项列表 (大阈值/小阈值, 按键选中)
 *   Level 3: 阈值修改 (旋转调值, 按键确认)
 *   Level 4: 阈值摘要 (自动5秒后回监控模式)
 *
 * 提供:
 *   MenuState_t       — 菜单状态结构体 (8 字节)
 *   Menu_Init()       — 初始化
 *   MenuTask_Run()    — 编码器任务主循环 (在 freertos.c 中调用)
 */

#ifndef __APP_MENU_H
#define __APP_MENU_H

#include <stdint.h>

/* ---- 菜单层级定义 ---- */

/* 菜单状态 (Level 0~4) */
#define MENU_STATE_MONITOR   0  /* 监控模式 */
#define MENU_STATE_LIST      1  /* 检测项列表 */
#define MENU_STATE_SUB       2  /* 大/小阈值子项选择 */
#define MENU_STATE_EDIT      3  /* 阈值修改 */
#define MENU_STATE_SUMMARY   4  /* 阈值摘要(5秒后回监控) */

/* 检测项索引 (menu_item) */
#define MENU_ITEM_TEMP       0  /* 温度 */
#define MENU_ITEM_HUMID      1  /* 湿度 */
#define MENU_ITEM_LIGHT      2  /* 光照度 */
#define MENU_ITEM_ALARM      3  /* 报警延时 */
#define MENU_ITEM_BUZZER     4  /* 蜂鸣时长 */
#define MENU_ITEM_COUNT      5  /* 检测项总数 */

/* 阈值子项索引 (menu_sub) */
#define MENU_SUB_HIGH        0  /* 大阈值(高阈值) */
#define MENU_SUB_LOW         1  /* 小阈值(低阈值) */
#define MENU_SUB_HYSTERESIS   2  /* 回差(仅温湿度有) */
#define MENU_SUB_COUNT_MAX    3  /* 子项最大数 */

/* ---- 全局变量 (app_menu.c 定义, DisplayTask 读) ---- */

extern volatile uint8_t menu_state;   /* 当前菜单层级 (0~4) */
extern volatile uint8_t menu_item;    /* 当前检测项 (0~3) */
extern volatile uint8_t menu_sub;     /* 当前子项 (0~2) */
extern volatile int16_t menu_scroll;  /* 列表滚动偏移(显示用) */

/* ---- 函数 ---- */
void Menu_Init(void);
void MenuTask_Run(void);

/* ============================================================
 * 队列和信号量定义（用于任务间通信）
 * ============================================================ */
#include "cmsis_os.h"

// 菜单状态结构（8 字节，与 CubeMX 配置的 Item Size 匹配）
typedef struct {
    uint8_t state;    // MENU_STATE_MONITOR 等
    uint8_t item;     // MENU_ITEM_TEMP 等
    uint8_t sub;      // MENU_SUB_HIGH 等
    uint8_t reserved; // 对齐填充（1 字节）
    int16_t scroll;   // 列表滚动偏移（2 字节）
} MenuState_t;

// 外部引用（CubeMX 在 freertos.c 中已定义）
extern osMessageQId MenuStateQueueHandle;
extern osSemaphoreId MenuStateSemHandle;

#endif
