#ifndef __APP_FLASH_H
#define __APP_FLASH_H

#include <stdint.h>

/*
 * app_flash.h — 阈值掉电保存接口
 *
 * 提供 3 个函数（调用者不需要关心 SPI 或 Flash 细节）：
 *   Flash_Load()   上电调一次，从 Flash 恢复阈值到 RAM
 *   Flash_Save()   用户确认修改后调，把当前阈值写入 Flash
 *   Flash_Reset()  恢复出厂，擦除 Flash + RAM 回默认值
 */

void Flash_Load(void);
void Flash_Save(void);
void Flash_Reset(void);

#endif
