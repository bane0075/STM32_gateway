# 第二课：3 个 FreeRTOS 任务的调度关系与 IPC 数据流

> 项目：my_gateway
> 目标：搞懂 freertos.c 里 3 个任务怎么并存，数据怎么通过 IPC 流动
> 核心文件：Core/Src/freertos.c (235 行)

---

## 0. 三个任务的全貌

> **CubeMX 部分**：TIM2 编码器模式配置、任务栈大小/优先级、队列/信号量/互斥量句柄定义（在 freertos.c 的 MX_FREERTOS_Init 中生成）
> **你手写的部分**：3 个任务函数体（StartSensorTask/StartDisplayTask/StartEncoderTask）、错峰 delay、Menu_Init、Flash_Load

**任务时序图：**

```
时间轴(ms)  0    100   200   300    ...    2000   2500   3000
            │     │     │     │              │      │      │
SensorTask ├─idle─┤Flash_Load──idle────...───Run──idle───────Run──
            │           │     │              │      │      │
DisplayTask├─────idle──├Run──idle──Run─...───Run───Run──────Run──
            │     │     │     │              │      │      │
EncoderTask├──Menu_Init──Run─Run─Run─Run─...─Run───Run──Run──Run─
            ↑10ms周期，高优先级抢占
```

**翻译成人话：**
- **SensorTask**：睡 100ms → Flash_Load() → 干活(采集+报警+发队列) → 睡 2000ms
- **DisplayTask**：睡 200ms → 干活(等3个信号量+收3个队列+更新OLED) → 睡 500ms
- **EncoderTask**：Menu_Init() → 干活(读编码器+按键+发队列) → 睡 10ms（不停循环）

---

## 1. 任务函数模板（必读）

```c
void StartXXXTask(void const * argument)  // 固定函数签名
{
    /* 初始化代码（只执行一次） */
    初始化函数();
    
    /* 无限循环 */
    for(;;)  // forever = 永远跑
    {
        业务函数();   // 做正事
        osDelay(时间); // 礼貌地让出 CPU
    }
}
```

**要点：**
- `for(;;)` 是死循环，任务永远不退出
- `osDelay()` 让出 CPU，其他任务才能运行
- 初始化代码在循环外面，只执行一次

---

## 2. 启动错峰：osDelay 的妙用

三个任务开头都有 `osDelay`：

```c
SensorTask:   osDelay(100);   // 最后启动
DisplayTask:  osDelay(200);   // 倒数第二
EncoderTask:  Menu_Init();    // 最先跑完初始化
```

**为什么要错峰？**

`osKernelStart()` 后，3 个任务同时进入就绪队列。FreeRTOS 调度器选**最高优先级**的任务先跑 → EncoderTask 先执行。

如果 3 个任务都不 delay，全在 for 循环里跑 → 低优先级任务**永远得不到执行**（饿死）。

`osDelay()` 让当前任务**主动放弃 CPU**，让调度器切到其他任务。

**错峰顺序的考量：**
- EncoderTask 不 delay → 立即初始化菜单和编码器（最先响应用户操作）
- DisplayTask delay 200ms → 等 OLED 初始化完（main 里已调过 OLED_Init）
- SensorTask delay 100ms → 等 Flash 恢复阈值，再开始采集

---

## 3. 三个任务的详细对比

| 任务 | 周期 | 干活时间 | 睡眠时间 | 优先级 | 用途 |
|:---|:---:|:---:|:---:|:---:|:---|
| **SensorTask** | 2000ms | ~50ms | 2000ms | Normal | 采集传感器 + 报警判断 + 发 2 个队列 |
| **DisplayTask** | 500ms | ~20ms | 500ms | Normal | 等 3 个信号量 → 收 3 个队列 → 刷新 OLED |
| **EncoderTask** | 10ms | ~2ms | 10ms | AboveNormal | 读编码器 + 按键检测 + 发菜单队列 |

**计算实际 CPU 占用率：**
```
SensorTask:   50ms / 2000ms = 2.5%
DisplayTask:   20ms / 500ms  = 4.0%
EncoderTask:    2ms / 10ms   = 20%  ← 最高，但绝对值很小
```

**结论：** CPU 大部分时间在睡觉，任务之间不冲突。

---

## 4. IPC 通信架构（重点！）

本项目从最初的"纯全局变量 + volatile"进化到了"消息队列 + 二值信号量 + 互斥量"的三重 IPC 架构。

### 4.1 三大 IPC 通道

```
┌─────────────────────────────────────────────────────────────────┐
│                    FreeRTOS IPC 通道                             │
├─────────────────────────────────────────────────────────────────┤
│                                                                   │
│  通道1: SensorDataQueue + SensorDataSem                          │
│  ┌────────────────────────────────────┐                          │
│  │ 方向: SensorTask → DisplayTask     │                          │
│  │ 长度: 2，单条 12B (SensorData_t)    │                          │
│  │ 内容: temp_raw/humid_raw/light_raw  │                          │
│  │       sensor_ok/diag_sht30/diag_rs485/diag_light             │
│  │ 发送: osMessagePut → osSemaphoreRelease                       │
│  │ 接收: osSemaphoreWait → osMessageGet                         │
│  └────────────────────────────────────┘                          │
│                                                                   │
│  通道2: AlarmStateQueue + AlarmStateSem                          │
│  ┌────────────────────────────────────┐                          │
│  │ 方向: SensorTask → DisplayTask     │                          │
│  │ 长度: 2，单条 2B (AlarmState_t)     │                          │
│  │ 内容: active/mode                  │                          │
│  └────────────────────────────────────┘                          │
│                                                                   │
│  通道3: MenuStateQueue + MenuStateSem                            │
│  ┌────────────────────────────────────┐                          │
│  │ 方向: EncoderTask → DisplayTask    │                          │
│  │ 长度: 2，单条 8B (MenuState_t)      │                          │
│  │ 内容: state/item/sub/reserved/scroll│                          │
│  └────────────────────────────────────┘                          │
│                                                                   │
│  互斥量: ThreshMutex                                             │
│  ┌────────────────────────────────────┐                          │
│  │ 保护: thresh_* / hysteresis_* 变量  │                          │
│  │ 写者: EncoderTask  / Flash_Load()  │                          │
│  │ 读者: Alert_Process / DisplayTask  │                          │
│  └────────────────────────────────────┘                          │
└─────────────────────────────────────────────────────────────────┘
```

### 4.2 全局变量已删除 — 数据只通过队列流动

> **架构演进**：早期版本传感器/报警/菜单数据既走队列又保留全局变量，导致数据竞争。重构后删除所有跨任务全局变量，数据只通过队列传递，接收方解包到 `static` 本地缓存。

**当前剩余的全局变量只有阈值（受互斥量保护）：**

| 变量 | 写者 | 读者 | 同步方式 |
|:---|:---|:---|:---|
| `thresh_*` (8个) | EncoderTask | Alert_Process, DisplayTask, Flash_Load/Save | ThreshMutex |
| `hysteresis_*` (3个) | EncoderTask | Alert_Process, DisplayTask, Flash_Load/Save | ThreshMutex |

**各任务的私有缓存（不再写回全局）：**

| 缓存 | 所属任务 | 来源 | 用途 |
|:---|:---|:---|:---|
| `_sensor_data` (static) | SensorTask | Modbus 采集填充 | 传给 Alert_Process + 入队 |
| `_disp_sensor` (static) | DisplayTask | 从 SensorDataQueue 解包 | 绘制监控页 |
| `_disp_menu` (static) | DisplayTask | 从 MenuStateQueue 解包 | 选择绘制函数 |
| `_disp_alarm` (static) | DisplayTask | 从 AlarmStateQueue 解包 | 显示报警状态 |

---

## 5. 数据流全景图

### 5.1 数据编码格式

所有数据都是**原始整数**，显示时再除以系数：

| 字段 | 实际值 | 存储值 | 显示公式 |
|:---|:---|:---|:---|
| `temp_raw` (SensorData_t) | 25.3 °C | 253 | `temp_raw / 10` |
| `humid_raw` (SensorData_t) | 65.2 % | 652 | `humid_raw / 10` |
| `light_raw` (SensorData_t) | 120.5 lux | 120500 | `light_raw / 1000.0` |
| `thresh_temp_high` | 30.0 °C | 300 | `thresh_temp_high / 10` |

**为什么这样设计？**
- 浮点运算慢且消耗 Flash
- 整数运算快，适合嵌入式
- 显示时再转浮点

---

### 5.2 具体数据流向

#### 流向1：传感器数据 (SensorTask → DisplayTask)

```
Modbus 总线 (RS485)
    ↓
_Sensor_ReadTempHumid() / _Sensor_ReadLight()
    ↓ 填充 SensorData_t 结构体
osMessagePut(SensorDataQueue)
osSemaphoreRelease(SensorDataSem)
    ↓
DisplayTask: osSemaphoreWait(SensorDataSem, 100ms)
    → osMessageGet(SensorDataQueue)
    → 解包 → 拷贝到 _disp_sensor (本地缓存, 不再写回全局)
    → OLED 显示 "T: 25.3C" / "H: 65.2%" / "L: 120.5lux"
```

**方向：** Modbus → SensorTask → **队列+信号量** → DisplayTask → OLED

---

#### 流向2：报警状态 (SensorTask → DisplayTask + 蜂鸣器)

```
Alert_Process(&_sensor_data)  (SensorTask 内部调用, 传 const 指针)
    → 读取 p_data->temp_raw 等 + 读取 thresh_* 等 (ThreshMutex)
    → 做越限判断 + 回差计算
    → 填充 AlarmState_t (active/mode)
    → _Buzzer_Drive()  → PB3 GPIO 控制蜂鸣器
    → osMessagePut(AlarmStateQueue) + osSemaphoreRelease(AlarmStateSem)
    ↓
DisplayTask: osSemaphoreWait(AlarmStateSem, 0)
    → 解包 → 拷贝到 _disp_alarm (本地缓存)
    → OLED 显示 "Status: ALARM!" 或 "Status: NORMAL"
```

**方向：** SensorTask(内部) → AlarmState_t → **队列+信号量** → DisplayTask
                              → GPIO → 蜂鸣器

---

#### 流向3：阈值参数 (EncoderTask → Flash + Alert + Display)

```
【用户旋转编码器】
EncoderTask → delta → _Menu_HandleRotate()
    → EDIT 状态: osMutexWait(ThreshMutex) → *_get_thresh_ptr() → 修改 thresh_temp_high 等 → osMutexRelease
    → _clamp_thresh() 限幅

【用户按确认键】
_Menu_HandleShortPress() → EDIT → Flash_Save()
    → osMutexWait(ThreshMutex) → 将 thresh_* 写入 W25Q64 (SPI) → osMutexRelease

【上电恢复】
Flash_Load() → osMutexWait(ThreshMutex) → 从 W25Q64 读出 → 恢复 thresh_* → osMutexRelease

【触发报警】
下次 Alert_Process() → osMutexWait 读新的 thresh_* → 新阈值生效
```

**方向：** 用户操作 → EncoderTask → thresh_* → Flash_Save → W25Q64
                                    → Alert_Process → 新阈值生效

---

#### 流向4：菜单状态 (EncoderTask → DisplayTask)

```
EncoderTask:
    旋转 → 更新 MenuState_t 字段
    按键 → 状态机跳转 (MONITOR→LIST→SUB→EDIT→SUMMARY)
    → osMessagePut(MenuStateQueue) + osSemaphoreRelease(MenuStateSem)
    ↓
DisplayTask:
    osSemaphoreWait(MenuStateSem, 0) → osMessageGet(MenuStateQueue)
    → 解包 → 拷贝到 _disp_menu (本地缓存)
    → switch(_disp_menu.state):
        MONITOR → _Draw_Monitor()
        LIST    → _Draw_MenuList()
        SUB     → _Draw_MenuSub()
        EDIT    → _Draw_MenuEdit()
        SUMMARY → _Draw_MenuSummary()
```

**方向：** 编码器/按键 → EncoderTask → **队列+信号量** → DisplayTask → OLED

---

## 6. 任务间依赖关系

### 6.1 初始化依赖（错峰 delay 解决）

```
启动顺序：
1. main() → 硬件初始化（所有 GPIO/UART/SPI/I2C/TIM 都准备好）
2. osKernelStart() → 3 个任务同时就绪
3. EncoderTask（最高优先级）→ Menu_Init() → 立即完成
4. DisplayTask（Normal）→ osDelay(200) → 等 200ms
5. SensorTask（Normal）→ osDelay(100) → 等 100ms → Flash_Load()
```

**为什么这个顺序？**
- EncoderTask 最先完成：用户可能立即要操作编码器
- DisplayTask 等 200ms：确保 OLED 初始化完成（main 里已调 OLED_Init）
- SensorTask 等 100ms + Flash_Load()：恢复阈值后再开始采集

### 6.2 数据依赖（队列 + 互斥量 双重保障）

```
数据更新路径：

SensorTask 采集 → 填充 static SensorData_t _sensor_data
    → osMessagePut(SensorDataQueue) + osSemaphoreRelease(SensorDataSem)
    → DisplayTask 解包 → 拷贝到 _disp_sensor → OLED 显示
    → Alert_Process(&_sensor_data) 读 const 指针做报警判断

EncoderTask 调阈值
    → ThreshMutex 保护 → 写 thresh_*
    → Flash_Save() 持久化（也用 Mutex 保护读）
    → 下次 Alert_Process() 读新阈值生效

长按 2s 清报警
    → EncoderTask 调 Alert_Clear()
    → 改 alarm_active = 0 + 关蜂鸣器
    → 发 AlarmStateQueue 通知 DisplayTask
```

---

## 7. 关键问题解答

### 7.1 什么时候用队列，什么时候用互斥量？

| 场景 | 机制 | 原因 |
|:---|:---|:---|
| 传感器数据跨任务 | 队列 + 信号量 | 数据量大（12B 结构体），且 DisplayTask 需要"按节奏"消费 |
| 报警状态跨任务 | 队列 + 信号量 | SensorTask 写完报警状态 → 需要通知 DisplayTask 立即刷新 |
| 菜单状态跨任务 | 队列 + 信号量 | EncoderTask 频繁发状态变更 → DisplayTask 按 500ms 周期消费 |
| 阈值变量保护 | 互斥量 | 多任务读写同一组变量，需要原子性保护 |
| 同任务内部 | 直接传参 | 如 Alert_Process 接收 const SensorData_t* 指针，无需锁 |

### 7.2 阈值变量为什么仍用 volatile？

阈值变量 `thresh_*` / `hysteresis_*` 仍是 `volatile` 全局变量，因为它们被多任务读写：

```c
// app_threshold.c
volatile int16_t thresh_temp_high = DEFAULT_TEMP_HIGH;

// 没有 volatile（错误！）
// EncoderTask 写 thresh_temp_high = 300;
// Alert_Process 读 if (thresh_temp_high > 250) — 编译器可能缓存旧值

// 加 volatile（正确！）
// 每次访问都读内存，不优化缓存
```

**volatile 保证：** 每次访问都读内存，不优化缓存。配合 `ThreshMutex` 保证原子性。

### 7.3 队列深度为什么是 2？

3 个队列的深度都是 2。因为：
- SensorTask 每 2 秒发一次，DisplayTask 每 0.5 秒收一次 → 最多积压 1 条
- EncoderTask 发得勤（10ms），但 DisplayTask 每 0.5 秒收 → 深度 2 足够
- 队列满时直接丢弃旧数据（非阻塞发送）→ 不阻塞发送方

---

## 8. 为什么 3 个任务就够了？

### 8.1 可能的分法（错误的）

```
❌ SensorTask：采集传感器
❌ DisplayTask：显示 OLED
❌ AlertTask：报警判断   ← 多余！
❌ MenuTask：菜单操作
❌ FlashTask：Flash 存储
```

**问题：** 5 个任务，每个都要 256 words 栈，调度开销大。

### 8.2 实际的分法（正确的）

```
✅ SensorTask：采集传感器 + 报警判断（合并）
   - 原因：报警判断依赖最新传感器数据，刚采集完就判断，无并发风险

✅ DisplayTask：显示 OLED
   - 原因：通过 3 个消息队列消费数据，纯消费

✅ EncoderTask：编码器 + 菜单 + Flash 存储（合并）
   - 原因：用户操作才触发，低频
```

**工程师思维：**
- **不是任务越多越好**，而是**越少越安全**
- 能合并的任务就合并（减少锁、减少上下文切换）
- 每个任务职责单一，但可以包含多个子功能

---

## 9. 本课要点回顾

1. **任务模板**：`for(;;) { 业务(); osDelay(时间); }`
2. **错峰启动**：任务开头 `osDelay` 避免饿死，初始化顺序有讲究
3. **IPC 三重机制**：消息队列(结构化数据) + 二值信号量(通知) + 互斥量(阈值保护)
4. **3 个队列**：SensorDataQueue(12B) / AlarmStateQueue(2B) / MenuStateQueue(8B)
5. **3 个信号量**：一一对应 3 个队列，实现生产者-消费者模式
6. **1 个互斥量**：ThreshMutex 保护阈值变量原子读写
7. **数据编码**：都用整数存，显示时再除系数
8. **任务合并**：SensorTask 兼任 Alert_Process，省栈+省调度开销

---

## 下一课预告

**第三课：Modbus RTU 协议栈 — 从 RS485 到 CRC16**
- modbus.c 的收发流程拆解
- RS485 半双工切换时序
- CRC16 两种实现对比
- 双重超时机制的工程考量


操作系统层
应用层
硬件驱动层
更底层......