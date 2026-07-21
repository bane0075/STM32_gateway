#include "app_flash.h"
#include "app_threshold.h"
#include "bsp_w25qxx.h"
#include "cmsis_os.h"
#include <string.h>

/*
 * app_flash.c — 阈值掉电保存实现
 *
 * 【教学：为什么需要"打包/解包"？】
 *
 * 你不能直接把 RAM 里的全局变量按位拷贝到 Flash。
 * 因为：
 *   1. 上电时 Flash 全是 0xFF，直接拿来用会得到错误值
 *   2. 写入过程中如果断电，数据是半残的，不能信任
 *   3. 魔法数（magic）是区分"有效数据"和"原始 0xFF"的唯一手段
 *
 * 所以流程是：
 *   写：打包成结构体 → 加上魔法数 → 擦扇区 → 写入
 *   读：读出结构体 → 检查魔法数 → 有效才解包到 RAM
 */

/* W25Q64 扇区 0 存阈值，数据只占 ~28 字节 */
#define FLASH_SECTOR_THRESHOLD    0
#define FLASH_STORE_ADDR          (FLASH_SECTOR_THRESHOLD * 4096)   /* = 0x000000 */
#define FLASH_MAGIC         0xDEADBEEF  /* 魔法数，标记数据有效 */

/* Flash 中的数据结构（紧凑排列，28 字节） */
typedef struct {
    uint32_t magic;             /* 0xDEADBEEF = 有效 */
    uint16_t data[12];          /* 9个阈值 + 3个回差 */
} FlashData_t;

/*
 * _pack() — 把全局阈值结构体打包到 Flash 结构体
 *
 * 【教学：为什么现在可以用 memcpy 了？】
 *   Thresh_t 结构体 = 12 个 int16_t 连续排列，与 FlashData_t.data[12] 布局完全一致。
 *   reserved 字段天然对应 data[8]（永远为 0），不需要手动单独赋值。
 *   结构体无 padding（全部 int16_t），memcpy 安全且更简洁。
 */
static void _pack(FlashData_t *d)
{
    d->magic = FLASH_MAGIC;
    memcpy(d->data, (const void *)&g_thresh, sizeof(g_thresh));
}

/*
 * _unpack() — 反向：从 Flash 结构体恢复到全局阈值结构体
 */
static void _unpack(const FlashData_t *d)
{
    memcpy((void *)&g_thresh, d->data, sizeof(g_thresh));
}

/*
 * Flash_Load() — 上电时从 Flash 加载阈值
 *
 * 流程：
 *   1. 从地址 0 读 28 字节
 *   2. 检查 magic = 0xDEADBEEF?
 *     ├─ 是 → 数据有效，解包到 RAM
 *     └─ 否 → 首次上电或数据损坏，用默认值
 */
void Flash_Load(void)
{
    FlashData_t d;

    W25Q_Read((uint8_t *)&d, FLASH_STORE_ADDR, sizeof(d));

    if (d.magic == FLASH_MAGIC)
    {
        if (osMutexWait(ThreshMutexHandle, 100) == osOK) {
            _unpack(&d);                     /* 恢复阈值 */
            osMutexRelease(ThreshMutexHandle);
        }
    }
    else
    {
        Threshold_Reset();               /* 用默认值 */
    }
}

/*
 * Flash_Save() — 保存当前阈值到 Flash
 *
 * 流程：
 *   1. 打包 RAM 阈值到结构体
 *   2. 擦扇区 0（整个 4KB 变 0xFF）
 *   3. 写 28 字节到地址 0
 *
 * 【教学：为什么每次都要擦？】
 * 因为 Flash 的特性是 1→0 可以，0→1 不行。
 * 如果不擦直接写，原来数据的位置是 0，写不进 1。
 * 擦除让整个扇区全变回 0xFF，才能重新写。
 */
void Flash_Save(void)
{
    FlashData_t d;

    if (osMutexWait(ThreshMutexHandle, 100) == osOK) {
        _pack(&d);
        osMutexRelease(ThreshMutexHandle);
    } else {
        _pack(&d);   /* 加锁失败, 直接打包 volatile 快照 */
    }

    W25Q_SectorErase(FLASH_STORE_ADDR);       /* 擦扇区 */
    W25Q_Write((uint8_t *)&d, FLASH_STORE_ADDR, sizeof(d));
}

/*
 * Flash_Reset() — 恢复出厂设置
 *
 * 擦除 Flash + RAM 阈值恢复默认值。
 * 下次上电读到 0xFFFFFFFF ≠ 0xDEADBEEF，自动走默认值。
 */
void Flash_Reset(void)
{
    W25Q_SectorErase(FLASH_STORE_ADDR);       /* 擦掉数据 */
    Threshold_Reset();                         /* RAM 恢复默认 */
}
