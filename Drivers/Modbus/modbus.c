/*
 * modbus.c
 *
 * Modbus RTU 主站驱动
 *
 * ===== CRC 说明 =====
 * CRC16_Modbus(data, len, 0) — 查表法 (速度快, 推荐)
 * CRC16_Modbus(data, len, 1) — 按位计算法 (省空间)
 *
 * ===== 收发流程 =====
 * 1. RS485_TX() → 切换到发送模式
 * 2. HAL_UART_Transmit() 发送问询帧
 * 3. 短暂延时等待发完
 * 4. RS485_RX() → 切换到接收模式
 * 5. 轮询 RXNE 标志位逐字节读取响应
 * 6. 双重超时: 帧间隔 50ms, 绝对超时 800ms
 * 7. CRC 校验 + 帧格式校验
 */

#include "modbus.h"
#include <string.h>
/* huart2 在 usart.c 中定义, 通过 usart.h 引用 */
#include "usart.h"
#include "cmsis_os.h" /* 引入 RTOS 延时，避免轮询时独占 CPU */

/* ============================================================
 * CRC16 查表法 - 高字节表
 * ============================================================ */
static const uint8_t auchCRCHi[] = {
    0x00, 0xC1, 0x81, 0x40, 0x01, 0xC0, 0x80, 0x41, 0x01, 0xC0,
    0x80, 0x41, 0x00, 0xC1, 0x81, 0x40, 0x01, 0xC0, 0x80, 0x41,
    0x00, 0xC1, 0x81, 0x40, 0x00, 0xC1, 0x81, 0x40, 0x01, 0xC0,
    0x80, 0x41, 0x01, 0xC0, 0x80, 0x41, 0x00, 0xC1, 0x81, 0x40,
    0x00, 0xC1, 0x81, 0x40, 0x01, 0xC0, 0x80, 0x41, 0x00, 0xC1,
    0x81, 0x40, 0x01, 0xC0, 0x80, 0x41, 0x01, 0xC0, 0x80, 0x41,
    0x00, 0xC1, 0x81, 0x40, 0x01, 0xC0, 0x80, 0x41, 0x00, 0xC1,
    0x81, 0x40, 0x00, 0xC1, 0x81, 0x40, 0x01, 0xC0, 0x80, 0x41,
    0x00, 0xC1, 0x81, 0x40, 0x01, 0xC0, 0x80, 0x41, 0x01, 0xC0,
    0x80, 0x41, 0x00, 0xC1, 0x81, 0x40, 0x00, 0xC1, 0x81, 0x40,
    0x01, 0xC0, 0x80, 0x41, 0x01, 0xC0, 0x80, 0x41, 0x00, 0xC1,
    0x81, 0x40, 0x01, 0xC0, 0x80, 0x41, 0x00, 0xC1, 0x81, 0x40,
    0x00, 0xC1, 0x81, 0x40, 0x01, 0xC0, 0x80, 0x41, 0x01, 0xC0,
    0x80, 0x41, 0x00, 0xC1, 0x81, 0x40, 0x00, 0xC1, 0x81, 0x40,
    0x01, 0xC0, 0x80, 0x41, 0x00, 0xC1, 0x81, 0x40, 0x01, 0xC0,
    0x80, 0x41, 0x01, 0xC0, 0x80, 0x41, 0x00, 0xC1, 0x81, 0x40,
    0x00, 0xC1, 0x81, 0x40, 0x01, 0xC0, 0x80, 0x41, 0x01, 0xC0,
    0x80, 0x41, 0x00, 0xC1, 0x81, 0x40, 0x01, 0xC0, 0x80, 0x41,
    0x00, 0xC1, 0x81, 0x40, 0x00, 0xC1, 0x81, 0x40, 0x01, 0xC0,
    0x80, 0x41, 0x00, 0xC1, 0x81, 0x40, 0x01, 0xC0, 0x80, 0x41,
    0x01, 0xC0, 0x80, 0x41, 0x00, 0xC1, 0x81, 0x40, 0x01, 0xC0,
    0x80, 0x41, 0x00, 0xC1, 0x81, 0x40, 0x00, 0xC1, 0x81, 0x40,
    0x01, 0xC0, 0x80, 0x41, 0x01, 0xC0, 0x80, 0x41, 0x00, 0xC1,
    0x81, 0x40, 0x00, 0xC1, 0x81, 0x40, 0x01, 0xC0, 0x80, 0x41,
    0x00, 0xC1, 0x81, 0x40, 0x01, 0xC0, 0x80, 0x41, 0x01, 0xC0,
    0x80, 0x41, 0x00, 0xC1, 0x81, 0x40
};

/* ============================================================
 * CRC16 查表法 - 低字节表
 * ============================================================ */
static const uint8_t auchCRCLo[] = {
    0x00, 0xC0, 0xC1, 0x01, 0xC3, 0x03, 0x02, 0xC2, 0xC6, 0x06,
    0x07, 0xC7, 0x05, 0xC5, 0xC4, 0x04, 0xCC, 0x0C, 0x0D, 0xCD,
    0x0F, 0xCF, 0xCE, 0x0E, 0x0A, 0xCA, 0xCB, 0x0B, 0xC9, 0x09,
    0x08, 0xC8, 0xD8, 0x18, 0x19, 0xD9, 0x1B, 0xDB, 0xDA, 0x1A,
    0x1E, 0xDE, 0xDF, 0x1F, 0xDD, 0x1D, 0x1C, 0xDC, 0x14, 0xD4,
    0xD5, 0x15, 0xD7, 0x17, 0x16, 0xD6, 0xD2, 0x12, 0x13, 0xD3,
    0x11, 0xD1, 0xD0, 0x10, 0xF0, 0x30, 0x31, 0xF1, 0x33, 0xF3,
    0xF2, 0x32, 0x36, 0xF6, 0xF7, 0x37, 0xF5, 0x35, 0x34, 0xF4,
    0x3C, 0xFC, 0xFD, 0x3D, 0xFF, 0x3F, 0x3E, 0xFE, 0xFA, 0x3A,
    0x3B, 0xFB, 0x39, 0xF9, 0xF8, 0x38, 0x28, 0xE8, 0xE9, 0x29,
    0xEB, 0x2B, 0x2A, 0xEA, 0xEE, 0x2E, 0x2F, 0xEF, 0x2D, 0xED,
    0xEC, 0x2C, 0xE4, 0x24, 0x25, 0xE5, 0x27, 0xE7, 0xE6, 0x26,
    0x22, 0xE2, 0xE3, 0x23, 0xE1, 0x21, 0x20, 0xE0, 0xA0, 0x60,
    0x61, 0xA1, 0x63, 0xA3, 0xA2, 0x62, 0x66, 0xA6, 0xA7, 0x67,
    0xA5, 0x65, 0x64, 0xA4, 0x6C, 0xAC, 0xAD, 0x6D, 0xAF, 0x6F,
    0x6E, 0xAE, 0xAA, 0x6A, 0x6B, 0xAB, 0x69, 0xA9, 0xA8, 0x68,
    0x78, 0xB8, 0xB9, 0x79, 0xBB, 0x7B, 0x7A, 0xBA, 0xBE, 0x7E,
    0x7F, 0xBF, 0x7D, 0xBD, 0xBC, 0x7C, 0xB4, 0x74, 0x75, 0xB5,
    0x77, 0xB7, 0xB6, 0x76, 0x72, 0xB2, 0xB3, 0x73, 0xB1, 0x71,
    0x70, 0xB0, 0x50, 0x90, 0x91, 0x51, 0x93, 0x53, 0x52, 0x92,
    0x96, 0x56, 0x57, 0x97, 0x55, 0x95, 0x94, 0x54, 0x9C, 0x5C,
    0x5D, 0x9D, 0x5F, 0x9F, 0x9E, 0x5E, 0x5A, 0x9A, 0x9B, 0x5A,
    0x99, 0x59, 0x58, 0x98, 0x88, 0x48, 0x49, 0x89, 0x4B, 0x8B,
    0x8A, 0x4A, 0x4E, 0x8E, 0x8F, 0x4F, 0x8D, 0x4D, 0x4C, 0x8C,
    0x44, 0x84, 0x85, 0x45, 0x87, 0x47, 0x46, 0x86, 0x82, 0x42,
    0x43, 0x83, 0x41, 0x81, 0x80, 0x40
};

/* ============================================================
 * CRC16_Modbus — Modbus CRC16 校验
 *
 * data:   待校验数据指针
 * len:    数据长度 (字节)
 * method: 0=查表法, 1=按位循环法
 *
 * return: 计算出的 CRC16 值
 * ============================================================ */
uint16_t CRC16_Modbus(uint8_t *data, uint8_t len, uint8_t method)
{
    if (method == 1)
    {
        /* ---- 按位循环法 ---- */
        uint16_t crc = 0xFFFF;
        while (len--)
        {
            crc ^= *data++;
            for (int i = 0; i < 8; i++)
            {
                if (crc & 1)
                    crc = (crc >> 1) ^ 0xA001;
                else
                    crc >>= 1;
            }
        }
        return crc;
    }
    else
    {
        /* ---- 查表法 ---- */
        uint8_t CRCL = 0xFF;
        uint8_t CRCH = 0xFF;
        uint8_t index = 0;
        while (len--)
        {
            index = CRCL ^ *data++;
            CRCL = CRCH ^ auchCRCHi[index];
            CRCH = auchCRCLo[index];
        }
        return (CRCH << 8) | CRCL;
    }
}

/* ============================================================
 * Modbus_Transceive — 发送问询帧并接收响应
 *
 * tx_buf:  发送缓冲区
 * tx_len:  发送字节数
 * rx_buf:  接收缓冲区
 * rx_max:  接收缓冲区大小
 *
 * return:  实际接收字节数, 超时返回 0
 * ============================================================ */
uint8_t Modbus_Transceive(uint8_t *tx_buf, uint8_t tx_len,
                          uint8_t *rx_buf, uint8_t rx_max)
{
    uint8_t count = 0;
    uint32_t start_time, last_byte_time;

    /* 清空接收缓冲区 */
    memset(rx_buf, 0, rx_max);

    /* 清除 USART2 可能的 ORE/残留 RXNE 标志 */
    {
        volatile uint32_t _tmp;
        _tmp = huart2.Instance->SR;
        _tmp = huart2.Instance->DR;
        (void)_tmp;
    }

    /* ---- 切换为发送模式 → 发送问询帧 ---- */
    RS485_TX();
    HAL_UART_Transmit(&huart2, tx_buf, tx_len, 1000);
    HAL_Delay(1);            /* 等发送完成 */
    RS485_RX();             /* 切换为接收模式 */

    /* ---- 轮询接收 ---- */
    start_time = HAL_GetTick();
    last_byte_time = start_time;

    while (1)
    {
        if (__HAL_UART_GET_FLAG(&huart2, UART_FLAG_RXNE))
        {
            uint8_t ch = (uint8_t)(huart2.Instance->DR & 0xFF);
            if (count < rx_max)
            {
                rx_buf[count++] = ch;
                last_byte_time = HAL_GetTick();
            }
        }

        /* 帧间隔超时: t3.5 无新字节 → 帧结束 (标准 Modbus RTU) */
        if (count > 0 && (HAL_GetTick() - last_byte_time) > MODBUS_T35_MS)
            break;

        /* 绝对超时: 800ms → 放弃 */
        if ((HAL_GetTick() - start_time) > 800)
            break;

        osDelay(1); /* 【规范】让出 CPU，避免轮询独占导致其他任务饿死 */
    }

    return count;
}

/* ============================================================
 * Modbus_ValidateResp — 响应帧公共校验
 *
 * 校验流程: 长度 → CRC → 从机地址 → 功能码 → 数据字节数
 *
 * rx_buf:    接收缓冲区
 * len:       实际接收字节数
 * expected:  期望帧长度
 * slave_addr:期望从机地址
 * data_len:  期望数据字节数 (功能码后的 byte count)
 *
 * return: 1=校验通过, 0=失败
 * ============================================================ */
static int _Modbus_ValidateResp(const uint8_t *rx_buf, uint8_t len,
                                uint8_t expected, uint8_t slave_addr,
                                uint8_t data_len)
{
    /* ---- 长度校验 ---- */
    if (len != expected)
        return 0;

    /* ---- CRC 校验 (最后 2 字节是 CRC) ---- */
    uint16_t crc_recalc = CRC16_Modbus((uint8_t *)rx_buf, len - 2, 1);
    if (rx_buf[len - 2] != (uint8_t)(crc_recalc & 0xFF) ||
        rx_buf[len - 1] != (uint8_t)((crc_recalc >> 8) & 0xFF))
    {
        return 0;
    }

    /* ---- 帧格式校验 ---- */
    if (rx_buf[0] != slave_addr ||   /* 从机地址 */
        rx_buf[1] != 0x03 ||         /* 功能码: 读保持寄存器 */
        rx_buf[2] != data_len)       /* 数据字节数 */
    {
        return 0;
    }

    return 1;
}

/* ============================================================
 * Modbus_Get_TempHumid — 读取温湿度
 *
 * 问询帧:
 *   [地址] [功能码] [起始寄存器高] [起始寄存器低] [数量高] [数量低] [CRC低] [CRC高]
 *    0x01    0x03      0x00         0x01         0x00     0x02     xx      xx
 *
 * 期望响应 (共 9 字节):
 *   [地址] [功能码] [数据长度] [温度高] [温度低] [湿度高] [湿度低] [CRC低] [CRC高]
 *    0x01    0x03     0x04       xx       xx       xx       xx       xx      xx
 *
 * temp_raw:   输出参数, 温度原始值 (实际温度 = *temp_raw / 10)
 * humid_raw:  输出参数, 湿度原始值 (实际湿度 = *humid_raw / 10)
 *
 * return: 1=成功, 0=失败
 * ============================================================ */
int Modbus_Get_TempHumid(uint16_t *temp_raw, uint16_t *humid_raw)
{
    uint8_t tx[8];
    uint8_t rx[20];
    uint16_t crc;

    /* ---- 构建问询帧 ---- */
    tx[0] = MODBUS_SLAVE_ADDR;
    tx[1] = 0x03;
    tx[2] = MODBUS_REG_START_H;
    tx[3] = MODBUS_REG_START_L;
    tx[4] = MODBUS_REG_COUNT_H;
    tx[5] = MODBUS_REG_COUNT_L;

    crc = CRC16_Modbus(tx, 6, 0);
    tx[6] = (uint8_t)(crc & 0xFF);
    tx[7] = (uint8_t)((crc >> 8) & 0xFF);

    /* ---- 收发 ---- */
    uint8_t len = Modbus_Transceive(tx, 8, rx, sizeof(rx));
    if (len == 0)
        return 0;

    /* ---- 公共校验 ---- */
    if (!_Modbus_ValidateResp(rx, len, MODBUS_RESP_LEN,
                              MODBUS_SLAVE_ADDR, 0x04))
        return 0;

    /* ---- 解析温湿度 ---- */
    /* 寄存器0x0000 → 湿度, 寄存器0x0001 → 温度 */
    *humid_raw = (uint16_t)((rx[3] << 8) | rx[4]);
    *temp_raw  = (uint16_t)((rx[5] << 8) | rx[6]);

    return 1;
}

/* ============================================================
 * Modbus_Get_Light — 读取 B-RS-L30 光照度
 *
 * 问询帧:
 *   [地址] [功能码] [起始寄存器高] [起始寄存器低] [数量高] [数量低] [CRC低] [CRC高]
 *    0x02    0x03      0x00         0x02         0x00     0x02     xx      xx
 *
 * 期望响应 (共 9 字节):
 *   [地址] [功能码] [数据长度] [高16位H] [高16位L] [低16位H] [低16位L] [CRC低] [CRC高]
 *    0x02    0x03     0x04       xx        xx         xx        xx        xx      xx
 *
 * lux_raw:  输出参数, 光照原始值 (实际照度 = *lux_raw / 1000.0)
 *
 * return: 1=成功, 0=失败
 * ============================================================ */
int Modbus_Get_Light(uint32_t *lux_raw)
{
    uint8_t tx[8];
    uint8_t rx[20];
    uint16_t crc;

    /* ---- 构建问询帧 ---- */
    tx[0] = MODBUS_LIGHT_ADDR;
    tx[1] = 0x03;
    tx[2] = MODBUS_LIGHT_REG_START_H;
    tx[3] = MODBUS_LIGHT_REG_START_L;
    tx[4] = MODBUS_LIGHT_REG_COUNT_H;
    tx[5] = MODBUS_LIGHT_REG_COUNT_L;

    crc = CRC16_Modbus(tx, 6, 0);
    tx[6] = (uint8_t)(crc & 0xFF);
    tx[7] = (uint8_t)((crc >> 8) & 0xFF);

    /* ---- 收发 ---- */
    uint8_t len = Modbus_Transceive(tx, 8, rx, sizeof(rx));
    if (len == 0)
        return 0;

    /* ---- 公共校验 ---- */
    if (!_Modbus_ValidateResp(rx, len, MODBUS_LIGHT_RESP_LEN,
                              MODBUS_LIGHT_ADDR, 0x04))
        return 0;

    /* ---- 解析 32 位光照值 ---- */
    /* 寄存器0x0002 → 高16位, 寄存器0x0003 → 低16位 */
    uint16_t reg_high = (uint16_t)((rx[3] << 8) | rx[4]);
    uint16_t reg_low  = (uint16_t)((rx[5] << 8) | rx[6]);
    *lux_raw = ((uint32_t)reg_high << 16) | (uint32_t)reg_low;

    return 1;
}
