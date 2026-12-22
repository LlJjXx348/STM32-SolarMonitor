#include "delay.h"

static uint32_t s_cycles_per_us = 72U;

/**
  * @brief  延时初始化：打开 DWT 周期计数器用于微秒级延时
  * @note   原工程的 delay.c 直接改写 SysTick，会抢走 HAL 的 1ms 心跳（HAL_Delay 卡死），
  *         这里改用 Cortex-M3 内核的 DWT->CYCCNT，不再碰 SysTick。
  */
void delay_init(uint8_t sysclk_mhz)
{
    (void)sysclk_mhz;
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0U;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    s_cycles_per_us = SystemCoreClock / 1000000U;
}

/**
  * @brief  微秒级阻塞延时（DS18B20 时序、ADC 采样间隔用）
  */
void delay_us(uint32_t nus)
{
    uint32_t start = DWT->CYCCNT;
    uint32_t ticks = nus * s_cycles_per_us;
    while ((DWT->CYCCNT - start) < ticks)
    {
        __NOP();
    }
}

/**
  * @brief  毫秒级阻塞延时（基于 HAL SysTick 1ms 心跳）
  */
void delay_ms(uint16_t nms)
{
    HAL_Delay(nms);
}

/**
  * @brief  获取系统毫秒计数（上电后开始累加，约 49.7 天回绕）
  */
uint32_t delay_get_tick(void)
{
    return HAL_GetTick();
}
