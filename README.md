# STM32 边缘工业网关 (my_gateway)

基于 STM32F103C8T6、FreeRTOS 的边缘工业网关，具备 OLED 显示、HC-SR04 超声波测距、光敏电阻采集、蜂鸣器报警、编码器调阈值、Modbus RTU 采集、ESP32 MQTT 上报及断网数据缓存与手动补传功能。

---

## 系统架构

```
┌──────────────────────────────────────────────────────────────┐
│                         MQTT 服务器                           │
│                         (待定)                                │
└──────────────────────────────────────────────────────────────┘
                              ▲
                              │ Wi-Fi (MQTT 透传模式)
                              ▼
┌──────────────────────────────────────────────────────────────┐
│                   边缘网关 (STM32F103C8T6)                     │
│                                                               │
│  ┌──────────────────────────────────────────────────────┐    │
│  │  OLED 显示屏 (SSD1306, I2C)                           │    │
│  │  距离 / 光照 / 温湿度 / 报警阈值 / 在线状态            │    │
│  └──────────────────────────────────────────────────────┘    │
│                                                               │
│  ┌────────────┐  ┌────────────┐  ┌────────────┐  ┌────────┐ │
│  │ FreeRTOS   │  │ EC11 编码器│  │ ESP32      │  │ W25Q64 │ │
│  │ 5 任务调度  │  │ 阈值调节    │  │ Wi-Fi 模块  │  │断网缓存│ │
│  └────────────┘  └────────────┘  └────────────┘  │后4MB   │ │
│                                                  └────────┘ │
│                    SP3485 模块                                │
│                   (TTL ↔ RS485)                               │
│                         │                                     │
└─────────────────────────┼─────────────────────────────────────┘
                          │ RS485 总线 (A+/B- 双绞线)
            ┌─────────────┼─────────────┐
            ▼             ▼             ▼
      ┌──────────┐  ┌──────────┐  ┌──────────┐
      │温湿度传感器│  │  预留     │  │  预留     │
      │ Modbus    │  │ 可扩展    │  │ 可扩展    │
      │ 地址: 01  │  │          │  │          │
      └──────────┘  └──────────┘  └──────────┘
```

---

## 硬件清单

| 物料 | 型号/规格 | 用途 |
|:---|:---|:---|
| 主控开发板 | STM32F103C8T6 (最小系统板) | 运行 FreeRTOS 和所有业务代码 |
| 显示屏 | 0.96 寸 I2C OLED (SSD1306, 128x64) | 显示传感器数据、阈值和状态 |
| Wi-Fi 模块 | ESP32 DevKit (AT 固件) | MQTT 联网通信 |
| 超声波模块 | HC-SR04 | 测距（PA6 TIM3_CH1 中断方式） |
| 光敏电阻模块 | — | 光照检测（DO + AO） |
| 有源蜂鸣器 | — | 超阈值报警（PB3） |
| 旋转编码器 | EC11 (带按键) | 调节报警阈值 |
| RS485 收发器 | SP3485 | TTL ↔ RS485 电平转换（快递中） |
| 温湿度传感器 | 恒智微鑫 HZ8706-485 或类似 | Modbus RTU 从机（快递中） |
| SPI Flash | W25Q64 | 8MB 容量，后 4MB 用于断网缓存（快递中） |
| 调试器 | ST-Link V2 | 程序下载与调试 |
| 120Ω 电阻 | — | RS485 终端电阻（快递中） |

### 引脚分配

| 外设 | 引脚 | 说明 |
|:---|:---|:---|
| USART1 (调试/ESP32) | PA9(TX), PA10(RX) | 115200-8-N-1（当前注释，用 LED 测试） |
| I2C1 (OLED) | PB6(SCL), PB7(SDA) | 100kHz |
| TIM2 (编码器) | PA0(CH1), PA1(CH2) | Encoder Mode |
| TIM3 (HC-SR04) | PA6(CH1/Echo), PB0(Trig) | Input Capture + 中断，PSC=71, 1MHz(1 tick=1μs) |
| HC-SR04 Trig | PB0 | 输出 10us 高电平触发测距 |
| 蜂鸣器 | PB3 | GPIO 推挽输出，高电平响 |
| 光敏电阻 DO | PB4 | GPIO 输入 |
| 光敏电阻 AO | PA4 | ADC1_IN4 |
| 板载 LED | PC13 | 推挽输出（低电平亮），用于调试 |
| SWD (调试) | PA13(SWDIO), PA14(SWCLK) | ST-Link 下载调试 |

---

## 软件架构

### FreeRTOS 任务设计

| 任务 | 优先级 | 栈 (words) | 职责 |
|:---|:---:|:---|:---|
| **SensorTask** | Normal | 256 | HC-SR04 测距 + 光敏电阻 ADC 采集 + Modbus 采集 |
| **MQTTTask** | Normal | 512 | MQTT 报文构建 + 联网上报 + 离线缓存 + 补传 |
| **ATTask** | Normal | 512 | ESP32 初始化 + 心跳检测 + 断线处理 |
| **EncoderTask** | Normal | 256 | 编码器读取 + 报警阈值调节 |
| **DisplayTask** | Normal | 256 | OLED 显示刷新 + 蜂鸣器报警控制 |

### 任务间通信

| 通信路径 | 机制 | 用途 |
|:---|:---|:---|
| SensorTask → MQTTTask | `data_queue` (长度1，覆盖写入) | 传递传感器数据 |
| SensorTask → DisplayTask | `display_queue` (长度1) | 通知 OLED 更新 |
| EncoderTask → DisplayTask | `threshold_queue` (长度1) | 阈值变化通知 |
| MQTTTask ↔ ATTask | `uart1_mutex` 互斥锁 | 保护 ESP32 串口 |
| 全局 | `g_mqtt_connected` 标志 | 网络状态判断 |

---

## 核心功能实现

### 1. HC-SR04 超声波测距

- **Trig**：PB0 输出 10us 高电平触发测距。
- **Echo**：PA6 输入捕获（TIM3_CH1，普通 IC + 中断方式）测量高电平脉宽。
- **驱动方式**：**普通 Input Capture + 中断**（PWM Input 在 F103 上不稳定，已弃用）。
- **距离公式**：`距离(cm) = 脉宽(us) / 58`（PSC=71, 1MHz, 1 tick = 1μs）。
- **中断回调链**：`TIM3_IRQHandler` → `HAL_TIM_IRQHandler` → `CaptureCallback` → `HCSR04_OnCapture(rise, fall)`
- **报警 API**：`HCSR04_AlarmProcess(min_cm, max_cm)` — 一站式接口
  - 距离在 [min_cm, max_cm] 范围内 → 串口打印 + 亮 LED
  - 距离超出范围或无效 → 不打印 + 灭 LED
- **超时保护**：Echo 超过 50ms 判定超时，返回 -1.0f。
- **状态**：✅ **已完成，中断方式稳定运行，LED 距离报警正常**

> ⚠️ **踩坑记录**：
> - PWM Input 模式（Slave Mode Reset + TI1FP1）在 TIM3 上不稳定，改用普通 Input Capture + 轮询解决。
> - distance_test 用 TIM1 (8MHz HSI) 稳定，my_gateway 用 TIM3 (72MHz HSE+PLL)，时钟差异需注意。
> - CH2 (Indirect) 必须手动启动 `HAL_TIM_IC_Start(&htim3, TIM_CHANNEL_2)`，否则中断不触发。

### 2. OLED 显示 (SSD1306, I2C)

- **I2C 驱动**：基于 HAL 库 I2C1, 100kHz, 7位地址 0x3C。
- **显示内容**：距离 / 光照 / 温湿度 / 报警阈值 / 在线状态 / 运行时间。
- **按需刷新**：仅数据变化时重绘对应区域。
- 状态：**暂未实现**

### 3. 编码器阈值调节 (TIM2 Encoder Mode)

- **硬件编码器接口**：TIM2 配置为 Encoder Mode，自动计数 EC11 旋转脉冲。
- **方向检测**：通过计数器增减判断旋转方向。
- **按键功能**：EC11 按键切换调节目标（距离阈值 / 光照阈值 / 温度阈值）。
- 状态：**暂未实现**

### 4. ESP32 通信 (USART1 AT 指令)

- **AT 指令框架**：参考 `old_gateway/ESP8266/ESP_at.c/h`，适配 ESP32 AT 指令集。
- **环形缓冲区**：UART1 DMA 空闲中断接收 → `command.c/h` 环形缓冲区管理。
- **透传模式**：TCP 连接后进入透传，MQTT 报文直发。
- **心跳检测**：AT 任务每 10 秒发 PINGREQ，1 秒超时等 PINGRESP，连续 2 次失败判定离线。
- 状态：**暂未实现**

### 5. MQTT 协议栈

全部控制报文均手动构建二进制帧：

| 报文类型 | 固定报头 | 关键字段 |
|:---|:---|:---|
| **CONNECT** | `0x10` | 协议名 `MQIsdp`、版本 3、Clean Session、Keep Alive 120s |
| **SUBSCRIBE** | `0x82` | 报文标识符 `0x0001`、主题、QoS 1 |
| **PUBLISH** | `0x32` | 主题、报文标识符 `0x0001`、JSON 载荷 |
| **PINGREQ** | `0xC0` | 仅 2 字节 |

- **剩余长度变长编码**：小于 128 字节用 1 字节，最高位标记"是否还有后续"。
- 状态：**暂未实现**

### 6. 蜂鸣器报警

- 当测量值超过编码器设定的阈值时，PB3 输出高电平驱动蜂鸣器。
- 阈值恢复正常后自动关闭。
- 状态：**暂未实现**

### 7. 光敏电阻采集

- **数字输出 DO**：PB4 读取，简单判断"明/暗"。
- **模拟输入 AO**：PA4 ADC1_IN4，读取光照强度原始值。
- 状态：**暂未实现**

### 8. Modbus RTU 协议栈 (快递到手后实现，参考 old_gateway/model/modbus.c)

- **CRC16 校验**：按位计算法和查表法。
- **03 功能码帧构建**：地址 + 功能码 + 寄存器 + CRC（低字节在前）。
- **手动逐字节轮询接收**：发送完切接收模式，检测 RXNE 直接读 DR。
- **双重超时保护**：帧间隔 50ms，绝对超时 800ms。
- **数据解析**：温度寄存器 `0x0001`，湿度寄存器 `0x0002`，值 ÷10 = 实际值。
- 状态：**快递中**

### 9. SPI Flash 断网缓存 (快递到手后实现，参考 old_gateway/SPI_Flash)

- 使用 W25Q64 后 4MB 空间（`0x400000~0x7FFFFF`）作为环形缓存区。
- 每条记录 128 字节：魔数(4B) + 时间戳(4B) + 数据长度(2B) + JSON(116B)。
- 魔数状态机：`0xDEADBEEF`=有效，`0xFFFFFFFF`=已补传。
- 分批补传：每次最多 5 条，间隔 800ms。
- 状态：**快递中**

---

## 快速开始

### CubeMX 已完成的配置

| 步骤 | CubeMX 页面 | 操作 |
|:---:|:---|:---|
| 1 | MCU 选择 | `STM32F103C8Tx` |
| 2 | SYS | Debug = Serial Wire (SWD) |
| 3 | RCC | HSE = Crystal/Ceramic Resonator, LSE=Disable |
| 4 | Clock Config | HSE→PLL→72MHz, APB1=36MHz, APB2=72MHz |
| 5 | USART1 | Mode=Asynchronous, Baud=115200 (调试，当前注释) |
| 6 | I2C1 | I2C, Speed=100kHz (OLED) |
| 7 | TIM2 | Combined Channels=Encoder Mode (编码器) |
| 8 | TIM3 | PSC=71, CH1=Input_Capture_direct(Rising), CH2=Input_Capture_indirect(Falling) |
| 9 | ADC1 | IN4 (PA4, 光敏电阻 AO) |
| 10 | GPIO | PB0=HC_SR04_Trig, PB3=Buzzer, PB4=Light_DO, PC13=LED |
| 11 | Project Manager | Toolchain=MDK-ARM V5, 勾选 Keep User Code |

### 后续待补充的外设 (CubeMX 中补充)

| 待配 | 外设 | 说明 |
|:---:|:---|:---|
| ⬜ | USART2 | RS485 到手后配置 |
| ⬜ | SPI1 | W25Q64 Flash（快递到后配） |

---

## 项目结构

```
my_gateway/
├── Core/
│   ├── Inc/               (HAL 配置头文件)
│   └── Src/
│       ├── main.c         (主程序 + HC-SR04 测距调用)
│       ├── gpio.c         (GPIO 初始化)
│       ├── tim.c          (TIM2 编码器 + TIM3 输入捕获)
│       ├── i2c.c          (I2C1 OLED)
│       ├── adc.c          (ADC1 光敏电阻)
│       ├── usart.c        (USART1 调试)
│       └── stm32f1xx_it.c (中断服务函数，含 TIM3_IRQHandler)
├── Drivers/
│   ├── BSP/
│   │   ├── bsp_oled.c/h   (SSD1306 OLED I2C 驱动)
│   │   ├── bsp_hcsr04.c/h (HC-SR04 超声波测距驱动，含报警 API)
│   │   ├── bsp_encoder.c/h(EC11 编码器读取)
│   │   ├── bsp_buzzer.h   (蜂鸣器宏定义)
│   │   ├── bsp_delay.c/h  (延时函数)
│   │   └── bsp_flash.c/h  (W25Q64 SPI Flash 底层驱动，快递中)
│   ├── Modbus/
│   │   └── modbus.c/h     (Modbus RTU 主站协议栈，快递中)
│   └── ESP32/
│       ├── esp_at.c/h     (AT 指令框架，参考 old_gateway/ESP8266)
│       └── mqtt.c/h       (MQTT 报文构建 + 联网逻辑，参考 old_gateway/ESP8266)
├── Middlewares/
│   ├── FreeRTOS/          (CubeMX 生成的 FreeRTOS 配置)
│   ├── command/           (环形缓冲区实现，移植自 old_gateway/ESP8266)
│   │   └── command.c/h
│   └── flash/
│       └── flash_cache.c/h(SPI Flash 环形缓存管理，移植自 old_gateway/SPI_Flash)
├── Tasks/
│   ├── task_sensor.c/h    (传感器采集任务)
│   ├── task_mqtt.c/h      (MQTT 协议任务)
│   ├── task_at.c/h        (AT 指令 + 心跳任务)
│   ├── task_encoder.c/h   (编码器 + 阈值任务)
│   └── task_display.c/h   (OLED 显示 + 蜂鸣器报警任务)
└── MDK-ARM/
    └── my_gateway.uvprojx (Keil 工程文件)
```

---

## 开发进度

| 模块 | 状态 | 说明 |
|:---|:---:|:---|
| CubeMX 工程搭建 | ✅ 已完成 | STM32F103C8T6 + TIM2/3 + I2C1 + USART1 |
| bsp_oled | ⬜ 未开始 | |
| bsp_hcsr04 | ✅ 已完成 | 中断方式测距 + HCSR04_AlarmProcess 一站式报警 API |
| bsp_encoder | ⬜ 未开始 | |
| bsp_buzzer | ⬜ 未开始 | |
| bsp_delay | ✅ 已完成 | 空循环延时 |
| bsp_flash | 📦 快递中 | |
| esp_at | ⬜ 未开始 | |
| mqtt 协议栈 | ⬜ 未开始 | |
| command 环形缓冲区 | ⬜ 未开始 | |
| flash_cache | 📦 快递中 | |
| task_sensor | ⬜ 未开始 | |
| task_mqtt | ⬜ 未开始 | |
| task_at | ⬜ 未开始 | |
| task_encoder | ⬜ 未开始 | |
| task_display | ⬜ 未开始 | |

---

## 踩坑记录

| 日期 | 问题 | 原因 | 解决 |
|:---|:---|:---|:---|
| 2026-06-01 | PWM Input 模式测距不稳定 | TIM3 Slave Mode Reset + TI1FP1 在 F103 上行为异常 | 改用普通 Input Capture + 轮询方式 |
| 2026-06-01 | distance_test 用 TIM1 稳定 | TIM1 (APB2) 和 TIM3 (APB1) 的时钟树不同 | 确认两者的实际定时器时钟频率 |
| 2026-06-01 | Keil 链接错误 Symbol multiply defined | usart.c 被加入 Keil 工程 2 次 | 删除重复的源文件 |
| 2026-06-01 | CH2 中断不触发 | PWM Input 模式下 CH2 (Indirect) 不会自动启动 | 手动调用 HAL_TIM_IC_Start(&htim3, TIM_CHANNEL_2) |
| 2026-06-01 | PC13 LED 状态不确定 | CubeMX 配成开漏 + 默认高，蓝 Pill 无外接上拉 | 改为推挽输出 + 默认低 |
| 2026-06-02 | 最大报警距离 `max_cm` 无效 | if 条件中硬编码 `400.0f` 上限，与传入参数无关 | 改为 `dist > 0.0f && dist >= min_cm && dist <= max_cm` |
| 2026-06-02 | main.c 传参笔误 | `HCSR04_AlarmProcess(20.0f, 3.0f)`，max=3 明显错误 | 修正为 `HCSR04_AlarmProcess(20.0f, 30.0f)` |

---

## 技能标签

`STM32F103C8T6` `FreeRTOS` `SSD1306` `HC-SR04` `EC11` `光敏电阻` `ADC` `蜂鸣器` `ESP32` `AT 指令` `MQTT 3.1.1` `透传模式` `RS485` `Modbus RTU` `W25Q64` `SPI Flash` `CRC16` `环形缓冲区` `断网续传` `魔数状态机` `手动报文封装` `CubeMX` `Keil MDK` `Input Capture 中断`