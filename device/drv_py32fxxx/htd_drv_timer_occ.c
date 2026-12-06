// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4           // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.tim_occ"
#include "htd_drv_common.h"
#include "htd_drv_clock.h"
#include "htd_device.h"


#if defined(BSP_USING_TIM1_MODE_OCC) || defined(BSP_USING_TIM2_MODE_OCC) || defined(BSP_USING_TIM3_MODE_OCC) || defined(BSP_USING_TIM4_MODE_OCC) || \
    defined(BSP_USING_TIM5_MODE_OCC) || defined(BSP_USING_TIM6_MODE_OCC) || defined(BSP_USING_TIM7_MODE_OCC) || defined(BSP_USING_TIM8_MODE_OCC) || \
    defined(BSP_USING_TIM9_MODE_OCC) || defined(BSP_USING_TIM10_MODE_OCC)|| defined(BSP_USING_TIM11_MODE_OCC)|| defined(BSP_USING_TIM12_MODE_OCC)|| \
    defined(BSP_USING_TIM13_MODE_OCC)|| defined(BSP_USING_TIM14_MODE_OCC)
//////////////////////////////////////////////////////////////////////
#include "htd_drv_timer.h"

enum {
    #if defined(BSP_USING_TIM1_MODE_OCC) && defined(TIM1)
        OCC1_INDEX,
    #endif
    #if defined(BSP_USING_TIM2_MODE_OCC) && defined(TIM2)
        OCC2_INDEX,
    #endif
    #if defined(BSP_USING_TIM3_MODE_OCC) && defined(TIM3)
        OCC3_INDEX,
    #endif
    #if defined(BSP_USING_TIM4_MODE_OCC) && defined(TIM4)
        OCC4_INDEX,
    #endif
    #if defined(BSP_USING_TIM5_MODE_OCC) && defined(TIM5)
        OCC5_INDEX,
    #endif
    #if defined(BSP_USING_TIM6_MODE_OCC) && defined(TIM6)
        OCC6_INDEX,
    #endif
    #if defined(BSP_USING_TIM7_MODE_OCC) && defined(TIM7)
        OCC7_INDEX,
    #endif
    #if defined(BSP_USING_TIM8_MODE_OCC) && defined(TIM8)
        OCC8_INDEX,
    #endif
    #if defined(BSP_USING_TIM9_MODE_OCC) && defined(TIM9)
        OCC9_INDEX,
    #endif
    #if defined(BSP_USING_TIM10_MODE_OCC) && defined(TIM10)
        OCC10_INDEX,
    #endif
    #if defined(BSP_USING_TIM11_MODE_OCC) && defined(TIM11)
        OCC11_INDEX,
    #endif
    #if defined(BSP_USING_TIM12_MODE_OCC) && defined(TIM12)
        OCC12_INDEX,
    #endif
    #if defined(BSP_USING_TIM13_MODE_OCC) && defined(TIM13)
        OCC13_INDEX,
    #endif
    #if defined(BSP_USING_TIM14_MODE_OCC) && defined(TIM14)
        OCC14_INDEX,
    #endif
    OCC_ENABLE_COUNT,
};

typedef struct {
    TIM_TypeDef *instance;
    IRQn_Type irq_type;
    pin_num_t pin_num[4];
    uint8_t pin_num_af[4];
    void* dma_handle[4];
    uint8_t dma_request[4];
} py32_occ_config_t;

typedef struct {
    uint32_t ch_use;
    htd_occ_handle_t *who[4];
    py32_dma_ch_t dma_ch[4];
} py32_occ_info_t;

typedef struct {
    const py32_occ_config_t *p_config;
    py32_occ_info_t* p_info;
} py32_occ_object_t;
static py32_occ_object_t m_occ_objects[OCC_ENABLE_COUNT];



//////////////////////////////////////////////////////////////////////
// @brief 初始化 DMA; 这里只使用普通 DMA 模式，只能开通一次，通用性较强；
static int32_t py32_occ_dma_init(py32_occ_object_t* p_object, uint8_t ch_idx)
{
    const py32_occ_config_t * p_config = p_object->p_config;
    if (p_config->dma_handle[ch_idx] == NULL) {
        return (-ERROR_CODE_NOT_SUPPORTED);
    }

    // 注册 DMA
    htd_occ_handle_t* p_handle = p_object->p_info->who[ch_idx];
    py32_dma_ch_t* p_dma = &p_object->p_info->dma_ch[ch_idx];
    drv_dma_ch_register(true, p_dma, p_config->dma_handle[ch_idx]);
    // 使能时钟
    drv_clock_dma_enable(p_dma->ll_instance, true);
    // 去初始化 DMA
    LL_DMA_DeInit(p_dma->ll_instance, p_dma->channel);
    // 初始化 DMA
    LL_DMA_InitTypeDef dma_init = {0};
    if (ch_idx == 0) {
        dma_init.PeriphOrM2MSrcAddress  = (uint32_t)&(p_config->instance->CCR1);
    } else if (ch_idx == 1) {
        dma_init.PeriphOrM2MSrcAddress  = (uint32_t)&(p_config->instance->CCR2);
    } else if (ch_idx == 2) {
        dma_init.PeriphOrM2MSrcAddress  = (uint32_t)&(p_config->instance->CCR3);
    } else {
        dma_init.PeriphOrM2MSrcAddress  = (uint32_t)&(p_config->instance->CCR4);
    }
    dma_init.MemoryOrM2MDstAddress = (uint32_t)p_handle->p_pulse_array;
    dma_init.NbData = p_handle->pulse_array_size;
    dma_init.Mode = LL_DMA_MODE_NORMAL; 
    dma_init.Direction = LL_DMA_DIRECTION_MEMORY_TO_PERIPH;
    dma_init.PeriphOrM2MSrcIncMode = LL_DMA_PERIPH_NOINCREMENT;
    dma_init.MemoryOrM2MDstIncMode = LL_DMA_MEMORY_INCREMENT;
    dma_init.PeriphOrM2MSrcDataSize = LL_DMA_PDATAALIGN_HALFWORD;
    dma_init.MemoryOrM2MDstDataSize = LL_DMA_MDATAALIGN_HALFWORD;
    dma_init.Priority = LL_DMA_PRIORITY_VERYHIGH;
    LL_DMA_Init(p_dma->ll_instance, p_dma->channel, &dma_init);
    // 映射dma 将 TIM2_UP 的 DMA 请求映射到 DMA1 通道1
    drv_dma_ch_map(p_dma->ll_instance, p_dma->channel, p_config->dma_request[ch_idx]);
    // DMA 关联定时器更新事件
    if (ch_idx == 0) {
        LL_TIM_EnableDMAReq_CC1(p_config->instance);
    } else if (ch_idx == 1) {
        LL_TIM_EnableDMAReq_CC2(p_config->instance);
    } else if (ch_idx == 2) {
        LL_TIM_EnableDMAReq_CC3(p_config->instance);
    } else {
        LL_TIM_EnableDMAReq_CC4(p_config->instance);
    }
    // 配置中断
    LL_DMA_EnableIT_TC(p_dma->ll_instance, p_dma->channel);
    NVIC_SetPriority(p_dma->irqn, 0);
    NVIC_EnableIRQ(p_dma->irqn);
    // 使能DMA通道
    LL_DMA_EnableChannel(p_dma->ll_instance, p_dma->channel);
    print_warning("dma init finish. ch_idx=%u, dma_ch=%d", ch_idx, p_dma->channel);
    return ERROR_CODE_SUCCESS;
}

// @brief 去初始化 DMA
static int32_t py32_occ_dma_uninit(py32_occ_object_t* p_object, uint8_t ch_idx)
{
    const py32_occ_config_t * p_config = p_object->p_config;
    if (p_config->dma_handle[ch_idx] == NULL) {
        return (-ERROR_CODE_NOT_SUPPORTED);
    }
    
    py32_dma_ch_t* p_dma = &p_object->p_info->dma_ch[ch_idx];
    if (p_dma->ll_instance == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }

    // 去初始化 DMA
    LL_DMA_DeInit(p_dma->ll_instance, p_dma->channel);
    // 关中断
    NVIC_DisableIRQ(p_dma->irqn);
    LL_DMA_DisableIT_TC(p_dma->ll_instance, p_dma->channel);
    // 使能DMA通道
    LL_DMA_DisableChannel(p_dma->ll_instance, p_dma->channel);
    // 禁用DMA关联
    if (ch_idx == 0) {
        LL_TIM_DisableDMAReq_CC1(p_config->instance);
    } else if (ch_idx == 1) {
        LL_TIM_DisableDMAReq_CC2(p_config->instance);
    } else if (ch_idx == 2) {
        LL_TIM_DisableDMAReq_CC3(p_config->instance);
    } else {
        LL_TIM_DisableDMAReq_CC4(p_config->instance);
    }
    // 禁用时钟
    drv_clock_dma_enable(p_dma->ll_instance, false);
    // 注销 DMA
    drv_dma_ch_unregister(p_config->dma_handle[ch_idx]);
    htd_memset(p_dma, 0, sizeof(py32_dma_ch_t));
    return ERROR_CODE_SUCCESS;
}

// @brief 暂停
static void py32_occ_ch_stop(TIM_TypeDef *instance, uint32_t ch_idx)
{
    if (ch_idx == 0) {
        LL_TIM_DisableIT_CC1(instance);
        LL_TIM_CC_DisableChannel(instance, py32_tim_channel_table[ch_idx]);
        LL_TIM_ClearFlag_CC1(instance);
    } else if (ch_idx == 1) {
        LL_TIM_DisableIT_CC2(instance);
        LL_TIM_CC_DisableChannel(instance, py32_tim_channel_table[ch_idx]);
        LL_TIM_ClearFlag_CC2(instance);
    } else if (ch_idx == 2) {
        LL_TIM_DisableIT_CC3(instance);
        LL_TIM_CC_DisableChannel(instance, py32_tim_channel_table[ch_idx]);
        LL_TIM_ClearFlag_CC3(instance);
    } else if (ch_idx == 3) {
        LL_TIM_DisableIT_CC4(instance);
        LL_TIM_CC_DisableChannel(instance, py32_tim_channel_table[ch_idx]);
        LL_TIM_ClearFlag_CC4(instance);
    } else {
        return ;
    }
}

// @brief 创建定时器
static int32_t drv_occ_open(htd_occ_handle_t* p_handle)
{
    py32_occ_object_t* p_object = (py32_occ_object_t*)p_handle->p_dev->p_object;
    const py32_occ_config_t* p_config = p_object->p_config;
    
    uint32_t ch_idx;
    for (ch_idx=0; ch_idx<ARRAY_COUNT(p_config->pin_num); ch_idx++) {
        if (p_config->pin_num[ch_idx] != PIN_NUM_INVALID && p_config->pin_num[ch_idx] == p_handle->pin_num) {
            break;
        }
    }
    if (ch_idx >= ARRAY_COUNT(p_config->pin_num)) {
        return (-ERROR_CODE_NOT_SUPPORTED);
    }
    // 判断是否已经打开
    if (p_object->p_info && p_object->p_info->who[ch_idx]) {
        print_error("occ has opened.");
        return (-ERROR_CODE_BUSY);
    }

    p_handle->freq_hz = py32_timer_clock_get(p_config->instance);
    if (NULL == p_object->p_info) {
        p_object->p_info = (py32_occ_info_t*)htd_drv_malloc(sizeof(py32_occ_info_t));
        ASSERT(p_object->p_info);
        htd_memset(p_object->p_info, 0, sizeof(py32_occ_info_t));
        
        // 使能定时器时钟
        drv_clock_timer_enable(p_config->instance, true);
        LL_TIM_DeInit(p_config->instance);
        py32_occ_ch_stop(p_config->instance, ch_idx);
        // 禁用预加载功能
        LL_TIM_DisableARRPreload(p_config->instance);
        for (uint32_t i=0; i<ARRAY_COUNT(p_config->pin_num); i++) {
            if (p_config->pin_num[ch_idx] != PIN_NUM_INVALID) {
                LL_TIM_OC_DisablePreload(p_config->instance, py32_tim_channel_table[ch_idx]);
            }
        }
        
        // 初始化定时器
        LL_TIM_InitTypeDef tim_init = {0};
        tim_init.ClockDivision = LL_TIM_CLOCKDIVISION_DIV1;
        tim_init.CounterMode = LL_TIM_COUNTERMODE_UP;
        tim_init.Prescaler = p_handle->prescaler;
        tim_init.Autoreload = 0xffff;
        tim_init.RepetitionCounter = 0;
        LL_TIM_Init(p_config->instance, &tim_init); 
        // 使能定时器中断
        HAL_NVIC_SetPriority(p_config->irq_type, 0, 0);
        HAL_NVIC_EnableIRQ(p_config->irq_type);
        // 使能主输出
        if (p_config->instance == TIM1 || p_config->instance == TIM8) {
            LL_TIM_EnableAllOutputs(p_config->instance);
        }
        // 定时器开始计数
        LL_TIM_EnableCounter(p_config->instance);
    } else {
        py32_occ_ch_stop(p_config->instance, ch_idx);
    }

    py32_occ_info_t* p_info = p_object->p_info;
    __SET_BIT(p_info->ch_use, ch_idx);
    p_info->who[ch_idx] = p_handle;
    p_handle->prescaler = LL_TIM_GetPrescaler(p_config->instance);
    p_handle->freq_hz /= (p_handle->prescaler + 1);

    // 配置引脚
    drv_pin_af_occ(p_handle->pin_num, p_object->p_config->pin_num_af[ch_idx], (p_handle->mode == HTD_OCC_MODE_HL) ? 0 : 1);
    print_warning("occ open success. ch_idx=%d", ch_idx);
    return ERROR_CODE_SUCCESS;
}

// @brief 销毁定时器
static int32_t drv_occ_cc_close(htd_occ_handle_t* p_handle)
{
    py32_occ_object_t* p_object = (py32_occ_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }
	
    const py32_occ_config_t* p_config = p_object->p_config;
    py32_occ_info_t* p_info = p_object->p_info;
    bool found = false;
    for (uint32_t i=0; i<ARRAY_COUNT(p_info->who); ++i) {
        if (p_handle == p_info->who[i]) {
            py32_occ_dma_uninit(p_object, i);
            py32_occ_ch_stop(p_config->instance, i);
            __CLR_BIT(p_info->ch_use, i);
            p_info->who[i] = NULL;
            found = true;
            break;
        }
    }
    if (!found) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    
    if (p_info->ch_use == 0) {
        htd_drv_free(p_info);
        p_object->p_info = NULL;
        // 关闭定时器
        HAL_NVIC_DisableIRQ(p_config->irq_type);
        LL_TIM_DisableCounter(p_config->instance);
        LL_TIM_DeInit(p_config->instance);
        if (p_config->instance == TIM1 || p_config->instance == TIM8) {
            LL_TIM_DisableAllOutputs(p_config->instance);
        }
        drv_clock_timer_enable(p_config->instance, false);
    }
    return 0;
}

// @brief 启动定时器
static int32_t drv_occ_cc_start(htd_occ_handle_t* p_handle)
{
    py32_occ_object_t* p_object = (py32_occ_object_t*)p_handle->p_dev->p_object;
    TIM_TypeDef *instance = p_object->p_config->instance;
    py32_occ_info_t* p_info = p_object->p_info;

    uint32_t add_tick, i;
    LL_TIM_OC_InitTypeDef oc_init = {0};
    oc_init.OCMode = LL_TIM_OCMODE_TOGGLE;              // 反转模式
    oc_init.OCState = LL_TIM_OCSTATE_ENABLE;            // 使能输出

    p_handle->pulse_array_offset = 0;
    p_handle->last_pin_level = 0;
    if (p_handle->mode == HTD_OCC_MODE_HL) {
        oc_init.OCPolarity = LL_TIM_OCPOLARITY_HIGH;
        if ((p_handle->pulse_array_size & 0x01)) {
            p_handle->last_pin_level = 1;
        }
    } else {
        oc_init.OCPolarity = LL_TIM_OCPOLARITY_LOW;
        if ((p_handle->pulse_array_size & 0x01) == 0) {
            p_handle->last_pin_level = 1;
        }
    }
    add_tick = p_handle->freq_hz / 1000;   // 1ms之后再触发
    if (add_tick > 65535) {
        add_tick = 65535;
    }

    oc_init.CompareValue = LL_TIM_GetCounter(instance) + add_tick;
    // 修改剩下所有比较值
    oc_init.CompareValue &= 0xffff;
    p_handle->p_pulse_array[0] += oc_init.CompareValue;
    for (i=1; i<p_handle->pulse_array_size; ++i) {
        p_handle->p_pulse_array[i] += p_handle->p_pulse_array[i-1];
    }
    
    if (p_handle == p_info->who[0]) {
        // 初始化 CC
        LL_TIM_OC_Init(instance, LL_TIM_CHANNEL_CH1, &oc_init);
        if (py32_occ_dma_init(p_object, 0) != ERROR_CODE_SUCCESS) {
            LL_TIM_EnableIT_CC1(instance);
        }
    } else if (p_handle == p_info->who[1]) {
        // 初始化 CC
        LL_TIM_OC_Init(instance, LL_TIM_CHANNEL_CH2, &oc_init);
        if (py32_occ_dma_init(p_object, 1) != ERROR_CODE_SUCCESS) {
            LL_TIM_EnableIT_CC2(instance);
        }
    } else if (p_handle == p_info->who[2]) {
        // 初始化 CC
        LL_TIM_OC_Init(instance, LL_TIM_CHANNEL_CH3, &oc_init);
        if (py32_occ_dma_init(p_object, 2) != ERROR_CODE_SUCCESS) {
            LL_TIM_EnableIT_CC3(instance);
        }
    } else if (p_handle == p_info->who[3]) {
        // 初始化 CC
        LL_TIM_OC_Init(instance, LL_TIM_CHANNEL_CH4, &oc_init);
        if (py32_occ_dma_init(p_object, 3) != ERROR_CODE_SUCCESS) {
            LL_TIM_EnableIT_CC4(instance);
        }
    } else {
        return (-ERROR_CODE_FAILED);
    }
    p_handle->state = HTD_OCC_STATE_START;
    return ERROR_CODE_SUCCESS;
}

// @brief 停止定时器
static int32_t drv_occ_cc_stop(htd_occ_handle_t* p_handle)
{
    uint32_t i;
    py32_occ_object_t* p_object = (py32_occ_object_t*)p_handle->p_dev->p_object;
    TIM_TypeDef *instance = p_object->p_config->instance;
    for (i=0; i<ARRAY_COUNT(p_object->p_info->who); ++i) {
        if (p_object->p_info->who[i] == p_handle) {
            py32_occ_dma_uninit(p_object, i);
            py32_occ_ch_stop(instance, i);
            break;
        }
    }
    p_handle->state = HTD_OCC_STATE_STOP;
    p_handle->pulse_array_offset = 0;
    if (p_handle->occ_stop_notify_handle) {
        p_handle->occ_stop_notify_handle(p_handle);
    }
    return ERROR_CODE_SUCCESS;
}

// @brief 控制句柄
static int32_t drv_occ_ctrl_handle(void* handle, htd_occ_cmd_t cmd, void* p_param, uint32_t param_len)
{
    htd_occ_handle_t* p_handle = (htd_occ_handle_t*)handle;
    if (cmd == HTD_OCC_CMD_OPEN) {
        return drv_occ_open(p_handle);
    } 
    if (cmd == HTD_OCC_CMD_CLOSE) {
        return drv_occ_cc_close(p_handle);
    }
    if (cmd == HTD_OCC_CMD_START) {
        return drv_occ_cc_start(p_handle);
    }
    if (cmd == HTD_OCC_CMD_STOP) {
        return drv_occ_cc_stop(p_handle);
    }
    return (-ERROR_CODE_INVALID_PARAM);
}

// @brief 中断句柄
static void drv_occ_irq_handle(py32_occ_object_t* p_object, uint8_t channel_idx)
{
    htd_occ_handle_t* p_handle = p_object->p_info->who[channel_idx];
    if (p_handle == NULL) {
        return;
    }

    if (p_handle->p_pulse_array && p_handle->pulse_array_offset < p_handle->pulse_array_size) {
        if (channel_idx == 0) {
            LL_TIM_OC_SetCompareCH1(p_object->p_config->instance, p_handle->p_pulse_array[p_handle->pulse_array_offset]);
        } else if (channel_idx == 1) {
            LL_TIM_OC_SetCompareCH2(p_object->p_config->instance, p_handle->p_pulse_array[p_handle->pulse_array_offset]);
        } else if (channel_idx == 2) {
            LL_TIM_OC_SetCompareCH3(p_object->p_config->instance, p_handle->p_pulse_array[p_handle->pulse_array_offset]);
        } else {
            LL_TIM_OC_SetCompareCH4(p_object->p_config->instance, p_handle->p_pulse_array[p_handle->pulse_array_offset]);
        } 
        
        p_handle->pulse_array_offset++;
        if (p_handle->pulse_array_offset >= p_handle->pulse_array_size) {
            // 设置为固定模式
            if (p_handle->last_pin_level) {
                LL_TIM_OC_SetMode(p_object->p_config->instance, py32_tim_channel_table[channel_idx], LL_TIM_OCMODE_FORCED_ACTIVE);
            } else {
                LL_TIM_OC_SetMode(p_object->p_config->instance, py32_tim_channel_table[channel_idx], LL_TIM_OCMODE_FORCED_INACTIVE);
            }
            if (p_handle->occ_stop_notify_handle) {
                p_handle->occ_stop_notify_handle(p_handle);
            }
            p_handle->state = HTD_OCC_STATE_STOP;
        }
        return;
    }
    //drv_occ_cc_stop(p_handle);
    return;
}

// @brief 
static void drv_occ_dma_irq_handle(py32_occ_object_t* p_object, uint8_t channel_idx)
{
    htd_occ_handle_t* p_handle = p_object->p_info->who[channel_idx];
    if (p_handle == NULL) {
        return;
    }

    // 清中断标记位
    uint8_t dma_channel = p_object->p_info->dma_ch[channel_idx].channel;
    DMA_TypeDef* dma_instance = p_object->p_info->dma_ch[channel_idx].ll_instance;
    if (dma_channel == LL_DMA_CHANNEL_1 && LL_DMA_IsActiveFlag_TC1(dma_instance)) {
        LL_DMA_ClearFlag_TC1(dma_instance);
    } else if (dma_channel == LL_DMA_CHANNEL_2 && LL_DMA_IsActiveFlag_TC2(dma_instance)) {
        LL_DMA_ClearFlag_TC2(dma_instance);
    } else if (dma_channel == LL_DMA_CHANNEL_3 && LL_DMA_IsActiveFlag_TC3(dma_instance)) {
        LL_DMA_ClearFlag_TC3(dma_instance);
    } else if (dma_channel == LL_DMA_CHANNEL_4 && LL_DMA_IsActiveFlag_TC4(dma_instance)) {
        LL_DMA_ClearFlag_TC4(dma_instance);
    } else if (dma_channel == LL_DMA_CHANNEL_5 && LL_DMA_IsActiveFlag_TC5(dma_instance)) {
        LL_DMA_ClearFlag_TC5(dma_instance);
    } else if (dma_channel == LL_DMA_CHANNEL_6 && LL_DMA_IsActiveFlag_TC6(dma_instance)) {
        LL_DMA_ClearFlag_TC6(dma_instance);
    } else if (dma_channel == LL_DMA_CHANNEL_7 && LL_DMA_IsActiveFlag_TC7(dma_instance)) {
        LL_DMA_ClearFlag_TC7(dma_instance);
    } else {
        print_error("occ dma irq. dma_channel=%d", dma_channel);
        return;
    }

    py32_occ_dma_uninit(p_object, channel_idx);
    if (p_handle->last_pin_level) {
        LL_TIM_OC_SetMode(p_object->p_config->instance, py32_tim_channel_table[channel_idx], LL_TIM_OCMODE_FORCED_ACTIVE);
    } else {
        LL_TIM_OC_SetMode(p_object->p_config->instance, py32_tim_channel_table[channel_idx], LL_TIM_OCMODE_FORCED_INACTIVE);
    }
    if (p_handle->occ_stop_notify_handle) {
        p_handle->occ_stop_notify_handle(p_handle);
    }
    p_handle->state = HTD_OCC_STATE_STOP;
    print_debug("occ dma finish");
}



//////////////////////////////////////////////////////////////////////
#if defined(BSP_USING_TIM1_MODE_OCC) && defined(TIM1)
    void HTD_TIM1_CH1_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC1_INDEX], 0);}
    void HTD_TIM1_CH2_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC1_INDEX], 1);}
    void HTD_TIM1_CH3_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC1_INDEX], 2);}
    void HTD_TIM1_CH4_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC1_INDEX], 3);}
    void HTD_TIM1_CH1_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC1_INDEX], 0);}
    void HTD_TIM1_CH2_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC1_INDEX], 1);}
    void HTD_TIM1_CH3_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC1_INDEX], 2);}
    void HTD_TIM1_CH4_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC1_INDEX], 3);}
    static const py32_occ_config_t m_OCC1_config = {
        .instance = TIM1,
        .irq_type = HTD_TIM1_CC_IRQn,
        .pin_num = {PIN_NUM_GET(A, 8), PIN_NUM_GET(A, 9), PIN_NUM_GET(A, 10), PIN_NUM_GET(A, 11)},
        .pin_num_af = {LL_GPIO_AF_4, LL_GPIO_AF_4, LL_GPIO_AF_4, LL_GPIO_AF_4},
    #if defined(BSP_TIM1_USING_DMA)
        .dma_request = {DMA_CHANNEL_MAP_TIM1_CH1, DMA_CHANNEL_MAP_TIM1_CH2, DMA_CHANNEL_MAP_TIM1_CH3, DMA_CHANNEL_MAP_TIM1_CH4},
        .dma_handle = {&HTD_TIM1_CH1_DMA_OCC_IRQHandler, &HTD_TIM1_CH2_DMA_OCC_IRQHandler, &HTD_TIM1_CH3_DMA_OCC_IRQHandler, &HTD_TIM1_CH4_DMA_OCC_IRQHandler},
    #else
        .dma_handle = {NULL, NULL, NULL, NULL},
    #endif
    };
    HTD_DEV_REGISTER(occ1, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[OCC1_INDEX]);
#endif 
#if defined(BSP_USING_TIM2_MODE_OCC) && defined(TIM2)
    void HTD_TIM2_CH1_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC2_INDEX], 0);}
    void HTD_TIM2_CH2_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC2_INDEX], 1);}
    void HTD_TIM2_CH3_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC2_INDEX], 2);}
    void HTD_TIM2_CH4_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC2_INDEX], 3);}
    void HTD_TIM2_CH1_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC2_INDEX], 0);}
    void HTD_TIM2_CH2_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC2_INDEX], 1);}
    void HTD_TIM2_CH3_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC2_INDEX], 2);}
    void HTD_TIM2_CH4_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC2_INDEX], 3);}
    static const py32_occ_config_t m_OCC2_config = {
        .instance = TIM2,
        .irq_type = HTD_TIM2_CC_IRQn,
        .pin_num = {PIN_NUM_GET(A, 15), PIN_NUM_GET(B, 3), PIN_NUM_GET(B, 10), PIN_NUM_GET(B, 11)},
        .pin_num_af = {LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6},
    #if defined(BSP_TIM2_USING_DMA)
        .dma_request = {DMA_CHANNEL_MAP_TIM2_CH1, DMA_CHANNEL_MAP_TIM2_CH2, DMA_CHANNEL_MAP_TIM2_CH3, DMA_CHANNEL_MAP_TIM2_CH4},
        .dma_handle = {&HTD_TIM2_CH1_DMA_OCC_IRQHandler, &HTD_TIM2_CH2_DMA_OCC_IRQHandler, &HTD_TIM2_CH3_DMA_OCC_IRQHandler, &HTD_TIM2_CH4_DMA_OCC_IRQHandler},
    #else
        .dma_handle = {NULL, NULL, NULL, NULL},
    #endif
    };
    HTD_DEV_REGISTER(occ2, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[OCC2_INDEX]);
#endif
#if defined(BSP_USING_TIM3_MODE_OCC) && defined(TIM3)
    void HTD_TIM3_CH1_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC3_INDEX], 0);}
    void HTD_TIM3_CH2_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC3_INDEX], 1);}
    void HTD_TIM3_CH3_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC3_INDEX], 2);}
    void HTD_TIM3_CH4_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC3_INDEX], 3);}
    void HTD_TIM3_CH1_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC3_INDEX], 0);}
    void HTD_TIM3_CH2_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC3_INDEX], 1);}
    void HTD_TIM3_CH3_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC3_INDEX], 2);}
    void HTD_TIM3_CH4_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC3_INDEX], 3);}
    static const py32_occ_config_t m_OCC3_config = {
        .instance = TIM3,
        .irq_type = HTD_TIM3_CC_IRQn,
        .pin_num = {PIN_NUM_GET(B, 4), PIN_NUM_GET(B, 5), PIN_NUM_GET(B, 0), PIN_NUM_GET(B, 1)},
        .pin_num_af = {LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6},
    #if defined(BSP_TIM3_USING_DMA)
        .dma_request = {DMA_CHANNEL_MAP_TIM3_CH1, DMA_CHANNEL_MAP_TIM3_CH2, DMA_CHANNEL_MAP_TIM3_CH3, DMA_CHANNEL_MAP_TIM3_CH4},
        .dma_handle = {&HTD_TIM3_CH1_DMA_OCC_IRQHandler, &HTD_TIM3_CH2_DMA_OCC_IRQHandler, &HTD_TIM3_CH3_DMA_OCC_IRQHandler, &HTD_TIM3_CH4_DMA_OCC_IRQHandler},
    #else
        .dma_handle = {NULL, NULL, NULL, NULL},
    #endif
    };
    HTD_DEV_REGISTER(occ3, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[OCC3_INDEX]);
#endif
#if defined(BSP_USING_TIM4_MODE_OCC) && defined(TIM4)
    void HTD_TIM4_CH1_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC4_INDEX], 0);}
    void HTD_TIM4_CH2_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC4_INDEX], 1);}
    void HTD_TIM4_CH3_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC4_INDEX], 2);}
    void HTD_TIM4_CH4_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC4_INDEX], 3);}
    void HTD_TIM4_CH1_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC4_INDEX], 0);}
    void HTD_TIM4_CH2_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC4_INDEX], 1);}
    void HTD_TIM4_CH3_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC4_INDEX], 2);}
    void HTD_TIM4_CH4_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC4_INDEX], 3);}
    static const py32_occ_config_t m_OCC4_config = {
        .instance = TIM4,
        .irq_type = HTD_TIM4_CC_IRQn,
        .pin_num = {PIN_NUM_GET(B, 6), PIN_NUM_GET(B, 7), PIN_NUM_GET(B, 8), PIN_NUM_GET(B, 9)},
        .pin_num_af = {LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6},
    #if defined(BSP_TIM4_USING_DMA)
        .dma_request = {DMA_CHANNEL_MAP_TIM4_CH1, DMA_CHANNEL_MAP_TIM4_CH2, DMA_CHANNEL_MAP_TIM4_CH3, DMA_CHANNEL_MAP_TIM4_CH4},
        .dma_handle = {&HTD_TIM4_CH1_DMA_OCC_IRQHandler, &HTD_TIM4_CH2_DMA_OCC_IRQHandler, &HTD_TIM4_CH3_DMA_OCC_IRQHandler, &HTD_TIM4_CH4_DMA_OCC_IRQHandler},
    #else
        .dma_handle = {NULL, NULL, NULL, NULL},
    #endif
    };
    HTD_DEV_REGISTER(occ4, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[OCC4_INDEX]);
#endif
#if defined(BSP_USING_TIM5_MODE_OCC) && defined(TIM5)
    void HTD_TIM5_CH1_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC5_INDEX], 0);}
    void HTD_TIM5_CH2_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC5_INDEX], 1);}
    void HTD_TIM5_CH3_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC5_INDEX], 2);}
    void HTD_TIM5_CH4_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC5_INDEX], 3);}
    void HTD_TIM5_CH1_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC5_INDEX], 0);}
    void HTD_TIM5_CH2_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC5_INDEX], 1);}
    void HTD_TIM5_CH3_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC5_INDEX], 2);}
    void HTD_TIM5_CH4_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC5_INDEX], 3);}
    static const py32_occ_config_t m_OCC5_config = {
        .instance = TIM5,
        .irq_type = HTD_TIM5_CC_IRQn,
        .pin_num = {PIN_NUM_GET(A, 0), PIN_NUM_GET(A, 1), PIN_NUM_GET(A, 2), PIN_NUM_GET(A, 3)},
        .pin_num_af = {LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6},
    #if defined(BSP_TIM5_USING_DMA)
        .dma_request = {DMA_CHANNEL_MAP_TIM5_CH1, DMA_CHANNEL_MAP_TIM5_CH2, DMA_CHANNEL_MAP_TIM5_CH3, DMA_CHANNEL_MAP_TIM5_CH4},
        .dma_handle = {&HTD_TIM5_CH1_DMA_OCC_IRQHandler, &HTD_TIM5_CH2_DMA_OCC_IRQHandler, &HTD_TIM5_CH3_DMA_OCC_IRQHandler, &HTD_TIM5_CH4_DMA_OCC_IRQHandler},
    #else
        .dma_handle = {NULL, NULL, NULL, NULL},
    #endif
    };
    HTD_DEV_REGISTER(occ5, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[OCC5_INDEX]);
#endif
#if defined(BSP_USING_TIM6_MODE_OCC) && defined(TIM6)
    void HTD_TIM6_CH1_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC6_INDEX], 0);}
    void HTD_TIM6_CH2_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC6_INDEX], 1);}
    void HTD_TIM6_CH3_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC6_INDEX], 2);}
    void HTD_TIM6_CH4_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC6_INDEX], 3);}
    void HTD_TIM6_CH1_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC6_INDEX], 0);}
    void HTD_TIM6_CH2_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC6_INDEX], 1);}
    void HTD_TIM6_CH3_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC6_INDEX], 2);}
    void HTD_TIM6_CH4_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC6_INDEX], 3);}
    static const py32_occ_config_t m_OCC6_config = {
        .instance = TIM6,
        .irq_type = HTD_TIM6_CC_IRQn,
        .pin_num = {PIN_NUM_INVALID, PIN_NUM_INVALID, PIN_NUM_INVALID, PIN_NUM_INVALID},
        .pin_num_af = {LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6},
    #if defined(BSP_TIM6_USING_DMA)         // 保留格式，不能配置 TIM6_DMA
        .dma_request = {DMA_CHANNEL_MAP_TIM6_CH1, DMA_CHANNEL_MAP_TIM6_CH2, DMA_CHANNEL_MAP_TIM6_CH3, DMA_CHANNEL_MAP_TIM6_CH4},
        .dma_handle = {&HTD_TIM6_CH1_DMA_OCC_IRQHandler, &HTD_TIM6_CH2_DMA_OCC_IRQHandler, &HTD_TIM6_CH3_DMA_OCC_IRQHandler, &HTD_TIM6_CH4_DMA_OCC_IRQHandler},
    #else
        .dma_handle = {NULL, NULL, NULL, NULL},
    #endif
    };
    HTD_DEV_REGISTER(occ6, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[OCC6_INDEX]);
#endif
#if defined(BSP_USING_TIM7_MODE_OCC) && defined(TIM7)
    void HTD_TIM7_CH1_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC7_INDEX], 0);}
    void HTD_TIM7_CH2_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC7_INDEX], 1);}
    void HTD_TIM7_CH3_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC7_INDEX], 2);}
    void HTD_TIM7_CH4_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC7_INDEX], 3);}
    void HTD_TIM7_CH1_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC7_INDEX], 0);}
    void HTD_TIM7_CH2_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC7_INDEX], 1);}
    void HTD_TIM7_CH3_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC7_INDEX], 2);}
    void HTD_TIM7_CH4_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC7_INDEX], 3);}
    static const py32_occ_config_t m_OCC7_config = {
        .instance = TIM7,
        .irq_type = HTD_TIM7_CC_IRQn,
        .pin_num = {PIN_NUM_INVALID, PIN_NUM_INVALID, PIN_NUM_INVALID, PIN_NUM_INVALID},
        .pin_num_af = {LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6},
    #if defined(BSP_TIM7_USING_DMA)         // 保留格式，不能配置 TIM7_DMA
        .dma_request = {DMA_CHANNEL_MAP_TIM7_CH1, DMA_CHANNEL_MAP_TIM7_CH2, DMA_CHANNEL_MAP_TIM7_CH3, DMA_CHANNEL_MAP_TIM7_CH4},
        .dma_handle = {&HTD_TIM7_CH1_DMA_OCC_IRQHandler, &HTD_TIM7_CH2_DMA_OCC_IRQHandler, &HTD_TIM7_CH3_DMA_OCC_IRQHandler, &HTD_TIM7_CH4_DMA_OCC_IRQHandler},
    #else
        .dma_handle = {NULL, NULL, NULL, NULL},
    #endif
    };
    HTD_DEV_REGISTER(occ7, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[OCC7_INDEX]);
#endif
#if defined(BSP_USING_TIM8_MODE_OCC) && defined(TIM8)
    void HTD_TIM8_CH1_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC8_INDEX], 0);}
    void HTD_TIM8_CH2_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC8_INDEX], 1);}
    void HTD_TIM8_CH3_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC8_INDEX], 2);}
    void HTD_TIM8_CH4_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC8_INDEX], 3);}
    void HTD_TIM8_CH1_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC8_INDEX], 0);}
    void HTD_TIM8_CH2_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC8_INDEX], 1);}
    void HTD_TIM8_CH3_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC8_INDEX], 2);}
    void HTD_TIM8_CH4_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC8_INDEX], 3);}
    static const py32_occ_config_t m_OCC8_config = {
        .instance = TIM8,
        .irq_type = HTD_TIM8_CC_IRQn,
        .pin_num = {PIN_NUM_GET(C, 6), PIN_NUM_GET(C, 7), PIN_NUM_GET(C, 8), PIN_NUM_GET(C, 9)},
        .pin_num_af = {LL_GPIO_AF_5, LL_GPIO_AF_5, LL_GPIO_AF_5, LL_GPIO_AF_5},
    #if defined(BSP_TIM8_USING_DMA)             // 保留格式，不能配置 TIM8_DMA
        .dma_request = {DMA_CHANNEL_MAP_TIM8_CH1, DMA_CHANNEL_MAP_TIM8_CH2, DMA_CHANNEL_MAP_TIM8_CH3, DMA_CHANNEL_MAP_TIM8_CH4},
        .dma_handle = {&HTD_TIM8_CH1_DMA_OCC_IRQHandler, &HTD_TIM8_CH2_DMA_OCC_IRQHandler, &HTD_TIM8_CH3_DMA_OCC_IRQHandler, &HTD_TIM8_CH4_DMA_OCC_IRQHandler},
    #else
        .dma_handle = {NULL, NULL, NULL, NULL},
    #endif
    };
    HTD_DEV_REGISTER(occ8, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[OCC8_INDEX]);
#endif
#if defined(BSP_USING_TIM9_MODE_OCC) && defined(TIM9)
    void HTD_TIM9_CH1_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC9_INDEX], 0);}
    void HTD_TIM9_CH2_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC9_INDEX], 1);}
    void HTD_TIM9_CH3_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC9_INDEX], 2);}
    void HTD_TIM9_CH4_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC9_INDEX], 3);}
    void HTD_TIM9_CH1_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC9_INDEX], 0);}
    void HTD_TIM9_CH2_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC9_INDEX], 1);}
    void HTD_TIM9_CH3_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC9_INDEX], 2);}
    void HTD_TIM9_CH4_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC9_INDEX], 3);}
    static const py32_occ_config_t m_OCC9_config = {
        .instance = TIM9,
        .irq_type = HTD_TIM9_CC_IRQn,
        .pin_num = {PIN_NUM_GET(E, 5), PIN_NUM_GET(E, 6), PIN_NUM_INVALID, PIN_NUM_INVALID},
        .pin_num_af = {LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8},
    #if defined(BSP_TIM9_USING_DMA)             // 保留格式，不能配置 TIM9_DMA
        .dma_request = {DMA_CHANNEL_MAP_TIM9_CH1, DMA_CHANNEL_MAP_TIM9_CH2, DMA_CHANNEL_MAP_TIM9_CH3, DMA_CHANNEL_MAP_TIM9_CH4},
        .dma_handle = {&HTD_TIM9_CH1_DMA_OCC_IRQHandler, &HTD_TIM9_CH2_DMA_OCC_IRQHandler, &HTD_TIM9_CH3_DMA_OCC_IRQHandler, &HTD_TIM9_CH4_DMA_OCC_IRQHandler},
    #else
        .dma_handle = {NULL, NULL, NULL, NULL},
    #endif
    };
    HTD_DEV_REGISTER(occ9, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[OCC9_INDEX]);
#endif
#if defined(BSP_USING_TIM10_MODE_OCC) && defined(TIM10)
    void HTD_TIM10_CH1_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC10_INDEX], 0);}
    void HTD_TIM10_CH2_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC10_INDEX], 1);}
    void HTD_TIM10_CH3_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC10_INDEX], 2);}
    void HTD_TIM10_CH4_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC10_INDEX], 3);}
    void HTD_TIM10_CH1_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC10_INDEX], 0);}
    void HTD_TIM10_CH2_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC10_INDEX], 1);}
    void HTD_TIM10_CH3_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC10_INDEX], 2);}
    void HTD_TIM10_CH4_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC10_INDEX], 3);}
    static const py32_occ_config_t m_OCC10_config = {
        .instance = TIM10,
        .irq_type = HTD_TIM10_CC_IRQn,
        .pin_num = {PIN_NUM_GET(B, 8), PIN_NUM_INVALID, PIN_NUM_INVALID, PIN_NUM_INVALID},
        .pin_num_af = {LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8},
    #if defined(BSP_TIM10_USING_DMA)            // 保留格式，不能配置 DMA
        .dma_request = {DMA_CHANNEL_MAP_TIM10_CH1, DMA_CHANNEL_MAP_TIM10_CH2, DMA_CHANNEL_MAP_TIM10_CH3, DMA_CHANNEL_MAP_TIM10_CH4},
        .dma_handle = {&HTD_TIM10_CH1_DMA_OCC_IRQHandler, &HTD_TIM10_CH2_DMA_OCC_IRQHandler, &HTD_TIM10_CH3_DMA_OCC_IRQHandler, &HTD_TIM10_CH4_DMA_OCC_IRQHandler},
    #else
        .dma_handle = {NULL, NULL, NULL, NULL},
    #endif
    };
    HTD_DEV_REGISTER(occ10, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[OCC10_INDEX]);
#endif
#if defined(BSP_USING_TIM11_MODE_OCC) && defined(TIM11)
    void HTD_TIM11_CH1_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC11_INDEX], 0);}
    void HTD_TIM11_CH2_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC11_INDEX], 1);}
    void HTD_TIM11_CH3_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC11_INDEX], 2);}
    void HTD_TIM11_CH4_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC11_INDEX], 3);}
    void HTD_TIM11_CH1_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC11_INDEX], 0);}
    void HTD_TIM11_CH2_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC11_INDEX], 1);}
    void HTD_TIM11_CH3_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC11_INDEX], 2);}
    void HTD_TIM11_CH4_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC11_INDEX], 3);}
    static const py32_occ_config_t m_OCC11_config = {
        .instance = TIM11,
        .irq_type = HTD_TIM11_CC_IRQn,
        .pin_num = {PIN_NUM_GET(B, 9), PIN_NUM_INVALID, PIN_NUM_INVALID, PIN_NUM_INVALID},
        .pin_num_af = {LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8},
    #if defined(BSP_TIM11_USING_DMA)            // 保留格式，不能配置 DMA
        .dma_request = {DMA_CHANNEL_MAP_TIM11_CH1, DMA_CHANNEL_MAP_TIM11_CH2, DMA_CHANNEL_MAP_TIM11_CH3, DMA_CHANNEL_MAP_TIM11_CH4},
        .dma_handle = {&HTD_TIM11_CH1_DMA_OCC_IRQHandler, &HTD_TIM11_CH2_DMA_OCC_IRQHandler, &HTD_TIM11_CH3_DMA_OCC_IRQHandler, &HTD_TIM11_CH4_DMA_OCC_IRQHandler},
    #else
        .dma_handle = {NULL, NULL, NULL, NULL},
    #endif
    };
    HTD_DEV_REGISTER(occ11, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[OCC11_INDEX]);
#endif
#if defined(BSP_USING_TIM12_MODE_OCC) && defined(TIM12)
    void HTD_TIM12_CH1_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC12_INDEX], 0);}
    void HTD_TIM12_CH2_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC12_INDEX], 1);}
    void HTD_TIM12_CH3_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC12_INDEX], 2);}
    void HTD_TIM12_CH4_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC12_INDEX], 3);}
    void HTD_TIM12_CH1_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC12_INDEX], 0);}
    void HTD_TIM12_CH2_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC12_INDEX], 1);}
    void HTD_TIM12_CH3_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC12_INDEX], 2);}
    void HTD_TIM12_CH4_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC12_INDEX], 3);}
    static const py32_occ_config_t m_OCC12_config = {
        .instance = TIM12,
        .irq_type = HTD_TIM12_CC_IRQn,
        .pin_num = {PIN_NUM_GET(B, 14), PIN_NUM_GET(B, 15), PIN_NUM_INVALID, PIN_NUM_INVALID},
        .pin_num_af = {LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8},
    #if defined(BSP_TIM12_USING_DMA)                // 保留格式，不能配置 DMA
        .dma_request = {DMA_CHANNEL_MAP_TIM12_CH1, DMA_CHANNEL_MAP_TIM12_CH2, DMA_CHANNEL_MAP_TIM12_CH3, DMA_CHANNEL_MAP_TIM12_CH4},
        .dma_handle = {&HTD_TIM12_CH1_DMA_OCC_IRQHandler, &HTD_TIM12_CH2_DMA_OCC_IRQHandler, &HTD_TIM12_CH3_DMA_OCC_IRQHandler, &HTD_TIM12_CH4_DMA_OCC_IRQHandler},
    #else
        .dma_handle = {NULL, NULL, NULL, NULL},
    #endif
    };
    HTD_DEV_REGISTER(occ12, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[OCC12_INDEX]);
#endif
#if defined(BSP_USING_TIM13_MODE_OCC) && defined(TIM13)
    void HTD_TIM13_CH1_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC13_INDEX], 0);}
    void HTD_TIM13_CH2_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC13_INDEX], 1);}
    void HTD_TIM13_CH3_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC13_INDEX], 2);}
    void HTD_TIM13_CH4_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC13_INDEX], 3);}
    void HTD_TIM13_CH1_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC13_INDEX], 0);}
    void HTD_TIM13_CH2_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC13_INDEX], 1);}
    void HTD_TIM13_CH3_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC13_INDEX], 2);}
    void HTD_TIM13_CH4_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC13_INDEX], 3);}
    static const py32_occ_config_t m_OCC13_config = {
        .instance = TIM13,
        .irq_type = HTD_TIM13_CC_IRQn,
        .pin_num = {PIN_NUM_GET(A, 6), PIN_NUM_INVALID, PIN_NUM_INVALID, PIN_NUM_INVALID},
        .pin_num_af = {LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8},
    #if defined(BSP_TIM13_USING_DMA)            // 保留格式，不能配置 DMA
        .dma_request = {DMA_CHANNEL_MAP_TIM13_CH1, DMA_CHANNEL_MAP_TIM13_CH2, DMA_CHANNEL_MAP_TIM13_CH3, DMA_CHANNEL_MAP_TIM13_CH4},
        .dma_handle = {&HTD_TIM13_CH1_DMA_OCC_IRQHandler, &HTD_TIM13_CH2_DMA_OCC_IRQHandler, &HTD_TIM13_CH3_DMA_OCC_IRQHandler, &HTD_TIM13_CH4_DMA_OCC_IRQHandler},
    #else
        .dma_handle = {NULL, NULL, NULL, NULL},
    #endif
    };
    HTD_DEV_REGISTER(occ13, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[OCC13_INDEX]);
#endif
#if defined(BSP_USING_TIM14_MODE_OCC) && defined(TIM14)
    void HTD_TIM14_CH1_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC14_INDEX], 0);}
    void HTD_TIM14_CH2_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC14_INDEX], 1);}
    void HTD_TIM14_CH3_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC14_INDEX], 2);}
    void HTD_TIM14_CH4_OCC_IRQHandler(void) {drv_occ_irq_handle(&m_occ_objects[OCC14_INDEX], 3);}
    void HTD_TIM14_CH1_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC14_INDEX], 0);}
    void HTD_TIM14_CH2_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC14_INDEX], 1);}
    void HTD_TIM14_CH3_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC14_INDEX], 2);}
    void HTD_TIM14_CH4_DMA_OCC_IRQHandler(void){drv_occ_dma_irq_handle(&m_occ_objects[OCC14_INDEX], 3);}
    static const py32_occ_config_t m_OCC14_config = {
        .instance = TIM14,
        .irq_type = HTD_TIM14_CC_IRQn,
        .pin_num = {PIN_NUM_GET(A, 7), PIN_NUM_INVALID, PIN_NUM_INVALID, PIN_NUM_INVALID},
        .pin_num_af = {LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8},
    #if defined(BSP_TIM14_USING_DMA)            // 保留格式，不能配置 DMA
        .dma_request = {DMA_CHANNEL_MAP_TIM14_CH1, DMA_CHANNEL_MAP_TIM14_CH2, DMA_CHANNEL_MAP_TIM14_CH3, DMA_CHANNEL_MAP_TIM14_CH4},
        .dma_handle = {&HTD_TIM14_CH1_DMA_OCC_IRQHandler, &HTD_TIM14_CH2_DMA_OCC_IRQHandler, &HTD_TIM14_CH3_DMA_OCC_IRQHandler, &HTD_TIM14_CH4_DMA_OCC_IRQHandler},
    #else
        .dma_handle = {NULL, NULL, NULL, NULL},
    #endif
    };
    HTD_DEV_REGISTER(occ14, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[OCC14_INDEX]);
#endif


// @brief 初始化
static int32_t drv_tim_occ_init(void)
{
    for (uint32_t i=0; i<ARRAY_COUNT(m_occ_objects); ++i) {
        htd_memset(&m_occ_objects[i], 0, sizeof(m_occ_objects));
        
    #if defined(BSP_USING_TIM1_MODE_OCC) && defined(TIM1)
        if (i == OCC1_INDEX) {
            m_occ_objects[i].p_config = &m_OCC1_config;
        }
    #endif 
    #if defined(BSP_USING_TIM2_MODE_OCC) && defined(TIM2)
        if (i == OCC2_INDEX) {
            m_occ_objects[i].p_config = &m_OCC2_config;
        }
    #endif 
    #if defined(BSP_USING_TIM3_MODE_OCC) && defined(TIM3)
        if (i == OCC3_INDEX) {
            m_occ_objects[i].p_config = &m_OCC3_config;
        }
    #endif 
    #if defined(BSP_USING_TIM4_MODE_OCC) && defined(TIM4)
        if (i == OCC4_INDEX) {
            m_occ_objects[i].p_config = &m_OCC4_config;
        }
    #endif 
    #if defined(BSP_USING_TIM5_MODE_OCC) && defined(TIM5)
        if (i == OCC5_INDEX) {
            m_occ_objects[i].p_config = &m_OCC5_config;
        }
    #endif 
    #if defined(BSP_USING_TIM6_MODE_OCC) && defined(TIM6)
        if (i == OCC6_INDEX) {
            m_occ_objects[i].p_config = &m_OCC6_config;
        }
    #endif 
    #if defined(BSP_USING_TIM7_MODE_OCC) && defined(TIM7)
        if (i == OCC7_INDEX) {
            m_occ_objects[i].p_config = &m_OCC7_config;
        }
    #endif 
    #if defined(BSP_USING_TIM8_MODE_OCC) && defined(TIM8)
        if (i == OCC8_INDEX) {
            m_occ_objects[i].p_config = &m_OCC8_config;
        }
    #endif 
    #if defined(BSP_USING_TIM9_MODE_OCC) && defined(TIM9)
        if (i == OCC9_INDEX) {
            m_occ_objects[i].p_config = &m_OCC9_config;
        }
    #endif 
    #if defined(BSP_USING_TIM10_MODE_OCC) && defined(TIM10)
        if (i == OCC10_INDEX) {
            m_occ_objects[i].p_config = &m_OCC10_config;
        }
    #endif 
    #if defined(BSP_USING_TIM11_MODE_OCC) && defined(TIM11)
            if (i == OCC11_INDEX) {
                m_occ_objects[i].p_config = &m_OCC11_config;
            }
    #endif 
    #if defined(BSP_USING_TIM12_MODE_OCC) && defined(TIM12)
        if (i == OCC12_INDEX) {
            m_occ_objects[i].p_config = &m_OCC12_config;
        }
    #endif 
    #if defined(BSP_USING_TIM13_MODE_OCC) && defined(TIM13)
        if (i == OCC13_INDEX) {
            m_occ_objects[i].p_config = &m_OCC13_config;
        }
    #endif 
    #if defined(BSP_USING_TIM14_MODE_OCC) && defined(TIM14)
        if (i == OCC14_INDEX) {
            m_occ_objects[i].p_config = &m_OCC14_config;
        }
    #endif 
    }
    print_debug("drv occ init.");
    return 0;
}
DEVICE_INIT_FUNC_REGISTER(drv_tim_occ_init);
#endif /*defined(BSP_USING_OCC) && 1*/

