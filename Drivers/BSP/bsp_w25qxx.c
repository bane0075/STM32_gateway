/*
 * bsp_w25qxx.c
 *
 * W25Q64 标准 SPI NOR Flash 驱动实现
 *
 * ============================================================
 * 【教学总览】
 *
 * W25Q64 是一个 8MB 的 SPI Flash 芯片。
 * 通过 4 条线跟 STM32 连接：SCK, MOSI, MISO, CS。
 * 每次操作都是一段固定的"时序"：
 *
 *   1. CS 拉低  → 告诉芯片"我要跟你说话了"
 *   2. 发命令    → 用 SPI 发 1 个字节，告诉芯片要干什么
 *   3. 发地址    → 发 3 个字节，告诉芯片操作哪个位置
 *   4. 发/收数据 → 按命令类型，收发数据
 *   5. CS 拉高  → "话说完了，你休息吧"
 *
 * 这里的关键是：SPI 是 全双工 的！
 * 你在发送的同时，也在接收。
 * 所以读数据的时候，必须同时发点东西"推时钟"——
 * 芯片每收到一个时钟，就吐出一个字节。
 * 我们发 0xFF（dummy byte），芯片就吐一个字节出来。
 *
 * 实现分层：
 *   SPI_TransmitByte()    → 1 字节发送 + 接收（底层）
 *   W25Q_Write/Read/Erase → 拼命令+地址+数据（中层，供上层调）
 * ============================================================
 */

#include "bsp_w25qxx.h"
#include "spi.h"         /* 声明了 hspi1, MX_SPI1_Init() */
#include <string.h>      /* memcpy */

/* ============================================================
 * 内部辅助函数（static，不对外暴露）
 *
 * 放在这里是因为：
 *   - 上层（app_flash）不需要关心 SPI 收发细节
 *   - 这些函数只在本文件内部使用
 * ============================================================ */

/* 声明 SPI 句柄（来自 spi.c） */
extern SPI_HandleTypeDef hspi1;

/* ============================================================
 * SPI_SendByte() — SPI 收发 1 个字节
 *
 * 【教学：为什么发送和接收是同一个函数？】
 *
 * SPI 是"全双工同步串行接口"：
 *   - "同步"：有 SCK 时钟线，时钟每跳一次，收发 1 位
 *   - "全双工"：MOSI 和 MISO 是独立的线
 *     → 发 1 位的同时，可以收 1 位
 *
 * 所以每次你发 1 个字节，芯片也同时回了 1 个字节。
 * 想读 1 字节数据，你必须发 1 个字节来推时钟。
 * 发什么都不重要（通常发 0xFF 或 0x00），
 * 芯片只看时钟，不管主机发的是什么。
 *
 * 参数:
 *   byte → 要发送的字节
 * 返回：
 *   收到的字节
 * ============================================================ */
static uint8_t SPI_SendByte(uint8_t byte)
{
    uint8_t recv;

    /* HAL_SPI_TransmitReceive：同时发和收，一次完成 */
    HAL_SPI_TransmitReceive(&hspi1, &byte, &recv, 1, 100);

    return recv;
}

/* ============================================================
 * W25Q_WaitBusy() — 等待芯片不忙
 *
 * 【教学：为什么写完/擦完要等？】
 *
 * W25Q64 内部有一个"状态寄存器"（Status Register），
 * 它的 Bit0 叫 WIP（Write In Progress）。
 *   WIP = 1 → 芯片正在执行写/擦操作，不响应新命令
 *   WIP = 0 → 芯片空闲，可以接受新命令
 *
 * 发完 Write Enable → 擦扇区 → 芯片内部擦 ~60ms
 * 发完 Write Enable → 写页 → 芯片内部写 ~0.7ms
 *
 * 在这段时间里，你不能发下一条写/擦命令，否则会失败。
 * 所以我们轮询状态寄存器，等 WIP=0 才继续。
 * ============================================================ */
static void W25Q_WaitBusy(void)
{
    uint8_t status;

    uint32_t timeout = HAL_GetTick() + 1000; /* 【防死机】超时阈值 1000ms */
    W25Q_CS_LOW();
    SPI_SendByte(CMD_READ_STATUS);   /* 发"读状态寄存器"命令 */
    do {
        status = SPI_SendByte(DUMMY_BYTE);  /* 一直读，直到 WIP=0 */
        if (HAL_GetTick() > timeout) break; /* 超时强制退出 */
    } while (status & 0x01);                 /* Bit0 = WIP */
    W25Q_CS_HIGH();
}


/* ============================================================
 * W25Q_WriteEnable() — 写使能
 *
 * 【教学：为什么每次写/擦前都要发 CMD_WRITE_ENABLE？】
 *
 * 这是 W25Q64 的安全机制：
 *   每次上电后，写使能锁存器（WEL）是关闭的。
 *   你必须先发 0x06，芯片才允许你写/擦。
 *   一旦你执行了一次写或擦操作，芯片会自动清掉 WEL 位，
 *   下次再写/擦之前必须重新发 0x06。
 *
 * 也就是说：每次 W25Q_SectorErase() 和 W25Q_Write() 内部，
 * 第一步都是 W25Q_WriteEnable()。
 * 这不是浪费，而是芯片的强制要求。
 * ============================================================ */
static void W25Q_WriteEnable(void)
{
    W25Q_CS_LOW();
    SPI_SendByte(CMD_WRITE_ENABLE);
    W25Q_CS_HIGH();
}

/* ============================================================
 * 公开接口 — 5 个基础函数
 * ============================================================ */

/**
 * W25Q_Init() — 初始化
 *
 * 其实就是拉高 CS，让芯片处于非选中状态。
 * CubeMX 已经配好了 SPI 硬件，MX_SPI1_Init() 已经在 main 里调过了。
 * 这里就什么都不做，或者只拉高 CS 确保状态。
 */
void W25Q_Init(void)
{
    W25Q_CS_HIGH();  /* CS 默认高，不选中 Flash */
}

/**
 * W25Q_ReadID() — 读芯片 JEDEC ID
 *
 * 【教学：为什么上电要先读 ID？】
 *
 * 读 ID 是验证 SPI 通信是否正常的最简单方法：
 *   1. CS 拉低
 *   2. 发 0x9F（读 JEDEC ID 命令）
 *   3. 连续发 3 个 dummy 字节（每次同时收 1 字节，共 3 字节）
 *   4. CS 拉高
 *   5. 把 3 字节拼成一个 uint32_t
 *
 * 如果读回来是 0xEF4017，说明：
 *   - SPI 接线正确
 *   - 芯片供电正常
 *   - 通信速率没问题
 *   - 芯片型号是 W25Q64
 *
 * 如果不是，就得检查接线。
 */
uint32_t W25Q_ReadID(void)
{
    uint32_t id = 0;
    uint8_t b1, b2, b3;

    W25Q_CS_LOW();
    SPI_SendByte(CMD_JEDEC_ID);          /* 发命令 0x9F */
    b1 = SPI_SendByte(DUMMY_BYTE);       /* 收第 1 字节 = 制造商 ID（0xEF = Winbond） */
    b2 = SPI_SendByte(DUMMY_BYTE);       /* 收第 2 字节 = 存储器类型（0x40） */
    b3 = SPI_SendByte(DUMMY_BYTE);       /* 收第 3 字节 = 容量（0x17 = 8MB） */
    W25Q_CS_HIGH();

    id = ((uint32_t)b1 << 16) | ((uint32_t)b2 << 8) | b3;
    return id;
}

/**
 * W25Q_SectorErase() — 擦除一个扇区（4KB）
 *
 * 【教学：完整的擦除流程】
 *
 * 一次扇区擦的完整时序：
 *
 *   CS低 → 发 0x06 (Write Enable) → CS高  ← 使能写
 *   CS低 → 发 0x20 + 地址3字节 → CS高     ← 发擦命令
 *   轮询状态寄存器，等 WIP=0              ← 等擦完（~60ms）
 *
 * 注意：
 *   地址可以是扇区的任何一个字节地址。
 *   比如扇区 0 的范围是 0x000000~0x000FFF，
 *   你擦 0x000000、0x000123、0x000ABC 效果都一样，
 *   都会擦掉整个 4KB。
 */
void W25Q_SectorErase(uint32_t addr)
{
    /* 第 1 步：写使能 */
    W25Q_WriteEnable();

    /* 第 2 步：发擦命令 */
    W25Q_CS_LOW();
    SPI_SendByte(CMD_SECTOR_ERASE);              /* 发命令 */
    SPI_SendByte((addr >> 16) & 0xFF);           /* 地址高8位 */
    SPI_SendByte((addr >> 8)  & 0xFF);           /* 地址中8位 */
    SPI_SendByte(addr        & 0xFF);            /* 地址低8位 */
    W25Q_CS_HIGH();

    /* 第 3 步：等擦完 */
    W25Q_WaitBusy();
}

/**
 * W25Q_Write() — 写入数据（自动跨页处理）
 *
 * 【教学：为什么需要"跨页处理"？】
 *
 * W25Q64 的写命令（Page Program, 0x02）一次最多写 256 字节，
 * 而且不能跨页——也就是说，如果一页从 0x000100 开始、到 0x0001FF 结束，
 * 你不能从 0x0001F0 开始写 20 个字节，因为超出的部分就跑到 0x000200（下一页）了。
 *
 * 所以如果数据跨页了，必须分两次写：
 *   第 1 次：写到当前页结束
 *   第 2 次：从下一页开头继续写
 *
 * 这个函数自动处理了这件事。
 */
void W25Q_Write(uint8_t *buf, uint32_t addr, uint16_t len)
{
    uint16_t first_page_bytes;  /* 当前页剩余空间 */
    uint16_t remain = len;      /* 还剩多少字节要写 */
    uint32_t cur_addr = addr;   /* 当前写地址 */

    /* 第 1 步：写前必须先擦扇区 —— 调用者负责 */
    /* 注意：这里不擦，因为擦很慢，调用者应该按需擦 */

    while (remain > 0)
    {
        /* 当前页剩余 = 256 - (地址在页内的偏移) */
        first_page_bytes = W25Q_PAGE_SIZE - (cur_addr % W25Q_PAGE_SIZE);
        if (first_page_bytes > remain)
            first_page_bytes = remain;  /* 最后一次，不满一页 */

        /* 写使能 */
        W25Q_WriteEnable();

        /* 发写命令 + 地址 */
        W25Q_CS_LOW();
        SPI_SendByte(CMD_PAGE_PROGRAM);
        SPI_SendByte((cur_addr >> 16) & 0xFF);
        SPI_SendByte((cur_addr >> 8)  & 0xFF);
        SPI_SendByte(cur_addr & 0xFF);

        /* 发数据 */
        for (uint16_t i = 0; i < first_page_bytes; i++)
        {
            SPI_SendByte(buf[i]);
        }
        W25Q_CS_HIGH();

        /* 等写完 */
        W25Q_WaitBusy();

        /* 更新指针，准备下一页 */
        cur_addr += first_page_bytes;
        buf += first_page_bytes;
        remain -= first_page_bytes;
    }
}

/**
 * W25Q_Read() — 从 Flash 读数据
 *
 * 【教学：读数据比写简单多了】
 *
 * 读命令 (CMD_READ_DATA, 0x03) 的时序：
 *
 *   CS低 → 发 0x03 + 3 字节地址 → 连续发 dummy 收数据 → CS高
 *
 * 读不需要写使能，不需要擦，随时可读。
 * 读无限次，寿命不减少（只读不磨损）。
 *
 * 注意：读的时候，必须多发 dummy 字节来推时钟，
 * 芯片每收到 8 个时钟，就吐 1 个字节出来。
 */
void W25Q_Read(uint8_t *buf, uint32_t addr, uint16_t len)
{
    W25Q_CS_LOW();
    SPI_SendByte(CMD_READ_DATA);
    SPI_SendByte((addr >> 16) & 0xFF);
    SPI_SendByte((addr >> 8)  & 0xFF);
    SPI_SendByte(addr & 0xFF);

    for (uint16_t i = 0; i < len; i++)
    {
        buf[i] = SPI_SendByte(DUMMY_BYTE);  /* 发 dummy，收数据 */
    }
    W25Q_CS_HIGH();
}
