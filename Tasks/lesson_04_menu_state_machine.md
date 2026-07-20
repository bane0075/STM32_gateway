# 第四课：菜单状态机 — 五态状态机玩转 EC11 编码器

> 项目：my_gateway
> 目标：拆透 app_menu.c，看一个状态机怎么管理三级菜单
> 核心文件：Middlewares/App/app_menu.c (350 行)

---

> **CubeMX 部分**：TIM2 编码器模式配置（PA0=TIM2_CH1, PA1=TIM2_CH2）、PC14 按键（GPIO_Input, Pull-up）
> **你手写的部分**：整个 app_menu.c（350 行状态机逻辑）、app_display.c（390 行显示逻辑）、bsp_encoder.c（37 行底层驱动）、bsp_buzzer.h
>
> **注意**：`Encoder_Init()` 和 `Buzzer_Init()` 已从 `Menu_Init()` 移到 `main.c` 的 USER CODE 区。
> `Menu_Init()` 现在只做状态变量清零 + osDelay，不再涉及硬件初始化。

## 0. 五态状态机全貌

菜单系统一共 5 个状态：

```c
#define MENU_STATE_MONITOR   0  // 监控模式（正常显示）
#define MENU_STATE_LIST      1  // 检测项列表
#define MENU_STATE_SUB       2  // 大/小阈值子项选择
#define MENU_STATE_EDIT      3  // 阈值修改
#define MENU_STATE_SUMMARY   4  // 阈值摘要（5秒自动回监控）
```

状态流转图：

```
        按键(短按)
MONITOR ─────────→ LIST ────────→ SUB ────────→ EDIT ────────→ SUMMARY
  ↑                  旋转滚动      旋转滚动      旋转调值       5秒自动
  │                  选择检测项    选择子项       修改阈值       │
  │──────────────────────────────────────────────────────────────┘
  │                       按键提前退出
  └───────────────────────────────────────────────────────────────
                  长按2s=清报警  长按10s=恢复出厂
```

---

## 1. MenuTask_Run — 主循环

每 10ms 调一次：

```c
void MenuTask_Run(void)
{
    // ① 读编码器变化量
    int32_t new_val = (int32_t)Encoder_GetCount();
    int32_t delta   = new_val - _enc_val;
    _enc_val = new_val;

    // ② 摘要 5 秒自动退出
    if (menu_state == MENU_STATE_SUMMARY)
    {
        if ((osKernelSysTick() - _summary_tick) >= 5000)
            menu_state = MENU_STATE_MONITOR;
    }

    // ③ 旋转处理
    if (delta != 0) _Menu_HandleRotate(delta);

    // ④ 按键边沿检测
    uint8_t btn_now = HAL_GPIO_ReadPin(ENC_BTN_GPIO_Port, ENC_BTN_Pin);

    if (btn_now == 0 && _btn_last == 1)      // 下降沿：按下
        _btn_press_tick = osKernelSysTick();

    if (btn_now == 1 && _btn_last == 0)      // 上升沿：释放
    {
        uint32_t held_ms = osKernelSysTick() - _btn_press_tick;
        if (held_ms < 2000) _Menu_HandleShortPress();
        else                _Menu_HandleLongPress(held_ms);
    }
    _btn_last = btn_now;

    // ⑤ 状态变更后发队列通知 DisplayTask
    _Menu_SendState();
}
```

核心：读编码器算 delta → 摘要超时检测 → 旋转处理 → 按键边沿检测 → 发队列通知。

**注意**：每次状态变更后都调用 `_Menu_SendState()`，通过 `MenuStateQueue` + `MenuStateSem` 通知 DisplayTask。

---

## 2. 旋转处理 — 3 种状态 3 种行为

```c
static void _Menu_HandleRotate(int32_t delta)
{
    switch (menu_state)
    {
    case MENU_STATE_LIST:
        // 旋转 = 滚动检测项
        if (delta < 0)  menu_scroll++;
        else            menu_scroll--;
        // 限幅
        if (menu_scroll < 0)  menu_scroll = 0;
        if (menu_scroll >= MENU_ITEM_COUNT) menu_scroll = MENU_ITEM_COUNT - 1;
        menu_item = (uint8_t)menu_scroll;
        break;

    case MENU_STATE_SUB:
        // 旋转 = 滚动子项（High/Low/Hyst）
        uint8_t cnt = _get_sub_count(menu_item);
        if (delta < 0)  menu_sub++;
        else            menu_sub--;
        if (menu_sub >= cnt)
            menu_sub = (delta < 0) ? (cnt - 1) : 0;
        break;

    case MENU_STATE_EDIT:
        // 旋转 = 修改阈值
        volatile int16_t *p = _get_thresh_ptr();
        *p += (delta < 0) ? -1 : 1;
        _clamp_thresh(p);
        break;
    }
}
```

状态机精髓：同一输入（旋转），3 种状态 → 3 种不同的行为。

---

## 3. 按键处理 — 边沿检测 + 短按/长按

为什么用"释放沿"判断？因为短按长按的区别在持续时长，必须等松开才知道按了多久。

### 短按 — 状态前进

```c
static void _Menu_HandleShortPress(void)
{
    switch (menu_state)
    {
    case MENU_STATE_SUMMARY: menu_state = MENU_STATE_MONITOR; break;
    case MENU_STATE_MONITOR: menu_state = MENU_STATE_LIST; menu_scroll = 0; break;
    case MENU_STATE_LIST:    menu_state = MENU_STATE_SUB;  menu_sub = 0;   break;
    case MENU_STATE_SUB:     menu_state = MENU_STATE_EDIT;                  break;
    case MENU_STATE_EDIT:
        Flash_Save();        // 关键：修改完保存到 Flash
        menu_state = MENU_STATE_SUMMARY;
        _summary_tick = osKernelSysTick();
        break;
    }
}
```

5 个状态串链：MONITOR → LIST → SUB → EDIT → SUMMARY → MONITOR。
在 EDIT 按确认 → 调 Flash_Save() → 进 SUMMARY。

### 长按 — 清报警 / 恢复出厂

```c
static void _Menu_HandleLongPress(uint32_t held_ms)
{
    if (held_ms < 10000) {
        Alert_Clear();                     // 2~10s: 清报警
        menu_state = MENU_STATE_MONITOR;
    } else {
        Flash_Reset();                     // >=10s: 恢复出厂
        menu_state = MENU_STATE_MONITOR;
    }
}
```

---

## 4. 阈值范围查表

```c
static const ThreshRange _thresh_range[MENU_ITEM_COUNT][MENU_SUB_COUNT_MAX] = {
    /* TEMP   */ { {-400,1000}, {-400,500}, {0,200} },
    /* HUMID  */ { {0,1000},    {0,500},    {0,200} },
    /* LIGHT  */ { {0,10000},   {0,5000},   {0,200} },
    /* ALARM  */ { {1,100},     {1,100},    {0,0}   },
    /* BUZZER */ { {1,50},      {1,50},     {0,0}   },
};
```

加新项只加一行，比 if-else 链清晰得多。

限幅（防御式编程）：

```c
static void _clamp_thresh(volatile int16_t *p)
{
    int16_t lo = _thresh_range[menu_item][menu_sub].min;
    int16_t hi = _thresh_range[menu_item][menu_sub].max;
    if (*p < lo) *p = lo;
    if (*p > hi) *p = hi;
}
```

---

## 5. 与显示层解耦 — 通过队列通信

```
app_menu.c     →  写 menu_state / menu_item / menu_sub / menu_scroll
                →  osMessagePut(MenuStateQueue) + osSemaphoreRelease(MenuStateSem)
                ↓
app_display.c  →  osSemaphoreWait(MenuStateSem, 0) → osMessageGet(MenuStateQueue)
                →  解包 → 更新 menu_state/item/sub/scroll
                →  switch(menu_state) 选择绘制函数
```

menu 只管状态怎么变，display 只管状态怎么画。真低耦合。

队列结构体（8 字节）：

```c
typedef struct {
    uint8_t state;    // MENU_STATE_MONITOR 等
    uint8_t item;     // MENU_ITEM_TEMP 等
    uint8_t sub;      // MENU_SUB_HIGH 等
    uint8_t reserved; // 对齐填充
    int16_t scroll;   // 列表滚动偏移
} MenuState_t;
```

---

## 6. 阈值指针查表

```c
static volatile int16_t *_get_thresh_ptr(void)
{
    if (menu_item == MENU_ITEM_TEMP)
    {
        switch (menu_sub)
        {
            case MENU_SUB_HIGH:       return &thresh_temp_high;
            case MENU_SUB_LOW:        return &thresh_temp_low;
            case MENU_SUB_HYSTERESIS: return &hysteresis_temp;
        }
    }
    else if (menu_item == MENU_ITEM_HUMID)
    {
        switch (menu_sub)
        {
            case MENU_SUB_HIGH:       return &thresh_humid_high;
            case MENU_SUB_LOW:        return &thresh_humid_low;
            case MENU_SUB_HYSTERESIS: return &hysteresis_humid;
        }
    }
    // ... 光照/报警延时/蜂鸣时长同理
}
```

配合 app_display.c 中的 `_sub_info` 查找表（直接存指针 + 单位字符串），显示层无需任何 if-else：

```c
static const SubItemInfo _sub_info[MENU_ITEM_COUNT][MENU_SUB_COUNT_MAX] = {
    { { &thresh_temp_high,   "C"   },
      { &thresh_temp_low,    "C"   },
      { &hysteresis_temp,    "C"   } },
    { { &thresh_humid_high,  "%"   },
      { &thresh_humid_low,   "%"   },
      { &hysteresis_humid,   "%"   } },
    // ...
};
```

---

## 本课要点回顾

1. 菜单是经典状态机：5 个状态 + 短按驱动状态前进
2. 同一旋转，不同状态不同行为（上下文相关）
3. 按键用"释放沿"判定短/长按
4. 阈值范围用二维表，加新项只加一行
5. EDIT 确认后 Flash_Save → SUMMARY 自动 5 秒退出
6. menu 和 display 通过 **MenuStateQueue + MenuStateSem** 解耦
7. 阈值指针和显示单位都用查找表，消除重复 if-switch

---

## 下一课预告

**第五课：报警检测与回差机制 — app_alert.c 的工程防抖思维**
- 三种报警模式 OFF/LIMIT/SOLID
- 回差防止阈值附近抖动
- 光照度单位转换的坑