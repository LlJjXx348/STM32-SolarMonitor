#include "app_main.h"
#include "main.h"
#include "tim.h"
#include "usart.h"
#include "adc.h"
#include "gpio.h"
#include "delay.h"
#include "led.h"
#include "beep.h"
#include "relay.h"
#include "key.h"
#include "oled.h"
#include "Modules.h"
#include "voltage.h"
#include "ds18b20.h"
#include "flash_store.h"
#include "app_usart.h"
#include "lan.h"
#include "mqtt_link.h"
#include "gizwits_product.h"
#include "voice.h"
#include "gizwits_protocol.h"
#include <string.h>
#include <stdio.h>

/* 按键编号（短按，对应 Key_scan 里赋给 KeyNum 的值） */
#define KEY_1       1
#define KEY_2       2
#define KEY_3       3
#define KEY_4       4
#define KEY_Long1   11

/* 全局状态（gizwits_product.c 里也有 extern 引用） */
uint8_t mode = AUTO_MODE;           /* 1=自动 2=手动 3=设置 */
uint8_t count_m = 1;                /* 手动模式菜单页码 */
uint8_t count_s = 1;                /* 设置模式菜单页码 */
uint8_t is_secondary_menu = 0;      /* 二级菜单标志（预留） */
uint8_t secondary_pos = 1;
uint8_t secondary_type = 0;
uint8_t last_mode = 0;              /* 上一次模式，用于切换时清屏重绘 */

extern unsigned char p[16];         /* "XX.XC" 温度字符串，定义在 Modules.c */

/* ============================== 自动模式界面 ============================== */
static void OLED_autoPage1(void)
{
    OLED_ShowChinese(0,0,0,16,1);       /* 温 */
    OLED_ShowChinese(16,0,1,16,1);      /* 度 */
    OLED_ShowChar(32,0,':',16,1);

    OLED_ShowChinese(0,16,2,16,1);      /* 电 */
    OLED_ShowChinese(16,16,3,16,1);     /* 压 */
    OLED_ShowChar(32,16,':',16,1);

    OLED_ShowChinese(0,32,2,16,1);      /* 电 */
    OLED_ShowChinese(16,32,4,16,1);     /* 流 */
    OLED_ShowChar(32,32,':',16,1);

    OLED_ShowChinese(0,48,5,16,1);      /* 功 */
    OLED_ShowChinese(16,48,6,16,1);     /* 率 */
    OLED_ShowChar(32,48,':',16,1);
}

static void SensorDataDisplay1(void)
{
    SensorScan();
    Update_Display_Parts();

    OLED_autoPage1();
    OLED_ShowString(40,0,(u8*)p,16,1);

    OLED_ShowNum(40,16,displayParts.volt_int,1,16,1);
    OLED_ShowChar(48,16,'.',16,1);
    OLED_ShowNum(56,16,displayParts.volt_dec,VOLT_DEC,16,1);
    OLED_ShowChar(72,16,'V',16,1);

    OLED_ShowNum(40,32,displayParts.curr_int,3,16,1);
    OLED_ShowChar(64,32,'.',16,1);
    OLED_ShowNum(72,32,displayParts.curr_dec,CURR_DEC,16,1);
    OLED_ShowString(88,32,"mA",16,1);

    OLED_ShowNum(40,48,displayParts.power_int,1,16,1);
    OLED_ShowChar(48,48,'.',16,1);
    OLED_ShowNum(56,48,displayParts.power_dec,POWER_DEC,16,1);
    OLED_ShowChar(80,48,'W',16,1);

    OLED_ShowChar(80,0,' ',16,1);       /* 清掉温度后残留字符 */
    OLED_ShowNum(88,0,displayParts.eff_int,1,16,1);
    OLED_ShowChar(96,0,'.',16,1);
    OLED_ShowNum(104,0,displayParts.eff_dec,EFF_DEC,16,1);
    OLED_ShowChar(112,0,'%',16,1);
}

/* ============================== 手动模式界面 ============================== */
static void OLED_manualPage1(void)
{
    OLED_ShowChinese(16,0,23,16,1);     /* 灯 */
    OLED_ShowChinese(32,0,24,16,1);     /* 光 */
    OLED_ShowChar(64,0,':',16,1);

    OLED_ShowChinese(16,16,14,16,1);    /* 蜂 */
    OLED_ShowChinese(32,16,15,16,1);    /* 鸣 */
    OLED_ShowChinese(48,16,16,16,1);    /* 器 */
    OLED_ShowChar(64,16,':',16,1);
}

static void ManualSettingsDisplay1(void)
{
    if(driveData.RELAY_Flag == 1)
    {
        OLED_ShowChinese(96,0,19,16,1);     /* 开 */
    }
    else
    {
        OLED_ShowChinese(96,0,21,16,1);     /* 关 */
    }

    if(driveData.BEEP_Flag == 1)
    {
        OLED_ShowChinese(96,16,19,16,1);
    }
    else
    {
        OLED_ShowChinese(96,16,21,16,1);
    }
}

static void OLED_manualOption(uint8_t num)
{
    switch(num)
    {
        case 1:
            OLED_ShowChar(0,0,'>',16,1);
            OLED_ShowChar(0,16,' ',16,1);
            OLED_ShowChar(0,32,' ',16,1);
            OLED_ShowChar(0,48,' ',16,1);
            break;
        case 2:
            OLED_ShowChar(0,0,' ',16,1);
            OLED_ShowChar(0,16,'>',16,1);
            OLED_ShowChar(0,32,' ',16,1);
            OLED_ShowChar(0,48,' ',16,1);
            break;
        default:
            break;
    }
}

/* ============================== 设置模式界面 ============================== */
static void OLED_settingsPage1(void)
{
    OLED_ShowChinese(16,0,0,16,1);      /* 温 */
    OLED_ShowChinese(32,0,1,16,1);      /* 度 */
    OLED_ShowChinese(48,0,17,16,1);     /* 阈 */
    OLED_ShowChinese(64,0,18,16,1);     /* 值 */
    OLED_ShowChar(80,0,':',16,1);

    OLED_ShowChinese(16,16,2,16,1);     /* 电 */
    OLED_ShowChinese(32,16,3,16,1);     /* 压 */
    OLED_ShowChinese(48,16,17,16,1);
    OLED_ShowChinese(64,16,18,16,1);
    OLED_ShowChar(80,16,':',16,1);

    OLED_ShowChinese(16,32,2,16,1);     /* 电 */
    OLED_ShowChinese(32,32,4,16,1);     /* 流 */
    OLED_ShowChinese(48,32,17,16,1);
    OLED_ShowChinese(64,32,18,16,1);
    OLED_ShowChar(80,32,':',16,1);
}

static void SettingsThresholdDisplay1(void)
{
    OLED_ShowNum(90,0,Sensorthreshold.tempValue,2,16,1);

    uint8_t volt_int = (uint8_t)Sensorthreshold.pv_voltageValue;
    uint8_t volt_dec = (uint8_t)((Sensorthreshold.pv_voltageValue - volt_int) * 10 + 0.5);
    OLED_ShowNum(90,16,volt_int,1,16,1);
    OLED_ShowChar(98,16,'.',16,1);
    OLED_ShowNum(104,16,volt_dec,1,16,1);

    OLED_ShowNum(90,32,Sensorthreshold.pv_currentValue,3,16,1);
}

static void OLED_settingsOption(uint8_t num)
{
    static uint8_t prev_num = 1;

    switch(prev_num)
    {
        case 1: OLED_ShowChar(0,0,' ',16,1); break;
        case 2: OLED_ShowChar(0,16,' ',16,1); break;
        case 3: OLED_ShowChar(0,32,' ',16,1); break;
        case 4: OLED_ShowChar(0,48,' ',16,1); break;
        default: break;
    }
    switch(num)
    {
        case 1:
            OLED_ShowChar(0,0,'>',16,1);
            OLED_ShowChar(0,16,' ',16,1);
            OLED_ShowChar(0,32,' ',16,1);
            OLED_ShowChar(0,48,' ',16,1);
            break;
        case 2:
            OLED_ShowChar(0,0,' ',16,1);
            OLED_ShowChar(0,16,'>',16,1);
            OLED_ShowChar(0,32,' ',16,1);
            OLED_ShowChar(0,48,' ',16,1);
            break;
        case 3:
            OLED_ShowChar(0,0,' ',16,1);
            OLED_ShowChar(0,16,' ',16,1);
            OLED_ShowChar(0,32,'>',16,1);
            OLED_ShowChar(0,48,' ',16,1);
            break;
        case 4:
            OLED_ShowChar(0,0,' ',16,1);
            OLED_ShowChar(0,16,' ',16,1);
            OLED_ShowChar(0,32,' ',16,1);
            OLED_ShowChar(0,48,'>',16,1);
            break;
        default: break;
    }
    prev_num = num;
    OLED_Refresh();
}

/* ============================== 菜单切换 ============================== */
static uint8_t SetManual(void)
{
    if(KeyNum == KEY_2)
    {
        KeyNum = 0;
        count_m++;
        if(count_m > 2)
        {
            OLED_Clear();
            count_m = 1;
        }
    }
    return count_m;
}

static uint8_t SetSelection(void)
{
    if(KeyNum == KEY_2 && is_secondary_menu == 0)
    {
        KeyNum = 0;
        count_s++;
        if(count_s > 3)
        {
            count_s = 1;
        }
    }
    return count_s;
}

/* ============================== 自动控制 ============================== */
static void AutoControl(void)
{
    /* 温度或电压超过阈值 -> 蜂鸣器报警 */
    if((sensorData.temp > Sensorthreshold.tempValue) ||
       (sensorData.pv_voltage > Sensorthreshold.pv_voltageValue))
    {
        driveData.BEEP_Flag = 1;
    }
    else
    {
        driveData.BEEP_Flag = 0;
    }

    /* 电流低于阈值（光照弱）-> LED 亮；否则灭 */
    if(sensorData.pv_current < Sensorthreshold.pv_currentValue)
    {
        driveData.LED_Flag = 0;
    }
    else
    {
        driveData.LED_Flag = 1;
    }

    /* 电压低于阈值 -> 继电器吸合；否则断开 */
    if(sensorData.pv_voltage < Sensorthreshold.pv_voltageValue)
    {
        driveData.RELAY_Flag = 1;
    }
    else
    {
        driveData.RELAY_Flag = 0;
    }

    /* 阈值有变化才真正写 Flash */
    Threshold_Save();
}

/* ============================== 手动控制 ============================== */
static void ManualControl(uint8_t num)
{
    switch(num)
    {
        case 1:     /* 灯光控制 */
            if(KeyNum == KEY_3)
            {
                driveData.RELAY_Flag = 1;
                currentDataPoint.valuerelay = driveData.RELAY_Flag;
                KeyNum = 0;
            }
            if(KeyNum == KEY_4)
            {
                driveData.RELAY_Flag = 0;
                currentDataPoint.valuerelay = driveData.RELAY_Flag;
                KeyNum = 0;
            }
            break;

        case 2:     /* 蜂鸣器控制 */
            if(KeyNum == KEY_3)
            {
                KeyNum = 0;
                if(driveData.BEEP_Flag != 1)
                {
                    driveData.BEEP_Flag = 1;
                    currentDataPoint.valuebeep = driveData.BEEP_Flag;
                }
            }
            if(KeyNum == KEY_4)
            {
                KeyNum = 0;
                if(driveData.BEEP_Flag != 0)
                {
                    driveData.BEEP_Flag = 0;
                    currentDataPoint.valuebeep = driveData.BEEP_Flag;
                }
            }
            break;
        default: break;
    }
}

static void Control_Manager(void)
{
    if(driveData.LED_Flag)
    {
        LED_Off();
    }
    else
    {
        LED_On();
    }

    if(driveData.RELAY_Flag)
    {
        RELAY_ON;
    }
    else
    {
        RELAY_OFF;
    }

    if(driveData.BEEP_Flag)
    {
        BEEP_ON;
    }
    else
    {
        BEEP_OFF;
    }
}

/* ============================== 阈值设置 ============================== */
static void ThresholdSettings(uint8_t num)
{
    switch (num)
    {
        case 1:     /* 温度阈值 20~50℃，步长 1℃ */
            if(KeyNum == KEY_3)
            {
                KeyNum = 0;
                Sensorthreshold.tempValue += 1;
                if(Sensorthreshold.tempValue > 50)
                {
                    Sensorthreshold.tempValue = 20;
                }
                currentDataPoint.valuetemp_value = Sensorthreshold.tempValue;
            }
            else if(KeyNum == KEY_4)
            {
                KeyNum = 0;
                Sensorthreshold.tempValue -= 1;
                if(Sensorthreshold.tempValue < 20)
                {
                    Sensorthreshold.tempValue = 50;
                }
                currentDataPoint.valuetemp_value = Sensorthreshold.tempValue;
            }
            break;

        case 2:     /* 电压阈值 1.0~5.0V，步长 0.5V */
            if(KeyNum == KEY_3)
            {
                KeyNum = 0;
                Sensorthreshold.pv_voltageValue += 0.5f;
                if(Sensorthreshold.pv_voltageValue > 5.0f)
                {
                    Sensorthreshold.pv_voltageValue = 1.0f;
                }
                currentDataPoint.valuevoltageValue = Sensorthreshold.pv_voltageValue;
            }
            else if(KeyNum == KEY_4)
            {
                KeyNum = 0;
                Sensorthreshold.pv_voltageValue -= 0.5f;
                if(Sensorthreshold.pv_voltageValue < 1.0f)
                {
                    Sensorthreshold.pv_voltageValue = 5.0f;
                }
                currentDataPoint.valuevoltageValue = Sensorthreshold.pv_voltageValue;
            }
            break;

        case 3:     /* 电流阈值 10~70mA，步长 5mA */
            if(KeyNum == KEY_3)
            {
                KeyNum = 0;
                Sensorthreshold.pv_currentValue += 5;
                if(Sensorthreshold.pv_currentValue > 70)
                {
                    Sensorthreshold.pv_currentValue = 10;
                }
                currentDataPoint.valuepv_currentValue = Sensorthreshold.pv_currentValue;
            }
            else if(KeyNum == KEY_4)
            {
                KeyNum = 0;
                Sensorthreshold.pv_currentValue -= 5;
                if(Sensorthreshold.pv_currentValue < 10)
                {
                    Sensorthreshold.pv_currentValue = 70;
                }
                currentDataPoint.valuepv_currentValue = Sensorthreshold.pv_currentValue;
            }
            break;
        default: break;
    }
}

#if !USE_LAN_MODE && !USE_MQTT_MODE
/* ============================== 开机配网检测 ============================== */
static void ScanGizwitsMode(void)
{
    static uint8_t key3_flag = 0;
    static uint8_t key4_flag = 0;

    if(!KEY3)
    {
        delay_ms(20);
        if(!KEY3 && key3_flag == 0)
        {
            key3_flag = 1;
            OLED_Clear();
            OLED_ShowChinese(32,16,26,16,1);    /* 热 */
            OLED_ShowChinese(48,16,27,16,1);    /* 点 */
            OLED_ShowChinese(64,16,30,16,1);    /* 配 */
            OLED_ShowChinese(80,16,31,16,1);    /* 网 */
            OLED_Refresh();
            delay_ms(1000);
            gizwitsSetMode(WIFI_SOFTAP_MODE);
        }
    }
    else
    {
        key3_flag = 0;
    }

    if(!KEY4)
    {
        delay_ms(20);
        if(!KEY4 && key4_flag == 0)
        {
            key4_flag = 1;
            OLED_Clear();
            OLED_ShowChinese(32,16,28,16,1);    /* 一 */
            OLED_ShowChinese(48,16,29,16,1);    /* 键 */
            OLED_ShowChinese(64,16,30,16,1);    /* 配 */
            OLED_ShowChinese(80,16,31,16,1);    /* 网 */
            OLED_Refresh();
            delay_ms(1000);
            gizwitsSetMode(WIFI_AIRLINK_MODE);
        }
    }
    else
    {
        key4_flag = 0;
    }
}
#endif /* !USE_LAN_MODE && !USE_MQTT_MODE */

/* ============================== 启动初始化 ============================== */
void App_Init(void)
{
    delay_init(72);
    PV_Collect_Init();          /* ADC 上电校准 */
    LED_Init();
    BEEP_Init();
    BEEP_OFF;
    RELAY_Init();
    Key_Init();
    if(DS18B20_Init() == 0)
        printf("DS18B20 OK\r\n");
    else
        printf("DS18B20 NOT FOUND (PA1)\r\n");
    OLED_Init();
    OLED_Clear();

    delay_ms(100);
    Threshold_Load();           /* 从 Flash 读阈值，非法则恢复默认 */

    /* 启动定时器：TIM2 1ms 扫按键，TIM3 1ms 给机智云计时 */
    HAL_TIM_Base_Start_IT(&htim2);
    HAL_TIM_Base_Start_IT(&htim3);
    Voice_Init();
    AppUsart_Start();           /* 硬板固定接法：USART1(PA9/PA10)=VC-02 语音，USART2=ESP8266 */
    printf("Voice ready (USART1 PA9/PA10 9600, AA 55 XX)\r\n");

    userInit();
#if USE_MQTT_MODE
    MQTTLink_Init();                    /* ESP-01S 烧 MQTT 桥固件：USART2 115200 行协议 */
    printf("Start (MQTT bridge)\n");
#elif USE_LAN_MODE
    LAN_Init();                         /* ESP-01S AT 固件：自建热点 + TCP 服务器 */
    printf("Start (LAN)\n");
#else
    gizwitsInit();
    gizwitsSetMode(WIFI_AIRLINK_MODE);  /* 默认一键配网 */
    delay_ms(200);

    printf("Start \n");
    gizwitsHandle((dataPoint_t *)&currentDataPoint);
    ScanGizwitsMode();
    delay_ms(200);
#endif
}

/* ============================== 主循环 ============================== */
void App_Loop(void)
{
    static uint32_t last_sensor_time = 0;
    static uint32_t last_display_time = 0;

#if USE_MQTT_MODE
    MQTTLink_Loop();                    /* MQTT 桥：解析 ESP 转发指令 + 周期上报 JSON */
#elif USE_LAN_MODE
    LAN_Loop();                         /* 局域网：解析手机指令 + 周期上报遥测 */
#else
    gizwitsHandle((dataPoint_t *)&currentDataPoint);
#endif

    uint32_t current_time = delay_get_tick();

    Voice_Process();            /* 解析 VC-02 语音命令：切换模式/执行器/阈值 */

    /* 每 100ms 扫描一次传感器 */
    if(current_time - last_sensor_time > 100)
    {
        SensorScan();
        Update_Display_Parts();
        last_sensor_time = current_time;
    }

    uint8_t current_key_num = KeyNum;

    if(current_key_num != 0)
    {
        switch(mode)
        {
            case AUTO_MODE:
                if(current_key_num == KEY_1)            /* 短按切到手动 */
                {
                    mode = MANUAL_MODE;
                    count_m = 1;
                    driveData.LED_Flag = 0;
                    driveData.BEEP_Flag = 0;
                    driveData.RELAY_Flag = 0;
                    currentDataPoint.valueled = driveData.LED_Flag;
                    currentDataPoint.valuebeep = driveData.BEEP_Flag;
                    currentDataPoint.valuerelay = driveData.RELAY_Flag;
                    KeyNum = 0;
                }
                else if(current_key_num == KEY_Long1)   /* 长按切到设置 */
                {
                    mode = SETTINGS_MODE;
                    count_s = 1;
                    KeyNum = 0;
                }
                break;

            case MANUAL_MODE:
                if(current_key_num == KEY_1)
                {
                    mode = AUTO_MODE;
                    KeyNum = 0;
                }
                break;

            case SETTINGS_MODE:
                break;
            default: break;
        }
    }

    /* 模式切换：清屏并绘制新菜单标题 */
    if(last_mode != mode)
    {
        OLED_Clear();
        switch(mode)
        {
            case AUTO_MODE:     OLED_autoPage1(); break;
            case MANUAL_MODE:   OLED_manualPage1(); break;
            case SETTINGS_MODE: OLED_settingsPage1(); break;
            default: break;
        }
        OLED_Refresh();
        last_mode = mode;
    }

    switch(mode)
    {
        case AUTO_MODE:
            SensorDataDisplay1();
            AutoControl();
            Control_Manager();
            break;

        case MANUAL_MODE:
        {
            static uint8_t manual_page_initialized = 0;
            static uint8_t last_manual_count = 0;
            static uint8_t last_LED_Flag = 0;
            static uint8_t last_BEEP_Flag = 0;
            static uint8_t force_refresh = 0;

            if(last_mode != mode)
            {
                manual_page_initialized = 0;
                last_manual_count = 0;
                last_LED_Flag = driveData.LED_Flag;
                last_BEEP_Flag = driveData.BEEP_Flag;
                force_refresh = 1;
                count_m = 1;
                driveData.LED_Flag = 0;
                driveData.BEEP_Flag = 0;
                driveData.RELAY_Flag = 0;
                currentDataPoint.valueled = driveData.LED_Flag;
                currentDataPoint.valuebeep = driveData.BEEP_Flag;
                currentDataPoint.valuerelay = driveData.RELAY_Flag;
            }

            uint8_t current_manual_count = SetManual();

            uint8_t need_refresh = 0;
            if(driveData.LED_Flag != last_LED_Flag || driveData.BEEP_Flag != last_BEEP_Flag)
            {
                need_refresh = 1;
                last_LED_Flag = driveData.LED_Flag;
                last_BEEP_Flag = driveData.BEEP_Flag;
            }

            if(!manual_page_initialized || current_manual_count != last_manual_count || need_refresh || force_refresh)
            {
                OLED_manualPage1();
                OLED_manualOption(current_manual_count);
                ManualSettingsDisplay1();
                manual_page_initialized = 1;
                last_manual_count = current_manual_count;
                force_refresh = 0;
                OLED_Refresh();
            }

            if(current_key_num != 0)
            {
                ManualControl(current_manual_count);
                OLED_manualPage1();
                OLED_manualOption(current_manual_count);
                ManualSettingsDisplay1();
                OLED_Refresh();
                KeyNum = 0;
            }

            OLED_manualPage1();
            OLED_manualOption(current_manual_count);
            ManualSettingsDisplay1();

            Control_Manager();
            break;
        }

        case SETTINGS_MODE:
        {
            static uint8_t is_threshold_page_inited = 0;
            uint8_t curr_count_s = SetSelection();

            if(current_key_num != 0)
            {
                if(is_secondary_menu == 1)      /* 二级菜单（预留） */
                {
                    if(current_key_num == KEY_2 || current_key_num == KEY_3 || current_key_num == KEY_4)
                    {
                        OLED_Refresh();
                        KeyNum = 0;
                    }
                    else if(current_key_num == KEY_1)
                    {
                        is_secondary_menu = 0;
                        secondary_pos = 1;
                        OLED_Clear();
                        OLED_settingsPage1();
                        SettingsThresholdDisplay1();
                        OLED_settingsOption(curr_count_s);
                        OLED_Refresh();
                        KeyNum = 0;
                    }
                }
                else                            /* 一级菜单 */
                {
                    if(current_key_num == KEY_3 || current_key_num == KEY_4)
                    {
                        ThresholdSettings(curr_count_s);
                        SettingsThresholdDisplay1();
                        OLED_Refresh();
                        KeyNum = 0;
                    }
                    else if(current_key_num == KEY_1)   /* 返回自动模式并保存阈值 */
                    {
                        mode = AUTO_MODE;
                        is_threshold_page_inited = 0;
                        Threshold_Save();
                        KeyNum = 0;
                    }
                }
            }

            if(is_secondary_menu == 1)
            {
                /* 二级菜单显示（预留） */
            }
            else
            {
                if(curr_count_s >= 1 && curr_count_s <= 4)
                {
                    if(is_threshold_page_inited == 0)
                    {
                        OLED_settingsPage1();
                        is_threshold_page_inited = 1;
                    }
                }
                OLED_settingsOption(curr_count_s);
                SettingsThresholdDisplay1();
            }
            break;
        }
        default: break;
    }

    /* 每 50ms 刷一次屏 */
    if(current_time - last_display_time > 25)
    {
        OLED_Refresh();
        last_display_time = current_time;
    }

    userHandle();
}

/**
  * @brief  定时器更新中断回调：TIM2=按键扫描，TIM3=机智云 1ms 计时
  */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if(htim->Instance == TIM2)
    {
        Key_scan();
    }
    else if(htim->Instance == TIM3)
    {
        gizTimerMs();
    }
}
