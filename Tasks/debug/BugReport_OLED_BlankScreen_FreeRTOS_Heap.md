# Bug 报告：OLED 黑屏且系统死机 (FreeRTOS 堆内存溢出)

## 1. Bug 现象
- **硬件**：STM32 + OLED(I2C)
- **表现**：程序烧录后，OLED 屏幕一直黑屏不亮。
- **调试现象**：在 Keil 中全速运行后暂停，发现程序指针停在 `configASSERT( pxQueue );` 处，系统死机，FreeRTOS 调度器停止工作。

## 2. 根本原因
**FreeRTOS 堆内存不足，导致信号量创建失败（返回 NULL），任务调用释放信号量时触发断言死机。**

详细分析：
1. 在 `MX_FREERTOS_Init` 中，创建了多个任务及相关的队列和信号量。
2. 由于 `configTOTAL_HEAP_SIZE` 设置过小，内存分配到一半耗尽，导致 `SensorDataSemHandle` 和 `MenuStateSemHandle` 创建失败，值为 `0x00000000`。
3. 任务开始调度后，某任务调用 `osSemaphoreRelease(SensorDataSemHandle)`。
4. 底层 API `xQueueGenericSend` 接收到 NULL 指针，触发 `configASSERT( pxQueue );`，系统挂起。

## 3. 解决方法
1. 打开 STM32CubeMX 的 `.ioc` 文件。
2. 进入 `Middleware and Software Packs` -> `FREERTOS` -> `Config parameters`。
3. 将 `TOTAL_HEAP_SIZE` 的值改大（例如改为 `16384` 或 `20480`，具体取决于单片机 SRAM 大小）。
4. 重新生成代码、编译并下载，屏幕正常亮起，系统恢复正常调度。

## 4. 经验与教训
1. **RTOS 内存管理**：在使用 FreeRTOS 时，每创建一个任务、队列、信号量都会消耗堆内存。必须根据实际需求预估并设置合理的 `configTOTAL_HEAP_SIZE`。
2. **防御性编程**：在调用 FreeRTOS API 前，应养成检查句柄是否为 NULL 的习惯，避免系统直接死机。
3. **调试技巧**：遇到死机先看 Call Stack，结合 Watch 窗口观察全局句柄变量是否有效，能快速定位内存分配失败的问题。