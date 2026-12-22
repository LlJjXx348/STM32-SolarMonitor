#ifndef __DS18B20_H
#define __DS18B20_H

#include "sys.h"

/* DS18B20 数据线 DQ：PA1（外部 4.7k 上拉到 3.3V，模块自带上拉也可） */
#define DS18B20_GPIO_PORT   GPIOA
#define DS18B20_GPIO_PIN    GPIO_PIN_1

#define OUT 1
#define IN  0

#define DS18B20_Low     HAL_GPIO_WritePin(DS18B20_GPIO_PORT, DS18B20_GPIO_PIN, GPIO_PIN_RESET)
#define DS18B20_High    HAL_GPIO_WritePin(DS18B20_GPIO_PORT, DS18B20_GPIO_PIN, GPIO_PIN_SET)

/* 返回值约定：0 = 成功/在线，1 = 传感器无应答 */
u8 DS18B20_Init(void);            /* 上电检测，0=存在 1=不存在 */
u8 DS18B20_StartConvert(void);    /* 发起一次温度转换（0x44） */
u8 DS18B20_ReadTemp(short *temp); /* 读上一次转换结果，单位 0.1℃ */
short DS18B20_Get_Temp(void);     /* 阻塞式：转换+等 750ms+读取，失败返回 0（备用） */

void DS18B20_Start(void);
void DS18B20_Write_Byte(u8 dat);
u8 DS18B20_Read_Byte(void);
u8 DS18B20_Read_Bit(void);
void DS18B20_Mode(u8 mode);
u8 DS18B20_Check(void);
void DS18B20_Rst(void);

#endif
