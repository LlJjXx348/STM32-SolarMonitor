#ifndef __KEY_H
#define __KEY_H

#include "sys.h"

/* 四个轻触按键：PB12~PB15，按下为低电平（内部上拉） */
#define KEY1_GPIO_PIN   GPIO_PIN_12
#define KEY2_GPIO_PIN   GPIO_PIN_13
#define KEY3_GPIO_PIN   GPIO_PIN_14
#define KEY4_GPIO_PIN   GPIO_PIN_15
#define KEY_PORT        GPIOB

#define KEY1            HAL_GPIO_ReadPin(KEY_PORT, KEY1_GPIO_PIN)
#define KEY2            HAL_GPIO_ReadPin(KEY_PORT, KEY2_GPIO_PIN)
#define KEY3            HAL_GPIO_ReadPin(KEY_PORT, KEY3_GPIO_PIN)
#define KEY4            HAL_GPIO_ReadPin(KEY_PORT, KEY4_GPIO_PIN)

/* 按键阈值（单位 ms，在 TIM2 1ms 中断里计数） */
#define KEY_DELAY_TIME                  10      /* 消抖时间 */
#define KEY_LONG_TIME                   1000    /* 长按阈值 */
#define KEY_Continue_TIME               500
#define KEY_Continue_Trigger_TIME       5

/* 按键码 */
#define KEY1_Short      1
#define KEY1_Long       11
#define KEY2_Short      2
#define KEY2_Long       22
#define KEY3_Short      3
#define KEY3_Long       33
#define KEY4_Short      4
#define KEY4_Long       44

extern u8 KeyNum;

void Key_Init(void);
void Key_scan(void);

#endif
