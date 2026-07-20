﻿# STM32 边缘工业网关 (my_gateway)

基于 STM32F103C8T6、FreeRTOS 的边缘工业网关，具备 OLED 显示、B-RS-L30 光照度采集、有源蜂鸣器报警、EC11 编码器阈值调节、Modbus RTU (SHT30) 温湿度采集、**W25Q64 阈值掉电保存**、**模块化架构**、ESP32 MQTT 双向通信及故障自诊断等功能。

---

## 系统架构

```
┌──────────────────────────────────────────────────────────────┐
│                        MQTT 服务器                           │
│                        (待开发)                               │
└──────────────────────────────────────────────────────────────┘
                               │
                               │ Wi-Fi (MQTT 透传模式)
                               │
┌──────────────────────────────────────────────────────────────┐
│                  边缘网关 (STM32F103C8T6)                      │
│                                                               │
│ ┌─────────────────────────────────────────────────────────┐    │
│ │ OLED 显示屏 (SSD1306, I2C)                            │    │
│ │ 温湿度 / 诊断状态 / 报警状态 / 菜单调节                  │    │
│ └─────────────────────────────────────────────────────────┘    │
│                                                               │
│ ┌────────────┐ ┌────────────┐ ┌────────────┐ ┌──────────┐    │
│ │ FreeRTOS   │ │ EC11 编码器│ │ ESP32      │ │ W25Q64   │    │
│ │ 3 任务调度  │ │ 阈值调节    │ │ Wi-Fi 模块  │ │ 参数持久化│    │
│ └────────────┘ └────────────┘ └────────────┘ │ 历史    │    │
│                                              └──────────┘    │
│                   SP3485 模块                                 │
│                  (TTL → RS485)                                │
│                         │                                     │
└─────────────────────────┼─────────────────────────────────────┘
                          │ RS485 总线 (A+/B- 双绞线)
              ┌───────────┼───────────┐
              │           │           │
        ┌──────────┐ ┌──────────┐ ┌──────────┐
        │ SHT30 温湿│ │ R-RS-L30 │ │ 预留      │
        │ 度传感器  │ │ 光照度   │ │ 可扩展    │
        │ 地址:01   │ │ 地址:02   │ │          │
        └──────────┘ └──────────┘ └──────────┘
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
| RS485 收发器 | SP3485 | TTL → RS485 电平转换 |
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
│          应用层 (Middlewares/App)         │
│ app_sensor.c/h     — 传感器采集/校验       │
│ app_display.c/h    — 显示任务(含报警灯)    │
│ app_menu.c/h       — 菜单状态/编码器任务   │
│ app_alert.c/h      — 报警检测(含回差/蜂鸣器)│
│ app_threshold.c/h  — 阈值管理             │
│ app_flash.c/h      — W25Q64 阈值持久化     │
├──────────────────────────────────────────┤
│          驱动层 (Drivers/BSP)              │
│ bsp_oled.c/h    — OLED(I2C)              │
│ bsp_buzzer.c/h  — 蜂鸣器(GPIO)             │
│ bsp_encoder.c/h — 编码器(TIM2)            │
│ bsp_delay.c/h   — 微秒延时                │
│ bsp_w25qxx.c/h  — W25Q64 SPI Flash       │
│ bsp_printf.c/h  — 串口打印重定向          │
│ modbus.c/h      — Modbus RS485            │
├──────────────────────────────────────────┤
│          硬件层 (CubeMX 生成, 禁止改)     │
│ main.c  i2c.c  usart.c  gpio.c  tim.c    │
├──────────────────────────────────────────┤
│          共享定义 (Core/Inc/app_globals.h)│
│ 编码器按键引脚宏 (其他变量已迁移至各模块)   │
└──────────────────────────────────────────┘
```

### 核心规则

| 规则 | 说明 |
|:---|:---|
| **模块头文件只声明自己** | `app_alert.h` 只声明 `Alert_Process`，不声明别的模块变量 |
| **谁用谁的 → include 谁的头文件** | `app_alert.c` 要读传感器数据 → `#include "app_sensor.h"` |
| **数据只通过队列流动** | 不再用全局变量跨任务共享，发送方填结构体入队，接收方解包到本地缓存 |
| **阈值读写加锁** | 所有 `thresh_*` / `hysteresis_*` 读写必须用 `ThreshMutex` 保护 |
| **USER CODE 区** | 自定义代码只写在 `USER CODE BEGIN/END` 之间 |
| **CubeMX 文件不改** | 引脚/时钟/外设配置 → 去CubeMX里改 |

> **互斥锁说明**：`ThreshMutex` 保护阈值变量原子读写；I2C/RS485 总线当前各只挂一个设备，无需总线互斥锁。将来若同一条总线上挂多个设备（如I2C加BH1750光照传感器），再引入总线互斥锁。

### FreeRTOS 任务设计

| 任务 | 优先级 | 栈(words) | 职责 | 周期 |
|:---|:---:|:---|:---|:---:|
| **SensorTask** | Normal | 256 | SHT30 温湿度轮询 + 数据校验 + 报警检测 | 2000ms |
| **DisplayTask** | Normal | 256 | 接收队列数据 → OLED 全屏刷新 | 500ms |
| **EncoderTask** | AboveNormal | 256 | 编码器旋转调值 + 按键短按/长按 | 10ms |

### 任务间通信机制

```
┌──────────────────────────────────────────────────────────────┐
│                   SensorTask                               │
│ Modbus_Get_TempHumid() → 填充 SensorData_t                │
│ Alert_Process() → 填充 AlarmState_t                         │
│ osMessagePut(Queue) + osSemaphoreRelease(Sem)             │
└──────────────────────────┬───────────────────────────────────┘
                           │
                           │
┌──────────────────────────┬───────────────────────────────────┐
│                   DisplayTask                              │
│ osSemaphoreWait(Sem, timeout) → osMessageGet(Queue)        │
│ 根据 menu_state 调用 _Draw_*() 函数                      │
└──────────────────────────┬───────────────────────────────────┘
                           │
                           │
┌──────────────────────────┬───────────────────────────────────┐
│                   EncoderTask                              │
│ 读取编码器 → 修改 menu_* / thresh_*                   │
│ osMessagePut(MenuStateQueue) + osSemaphoreRelease(Sem)    │
└──────────────────────────────────────────────────────────────┘
```

**通信模式：** 每个数据通道使用「队列 + 二值信号量」组合，发送方写队列后释放信号量，接收方等待信号量后读队列，避免忙等。

---

## 核心功能实现

### 1. 传感器采集 (SensorTask)

``` 每 2 秒 1. Modbus_Get_TempHumid() → 通过 RS485 读 SHT30 2. 判断结果: ├── SENSOR_OK → 数据合法 → 填充 SensorData_t → 队列发送 + 信号量通知 ├── SENSOR_OK → 数据超范围 → sensor_status = SENSOR_INVALID └── 失败 → sensor_status = SENSOR_FAIL, 连续3次 → diag_* = 0 3. Alert_Process() → 报警判断 → 填充 AlarmState_t → 队列发送 + 信号量通知 4. osDelay(2000) ```

### 2. 传感器状态码

| 状态 | 值 | OLED 显示 | 含义 |
|:---|:---:|:---|:---|
| SENSOR_OK | 1 | 温湿度数值 | 读取成功，数据合法 |
| SENSOR_INVALID | 2 | "TH: INVALID!" | 读取成功，但数据超范围 |
| SENSOR_FAIL | 0 | "TH Sensor: FAIL" | 通信失败（无响应/CRC错） |

### 3. 报警检测 (app_alert.c)

**带回差的极简逻辑：**

```
Alert_Check() 每次采集后调用
  1. 传感器异常 → alarm_active = 0, BUZZER_OFF, return
  2. 根据当前报警状态选择阈值
      ├── 未报警 用原阈值判断触发   (T > 30.0 → 报警)
      └── 报警中 用(阈值-回差)判断恢复  (T < 29.0 → 恢复)
  3. 超限 → alarm_active = 1, BUZZER_ON
  4. 恢复 → alarm_active = 0, BUZZER_OFF
```

### 4. 回差机制

| 回差项 | 默认值 | 说明 | 菜单可调 |
|:---|:---:|:---|:---:|
| 温度回差 `hysteresis_temp` | 10 (1.0℃) | 防止阈值附近报警闪烁 | ✅ |
| 湿度回差 `hysteresis_humid` | 20 (2.0%) | 防结露报警抖动 | ✅ |
| 光照回差 `hysteresis_light` | 10 (1.0lux) | 防光照阈值附近报警闪烁 | ✅ |

**回差工作原理：**
- 温度高阈值 = 30.0℃，回差 = 1.0℃
- 未报警时：温度 > 30.0℃ → 触发报警
- 报警中时：温度 < 29.0℃ → 恢复正常
- 温度在 29.0~30.0℃ 之间 → 保持当前状态，不抖动

### 5. OLED 显示 (DisplayTask)

**正常模式：**
```
Gateway v1.0               → 版本号
TH:OK L:OK RS485:OK        → 诊断状态(含光照)
L:120.5lux                  → 光照度(L传感器正常时)
T:  25.3C                   → 温度 (SENSOR_OK时)
H:  65.2%                   → 湿度 (SENSOR_OK时)
Status:NORMAL               → 报警状态
Press: menu                 → 提示
```

**菜单模式（三级菜单）：**
```
[检测项目列表页面]
>> Select Item
> TEMP                     → 选中项(>标记)
  HUMID
  ALARM-D
Rotate:scroll

[子项选择页面]
[TEMP] SubItem
> High: 300 C               → 选中子项
  Low:  50 C
  Hyst: 10 C
Press:select

[阈值修改页面]
[TEMP] High:
300 C                       → 旋转调值
Rotate:adjust
Press:confirm

[阈值摘要页面(5秒自动退出)]
[Temperature]
High: 300 C
Low:  50 C
Hyst: 10 C
Back in 5s...
```

### 6. 三级菜单系统 (EncoderTask)

**交互流程 (4 个页面):**

```
监控页面 → [按键] → 检测项目列表 → [按键] → 子项选择(大/小/回差)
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

**旋转方向:** 左拧=向下滚动, 右拧=向上滚动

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


## 模块间数据流

### 任务通信架构总览

```
┌─────────────────────────────────────────────────────────────────────────┐
│                          SensorTask (2000ms)                            │
│                         osPriorityNormal                                │
│                                                                         │
│  static SensorData_t _sensor_data;  (本任务私有, 生命周期保证)            │
│                                                                         │
│  ┌──────────────────────┐    ┌──────────────────────┐                   │
│  │ _Sensor_ReadTempHumid│    │  _Sensor_ReadLight   │                   │
│  │  → modbus.c          │    │  → modbus.c          │                   │
│  │  → 写 _sensor_data   │    │  → 写 _sensor_data   │                   │
│  │    .temp_raw         │    │    .light_raw        │                   │
│  │    .humid_raw        │    │    .diag_light       │                   │
│  │    .sensor_ok        │    └──────────┬───────────┘                   │
│  │    .diag_sht30/rs485 │            │                                │
│  └──────────┬───────────┘              │                                │
│             │                          │                                │
│             └──────────┬───────────────┘                                │
│                        │                                                │
│               ↓ osMessagePut(SensorDataQueue, &_sensor_data)          │
│               ↓ osSemaphoreRelease(SensorDataSem)       ───┐           │
│                        │                                     │           │
│               Alert_Process(&_sensor_data)                    │           │
│                        │                                     │           │
│               ↓ 读取 p_data-> 字段 (const)                     │           │
│               ↓ 读取阈值 thresh_*, hysteresis_* (ThreshMutex) │           │
│               ↓ 判断 → 填充 AlarmState_t                       │           │
│               ↓ _Buzzer_Drive() (GPIO操作蜂鸣器)             │           │
│               ↓ osMessagePut(AlarmStateQueue)              │           │
│               ↓ osSemaphoreRelease(AlarmStateSem)   ───┐   │           │
└─────────────────────────────────────────────────────────│───│───────────┘
                                                          │   │
         ╔═══════════════════════════════════════════════╗│   │
         ║              FreeRTOS IPC 通道                 ║│   │
         ║  ┌──────────────────────────────────┐        ║│   │
         ║  │ SensorDataQueue (深度2, 12B/项)  │◄────────╯   │
         ║  │ SensorDataSem  (二值信号量)       │            │
         ║  ├──────────────────────────────────┤            │
         ║  │ AlarmStateQueue (深度2, 2B/项)   │◄────────────╯
         ║  │ AlarmStateSem   (二值信号量)       │            │
         ║  ├──────────────────────────────────┤            │
         ║  │ MenuStateQueue  (深度2, 8B/项)   │◄──┐        │
         ║  │ MenuStateSem    (二值信号量)       │   │        │
         ║  └──────────────────────────────────┘   │        │
         ║  ┌──────────────────────────────────┐   │        │
         ║  │ ThreshMutex (互斥量)              │   │        │
         ║  └──────────────────────────────────┘   │        │
         ╚════════════════════════════════════╤══╤══════════╝
                                              │  │
┌─────────────────────────────────────────────│──│────────────────────────┐
│             DisplayTask (500ms)              │  │                        │
│             osPriorityNormal                 │  │                        │
│                                              │  │                        │
│  static SensorData_t  _disp_sensor;  (本地缓存) │  │                        │
│  static MenuState_t   _disp_menu;             │  │                        │
│  static AlarmState_t  _disp_alarm;            │  │                        │
│                                              │  │                        │
│   osSemaphoreWait(SensorDataSem, 100ms) ─────┘  │                        │
│   → osMessageGet(SensorDataQueue)               │                        │
│   → 解包 → 拷贝到 _disp_sensor (不再写回全局)     │                        │
│                                              │  │                        │
│   osSemaphoreWait(AlarmStateSem, 0) ────────────┘                        │
│   → osMessageGet(AlarmStateQueue)                                        │
│   → 解包 → 拷贝到 _disp_alarm                                             │
│                                              │                           │
│   osSemaphoreWait(MenuStateSem, 0) ────────────                          │
│   → osMessageGet(MenuStateQueue)                                         │
│   → 解包 → 拷贝到 _disp_menu                                             │
│                                              │                           │
│   根据 _disp_menu.state 选择绘制函数:                                     │
│     MENU_STATE_MONITOR → _Draw_Monitor()                                  │
│       (显示温湿度/光照/诊断/报警状态, 读 _disp_sensor)                     │
│     MENU_STATE_LIST    → _Draw_MenuList()                                 │
│       (检测项列表: TEMP/HUMID/LIGHT/ALARM-D/BUZZER)                       │
│     MENU_STATE_SUB     → _Draw_MenuSub()                                  │
│       (子项: High/Low/Hyst — 查找表读阈值, ThreshMutex 保护)               │
│     MENU_STATE_EDIT    → _Draw_MenuEdit()                                 │
│       (大字显示当前值)                                                    │
│     MENU_STATE_SUMMARY → _Draw_MenuSummary()                              │
│       (阈值摘要, 5秒自退)                                                  │
│                                              │                           │
│   → OLED_ShowString/ShowNum → bsp_oled                                 │
│   → OLED_Refresh() 刷新显示                                               │
└──────────────────────────────────────────────────────────────────────────┘

┌─────────────────────────────────────────────────────────────────────────┐
│                   EncoderTask (10ms)                                    │
│                  osPriorityAboveNormal                                   │
│                                                                         │
│   Encoder_GetCount() → delta → 根据 menu_state 处理:                     │
│     LIST → 滚动 menu_item/menu_scroll                                    │
│     SUB  → 滚动 menu_sub                                                │
│     EDIT → 修改阈值变量 *p += delta → 限幅 _clamp_thresh(p)             │
│             (ThreshMutex 保护写操作)                                      │
│                                                                         │
│   HAL_GPIO_ReadPin(PC14) → 按键边沿检测:                                 │
│     释放沿 → 计算 held_ms                                               │
│       < 2000ms → 短按 → 状态机跳转:                                     │
│         MONITOR → LIST → SUB → EDIT → SUMMARY(Flash_Save) → MONITOR     │
│       ≥ 2000ms < 10000ms → 长按 → Alert_Clear() + 回 MONITOR            │
│       ≥ 10000ms → 超长按 → Flash_Reset() + 回 MONITOR                   │
│                                                                         │
│   SUMMARY 5秒自动超时 → 回 MONITOR                                       │
│                                                                         │
│   状态变更后 → osMessagePut(MenuStateQueue)                             │
│              → osSemaphoreRelease(MenuStateSem)                         │
└─────────────────────────────────────────────────────────────────────────┘
```

### 任务间 IPC 通道

| 通道 | 类型 | 方向 | 长度 | 单条大小 | 数据内容 |
|:---|:---|:---:|:---:|:---:|:---|
| **SensorDataQueue** | 消息队列 + 二值信号量 | SensorTask → DisplayTask | 2 | 12B | `temp_raw(2B)` + `humid_raw(2B)` + `light_raw(4B)` + `sensor_ok(1B)` + `diag_sht30(1B)` + `diag_rs485(1B)` + `diag_light(1B)` |
| **AlarmStateQueue** | 消息队列 + 二值信号量 | SensorTask → DisplayTask | 2 | 2B | `active(1B)` + `mode(1B)` |
| **MenuStateQueue** | 消息队列 + 二值信号量 | EncoderTask → DisplayTask | 2 | 8B | `state(1B)` + `item(1B)` + `sub(1B)` + `reserved(1B)` + `scroll(2B)` |
| **ThreshMutex** | 互斥量 | EncoderTask写, Alert/Display/Flash读写 | — | — | 保护 thresh_*, hysteresis_* 原子读写 |

### 全局变量读写关系

> **架构变更**：传感器/报警/菜单数据不再通过全局变量共享，改为只通过队列传递。发送方填结构体入队，接收方解包到本地 `static` 缓存。下表仅列剩余的全局变量。

| 变量 | 所属模块(.c) | 写者 | 读者 | 同步方式 |
|:---|---|:---|:---|:---|
| `thresh_*` (8个) | app_threshold | EncoderTask | AlertTask, DisplayTask, FlashTask | ThreshMutex |
| `hysteresis_*` (3个) | app_threshold | EncoderTask | AlertTask, DisplayTask, FlashTask | ThreshMutex |

**队列数据流（非全局变量，仅供理解）：**

| 队列 | 发送方 | 接收方 | 单条大小 | 数据内容 |
|:---|:---|:---|:---:|:---|
| SensorDataQueue | SensorTask | DisplayTask | 12B | `temp_raw` + `humid_raw` + `light_raw` + `sensor_ok` + `diag_*` |
| AlarmStateQueue | SensorTask | DisplayTask | 2B | `active` + `mode` |
| MenuStateQueue | EncoderTask | DisplayTask | 8B | `state` + `item` + `sub` + `reserved` + `scroll` |

### 模块 include 依赖关系

```
freertos.c      → app_sensor.h + app_menu.h + app_display.h + app_flash.h
app_sensor.c    → modbus.h + app_alert.h + cmsis_os.h
app_display.c   → app_menu.h + bsp_oled.h + app_sensor.h + app_threshold.h + app_alert.h + cmsis_os.h
app_menu.c      → app_display.h + app_threshold.h + app_alert.h + bsp_encoder.h + bsp_buzzer.h + main.h + app_flash.h + cmsis_os.h
app_alert.c     → app_sensor.h + app_threshold.h + bsp_buzzer.h + cmsis_os.h
app_threshold.c → app_threshold.h + cmsis_os.h
app_flash.c     → app_threshold.h + bsp_w25qxx.h + cmsis_os.h
```

### 硬件外设通信

```
         RS485总线 (USART2, 9600-8-N-1)        I2C总线 (I2C1, 100kHz)
               │                                     │
         ┌─────┴─────┐                         ┌─────┴─────┐
         │  modbus.c  │                         │ bsp_oled.c │
         └─────┬─────┘                         └─────┬─────┘
               │  Modbus RTU 协议                     │ SSD1306 驱动
               │  03 功能码读保持寄存器               │ 写显存 → 刷新
               │  CRC16 校验                          │
               │                                      │
         ┌─────┼─────┐                                │
         │     │     │                                │
    ┌────┴──┐ ┌┴────┐ ┌┴─────┐                      │
    │ SHT30 │ │R-RS-│ │预留  │                      │
    │温湿度  │ │L30  │ │扩展  │                      │
    │地址:01│ │光照度│ │      │                      │
    │       │ │地址02│ │      │                      │
    └───────┘ └─────┘ └──────┘                      │
                                                      │
          GPIO 直连                                    │
      ┌────┴────┐                              ┌──────┴──────┐
      │EC11编码器│                              │ OLED 显示屏 │
      │TIM2 ENC │                              │ SSD1306     │
      │PA0/PA1  │                              │ 128x64      │
      └────┬────┘                              └─────────────┘
           │
      ┌────┴────┐
      │有源蜂鸣器│
      │PB3 GPIO │
      │低电平响 │
      └─────────┘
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
│   │   ├── freertos.h        → 【纽带层】任务变量/SENSOR宏声明
│   │   ├── main.h            → CubeMX（引脚宏定义）
│   │   ├── i2c.h             → CubeMX（hi2c1 extern）
│   │   ├── usart.h           → CubeMX（huart2 extern）
│   │   └── ...
│   └── Src/
│       ├── freertos.c        → CubeMX+USER CODE（任务主体）
│       ├── main.c            → CubeMX+USER CODE（初始化）
│       ├── i2c.c             → CubeMX（I2C初始化）
│       ├── usart.c           → CubeMX（UART初始化）
│       └── ...
├── Drivers/
│   ├── BSP/
│   │   ├── bsp_w25qxx.c/h   → W25Q64 SPI Flash（阈值持久化）
│   │   ├── bsp_oled.c/h     → OLED显示（I2C）
│   │   ├── bsp_encoder.c/h  → 编码器（TIM2）
│   │   ├── bsp_buzzer.c/h   → 蜂鸣器（GPIO宏）
│   │   └── bsp_hcsr04.c/h   → 超声波（预留）
│   └── Modbus/
│       └── modbus.c/h        → Modbus RTU（RS485）
├── Middlewares/
│   └── App/
│       ├── app_sensor.c/h     → 传感器采集/数据校验
│       ├── app_display.c/h    → 显示任务(正常/菜单/报警灯)
│       ├── app_menu.c/h       → 菜单状态/编码器任务逻辑
│       ├── app_alert.c/h      → 报警检测（回差+蜂鸣器驱动）
│       ├── app_threshold.c/h  → 阈值管理（全局阈值变量）
│       └── app_flash.c/h      → W25Q64 阈值掉电保存
└── MDK-ARM/
    └── my_gateway.uvprojx    → Keil 工程文件
```

---

## W25Q64 参数持久化（已完成）

| 区域 | 偏移 | 大小 | 内容 |
|:---|:---:|:---:|:---|
| **阈值区 (扇区0)** | 0x000000 | 4KB | 11 个阈值/回差变量 (28 字节) + magic 校验 |
| **预留区 (扇区1~7)** | 0x001000 | 28KB | WiFi 配置等(待开发) |
| **历史缓存区** | 0x100000 | 4MB | 温湿度/光照度历史记录(待开发) |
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
| 远程切换响模式 | 单次/间歇/长鸣 |

---

## 开发路线图

| 优先级 | 阶段 | 内容 | 状态 |
|:---:|:---|:---|:---:|
| 🚌 | 编码器菜单系统 | 三级菜单(检测项→子项→修改) + 长按功能 | ✅ 已完成 |
| 🚌 | 报警联动逻辑 | 回差判断 + 蜂鸣器 + 传感器三态 | ✅ 已完成 |
| 🚌 | 故障自诊断 | 传感器/RS485 状态检测 + OLED 显示 | ✅ 已完成 |
| 🚌 | W25Q64 参数持久化 | 阈值/回差存储 + 上电恢复 | ✅ 已完成 |
| 🚍 | B-RS-L30 接入 | RS485 Modbus 光照度采集 | ✅ 已完成 |
| 🚍 | MQTT 通信 | ESP32 联网 + 上行/下行 | 🚧 待开发 |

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
| W25Q64 参数持久化 | ✅ | 阈值/回差掉电保存 (app_flash.c, 28字节, 扇区0) |
| MQTT 通信 | 🚧 | ESP32-S3 联网 + 上行/下行 |

---

## ⚠️ Keil 工程配置

**必须手动添加 Include 路径：**
- Options for Target → C/C++ → Include Paths → 添加 `..\Core\Inc`

---

## 技能标签

`STM32F103C8T6` `FreeRTOS` `SSD1306` `B-RS-L30` `EC11` `有源蜂鸣器` `ESP32` `AT 指令` `MQTT 3.1.1` `RS485` `Modbus RTU` `SHT30` `W25Q64` `SPI Flash` `CRC16` `回差` `参数持久化` `CubeMX` `Keil MDK`