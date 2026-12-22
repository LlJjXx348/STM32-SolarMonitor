#ifndef __RELAY_H
#define __RELAY_H

#include "sys.h"

/* 继电器模块：PB1 接模块 IN（三线：VCC/GND/IN）
 * RELAY_ACTIVE_LOW = 1：低电平触发模块（市面常见的 1 路继电器模块）
 * 如果买到的模块是高电平触发，改成 0 即可。
 */
#define RELAY_ACTIVE_LOW    1

#define RELAY_GPIO_PORT     GPIOB
#define RELAY_GPIO_PIN      GPIO_PIN_1

#if RELAY_ACTIVE_LOW
#define RELAY_ON            HAL_GPIO_WritePin(RELAY_GPIO_PORT, RELAY_GPIO_PIN, GPIO_PIN_RESET)
#define RELAY_OFF           HAL_GPIO_WritePin(RELAY_GPIO_PORT, RELAY_GPIO_PIN, GPIO_PIN_SET)
#else
#define RELAY_ON            HAL_GPIO_WritePin(RELAY_GPIO_PORT, RELAY_GPIO_PIN, GPIO_PIN_SET)
#define RELAY_OFF           HAL_GPIO_WritePin(RELAY_GPIO_PORT, RELAY_GPIO_PIN, GPIO_PIN_RESET)
#endif

void RELAY_Init(void);

#endif
