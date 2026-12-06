// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   1       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.adc"
#include "htd_device.h"
#include "htd_drv_common.h"
#include "htd_drv_gpio.h"

#if (defined(BSP_USING_ADC1) || defined(BSP_USING_ADC2) || defined(BSP_USING_ADC3)) && defined(ADC_CHANNEL_0)
//////////////////////////////////////////////////////////////////////
#define ADC_OBJECT_COUNT                3
#define ADC_VREF_MV                     3300

enum {
#if defined(BSP_USING_ADC1) && defined(ADC1)
    ADC1_INDEX,
#endif
#if defined(BSP_USING_ADC2) && defined(ADC2)
    ADC2_INDEX,
#endif
#if defined(BSP_USING_ADC3) && defined(ADC3)
    ADC3_INDEX,
#endif
    ADC_ENABLE_COUNT,
};

typedef struct {
    ADC_TypeDef* instance;
    uint8_t      vref_ch:1;         // 支持内部 Vref
    uint8_t      vbat_ch:1;         // 支持 VBAT
    uint8_t      vsensor_ch:1;      // 支持温度传感器
} stm32_adc_config_t;

typedef struct {
    htd_adc_handle_t* who;
    uint8_t  reference;             // open 次数
    uint8_t  onoff_reference;       // enable 次数
    uint8_t  resolution;            // 生效的位宽
    uint32_t awd_channel;
    void (*awd_notify_handle)(void);
} stm32_adc_info_t;

typedef struct {
    ADC_HandleTypeDef handle;       // 必须放在最前面
    const stm32_adc_config_t* p_config;
    stm32_adc_info_t* p_info;
} stm32_adc_object_t;
static stm32_adc_object_t m_adc_objects[ADC_OBJECT_COUNT];


//////////////////////////////////////////////////////////////////////
// @brief 配置项：把公共位宽转成硬件可用的位宽（STM32 多数系列固定 12 位）
static uint8_t stm32_adc_resolution_get(htd_adc_resolution_t resolution)
{
    if (resolution >= HTD_ADC_RESOLUTION_12BITS) {
        return 12;
    }
    if (resolution >= HTD_ADC_RESOLUTION_10BITS) {
        return 10;
    }
    if (resolution >= HTD_ADC_RESOLUTION_8BITS) {
        return 8;
    }
    return 6;
}

// @brief 位宽对应的满量程值
static uint32_t stm32_adc_resolution_mask_get(uint8_t bits)
{
    return ((1u << bits) - 1u);
}

// @brief 采样周期 → HAL 采样时间
static uint32_t stm32_adc_samplingtime_get(htd_adc_oversample_t oversample)
{
#if defined(ADC_SAMPLETIME_239CYCLES_5)
    uint32_t max_time = ADC_SAMPLETIME_239CYCLES_5;
#elif defined(ADC_SAMPLETIME_240CYCLES)
    uint32_t max_time = ADC_SAMPLETIME_240CYCLES;
#elif defined(ADC_SAMPLETIME_181CYCLES_5)
    uint32_t max_time = ADC_SAMPLETIME_181CYCLES_5;
#else
    uint32_t max_time = 7;      // 兜底，少量系列的枚举值较小
#endif
    switch (oversample) {
    #if defined(ADC_SAMPLETIME_3CYCLES_5)
        case HTD_ADC_OVERSAMPLE_2X:     return ADC_SAMPLETIME_3CYCLES_5;
    #endif
    #if defined(ADC_SAMPLETIME_5CYCLES_5)
        case HTD_ADC_OVERSAMPLE_4X:     return ADC_SAMPLETIME_5CYCLES_5;
    #endif
    #if defined(ADC_SAMPLETIME_7CYCLES_5)
        case HTD_ADC_OVERSAMPLE_8X:     return ADC_SAMPLETIME_7CYCLES_5;
    #endif
    #if defined(ADC_SAMPLETIME_13CYCLES_5)
        case HTD_ADC_OVERSAMPLE_16X:    return ADC_SAMPLETIME_13CYCLES_5;
    #endif
    #if defined(ADC_SAMPLETIME_28CYCLES_5)
        case HTD_ADC_OVERSAMPLE_32X:    return ADC_SAMPLETIME_28CYCLES_5;
    #endif
    #if defined(ADC_SAMPLETIME_41CYCLES_5)
        case HTD_ADC_OVERSAMPLE_64X:    return ADC_SAMPLETIME_41CYCLES_5;
    #endif
    #if defined(ADC_SAMPLETIME_71CYCLES_5)
        case HTD_ADC_OVERSAMPLE_128X:   return ADC_SAMPLETIME_71CYCLES_5;
    #endif
    #if defined(ADC_SAMPLETIME_144CYCLES)
        case HTD_ADC_OVERSAMPLE_192X:   return ADC_SAMPLETIME_144CYCLES;
    #endif
        default: break;
    }
    return max_time;
}

// @brief 引脚 → ADC 通道（STM32 常规映射：PA0..7 / PB0..1 / PC0..5）
static uint32_t stm32_adc_pin2channel(pin_num_t pin_num)
{
    static const pin_num_t pin_table[16] = {
        PIN_NUM_GET(A, 0), PIN_NUM_GET(A, 1), PIN_NUM_GET(A, 2), PIN_NUM_GET(A, 3),
        PIN_NUM_GET(A, 4), PIN_NUM_GET(A, 5), PIN_NUM_GET(A, 6), PIN_NUM_GET(A, 7),
        PIN_NUM_GET(B, 0), PIN_NUM_GET(B, 1), PIN_NUM_GET(C, 0), PIN_NUM_GET(C, 1),
        PIN_NUM_GET(C, 2), PIN_NUM_GET(C, 3), PIN_NUM_GET(C, 4), PIN_NUM_GET(C, 5),
    };
    static const uint32_t ch_table[16] = {
        ADC_CHANNEL_0,  ADC_CHANNEL_1,  ADC_CHANNEL_2,  ADC_CHANNEL_3,
        ADC_CHANNEL_4,  ADC_CHANNEL_5,  ADC_CHANNEL_6,  ADC_CHANNEL_7,
        ADC_CHANNEL_8,  ADC_CHANNEL_9,  ADC_CHANNEL_10, ADC_CHANNEL_11,
        ADC_CHANNEL_12, ADC_CHANNEL_13, ADC_CHANNEL_14, ADC_CHANNEL_15,
    };
    for (uint32_t i=0; i<ARRAY_COUNT(pin_table); ++i) {
        if (pin_table[i] == pin_num) {
            return ch_table[i];
        }
    }
    return 0xffffffff;
}

// @brief ADC 校准（直接操作 CR2，避开各系列 HAL 校准函数原型差异）
static int32_t drv_adc_calibrate(ADC_HandleTypeDef* p_adc)
{
    ADC_TypeDef* adc = p_adc->Instance;
#if defined(ADC_ISR_ADRDY)
    // ADCv2(F0/F3)：CR 里没有 ADON，用 ADSTART 判忙
    if (adc->CR & ADC_CR_ADSTART) {
        print_warning("ADC is running. can't calibrate.");
        return (-ERROR_CODE_BUSY);
    }
    adc->ISR = ADC_ISR_ADRDY;
    adc->CR |= ADC_CR_ADEN;
    for (uint32_t tick=100000; tick && (0 == (adc->ISR & ADC_ISR_ADRDY)); --tick) {
    }
    adc->CR |= ADC_CR_ADCAL;
    for (uint32_t tick=100000; tick && (adc->CR & ADC_CR_ADCAL); --tick) {
    }
    return ERROR_CODE_SUCCESS;
#else
    if (adc->CR2 & ADC_CR2_ADON) {
        print_warning("ADC is running. can't calibrate.");
        return (-ERROR_CODE_BUSY);
    }
    // 校准序列：先复位校准寄存器，再启动校准，最后等硬件自清标志
#if defined(ADC_CR2_RSTCAL)
    adc->CR2 |= ADC_CR2_RSTCAL;
    while (adc->CR2 & ADC_CR2_RSTCAL) {
    }
#endif
#if defined(ADC_CR2_ADCAL)
    adc->CR2 |= ADC_CR2_ADCAL;
    for (uint32_t tick=100000; tick && (adc->CR2 & ADC_CR2_ADCAL); --tick) {
    }
#elif defined(ADC_CR2_CAL)
    adc->CR2 |= ADC_CR2_CAL;
    for (uint32_t tick=100000; tick && (adc->CR2 & ADC_CR2_CAL); --tick) {
    }
#endif
    return ERROR_CODE_SUCCESS;
#endif /* ADC_ISR_ADRDY */
}

// @brief 配置单个 ADC：单次、软件触发、右对齐
static int32_t drv_adc_config_single(stm32_adc_object_t* p_object)
{
    ADC_HandleTypeDef* p_adc = &p_object->handle;
    p_adc->Instance = p_object->p_config->instance;
    __HAL_RCC_ADC1_CLK_ENABLE();

    htd_memset(&p_adc->Init, 0, sizeof(p_adc->Init));
#if defined(ADC_ISR_ADRDY)
    // ADCv2(F0)：同步分频 + 可配分辨率；采样时间走 SamplingTimeCommon，没有 NbrOfConversion
    p_adc->Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4;
    p_adc->Init.Resolution = ADC_RESOLUTION_12B;
    p_adc->Init.DataAlign = ADC_DATAALIGN_RIGHT;
    p_adc->Init.ScanConvMode = DISABLE;
    p_adc->Init.ContinuousConvMode = DISABLE;
    p_adc->Init.DiscontinuousConvMode = DISABLE;
    p_adc->Init.ExternalTrigConv = ADC_SOFTWARE_START;
    p_adc->Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
    p_adc->Init.DMAContinuousRequests = DISABLE;
    p_adc->Init.Overrun = ADC_OVR_DATA_OVERWRITTEN;
#else
    p_adc->Init.DataAlign = ADC_DATAALIGN_RIGHT;
#if defined(ADC_SCAN_DISABLE)
    p_adc->Init.ScanConvMode = ADC_SCAN_DISABLE;
#else
    p_adc->Init.ScanConvMode = DISABLE;
#endif
    p_adc->Init.ContinuousConvMode = DISABLE;
    p_adc->Init.DiscontinuousConvMode = DISABLE;
    p_adc->Init.NbrOfConversion = 1;
    p_adc->Init.NbrOfDiscConversion = 1;
    p_adc->Init.ExternalTrigConv = ADC_SOFTWARE_START;
#endif

    if (HAL_ADC_Init(p_adc) != HAL_OK) {
        print_error("ADC init failed.");
        return (-ERROR_CODE_FAILED);
    }
    return ERROR_CODE_SUCCESS;
}

// @brief 读一组通道值（软件触发 + 轮询）
static int32_t drv_adc_channel_read(ADC_HandleTypeDef* p_adc, uint32_t channel, uint32_t sampling_time,
                                    uint16_t* p_buf, uint32_t count)
{
    ADC_ChannelConfTypeDef chan_config;
    htd_memset(&chan_config, 0, sizeof(chan_config));
    chan_config.Channel = channel;
    chan_config.Rank = 1;
    chan_config.SamplingTime = sampling_time;
    if (HAL_ADC_ConfigChannel(p_adc, &chan_config) != HAL_OK) {
        print_error("ADC config channel failed. channel=0x%x", channel);
        return (-ERROR_CODE_FAILED);
    }

    for (uint32_t i=0; i<count; ++i) {
        if (HAL_ADC_Start(p_adc) != HAL_OK) {
            return (-ERROR_CODE_FAILED);
        }
        if (HAL_ADC_PollForConversion(p_adc, 10) != HAL_OK) {
            HAL_ADC_Stop(p_adc);
            print_error("ADC poll timeout.");
            return (-ERROR_CODE_TIMEOUT);
        }
        p_buf[i] = (uint16_t)HAL_ADC_GetValue(p_adc);
        HAL_ADC_Stop(p_adc);
    }
    return ERROR_CODE_SUCCESS;
}

// @brief 模拟看门狗配置
static int32_t drv_adc_awd_config(stm32_adc_object_t* p_object, uint32_t channel, uint32_t awd_high, uint32_t awd_low)
{
    ADC_AnalogWDGConfTypeDef awd = {0};
#if defined(ADC_ISR_ADRDY)
    // ADCv2(F0)：只监控单个通道，结构里没有 WatchdogNumber / ITMode
    awd.WatchdogMode = ADC_ANALOGWATCHDOG_SINGLE_REG;
    awd.Channel = channel;
    awd.HighThreshold = awd_high;
    awd.LowThreshold = awd_low;
#else
    awd.WatchdogNumber = 1;         // AWD 通道号，各系列都是 1
    awd.WatchdogMode = ADC_ANALOGWATCHDOG_SINGLE_REG;
    awd.Channel = channel;
    awd.ITMode = ENABLE;
    awd.HighThreshold = awd_high;
    awd.LowThreshold = awd_low;
#endif
    if (HAL_ADC_AnalogWDGConfig(&p_object->handle, &awd) != HAL_OK) {
        print_error("ADC awd config failed.");
        return (-ERROR_CODE_FAILED);
    }
    return ERROR_CODE_SUCCESS;
}

// @brief 关闭模拟看门狗
static void drv_adc_awd_uninit(stm32_adc_object_t* p_object)
{
#if defined(ADC_CR1_AWDEN)
    p_object->handle.Instance->CR1 &= ~ADC_CR1_AWDEN;
#elif defined(ADC_CFGR_AWD1EN)
    p_object->handle.Instance->CFGR &= ~ADC_CFGR_AWD1EN;
#endif
}

// @brief 打开（同一个 ADC 可以多次打开，共享配置）
static int32_t adc_voltage_open(htd_adc_handle_t* p_handle, htd_adc_user_config_t* p_user)
{
    stm32_adc_object_t* p_object = (stm32_adc_object_t*)p_handle->p_dev->p_object;
    const stm32_adc_config_t* p_config = p_object->p_config;

    if ((p_user->vref_onoff && p_config->vref_ch == false) ||
        (p_user->channel == ADC_CH_INTER_VBAT && p_config->vbat_ch == false) ||
        (p_user->channel == ADC_CH_INTER_TEMPER && p_config->vsensor_ch == false)) {
        print_error("adc not support.");
        return (-ERROR_CODE_NOT_SUPPORTED);
    }

    p_handle->vref_onoff = p_user->vref_onoff;
    p_handle->oversample = stm32_adc_samplingtime_get(p_user->oversample);
    p_handle->channel = stm32_adc_pin2channel(p_user->pin_num);
    if (p_handle->channel == 0xffffffff) {
        if (0) {
        }
    #if defined(ADC_CHANNEL_VBAT)
        else if (p_user->channel == ADC_CH_INTER_VBAT) {
            p_handle->channel = ADC_CHANNEL_VBAT;
        }
    #endif
    #if defined(ADC_CHANNEL_TEMPSENSOR)
        else if (p_user->channel == ADC_CH_INTER_TEMPER) {
            p_handle->channel = ADC_CHANNEL_TEMPSENSOR;
        }
    #endif
    #if defined(ADC_CHANNEL_VREFINT)
        else if (p_user->channel == ADC_CH_INTER_VREF) {
            p_handle->channel = ADC_CHANNEL_VREFINT;
        }
    #endif
        else {
            print_error("adc param invalid. pin=%d", p_user->pin_num);
            return (-ERROR_CODE_INVALID_PARAM);
        }
        p_handle->oversample = stm32_adc_samplingtime_get(HTD_ADC_OVERSAMPLE_256X);
    }
    p_handle->resolution = stm32_adc_resolution_get(p_user->resolution);

    if (p_object->p_info == NULL) {
        p_object->p_info = (stm32_adc_info_t*)htd_drv_malloc(sizeof(stm32_adc_info_t));
        ASSERT(p_object->p_info);
        htd_memset(p_object->p_info, 0, sizeof(stm32_adc_info_t));
        p_object->p_info->resolution = p_handle->resolution;
        if (drv_adc_config_single(p_object) != ERROR_CODE_SUCCESS) {
            htd_drv_free(p_object->p_info);
            p_object->p_info = NULL;
            return (-ERROR_CODE_FAILED);
        }
    }

    if (p_object->p_info->reference == 0) {
        drv_adc_calibrate(&p_object->handle);
    }
    p_object->p_info->reference++;
    return ERROR_CODE_SUCCESS;
}

// @brief 关闭
static int32_t adc_close_handle(htd_adc_handle_t* p_handle)
{
    stm32_adc_object_t* p_object = (stm32_adc_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info == NULL || p_object->p_info->reference == 0) {
        return (-ERROR_CODE_INVALID_STATE);
    }

    p_object->p_info->reference--;
    if (p_handle->awd_notify_handle == p_object->p_info->awd_notify_handle) {
        drv_adc_awd_uninit(p_object);
        p_object->p_info->awd_notify_handle = NULL;
    }

    if (p_object->p_info->reference == 0) {
        htd_drv_free(p_object->p_info);
        p_object->p_info = NULL;
        HAL_ADC_Stop(&p_object->handle);
        HAL_ADC_DeInit(&p_object->handle);
        __HAL_RCC_ADC1_CLK_DISABLE();
    }
    return ERROR_CODE_SUCCESS;
}

// @brief 使能 / 禁用
static int32_t adc_enable_set_handle(htd_adc_handle_t* p_handle, bool is_enable)
{
    stm32_adc_object_t* p_object = (stm32_adc_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    if (is_enable) {
        if (p_object->p_info->onoff_reference == 0) {
            HAL_ADC_Start(&p_object->handle);
            htd_delay_us(1);
        }
        p_object->p_info->onoff_reference++;
    } else {
        if (p_object->p_info->onoff_reference) {
            p_object->p_info->onoff_reference--;
            if (p_object->p_info->onoff_reference == 0) {
                HAL_ADC_Stop(&p_object->handle);
            }
        }
    }
    return ERROR_CODE_SUCCESS;
}

// @brief 使能模拟看门狗
static int32_t adc_awd_enable_handle(htd_adc_handle_t* p_handle, htd_adc_awd_param_t* p_param)
{
    stm32_adc_object_t* p_object = (stm32_adc_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info == NULL || p_param->awd_notify_handle == NULL) {
        return (-ERROR_CODE_INVALID_PARAM);
    }
    if (p_object->p_info->awd_notify_handle) {
        if (p_object->p_info->awd_channel != p_handle->channel) {
            return (-ERROR_CODE_NOT_SUPPORTED);
        }
    } else {
        adc_enable_set_handle(p_handle, true);
    }

    uint32_t mask = stm32_adc_resolution_mask_get(p_object->p_info->resolution);
    if (p_param->up_adc > mask || p_param->low_adc > mask) {
        print_error("awd range out of resolution.");
        return (-ERROR_CODE_INVALID_PARAM);
    }
    p_object->p_info->awd_notify_handle = p_param->awd_notify_handle;
    p_object->p_info->awd_channel = p_handle->channel;
    return drv_adc_awd_config(p_object, p_handle->channel, p_param->up_adc, p_param->low_adc);
}

// @brief 禁用模拟看门狗
static int32_t adc_awd_disable_handle(htd_adc_handle_t* p_handle)
{
    stm32_adc_object_t* p_object = (stm32_adc_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info && p_object->p_info->awd_notify_handle) {
        drv_adc_awd_uninit(p_object);
        p_object->p_info->awd_notify_handle = NULL;
        adc_enable_set_handle(p_handle, false);
    }
    return ERROR_CODE_SUCCESS;
}

// @brief 按目标位宽缩放
static uint16_t stm32_adc_value_scale(uint16_t raw, uint8_t bits)
{
    if (bits >= 12) {
        return raw;
    }
    return (uint16_t)(raw >> (12 - bits));
}

// @brief 获取 ADC 值
static int32_t adc_val_fast_get(htd_adc_handle_t* p_handle, uint16_t* p_val, uint32_t count)
{
    stm32_adc_object_t* p_object = (stm32_adc_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info == NULL || p_object->p_info->onoff_reference == 0) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    if (p_object->p_info->who) {
        return (-ERROR_CODE_BUSY);
    }
    p_object->p_info->who = p_handle;

    uint16_t* p_raw = (uint16_t*)htd_drv_malloc(sizeof(uint16_t) * count);
    if (p_raw == NULL) {
        p_object->p_info->who = NULL;
        return (-ERROR_CODE_FAILED);
    }
    int32_t ret = drv_adc_channel_read(&p_object->handle, p_handle->channel, p_handle->oversample, p_raw, count);
    if (ret == ERROR_CODE_SUCCESS) {
        for (uint32_t i=0; i<count; ++i) {
            uint32_t val = stm32_adc_value_scale(p_raw[i], p_object->p_info->resolution);
#if defined(ADC_CHANNEL_VBAT)
            if (p_handle->channel == ADC_CHANNEL_VBAT) {
                val *= 3;                       // VBAT 内部分压 1/3
            }
#endif
            p_val[i] = (uint16_t)val;
        }
    }
    htd_drv_free(p_raw);
    p_object->p_info->who = NULL;
    return ret;
}

// @brief 获取 ADC 值 + 电压
static int32_t adc_voltage_val_get(htd_adc_handle_t* p_handle, htd_adc_voltage_t* p_val, uint32_t count)
{
    stm32_adc_object_t* p_object = (stm32_adc_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info == NULL || p_object->p_info->onoff_reference == 0) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    int32_t ret = adc_val_fast_get(p_handle, (uint16_t*)p_val, count);
    if (ret != ERROR_CODE_SUCCESS) {
        return ret;
    }
    // adc_val 与 voltage_mv 在同一个数组里，先从后往前取原始值再算电压
    uint32_t mask = stm32_adc_resolution_mask_get(p_object->p_info->resolution);
    for (uint32_t i=count; i>0; --i) {
        uint16_t adc_val = p_val[i-1].adc_val;
        p_val[i-1].adc_val = adc_val;
        p_val[i-1].voltage_mv = (uint16_t)(((uint32_t)adc_val * ADC_VREF_MV) / mask);
        p_val[i-1].resolution = p_object->p_info->resolution;
    }
    return ERROR_CODE_SUCCESS;
}

// @brief 毫伏转 ADC 值
static uint16_t adc_mv2adc_get(htd_adc_handle_t* p_handle, uint16_t mv)
{
    stm32_adc_object_t* p_object = (stm32_adc_object_t*)p_handle->p_dev->p_object;
    uint32_t mask = stm32_adc_resolution_mask_get(p_object->p_info ? p_object->p_info->resolution : 12);
    if (mv == 0) {
        return 0;
    }
    return (uint16_t)(((uint32_t)ADC_VREF_MV * mask) / mv);
}

// @brief 控制句柄
static int32_t adc_voltage_ctrl_handle(void* handle, htd_adc_cmd_t cmd, void* p_param, uint32_t param_len)
{
    htd_adc_handle_t* p_handle = (htd_adc_handle_t*)handle;
    if (cmd == HTD_ADC_CMD_OPEN) {
        ASSERT(param_len == sizeof(htd_adc_user_config_t));
        return adc_voltage_open(p_handle, (htd_adc_user_config_t*)p_param);
    }
    if (cmd == HTD_ADC_CMD_CLOSE) {
        return adc_close_handle(p_handle);
    }
    if (cmd == HTD_ADC_CMD_ENABLE) {
        return adc_enable_set_handle(p_handle, true);
    }
    if (cmd == HTD_ADC_CMD_DISABLE) {
        return adc_enable_set_handle(p_handle, false);
    }
    if (cmd == HTD_ADC_CMD_AWD_ENABLE) {
        ASSERT(param_len == sizeof(htd_adc_awd_param_t));
        return adc_awd_enable_handle(p_handle, (htd_adc_awd_param_t*)p_param);
    }
    if (cmd == HTD_ADC_CMD_AWD_DISABLE) {
        return adc_awd_disable_handle(p_handle);
    }
    if (cmd == HTD_ADC_CMD_VALTAGE_GET) {
        ASSERT(param_len >= sizeof(htd_adc_voltage_t));
        return adc_voltage_val_get(p_handle, (htd_adc_voltage_t*)p_param, param_len / sizeof(htd_adc_voltage_t));
    }
    if (cmd == HTD_ADC_CMD_FAST_VAL_GET) {
        ASSERT(param_len >= sizeof(uint16_t));
        return adc_val_fast_get(p_handle, (uint16_t*)p_param, param_len / sizeof(uint16_t));
    }
    if (cmd == HTD_ADC_CMD_MV2ADC) {
        ASSERT(param_len == sizeof(uint16_t));
        return adc_mv2adc_get(p_handle, *(uint16_t*)p_param);
    }
    return (-ERROR_CODE_NOT_SUPPORTED);
}

// @brief 模拟看门狗中断，由 HAL_ADC_IRQHandler 回调
void HAL_ADC_LevelOutOfWindowCallback(ADC_HandleTypeDef* hadc)
{
    for (uint32_t i=0; i<ARRAY_COUNT(m_adc_objects); ++i) {
        if (&m_adc_objects[i].handle != hadc) {
            continue;
        }
        if (m_adc_objects[i].p_info && m_adc_objects[i].p_info->awd_notify_handle) {
            m_adc_objects[i].p_info->awd_notify_handle();
        }
        return ;
    }
}

//////////////////////////////////////////////////////////////////////
#if defined(BSP_USING_ADC1) && defined(ADC1)
    static const stm32_adc_config_t m_adc1_config = {ADC1, 1, 1, 1};
    HTD_DEV_REGISTER(adc1, HTD_ADC_DEV_IDENTIFY, adc_voltage_ctrl_handle, &m_adc_objects[ADC1_INDEX]);
#endif
#if defined(BSP_USING_ADC2) && defined(ADC2)
    static const stm32_adc_config_t m_adc2_config = {ADC2, 0, 1, 0};
    HTD_DEV_REGISTER(adc2, HTD_ADC_DEV_IDENTIFY, adc_voltage_ctrl_handle, &m_adc_objects[ADC2_INDEX]);
#endif
#if defined(BSP_USING_ADC3) && defined(ADC3)
    static const stm32_adc_config_t m_adc3_config = {ADC3, 0, 1, 0};
    HTD_DEV_REGISTER(adc3, HTD_ADC_DEV_IDENTIFY, adc_voltage_ctrl_handle, &m_adc_objects[ADC3_INDEX]);
#endif

// @brief 初始化
static int32_t drv_adc_init(void)
{
    htd_memset(m_adc_objects, 0, sizeof(m_adc_objects));
    for (uint32_t i=0; i<ARRAY_COUNT(m_adc_objects); ++i) {
        m_adc_objects[i].handle.Instance = NULL;
        m_adc_objects[i].p_config = NULL;
    }
#if defined(BSP_USING_ADC1) && defined(ADC1)
    m_adc_objects[ADC1_INDEX].p_config = &m_adc1_config;
#endif
#if defined(BSP_USING_ADC2) && defined(ADC2)
    m_adc_objects[ADC2_INDEX].p_config = &m_adc2_config;
#endif
#if defined(BSP_USING_ADC3) && defined(ADC3)
    m_adc_objects[ADC3_INDEX].p_config = &m_adc3_config;
#endif
    return ERROR_CODE_SUCCESS;
}
DEVICE_INIT_FUNC_REGISTER(drv_adc_init);

#endif /* BSP_USING_ADCx && ADC_CHANNEL_0 */
