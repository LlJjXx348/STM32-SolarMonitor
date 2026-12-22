#ifndef __FLASH_STORE_H
#define __FLASH_STORE_H

#include "sys.h"

/* 阈值存储页：STM32F103C8T6 的 64KB Flash 最后一页（1KB 一页） */
#define FLASH_START_ADDR    0x0801F000U

/* 存储布局：+0 温度阈值(u16) | +2 电压阈值高16位 | +4 电压阈值低16位 | +6 电流阈值(u16) */
void FLASH_W(u32 add, u16 dat, u16 dat2, u16 dat3);
u16  FLASH_R(u32 add);
void FLASH_WriteHalfWord(u32 add, u16 dat);

/* 把 Sensorthreshold 保存到 Flash（内容没变时直接跳过，避免反复擦写磨损 Flash） */
void Threshold_Save(void);

/* 上电从 Flash 读取阈值，数据无效则恢复默认值并写回 */
void Threshold_Load(void);

#endif
