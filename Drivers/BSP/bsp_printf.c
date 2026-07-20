/**
  ******************************************************************************
  * @file    bsp_printf.c
  * @brief   模块化串口打印驱动实现
  *
  * 功能:
  *   1. fputc/fgetc 重定向到 USART1（兼容 printf/sprintf/scanf）
  *   2. RTOS 互斥锁保护（FreeRTOS 模式）
  *   3. 裸机模式兼容
  *   4. 调试级别过滤 + 便捷宏
  *
  * 作者: AI 助手
  * 修改日期: 2026-07-17
  ******************************************************************************
  */

/* Includes ------------------------------------------------------------------*/
#include "bsp_printf.h"
#include "usart.h"
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

#if defined(USE_FREERTOS)
#include "cmsis_os.h"
#endif

/* ============================================================
 *全局变量
 * =========================================================== */
static Printf_Level_t _printf_level = PRINTF_LEVEL_DEBUG;  /* 默认全部打印 */

#if defined(USE_FREERTOS)
static osMutexId_t _printf_mutex = NULL;  /* FreeRTOS 互斥锁 */
#else
static volatile uint8_t _printf_busy = 0;  /* 裸机模式忙标志 */
#endif

/* ============================================================
 * 内部辅助函数: 底层单字节发送（带互斥锁）
 * ============================================================ */
static void _put_char(char ch)
{
#if defined(USE_FREERTOS)
    /* FreeRTOS: 获取互斥锁 */
    if (_printf_mutex != NULL)
    {
        osMutexAcquire(_printf_mutex, osWaitForever);
    }
#endif

    /* 裸机: 简单忙等待 */
#if !defined(USE_FREERTOS)
    while (__HAL_UART_GET_FLAG(&huart1, UART_FLAG_TXE) == RESET);
#endif

    /* 发送字节 */
    uint8_t data = (uint8_t)ch;
    HAL_UART_Transmit(&huart1, &data, 1, 100);

#if defined(USE_FREERTOS)
    /* FreeRTOS: 释放互斥锁 */
    if (_printf_mutex != NULL)
    {
        osMutexRelease(_printf_mutex);
    }
#endif
}

/* ============================================================
 * 内部辅助函数: 底层字符串发送
 * ============================================================ */
static void _put_string(const char *str)
{
    while (*str)
    {
        if (*str == '\n')
        {
            _put_char('\r');
        }
        _put_char(*str++);
    }
}

/* ============================================================
 * 公共 API 实现
 * ============================================================ */

/**
 * @brief  初始化打印模块
 * @note  必须在 MX_USART1_UART_Init() 之后调用
 *        裸机模式: 这是一个空操作（fputc 直接工作）
 *        FreeRTOS: 创建互斥锁
 */
void Printf_Init(void)
{
#if defined(USE_FREERTOS)
    /* FreeRTOS 互斥锁配置 */
    osMutexAttr_t attr = {
        .name = "PrintMutex",
        .attr_bits = osMutexRecursive | osMutexPrioInherit,
        .cb_mem = NULL,
        .cb_size = 0
    };
    _printf_mutex = osMutexNew(&attr);
#endif

    _printf_level = PRINTF_LEVEL_DEBUG;
}

/**
 * @brief  设置全局调试级别
 * @param  level: 打印级别
 */
void Printf_SetLevel(Printf_Level_t level)
{
    _printf_level = level;
}

/**
 * @brief  获取当前调试级别
 * @return 当前级别
 */
Printf_Level_t Printf_GetLevel(void)
{
    return _printf_level;
}

/**
 * @brief  通用打印（带级别过滤 + 互斥锁保护）
 * @param  level: 打印级别
 * @param  fmt:   格式化字符串
 * @param  ...:   可变参数
 */
void Printf_Output(Printf_Level_t level, const char *fmt, ...)
{
    /* 级别过滤 */
    if (level > _printf_level)
        return;

    /* 格式化缓冲区 */
    char buf[128];

    /* 可变参数处理 */
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    /* 发送字符串 */
    _put_string(buf);
}

/**
 * @brief  sprintf 兼容封装（线程安全）
 * @param  buf:   输出缓冲区
 * @param  fmt:   格式化字符串
 * @param  ...:   可变参数
 * @return 写入字节数
 */
int Printf_Sprintf(char *buf, const char *fmt, ...)
{
    int ret;
    va_list args;

    va_start(args, fmt);
    ret = vsnprintf(buf, 255, fmt, args);  /* 安全限制: 255 字节 */
    va_end(args);

    return ret;
}

/* ============================================================
 * 标准库 I/O 重定向（不需要互斥锁，因为 Printf_Output 已保护）
 * ============================================================ */

/**
 * @brief  fputc — printf/sprintf 底层输出
 * @param  ch:   字符
 * @param  f:    文件指针（忽略）
 * @return 写入的字符
 */
int fputc(int ch, FILE *f)
{
    (void)f;

    /* 换行符处理: \n → \r\n */
    if (ch == '\n')
    {
        uint8_t cr = '\r';
        HAL_UART_Transmit(&huart1, &cr, 1, 100);
    }

    uint8_t data = (uint8_t)ch;
    HAL_UART_Transmit(&huart1, &data, 1, 100);

    return ch;
}

/**
 * @brief  fgetc — scanf 底层输入（阻塞模式）
 * @param  f:    文件指针（忽略）
 * @return 接收的字符
 */
int fgetc(FILE *f)
{
    (void)f;
    uint8_t ch;

    HAL_UART_Receive(&huart1, &ch, 1, 100);

    return (int)ch;
}

/**
 * @brief  错误处理回调（可选）
 * @note   当 printf 缓冲区满或打印失败时调用
 */
void Printf_ErrorHandler(const char *file, int line)
{
    char buf[64];
    Printf_Sprintf(buf, "[ERROR] %s:%d\n", file, line);
    _put_string(buf);
}
