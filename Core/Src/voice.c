#include "voice.h"
#include "Modules.h"
#include "flash_store.h"
#include "gizwits_product.h"
#include <stdio.h>

/* app_main.c 中的全局状态 */
extern uint8_t mode;
extern uint8_t count_m;

/* 帧解析状态机：等待 AA -> 等待 55 -> 取命令号 */
static volatile uint8_t s_rx_state = 0;
static volatile uint8_t s_pending_cmd = 0;

void Voice_Init(void)
{
    s_rx_state = 0;
    s_pending_cmd = 0;
}

void Voice_RxByte(uint8_t b)
{
    switch(s_rx_state)
    {
        case 0:
            if(b == 0xAA)
            {
                s_rx_state = 1;
            }
            break;

        case 1:
            if(b == 0x55)
            {
                s_rx_state = 2;
            }
            else if(b == 0xAA)
            {
                s_rx_state = 1;     /* AA AA 55 也当作一个帧头 */
            }
            else
            {
                s_rx_state = 0;
            }
            break;

        case 2:
            if(b >= 0x01 && b <= 0x0F)
            {
                s_pending_cmd = b;
            }
            /* 命令号位置若又是 AA，继续把它当下一帧的帧头 */
            s_rx_state = (b == 0xAA) ? 1 : 0;
            break;

        default:
            s_rx_state = 0;
            break;
    }
}

/* 把执行器/阈值状态同步到机智云数据点（语音、按键、MQTT 共用一套状态） */
static void Voice_SyncDataPoint(void)
{
    currentDataPoint.valuetemp_value = Sensorthreshold.tempValue;
    currentDataPoint.valuevoltageValue = Sensorthreshold.pv_voltageValue;
    currentDataPoint.valuepv_currentValue = Sensorthreshold.pv_currentValue;
    currentDataPoint.valuerelay = driveData.RELAY_Flag;
    currentDataPoint.valuebeep = driveData.BEEP_Flag;
    currentDataPoint.valueled = driveData.LED_Flag;
}

/* 强制进入手动模式；原本不在手动时，按原有按键/MQTT 逻辑先把三个执行标志清 0 */
static void Voice_EnterManual(void)
{
    if(mode != MANUAL_MODE)
    {
        mode = MANUAL_MODE;
        count_m = 1;
        driveData.LED_Flag = 0;
        driveData.BEEP_Flag = 0;
        driveData.RELAY_Flag = 0;
    }
}

static void Voice_AdjustTemp(int step)
{
    int v = (int)(Sensorthreshold.tempValue + 0.5f) + step;

    if(v < 20) v = 20;
    if(v > 50) v = 50;
    Sensorthreshold.tempValue = (float)v;
    currentDataPoint.valuetemp_value = Sensorthreshold.tempValue;
    Threshold_Save();
}

static void Voice_AdjustVoltage(int step_half_v)
{
    /* 以 0.1V 为单位做整数加减，避免浮点误差 */
    int v10 = (int)(Sensorthreshold.pv_voltageValue * 10.0f + 0.5f) + step_half_v * 5;

    if(v10 < 10) v10 = 10;
    if(v10 > 50) v10 = 50;
    Sensorthreshold.pv_voltageValue = (float)v10 / 10.0f;
    currentDataPoint.valuevoltageValue = Sensorthreshold.pv_voltageValue;
    Threshold_Save();
}

static void Voice_AdjustCurrent(int step_ma)
{
    int v = (int)(Sensorthreshold.pv_currentValue + 0.5f) + step_ma;

    if(v < 10) v = 10;
    if(v > 70) v = 70;
    Sensorthreshold.pv_currentValue = (float)v;
    currentDataPoint.valuepv_currentValue = Sensorthreshold.pv_currentValue;
    Threshold_Save();
}

void Voice_Process(void)
{
    uint8_t cmd = s_pending_cmd;

    if(cmd == 0)
    {
        return;
    }
    s_pending_cmd = 0;

    switch(cmd)
    {
        case 0x01:      /* 自动模式 */
            mode = AUTO_MODE;
            break;

        case 0x02:      /* 手动模式 */
            Voice_EnterManual();
            Voice_SyncDataPoint();
            break;

        case 0x03:      /* 打开继电器（先切手动） */
            Voice_EnterManual();
            driveData.RELAY_Flag = 1;
            Voice_SyncDataPoint();
            break;

        case 0x04:      /* 关闭继电器 */
            Voice_EnterManual();
            driveData.RELAY_Flag = 0;
            Voice_SyncDataPoint();
            break;

        case 0x05:      /* 打开蜂鸣器（先切手动） */
            Voice_EnterManual();
            driveData.BEEP_Flag = 1;
            Voice_SyncDataPoint();
            break;

        case 0x06:      /* 关闭蜂鸣器 */
            Voice_EnterManual();
            driveData.BEEP_Flag = 0;
            Voice_SyncDataPoint();
            break;

        case 0x07:      /* 打开灯光（先切手动） */
            Voice_EnterManual();
            driveData.LED_Flag = 1;
            Voice_SyncDataPoint();
            break;

        case 0x08:      /* 关闭灯光 */
            Voice_EnterManual();
            driveData.LED_Flag = 0;
            Voice_SyncDataPoint();
            break;

        case 0x09:      /* 全部关闭（先切手动，三个标志清 0） */
            Voice_EnterManual();
            driveData.LED_Flag = 0;
            driveData.BEEP_Flag = 0;
            driveData.RELAY_Flag = 0;
            Voice_SyncDataPoint();
            break;

        case 0x0A:      /* 温度阈值调高 +1℃ */
            Voice_AdjustTemp(+1);
            break;

        case 0x0B:      /* 温度阈值调低 -1℃ */
            Voice_AdjustTemp(-1);
            break;

        case 0x0C:      /* 电压阈值调高 +0.5V */
            Voice_AdjustVoltage(+1);
            break;

        case 0x0D:      /* 电压阈值调低 -0.5V */
            Voice_AdjustVoltage(-1);
            break;

        case 0x0E:      /* 电流阈值调高 +5mA */
            Voice_AdjustCurrent(+5);
            break;

        case 0x0F:      /* 电流阈值调低 -5mA */
            Voice_AdjustCurrent(-5);
            break;

        default:
            break;
    }

    printf("Voice cmd: 0x%02X\r\n", (unsigned)cmd);
}
