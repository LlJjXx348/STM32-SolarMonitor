#ifndef __DELAY_H
#define __DELAY_H

#include "sys.h"

void delay_init(uint8_t sysclk_mhz);
void delay_ms(uint16_t nms);
void delay_us(uint32_t nus);

/* 与原工程 TIM2 1ms 滴答含义一致，直接返回 HAL 的 1ms SysTick 计数 */
uint32_t delay_get_tick(void);

#endif
