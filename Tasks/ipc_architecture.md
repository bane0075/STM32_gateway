# IPC 架构文档 — my_gateway 任务间通信设计

> 版本: 1.0  
> 最后更新: 2026-07-21  
> 本文档描述 my_gateway 项目中所有 FreeRTOS 任务间的通信机制。

---

## 1. 架构概览

项目使用 **队列 + 信号量** 实现事件驱动的单向数据流，使用 **互斥量** 保护共享状态。

```
┌──────────────────────────────────────────────────────────────┐
│                        DisplayTask                            │
│   (输出层: 显示 + 蜂鸣器)                                      │
│   osSignalWait(3 个信号量)                                    │
│   ┌─ SENSOR_DATA: xQueueReceive → 刷新传感器数值               │
│   ├─ ALARM_STATE: xQueueReceive → 蜂鸣器 + 报警图标            │
│   └─ MENU_STATE:  xQueueReceive → 重绘菜单                    │
└──────┬──────────────────┬──────────────────┬─────────────────┘
       ▲                  ▲                  ▲
  队列+信号量          队列+信号量          队列+信号量
       │                  │                  │
┌──────┴──────┐    ┌──────┴──────┐    ┌──────┴──────┐
│ SensorTask   │    │ Alert 模块   │    │ EncoderTask  │
│ 采集 Modbus  │    │ 越限判断     │    │ 编码器+菜单   │
│ 填充传感器数据│    │ 填充报警状态  │    │ 填充菜单状态  │
│ 发队列+信号量│    │ 发队列+信号量 │    │ 发队列+信号量 │
└─────────────┘    └─────────────┘    └─────────────┘
       │                  │
       │            ┌─────┴─────┐
       │            │  g_thresh  │ ← 受 ThreshMutex 保护
       └────────────┤  (阈值参数) │
                    └─────────────┘
```

---

## 2. IPC 对象清单

| 对象 | 类型 | 用途 | 创建位置 |
|------|------|------|----------|
| `SensorDataQueueHandle` | 消息队列 | 传递传感器数据 | `freertos.c` / `MX_FREERTOS_Init()` |
| `SensorDataSemHandle` | 二值信号量 | 传感器数据就绪通知 | `freertos.c` / `MX_FREERTOS_Init()` |
| `AlarmStateQueueHandle` | 消息队列 | 传递报警状态 | `freertos.c` / `MX_FREERTOS_Init()` |
| `AlarmStateSemHandle` | 二值信号量 | 报警状态变更通知 | `freertos.c` / `MX_FREERTOS_Init()` |
| `MenuStateQueueHandle` | 消息队列 | 传递菜单状态 | `freertos.c` / `MX_FREERTOS_Init()` |
| `MenuStateSemHandle` | 二值信号量 | 菜单状态变更通知 | `freertos.c` / `MX_FREERTOS_Init()` |
| `ThreshMutexHandle` | 互斥量 | 保护 `g_thresh` | `freertos.c` / `MX_FREERTOS_Init()` |

---

## 3. 通道详解

### 3.1 通道一：传感器数据

**方向**: SensorTask → DisplayTask  
**队列**: `SensorDataQueueHandle` (深度 2)  
**信号量**: `SensorDataSemHandle`  
**数据结构**: `SensorData_t` (12 字节)  
**周期**: 每 2000 ms  

```c
typedef struct {
    uint16_t temp_raw;    // 温度原始值
    uint16_t humid_raw;   // 湿度原始值
    uint32_t light_raw;   // 光照原始值
    uint8_t  sensor_ok;   // 传感器状态 (SENSOR_OK/FAIL/INVALID)
    uint8_t  diag_sht30;  // SHT30 诊断
    uint8_t  diag_rs485;  // RS485 诊断
    uint8_t  diag_light;  // 光照传感器诊断
} SensorData_t;
```

**生产者** (SensorTask):
1. 读取 Modbus 传感器
2. 填充 `SensorData_t`
3. `osMessagePut(SensorDataQueueHandle, &data, 0)`
4. `osSemaphoreRelease(SensorDataSemHandle)`

**消费者** (DisplayTask):
- 阻塞等待 `osSemaphoreWait(SensorDataSemHandle, 100)`
- 收到后 `osMessageGet(SensorDataQueueHandle, 0)` 取出数据
- 刷新 OLED 上的温湿度/光照度数值显示

---

### 3.2 通道二：报警状态

**方向**: SensorTask (通过 Alert 模块) → DisplayTask  
**队列**: `AlarmStateQueueHandle` (深度 2)  
**信号量**: `AlarmStateSemHandle`  
**数据结构**: `AlarmState_t` (2 字节)  
**触发时机**: 报警状态变化时 (非周期)  

```c
typedef struct {
    uint8_t active;    // 0=无报警, 1=报警中
    uint8_t mode;      // ALARM_MODE_OFF(0) / LIMIT(1) / SOLID(2)
} AlarmState_t;
```

**报警模式**:
- `OFF` (0): 正常，不响
- `LIMIT` (1): 越限，断续响 (蜂鸣器翻转)
- `SOLID` (2): 传感器失效，持续长响

**生产者** (SensorTask → Alert_Process):
1. `Alert_Process(&sensor_data)` 被调用
2. 读取 `g_thresh` (通过 ThreshMutex 保护) 与当前传感器值比较
3. 决定 `alarm_active` 和 `alarm_mode`
4. `osMessagePut(AlarmStateQueueHandle, &data, 0)`
5. `osSemaphoreRelease(AlarmStateSemHandle)`

**消费者** (DisplayTask):
- 非阻塞等待 `osSemaphoreWait(AlarmStateSemHandle, 0)`
- 收到后更新本地缓存 `_disp_alarm`
- 每轮循环检查 `_disp_alarm.mode` 来驱动蜂鸣器 (`BUZZER_ON/OFF/TOGGLE`)
- 刷新报警图标

**注意**: 报警判断逻辑在 `app_alert.c` 中，蜂鸣器驱动在 `app_display.c` 中，职责已分离。

---

### 3.3 通道三：菜单状态

**方向**: EncoderTask → DisplayTask  
**队列**: `MenuStateQueueHandle` (深度 2)  
**信号量**: `MenuStateSemHandle`  
**数据结构**: `MenuState_t` (8 字节)  
**触发时机**: 编码器旋转或按键事件时  

```c
typedef struct {
    uint8_t  state;      // MENU_STATE_MONITOR/LIST/SUB/EDIT/SUMMARY
    uint8_t  item;       // MENU_ITEM_TEMP/HUMID/LIGHT/ALARM/BUZZER
    uint8_t  sub;        // MENU_SUB_HIGH/LOW/HYSTERESIS
    uint8_t  reserved;   // 对齐
    int16_t  scroll;     // 列表滚动偏移
} MenuState_t;
```

**生产者** (EncoderTask / MenuTask_Run):
1. 读取编码器 (旋转 + 按键)
2. 运行菜单状态机
3. `osMessagePut(MenuStateQueueHandle, &data, 0)`
4. `osSemaphoreRelease(MenuStateSemHandle)`

**消费者** (DisplayTask):
- 非阻塞等待 `osSemaphoreWait(MenuStateSemHandle, 0)`
- 取出 `MenuState_t` 存入本地缓存 `_disp_menu`
- 根据 `_disp_menu.state` 调用对应的画面绘制函数

---

## 4. 共享内存：阈值参数 (g_thresh)

**保护方式**: 互斥量 `ThreshMutexHandle`  
**变量**: `volatile Thresh_t g_thresh` (定义在 `app_threshold.c`)  

```c
typedef struct {
    int16_t temp_high, temp_low;
    int16_t humid_high, humid_low;
    int16_t light_high, light_low;
    int16_t alarm_delay, buzzer_len;
    int16_t reserved;
    int16_t hysteresis_temp, hysteresis_humid, hysteresis_light;
} Thresh_t;
```

**访问者**:
- **EncoderTask**: 写 (用户修改阈值)
- **SensorTask** (Alert_Process): 读 (报警判断)
- **DisplayTask** (_Draw_MenuSub/_Draw_MenuEdit): 读 (显示当前阈值)

**读写协议**:
```c
if (osMutexWait(ThreshMutexHandle, 50) == osOK) {
    // 临界区: 读写 g_thresh
    osMutexRelease(ThreshMutexHandle);
}
```

**为何不用队列？** 阈值是持久配置状态，多消费者需要随时获取最新值，队列无法满足。

---

## 5. 设计原则

1. **单向数据流**: SensorTask/EncoderTask → DisplayTask，无反向控制。
2. **事件驱动**: 信号量做通知，队列传数据；DisplayTask 无事件时休眠，不轮询。
3. **职责分离**: 判断层 (Sensor/Alert/Menu) 只计算，输出层 (Display) 只执行。
4. **最小全局变量**: 除 `g_thresh` 外，所有模块内部状态均为 `static`。
5. **CubeMX 红线**: IPC 对象实体在 `freertos.c` 的 `MX_FREERTOS_Init()` 中创建，不手动修改。

---

## 6. 文件索引

| 文件 | 内容 |
|------|------|
| `Core/Src/freertos.c` | IPC 对象创建 (MX_FREERTOS_Init) |
| `Middlewares/App/app_sensor.h` | `SensorData_t` 定义, 通道一声明 |
| `Middlewares/App/app_sensor.c` | SensorTask 实现 (生产者) |
| `Middlewares/App/app_alert.h` | `AlarmState_t` 定义, 通道二声明 |
| `Middlewares/App/app_alert.c` | 报警判断逻辑 (生产者, 无硬件操作) |
| `Middlewares/App/app_menu.h` | `MenuState_t` 定义, 通道三声明 |
| `Middlewares/App/app_menu.c` | 菜单状态机 (生产者) |
| `Middlewares/App/app_display.c` | DisplayTask 实现 (消费者 + 蜂鸣器驱动) |
| `Middlewares/App/app_threshold.h` | `Thresh_t` 定义, `g_thresh` 声明 |
| `Middlewares/App/app_threshold.c` | 阈值变量定义, 恢复出厂 |
| `Drivers/BSP/bsp_buzzer.h` | 蜂鸣器驱动宏 (BUZZER_ON/OFF/TOGGLE) |
| `Drivers/BSP/bsp_oled.h` | OLED 驱动接口 |

### 6.1 模块职责速查

> 每个模块一句话——干什么、怎么干、不干什么。

| 模块 | 角色 | 职责 |
|:---|:---:|:---|
| `app_sensor.c` | 纯采集 | "读 Modbus 传感器，填数据发出去"（只采集和校验，不判断报警、不操作显示） |
| `app_alert.c` | 纯判断 | "报不报警、怎么报"（只比较阈值和传感器值，不动蜂鸣器、不碰 OLED） |
| `app_menu.c` | 纯输入+逻辑 | "读编码器、跑状态机"（只处理旋钮和按键，不碰屏幕，结果通过队列发出） |
| `app_display.c` | 纯输出 | "把数据显示出来、把蜂鸣器响起来"（只执行收到的指令，不判断该不该报警、不计算菜单状态） |
| `app_threshold.c` | 数据层 | "存阈值、管读写"（只提供 `g_thresh` 的存储和重置，互斥量保护，不参与任何业务判断） |
| `app_flash.c` | 持久化 | "阈值存到 Flash、上电恢复到 RAM"（只管打包/解包/擦写 W25Q64，不关心阈值含义） |
| `bsp_buzzer.c` | 驱动 | "蜂鸣器开/关/翻转"（只提供 GPIO 宏，不管什么时候响、响多久） |
| `bsp_oled.c` | 驱动 | "显示字符/数字/刷新屏幕"（只提供底层绘制接口，不管画什么内容） |
| `bsp_encoder.c` | 驱动 | "读编码器计数器"（只返回当前计数值，不管旋钮转了几格代表什么） |

---

## 7. 变更历史

| 日期 | 变更 |
|------|------|
| 2026-07-21 | 初版创建；全局变量收归模块内部；蜂鸣器控制权移至 DisplayTask |
| 2026-07-21 | 新增 6.1 模块职责速查表，每个模块一句话描述职责边界 |
