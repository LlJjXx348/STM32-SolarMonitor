#ifndef __VOICE_H
#define __VOICE_H

#include "sys.h"

/* ================= VC-02 离线语音（USART1：PA9=TX，PA10=RX，9600 8N1） =================
 * 硬板固定把 VC-02 接在 PA9/PA10，因此语音改用 USART1 接收。
 * VC-02 平台配置的串口输出帧：AA 55 <命令号 01~0F>
 *
 * 01 自动模式          02 手动模式
 * 03 打开继电器        04 关闭继电器
 * 05 打开蜂鸣器        06 关闭蜂鸣器
 * 07 打开灯光          08 关闭灯光
 * 09 全部关闭
 * 0A 温度阈值调高      0B 温度阈值调低
 * 0C 电压阈值调高      0D 电压阈值调低
 * 0E 电流阈值调高      0F 电流阈值调低
 */

void Voice_Init(void);

/* USART1 接收中断里调用：逐字节喂入帧解析状态机 */
void Voice_RxByte(uint8_t b);

/* 主循环里调用：执行收到的语音命令（改模式/继电器/蜂鸣器/LED/阈值） */
void Voice_Process(void);

#endif
