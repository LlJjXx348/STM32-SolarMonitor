#ifndef __VOLTAGE_H
#define __VOLTAGE_H

#include "sys.h"
#include "Modules.h"

/************************** 光伏采集硬件参数 **************************/
#define VREF            3.3f        /* ADC 参考电压 */
#define ADC_RESOLUTION  4095.0f     /* 12 位 ADC 满量程 */
#define SENSE_RESISTOR  10.0f       /* 电流采样电阻（Ω） */
#define VOLT_DIV_RATIO  5.0f        /* 电压传感器模块分压比 1:5 */

void PV_Collect_Init(void);
void PV_Collect_Params(void);

#endif
