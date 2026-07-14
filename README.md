# STM32 边缘工业网关 (my_gateway)

基于 STM32F103C8T6、FreeRTOS 的边缘工业网关，具备 OLED 显示、R-RS-L30 光照度采集、有源蜂鸣器报警、EC11 编码器阈值调节、Modbus RTU (SHT30) 温湿度采集、**W25Q64 阈值掉电保存**、**模块化架构**、ESP32 MQTT 双向通信及故障自诊断等功能。

---

## 系统架构

```
┌──────────────────────────────────────────────────────────────┐
│                         MQTT 服务器                           │
│                         (待开发)                              │
└──────────────────────────────────────────────────────────────┘
                              ▲
                              │ Wi-Fi (MQTT 透传模式)
                              ▼
┌──────────────────────────────────────────────────────────────┐
│                   边缘网关 (STM32F103C8T6)                     │
│                                                               │
│  ┌──────────────────────────────────────────────────────┐    │
│  │  OLED 显示屏 (SSD1306, I2C)                           │    │
│  │  温湿度 / 诊断状态 / 报警状态 / 菜单调节                 │    │
│  └──────────────────────────────────────────────────────┘    │
│                                                               │
│  ┌────────────┐  ┌────────────┐  ┌────────────┐  ┌────────┐ │
│  │ FreeRTOS   │  │ EC11 编码器│  │ ESP32      │  │ W25Q64 │ │
│  │ 3 任务调度  │  │ 阈值调节    │  │ Wi-Fi 模块  │  │参数持久│ │
│  └────────────┘  └────────────┘  └────────────┘  │+历史   │ │
│                                                  └────────┘ │
│                    SP3485 模块                                │
│                   (TTL ↔ RS485)                               │
│                         │                                     │
└─────────────────────────┼─────────────────────────────────────┘
                          │ RS485 总线 (A+/B- 双绞线)
            ┌─────────────┼─────────────┐
            ▼             ▼             ▼
      ┌──────────┐  ┌──────────┐  ┌──────────┐
      │SHT30 温湿│  │R-RS-L30 │  │  预留     │
      │ 度传感器 │  │ 光照度   │  │ 可扩展    │
      │ 地址:01  │  │ 地址:02  │  │          │
      └──────────┘  └──────────┘  └──────────┘
```

---

## 硬件清单

| 物料 | 型号/规格 | 用途 |
|:---|:---|:---|
| 主控开发板 | STM32F103C8T6 (最小系统板) | 运行所有业务代码 |
| 显示屏 | 0.96 寸 I2C OLED (SSD1306, 128x64) | 显示传感器数据、阈值和状态 |
| 旋转编码器 | EC11 (仅旋转，无按键) | 调节参数（TIM2 Encoder Mode） |
| 有源蜂鸣器 | — | PB3 GPIO 直接驱动，低电平响 |
| Wi-Fi 模块 | ESP32 / ESP8266 (AT 固件) | MQTT 联网通信 |
| 光照度传感器 | R-RS-L30 (RS485 Modbus) | 环境光照度采集 |
| 温湿度传感器 | SHT30 转 RS485 Modbus | Modbus RTU 从机，地址 0x01 |
| RS485 收发器 | SP3485 | TTL ↔ RS485 电平转换 |
| SPI Flash | W25Q64 | 8MB，阈值持久化 + 温湿度历史缓存 |
| 调试器 | ST-Link V2 | 程序下载与调试 |
| 120Ω 电阻 | — | RS485 终端电阻 |

### 引脚分配

| 外设 | 引脚 | 说明 |
|:---|:---|:---|
| USART1 (printf/ESP32) | PA9(TX), PA10(RX) | 115200-8-N-1，printf 输出 |
| USART2 (RS485/Modbus) | PA2(TX), PA3(RX) | 9600-8-N-1，Modbus RTU |
| RS485_DIR | PB1 | GPIO 推挽输出，H=发 L=收 |
| I2C1 (OLED) | PB6(SCL), PB7(SDA) | 100kHz |
| SPI1 (W25Q64) | PA5(SCK), PA6(MISO), PA7(MOSI) | Full-Duplex Master, 18MHz |
| SPI1_CS | PA4 | GPIO 推挽输出，SPI 片选 |
| TIM2 (编码器) | PA0(CH1), PA1(CH2) | Encoder Mode |
| 有源蜂鸣器 | PB3 | GPIO 推挽输出，低电平=响(NPN驱动) |
| 按键 | PC14 | 单片机拓展板独立按键，轮询检测 |
| 板载 LED | PC13 | 推挽输出（低电平亮），调试用 |
| SWD (调试) | PA13(SWDIO), PA14(SWCLK) | ST-Link 下载调试 |

---

## 软件架构

### 分层设计

```
┌──────────────────────────────────────────┐
│           应用层 (Middlewares/App)        │
│  app_sensor.c/h     — 传感器采集+校验      │
│  app_display.c/h    — 显示任务(含报警灯)   │
│  app_menu.c/h       — 菜单状态+编码器任务   │
│  app_alert.c/h      — 报警检测(含回差+蜂鸣器)│
│  app_threshold.c/h  — 阈值管理             │
│  app_flash.c/h      — W25Q64 阈值持久化    │
├──────────────────────────────────────────┤
│           驱动层 (Drivers/BSP)             │
│  bsp_oled.c/h    — OLED(I2C)             │
│  bsp_buzzer.c/h  — 蜂鸣器(GPIO)            │
│  bsp_encoder.c/h — 编码器(TIM2)           │
│  bsp_delay.c/h   — 微秒延时               │
│  bsp_w25qxx.c/h  — W25Q64 SPI Flash      │
│  modbus.c/h      — Modbus RS485           │
├──────────────────────────────────────────┤
│           硬件层 (CubeMX 生成, 禁止改!)    │
│  main.c  i2c.c  usart.c  gpio.c  tim.c   │
├──────────────────────────────────────────┤
│           共享定义 (Core/Inc/app_globals.h)│
│  编码器按键引脚宏 (其他变量已迁移至各模块)  │
└──────────────────────────────────────────┘
```

### 核心规则

| 规则 | 说明 |
|:---|:---|
| **模块头文件只声明自己** | `app_alert.h` 只声明 `g_alarm_active`，不声明别的模块变量 |
| **谁用谁的 → include 谁的头文件** | `app_alert.c` 要读传感器数据 → `#include "freertos.h"` |
| **跨任务变量加 volatile** | 保证多任务读写的可见性 |
| **USER CODE 区** | 自定义代码只写在 `USER CODE BEGIN/END` 之间 |
| **CubeMX 文件不改** | 引脚/时钟/外设配置 → 去CubeMX里改 |

> **互斥锁说明**：当前每个总线(I2C/RS485)只有一个设备独占使用，无需互斥锁。将来若同一条总线上挂多个设备（如I2C加BH1750光照传感器），再引入互斥锁。

### FreeRTOS 任务设计

| 任务 | 优先级 | 栈 (words) | 职责 | 周期 |
|:---|:---:|:---|:---|:---:|
| **SensorTask** | Normal | 256 | SHT30 温湿度轮询 + 数据校验 + 报警检测 | 2000ms |
| **DisplayTask** | Normal | 256 | 读取共享变量 → OLED 全屏刷新 | 500ms |
| **EncoderTask** | AboveNormal | 256 | 编码器旋转调值 + 按键短按/长按 | 10ms |

---

## 核心功能实现

### 1. 传感器采集 (SensorTask)

```
每 2 秒:
  1. Modbus_Get_TempHumid() → 通过 RS485 读 SHT30
  2. 判断结果:
     ├─ SENSOR_OK   → 数据合法 → 存 g_temp_raw / g_humid_raw
     ├─ SENSOR_OK   → 数据超范围 → g_sensor_ok = SENSOR_INVALID
     └─ 失败        → g_sensor_ok = SENSOR_FAIL, 连续3次 → g_diag_*=0
  3. Alert_Check() → 报警判断
  4. osDelay(2000)
```

### 2. 传感器状态码

| 状态 | 值 | OLED 显示 | 含义 |
|:---|:---:|:---|:---|
| SENSOR_OK | 1 | 温湿度数值 | 读取成功，数据合法 |
| SENSOR_INVALID | 2 | "TH: INVALID!" | 读取成功，但数据超范围 |
| SENSOR_FAIL | 0 | "TH Sensor: FAIL" | 通信失败（无响应/CRC错） |

### 3. 报警检测 (app_alert.c)

**带回差的极简逻辑：**

```
Alert_Check() 每次采集后调用:
  1. 传感器异常 → g_alarm_active=0, BUZZER_OFF, return
  2. 根据当前报警状态选择阈值:
     ├─ 未报警: 用原阈值判断触发    (T > 30.0 → 报警)
     └─ 报警中: 用(阈值-回差)判断恢复  (T < 29.0 → 恢复)
  3. 超限 → g_alarm_active=1, BUZZER_ON
  4. 恢复 → g_alarm_active=0, BUZZER_OFF
```

### 4. 回差机制

| 回差项 | 默认值 | 说明 | 菜单可调 |
|:---|:---:|:---|:---:|
| 温度回差 `g_hysteresis_temp` | 10 (1.0℃) | 防止阈值附近报警闪烁 | ✅ |
| 湿度回差 `g_hysteresis_humid` | 20 (2.0%) | 防结露报警抖动 | ✅ |
| 光照回差 `g_hysteresis_light` | 10 (1.0lux) | 防光照阈值附近报警闪烁 | ✅ |

**回差工作原理：**
- 温度高阈值 = 30.0℃，回差 = 1.0℃
- 未报警时：温度 > 30.0℃ → 触发报警
- 报警中时：温度 < 29.0℃ → 恢复正常
- 温度在 29.0~30.0℃ 之间 → 保持当前状态，不抖动

### 5. OLED 显示 (DisplayTask)

**正常模式：**
```
Gateway v1.0               ← 版本号
TH:OK L:OK RS485:OK        ← 诊断状态(含光照)
L:120.5lux                 ← 光照度 (L传感器正常时)
T:  25.3C                  ← 温度 (SENSOR_OK时)
H:  65.2%                  ← 湿度 (SENSOR_OK时)
Status:NORMAL              ← 报警状态
Press: menu                ← 提示
```

**菜单模式（三级菜单）：**
```
[检测项列表画面]
>> Select Item
> TEMP                     ← 选中项(>标记)
  HUMID
  ALARM-D
Rotate:scroll

[子项选择画面]
[TEMP] SubItem
> High: 300 C              ← 选中子项
  Low:  50 C
  Hyst: 10 C
Press:select

[阈值修改画面]
[TEMP] High:
300 C                      ← 旋转调值
Rotate:adjust
Press:confirm

[阈值摘要画面 (5秒自动退出]]
[Temperature]
High: 300 C
Low:  50 C
Hyst: 10 C
Back in 5s...
```

### 6. 三级菜单系统 (EncoderTask)

**交互流程 (4 个画面):**

```
监控画面 → [按键] → 检测项列表 → [按键] → 子项选择(大/小/回差)
         → [按键] → 阈值修改(旋转调值) → [按键] → 阈值摘要(5秒自动回监控)
```

**5 个检测项 (旋转滚动选择):**

| 序号 | 检测项 | 子项 | 范围 |
|:---:|:---|:---|:---|
| 1 | TEMP (温度) | 高阈值 / 低阈值 / 回差 | -400~1000 / -400~500 / 0~200 (×0.1℃) |
| 2 | HUMID (湿度) | 高阈值 / 低阈值 / 回差 | 0~1000 / 0~500 / 0~200 (×0.1%) |
| 3 | LIGHT (光照度) | 高阈值 / 低阈值 / 回差 | 0~10000 / 0~5000 / 0~200 (×0.1lux) |
| 4 | ALARM-D (报警延时) | Delay | 1~100 (×100ms) |
| 5 | BUZZER (蜂鸣时长) | Length | 1~50 (×100ms) |

**旋转方向:** 左扭=向下滚动, 右扭=向上滚动

### 7. 按键功能 (PC14 独立按键)

| 操作 | 功能 |
|:---|:---|
| 短按 | 进入菜单 / 选中选项 / 确认修改 / 摘要提前退出 |
| 长按 2s | 清除报警 (Alert_Clear) |
| 长按 10s | 恢复出厂阈值 (Threshold_Reset) |

### 8. Modbus RTU 协议栈

- **硬件**：USART2 (9600-8-N-1) + SP3485
- **CRC16 校验**：查表法(快) + 按位循环法(省空间)
- **收发流程**：RS485_TX() → 发送 → 延时 → RS485_RX() → 轮询接收
- **双重超时**：帧间隔 50ms，绝对超时 800ms
- 驱动文件：`Drivers/Modbus/modbus.c/h`

---

## 模块间数据流

```
         RS485总线              I2C总线
            │                     │
      ┌─────┴──────┐      ┌──────┴──────┐
      │  modbus.c   │      │  bsp_oled.c │
      └─────┬──────┘      └──────┬──────┘
            │ 读取温湿度           │ 显示
            ▼                     ▼
┌──────────────────────────────────────────────────┐
│              freertos.c (3个任务调度)               │
│                                                    │
│  SensorTask → SensorTask_Run() → app_sensor.c     │
│      │   读 Modbus → 校验 → 写 g_temp_raw 等      │
│      └──→ Alert_Process() → app_alert.c            │
│              报警判断 + 蜂鸣器驱动                  │
│                                                    │
│  DisplayTask → DisplayTask_Run() → app_display.c  │
│      │   读 g_temp_raw, g_alarm_active 等          │
│      └──→ OLED 全屏刷新                             │
│                                                    │
│  EncoderTask → Menu_Init() + MenuTask_Run()        │
│      │   → app_menu.c (菜单状态+编码器读取)        │
│      └──→ 写 g_thresh_*, g_hysteresis_*            │
└────────────────────────────────────────────────────┘

数据依存关系 (include):
  freertos.c    → app_sensor.h + app_menu.h + app_display.h
  app_sensor.c  → modbus.h + app_alert.h + app_threshold.h + freertos.h
  app_display.c → bsp_oled.h + app_sensor.h + app_alert.h + app_threshold.h + app_menu.h
  app_menu.c    → bsp_encoder.h + app_threshold.h + app_alert.h + app_globals.h
  app_alert.c   → bsp_buzzer.h + app_threshold.h + app_sensor.h
  app_threshold.c → app_threshold.h
```

---

## 故障自诊断

| 检测项 | OLED 显示 | 正常 | 故障 | 判断条件 |
|:---|:---|:---:|:---:|:---|
| SHT30 温湿度 | `TH:` | OK | FAIL | Modbus 通信成功/失败 |
| B-RS-L30 光照 | `L:` | OK | FAIL | Modbus 通信成功/失败 |
| RS485 总线 | `RS485:` | OK | FAIL | 连续 3 次无响应 |

---

## 项目结构（实际代码）

```
my_gateway/
├── Core/
│   ├── Inc/
│   │   ├── freertos.h       ← 【枢纽】任务变量/SENSOR宏声明
│   │   ├── main.h           ← CubeMX（引脚宏定义）
│   │   ├── i2c.h            ← CubeMX（hi2c1 extern）
│   │   ├── usart.h          ← CubeMX（huart2 extern）
│   │   └── ...
│   └── Src/
│       ├── freertos.c       ← CubeMX+USER CODE（3任务主体）
│       ├── main.c           ← CubeMX+USER CODE（初始化）
│       ├── i2c.c            ← CubeMX（I2C初始化）
│       ├── usart.c          ← CubeMX（UART初始化）
│       └── ...
├── Drivers/
│   ├── BSP/
│   │   ├── bsp_w25qxx.c/h  ← W25Q64 SPI Flash（阈值持久化）
│   │   ├── bsp_oled.c/h    ← OLED显示（I2C）
│   │   ├── bsp_encoder.c/h ← 编码器（TIM2）
│   │   ├── bsp_buzzer.c/h  ← 蜂鸣器（GPIO宏）
│   │   └── bsp_hcsr04.c/h  ← 超声波（预留）
│   └── Modbus/
│       └── modbus.c/h       ← Modbus RTU（RS485）
├── Middlewares/
│   └── App/
│       ├── app_sensor.c/h    ← 传感器采集+数据校验
│       ├── app_display.c/h   ← 显示任务(正常/菜单/报警灯)
│       ├── app_menu.c/h      ← 菜单状态+编码器任务逻辑
│       ├── app_alert.c/h     ← 报警检测（回差+蜂鸣器驱动）
│       ├── app_threshold.c/h ← 阈值管理（全局阈值变量）
│       └── app_flash.c/h     ← W25Q64 阈值掉电保存
└── MDK-ARM/
    └── my_gateway.uvprojx   ← Keil 工程文件
```

---

## W25Q64 参数持久化（已完成）

| 区域 | 偏移 | 大小 | 内容 |
|:---|:---:|:---:|:---|
| **阈值区 (扇区0)** | 0x000000 | 4KB | 11 个阈值/回差变量 (28 字节) + magic 校验 |
| **预留区 (扇区1~7)** | 0x001000 | 28KB | WiFi 配置等 (待开发) |
| **历史缓存区** | 0x100000 | 4MB | 温湿度+光照度历史记录 (待开发) |
| 其余 | 剩余 | ~4MB | 预留 |

**实现细节：**
- `app_flash.c/h` — Flash_Save()、Flash_Load()、Flash_Reset()
- `bsp_w25qxx.c/h` — SPI1 驱动，PA4 CS，18MHz
- 上电自动 `Flash_Load()` 恢复阈值；菜单确认编辑后自动 `Flash_Save()`；长按 10s `Flash_Reset()` 恢复出厂

---

## MQTT 双向通信规范（待开发）

### 上行 (网关 → 云端)

| 类型 | 说明 | 周期 |
|:---|:---|:---:|
| 定时上传 | 温湿度、光照实时数据 | 出厂 5s |
| 定时心跳 | 设备在线、总线状态、报警状态 | 30s |
| 事件上报 | 报警触发/恢复 | 触发时立即 |
| 阈值同步 | 当前所有阈值参数 | 5分钟或变更后 |

### 下行 (云端 → 网关)

| 功能 | 说明 |
|:---|:---|
| 远程修改报警阈值 | 改写本地阈值 |
| 远程清除报警 | 等同本地长按 2s |
| 远程修改采集周期 | 改变 SensorTask 频率 |
| 远程切换鸣响模式 | 单次/间歇/长鸣 |

---

## 开发路线图

| 优先级 | 阶段 | 内容 | 状态 |
|:---:|:---|:---|:---:|
| 🥇 | 编码器菜单系统 | 三级菜单(检测项→子项→修改) + 长按功能 | ✅ 已完成 |
| 🥇 | 报警联动逻辑 | 回差判断 + 蜂鸣器 + 传感器三态 | ✅ 已完成 |
| 🥇 | 故障自诊断 | 传感器/RS485 状态检测 + OLED 显示 | ✅ 已完成 |
| 🥇 | W25Q64 参数持久化 | 阈值+回差存储 + 上电恢复 | ✅ 已完成 |
| 🥈 | B-RS-L30 接入 | RS485 Modbus 光照度采集 | ✅ 已完成 |
| 🥈 | MQTT 通信 | ESP32 联网 + 上行/下行 | ⬜ 待开发 |

---

## 开发进度

| 模块 | 状态 | 说明 |
|:---|:---:|:---|
| CubeMX 工程搭建 | ✅ | F103 + TIM2 + I2C1 + USART1/2 + SPI1 + FreeRTOS |
| bsp_oled | ✅ | SSD1306 I2C 驱动 |
| bsp_encoder | ✅ | TIM2 Encoder Mode 驱动 |
| bsp_buzzer | ✅ | PB3 GPIO 低电平响 |
| SHT30 Modbus 驱动 | ✅ | 温湿度采集 |
| B-RS-L30 光照度 | ✅ | RS485 Modbus 采集（共用总线，ID=2） |
| FreeRTOS (3 任务) | ✅ | SensorTask + DisplayTask + EncoderTask |
| 编码器菜单系统 | ✅ | 三级菜单(检测项→子项→修改) + 长按清除报警/恢复出厂阈值 |
| 报警联动逻辑 | ✅ | 极简回差 + 蜂鸣器 |
| 故障自诊断 | ✅ | SHT30/RS485 状态 + 三态显示 |
| W25Q64 参数持久化 | ✅ | 阈值+回差掉电保存 (app_flash.c, 28字节, 扇区0) |
| MQTT 通信 | ⬜ | ESP32-S3 联网 + 上行/下行 |

---

## ⚠️ Keil 工程配置

**必须手动添加 Include 路径：**
- Options for Target → C/C++ → Include Paths → 添加 `..\Core\Inc`

---

## 技能标签

`STM32F103C8T6` `FreeRTOS` `SSD1306` `R-RS-L30` `EC11` `有源蜂鸣器` `ESP32` `AT 指令` `MQTT 3.1.1` `RS485` `Modbus RTU` `SHT30` `W25Q64` `SPI Flash` `CRC16` `回差` `参数持久化` `CubeMX` `Keil MDK`