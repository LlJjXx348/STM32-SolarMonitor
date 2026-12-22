#ifndef __MODULES_H_
#define __MODULES_H_

#include "sys.h"

#define PV_PANEL_AREA  0.0036f  /* 光伏板面积 0.06m × 0.06m */

/************************** 显示配置（全局统一宏定义） **************************/
#define VOLT_DEC  2
#define CURR_DEC  2
#define POWER_DEC 3
#define TEMP_DEC  1
#define EFF_DEC   1

/* 系统工作模式 */
typedef enum
{
    AUTO_MODE = 1,
    MANUAL_MODE,
    SETTINGS_MODE
} MODE_PAGES;

/* 显示拆分结果 */
typedef struct
{
    uint32_t volt_int;
    uint32_t volt_dec;
    uint32_t curr_int;
    uint32_t curr_dec;
    uint32_t power_int;
    uint32_t power_dec;
    uint32_t temp_int;
    uint32_t temp_dec;
    uint32_t eff_int;
    uint32_t eff_dec;
} DisplayPartsTypeDef;

/* 传感器数据 */
typedef struct
{
    float temp;
    float pv_voltage;
    float pv_current;
    float pv_power;
    float pv_efficiency;
} SensorModules;

/* 传感器阈值 */
typedef struct
{
    float tempValue;
    float pv_voltageValue;
    float pv_currentValue;
} SensorThresholdValue;

/* 驱动器状态 */
typedef struct
{
    uint8_t LED_Flag;
    uint8_t BEEP_Flag;
    uint8_t RELAY_Flag;
} DriveModules;

void Float_To_Int_Dec(float value, uint8_t decimal_len, uint32_t *int_part, uint32_t *dec_part);

extern SensorModules sensorData;
extern SensorThresholdValue Sensorthreshold;
extern DriveModules driveData;
extern DisplayPartsTypeDef displayParts;

void SensorScan(void);
void PV_Collect_Init(void);
void Update_Display_Parts(void);

#endif
