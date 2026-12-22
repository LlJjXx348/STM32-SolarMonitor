#include "led.h"
#include "delay.h"

void LED_Init(void)
{
    HAL_GPIO_WritePin(LED_GPIO_PORT, LED_GPIO_PIN, GPIO_PIN_RESET);
}

void LED_Toggle(void)
{
    GPIO_PinState state = HAL_GPIO_ReadPin(LED_GPIO_PORT, LED_GPIO_PIN);
    HAL_GPIO_WritePin(LED_GPIO_PORT, LED_GPIO_PIN,
                      (state == GPIO_PIN_SET) ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

/* 注意：原工程就是 LED_On() 输出高、LED_Off() 输出低，与硬件“低电平点亮”相反，
   上层 Control_Manager 按原逻辑（LED_Flag=1 调 LED_Off）调用，这里保持原工程行为 */
void LED_On(void)
{
    HAL_GPIO_WritePin(LED_GPIO_PORT, LED_GPIO_PIN, GPIO_PIN_SET);
}

void LED_Off(void)
{
    HAL_GPIO_WritePin(LED_GPIO_PORT, LED_GPIO_PIN, GPIO_PIN_RESET);
}

void LED_Twinkle(void)
{
    LED_On();
    delay_ms(10);
    LED_Off();
}
