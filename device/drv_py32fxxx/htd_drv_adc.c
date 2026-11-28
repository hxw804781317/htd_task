// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.adc"
#include "htd_drv_dma.h"
#include "htd_drv_clock.h"
#include "htd_drv_common.h"
#include "htd_device.h"


#if defined(BSP_USING_ADC1) || defined(BSP_USING_ADC2) || defined(BSP_USING_ADC3)
//////////////////////////////////////////////////////////////////////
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
    IRQn_Type irq_type;
    uint8_t vref_ch:1;                                  // Vref 
    uint8_t vbat_ch:1;                                  // Vbat
    uint8_t vsensor_ch:1;                               // 温度传感器
    uint8_t dac_in_ch:1;
}py32_adc_config_t;

typedef struct {
    htd_adc_handle_t* who;
    uint8_t reference;                                  // 对应open次数
    uint8_t onoff_reference;                            // 对应使能次数
    uint8_t vref_onoff_reference;                       // 对应vref使能次数
    htd_adc_resolution_t resolution;                    // 记录当前的resolution

    uint32_t awd_channel;
    void (*awd_notify_handle)(void);                    // 电压发生变动通告句柄
} py32_adc_info_t;

typedef struct {
    const py32_adc_config_t* adc_config;
    py32_adc_info_t* p_info;
}htd_adc_object_t;
static htd_adc_object_t m_adc_object[ADC_ENABLE_COUNT];
const static uint32_t m_resolution_mask_mv = 3300;




//////////////////////////////////////////////////////////////////////
// @brief 获取采样深度
uint32_t drv_adc_resolution_get(htd_adc_resolution_t resolution)
{
    if (resolution == HTD_ADC_RESOLUTION_6BITS) {
        return LL_ADC_RESOLUTION_6B;        // 采样时间为 10 ADC CLK
    }
    if (resolution == HTD_ADC_RESOLUTION_8BITS) {
        return LL_ADC_RESOLUTION_8B;        // 采样时间为 12 ADC CLK
    }
    if (resolution == HTD_ADC_RESOLUTION_10BITS) {
        return LL_ADC_RESOLUTION_10B;       // 采样时间为 14 ADC CLK
    }
    if (resolution == HTD_ADC_RESOLUTION_12BITS) {
        return LL_ADC_RESOLUTION_12B;       // 采样时间为 16 ADC CLK
    }
    return LL_ADC_RESOLUTION_12B;
}

// @brief 采样率最高值
uint32_t drv_adc_resolution_mask_get(ADC_TypeDef* instance)
{
    uint32_t resolution = LL_ADC_GetResolution(instance);
    if (resolution == LL_ADC_RESOLUTION_6B) {
        return ((1<<6) - 1);
    }
    if (resolution == LL_ADC_RESOLUTION_8B) {
        return ((1<<8) - 1);
    }
    if (resolution == LL_ADC_RESOLUTION_10B) {
        return ((1<<10) - 1);
    }
    return ((1<<12) - 1);
}

//@brief 获取采样周期
uint32_t drv_adc_oversample_get(htd_adc_oversample_t oversample)
{
    switch (oversample) {
        case HTD_ADC_OVERSAMPLE_2X: 
            return LL_ADC_SAMPLINGTIME_3CYCLES_5;
        case HTD_ADC_OVERSAMPLE_4X:
            return LL_ADC_SAMPLINGTIME_5CYCLES_5;
        case HTD_ADC_OVERSAMPLE_8X:
            return LL_ADC_SAMPLINGTIME_7CYCLES_5;
        case HTD_ADC_OVERSAMPLE_16X:
            return LL_ADC_SAMPLINGTIME_13CYCLES_5;
        case HTD_ADC_OVERSAMPLE_32X:
            return LL_ADC_SAMPLINGTIME_28CYCLES_5;
        case HTD_ADC_OVERSAMPLE_64X:
            return LL_ADC_SAMPLINGTIME_41CYCLES_5;
        case HTD_ADC_OVERSAMPLE_128X:
            return LL_ADC_SAMPLINGTIME_134CYCLES_5;
        default:
            break;
    }
    return LL_ADC_SAMPLINGTIME_239CYCLES_5;
}

// @brief 引脚转通道号
uint32_t drv_adc_pin2channel(pin_num_t pin_num)
{
    pin_num_t adc_pin_table[] = {
        PIN_NUM_GET(A, 0), PIN_NUM_GET(A, 1), PIN_NUM_GET(A, 2), PIN_NUM_GET(A, 3),
        PIN_NUM_GET(A, 4), PIN_NUM_GET(A, 5), PIN_NUM_GET(A, 6), PIN_NUM_GET(A, 7),
        PIN_NUM_GET(B, 0), PIN_NUM_GET(B, 1), PIN_NUM_GET(C, 0), PIN_NUM_GET(C, 1),
        PIN_NUM_GET(C, 2), PIN_NUM_GET(C, 3), PIN_NUM_GET(C, 4), PIN_NUM_GET(C, 5)
    };
    uint32_t adc_channel_table[] = {
        LL_ADC_CHANNEL_0, LL_ADC_CHANNEL_1, LL_ADC_CHANNEL_2, LL_ADC_CHANNEL_3,
        LL_ADC_CHANNEL_4, LL_ADC_CHANNEL_5, LL_ADC_CHANNEL_6, LL_ADC_CHANNEL_7,
        LL_ADC_CHANNEL_8, LL_ADC_CHANNEL_9, LL_ADC_CHANNEL_10, LL_ADC_CHANNEL_11,
        LL_ADC_CHANNEL_12, LL_ADC_CHANNEL_13, LL_ADC_CHANNEL_14, LL_ADC_CHANNEL_15
    };
    for (uint32_t idx=0; idx<ARRAY_COUNT(adc_pin_table); ++idx) {
        if (pin_num == adc_pin_table[idx]) {
            return adc_channel_table[idx];
        }
    }
    return 0xffffffff;
}

// @brief ADC 校准
int32_t drv_adc_calibrate(ADC_TypeDef* instance)
{
    if (LL_ADC_IsEnabled(instance)) {
        print_warning("ADC(%p) is running. can't calibrate.", instance);
        return (-ERROR_CODE_BUSY);
    }
    
    // 开始校准
    LL_ADC_StartCalibration(instance);
    // 超时判断
    uint32_t start_ms = htd_time_ms_get();
    while (LL_ADC_IsCalibrationOnGoing(instance)) {
        if (htd_time_ms_diff(htd_time_ms_get(), start_ms) > 5) {
            print_error("ADC(%p) calibrate timeout.", instance);
            return (-ERROR_CODE_TIMEOUT);
        }
    }
    
    // 判断是否校准成功
    uint32_t result = LL_ADC_GetCalibrationOffsetStatus(instance);
    if (result != LL_ADC_CAL_OFFSET_STATUS_SUCCESS) {
        print_error("ADC(%p) calibrate failed. result=%u", instance, result);
        return (-ERROR_CODE_FAILED);
    }

    // 记录校准成功后的 Vref，当 Vref 值超过2%，需要再进行ADC校准
    // 记录校准时间点，每隔5小时校准一次
    print_warning("adc calibrate finish.");
    return ERROR_CODE_SUCCESS;
}  

// @brief 配置adc为单次采集
int32_t drv_adc_config_single(htd_adc_object_t* p_object, uint32_t resolution)
{
    ADC_TypeDef* instance = p_object->adc_config->instance;

    // 使能ADC时钟
    drv_clock_adc_enable(instance, true);
    // 配置时钟分频, 挂在 APB2 上
    LL_RCC_SetADCClockSource(LL_RCC_ADC_CLKSOURCE_PCLK2_DIV6);
    // 设置采样深度
    LL_ADC_SetResolution(instance, resolution);
    // 右对齐
    LL_ADC_SetDataAlignment(instance, LL_ADC_DATA_ALIGN_RIGHT);
    // 禁用扫描模式，配置为单次采集
    LL_ADC_SetSequencersScanMode(instance, LL_ADC_SEQ_SCAN_DISABLE);
    // 配置为软件触发
    LL_ADC_REG_SetTriggerSource(instance, LL_ADC_REG_TRIG_SOFTWARE);
    // 配置为单次转换, 默认
    LL_ADC_REG_SetContinuousMode(instance, LL_ADC_REG_CONV_SINGLE);
    // 禁用 DMA 交互
    LL_ADC_REG_SetDMATransfer(instance, LL_ADC_REG_DMA_TRANSFER_NONE);
    // 配置为非连续规则
    LL_ADC_REG_SetSequencerDiscont(instance, LL_ADC_REG_SEQ_DISCONT_DISABLE);
    return 0;
}

// @brief 初始化ADC模拟看门狗
void drv_adc_awd_init(htd_adc_object_t* p_object, uint32_t channel, uint32_t awd_high, uint32_t awd_low, uint32_t resolution_mask)
{ 
    // 限制范围
    if (awd_low > resolution_mask) {
        awd_low = 0;
    }
    if (awd_high > resolution_mask) {
        awd_high = resolution_mask;
    }
    
    ADC_TypeDef* instance = p_object->adc_config->instance;
    // 设置模拟看门狗阈值
    LL_ADC_SetAnalogWDThresholds(instance, LL_ADC_AWD_THRESHOLD_HIGH, awd_high);
    LL_ADC_SetAnalogWDThresholds(instance, LL_ADC_AWD_THRESHOLD_LOW, awd_low);
    // 配置模拟看门狗监测 VBAT 通道
    LL_ADC_SetAnalogWDMonitChannels(instance, channel);
    
    // 使能 AWD 中断
    LL_ADC_EnableIT_AWD1(instance);  
    NVIC_SetPriority(p_object->adc_config->irq_type, 3);
    NVIC_EnableIRQ(p_object->adc_config->irq_type);
}

// @brief 去初始化ADC模拟看门狗
void drv_adc_awd_uninit(htd_adc_object_t* p_object)
{
    ADC_TypeDef* instance = p_object->adc_config->instance;
    LL_ADC_DisableIT_AWD1(instance);
    NVIC_DisableIRQ(p_object->adc_config->irq_type);
    LL_ADC_SetAnalogWDMonitChannels(instance, LL_ADC_AWD_DISABLE);
}

// @brief 读取内部通道ADC值
uint16_t drv_adc_channel_read(ADC_TypeDef* instance, uint32_t channel, uint32_t oversample, uint16_t* p_adc_val, uint32_t count)
{
    // 如果连续采样多个数值
    if (count > 1) {
        LL_ADC_REG_SetContinuousMode(instance, LL_ADC_REG_CONV_CONTINUOUS);
    }

    // 设置规则组：只转换一个通道
    LL_ADC_REG_SetSequencerLength(instance, LL_ADC_REG_SEQ_SCAN_DISABLE);
    LL_ADC_REG_SetSequencerRanks(instance, LL_ADC_REG_RANK_1, channel);
    // 设置采样时间（内部通道建议用最长采样时间）
    LL_ADC_SetChannelSamplingTime(instance, channel, oversample);
    // 启动软件转换
    LL_ADC_REG_StartConversionSWStart(instance);
    // 等待转换完成, 要注意这个标记是转换结束EOC，这里的序列结束EOS其实也是EOC
    for (uint32_t i=0; i<count; ++i) {
        while (LL_ADC_IsActiveFlag_EOS(instance) == 0) {}
        // 读取结果并清除标志（读取函数会自动清除）
        p_adc_val[i] = LL_ADC_REG_ReadConversionData12(instance);
    }
    // 主动清除 EOC 标志
    LL_ADC_ClearFlag_EOS(instance);
    // 恢复为单次采样模式
    if (count > 1) {
        LL_ADC_REG_SetContinuousMode(instance, LL_ADC_REG_CONV_SINGLE);
    }
    return 0;
}


//////////////////////////////////////////////////////////////////////
// @brief 打开, 同个ADC可以有多个通道，可以允许多次打开，但同个ADC共享相同的配置，以第一个打开配置为准
static int32_t adc_voltage_open(htd_adc_handle_t* p_handle, htd_adc_user_config_t* p_user)
{
    htd_adc_object_t* p_object = (htd_adc_object_t*)p_handle->p_dev->p_object;
    if ((p_user->vref_onoff && p_object->adc_config->vref_ch == false) ||
        (p_user->channel == ADC_CH_INTER_VBAT && p_object->adc_config->vbat_ch == false) ||
        (p_user->channel == ADC_CH_INTER_TEMPER && p_object->adc_config->vsensor_ch == false)
       ) {
        print_error("adc not support.");
        return -ERROR_CODE_NOT_SUPPORTED;
    }
    
    p_handle->vref_onoff = p_user->vref_onoff;
    p_handle->oversample = drv_adc_oversample_get(p_user->oversample);
    p_handle->channel = drv_adc_pin2channel(p_user->pin_num);
    if (p_handle->channel == 0xffffffff) {
        if (p_user->channel == ADC_CH_INTER_VBAT) {
            p_handle->channel = LL_ADC_CHANNEL_VBAT;
        } else if (p_user->channel == ADC_CH_INTER_TEMPER) {
            p_handle->channel = LL_ADC_CHANNEL_TEMPSENSOR;
        } else {
            return (-ERROR_CODE_INVALID_PARAM);
        }
        p_handle->oversample = LL_ADC_SAMPLINGTIME_239CYCLES_5;
    }
    p_handle->resolution = drv_adc_resolution_get(p_user->resolution);
    
    ADC_TypeDef* instance = p_object->adc_config->instance;
    if (p_object->p_info == NULL) {
        p_object->p_info = (py32_adc_info_t*)htd_malloc(sizeof(py32_adc_info_t));
        ASSERT(p_object->p_info);
        htd_memset(p_object->p_info, 0, sizeof(py32_adc_info_t));
        p_object->p_info->resolution = p_handle->resolution;
        // 配置普通 ADC
        drv_adc_config_single(p_object, p_handle->resolution);
    } 
    
    // 打开内部 Vref 通道
    if (p_handle->vref_onoff) {
        if (p_object->p_info->vref_onoff_reference == 0) {
            LL_ADC_SetCommonPathInternalCh(__LL_ADC_COMMON_INSTANCE(instance), LL_ADC_PATH_INTERNAL_VREFINT);
        }
        p_object->p_info->vref_onoff_reference++;
    }
    // 首次打开，校准
    if (p_object->p_info->reference == 0) {
        drv_adc_calibrate(instance);
    }
    p_object->p_info->reference++;
    return ERROR_CODE_SUCCESS;
}

// @brief 关闭
static int32_t adc_close_handle(htd_adc_handle_t* p_handle)
{
    htd_adc_object_t* p_object = (htd_adc_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info) {
        p_object->p_info->reference--;

        // 关闭内部 Vref 通道
        if (p_handle->vref_onoff && p_object->p_info->vref_onoff_reference) {
            p_object->p_info->vref_onoff_reference--;
            if (p_object->p_info->vref_onoff_reference == 0) {
                LL_ADC_SetCommonPathInternalCh(__LL_ADC_COMMON_INSTANCE(p_object->adc_config->instance), LL_ADC_PATH_INTERNAL_NONE);
            }
        }
        
        // 关闭AWD
        if (p_handle->awd_notify_handle == p_object->p_info->awd_notify_handle) {
            drv_adc_awd_uninit(p_object);
            p_object->p_info->awd_notify_handle = NULL;
        }
        if (p_object->p_info->reference == 0) {
            htd_free(p_object->p_info);
            p_object->p_info = NULL;
            // 最后关闭
            LL_ADC_Disable(p_object->adc_config->instance);
            NVIC_DisableIRQ(p_object->adc_config->irq_type);
            // 关时钟
            drv_clock_adc_enable(p_object->adc_config->instance, false);
        }
    }
    return ERROR_CODE_SUCCESS;
}

// @brief 使能或者禁用
static int32_t adc_enable_set_handle(htd_adc_handle_t* p_handle, bool is_enable)
{
    htd_adc_object_t* p_object = (htd_adc_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info) {
        if (is_enable) {
            if (p_object->p_info->onoff_reference == 0) {
                LL_ADC_Enable(p_object->adc_config->instance);
                htd_delay_us(1);
            }
            p_object->p_info->onoff_reference++;
        } else {
            if (p_object->p_info->onoff_reference) {
                p_object->p_info->onoff_reference--;
                if (p_object->p_info->onoff_reference == 0) {
                    LL_ADC_Disable(p_object->adc_config->instance);
                }
            }
        }
        return ERROR_CODE_SUCCESS;
    }
    return (-ERROR_CODE_INVALID_STATE);
}

// @brief 使能 AWD 功能
static int32_t adc_awd_enable_handle(htd_adc_handle_t* p_handle, htd_adc_awd_param_t* p_param)
{
    htd_adc_object_t* p_object = (htd_adc_object_t*)p_handle->p_dev->p_object;
    ASSERT(p_param->awd_notify_handle);
    if (p_object->p_info->awd_notify_handle) {
        if (p_object->p_info->awd_channel != p_handle->channel) {
            return (-ERROR_CODE_NOT_SUPPORTED);
        }
    } else {
        adc_enable_set_handle(p_handle, true);
    }

    uint32_t resolution_mask = drv_adc_resolution_mask_get(p_object->adc_config->instance);
    p_object->p_info->awd_notify_handle = p_param->awd_notify_handle;
    p_object->p_info->awd_channel = p_handle->channel;
    drv_adc_awd_init(p_object, p_handle->channel, p_param->up_adc, p_param->low_adc, resolution_mask);
    return ERROR_CODE_SUCCESS;
}

// @brief 禁用 AWD 功能
static int32_t adc_awd_disable_handle(htd_adc_handle_t* p_handle) 
{
    htd_adc_object_t* p_object = (htd_adc_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info->awd_notify_handle) {
        drv_adc_awd_uninit(p_object);
        p_object->p_info->awd_notify_handle = NULL;
        adc_enable_set_handle(p_handle, false);
    }
    return ERROR_CODE_SUCCESS;
}

// @brief 重新调整adc值的位置
void adc_voltage_value_adjust(uint32_t channel, uint32_t vref_adc, uint32_t resolution, htd_adc_voltage_t* p_val, uint32_t count)
{
    uint16_t temp;
    uint16_t* p_adc = (uint16_t*)p_val;

    p_adc += (count - 1);
    while (count--) {
        temp = *p_adc--;
        p_val[count].adc_val = (channel == LL_ADC_CHANNEL_VBAT) ? (temp*3) : temp;
        p_val[count].voltage_mv = p_val[count].adc_val * 1200 / vref_adc;
        p_val[count].resolution = resolution;
    }
}

// @brief 获取通道电压值
static int32_t adc_voltage_val_get(htd_adc_handle_t* p_handle, htd_adc_voltage_t* p_val, uint32_t count)
{
    htd_adc_object_t* p_object = (htd_adc_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info == NULL || p_object->p_info->onoff_reference == 0) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    if (p_object->p_info->who) {
        return (-ERROR_CODE_BUSY);
    }
    p_object->p_info->who = p_handle;

    uint16_t vref_adc;
    ADC_TypeDef* instance = p_object->adc_config->instance;
    if (p_object->p_info->resolution != p_handle->resolution) {
         LL_ADC_SetResolution(instance, p_handle->resolution);
         p_object->p_info->resolution = p_handle->resolution;
    }

    drv_adc_channel_read(instance, LL_ADC_CHANNEL_VREFINT, LL_ADC_SAMPLINGTIME_239CYCLES_5, &vref_adc, 1);
    drv_adc_channel_read(instance, p_handle->channel, p_handle->oversample, (uint16_t*)p_val, count);
    print_debug("adc_val=%u, vref_adc=%u", p_val->adc_val, vref_adc);
    p_object->p_info->who = NULL;
    
    adc_voltage_value_adjust(p_handle->channel, vref_adc, p_handle->resolution, p_val, count);
    return ERROR_CODE_SUCCESS;
}

// @brief 快速获取ADC数值
static int32_t adc_val_fast_get(htd_adc_handle_t* p_handle, uint16_t* p_val, uint32_t count)
{
    htd_adc_object_t* p_object = (htd_adc_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info == NULL || p_object->p_info->onoff_reference == 0) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    if (p_object->p_info->who) {
        return (-ERROR_CODE_BUSY);
    }
    p_object->p_info->who = p_handle;

    // 配置采样率
    ADC_TypeDef* instance = p_object->adc_config->instance;
    if (p_object->p_info->resolution != p_handle->resolution) {
         LL_ADC_SetResolution(instance, p_handle->resolution);
         p_object->p_info->resolution = p_handle->resolution;
    }

    // 读取ADC值
    drv_adc_channel_read(instance, p_handle->channel, p_handle->oversample, p_val, count);
    p_object->p_info->who = NULL;

    if (p_handle->channel == LL_ADC_CHANNEL_VBAT) {
        while (count--) {
            p_val[0] = p_val[0] * 3;
            p_val++;
        }
    }
    return ERROR_CODE_SUCCESS;
}

// @brief 电压毫伏转ADC值
static uint16_t adc_mv2adc_get(htd_adc_handle_t* p_handle, uint16_t mv)
{
    htd_adc_object_t* p_object = (htd_adc_object_t*)p_handle->p_dev->p_object;
    uint32_t resolution_mask = drv_adc_resolution_mask_get(p_object->adc_config->instance);
    uint32_t awd_adc_val = (m_resolution_mask_mv * resolution_mask) / mv;
    return awd_adc_val;
}

// @brief 内部 VBAT 控制句柄
static int32_t adc_voltage_ctrl_handle(void* handle, htd_adc_cmd_t cmd, void* p_param, uint32_t param_len)
{
    htd_adc_handle_t* p_handle = (htd_adc_handle_t*)handle;
    if (cmd == HTD_ADC_CMD_VALTAGE_GET) {
        ASSERT(p_handle->vref_onoff);
        ASSERT(param_len >= sizeof(htd_adc_voltage_t));
        return adc_voltage_val_get(p_handle, (htd_adc_voltage_t*)p_param, param_len/sizeof(htd_adc_voltage_t));
    } else if (cmd == HTD_ADC_CMD_FAST_VAL_GET) {
        ASSERT(param_len >= sizeof(uint16_t));
        return adc_val_fast_get(p_handle, (uint16_t*)p_param, param_len/sizeof(uint16_t));
    } else if (cmd == HTD_ADC_CMD_ENABLE) {
        return adc_enable_set_handle(p_handle, true);
    } else if (cmd == HTD_ADC_CMD_DISABLE) {
        return adc_enable_set_handle(p_handle, false);
    } else if (cmd == HTD_ADC_CMD_OPEN) {
        ASSERT(param_len == sizeof(htd_adc_user_config_t));
        return adc_voltage_open(p_handle, (htd_adc_user_config_t*)p_param);
    } else if (cmd == HTD_ADC_CMD_CLOSE) {
        return adc_close_handle(p_handle);
    } else if (cmd == HTD_ADC_CMD_AWD_ENABLE) {
        ASSERT(param_len == sizeof(htd_adc_awd_param_t));
        return adc_awd_enable_handle(p_handle, (htd_adc_awd_param_t*)p_param);
    } else if (cmd == HTD_ADC_CMD_AWD_DISABLE) {
        return adc_awd_disable_handle(p_handle);
    } else if (cmd == HTD_ADC_CMD_MV2ADC) {
        ASSERT(param_len == sizeof(uint16_t));
        return adc_mv2adc_get(p_handle, *(uint16_t*)p_param);
    } else {
        return (-ERROR_CODE_NOT_SUPPORTED);
    }
}

// @brief ADC 中断
void htd_adc_irq_handler(htd_adc_object_t* p_object)
{
    if (LL_ADC_IsActiveFlag_AWD1(p_object->adc_config->instance)) {
        LL_ADC_ClearFlag_AWD1(p_object->adc_config->instance);
        if (p_object->p_info && p_object->p_info->awd_notify_handle) {
            p_object->p_info->awd_notify_handle();
        }
    }
}


//////////////////////////////////////////////////////////////////////
#if defined(BSP_USING_ADC1) && defined(ADC1)
    void HTD_ADC1_IRQHandler(void){htd_adc_irq_handler(&m_adc_object[ADC1_INDEX]);}
    static const py32_adc_config_t m_adc1_config = {
        .instance = ADC1,
        .irq_type = ADC1_IRQn,
        .vref_ch = 1,
        .vbat_ch = 1,
        .vsensor_ch = 1,
        .dac_in_ch = 1,             // DAC1_VIN
    };
    HTD_DEV_REGISTER(adc1, HTD_ADC_DEV_IDENTIFY, adc_voltage_ctrl_handle, &m_adc_object[ADC1_INDEX]);
#endif 
#if defined(BSP_USING_ADC2) && defined(ADC2)
    void HTD_ADC2_IRQHandler(void){htd_adc_irq_handler(&m_adc_object[ADC2_INDEX]);}
    static const py32_adc_config_t m_adc2_config = {
        .instance = ADC2,
        .irq_type = ADC1_2_IRQn,
        .vref_ch = 0,
        .vbat_ch = 1,
        .vsensor_ch = 0,
        .dac_in_ch = 1,             // DAC2_VIN
    };
    HTD_DEV_REGISTER(adc2, HTD_ADC_DEV_IDENTIFY, adc_voltage_ctrl_handle, &m_adc_object[ADC2_INDEX]);
#endif 
#if defined(BSP_USING_ADC3) && defined(ADC3)
    void HTD_ADC3_IRQHandler(void){htd_adc_irq_handler(&m_adc_object[ADC3_INDEX]);}
    static const py32_adc_config_t m_adc3_config = {
        .instance = ADC3,
        .irq_type = ADC3_IRQn,
        .vref_ch = 0,
        .vbat_ch = 1,
        .vsensor_ch = 0,
        .dac_in_ch = 1,             // DAC1_VIN
    };
    HTD_DEV_REGISTER(adc3, HTD_ADC_DEV_IDENTIFY, adc_voltage_ctrl_handle, &m_adc_object[ADC3_INDEX]);
#endif

// @brief 初始化
static int32_t drv_adc_init(void)
{
    for (uint32_t i=0; i<ARRAY_COUNT(m_adc_object); ++i) {
        htd_memset(&m_adc_object[i], 0, sizeof(htd_adc_object_t));

    #if defined(BSP_USING_ADC1) && defined(ADC1)
        if (i == ADC1_INDEX) {
            m_adc_object[i].adc_config = &m_adc1_config;
        }
    #endif /*defined(BSP_USING_ADC1) && defined(ADC1)*/
    #if defined(BSP_USING_ADC2) && defined(ADC2)
        if (i == ADC2_INDEX) {
            m_adc_object[i].adc_config = &m_adc2_config;
        }
    #endif /*defined(BSP_USING_ADC2) && defined(ADC2)*/
    #if defined(BSP_USING_ADC3) && defined(ADC3)
        if (i == ADC3_INDEX) {
            m_adc_object[i].adc_config = &m_adc3_config;
        }
    #endif  /*defined(BSP_USING_ADC3) && defined(ADC3)*/
    }
    return 0;
}
DEVICE_INIT_FUNC_REGISTER(drv_adc_init);
#endif

