#include "app_usart.h"
#include "usart.h"
#include "gizwits_protocol.h"
#include "lan.h"
#include "mqtt_link.h"
#include "voice.h"
#include <stdio.h>

static uint8_t s_rx1_byte = 0;   /* USART1 接收字节（VC-02 语音模块） */
static uint8_t s_rx2_byte = 0;   /* USART2 接收字节（ESP8266 / MQTT 桥） */

/**
  * @brief  启动串口 1（语音）/ 串口 2（ESP8266）的接收中断
  */
void AppUsart_Start(void)
{
    HAL_UART_Receive_IT(&huart1, &s_rx1_byte, 1);
    HAL_UART_Receive_IT(&huart2, &s_rx2_byte, 1);
}

/**
  * @brief  只重新挂 USART2 接收（MQTT 模块自动切换波特率后调用）
  */
void AppUsart2_ReArm(void)
{
    HAL_UART_Receive_IT(&huart2, &s_rx2_byte, 1);
}

/**
  * @brief  串口接收完成回调（每次收到 1 字节触发，处理完立刻重新挂接收）
  */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART1)
    {
        Voice_RxByte(s_rx1_byte);                    /* 硬板 PA9/PA10 固定接 VC-02：语音帧 AA 55 XX */
        HAL_UART_Receive_IT(&huart1, &s_rx1_byte, 1);
    }
    else if (huart->Instance == USART2)
    {
        uint8_t data = s_rx2_byte;
#if USE_MQTT_MODE
        MQTTLink_RxByte(data);                      /* MQTT 桥模式：交给行协议解析器 */
#elif USE_LAN_MODE
        LAN_UartRxByte(data);                       /* 局域网模式：交给 AT 解析器 */
#else
        gizPutData(&data, 1);                       /* 机智云模式：送入环形缓冲区解析 */
#endif
        HAL_UART_Receive_IT(&huart2, &s_rx2_byte, 1);
    }
}

/**
  * @brief  串口错误回调：发生溢出/帧错误后 HAL 会停止接收，这里清除标志并重新挂接收
  */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART1)
    {
        __HAL_UART_CLEAR_OREFLAG(huart);
        HAL_UART_Receive_IT(&huart1, &s_rx1_byte, 1);
    }
    else if (huart->Instance == USART2)
    {
        __HAL_UART_CLEAR_OREFLAG(huart);
        HAL_UART_Receive_IT(&huart2, &s_rx2_byte, 1);
    }
}

void USART3_SendByte(uint8_t data)
{
    HAL_UART_Transmit(&huart3, &data, 1, 100);
}

void USART3_SendString(uint8_t *str)
{
    while (*str != '\0')
    {
        USART3_SendByte(*str++);
    }
    USART3_SendByte('\r');
    USART3_SendByte('\n');
}

/**
  * @brief  printf 重定向到 USART3（PB10=TX，PB11=RX，115200），供日志和调试输出使用
  * @note   USART1(PA9/PA10, 9600) 已固定用于 VC-02 语音，不能再输出调试日志
  *         Keil 工程需勾选 MicroLIB（已在 uvprojx 中开启）
  */
int fputc(int ch, FILE *f)
{
    uint8_t c = (uint8_t)ch;
    (void)f;
    HAL_UART_Transmit(&huart3, &c, 1, 100);
    return ch;
}
