#ifndef __BEEP_H
#define __BEEP_H

#include "sys.h"

/* 有源蜂鸣器模块：PB8，高电平触发 */
#define BEEP_GPIO_PORT  GPIOB
#define BEEP_GPIO_PIN   GPIO_PIN_8

#define BEEP_ON         HAL_GPIO_WritePin(BEEP_GPIO_PORT, BEEP_GPIO_PIN, GPIO_PIN_SET)
#define BEEP_OFF        HAL_GPIO_WritePin(BEEP_GPIO_PORT, BEEP_GPIO_PIN, GPIO_PIN_RESET)

void BEEP_Init(void);

#endif
