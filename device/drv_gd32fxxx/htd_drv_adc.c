// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
// GD32 的 ADC 在四个系列里的寄存器布局一致（ADC_STAT/CTL0/CTL1/SAMPT0/SAMPT1/WDHT/RSQ0..2/RDATA），
// 但与 STM32 的 HAL 无关，所以这里直接按寄存器实现，不依赖标准库的 adc_* 函数。
// 硬件统一按 12 位采样，读到值后按目标分辨率右移，电压用内部 Vref（1.2V）反推 VDDA。
#define DEBUG_LVL   1           // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.adc"
#include "htd_device.h"
#include "htd_drv_common.h"
#include "htd_dev_adc.h"

#if defined(BSP_USING_ADC1) || defined(BSP_USING_ADC2) || defined(BSP_USING_ADC3)
//////////////////////////////////////////////////////////////////////
#define ADC_OBJECT_COUNT                3
#define ADC0_INDEX                      0
#define ADC1_INDEX                      1
#define ADC2_INDEX                      2

// 硬件采样位宽
#define ADC_HW_BITS                     12
#define ADC_HW_MASK                     ((1U << ADC_HW_BITS) - 1U)
// 内部参考电压典型值
#define ADC_VREFINT_MV                  1200
// 默认 VDDA（没有内部 Vref 通道时用）
#define ADC_VDDA_DEFAULT_MV             3300
// 单次转换的轮询次数
#define ADC_CONVERT_RETRY               0x00100000U

// 内部通道（GD32 与 STM32 一致）
#define ADC_CH_TEMPERATURE              16
#define ADC_CH_VREFINT                  17
#define ADC_CH_VBAT                     18

// 规则通道采样时间编码（0..7 对应 1.5/7.5/13.5/28.5/41.5/55.5/71.5/239.5 个 ADC 周期）
#define ADC_SPT_MAX_CODE                7

// 系列判别（与 htd_drv_timer.h 一致）：F4xx 的 GPIO 有 OMODE 寄存器
#if defined(GPIO_OMODE)
    #define GD32_SERIES_F4XX            1
#endif
#if defined(GD32F10X_MD) || defined(GD32F10X_MD_VL) || defined(GD32F10X_HD) || \
    defined(GD32F10X_HD_VL) || defined(GD32F10X_XD) || defined(GD32F10X_CL)
    #define GD32_SERIES_F10X            1
#endif

// ADC 中断：F4xx 三个 ADC 共用一个向量（ADC_IRQn = 18），
// F10x / F30x 是 ADC0/ADC1 共用（ADC0_1_IRQn = 18）+ ADC2 独立（ADC2_IRQn = 47）
#define GD32_ADC_IRQN                   ((IRQn_Type)18)
#if defined(GD32_SERIES_F4XX)
    #define GD32_ADC_IRQ_VECTOR         ADC_IRQHandler
#else
    #define GD32_ADC_IRQ_VECTOR         ADC0_1_IRQHandler
#endif

typedef struct {
    uint32_t instance;          // ADC0 / ADC1 / ADC2
    uint32_t rcu;               // RCU_ADC0 / RCU_ADC1 / RCU_ADC2
} gd32_adc_config_t;

typedef struct {
    htd_adc_handle_t* who;
    uint16_t reference;         // 内部 Vref 的采样值，0 表示不可用
    uint16_t onoff_reference;
    htd_adc_resolution_t resolution;
    adc_channel_t awd_channel;
    void (*awd_notify_handle)(void);
} gd32_adc_info_t;

typedef struct {
    const gd32_adc_config_t* p_config;
    gd32_adc_info_t* p_info;
    uint8_t idx;
} gd32_adc_object_t;

static gd32_adc_object_t m_adc_objects[ADC_OBJECT_COUNT];

//////////////////////////////////////////////////////////////////////
// @brief 分辨率对应的满量程值
static uint32_t gd32_adc_resolution_mask_get(htd_adc_resolution_t resolution)
{
    if (resolution >= 32) {
        return 0xffffffffU;
    }
    return ((uint32_t)1 << resolution) - 1U;
}

// @brief 把用户给的采样周期换算成 GD32 的采样时间编码
static uint32_t gd32_adc_spt_code_get(htd_adc_oversample_t oversample)
{
    // 编码 0..7：1.5, 7.5, 13.5, 28.5, 41.5, 55.5, 71.5, 239.5 周期
    if (oversample <= 2) {
        return 0;
    } else if (oversample <= 8) {
        return 1;
    } else if (oversample <= 14) {
        return 2;
    } else if (oversample <= 29) {
        return 3;
    } else if (oversample <= 42) {
        return 4;
    } else if (oversample <= 56) {
        return 5;
    } else if (oversample <= 72) {
        return 6;
    }
    return ADC_SPT_MAX_CODE;
}

// @brief 引脚 → ADC 通道
static adc_channel_t gd32_adc_pin2channel(pin_num_t pin_num)
{
    static const pin_num_t adc_pin_table[] = {
        PIN_NUM_GET(A,0), PIN_NUM_GET(A,1), PIN_NUM_GET(A,2), PIN_NUM_GET(A,3),
        PIN_NUM_GET(A,4), PIN_NUM_GET(A,5), PIN_NUM_GET(A,6), PIN_NUM_GET(A,7),
        PIN_NUM_GET(B,0), PIN_NUM_GET(B,1),
        PIN_NUM_GET(C,0), PIN_NUM_GET(C,1), PIN_NUM_GET(C,2), PIN_NUM_GET(C,3),
        PIN_NUM_GET(C,4), PIN_NUM_GET(C,5),
    };
    for (uint32_t idx=0; idx<ARRAY_COUNT(adc_pin_table); ++idx) {
        if (adc_pin_table[idx] == pin_num) {
            return (adc_channel_t)idx;
        }
    }
    return ADC_CH_NONE;
}

// @brief 设置某通道的采样时间
static void gd32_adc_sampletime_set(uint32_t adcx, uint32_t ch, uint32_t code)
{
    if (ch < 10) {
        uint32_t value = ADC_SAMPT0(adcx);
        value &= ~(7U << (ch * 3));
        value |= ((code & 0x07U) << (ch * 3));
        ADC_SAMPT0(adcx) = value;
    } else if (ch < 18) {
        uint32_t n = ch - 10;
        uint32_t value = ADC_SAMPT1(adcx);
        value &= ~(7U << (n * 3));
        value |= ((code & 0x07U) << (n * 3));
        ADC_SAMPT1(adcx) = value;
    }
}

// @brief 校准：先复位校准寄存器，再执行校准
static int32_t gd32_adc_calibrate(uint32_t adcx)
{
    uint32_t retry;

    ADC_CTL1(adcx) |= ADC_CTL1_RSTCLB;
    retry = ADC_CONVERT_RETRY;
    while ((ADC_CTL1(adcx) & ADC_CTL1_RSTCLB) && (--retry)) {
    }
    if (retry == 0) {
        print_error("adc reset calibration timeout.");
        return (-ERROR_CODE_TIMEOUT);
    }

    ADC_CTL1(adcx) |= ADC_CTL1_CLB;
    retry = ADC_CONVERT_RETRY;
    while ((ADC_CTL1(adcx) & ADC_CTL1_CLB) && (--retry)) {
    }
    if (retry == 0) {
        print_error("adc calibration timeout.");
        return (-ERROR_CODE_TIMEOUT);
    }
    return ERROR_CODE_SUCCESS;
}

// @brief 配成单通道、单次转换
static void gd32_adc_channel_config(uint32_t adcx, uint32_t ch, uint32_t spt_code)
{
    // 单通道不用扫描模式
    ADC_CTL0(adcx) &= ~ADC_CTL0_SM;
    // 规则序列长度 0 表示只转换 1 个通道，通道号放在 RSQ2 的最低字段
    ADC_RSQ0(adcx) = 0U;
    ADC_RSQ1(adcx) = 0U;
    ADC_RSQ2(adcx) = (ch & 0x1FU);
    gd32_adc_sampletime_set(adcx, ch, spt_code);
}

// @brief 触发一次转换并取原始值（12 位）
static int32_t gd32_adc_convert_once(uint32_t adcx, uint16_t* p_raw)
{
    uint32_t retry = ADC_CONVERT_RETRY;

    ADC_STAT(adcx) = ~ADC_STAT_EOC;         // 写 0 清除 EOC
    ADC_CTL1(adcx) |= ADC_CTL1_SWRCST;

    while ((ADC_STAT(adcx) & ADC_STAT_EOC) == 0) {
        if (--retry == 0) {
            return (-ERROR_CODE_TIMEOUT);
        }
    }
    *p_raw = (uint16_t)(ADC_RDATA(adcx) & ADC_HW_MASK);
    return ERROR_CODE_SUCCESS;
}

// @brief 12 位原值按目标分辨率缩放
static uint16_t gd32_adc_value_scale(uint16_t raw, htd_adc_resolution_t resolution)
{
    if (resolution >= ADC_HW_BITS) {
        return raw;
    }
    return (uint16_t)(raw >> (ADC_HW_BITS - resolution));
}

// @brief 取 VDDA（mV）：有内部 Vref 通道就用它反推，否则用默认值
static uint32_t gd32_adc_vdda_get(gd32_adc_object_t* p_object)
{
    if (p_object->p_info->reference == 0) {
        return ADC_VDDA_DEFAULT_MV;
    }
    // vdda = 1200 * 4095 / vref_raw
    return (uint32_t)ADC_VREFINT_MV * ADC_HW_MASK / p_object->p_info->reference;
}

// @brief 采样一次内部 Vref，结果存到 info 里
static void gd32_adc_reference_sample(gd32_adc_object_t* p_object)
{
    uint32_t adcx = p_object->p_config->instance;
    uint16_t raw = 0;

    p_object->p_info->reference = 0;
    gd32_adc_channel_config(adcx, ADC_CH_VREFINT, ADC_SPT_MAX_CODE);
    if (gd32_adc_convert_once(adcx, &raw) == ERROR_CODE_SUCCESS) {
        p_object->p_info->reference = raw;
    }
}

// @brief 打开
static int32_t drv_adc_open(htd_adc_handle_t* p_handle, const htd_adc_user_config_t* p_user)
{
    gd32_adc_object_t* p_object = (gd32_adc_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_config == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    if (p_object->p_info) {
        print_error("adc has opened.");
        return (-ERROR_CODE_BUSY);
    }
    if (p_user == NULL) {
        return (-ERROR_CODE_INVALID_PARAM);
    }

    // 通道：先看内部通道，再看引脚
    uint32_t channel;
    if (p_user->channel == ADC_CH_INTER_VREF) {
        channel = ADC_CH_VREFINT;
    } else if (p_user->channel == ADC_CH_INTER_TEMPER) {
        channel = ADC_CH_TEMPERATURE;
    } else if (p_user->channel == ADC_CH_INTER_VBAT) {
#if defined(GD32_SERIES_F10X)
        print_error("vbat channel not support on F10x.");
        return (-ERROR_CODE_NOT_SUPPORTED);
#else
        channel = ADC_CH_VBAT;
#endif
    } else if (p_user->pin_num != PIN_NUM_INVALID) {
        adc_channel_t ch = gd32_adc_pin2channel(p_user->pin_num);
        if (ch == ADC_CH_NONE) {
            print_error("adc pin invalid, pin=%d", p_user->pin_num);
            return (-ERROR_CODE_INVALID_PARAM);
        }
        channel = ch;
    } else if (p_user->channel < 16) {
        channel = p_user->channel;
    } else {
        return (-ERROR_CODE_INVALID_PARAM);
    }

    p_object->p_info = (gd32_adc_info_t*)htd_drv_malloc(sizeof(gd32_adc_info_t));
    ASSERT(p_object->p_info);
    htd_memset(p_object->p_info, 0, sizeof(gd32_adc_info_t));

    uint32_t adcx = p_object->p_config->instance;
    rcu_periph_clock_enable(p_object->p_config->rcu);

    // 上电 + 校准
    ADC_CTL1(adcx) |= ADC_CTL1_ADCON;
    if (gd32_adc_calibrate(adcx) != ERROR_CODE_SUCCESS) {
        htd_drv_free(p_object->p_info);
        p_object->p_info = NULL;
        return (-ERROR_CODE_FAILED);
    }

    p_handle->channel = channel;
    p_handle->oversample = p_user->oversample;
    p_handle->resolution = (p_user->resolution == 0) ? HTD_ADC_RESOLUTION_12BITS : p_user->resolution;
    p_handle->vref_onoff = p_user->vref_onoff;

    p_object->p_info->who = p_handle;
    p_object->p_info->resolution = p_handle->resolution;
    p_object->p_info->reference = 0;

    gd32_adc_channel_config(adcx, channel, gd32_adc_spt_code_get(p_user->oversample));
    print_debug("adc open success. idx=%u ch=%u res=%u", p_object->idx, channel, p_handle->resolution);
    return ERROR_CODE_SUCCESS;
}

// @brief 关闭
static int32_t drv_adc_close(htd_adc_handle_t* p_handle)
{
    gd32_adc_object_t* p_object = (gd32_adc_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    uint32_t adcx = p_object->p_config->instance;

    ADC_CTL0(adcx) = 0;
    ADC_CTL1(adcx) = 0;
    nvic_irq_disable(GD32_ADC_IRQN);
    rcu_periph_clock_disable(p_object->p_config->rcu);

    htd_drv_free(p_object->p_info);
    p_object->p_info = NULL;
    return ERROR_CODE_SUCCESS;
}

// @brief ADC 开关
static int32_t drv_adc_enable_set(htd_adc_handle_t* p_handle, bool is_enable)
{
    gd32_adc_object_t* p_object = (gd32_adc_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    uint32_t adcx = p_object->p_config->instance;
    if (is_enable) {
        ADC_CTL1(adcx) |= ADC_CTL1_ADCON;
        gd32_adc_channel_config(adcx, p_handle->channel, gd32_adc_spt_code_get(p_handle->oversample));
    } else {
        ADC_CTL1(adcx) &= ~ADC_CTL1_ADCON;
    }
    return ERROR_CODE_SUCCESS;
}

// @brief 配置模拟看门狗
static int32_t drv_adc_awd_config(htd_adc_handle_t* p_handle, htd_adc_awd_param_t* p_param)
{
    gd32_adc_object_t* p_object = (gd32_adc_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL || p_param == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    uint32_t adcx = p_object->p_config->instance;
    // 阈值按 12 位硬件位宽换算
    uint32_t shift = ADC_HW_BITS - p_handle->resolution;
    uint32_t up = (uint32_t)p_param->up_adc << shift;
    uint32_t low = (uint32_t)p_param->low_adc << shift;
    if (up > ADC_HW_MASK) {
        up = ADC_HW_MASK;
    }
    if (low > ADC_HW_MASK) {
        low = ADC_HW_MASK;
    }

    // 高阈值 [11:0]，低阈值 [27:16]
    ADC_WDHT(adcx) = (up & 0x0FFFU) | ((low & 0x0FFFU) << 16);
    ADC_CTL0(adcx) = (ADC_CTL0(adcx) & ~ADC_CTL0_WDCHSEL) | (p_handle->channel & 0x1FU);
    ADC_CTL0(adcx) |= ADC_CTL0_WDSC;             // 只监测单通道

    p_object->p_info->awd_channel = (adc_channel_t)p_handle->channel;
    p_object->p_info->awd_notify_handle = p_param->awd_notify_handle;
    if (p_param->awd_notify_handle) {
        ADC_CTL0(adcx) |= ADC_CTL0_WDEIE;        // 打开看门狗中断
        ADC_STAT(adcx) = ~ADC_STAT_WDE;
        nvic_irq_enable(GD32_ADC_IRQN, 3, 0);
    }
    ADC_CTL0(adcx) |= ADC_CTL0_RWDEN;              // 打开看门狗
    return ERROR_CODE_SUCCESS;
}

// @brief 关掉模拟看门狗
static int32_t drv_adc_awd_uninit(htd_adc_handle_t* p_handle)
{
    gd32_adc_object_t* p_object = (gd32_adc_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    uint32_t adcx = p_object->p_config->instance;

    ADC_CTL0(adcx) &= ~(ADC_CTL0_RWDEN | ADC_CTL0_WDEIE | ADC_CTL0_WDSC);
    ADC_STAT(adcx) = ~ADC_STAT_WDE;
    nvic_irq_disable(GD32_ADC_IRQN);
    p_object->p_info->awd_notify_handle = NULL;
    return ERROR_CODE_SUCCESS;
}

// @brief 快速取值
static int32_t drv_adc_fast_val_get(htd_adc_handle_t* p_handle, uint16_t* p_adc_val, uint32_t count)
{
    gd32_adc_object_t* p_object = (gd32_adc_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL || p_adc_val == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    uint32_t adcx = p_object->p_config->instance;
    uint32_t sum = 0;

    gd32_adc_channel_config(adcx, p_handle->channel, gd32_adc_spt_code_get(p_handle->oversample));
    for (uint32_t i=0; i<count; ++i) {
        uint16_t raw = 0;
        if (gd32_adc_convert_once(adcx, &raw) != ERROR_CODE_SUCCESS) {
            print_error("adc convert timeout.");
            return (-ERROR_CODE_TIMEOUT);
        }
        sum += raw;
    }
    *p_adc_val = (uint16_t)(sum / count);
    return ERROR_CODE_SUCCESS;
}

// @brief 获取 ADC 值和电压
static int32_t drv_adc_voltage_val_get(htd_adc_handle_t* p_handle, htd_adc_voltage_t* p_val, uint32_t count)
{
    gd32_adc_object_t* p_object = (gd32_adc_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL || p_val == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    uint32_t adcx = p_object->p_config->instance;
    uint32_t sum = 0;

    if (count == 0) {
        count = 1;
    }
    gd32_adc_channel_config(adcx, p_handle->channel, gd32_adc_spt_code_get(p_handle->oversample));
    for (uint32_t i=0; i<count; ++i) {
        uint16_t raw = 0;
        if (gd32_adc_convert_once(adcx, &raw) != ERROR_CODE_SUCCESS) {
            return (-ERROR_CODE_TIMEOUT);
        }
        sum += raw;
    }
    uint32_t raw_avg = sum / count;

    // 内部 Vref 采样一次，用于反推 VDDA
    if (p_object->p_info->reference == 0 && p_handle->channel != ADC_CH_VREFINT) {
        uint32_t save_ch = p_handle->channel;
        gd32_adc_reference_sample(p_object);
        gd32_adc_channel_config(adcx, save_ch, gd32_adc_spt_code_get(p_handle->oversample));
    }

    uint32_t vdda_mv = gd32_adc_vdda_get(p_object);
    uint32_t mv = raw_avg * vdda_mv / ADC_HW_MASK;

    // VBAT 通道在芯片内部是 1/3 分压
    if (p_handle->channel == ADC_CH_VBAT) {
        mv *= 3;
    }

    p_val->adc_val = gd32_adc_value_scale((uint16_t)raw_avg, p_handle->resolution);
    p_val->voltage_mv = (uint16_t)mv;
    p_val->resolution = p_handle->resolution;
    return ERROR_CODE_SUCCESS;
}

// @brief 毫伏转 ADC 值
// @note  返回值是按当前分辨率位宽的量纲，与 htd_adc_voltage_t.adc_val 可直接比较
static int32_t drv_adc_mv2adc_get(htd_adc_handle_t* p_handle, uint16_t* p_adc_val, uint16_t mv)
{
    gd32_adc_object_t* p_object = (gd32_adc_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL || p_adc_val == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    uint32_t vdda_mv = gd32_adc_vdda_get(p_object);
    uint32_t mask = gd32_adc_resolution_mask_get(p_handle->resolution);
    // 电压 → 12 位原值 → 目标位宽
    uint32_t raw12 = (uint32_t)mv * ADC_HW_MASK / vdda_mv;
    *p_adc_val = gd32_adc_value_scale((uint16_t)raw12, p_handle->resolution);
    (void)mask;
    return ERROR_CODE_SUCCESS;
}

// @brief 控制句柄
static int32_t drv_adc_ctrl_handle(void* handle, htd_adc_cmd_t cmd, void* p_param, uint32_t param_len)
{
    htd_adc_handle_t* p_handle = (htd_adc_handle_t*)handle;
    if (cmd == HTD_ADC_CMD_OPEN) {
        return drv_adc_open(p_handle, (const htd_adc_user_config_t*)p_param);
    } else if (cmd == HTD_ADC_CMD_CLOSE) {
        return drv_adc_close(p_handle);
    } else if (cmd == HTD_ADC_CMD_ENABLE) {
        return drv_adc_enable_set(p_handle, true);
    } else if (cmd == HTD_ADC_CMD_DISABLE) {
        return drv_adc_enable_set(p_handle, false);
    } else if (cmd == HTD_ADC_CMD_AWD_ENABLE) {
        return drv_adc_awd_config(p_handle, (htd_adc_awd_param_t*)p_param);
    } else if (cmd == HTD_ADC_CMD_AWD_DISABLE) {
        return drv_adc_awd_uninit(p_handle);
    } else if (cmd == HTD_ADC_CMD_VALTAGE_GET) {
        return drv_adc_voltage_val_get(p_handle, (htd_adc_voltage_t*)p_param, (uint32_t)param_len);
    } else if (cmd == HTD_ADC_CMD_FAST_VAL_GET) {
        return drv_adc_fast_val_get(p_handle, (uint16_t*)p_param, (uint32_t)param_len);
    } else if (cmd == HTD_ADC_CMD_MV2ADC) {
        return drv_adc_mv2adc_get(p_handle, (uint16_t*)p_param, (uint16_t)param_len);
    }
    return (-ERROR_CODE_NOT_SUPPORTED);
}

//////////////////////////////////////////////////////////////////////
// @brief 看门狗中断处理：四个系列共用一个向量，逐个 ADC 检查标志
static void gd32_adc_awd_handle(uint32_t idx)
{
    if (idx >= ADC_OBJECT_COUNT) {
        return ;
    }
    gd32_adc_object_t* p_object = &m_adc_objects[idx];
    if (p_object->p_info == NULL) {
        return ;
    }
    uint32_t adcx = p_object->p_config->instance;
    if ((ADC_STAT(adcx) & ADC_STAT_WDE) == 0) {
        return ;
    }
    ADC_STAT(adcx) = ~ADC_STAT_WDE;
    if (p_object->p_info->awd_notify_handle) {
        p_object->p_info->awd_notify_handle();
    }
}

//////////////////////////////////////////////////////////////////////
#if defined(BSP_USING_ADC1) && defined(ADC0)
    static const gd32_adc_config_t m_adc0_config = {ADC0, RCU_ADC0};
    HTD_DEV_REGISTER(adc1, HTD_ADC_DEV_IDENTIFY, drv_adc_ctrl_handle, &m_adc_objects[ADC0_INDEX]);
#endif
#if defined(BSP_USING_ADC2) && defined(ADC1)
    static const gd32_adc_config_t m_adc1_config = {ADC1, RCU_ADC1};
    HTD_DEV_REGISTER(adc2, HTD_ADC_DEV_IDENTIFY, drv_adc_ctrl_handle, &m_adc_objects[ADC1_INDEX]);
#endif
#if defined(BSP_USING_ADC3) && defined(ADC2) && defined(RCU_ADC2)
    static const gd32_adc_config_t m_adc2_config = {ADC2, RCU_ADC2};
    HTD_DEV_REGISTER(adc3, HTD_ADC_DEV_IDENTIFY, drv_adc_ctrl_handle, &m_adc_objects[ADC2_INDEX]);
#endif

#if defined(GD32_SERIES_F4XX)
    // @brief F4xx 三个 ADC 共用一个中断向量
    void GD32_ADC_IRQ_VECTOR(void)
    {
        gd32_adc_awd_handle(ADC0_INDEX);
        gd32_adc_awd_handle(ADC1_INDEX);
        gd32_adc_awd_handle(ADC2_INDEX);
    }
#else
    // @brief ADC0/ADC1 共用中断向量
    void ADC0_1_IRQHandler(void)
    {
        gd32_adc_awd_handle(ADC0_INDEX);
        gd32_adc_awd_handle(ADC1_INDEX);
    }
    #if defined(ADC2) && defined(RCU_ADC2)
    // @brief ADC2 独立中断向量
    void ADC2_IRQHandler(void)
    {
        gd32_adc_awd_handle(ADC2_INDEX);
    }
    #endif
#endif

// @brief 初始化
static int32_t drv_adc_init(void)
{
    htd_memset(m_adc_objects, 0, sizeof(m_adc_objects));
    for (uint32_t i=0; i<ADC_OBJECT_COUNT; ++i) {
        m_adc_objects[i].idx = (uint8_t)i;
        m_adc_objects[i].p_config = NULL;
    }
#if defined(BSP_USING_ADC1) && defined(ADC0)
    m_adc_objects[ADC0_INDEX].p_config = &m_adc0_config;
#endif
#if defined(BSP_USING_ADC2) && defined(ADC1)
    m_adc_objects[ADC1_INDEX].p_config = &m_adc1_config;
#endif
#if defined(BSP_USING_ADC3) && defined(ADC2) && defined(RCU_ADC2)
    m_adc_objects[ADC2_INDEX].p_config = &m_adc2_config;
#endif
    return ERROR_CODE_SUCCESS;
}
DEVICE_INIT_FUNC_REGISTER(drv_adc_init);

#endif /* BSP_USING_ADCx */
