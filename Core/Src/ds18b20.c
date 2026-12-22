#include "ds18b20.h"
#include "delay.h"

/*
 * DS18B20 单总线时序说明（PA1）：
 *  - 拉低：PA1 配成推挽输出输出 0；
 *  - 释放：PA1 切回上拉输入，由上拉电阻（模块 4.7k，内部弱上拉兜底）把总线拉高；
 *  - 原代码“释放”时先用推挽输出高电平顶一下总线，会和传感器抢总线，
 *    这里改成直接切输入释放，避免把传感器拉的 0 顶掉。
 */

void DS18B20_Rst(void)
{
	DS18B20_Mode(OUT);      /* 推挽输出 */
	DS18B20_Low;            /* 拉低 DQ */
	delay_us(750);          /* 拉低 480~960us */
	DS18B20_Mode(IN);       /* 释放总线，等待传感器应答 */
	delay_us(15);
}

/* 等待 DS18B20 回应：返回 1 未检测到，返回 0 存在 */
u8 DS18B20_Check(void)
{
	u8 retry = 0;
	DS18B20_Mode(IN);       /* 输入模式，靠上拉拉高 */
	while (HAL_GPIO_ReadPin(DS18B20_GPIO_PORT, DS18B20_GPIO_PIN) && retry < 200)
	{
		retry++;
		delay_us(1);
	}
	if (retry >= 200) return 1;   /* 一直高：没有器件应答 */
	retry = 0;
	while (!HAL_GPIO_ReadPin(DS18B20_GPIO_PORT, DS18B20_GPIO_PIN) && retry < 240)
	{
		retry++;
		delay_us(1);
	}
	if (retry >= 240) return 1;   /* 一直低：总线被拉死 */
	return 0;
}

/* 读一个位：0/1 */
u8 DS18B20_Read_Bit(void)
{
	u8 data;
	DS18B20_Mode(OUT);
	DS18B20_Low;            /* 发起读时隙 */
	delay_us(2);
	DS18B20_Mode(IN);       /* 直接释放，让传感器控制总线 */
	delay_us(10);           /* 在 15us 窗口内采样 */
	data = HAL_GPIO_ReadPin(DS18B20_GPIO_PORT, DS18B20_GPIO_PIN) ? 1 : 0;
	delay_us(55);           /* 补足 60us 时隙 */
	return data;
}

/* 读一个字节（低位先出） */
u8 DS18B20_Read_Byte(void)
{
	u8 i, j, dat;
	dat = 0;
	for (i = 1; i <= 8; i++)
	{
		j = DS18B20_Read_Bit();
		dat = (j << 7) | (dat >> 1);
	}
	return dat;
}

/* 写一个字节（低位先出） */
void DS18B20_Write_Byte(u8 dat)
{
	u8 j;
	for (j = 1; j <= 8; j++)
	{
		DS18B20_Mode(OUT);
		DS18B20_Low;
		if (dat & 0x01)
		{
			/* 写 1：拉低 >1us 后尽快释放，60us 内总线保持高 */
			delay_us(2);
			DS18B20_Mode(IN);
			delay_us(60);
		}
		else
		{
			/* 写 0：整段 60us 都拉低，末尾释放 2us 恢复 */
			delay_us(60);
			DS18B20_Mode(IN);
			delay_us(2);
		}
		dat >>= 1;
	}
}

/* 发起一次温度转换（0xCC 跳过 ROM，0x44 启动转换） */
u8 DS18B20_StartConvert(void)
{
	DS18B20_Rst();
	if (DS18B20_Check()) return 1;     /* 传感器不在线 */
	DS18B20_Write_Byte(0xCC);
	DS18B20_Write_Byte(0x44);
	return 0;
}

/* 原函数保留：只发起转换，不等待 */
void DS18B20_Start(void)
{
	DS18B20_StartConvert();
}

/* 读上一次转换结果，单位 0.1℃（如 235 表示 23.5℃） */
u8 DS18B20_ReadTemp(short *temp)
{
	u8 TL, TH;
	u16 raw;
	s32 v;

	DS18B20_Rst();
	if (DS18B20_Check()) return 1;     /* 传感器不在线 */
	DS18B20_Write_Byte(0xCC);          /* 跳过 ROM */
	DS18B20_Write_Byte(0xBE);          /* 读暂存器 */
	TL = DS18B20_Read_Byte();          /* 温度低字节 */
	TH = DS18B20_Read_Byte();          /* 温度高字节 */

	raw = ((u16)TH << 8) | TL;
	if (raw == 0xFFFF) return 1;       /* 全 1：总线没被器件拉低过，按无传感器处理 */

	v = (s16)raw;                      /* 原始数据是有符号的 12 位补码扩展 */
	*temp = (short)((v * 5) / 8);      /* 0.0625℃ × 10 = ×5/8 → 0.1℃ 单位 */
	return 0;
}

/* 阻塞式读取（备用）：转换 + 等 750ms + 读结果；失败返回 0 */
short DS18B20_Get_Temp(void)
{
	short t = 0;
	if (DS18B20_StartConvert() == 0)
	{
		delay_ms(750);                 /* 12 位分辨率最大转换时间 750ms */
		if (DS18B20_ReadTemp(&t) != 0) t = 0;
	}
	return t;
}

/* 初始化 PA1 并检测传感器：返回 1 不存在，0 存在 */
u8 DS18B20_Init(void)
{
	DS18B20_Mode(OUT);
	DS18B20_High;               /* 空闲高电平 */
	DS18B20_Rst();
	return DS18B20_Check();
}

void DS18B20_Mode(u8 mode)
{
	GPIO_InitTypeDef GPIO_InitStructure = {0};

	GPIO_InitStructure.Pin = DS18B20_GPIO_PIN;
	GPIO_InitStructure.Speed = GPIO_SPEED_FREQ_HIGH;
	if (mode)
	{
		GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
		GPIO_InitStructure.Pull = GPIO_NOPULL;
	}
	else
	{
		GPIO_InitStructure.Mode = GPIO_MODE_INPUT;
		GPIO_InitStructure.Pull = GPIO_PULLUP;   /* 读总线时用内部上拉兜底 */
	}
	HAL_GPIO_Init(DS18B20_GPIO_PORT, &GPIO_InitStructure);
}
