# HC-SR04 超声波测距模块驱动

## 模块概述

基于 STM32F103C8T6 的 HC-SR04 超声波测距驱动，采用**普通 Input Capture + 中断方式**，通过 TIM3 输入捕获测量 Echo 脉宽，计算距离。提供一站式报警 API `HCSR04_AlarmProcess()`，支持传入最小/最大报警距离。

---

## 硬件连接

| 信号 | STM32 引脚 | 方向 | 说明 |
|:---|:---|:---:|:---|
| Trig | PB0 | 输出 | GPIO 推挽输出，发送 10μs 触发脉冲 |
| Echo | PA6 | 输入 | TIM3_CH1 输入捕获，测量回波脉宽 |
| VCC | 5V | 供电 | 必须接 5V（3.3V 驱动能力不足） |
| GND | GND | 地 | 共地 |

---

## 软件架构

```
┌─────────────────────────────────────────────────────┐
│                    main.c                            │
│  while(1) {                                         │
│      HCSR04_AlarmProcess(20.0f, 30.0f);  ← 一站式   │
│      HAL_Delay(100);                                │
│  }                                                  │
└──────────────────────┬──────────────────────────────┘
                       │ 调用
                       ▼
┌─────────────────────────────────────────────────────┐
│               bsp_hcsr04.c/h                        │
│                                                     │
│  HCSR04_Init()                                      │
│    ├─ 配置 PB0 为推挽输出 (Trig)                     │
│    ├─ HAL_TIM_IC_Start_IT(CH1)  ← 启动 CH1 中断    │
│    └─ HAL_TIM_IC_Start_IT(CH2)  ← 启动 CH2 中断    │
│                                                     │
│  HCSR04_AlarmProcess(min_cm, max_cm)                │
│    ├─ HCSR04_GetDistance() → 内部测距               │
│    ├─ dist >= min_cm && dist <= max_cm?             │
│    │  ├─ 是 → printf + LED亮                        │
│    │  └─ 否 → 不printf + LED灭                      │
│    └─ return                                         │
│                                                     │
│  HCSR04_OnCapture(rise, fall)  ← 中断回调设置标志   │
└──────────────────────┬──────────────────────────────┘
                       │ 中断回调
                       ▼
┌─────────────────────────────────────────────────────┐
│            stm32f1xx_it.c                           │
│                                                     │
│  TIM3_IRQHandler()                                  │
│    └─ HAL_TIM_IRQHandler(&htim3)                    │
│                                                     │
│  HAL_TIM_IC_CaptureCallback(htim)                   │
│    ├─ rise = HAL_TIM_ReadCapturedValue(CH1)         │
│    ├─ fall = HAL_TIM_ReadCapturedValue(CH2)         │
│    └─ HCSR04_OnCapture(rise, fall)                  │
└─────────────────────────────────────────────────────┘
```

---

## TIM3 配置

| 参数 | 值 | 说明 |
|:---|:---|:---|
| 时钟源 | Internal (72MHz) | APB1 Timer Clock = 72MHz |
| Prescaler | 71 | 72MHz / 72 = **1MHz**, 1 tick = 1μs |
| Period | 65535 | 最大脉宽 65.5ms |
| CH1 | Input Capture direct, Rising | 捕获 Echo 上升沿 |
| CH2 | Input Capture indirect, Falling | 捕获 Echo 下降沿 |
| NVIC | TIM3_IRQn, Priority 0,0 | 中断使能 |

---

## 中断调用链

```
HC-SR04 Echo (PA6)
    │
    ├─ 上升沿 → TIM3 CH1 捕获 → CC1 中断
    │
    └─ 下降沿 → TIM3 CH2 捕获 → CC2 中断
         │
         ▼
    TIM3_IRQHandler()                    [stm32f1xx_it.c]
      → HAL_TIM_IRQHandler(&htim3)
        → HAL_TIM_IC_CaptureCallback()   [stm32f1xx_it.c]
          → HCSR04_OnCapture(rise, fall) [bsp_hcsr04.c]
            → _pulse_width = fall - rise
            → _capture_valid = 1          ← 通知 GetDistance()
```

---

## 距离计算公式

```
脉宽 (μs) = CCR2 - CCR1

距离 (cm) = 脉宽 (μs) / 58
```

**推导**：
- 声速 ≈ 340m/s = 0.034cm/μs
- 往返距离 = 声速 × 脉宽 / 2
- 距离 (cm) = 0.034 × 脉宽 / 2 = 脉宽 / 58.8 ≈ 脉宽 / 58

---

## API 接口

| 函数 | 参数 | 返回值 | 说明 |
|:---|:---|:---|:---|
| `HCSR04_Init()` | 无 | 无 | 初始化 GPIO + 启动 TIM3 中断 |
| `HCSR04_GetDistance()` | 无 | `float` (cm) | 一键测距，返回距离。-1=超时(50ms)，-2=溢出 |
| `HCSR04_GetPulseWidth()` | 无 | `uint32_t` (μs) | 获取原始脉宽 |
| `HCSR04_IsMeasuring()` | 无 | `uint8_t` | 1=正在测量，0=空闲 |
| `HCSR04_OnCapture(rise, fall)` | rise, fall | 无 | 中断回调（内部调用，外部不要直接调） |
| `HCSR04_AlarmProcess(min_cm, max_cm)` | min_cm, max_cm | 无 | 一站式报警：范围内打印+亮 LED，范围外不打印+灭 LED |

---

## 踩坑记录

| 问题 | 原因 | 解决 |
|:---|:---|:---|
| 中断回调不触发 | 缺少 `TIM3_IRQHandler` | 在 stm32f1xx_it.c 中添加 |
| CH2 中断不触发 | PWM Input 模式下 CH2 需手动启 | 调用 `HAL_TIM_IC_Start_IT(CH2)` |
| PWM Input 模式不稳定 | TIM3 Slave Mode Reset 在 F103 上行为异常 | 改用普通 IC + 中断方式 |
| distance_test 用 TIM1 能用 | TIM1 (APB2) 和 TIM3 (APB1) 时钟树不同 | 确认定时器实际时钟频率 |
| PC13 LED 状态不确定 | CubeMX 配成开漏+默认高，蓝 Pill 无外接上拉 | 改为推挽输出+默认低 |
| 最大报警距离 `max_cm` 无效 | if 中硬编码 400.0f 上限 | 改为 `dist > 0.0f && dist >= min_cm && dist <= max_cm` |
| main.c 传参笔误 `max=3` | `HCSR04_AlarmProcess(20.0f, 3.0f)` | 修正为 `(20.0f, 30.0f)` |

---

## 依赖文件

| 文件 | 说明 |
|:---|:---|
| `bsp_hcsr04.c/h` | 本驱动 |
| `bsp_delay.c/h` | delay_us() / delay_ms() |
| `tim.h` | htim3 句柄声明 |
| `gpio.h` | HAL_GPIO_WritePin |
| `stm32f1xx_it.c` | TIM3_IRQHandler + CaptureCallback |