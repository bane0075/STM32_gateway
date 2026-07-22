# 第三课：Modbus RTU 协议栈 — 从 RS485 到 CRC16

> 项目：my_gateway
> 目标：拆解 modbus.c，搞透 RS485 半双工 + 帧收发 + CRC16 校验
> 核心文件：Drivers/Modbus/modbus.c (335 行)

---

## 0. Modbus RTU 全局视角

> **CubeMX 部分**：USART2 配置（9600-8-N-1）、PB1(RS485_DIR) 的模式（GPIO_Output）
> **你手写的部分**：整个 modbus.c（协议栈收发、CRC、校验）

Modbus 是主从协议：STM32 是主站，传感器是从站。
主站问，从站答，不问不说。本项目挂了两个从站：

```
STM32 (主站)  ───RS485总线───┬─── SHT30 (从站0x01, 温湿度)
                             └─── R-RS-L30 (从站0x02, 光照度)
```

应用层只调两个函数：

```c
Modbus_Get_TempHumid(&temp, &humid);  // 读从站0x01的温湿度
Modbus_Get_Light(&lux);               // 读从站0x02的光照度
```

每个函数内部走 4 步：

```
构建问询帧 → Modbus_Transceive 收发 → _Modbus_ValidateResp 校验 → 解析数据
```

> **注意**：当前 Modbus 通信仍在 SensorTask 中同步调用，后续可考虑将 Modbus 收发放到独立任务或 DMA 方式，进一步降低阻塞时间。

---

## 1. 问询帧长什么样？

### 1.1 读温湿度 (Modbus_Get_TempHumid)

以读温湿度为例，看问询帧构建：

```c
tx[0] = MODBUS_SLAVE_ADDR;     // 0x01 = 从站地址
tx[1] = 0x03;                  // 功能码: 读保持寄存器
tx[2] = MODBUS_REG_START_H;    // 起始寄存器高字节 = 0x00
tx[3] = MODBUS_REG_START_L;    // 起始寄存器低字节 = 0x00
tx[4] = MODBUS_REG_COUNT_H;    // 寄存器数量高字节 = 0x00
tx[5] = MODBUS_REG_COUNT_L;    // 寄存器数量低字节 = 0x02
crc = CRC16_Modbus(tx, 6, 0);  // 算前6字节的CRC
tx[6] = (uint8_t)(crc & 0xFF); // CRC低字节
tx[7] = (uint8_t)(crc >> 8);   // CRC高字节
```

一帧 8 字节，明文：

```
┌──────┬──────┬─────────┬─────────┬─────────┬─────────┬───────┬───────┐
│ 0x01 │ 0x03 │  0x00   │  0x00   │  0x00   │  0x02   │CRC_lo │CRC_hi │
│从站址│读寄存│起始高   │起始低   │数量高   │数量低   │       │       │
└──────┴──────┴─────────┴─────────┴─────────┴─────────┴───────┴───────┘
```

含义：**问从站0x01：从寄存器0x0000开始读2个寄存器给我**

从站回答 9 字节：

```
┌──────┬──────┬──────┬──────┬──────┬──────┬──────┬───────┬───────┐
│ 0x01 │ 0x03 │ 0x04 │ humH │ humL │tempH │tempL │CRC_lo │CRC_hi │
│从站  │读寄存│字节数│湿度高│湿度低│温度高│温度低│       │       │
└──────┴──────┴──────┴──────┴──────┴──────┴──────┴───────┴───────┘
```

注意 SHT30 的寄存器顺序：**先湿度，后温度**。这是从站固件决定的。

### 1.2 读光照度 (Modbus_Get_Light)

```c
// 宏定义 (在 modbus.h 中)
#define MODBUS_LIGHT_ADDR           0x02
#define MODBUS_LIGHT_REG_START_H    0x00
#define MODBUS_LIGHT_REG_START_L    0x02    // 起始寄存器 0x0002
#define MODBUS_LIGHT_REG_COUNT_H    0x00
#define MODBUS_LIGHT_REG_COUNT_L    0x02    // 读 2 个寄存器 (拼成 32 位值)

// 构建问询帧
tx[0] = MODBUS_LIGHT_ADDR;          // 0x02 = 光照传感器地址
tx[1] = 0x03;                       // 功能码: 读保持寄存器
tx[2] = MODBUS_LIGHT_REG_START_H;   // 起始寄存器高字节: 0x00
tx[3] = MODBUS_LIGHT_REG_START_L;   // 起始寄存器低字节: 0x02
tx[4] = MODBUS_LIGHT_REG_COUNT_H;   // 寄存器数量高字节: 0x00
tx[5] = MODBUS_LIGHT_REG_COUNT_L;   // 寄存器数量低字节: 0x02
crc = CRC16_Modbus(tx, 6, 0);
tx[6] = (uint8_t)(crc & 0xFF);
tx[7] = (uint8_t)(crc >> 8);
```

从站回答 9 字节：

```
┌──────┬──────┬──────┬──────┬──────┬──────┬──────┬───────┬───────┐
│ 0x02 │ 0x03 │ 0x04 │ hiH  │ hiL  │ loH  │ loL  │CRC_lo │CRC_hi │
│从站  │读寄存│字节数│高16位│高16位│低16位│低16位│       │       │
└──────┴──────┴──────┴──────┴──────┴──────┴──────┴───────┴───────┘
```

**解析方式**：两个 16 位寄存器拼成一个 32 位值
```c
uint16_t reg_high = (rx[3] << 8) | rx[4];   // 高16位
uint16_t reg_low  = (rx[5] << 8) | rx[6];   // 低16位
*lux_raw = ((uint32_t)reg_high << 16) | reg_low;   // 实际照度 = *lux_raw / 1000.0
```

光照度原始值单位：**mlux（毫勒克斯）**，即 `sensor_light_raw / 1000 = 实际照度(lux)`。

---

## 2. RS485 半双工切换 — 收发方向控制

RS485 是半双工线，同一根总线不能同时收发。
用 PB1 引脚控制 SP3485 芯片方向：

```c
#define RS485_TX()  HAL_GPIO_WritePin(RS485_DIR_GPIO_Port, RS485_DIR_Pin, GPIO_PIN_SET)
#define RS485_RX()  HAL_GPIO_WritePin(RS485_DIR_GPIO_Port, RS485_DIR_Pin, GPIO_PIN_RESET)
```

| PB1 | 状态 | 干啥 |
|:---:|------|------|
| H | 发送模式 | 数据从 STM32 → 总线 |
| L | 接收模式 | 数据从 总线 → STM32 |

看 Modbus_Transceive 里的切换顺序：

```c
RS485_TX();                              // ① 切到发
HAL_UART_Transmit(&huart2, tx_buf, tx_len, 1000);  // ② 发问询帧
HAL_Delay(1);                            // ③ 等发完！
RS485_RX();                              // ④ 切到收
```

**第 3 步 HAL_Delay(1) 是关键**：
HAL_UART_Transmit 返回时，UART 移位寄存器可能还没把最后一字节推出去。
立即切收会把最后字节截断 → 从站收不全帧 → 不回答。
1ms 足够 9600 波特率下传完一字节（约 1.04ms 传 10 位）。

---

## 3. 收发函数 Modbus_Transceive 拆解

这是协议栈核心：

```c
uint8_t Modbus_Transceive(uint8_t *tx_buf, uint8_t tx_len,
                          uint8_t *rx_buf, uint8_t rx_max)
{
    uint8_t count = 0;
    uint32_t start_time, last_byte_time;

    memset(rx_buf, 0, rx_max);              // 清接收缓冲

    // 清 USART2 残留标志（ORE/RXNE）
    volatile uint32_t _tmp = huart2.Instance->SR;
    _tmp = huart2.Instance->DR;
    (void)_tmp;

    RS485_TX();
    HAL_UART_Transmit(&huart2, tx_buf, tx_len, 1000);
    HAL_Delay(1);
    RS485_RX();

    start_time    = HAL_GetTick();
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

        if (count > 0 && (HAL_GetTick() - last_byte_time) > 50)
            break;   // 帧间隔超时: 50ms 无新字节 → 帧结束

        if ((HAL_GetTick() - start_time) > 800)
            break;   // 绝对超时: 800ms 没收到任何字节 → 放弃
    }

    return count;
}
```

### 3.1 清残留标志

```c
volatile uint32_t _tmp = huart2.Instance->SR;
_tmp = huart2.Instance->DR;
```

读 SR 再读 DR 是 STM32 清 ORE（Overrun Error）的标准操作。
上次通信可能遗留 ORE → 不清的话 RXNE 不会置位 → 永远收不到。

### 3.2 双重超时

| 方式 | 触发条件 | 适用场景 |
|------|---------|---------|
| 帧间隔 50ms | 首字节来后，50ms 没新字节 | 正常收帧完成 |
| 绝对 800ms | 从开始等到 800ms 一个字节都没来 | 从站掉线/线路断 |

**正常收帧**：50ms 帧间隔让代码知道这帧完了。
**从站掉线**：800ms 兜底，防止无响应时永远卡死。

为什么是 50ms？9600 波特率下 9 字节约 9.4ms，50ms 远大于此，容忍 RS485 延迟。

---

## 4. 响应帧校验 — 五重保险

```c
static int _Modbus_ValidateResp(const uint8_t *rx_buf, uint8_t len,
                                uint8_t expected, uint8_t slave_addr,
                                uint8_t data_len)
{
    if (len != expected)        return 0;  // ① 长度
    uint16_t crc_recalc = CRC16_Modbus((uint8_t *)rx_buf, len - 2, 1);
    if (rx_buf[len-2] != (uint8_t)(crc_recalc & 0xFF) ||
        rx_buf[len-1] != (uint8_t)((crc_recalc >> 8) & 0xFF))
        return 0;                            // ② CRC
    if (rx_buf[0] != slave_addr ||            // ③ 从站地址
        rx_buf[1] != 0x03 ||                  // ④ 功能码
        rx_buf[2] != data_len)                // ⑤ 数据字节数
        return 0;
    return 1;
}
```

5 道校验：长度 → CRC → 从站地址 → 功能码 → 数据长度。
任何一道挂掉就判失败。

**为什么从站地址也要校验？**
RS485 总线上所有从站都能听到主站的问询。
万一多个从站响应碰撞，校验地址能识别这不是我要的回答。

---

## 5. CRC16 — 两种实现对比

### 5.1 按位循环法（省空间）

```c
uint16_t crc = 0xFFFF;
while (len--)
{
    crc ^= *data++;
    for (int i = 0; i < 8; i++)
    {
        if (crc & 1) crc = (crc >> 1) ^ 0xA001;
        else         crc >>= 1;
    }
}
return crc;
```

原理：初始 0xFFFF，每字节 XOR 进 CRC，低 8 位每次右移 1 位，移出 1 就 XOR 0xA001。
0xA001 是 Modbus CRC 多项式反转版本。

特点：**0 表开销，纯计算**。ROM/RAM 友好。

### 5.2 查表法（速度快）

```c
uint8_t CRCL = 0xFF, CRCH = 0xFF, index = 0;
while (len--)
{
    index = CRCL ^ *data++;
    CRCL = CRCH ^ auchCRCHi[index];
    CRCH = auchCRCLo[index];
}
return (CRCH << 8) | CRCL;
```

原理：256 种中间状态预先算好放表（auchCRCHi + auchCRCLo 各 256 字节）。
每次处理 1 字节只做 1 次查表，没有 8 次循环移位。

特点：**512 字节 ROM 换取速度**。

### 5.3 两种方法调用时机

```c
crc = CRC16_Modbus(tx, 6, 0);                    // 发送: 查表法 (快)
uint16_t crc_recalc = CRC16_Modbus(rx_buf, len-2, 1);  // 校验: 按位法 (省)
```

> 工程师视角：这是典型的 **空间 vs 时间权衡**。两种实现各有适用场景。

---

## 6. 应用层视角 — app_sensor.c

应用层完全不需要知道 RS485 / CRC 细节：

```c
if (!Modbus_Get_TempHumid(&temp_raw, &humid_raw))
{
    sensor_status = SENSOR_FAIL;
    return;
}
sensor_status = SENSOR_OK;
sensor_temp_raw = temp_raw;
sensor_humid_raw = humid_raw;
```

光照度同理：

```c
if (!Modbus_Get_Light(&lux_raw))
{
    _light_fail_count++;
    if (_light_fail_count >= FAIL_COUNT_MAX)
        diag_light = 0;
    return;
}
_light_fail_count = 0;
diag_light = 1;
// 极简滤波: 抛弃 ≤0.01lux 的干扰值
if (lux_raw > LIGHT_VALID_MIN)
    sensor_light_raw = lux_raw;
```

**分层封装的好处**：换传感器只改 Modbus_Get_xxx 内部的寄存器地址，应用层不动。

---

## 本课要点回顾

1. Modbus 是主从协议，STM32 问、传感器答
2. 问询帧 8 字节：地址 / 功能码 / 起始 / 数量 / CRC
3. 光照度传感器地址 0x02，读 1 个寄存器，原始值单位 mlux
4. RS485 切换方向用 PB1，发完等 1ms 再切收，防截尾
5. 帧收发用双重超时：50ms 帧间隔 + 800ms 绝对超时
6. 响应帧过 5 重校验：长度 / CRC / 地址 / 功能码 / 数据长度
7. CRC16 两种实现：查表快（512B ROM），按位省空间，按需选
8. 清 SR/DR 残留是 UART 驱动的标准操作
9. 光照度有极简滤波：抛弃 ≤0.01lux 的干扰值，沿用上次有效值

---

## 下一课预告

**第四课：菜单状态机 — 五态状态机玩转 EC11 编码器**
- app_menu.c 的五态状态机拆解
- 旋转调阈值 / 按键长短按判定
- 阈值限幅 + 查表替代 if-switch