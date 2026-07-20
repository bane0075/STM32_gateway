# 第一课：main.c 逐行拆解 — 从上电到 FreeRTOS 调度器启动

> 项目：my_gateway (STM32F103C8T6 + FreeRTOS 边缘工业网关)
> 目标：彻底搞懂"按下复位键到 FreeRTOS 跑起来"中间发生了什么
> 阅读对象：嵌入式软件工程师（你自己，手把手建的工程）

---

## 0. 全局视角：main.c 在干什么？

先看 main() 的骨架（去掉注释，只留核心调用）：

```c
int main(void)
{
  HAL_Init();              // ① 初始化 HAL 库
  SystemClock_Config();    // ② 配置时钟树 → 72MHz
  MX_GPIO_Init();          // ③ 外设初始化开始
  MX_I2C1_Init();
  MX_TIM2_Init();
  MX_USART1_UART_Init();
  MX_USART2_UART_Init();
  MX_SPI1_Init();
  MX_ADC1_Init();          // ④ ADC 初始化（预留/备用）
  Buzzer_Init();           // ⑤ 硬件初始化（USER CODE 区）
  Encoder_Init();          //     全部在调度器启动前完成
  W25Q_Init();
  Display_Init();
  MX_FREERTOS_Init();      // ⑥ 创建 3 个任务 + 队列 + 信号量 + 互斥量
  osKernelStart();         // ⑦ 启动调度器 → 永不返回
  while (1) {}             // ⑧ 走不到这里
}
```

整个流程可以分成 **3 个阶段**：

```
阶段一：硬件就绪    HAL_Init + SystemClock_Config + 外设Init
阶段二：业务初始化  Buzzer/Encoder/W25Q/Display Init
阶段三：交权给OS    MX_FREERTOS_Init + osKernelStart
```

下面逐段拆。

---

## 阶段一：硬件就绪（全为 CubeMX 自动生成）

### ① HAL_Init() — HAL 库自身的初始化

**CubeMX 自动生成，你不需要手写这一行。**
这是 HAL 库的"自举"。它干了 4 件事：

| 做什么 | 为什么 |
|--------|--------|
| 设置 NVIC 优先级分组 | 决定中断抢占规则，FreeRTOS 对这个有要求 |
| 初始化 SysTick | 产生 1ms 中断，给 HAL_GetTick()/HAL_Delay() 用 |
| 清除所有挂起的中断标志 | 防止复位后误触发中断 |
| 初始化 Flash 等待周期 | 72MHz 跑 Flash 必须加等待周期，否则取指出错 |

**一句话总结**：`HAL_Init()` 让"HAL 库能用"——之后你调 `HAL_Delay()`、`HAL_GetTick()` 才有意义。

> ⚠️ 重点：SysTick 在裸机项目里是唯一的时间基准。
> 但本项目用了 FreeRTOS，FreeRTOS 默认用 SysTick 当系统节拍。
> 所以 CubeMX 里另外配了 TIM1 当 HAL 的时基（见 `stm32f1xx_hal_timebase_tim.c`）。
> 这是 FreeRTOS 项目的标准做法：**SysTick 让给 RTOS，HAL 用独立定时器**。

### ② SystemClock_Config() — 时钟树配置

**CubeMX 自动生成，你只需要在 `.ioc` 的 Clock Configuration 页面拖拽到 72MHz。**
这是整个系统的心脏。看代码：

```c
RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;  // 用外部晶振
RCC_OscInitStruct.HSEState       = RCC_HSE_ON;
RCC_OscInitStruct.PLL.PLLState    = RCC_PLL_ON;
RCC_OscInitStruct.PLL.PLLSource   = RCC_PLLSOURCE_HSE;    // PLL 输入 = HSE
RCC_OscInitStruct.PLL.PLLMUL      = RCC_PLL_MUL9;          // ×9
// HSE = 8MHz × 9 = 72MHz → SYSCLK

RCC_ClkInitStruct.SYSCLKSource    = RCC_SYSCLKSOURCE_PLLCLK; // 系统时钟用 PLL
RCC_ClkInitStruct.AHBCLKDivider   = RCC_SYSCLK_DIV1;         // HCLK = 72MHz
RCC_ClkInitStruct.APB1CLKDivider  = RCC_HCLK_DIV2;            // APB1 = 36MHz
RCC_ClkInitStruct.APB2CLKDivider  = RCC_HCLK_DIV1;            // APB2 = 72MHz
```

时钟树图解：

```
HSE 8MHz ──→ PLL ×9 ──→ SYSCLK 72MHz
                          │
              ┌───────────┼───────────┐
              ▼           ▼           ▼
           AHB ÷1     APB1 ÷2     APB2 ÷1
           HCLK      PCLK1        PCLK2
           72MHz      36MHz       72MHz
              │           │           │
           CPU跑72   TIM2~7跑72   TIM1/8跑72
                    (APB1定时器自动×2)
                    USART2/3跑36
                    (APB1外设原速)
```

**为什么 APB1 定时器跑 72MHz？**
APB1 总线限速 36MHz，但定时器有自动×2 补偿，所以 TIM2~TIM7 实际还是 72MHz。
这影响你计算编码器精度、PWM 频率。

**这些参数谁设的？** CubeMX。你在 `.ioc` 里配好，CubeMX 生成 `SystemClock_Config()`。
规则：禁止手改这个函数，想改去 CubeMX。

---

## 阶段二：外设初始化

### ③ 外设初始化顺序

```c
MX_GPIO_Init();       // 必须第一个！别的外设引脚要靠它
MX_I2C1_Init();       // OLED
MX_TIM2_Init();       // 编码器
MX_USART1_UART_Init();// printf / ESP32
MX_USART2_UART_Init();// RS485 / Modbus
MX_SPI1_Init();       // W25Q64
MX_ADC1_Init();       // ADC 预留
```

**为什么 GPIO 必须第一个？**
所有外设的引脚（I2C 的 PB6/PB7、SPI 的 PA5~PA7）都要先配成对应模式。
GPIO 没初始化，后面的外设配了也用不了。

这些函数全是 CubeMX 生成的，在 `gpio.c`、`i2c.c`、`tim.c` 等文件里。
**禁止手改，想改外设去 CubeMX。**

### ④ USER CODE 区：硬件初始化

```c
/* USER CODE BEGIN 2 */
/* 硬件初始化 — 全部在 FreeRTOS 调度器启动前完成 */
Buzzer_Init();      /* 蜂鸣器: PB3 初始化为关闭 */
Encoder_Init();     /* 编码器: TIM2 编码器模式启动 */
W25Q_Init();        /* SPI Flash: W25Q64 CS 拉高 */
Display_Init();     /* OLED: SSD1306 初始化 + 清屏 */
/* USER CODE END 2 */
```

**规范**：所有硬件初始化统一放在这里，不在任务里做。
因为这里还是裸机环境，`HAL_Delay` 安全可用。进了 RTOS 任务后，驱动层不该知道 `osDelay`。

每个 Init 函数内部由各驱动模块自己实现，main.c 只管调用，不关心细节。
例如 `Display_Init()` 在 `app_display.c` 中：
```c
void Display_Init(void)
{
    OLED_Init();     // 发 20 多条命令给 SSD1306
    OLED_Clear();    // 清显存
    OLED_Refresh();  // 刷到屏幕
}
```

---

## 阶段三：交权给操作系统

### ⑤ MX_FREERTOS_Init() — 创建任务 + IPC 对象

看 `freertos.c` 的完整初始化顺序：

```c
void MX_FREERTOS_Init(void) {
  // 1. 互斥量：保护阈值参数（EncoderTask 写，Alert/Display 读）
  osMutexDef(ThreshMutex);
  ThreshMutexHandle = osMutexCreate(osMutex(ThreshMutex));

  // 2. 二值信号量：3 个数据通道的通知机制
  //    SensorDataSem — SensorTask → DisplayTask（传感器数据就绪通知）
  //    MenuStateSem  — EncoderTask → DisplayTask（菜单状态变更通知）
  //    AlarmStateSem — SensorTask → DisplayTask（报警状态变更通知）
  osSemaphoreDef(SensorDataSem);
  SensorDataSemHandle = osSemaphoreCreate(osSemaphore(SensorDataSem), 0);
  osSemaphoreDef(MenuStateSem);
  MenuStateSemHandle = osSemaphoreCreate(osSemaphore(MenuStateSem), 0);
  osSemaphoreDef(AlarmStateSem);
  AlarmStateSemHandle = osSemaphoreCreate(osSemaphore(AlarmStateSem), 0);

  // 3. 消息队列：传递结构体数据，深度 2，防止积压
  osMessageQDef(SensorDataQueue, 2, 12);  // 12B = SensorData_t
  SensorDataQueueHandle = osMessageCreate(osMessageQ(SensorDataQueue), NULL);
  osMessageQDef(MenuStateQueue, 2, 8);    // 8B = MenuState_t
  MenuStateQueueHandle = osMessageCreate(osMessageQ(MenuStateQueue), NULL);
  osMessageQDef(AlarmStateQueue, 2, 2);   // 2B = AlarmState_t
  AlarmStateQueueHandle = osMessageCreate(osMessageQ(AlarmStateQueue), NULL);

  // 4. 线程（任务）
  osThreadDef(SensorTask,   StartSensorTask, osPriorityNormal,      0, 256);
  SensorTaskHandle = osThreadCreate(osThread(SensorTask), NULL);
  osThreadDef(DisplayTask,  StartDisplayTask,  osPriorityNormal,      0, 256);
  DisplayTaskHandle = osThreadCreate(osThread(DisplayTask), NULL);
  osThreadDef(EncoderTask,  StartEncoderTask,  osPriorityAboveNormal, 0, 256);
  EncoderTaskHandle = osThreadCreate(osThread(EncoderTask), NULL);
}
```

这个函数做了 4 件事：互斥量 → 信号量 → 队列 → 线程。注意创建顺序不能乱，因为后续创建可能依赖前面的句柄。

调用 `osThreadCreate()` 后，任务的控制块（TCB）和栈被分配好，进入就绪队列，但还没开始跑。

3 个任务对比：

| 任务 | 优先级 | 栈(words) | 周期 | 干什么 |
|------|:---:|:---:|:---:|------|
| SensorTask | Normal | 256 | 2000ms | 读 Modbus，填充 SensorData_t → 发队列 + 信号量 |
| DisplayTask | Normal | 256 | 500ms | 等待 3 个信号量 → 收队列 → 更新全局变量 → 刷新 OLED |
| EncoderTask | AboveNormal | 256 | 10ms | 读编码器 + 按键检测 → 改阈值 → 发菜单状态队列 |

**为什么编码器优先级最高？**
人手操作要求低延迟。10ms 周期 + 高优先级 → 旋转不丢步、按键不漏检。

### ⑥ osKernelStart() — 启动调度器

```c
osKernelStart();
/* We should never get here as control is now taken by the scheduler */
while (1) { }
```

这一行是"宣判"——裸机结束，RTOS 接管。
`osKernelStart()` 内部：
1. 配置 SysTick 产生 1ms 节拍中断
2. 设置 PendSV 为最低优先级 → 用于任务切换
3. 从就绪队列选最高优先级任务 → 加载它的栈指针 → 跳转

**之后 CPU 永远不会再回到 main 的 while(1)**。
这个 while(1) 是个"兜底保险"：万一调度器配置错误返回了，至少不会跑飞。

---

## 附加：printf 重定向

```c
int fputc(int ch, FILE *f)
{
    HAL_UART_Transmit(&huart1, (uint8_t *)&ch, 1, 100);
    return ch;
}
```

为什么写个 `fputc` 就能用 `printf`？
- 标准 C 库的 `printf` 内部最终调 `fputc` 输出每个字符
- 你把 `fputc` 重定向到 USART1 → printf 自动输出到串口
- 调试时用 ST-Link 或 USB-TTL 接 PA9 就能看到日志

> 工程师视角：这就是"依赖注入"。Keil 的 MicroLIB 不实现 `fputc`，留给用户接管。

---

## 本课要点回顾

1. 上电流程分 3 阶段：硬件就绪 → 业务初始化 → 交权给 OS
2. `HAL_Init` 让 HAL 能用，`SystemClock_Config` 配出 72MHz
3. 外设初始化顺序由 CubeMX 决定，GPIO 必须第一
4. 业务代码只能写在 USER CODE 区
5. `MX_FREERTOS_Init` 不仅创建 3 个任务，还创建 3 个队列 + 3 个信号量 + 1 个互斥量
6. `osKernelStart()` 是裸机→RTOS 的分水岭，之后不再返回 main
7. printf 通过重定向 `fputc` 输出到 USART1

---

## 下一课预告

**第二课：3 个 FreeRTOS 任务的调度关系与 IPC 数据流**
- SensorTask / DisplayTask / EncoderTask 怎么并存
- 队列 + 信号量 + 互斥量三重 IPC 的配合
- 为什么周期是 2000/500/10ms
- 任务间的隐性依赖关系