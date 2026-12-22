#include "flash_store.h"
#include "Modules.h"

/* 上一次成功写入 Flash 的内容，用于判断是否需要真的擦写 */
static uint8_t  s_cache_valid = 0;
static uint16_t s_cache_temp  = 0;
static uint32_t s_cache_volt  = 0;
static uint16_t s_cache_curr  = 0;

static uint8_t Flash_ErasePage(u32 add)
{
    FLASH_EraseInitTypeDef erase = {0};
    uint32_t page_error = 0;

    erase.TypeErase = FLASH_TYPEERASE_PAGES;
    erase.PageAddress = add;
    erase.NbPages = 1;

    if (HAL_FLASHEx_Erase(&erase, &page_error) != HAL_OK)
    {
        return 1;
    }
    return 0;
}

/* 向已擦除的 Flash 地址写入一个 16 位半字 */
void FLASH_WriteHalfWord(u32 add, u16 dat)
{
    HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD, add, dat);
    while (__HAL_FLASH_GET_FLAG(FLASH_FLAG_BSY))
    {
    }
}

/**
  * @brief  擦除阈值页并写入 3 个 16 位数据（对应原工程 FLASH_W）
  */
void FLASH_W(u32 add, u16 dat, u16 dat2, u16 dat3)
{
    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_PGERR | FLASH_FLAG_WRPERR);
    if (Flash_ErasePage(add) == 0)
    {
        FLASH_WriteHalfWord(add, dat);
        FLASH_WriteHalfWord(add + 2, dat2);
        FLASH_WriteHalfWord(add + 4, dat3);
    }
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_PGERR | FLASH_FLAG_WRPERR);
    HAL_FLASH_Lock();
}

/* 直接按地址读取一个 16 位半字 */
u16 FLASH_R(u32 add)
{
    return *(volatile u16 *)add;
}

static uint32_t Float_To_Bits(float value)
{
    union
    {
        float f;
        uint32_t u;
    } conv;
    conv.f = value;
    return conv.u;
}

static float Bits_To_Float(uint32_t bits)
{
    union
    {
        float f;
        uint32_t u;
    } conv;
    conv.u = bits;
    return conv.f;
}

/**
  * @brief  保存当前阈值到 Flash
  * @note   原工程在 AutoControl() 里每个主循环都擦写一次 Flash，会很快拖慢程序并耗尽 Flash 寿命。
  *         这里改为“有变化才写”，逻辑完全等价。
  */
void Threshold_Save(void)
{
    uint16_t temp = (uint16_t)Sensorthreshold.tempValue;
    uint32_t volt = Float_To_Bits(Sensorthreshold.pv_voltageValue);
    uint16_t curr = (uint16_t)Sensorthreshold.pv_currentValue;
    uint16_t volt_high = (uint16_t)(volt >> 16);
    uint16_t volt_low  = (uint16_t)(volt & 0xFFFFU);

    if (s_cache_valid && temp == s_cache_temp && volt == s_cache_volt && curr == s_cache_curr)
    {
        return;
    }

    FLASH_W(FLASH_START_ADDR, temp, volt_high, volt_low);
    HAL_FLASH_Unlock();
    FLASH_WriteHalfWord(FLASH_START_ADDR + 6, curr);
    HAL_FLASH_Lock();

    s_cache_temp = temp;
    s_cache_volt = volt;
    s_cache_curr = curr;
    s_cache_valid = 1;
}

/**
  * @brief  上电加载阈值，非法/空白 Flash 恢复默认值（温度30℃，电压3.0V，电流30mA）
  */
void Threshold_Load(void)
{
    uint16_t temp = FLASH_R(FLASH_START_ADDR);
    uint16_t volt_high = FLASH_R(FLASH_START_ADDR + 2);
    uint16_t volt_low  = FLASH_R(FLASH_START_ADDR + 4);
    uint16_t curr = FLASH_R(FLASH_START_ADDR + 6);
    float volt = Bits_To_Float(((uint32_t)volt_high << 16) | volt_low);

    Sensorthreshold.tempValue = (float)temp;
    Sensorthreshold.pv_voltageValue = volt;
    Sensorthreshold.pv_currentValue = curr;

    /* 注意用 !(a>=b && a<=c) 的写法，Flash 全 0xFF 时 volt 为 NaN 也能判成非法 */
    if (!(temp >= 20 && temp <= 50) ||
        !(volt >= 1.0f && volt <= 5.0f) ||
        !(curr >= 10 && curr <= 70))
    {
        Sensorthreshold.tempValue = 30.0f;
        Sensorthreshold.pv_voltageValue = 3.0f;
        Sensorthreshold.pv_currentValue = 30.0f;
        s_cache_valid = 0;      /* 强制写回默认值 */
        Threshold_Save();
    }
    else
    {
        s_cache_temp = temp;
        s_cache_volt = Float_To_Bits(volt);
        s_cache_curr = curr;
        s_cache_valid = 1;
    }
}
