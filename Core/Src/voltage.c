#include "voltage.h"
#include "delay.h"
#include "adc.h"

/* 单次 ADC 采集：8 次平均滤波，PA0 -> ADC1_IN0 */
static float ADC_ReadOnce(void)
{
    uint32_t adc_sum = 0;
    uint8_t sample_cnt = 0;
    float raw_volt;

    for (uint8_t i = 0; i < 8; i++)
    {
        HAL_ADC_Start(&hadc1);
        if (HAL_ADC_PollForConversion(&hadc1, 10) == HAL_OK)
        {
            adc_sum += HAL_ADC_GetValue(&hadc1);
            sample_cnt++;
        }
        HAL_ADC_Stop(&hadc1);
        delay_us(10);
    }

    if (sample_cnt == 0)
    {
        return 0.0f;
    }

    raw_volt = ((float)(adc_sum / sample_cnt) * VREF) / ADC_RESOLUTION;
    return raw_volt;
}

/* 光伏采集初始化：MX_ADC1_Init 已完成通道/采样时间配置，这里做上电校准 */
void PV_Collect_Init(void)
{
    HAL_ADCEx_Calibration_Start(&hadc1);
}

/* 光伏参数采集：电压、电流、功率 */
void PV_Collect_Params(void)
{
    float volt_raw;
    float curr_raw;
    float sense_volt;

    /* 采集 PA0 原始电压（经 1:5 模块换算回光伏电压） */
    volt_raw = ADC_ReadOnce();
    sensorData.pv_voltage = volt_raw * VOLT_DIV_RATIO;
    if (sensorData.pv_voltage < 0.1f)
    {
        sensorData.pv_voltage = 0.0f;
    }
    if (sensorData.pv_voltage > 5.0f)        /* 保持原工程限幅，避免超出 OLED 显示位数 */
    {
        sensorData.pv_voltage = 5.0f;
    }

    /************************** 电流采集（同一通道，采样电阻 10Ω） **************************/
    curr_raw = ADC_ReadOnce();
    sense_volt = curr_raw * VOLT_DIV_RATIO;
    if (SENSE_RESISTOR > 0.01f)
    {
        sensorData.pv_current = (sense_volt / SENSE_RESISTOR) * 1000.0f;
        if (sensorData.pv_current < 0.5f)
        {
            sensorData.pv_current = 0.0f;
        }
        if (sensorData.pv_current > 100.0f)  /* 上限由 50mA 改为 100mA */
        {
            sensorData.pv_current = 100.0f;
        }
    }

    /************************** 功率计算 **************************/
    sensorData.pv_power = sensorData.pv_voltage * (sensorData.pv_current / 1000.0f);
}
