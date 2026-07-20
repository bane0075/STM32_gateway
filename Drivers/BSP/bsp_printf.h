/**
  ******************************************************************************
  * @file    bsp_printf.h
  * @brief   模块化串口打印驱动头文件
  *
  * 功能:
  *   1. printf/sprintf 统一封装
  *   2. RTOS 互斥锁保护（多任务并发打印）
  *   3. 裸机/FreeRTOS 双模式兼容
  *   4. 调试级别过滤
  *
  * 使用示例:
  *   Printf_Init();                          // 初始化
  *   Printf_Info("Temp=%d\n", temp);         // INFO级别
  *   Printf_Error("Sensor fail!\n");         // ERROR级别
  ******************************************************************************
  */

#ifndef __BSP_PRINTF_H
#define __BSP_PRINTF_H

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================
 * 调试级别定义
 * ============================================================ */
typedef enum {
    PRINTF_LEVEL_NONE = 0,    /* 关闭所有打印 */
    PRINTF_LEVEL_ERROR,       /* 仅错误 */
    PRINTF_LEVEL_WARN,        /* 警告 + 错误 */
    PRINTF_LEVEL_INFO,        /* 信息 + 警告 + 错误 */
    PRINTF_LEVEL_DEBUG        /* 全部（默认） */
} Printf_Level_t;

/* ============================================================
 * 公共接口
 * ============================================================ */

/**
 * @brief  初始化打印模块（必须在串口初始化后调用）
 * @note   裸机模式: 直接配置 fputc
 *         FreeRTOS: 创建互斥锁
 */
void Printf_Init(void);

/**
 * @brief  设置全局调试级别
 * @param  level: 打印级别
 */
void Printf_SetLevel(Printf_Level_t level);

/**
 * @brief  获取当前调试级别
 * @return 当前级别
 */
Printf_Level_t Printf_GetLevel(void);

/**
 * @brief  通用打印（带级别过滤）
 * @param  level: 打印级别
 * @param  fmt:   格式化字符串
 * @param  ...:   可变参数
 */
void Printf_Output(Printf_Level_t level, const char *fmt, ...);

/* ============================================================
 * 便捷宏（类似 printf 用法）
 * ============================================================ */
#define Printf_Debug(fmt, ...)  Printf_Output(PRINTF_LEVEL_DEBUG,  fmt, ##__VA_ARGS__)
#define Printf_Info(fmt, ...)   Printf_Output(PRINTF_LEVEL_INFO,   fmt, ##__VA_ARGS__)
#define Printf_Warn(fmt, ...)   Printf_Output(PRINTF_LEVEL_WARN,   fmt, ##__VA_ARGS__)
#define Printf_Error(fmt, ...)  Printf_Output(PRINTF_LEVEL_ERROR,  fmt, ##__VA_ARGS__)

/**
 * @brief  sprintf 兼容封装（线程安全）
 * @param  buf:   输出缓冲区
 * @param  fmt:   格式化字符串
 * @param  ...:   可变参数
 * @return 写入字节数
 */
int Printf_Sprintf(char *buf, const char *fmt, ...);

#ifdef __cplusplus
}
#endif

#endif /* __BSP_PRINTF_H */
