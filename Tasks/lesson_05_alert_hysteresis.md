# 第五课：报警检测与回差机制 — app_alert.c 的工程防抖思维

> 项目：my_gateway
> 目标：拆透 app_alert.c，看 3 种报警模式 + 回差防抖 + 光照度单位转换
> 核心文件：Middlewares/App/app_alert.c (151 行)

---

> **CubeMX 部分**：无。蜂鸣器 PB3（GPIO_Output），不涉及 CubeMX 新配置
> **你手写的部分**：全部 151 行（报警检测逻辑 + 蜂鸣器驱动 + 清报警接口）

---

## 0. 三种报警模式

定义在 `app_alert.h`：

```c
#define ALARM_MODE_OFF     0   // 在阈值内，不响
#define ALARM_MODE_LIMIT   1   // 越限，断续响（蜂鸣器翻转）
#define ALARM_MODE_SOLID   2   // 设备/数值失效，长响
```

优先级：`SOLID(失效) > LIMIT(越限) > OFF(正常)`。

---

## 1. 报警检测函数 _Alert_Check

### 1.1 传感器失效 → 最高优先级

```c
if (sensor_status == SENSOR_FAIL || sensor_status == SENSOR_INVALID)
{
    alarm_mode   = ALARM_MODE_SOLID;
    alarm_active = 1;
    return;      // 直接 return，不往下做越限判断
}
```

**为什么传感器失效优先级最高？**
失效代表数据不可信，比越限更严重——你宁可在正常值时也报警，也不能在失效时漏报。

### 1.2 越限检测 — 带回差的阈值

```c
int16_t t_high = alarm_active
    ? (thresh_temp_high - hysteresis_temp)    // 已报警 → 阈值降回差
    : thresh_temp_high;                       // 正常 → 阈值不变

int16_t t_low  = alarm_active
    ? (thresh_temp_low  + hysteresis_temp)    // 已报警 → 阈值升回差
    : thresh_temp_low;
```

逻辑图解回差机制：

```
温度阈值: high=300(30.0°C), low=100(10.0°C), 回差=10(1.0°C)

无回差时的问题：
  温度在阈值附近抖动 → 蜂鸣器频繁开关 → 烦人

带回差后的效果：

温度        动作
↑ 305      报警触发 ( > 300)
↓ 296      还在报警 ( > 290 = 300 - 10)
↓ 289      解除报警 ( < 290)

↑ 95       报警触发 ( < 100)
↑ 106      还在报警 ( < 110 = 100 + 10)
↑ 111      解除报警 ( > 110)
```

回差 = 一个"死区"缓冲带。阈值自动内缩：
- 高阈值报警后 → 降回差距离才解除
- 低阈值报警后 → 升回差距离才解除

本项目默认回差：

| 变量 | 值 | 对应物理量 |
|------|:---:|----------|
| `hysteresis_temp` | 10 | 1.0°C |
| `hysteresis_humid` | 20 | 2.0% |
| `hysteresis_light` | 10 | 10 lux |

**为什么温湿度回差比光照度小？**
温湿度变化慢（分钟级），小回差就够了。光照度可能因云层遮挡而快速波动，所以需要更大的回差。

---

## 2. 蜂鸣器驱动

```c
static void _Buzzer_Drive(void)
{
    if (alarm_mode == ALARM_MODE_LIMIT)
        BUZZER_TOGGLE;       // 越限: 每2秒调用一次 → 断续响
    else if (alarm_mode == ALARM_MODE_SOLID)
        BUZZER_ON;           // 失效: 长响
    else
        BUZZER_OFF;          // 正常: 不响
}
```

**为什么 LIMIT 用 TOGGLE 而不是 ON/OFF 交替？**
`Alert_Process()` 在 SensorTask 里每 2 秒调一次（SensorTask 周期 2000ms）。
每次调都 Toggle → 响 2 秒 → 停 2 秒 → 响 2 秒 → ...
等于用任务周期当断续时间基准，省一个定时器。

---

## 3. 光照度单位转换的细节

```c
int32_t l_val = (int32_t)(sensor_light_raw / 1000U);
```

为什么？看三个变量的单位：

| 变量 | 单位 | 含义 | 范围举例 |
|------|:---:|------|:------:|
| `sensor_light_raw` | mlux | R-RS-L30 直接读的原始值（毫勒克斯） | 0~200000 |
| 阈值 `thresh_light_high` | dlux (×10) | 用户界面上设置的阈值 | 800 = 800.0 lux |
| `l_val`（比较值） | dlux (×10) | 对齐到阈值单位 | 120500/1000 = 120 (即 120.0 lux) |

**单位对照：**

```
sensor_light_raw(mlux)  ÷1000  →  dlux(×10)  ←→  thresh_light_*(dlux)

120500 mlux  = 120.5 lux
÷1000  →  120 dlux  (即 120.5 lux，取整匹配阈值单位)
```

如果不做 `sensor_light_raw / 1000` 就直接和阈值比较：
- 阈值设 800（代表 800.0 lux）
- `sensor_light_raw` 读 50000（50 lux）
- 直接比较：50000 > 800 → 触发报警 → **大误报！**

所以必须 `/ 1000` 把 mlux 换算到 dlux 级别，再与阈值比较。

**注意：** 除法会丢失精度（120500 / 1000 = 120，实际是 120.5）。但对于报警阈值场景，0.5 lux 的精度损失完全可以接受。

---

## 4. 报警状态通过队列通知 DisplayTask

```c
static void _Alert_SendState(void)
{
    AlarmState_t data;
    data.active = alarm_active;
    data.mode   = alarm_mode;
    if (osMessagePut(AlarmStateQueueHandle, (uint32_t)&data, 0) == osOK) {
        osSemaphoreRelease(AlarmStateSemHandle);
    }
}
```

`Alert_Process()` 最后调用 `_Alert_SendState()`，将报警状态通过 `AlarmStateQueue` + `AlarmStateSem` 发送给 DisplayTask。

DisplayTask 收到后更新本地 `alarm_active` / `alarm_mode`，在 OLED 上显示 "Status: ALARM!" 或 "Status: NORMAL"。

---

## 5. Alert_Clear — 长按清报警

```c
void Alert_Clear(void)
{
    alarm_active = 0;
    alarm_mode   = ALARM_MODE_OFF;
    BUZZER_OFF;
    _Alert_SendState();   // 通知 DisplayTask 更新显示
}
```

在 MenuTask 长按 2s 时调用（第 4 课讲到的 `_Menu_HandleLongPress`）。
**注意**：清的是报警状态，不是阈值。下次 SensorTask 采集到越限数据，报警会再次触发。

最后调 `_Alert_SendState()`：确保 DisplayTask 立即知道报警已清除，OLED 上更新为 "Status: NORMAL"。

---

## 本课要点回顾

1. 三种报警模式：SOLID（失效/长响）> LIMIT（越限/断续）> OFF（正常）
2. 回差机制：已报警时阈值自动内缩回差距离，避免阈值附近频繁抖动
3. 默认回差：温度 1.0°C，湿度 2.0%，光照 10 lux
4. TOGGLE 利用任务周期（2000ms）当断续时间基准，省一个定时器
5. 光照度不同变量不同单位（mlux / dlux），比较时必须 `/1000` 对齐
6. 报警状态通过 **AlarmStateQueue + AlarmStateSem** 通知 DisplayTask
7. `Alert_Clear()` 最后也要发队列通知，确保 OLED 及时更新

---

## 本阶段教学总结

到此为止你已经学完了 my_gateway 的核心 5 课：

| 课 | 主题 | 核心文件 | 行数 |
|:--:|------|---------|:---:|
| 1 | main.c 启动流程到 FreeRTOS | main.c | 234 |
| 2 | FreeRTOS 3 任务调度与 IPC 数据流 | freertos.c | 235 |
| 3 | Modbus 协议栈与 RS485 | modbus.c | 335 |
| 4 | 菜单状态机与编码器交互 | app_menu.c | 350 |
| 5 | 报警检测与回差机制 | app_alert.c | 151 |

每一课都是**对着你的真实代码**在讲，CubeMX 自动生成的部分已经标注清楚。