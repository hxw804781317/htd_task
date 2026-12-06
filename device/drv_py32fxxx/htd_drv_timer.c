// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4           // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.tim"
#include "htd_drv_common.h"
#include "htd_drv_clock.h"
#include "htd_device.h"


#if defined(BSP_USING_TIM1_MODE_TIM) || defined(BSP_USING_TIM2_MODE_TIM) || defined(BSP_USING_TIM3_MODE_TIM) || defined(BSP_USING_TIM4_MODE_TIM) || \
    defined(BSP_USING_TIM5_MODE_TIM) || defined(BSP_USING_TIM6_MODE_TIM) || defined(BSP_USING_TIM7_MODE_TIM) || defined(BSP_USING_TIM8_MODE_TIM) || \
    defined(BSP_USING_TIM9_MODE_TIM) || defined(BSP_USING_TIM10_MODE_TIM)|| defined(BSP_USING_TIM11_MODE_TIM)|| defined(BSP_USING_TIM12_MODE_TIM)|| \
    defined(BSP_USING_TIM13_MODE_TIM)|| defined(BSP_USING_TIM14_MODE_TIM)
//////////////////////////////////////////////////////////////////////
#include "htd_drv_timer.h"

enum {
    #if defined(BSP_USING_TIM1_MODE_TIM) && defined(TIM1)
        TIM1_INDEX,
    #endif
    #if defined(BSP_USING_TIM2_MODE_TIM) && defined(TIM2)
        TIM2_INDEX,
    #endif
    #if defined(BSP_USING_TIM3_MODE_TIM) && defined(TIM3)
        TIM3_INDEX,
    #endif
    #if defined(BSP_USING_TIM4_MODE_TIM) && defined(TIM4)
        TIM4_INDEX,
    #endif
    #if defined(BSP_USING_TIM5_MODE_TIM) && defined(TIM5)
        TIM5_INDEX,
    #endif
    #if defined(BSP_USING_TIM6_MODE_TIM) && defined(TIM6)
        TIM6_INDEX,
    #endif
    #if defined(BSP_USING_TIM7_MODE_TIM) && defined(TIM7)
        TIM7_INDEX,
    #endif
    #if defined(BSP_USING_TIM8_MODE_TIM) && defined(TIM8)
        TIM8_INDEX,
    #endif
    #if defined(BSP_USING_TIM9_MODE_TIM) && defined(TIM9)
        TIM9_INDEX,
    #endif
    #if defined(BSP_USING_TIM10_MODE_TIM) && defined(TIM10)
        TIM10_INDEX,
    #endif
    #if defined(BSP_USING_TIM11_MODE_TIM) && defined(TIM11)
        TIM11_INDEX,
    #endif
    #if defined(BSP_USING_TIM12_MODE_TIM) && defined(TIM12)
        TIM12_INDEX,
    #endif
    #if defined(BSP_USING_TIM13_MODE_TIM) && defined(TIM13)
        TIM13_INDEX,
    #endif
    #if defined(BSP_USING_TIM14_MODE_TIM) && defined(TIM14)
        TIM14_INDEX,
    #endif
    TIM_ENABLE_COUNT,
};
#define TIM_COMPARE_MAX_VAL             (65535 - 100)

typedef struct {
    TIM_TypeDef *instance;
    uint8_t channel;
    IRQn_Type irq_type;
} py32_timer_config_t;

typedef struct {
    uint32_t ch_use;
    htd_timer_handle_t *who[4];
} py32_timer_info_t;

typedef struct {
    const py32_timer_config_t *p_config;
    py32_timer_info_t* p_info;
} py32_timer_object_t;
static py32_timer_object_t m_timer_objects[TIM_ENABLE_COUNT];



//////////////////////////////////////////////////////////////////////
// @brief 判断所有通道是否都已经使用
static int32_t py32_timer_idle_channel_get(py32_timer_object_t* p_object)
{
    const py32_timer_config_t* p_config = p_object->p_config;
    py32_timer_info_t* p_info = p_object->p_info;
    for (int32_t i=0; i<4; ++i) {
        if (__GET_BIT(p_config->channel, i) && (0 == (p_info->ch_use & (1<<i)))) {
            print_debug("idle channel: %u, ch_use=0x%08x", i, p_info->ch_use);
            return i;
        }
    }
    return -1;
}

// @brief 获取时钟频率
uint32_t py32_timer_clock_get(TIM_TypeDef *instance)
{
    const TIM_TypeDef* clock2_instance_table[] = {TIM1, TIM8, TIM9, TIM10, TIM11};
    for (uint32_t i=0; i<ARRAY_COUNT(clock2_instance_table); ++i) {
        if (instance == clock2_instance_table[i]) {
            return HAL_RCC_GetPCLK2Freq();
        }
    }

    uint32_t clock_freq_hz = HAL_RCC_GetPCLK1Freq();
    if (LL_RCC_GetAPB1Prescaler() == LL_RCC_APB1_DIV_1) {
        return clock_freq_hz;
    }
    // 默认倍频
    clock_freq_hz *= 2;
    return clock_freq_hz;
}

// @brief 获取分频系数
static uint32_t py32_timer_1us_prescaler_get(TIM_TypeDef *instance)
{
    return (py32_timer_clock_get(instance) / 1000000) - 1;
}

// @brief 暂停
static void py32_timer_compare_ch_stop(py32_timer_object_t* p_object, uint32_t ch_idx)
{
    TIM_TypeDef *instance = p_object->p_config->instance;
    if (ch_idx == 0) {
        LL_TIM_DisableIT_CC1(instance);
        LL_TIM_CC_DisableChannel(instance, LL_TIM_CHANNEL_CH1);
        LL_TIM_ClearFlag_CC1(instance);
    } else if (ch_idx == 1) {
        LL_TIM_DisableIT_CC2(instance);
        LL_TIM_CC_DisableChannel(instance, LL_TIM_CHANNEL_CH2);
        LL_TIM_ClearFlag_CC2(instance);
    } else if (ch_idx == 2) {
        LL_TIM_DisableIT_CC3(instance);
        LL_TIM_CC_DisableChannel(instance, LL_TIM_CHANNEL_CH3);
        LL_TIM_ClearFlag_CC3(instance);
    } else if (ch_idx == 3) {
        LL_TIM_DisableIT_CC4(instance);
        LL_TIM_CC_DisableChannel(instance, LL_TIM_CHANNEL_CH4);
        LL_TIM_ClearFlag_CC4(instance);
    } else {
        return ;
    }
}

// @brief 启动比较器
static void drv_compare_set(TIM_TypeDef *instance, uint32_t ch_idx, uint16_t compare_val)
{
    if (ch_idx == 0) {
        LL_TIM_ClearFlag_CC1(instance);
        LL_TIM_OC_SetCompareCH1(instance, compare_val);
    } else if (ch_idx == 1) {
        LL_TIM_ClearFlag_CC2(instance);
        LL_TIM_OC_SetCompareCH2(instance, compare_val);
    } else if (ch_idx == 2) {
        LL_TIM_ClearFlag_CC3(instance);
        LL_TIM_OC_SetCompareCH3(instance, compare_val);
    } else {
        LL_TIM_ClearFlag_CC4(instance);
        LL_TIM_OC_SetCompareCH4(instance, compare_val);
    }
}

// @brief 创建定时器
static int32_t drv_timer_cc_create(htd_timer_handle_t* p_handle)
{
    int32_t ch_idx = 0;
    py32_timer_object_t* p_object = (py32_timer_object_t*)p_handle->p_dev->p_object;
    const py32_timer_config_t* p_config = p_object->p_config;
    if (NULL == p_object->p_info) {
        p_object->p_info = (py32_timer_info_t*)htd_drv_malloc(sizeof(py32_timer_info_t));
        ASSERT(p_object->p_info);
        htd_memset(p_object->p_info, 0, sizeof(py32_timer_info_t));

        // 使能定时器时钟
        drv_clock_timer_enable(p_config->instance, true);
        LL_TIM_DeInit(p_config->instance);
        py32_timer_compare_ch_stop(p_object, ch_idx);
        // 初始化定时器
        LL_TIM_InitTypeDef tim_init = {0};
        tim_init.ClockDivision = LL_TIM_CLOCKDIVISION_DIV1;
        tim_init.CounterMode = LL_TIM_COUNTERMODE_UP;
        tim_init.Prescaler = py32_timer_1us_prescaler_get(p_config->instance);
        tim_init.Autoreload = 0xffff;
        tim_init.RepetitionCounter = 0;
        LL_TIM_Init(p_config->instance, &tim_init); 
        // 使能定时器中断
        HAL_NVIC_SetPriority(p_config->irq_type, 0, 0);
        HAL_NVIC_EnableIRQ(p_config->irq_type);
        // 定时器开始计数
        LL_TIM_EnableCounter(p_config->instance);
    }else {
        ch_idx = py32_timer_idle_channel_get(p_object);
        if (ch_idx < 0) {
            return (-ERROR_CODE_BUSY);
        }
        py32_timer_compare_ch_stop(p_object, ch_idx);
    }
    

    py32_timer_info_t* p_info = p_object->p_info;
    p_info->ch_use |= (1<<ch_idx);
    p_info->who[ch_idx] = p_handle;
    p_handle->state = HTD_TIMER_STATE_STOP;
    print_debug("timer[%s] create success. ch_idx=%d, ch_use=0x%08x", p_handle->name, ch_idx, p_info->ch_use);
    return ERROR_CODE_SUCCESS;
}

// @brief 销毁定时器
static int32_t drv_timer_cc_destroy(htd_timer_handle_t* p_handle)
{
    py32_timer_object_t* p_object = (py32_timer_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }
	
    py32_timer_info_t* p_info = p_object->p_info;
    bool found = false;
    for (uint32_t i=0; i<ARRAY_COUNT(p_info->who); ++i) {
        if (p_info->who[i] != p_handle) {
            continue;
        }
        p_info->ch_use &= (~(1<<i));
        p_info->who[i] = NULL;
        py32_timer_compare_ch_stop(p_object, i);
        found = true;
    }
    if (!found) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    
    if (p_info->ch_use == 0) {
        htd_drv_free(p_info);
        p_object->p_info = NULL;
        const py32_timer_config_t* p_config = p_object->p_config;
        HAL_NVIC_DisableIRQ(p_config->irq_type);
        LL_TIM_DisableCounter(p_config->instance);
        LL_TIM_DeInit(p_config->instance);
        drv_clock_timer_enable(p_config->instance, false);
    }
    return 0;
}

// @brief 重新启动
static int32_t drv_timer_cc_restart(htd_timer_handle_t* p_handle)
{
    py32_timer_object_t* p_object = (py32_timer_object_t*)p_handle->p_dev->p_object;
    TIM_TypeDef *instance = p_object->p_config->instance;
    py32_timer_info_t* p_info = p_object->p_info;

    p_handle->elapsed_us = 0;
    p_handle->start_us = LL_TIM_GetCounter(instance);
    if (p_handle->timeout_us > TIM_COMPARE_MAX_VAL) {
        p_handle->compare_def = p_handle->start_us + TIM_COMPARE_MAX_VAL;
    } else {
        p_handle->compare_def = p_handle->start_us + p_handle->timeout_us;
    }

    LL_TIM_OC_InitTypeDef oc_init = {0};
    oc_init.OCMode = LL_TIM_OCMODE_ACTIVE;              // 定时模式，不输出信号
    oc_init.OCState = LL_TIM_OCSTATE_DISABLE;           // 输出禁用, 无需GPIO
    oc_init.OCPolarity = LL_TIM_OCPOLARITY_HIGH; 
    oc_init.CompareValue = p_handle->compare_def;
    if (p_handle == p_info->who[0]) {
        LL_TIM_OC_Init(instance, LL_TIM_CHANNEL_CH1, &oc_init);
        LL_TIM_ClearFlag_CC1(instance);
        LL_TIM_EnableIT_CC1(instance);
    } else if (p_handle == p_info->who[1]) {
        LL_TIM_OC_Init(instance, LL_TIM_CHANNEL_CH2, &oc_init);
        LL_TIM_ClearFlag_CC2(instance);
        LL_TIM_EnableIT_CC2(instance);
    } else if (p_handle == p_info->who[2]) {
        LL_TIM_OC_Init(instance, LL_TIM_CHANNEL_CH3, &oc_init);
        LL_TIM_ClearFlag_CC3(instance);
        LL_TIM_EnableIT_CC3(instance);
    } else if (p_handle == p_info->who[3]) {
        LL_TIM_OC_Init(instance, LL_TIM_CHANNEL_CH4, &oc_init);
        LL_TIM_ClearFlag_CC4(instance);
        LL_TIM_EnableIT_CC4(instance);
    } else {
        return (-ERROR_CODE_FAILED);
    }
    p_handle->state = HTD_TIMER_STATE_START;
    print_debug("start: start_us=%u, compare_def=%u", p_handle->start_us, p_handle->compare_def);
    return ERROR_CODE_SUCCESS;
}

// @brief 启动定时器
static int32_t drv_timer_cc_start(htd_timer_handle_t* p_handle)
{
    if (p_handle->state == HTD_TIMER_STATE_START) {
        return ERROR_CODE_SUCCESS;
    }
    return drv_timer_cc_restart(p_handle);
}

// @brief 停止定时器
static int32_t drv_timer_cc_stop(htd_timer_handle_t* p_handle)
{
    py32_timer_object_t* p_object = (py32_timer_object_t*)p_handle->p_dev->p_object;
    py32_timer_info_t* p_info = p_object->p_info;
    for (uint32_t i=0; i<ARRAY_COUNT(p_info->who); ++i) {
        if (p_handle == p_info->who[i]) {
            py32_timer_compare_ch_stop(p_object, i);
            print_debug("timer CH=%d stop.", i + 1);
            break;
        }
    }
    p_handle->state = HTD_TIMER_STATE_STOP;
    return ERROR_CODE_SUCCESS;
}

// @brief 模式设置
static int32_t drv_timer_mode_set(htd_timer_handle_t* p_handle)
{
    if (p_handle->state == HTD_TIMER_STATE_STOP) {
        if (p_handle->mode == HTD_TIMER_MODE_REPEAT) {
            drv_timer_cc_restart(p_handle);
        }
    }
    return ERROR_CODE_SUCCESS;
}

// @brief CC 中断
static void drv_timer_cc_irq_handle(py32_timer_object_t* p_object, uint8_t channel_idx)
{
    htd_timer_handle_t* p_handle = p_object->p_info->who[channel_idx];
    if (p_handle == NULL || p_handle->state == HTD_TIMER_STATE_STOP) {
        return;
    }
    
    TIM_TypeDef *instance = p_object->p_config->instance;
    uint16_t now_us = LL_TIM_GetCounter(instance);
    uint32_t diff_us = data_diff(now_us, p_handle->start_us, 0xffff);
    p_handle->elapsed_us += diff_us;
    p_handle->start_us = now_us;
    //print_debug("elapsed_us=%u, timeout_us=%u, diff_us=%u, now_us=%u", p_handle->elapsed_us, p_handle->timeout_us, diff_us, now_us);
    if (p_handle->elapsed_us < p_handle->timeout_us) {
        diff_us = p_handle->timeout_us - p_handle->elapsed_us;
        if (diff_us > 0xffff) {
            return;
        } 
        if (diff_us > 3) {
            p_handle->compare_def = p_handle->compare_def + diff_us;
            drv_compare_set(instance, channel_idx, p_handle->compare_def);
            //print_debug("compare reset: %u, CNT=%u", p_handle->compare_def, LL_TIM_GetCounter(instance));
            return;
        } 
        // 剩下不到2us，死等
        while (data_diff(LL_TIM_GetCounter(instance), p_handle->start_us, 0xffff) < diff_us);
        p_handle->start_us = LL_TIM_GetCounter(instance);
        p_handle->elapsed_us += diff_us;
        //print_debug("---111--CNT=%u, diff_us=%u", p_handle->start_us, diff_us);
    }

    diff_us = LL_TIM_GetCounter(instance);
    p_handle->notify_handle(p_handle);
    p_handle->elapsed_us = 0;
    if (p_handle->mode == HTD_TIMER_MODE_REPEAT) {
        if (p_handle->timeout_us > TIM_COMPARE_MAX_VAL) {
            p_handle->compare_def = p_handle->start_us + TIM_COMPARE_MAX_VAL;
        } else {
            p_handle->compare_def = p_handle->start_us + p_handle->timeout_us;
        }
        drv_compare_set(instance, channel_idx, p_handle->compare_def);
        print_debug("exe cnt=%u, compare_def=%u", diff_us, p_handle->compare_def);
    } else {
        drv_timer_cc_stop(p_handle);
        print_debug("exe cnt=%u, compare_def=%u", diff_us, p_handle->compare_def);
    }
}


//////////////////////////////////////////////////////////////////////
// @brief 创建定时器
static int32_t drv_timer_up_create(htd_timer_handle_t* p_handle)
{
    py32_timer_object_t* p_object = (py32_timer_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info) {
        return (-ERROR_CODE_BUSY);
    }

    const py32_timer_config_t* p_config = p_object->p_config;
    p_object->p_info = (py32_timer_info_t*)htd_drv_malloc(sizeof(py32_timer_info_t));
    ASSERT(p_object->p_info);
    htd_memset(p_object->p_info, 0, sizeof(py32_timer_info_t));

    // 使能定时器时钟
    drv_clock_timer_enable(p_config->instance, true);
    LL_TIM_DeInit(p_config->instance);
    
    // 使能定时器中断
    HAL_NVIC_SetPriority(p_config->irq_type, 0, 0);
    HAL_NVIC_EnableIRQ(p_config->irq_type);
    p_object->p_info->who[0] = p_handle;
    print_debug("TIM(%s) up create success.", p_handle->p_dev->p_name);
    return ERROR_CODE_SUCCESS;
}

// @brief 销毁定时器
static int32_t drv_timer_up_destroy(htd_timer_handle_t* p_handle)
{
    py32_timer_object_t* p_object = (py32_timer_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }
	
    htd_drv_free(p_object->p_info);
    p_object->p_info = NULL;
    const py32_timer_config_t* p_config = p_object->p_config;
    HAL_NVIC_DisableIRQ(p_config->irq_type);
    LL_TIM_DisableCounter(p_config->instance);
    LL_TIM_DeInit(p_config->instance);
    drv_clock_timer_enable(p_config->instance, false);
    return 0;
}

// @brief 重新启动
static int32_t drv_timer_up_restart(htd_timer_handle_t* p_handle)
{
    py32_timer_object_t* p_object = (py32_timer_object_t*)p_handle->p_dev->p_object;
    const py32_timer_config_t* p_config = p_object->p_config;
    LL_TIM_DeInit(p_config->instance);

    p_handle->elapsed_us = 0;
    p_handle->arr_def = (p_handle->timeout_us > 0xffff) ? 0xffff : (p_handle->timeout_us - 1);

    // 初始化定时器
    LL_TIM_InitTypeDef tim_init = {0};
    tim_init.ClockDivision = LL_TIM_CLOCKDIVISION_DIV1;
    tim_init.CounterMode = LL_TIM_COUNTERMODE_UP; 
    tim_init.Prescaler = py32_timer_1us_prescaler_get(p_config->instance); 
    tim_init.Autoreload = p_handle->arr_def;
    tim_init.RepetitionCounter = 0; 
    LL_TIM_Init(p_config->instance, &tim_init); 
    LL_TIM_ClearFlag_UPDATE(p_config->instance);
    LL_TIM_EnableIT_UPDATE(p_config->instance);

    // 定时器开始计数
    print_debug("timer up start: arr_def=%u", p_handle->arr_def);
    LL_TIM_EnableCounter(p_config->instance);
    return 0;
}

// @brief 启动定时器
static int32_t drv_timer_up_start(htd_timer_handle_t* p_handle)
{
    return drv_timer_up_restart(p_handle);
}

// @brief 停止定时器
static int32_t drv_timer_up_stop(htd_timer_handle_t* p_handle)
{
    py32_timer_object_t* p_object = (py32_timer_object_t*)p_handle->p_dev->p_object;
    const py32_timer_config_t* p_config = p_object->p_config;
    LL_TIM_DisableCounter(p_config->instance);
    LL_TIM_ClearFlag_UPDATE(p_config->instance);
    LL_TIM_DisableIT_UPDATE(p_config->instance);
    return 0;
}

// @brief UP 中断
static void drv_timer_up_irq_handle(py32_timer_object_t* p_object)
{
    htd_timer_handle_t* p_handle = p_object->p_info->who[0];
    if (p_handle == NULL) {
        return;
    }

    TIM_TypeDef *instance = p_object->p_config->instance;
    uint32_t arr = LL_TIM_GetAutoReload(instance);
    uint32_t diff_us = arr + 1;
    p_handle->elapsed_us += diff_us;
    if (p_handle->elapsed_us < p_handle->timeout_us) {
        diff_us = p_handle->timeout_us - p_handle->elapsed_us;
        if (diff_us > arr) {
            return;
        } 
        if (diff_us > LL_TIM_GetCounter(instance) + 3) {
            LL_TIM_SetAutoReload(p_object->p_config->instance, diff_us);
            print_debug("arr reset: %u", diff_us);
            return;
        }
        while (diff_us >= LL_TIM_GetCounter(instance) + 1);
    }

    diff_us = LL_TIM_GetCounter(instance);
    p_handle->notify_handle(p_handle);
    p_handle->elapsed_us = 0;
    if (p_handle->mode == HTD_TIMER_MODE_ONESHOT) {
        drv_timer_up_stop(p_handle);
        print_debug("exe cnt=%u", diff_us);
    } else {
        LL_TIM_SetAutoReload(instance, p_handle->arr_def);
        print_debug("exe cnt=%u, arr=%u", diff_us, p_handle->arr_def);
    }
    return;
}

// @brief 控制句柄
static int32_t drv_timer_ctrl_handle(void* handle, htd_timer_cmd_t cmd, void* p_param, uint32_t param_len)
{
    htd_timer_handle_t* p_handle = (htd_timer_handle_t*)handle;
    py32_timer_object_t* p_object = (py32_timer_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_config->channel) {
        if (cmd == HTD_TIMER_CMD_CREATE) {
            return drv_timer_cc_create(p_handle);
        } 
        if (cmd == HTD_TIMER_CMD_DESTROY) {
            return drv_timer_cc_destroy(p_handle);
        }
        if (cmd == HTD_TIMER_CMD_START) {
            return drv_timer_cc_start(p_handle);
        }
        if (cmd == HTD_TIMER_CMD_RESTART) {
            return drv_timer_cc_restart(p_handle);
        }
        if (cmd == HTD_TIMER_CMD_STOP) {
            return drv_timer_cc_stop(p_handle);
        }
    } else {
        if (cmd == HTD_TIMER_CMD_CREATE) {
            return drv_timer_up_create(p_handle);
        } 
        if (cmd == HTD_TIMER_CMD_DESTROY) {
            return drv_timer_up_destroy(p_handle);
        }
        if (cmd == HTD_TIMER_CMD_START) {
            return drv_timer_up_start(p_handle);
        }
        if (cmd == HTD_TIMER_CMD_RESTART) {
            return drv_timer_up_restart(p_handle);
        }
        if (cmd == HTD_TIMER_CMD_STOP) {
            return drv_timer_up_stop(p_handle);
        }
    }
    if (cmd == HTD_TIMER_CMD_MODE_SET) {
        return drv_timer_mode_set(p_handle);
    }
    return (-ERROR_CODE_INVALID_PARAM);
}

// @brief 中断句柄
static void drv_timer_irq_handle(py32_timer_object_t* p_object, uint8_t channel_idx)
{
    if (p_object->p_config->channel) {
        drv_timer_cc_irq_handle(p_object, channel_idx);
    } else {
        drv_timer_up_irq_handle(p_object);
    }
}


//////////////////////////////////////////////////////////////////////
#if defined(BSP_USING_TIM1_MODE_TIM) && defined(TIM1)
    void HTD_TIM1_CH1_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM1_INDEX], 0);}
    void HTD_TIM1_CH2_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM1_INDEX], 1);}
    void HTD_TIM1_CH3_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM1_INDEX], 2);}
    void HTD_TIM1_CH4_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM1_INDEX], 3);}
    static const py32_timer_config_t m_TIM1_config = {
        .instance = TIM1,
        .channel = HTD_TIM1_CH_FLAG,
        .irq_type = HTD_TIM1_UP_IRQn,
    };
    HTD_DEV_REGISTER(tim1, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[TIM1_INDEX]);
#endif 
#if defined(BSP_USING_TIM2_MODE_TIM) && defined(TIM2)
    void HTD_TIM2_CH1_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM2_INDEX], 0);}
    void HTD_TIM2_CH2_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM2_INDEX], 1);}
    void HTD_TIM2_CH3_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM2_INDEX], 2);}
    void HTD_TIM2_CH4_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM2_INDEX], 3);}
    static const py32_timer_config_t m_TIM2_config = {
        .instance = TIM2,
        .channel = HTD_TIM2_CH_FLAG,
        .irq_type = HTD_TIM2_UP_IRQn,
    };
    HTD_DEV_REGISTER(tim2, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[TIM2_INDEX]);
#endif
#if defined(BSP_USING_TIM3_MODE_TIM) && defined(TIM3)
    void HTD_TIM3_CH1_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM3_INDEX], 0);}
    void HTD_TIM3_CH2_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM3_INDEX], 1);}
    void HTD_TIM3_CH3_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM3_INDEX], 2);}
    void HTD_TIM3_CH4_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM3_INDEX], 3);}
    static const py32_timer_config_t m_TIM3_config = {
        .instance = TIM3,
        .channel = HTD_TIM3_CH_FLAG,
        .irq_type = HTD_TIM3_UP_IRQn,
    };
    HTD_DEV_REGISTER(tim3, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[TIM3_INDEX]);
#endif
#if defined(BSP_USING_TIM4_MODE_TIM) && defined(TIM4)
    void HTD_TIM4_CH1_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM4_INDEX], 0);}
    void HTD_TIM4_CH2_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM4_INDEX], 1);}
    void HTD_TIM4_CH3_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM4_INDEX], 2);}
    void HTD_TIM4_CH4_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM4_INDEX], 3);}
    static const py32_timer_config_t m_TIM4_config = {
        .instance = TIM4,
        .channel = HTD_TIM4_CH_FLAG,
        .irq_type = HTD_TIM4_UP_IRQn,
    };
    HTD_DEV_REGISTER(tim4, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[TIM4_INDEX]);
#endif
#if defined(BSP_USING_TIM5_MODE_TIM) && defined(TIM5)
    void HTD_TIM5_CH1_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM5_INDEX], 0);}
    void HTD_TIM5_CH2_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM5_INDEX], 1);}
    void HTD_TIM5_CH3_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM5_INDEX], 2);}
    void HTD_TIM5_CH4_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM5_INDEX], 3);}
    static const py32_timer_config_t m_TIM5_config = {
        .instance = TIM5,
        .channel = HTD_TIM5_CH_FLAG,
        .irq_type = HTD_TIM5_UP_IRQn,
    };
    HTD_DEV_REGISTER(tim5, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[TIM5_INDEX]);
#endif
#if defined(BSP_USING_TIM6_MODE_TIM) && defined(TIM6)
    void HTD_TIM6_CH1_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM6_INDEX], 0);}
    void HTD_TIM6_CH2_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM6_INDEX], 1);}
    void HTD_TIM6_CH3_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM6_INDEX], 2);}
    void HTD_TIM6_CH4_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM6_INDEX], 3);}
    static const py32_timer_config_t m_TIM6_config = {
        .instance = TIM6,
        .channel = HTD_TIM6_CH_FLAG,
        .irq_type = HTD_TIM6_UP_IRQn,
    };
    HTD_DEV_REGISTER(tim6, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[TIM6_INDEX]);
#endif
#if defined(BSP_USING_TIM7_MODE_TIM) && defined(TIM7)
    void HTD_TIM7_CH1_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM7_INDEX], 0);}
    void HTD_TIM7_CH2_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM7_INDEX], 1);}
    void HTD_TIM7_CH3_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM7_INDEX], 2);}
    void HTD_TIM7_CH4_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM7_INDEX], 3);}
    static const py32_timer_config_t m_TIM7_config = {
        .instance = TIM7,
        .channel = HTD_TIM7_CH_FLAG,
        .irq_type = HTD_TIM7_UP_IRQn,
    };
    HTD_DEV_REGISTER(tim7, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[TIM7_INDEX]);
#endif
#if defined(BSP_USING_TIM8_MODE_TIM) && defined(TIM8)
    void HTD_TIM8_CH1_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM8_INDEX], 0);}
    void HTD_TIM8_CH2_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM8_INDEX], 1);}
    void HTD_TIM8_CH3_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM8_INDEX], 2);}
    void HTD_TIM8_CH4_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM8_INDEX], 3);}
    static const py32_timer_config_t m_TIM8_config = {
        .instance = TIM8,
        .channel = HTD_TIM8_CH_FLAG,
        .irq_type = HTD_TIM8_UP_IRQn,
    };
    HTD_DEV_REGISTER(tim8, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[TIM8_INDEX]);
#endif
#if defined(BSP_USING_TIM9_MODE_TIM) && defined(TIM9)
    void HTD_TIM9_CH1_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM9_INDEX], 0);}
    void HTD_TIM9_CH2_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM9_INDEX], 1);}
    void HTD_TIM9_CH3_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM9_INDEX], 2);}
    void HTD_TIM9_CH4_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM9_INDEX], 3);}
    static const py32_timer_config_t m_TIM9_config = {
        .instance = TIM9,
        .channel = HTD_TIM9_CH_FLAG,
        .irq_type = HTD_TIM9_UP_IRQn,
    };
    HTD_DEV_REGISTER(tim9, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[TIM9_INDEX]);
#endif
#if defined(BSP_USING_TIM10_MODE_TIM) && defined(TIM10)
    void HTD_TIM10_CH1_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM10_INDEX], 0);}
    void HTD_TIM10_CH2_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM10_INDEX], 1);}
    void HTD_TIM10_CH3_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM10_INDEX], 2);}
    void HTD_TIM10_CH4_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM10_INDEX], 3);}
    static const py32_timer_config_t m_TIM10_config = {
        .instance = TIM10,
        .channel = HTD_TIM10_CH_FLAG,
        .irq_type = HTD_TIM10_UP_IRQn,
    };
    HTD_DEV_REGISTER(tim10, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[TIM10_INDEX]);
#endif
#if defined(BSP_USING_TIM11_MODE_TIM) && defined(TIM11)
    void HTD_TIM11_CH1_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM11_INDEX], 0);}
    void HTD_TIM11_CH2_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM11_INDEX], 1);}
    void HTD_TIM11_CH3_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM11_INDEX], 2);}
    void HTD_TIM11_CH4_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM11_INDEX], 3);}
    static const py32_timer_config_t m_TIM11_config = {
        .instance = TIM11,
        .channel = HTD_TIM11_CH_FLAG,
        .irq_type = HTD_TIM11_UP_IRQn,
    };
    HTD_DEV_REGISTER(tim11, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[TIM11_INDEX]);
#endif
#if defined(BSP_USING_TIM12_MODE_TIM) && defined(TIM12)
    void HTD_TIM12_CH1_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM12_INDEX], 0);}
    void HTD_TIM12_CH2_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM12_INDEX], 1);}
    void HTD_TIM12_CH3_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM12_INDEX], 2);}
    void HTD_TIM12_CH4_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM12_INDEX], 3);}
    static const py32_timer_config_t m_TIM12_config = {
        .instance = TIM12,
        .channel = HTD_TIM12_CH_FLAG,
        .irq_type = HTD_TIM12_UP_IRQn,
    };
    HTD_DEV_REGISTER(tim12, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[TIM12_INDEX]);
#endif
#if defined(BSP_USING_TIM13_MODE_TIM) && defined(TIM13)
    void HTD_TIM13_CH1_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM13_INDEX], 0);}
    void HTD_TIM13_CH2_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM13_INDEX], 1);}
    void HTD_TIM13_CH3_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM13_INDEX], 2);}
    void HTD_TIM13_CH4_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM13_INDEX], 3);}
    static const py32_timer_config_t m_TIM13_config = {
        .instance = TIM13,
        .channel = HTD_TIM13_CH_FLAG,
        .irq_type = HTD_TIM13_UP_IRQn,
    };
    HTD_DEV_REGISTER(tim13, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[TIM13_INDEX]);
#endif
#if defined(BSP_USING_TIM14_MODE_TIM) && defined(TIM14)
    void HTD_TIM14_CH1_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM14_INDEX], 0);}
    void HTD_TIM14_CH2_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM14_INDEX], 1);}
    void HTD_TIM14_CH3_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM14_INDEX], 2);}
    void HTD_TIM14_CH4_UP_IRQHandler(void) {drv_timer_irq_handle(&m_timer_objects[TIM14_INDEX], 3);}
    static const py32_timer_config_t m_TIM14_config = {
        .instance = TIM14,
        .channel = HTD_TIM14_CH_FLAG,
        .irq_type = HTD_TIM14_UP_IRQn,
    };
    HTD_DEV_REGISTER(tim14, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[TIM14_INDEX]);
#endif

// @brief 初始化
static int32_t drv_timer_init(void)
{
    for (uint32_t i=0; i<ARRAY_COUNT(m_timer_objects); ++i) {
        htd_memset(&m_timer_objects[i], 0, sizeof(m_timer_objects));
        
    #if defined(BSP_USING_TIM1_MODE_TIM) && defined(TIM1)
        if (i == TIM1_INDEX) {
            m_timer_objects[i].p_config = &m_TIM1_config;
        }
    #endif 
    #if defined(BSP_USING_TIM2_MODE_TIM) && defined(TIM2)
        if (i == TIM2_INDEX) {
            m_timer_objects[i].p_config = &m_TIM2_config;
        }
    #endif 
    #if defined(BSP_USING_TIM3_MODE_TIM) && defined(TIM3)
        if (i == TIM3_INDEX) {
            m_timer_objects[i].p_config = &m_TIM3_config;
        }
    #endif 
    #if defined(BSP_USING_TIM4_MODE_TIM) && defined(TIM4)
        if (i == TIM4_INDEX) {
            m_timer_objects[i].p_config = &m_TIM4_config;
        }
    #endif 
    #if defined(BSP_USING_TIM5_MODE_TIM) && defined(TIM5)
        if (i == TIM5_INDEX) {
            m_timer_objects[i].p_config = &m_TIM5_config;
        }
    #endif 
    #if defined(BSP_USING_TIM6_MODE_TIM) && defined(TIM6)
        if (i == TIM6_INDEX) {
            m_timer_objects[i].p_config = &m_TIM6_config;
        }
    #endif 
    #if defined(BSP_USING_TIM7_MODE_TIM) && defined(TIM7)
        if (i == TIM7_INDEX) {
            m_timer_objects[i].p_config = &m_TIM7_config;
        }
    #endif 
    #if defined(BSP_USING_TIM8_MODE_TIM) && defined(TIM8)
        if (i == TIM8_INDEX) {
            m_timer_objects[i].p_config = &m_TIM8_config;
        }
    #endif 
    #if defined(BSP_USING_TIM9_MODE_TIM) && defined(TIM9)
        if (i == TIM9_INDEX) {
            m_timer_objects[i].p_config = &m_TIM9_config;
        }
    #endif 
    #if defined(BSP_USING_TIM10_MODE_TIM) && defined(TIM10)
        if (i == TIM10_INDEX) {
            m_timer_objects[i].p_config = &m_TIM10_config;
        }
    #endif 
    #if defined(BSP_USING_TIM11_MODE_TIM) && defined(TIM11)
        if (i == TIM11_INDEX) {
            m_timer_objects[i].p_config = &m_TIM11_config;
        }
    #endif 
    #if defined(BSP_USING_TIM12_MODE_TIM) && defined(TIM12)
        if (i == TIM12_INDEX) {
            m_timer_objects[i].p_config = &m_TIM12_config;
        }
    #endif 
    #if defined(BSP_USING_TIM13_MODE_TIM) && defined(TIM13)
        if (i == TIM13_INDEX) {
            m_timer_objects[i].p_config = &m_TIM13_config;
        }
    #endif 
    #if defined(BSP_USING_TIM14_MODE_TIM) && defined(TIM14)
        if (i == TIM14_INDEX) {
            m_timer_objects[i].p_config = &m_TIM14_config;
        }
    #endif 
    }
    return 0;
}
DEVICE_INIT_FUNC_REGISTER(drv_timer_init);
#endif /*defined(BSP_USING_TIMER) && 1*/

