#ifndef __LED_H
#define __LED_H

#include "sys.h"

/* 板载 LED：PB0，低电平点亮（与 MX_GPIO_Init 中的配置一致） */
#define LED_GPIO_PORT   GPIOB
#define LED_GPIO_PIN    GPIO_PIN_0

void LED_Init(void);
void LED_Toggle(void);
void LED_On(void);
void LED_Off(void);
void LED_Twinkle(void);

#endif
