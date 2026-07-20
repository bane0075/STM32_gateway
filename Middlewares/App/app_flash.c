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
 * _pack() — 把全局阈值变量打包到 Flash 结构体
 *
 * 【教学：为什么手动一个个赋值，而不是 memcpy?】
 *   - 变量顺序固定，以后增减字段不会错乱
 *   - 编译器不会在结构体里塞 padding（对齐填充）
 *   - 可读性好，一眼看出哪个索引对应哪个阈值
 */
static void _pack(FlashData_t *d)
{
    d->magic      = FLASH_MAGIC;
    d->data[0]    = (uint16_t)thresh_temp_high;
    d->data[1]    = (uint16_t)thresh_temp_low;
    d->data[2]    = (uint16_t)thresh_humid_high;
    d->data[3]    = (uint16_t)thresh_humid_low;
    d->data[4]    = (uint16_t)thresh_light_high;
    d->data[5]    = (uint16_t)thresh_light_low;
    d->data[6]    = (uint16_t)thresh_alarm_delay;
    d->data[7]    = (uint16_t)thresh_buzzer_len;
    d->data[8]    = 0;                         /* 预留 */
    d->data[9]    = (uint16_t)hysteresis_temp;
    d->data[10]   = (uint16_t)hysteresis_humid;
    d->data[11]   = (uint16_t)hysteresis_light;
}

/*
 * _unpack() — 反向：从 Flash 结构体恢复到全局阈值变量
 */
static void _unpack(const FlashData_t *d)
{
    thresh_temp_high     = (int16_t)d->data[0];
    thresh_temp_low      = (int16_t)d->data[1];
    thresh_humid_high    = (int16_t)d->data[2];
    thresh_humid_low     = (int16_t)d->data[3];
    thresh_light_high    = (int16_t)d->data[4];
    thresh_light_low     = (int16_t)d->data[5];
    thresh_alarm_delay    = (int16_t)d->data[6];
    thresh_buzzer_len     = (int16_t)d->data[7];
    hysteresis_temp      = (int16_t)d->data[9];
    hysteresis_humid     = (int16_t)d->data[10];
    hysteresis_light     = (int16_t)d->data[11];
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
