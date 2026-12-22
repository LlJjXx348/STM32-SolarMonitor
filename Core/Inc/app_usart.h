#ifndef __APP_USART_H
#define __APP_USART_H

#include "sys.h"

/* 语音模块（安信可 VC-02）接在 USART1：PA10=RX(收 VC-02 TX)、PA9=TX(发 VC-02 RX)，9600 8N1
 * 调试日志改到 USART3（PB10=TX，PB11=RX，115200） */
void AppUsart_Start(void);

/* 重新挂上 USART2 的接收中断（USART2 被 HAL_UART_Abort/改波特率后调用） */
void AppUsart2_ReArm(void);

void USART3_SendByte(uint8_t data);
void USART3_SendString(uint8_t *str);

#endif
