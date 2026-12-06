// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4           // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.pwm"
#include "htd_drv_common.h"
#include "htd_drv_clock.h"
#include "htd_device.h"


#if defined(BSP_USING_TIM1_MODE_PWM) || defined(BSP_USING_TIM2_MODE_PWM) || defined(BSP_USING_TIM3_MODE_PWM) || defined(BSP_USING_TIM4_MODE_PWM) || \
    defined(BSP_USING_TIM5_MODE_PWM) || defined(BSP_USING_TIM6_MODE_PWM) || defined(BSP_USING_TIM7_MODE_PWM) || defined(BSP_USING_TIM8_MODE_PWM) || \
    defined(BSP_USING_TIM9_MODE_PWM) || defined(BSP_USING_TIM10_MODE_PWM)|| defined(BSP_USING_TIM11_MODE_PWM)|| defined(BSP_USING_TIM12_MODE_PWM)|| \
    defined(BSP_USING_TIM13_MODE_PWM)|| defined(BSP_USING_TIM14_MODE_PWM)
//////////////////////////////////////////////////////////////////////
#include "htd_drv_timer.h"

enum {
    #if defined(BSP_USING_TIM1_MODE_PWM) && defined(TIM1)
        PWM1_INDEX,         // PWM1-Ch1(PA8, PE9); PWM1-Ch2(PA9, PE11); PWM1-Ch3(PA10, PE13); PWM1-Ch4(PA11, PE14);
    #endif
    #if defined(BSP_USING_TIM2_MODE_PWM) && defined(TIM2)
        PWM2_INDEX,         // PWM2-Ch1(PA0, PA15); PWM2-Ch2(PA1, PB3); PWM2-Ch3(PA2, PB10); PWM2-Ch4(PA3, PB11);
    #endif
    #if defined(BSP_USING_TIM3_MODE_PWM) && defined(TIM3)
        PWM3_INDEX,         // PWM3-Ch1(PA6, PB4, PC6); PWM3-Ch2(PA7, PB5, PC7); PWM3-Ch3(PB0, PC8); PWM3-Ch4(PB1, PC9);
    #endif
    #if defined(BSP_USING_TIM4_MODE_PWM) && defined(TIM4)
        PWM4_INDEX,         // PWM4-Ch1(PB6, PD12); PWM4-Ch2(PB7, PD13); PWM4-Ch3(PB8, PD14); PWM4-Ch4(PB9, PD15);
    #endif
    #if defined(BSP_USING_TIM5_MODE_PWM) && defined(TIM5)
        PWM5_INDEX,         // PWM5-Ch1(PA0); PWM5-Ch2(PA1); PWM5-Ch3(PA2); PWM5-Ch4(PA3);
    #endif
    #if defined(BSP_USING_TIM6_MODE_PWM) && defined(TIM6)
        PWM6_INDEX,
    #endif
    #if defined(BSP_USING_TIM7_MODE_PWM) && defined(TIM7)
        PWM7_INDEX,
    #endif
    #if defined(BSP_USING_TIM8_MODE_PWM) && defined(TIM8)
        PWM8_INDEX,         // PWM8-Ch1(PC6); PWM8-Ch2(PC7); PWM8-Ch3(PC8); PWM8-Ch4(PC9);
    #endif
    #if defined(BSP_USING_TIM9_MODE_PWM) && defined(TIM9)
        PWM9_INDEX,         // PWM9-Ch1(PA2, PE5); PWM9-Ch2(PA3, PE6); 
    #endif
    #if defined(BSP_USING_TIM10_MODE_PWM) && defined(TIM10)
        PWM10_INDEX,        // PWM10-Ch1(PB8)
    #endif
    #if defined(BSP_USING_TIM11_MODE_PWM) && defined(TIM11)
        PWM11_INDEX,        // PWM11-Ch1(PB9)
    #endif
    #if defined(BSP_USING_TIM12_MODE_PWM) && defined(TIM12)
        PWM12_INDEX,        // 
    #endif
    #if defined(BSP_USING_TIM13_MODE_PWM) && defined(TIM13)
        PWM13_INDEX,
    #endif
    #if defined(BSP_USING_TIM14_MODE_PWM) && defined(TIM14)
        PWM14_INDEX,
    #endif
    PWM_ENABLE_COUNT,
};

// PWM 配置
typedef struct {
    TIM_TypeDef *instance;
    IRQn_Type irq_type;
    pin_num_t pin_num[4];
    uint8_t pin_num_af[4];
    void* dma_handle;
    uint32_t dma_request;
} py32_pwm_config_t;

// 占空比数组信息
typedef struct {
    uint8_t duty_bytes;
    uint8_t *p_duty_array;
    uint16_t duty_array_size;
    uint16_t duty_array_offset;
    uint32_t loop_count;                        // 0xffffffff 代表执行无数遍
    uint32_t loop_offset;
} pwm_duty_array_info_t;

// PWM 信息
typedef struct {
    htd_pwm_handle_t *who;
    uint8_t dma_ch_idx;                         // 标记哪个通道使用了DMA
    py32_dma_ch_t dma_ch;                       // 该驱动只支持开启一个
    uint16_t duty[4];
    pwm_duty_array_info_t* p_duty_array[4];
    bool ch_onoff[4];                           // 通道开关
} py32_pwm_info_t;

// PWM
typedef struct {
    const py32_pwm_config_t *p_config;
    py32_pwm_info_t* p_info;
} py32_pwm_object_t;
static py32_pwm_object_t m_pwm_objects[PWM_ENABLE_COUNT];





//////////////////////////////////////////////////////////////////////
// @brief 初始化 DMA; 这里只使用普通 DMA 模式，只能开通一次，通用性较强；
//        如果4个通道都使用 DMA，可以采用 DMA burst 模式，很多芯片不支持
static int32_t py32_pwm_dma_init(py32_pwm_object_t* p_object, uint8_t ch_idx, pwm_duty_array_info_t* p_info)
{
    const py32_pwm_config_t * p_config = p_object->p_config;
    if (p_config->dma_handle == NULL || p_object->p_info->dma_ch_idx == 0xff) {
        return (-ERROR_CODE_NOT_SUPPORTED);
    }

    // 注册 DMA
    py32_dma_ch_t* p_dma = &p_object->p_info->dma_ch;
    drv_dma_ch_register(true, p_dma, p_config->dma_handle);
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
    dma_init.MemoryOrM2MDstAddress = (uint32_t)p_info->p_duty_array;
    dma_init.NbData = (p_info->loop_count == 1) ? (p_info->duty_array_size + 2) : p_info->duty_array_size;
    dma_init.Mode = (p_info->loop_count == 0xffffffff) ? LL_DMA_MODE_CIRCULAR : LL_DMA_MODE_NORMAL; 
    dma_init.Direction = LL_DMA_DIRECTION_MEMORY_TO_PERIPH;
    dma_init.PeriphOrM2MSrcIncMode = LL_DMA_PERIPH_NOINCREMENT;
    dma_init.MemoryOrM2MDstIncMode = LL_DMA_MEMORY_INCREMENT;
    // 外设宽度与内存宽度必须一致（参考手册要求 MSIZE = PSIZE，不一致时行为未定义）
    dma_init.PeriphOrM2MSrcDataSize = LL_DMA_PDATAALIGN_HALFWORD;
    if (p_info->duty_bytes == 1) {
        dma_init.PeriphOrM2MSrcDataSize = LL_DMA_PDATAALIGN_BYTE;
        dma_init.MemoryOrM2MDstDataSize = LL_DMA_MDATAALIGN_BYTE;
    } else if (p_info->duty_bytes == 2) {
        dma_init.PeriphOrM2MSrcDataSize = LL_DMA_PDATAALIGN_HALFWORD;
        dma_init.MemoryOrM2MDstDataSize = LL_DMA_MDATAALIGN_HALFWORD;
    } else {
        dma_init.PeriphOrM2MSrcDataSize = LL_DMA_PDATAALIGN_WORD;
        dma_init.MemoryOrM2MDstDataSize = LL_DMA_MDATAALIGN_WORD;
    }
    dma_init.Priority = LL_DMA_PRIORITY_VERYHIGH;
    LL_DMA_Init(p_dma->ll_instance, p_dma->channel, &dma_init);
    // 映射dma 将 TIM2_UP 的 DMA 请求映射到 DMA1 通道1
    drv_dma_ch_map(p_dma->ll_instance, p_dma->channel, p_config->dma_request);
    // DMA 关联定时器更新事件
    LL_TIM_EnableDMAReq_UPDATE(p_config->instance);
    // 配置中断
    if (dma_init.Mode == LL_DMA_MODE_NORMAL) {
        LL_DMA_EnableIT_TC(p_dma->ll_instance, p_dma->channel);
        NVIC_SetPriority(p_dma->irqn, 0);
        NVIC_EnableIRQ(p_dma->irqn);
    }
    // 使能DMA通道
    LL_DMA_EnableChannel(p_dma->ll_instance, p_dma->channel);
    print_warning("dma init finish. ch_idx=%u", ch_idx);
    return ERROR_CODE_SUCCESS;
}

// @brief 去初始化 DMA
static int32_t py32_pwm_dma_uninit(py32_pwm_object_t* p_object)
{
    const py32_pwm_config_t * p_config = p_object->p_config;
    if (p_config->dma_handle == NULL || p_object->p_info->dma_ch_idx == 0xff) {
        return (-ERROR_CODE_NOT_SUPPORTED);
    }

    // 去初始化 DMA
    py32_dma_ch_t* p_dma = &p_object->p_info->dma_ch;
    if (p_dma->ll_instance == NULL) {
        return (-ERROR_CODE_NOT_SUPPORTED);
    }
    
    LL_DMA_DeInit(p_dma->ll_instance, p_dma->channel);
    // 关中断
    NVIC_DisableIRQ(p_dma->irqn);
    LL_DMA_DisableIT_TC(p_dma->ll_instance, p_dma->channel);
    // 使能DMA通道
    LL_DMA_DisableChannel(p_dma->ll_instance, p_dma->channel);
    // 使能定时器的DMA请求
    LL_TIM_DisableDMAReq_UPDATE(p_config->instance);
    // 禁用时钟
    drv_clock_dma_enable(p_dma->ll_instance, false);
    // 注销 DMA
    drv_dma_ch_unregister(p_config->dma_handle);
    return ERROR_CODE_SUCCESS;
}

// @brief 禁用PWM通道
static void py32_pwm_ch_disable(TIM_TypeDef *instance, uint32_t ch_idx)
{
    if (ch_idx == 0) {
        LL_TIM_CC_DisableChannel(instance, py32_tim_channel_table[ch_idx]);
    } else if (ch_idx == 1) {
        LL_TIM_CC_DisableChannel(instance, py32_tim_channel_table[ch_idx]);
    } else if (ch_idx == 2) {
        LL_TIM_CC_DisableChannel(instance, py32_tim_channel_table[ch_idx]);
    } else if (ch_idx == 3) {
        LL_TIM_CC_DisableChannel(instance, py32_tim_channel_table[ch_idx]);
    } else {
        return ;
    }
}

// @brief 设置占空比
static void py32_pwm_duty_set(TIM_TypeDef *instance, uint32_t ch_idx, uint16_t duty)
{
    if (ch_idx == 0) {
        LL_TIM_OC_SetCompareCH1(instance, duty);
    } else if (ch_idx == 1) {
        LL_TIM_OC_SetCompareCH2(instance, duty);
    } else if (ch_idx == 2) {
        LL_TIM_OC_SetCompareCH3(instance, duty);
    } else {
        LL_TIM_OC_SetCompareCH4(instance, duty);
    } 
    //print_debug("duty set: %d->%u", ch_idx, duty);
}

// @brief 创建定时器
static int32_t drv_pwm_open(htd_pwm_handle_t* p_handle, const htd_pwm_user_config_t* p_user_config)
{
    // 判断是否已经打开
    py32_pwm_object_t* p_object = (py32_pwm_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info) {
        print_error("pwm has opened.");
        return (-ERROR_CODE_BUSY);
    }

    uint32_t i;
    bool flag = true;
    const py32_pwm_config_t* p_config = p_object->p_config;
    LL_TIM_DeInit(p_config->instance);

    if (p_user_config->pin_auto != PIN_NUM_INVALID) {
        for (i=0; i<ARRAY_COUNT(p_config->pin_num); ++i) {
            if (p_config->pin_num[i] == p_user_config->pin_auto) {
                flag = false;
                drv_pin_af_pwm(p_user_config->pin_auto, p_config->pin_num_af[i], (p_handle->mode == HTD_PWM_MODE_HL) ? 0 : 1);
                py32_pwm_ch_disable(p_config->instance, i);
                p_handle->pwm_channel = i;
                break;
            }
        }
        for (i=0; i<ARRAY_COUNT(p_handle->pin_num); ++i) {
            if (i == p_handle->pwm_channel) {
                p_handle->pin_num[i] = p_user_config->pin_auto;
            } else {
                p_handle->pin_num[i] = PIN_NUM_INVALID;
            }
        }
    } else {
        for (i=0; i<ARRAY_COUNT(p_handle->pin_num); ++i) {
            if (p_config->pin_num[i] == p_handle->pin_num[i]) {
                if (p_handle->pin_num[i] != PIN_NUM_INVALID) {
                    flag = false;
                    drv_pin_af_pwm(p_handle->pin_num[i], p_config->pin_num_af[i], (p_handle->mode == HTD_PWM_MODE_HL) ? 0 : 1);
                    py32_pwm_ch_disable(p_config->instance, i);
                }
            } else {
                p_handle->pin_num[i] = PIN_NUM_INVALID;
            }
        }
    }
    if (flag) {
        print_error("pwm open failed.");
        return (-ERROR_CODE_INVALID_PARAM);
    }

    p_object->p_info = (py32_pwm_info_t*)htd_drv_malloc(sizeof(py32_pwm_info_t));
    ASSERT(p_object->p_info);
    htd_memset(p_object->p_info, 0, sizeof(py32_pwm_info_t));
    p_object->p_info->dma_ch_idx = 0xff;

    // 使能定时器时钟
    drv_clock_timer_enable(p_config->instance, true);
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
    // 使能更新事件
    LL_TIM_ClearFlag_UPDATE(p_config->instance);
    LL_TIM_DisableIT_UPDATE(p_config->instance);
    // 使能主输出
    if (p_config->instance == TIM1 || p_config->instance == TIM8) {
        LL_TIM_EnableAllOutputs(p_config->instance);
    }

    // 一定要开启预装载功能，使得占空比和周期的更新在更新事件之后
    // 使能 ARR 预装载
    LL_TIM_EnableARRPreload(p_config->instance);
    // 使能 CCR 预装载功能
    for (i=0; i<ARRAY_COUNT(p_handle->pin_num); ++i) {
        if (p_handle->pin_num[i] != PIN_NUM_INVALID) {
            LL_TIM_OC_EnablePreload(p_config->instance, py32_tim_channel_table[i]);
        }
    }
    
    // 禁用计数器
    LL_TIM_DisableCounter(p_config->instance);
    
    p_object->p_info->who = p_handle;
    p_handle->freq_hz = py32_timer_clock_get(p_config->instance);
    p_handle->period = 0xffff;
    print_warning("pwm open success. ");
    return ERROR_CODE_SUCCESS;
}

// @brief 销毁定时器
static int32_t drv_pwm_close(htd_pwm_handle_t* p_handle)
{
    py32_pwm_object_t* p_object = (py32_pwm_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info == NULL || p_object->p_info->who != p_handle) {
        print_error("pwm close failed.");
        return (-ERROR_CODE_INVALID_STATE);
    }

    // 关DMA
    py32_pwm_dma_uninit(p_object);
    // 关通道
    py32_pwm_info_t* p_info = p_object->p_info;
    const py32_pwm_config_t* p_config = p_object->p_config;
    for (uint32_t i=0; i<ARRAY_COUNT(p_handle->pin_num); ++i) {
        if (p_handle->pin_num[i] != PIN_NUM_INVALID) {
            LL_TIM_OC_DisablePreload(p_config->instance, py32_tim_channel_table[i]);
            py32_pwm_ch_disable(p_config->instance, i);
        }
        if (p_info->p_duty_array[i]) {
            if (p_info->p_duty_array[i]->p_duty_array) {
                htd_drv_free(p_info->p_duty_array[i]->p_duty_array);
            }
            htd_drv_free(p_info->p_duty_array[i]);
            p_info->p_duty_array[i] = NULL;
        }
    }
    
    // 关中断
    HAL_NVIC_DisableIRQ(p_config->irq_type);
    LL_TIM_DisableIT_UPDATE(p_config->instance);
    LL_TIM_DisableCounter(p_config->instance);
    LL_TIM_DeInit(p_config->instance);
    // 关闭预加载功能
    LL_TIM_DisableARRPreload(p_config->instance);
    if (p_config->instance == TIM1 || p_config->instance == TIM8) {
        LL_TIM_DisableAllOutputs(p_config->instance);
    }
    drv_clock_timer_enable(p_config->instance, false);
    // 释放句柄信息并清空指向；否则本实例被永久占用(open 中 p_info 非空即返回 BUSY)，
    // 且 p_info->who 会悬垂到已释放的 handle 上
    htd_drv_free(p_info);
    p_object->p_info = NULL;
    return 0;
}

// @brief 设置周期
static int32_t drv_pwm_period_set(htd_pwm_handle_t* p_handle, uint16_t period)
{
    py32_pwm_object_t* p_object = (py32_pwm_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info == NULL || p_object->p_info->who != p_handle) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    print_debug("set period: %u", period);
    p_handle->period = period;
    LL_TIM_SetAutoReload(p_object->p_config->instance, period);
    // ARR 预装载已打开，这里补一次更新事件让新周期立即生效，
    // 否则计数器和 DMA 会先按 ARR=0xffff 跑完一整轮（48MHz 下约 1.37ms）才切换到新周期
    LL_TIM_GenerateEvent_UPDATE(p_object->p_config->instance);
    LL_TIM_ClearFlag_UPDATE(p_object->p_config->instance);
    return 0;
}

// @brief 设置占空比, 对应通道可以在运行
static int32_t drv_pwm_duty_set(htd_pwm_handle_t* p_handle, htd_pwm_duty_param_t* p_param)
{
    py32_pwm_object_t* p_object = (py32_pwm_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info == NULL || p_object->p_info->who != p_handle) {
        return (-ERROR_CODE_INVALID_STATE);
    }

    print_debug("set duty: %d->%u, period=%u", p_param->ch_idx, p_param->duty, p_handle->period);
    ASSERT(p_param->ch_idx < ARRAY_COUNT(p_object->p_info->p_duty_array));
    ASSERT(p_param->duty <= p_handle->period);
    
    pwm_duty_array_info_t* p_duty = p_object->p_info->p_duty_array[p_param->ch_idx];
    if (p_duty) {
        // 要释放的缓冲区可能正被 DMA/更新中断搬运，通道必须已停止
        ASSERT(!p_object->p_info->ch_onoff[p_param->ch_idx]);
        if (p_object->p_info->dma_ch_idx == p_param->ch_idx) {
            py32_pwm_dma_uninit(p_object);
        }
        if (p_duty->p_duty_array) {
            htd_drv_free(p_duty->p_duty_array);
        }
        htd_drv_free(p_duty);
        p_object->p_info->p_duty_array[p_param->ch_idx] = NULL;
    }

    // 设置占空比
    p_object->p_info->duty[p_param->ch_idx] = p_param->duty;
    py32_pwm_duty_set(p_object->p_config->instance, p_param->ch_idx, p_param->duty);
    
    // 没有连续PWM，关更新中断
    for (uint32_t i=0; i<ARRAY_COUNT(p_object->p_info->p_duty_array); ++i) {
        if (p_object->p_info->p_duty_array[i]) {
            return 0;
        }
    }
    LL_TIM_DisableIT_UPDATE(p_object->p_config->instance);
    return 0;
}

// @brief 设置占空比数组, 配置时对应的通道必须停止
static int32_t drv_pwm_duty_array_set(htd_pwm_handle_t* p_handle, htd_pwm_duty_array_param_t* p_param)
{
    py32_pwm_object_t* p_object = (py32_pwm_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info == NULL || p_object->p_info->who != p_handle) {
        return (-ERROR_CODE_INVALID_STATE);
    }

    // 释放占空比通道内存
    ASSERT(p_param->ch_idx < ARRAY_COUNT(p_object->p_info->p_duty_array));
    pwm_duty_array_info_t* p_duty = p_object->p_info->p_duty_array[p_param->ch_idx];
    if (p_duty) {
        // 要释放的缓冲区可能正被 DMA/更新中断搬运，通道必须已停止
        ASSERT(!p_object->p_info->ch_onoff[p_param->ch_idx]);
        if (p_object->p_info->dma_ch_idx == p_param->ch_idx) {
            py32_pwm_dma_uninit(p_object);
        }
        if (p_duty->p_duty_array) {
            htd_drv_free(p_duty->p_duty_array);
        }
        htd_drv_free(p_duty);
        p_object->p_info->p_duty_array[p_param->ch_idx] = NULL;
    }
    p_object->p_info->dma_ch_idx = 0xff;

    // 申请内存，保存参数
    uint32_t offset = 0;
    p_duty = (pwm_duty_array_info_t*)htd_drv_malloc(sizeof(pwm_duty_array_info_t));
    ASSERT(p_duty);
    htd_memset(p_duty, 0, sizeof(pwm_duty_array_info_t));
    p_duty->duty_array_size = p_param->duty_array_size;
    p_duty->loop_count = p_param->loop_count;
    p_duty->duty_bytes = p_param->duty_bytes;
    p_duty->p_duty_array = htd_drv_malloc(p_param->duty_bytes * (p_param->duty_array_size + 4));
    ASSERT(p_duty->p_duty_array);
    htd_memcpy(&p_duty->p_duty_array[offset], p_param->p_duty_array, p_param->duty_bytes * p_param->duty_array_size);
    offset += p_param->duty_bytes * p_param->duty_array_size;
    // 增加两份占空比为0
    htd_memset(&p_duty->p_duty_array[offset], 0, p_param->duty_bytes * 2);
    
    p_object->p_info->p_duty_array[p_param->ch_idx] = p_duty;
    if (p_object->p_config->dma_handle && p_object->p_info->dma_ch_idx == 0xff) {
        p_object->p_info->dma_ch_idx = p_param->ch_idx;
        print_debug("dma_ch_idx=%d", p_object->p_info->dma_ch_idx);
    }
    return 0;
}

// @brief 检查通道是否正在运行
static int32_t drv_pwm_is_active(htd_pwm_handle_t* p_handle, uint8_t ch_idx)
{
    py32_pwm_object_t* p_object = (py32_pwm_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info == NULL || p_object->p_info->who != p_handle) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    // ch_idx 来自调用者，越界会读到相邻字段
    ASSERT(ch_idx < ARRAY_COUNT(p_object->p_info->p_duty_array));
    return p_object->p_info->ch_onoff[ch_idx];
}

// @brief 启动定时器
static int32_t drv_pwm_start(htd_pwm_handle_t* p_handle, uint32_t ch_bit)
{
    py32_pwm_object_t* p_object = (py32_pwm_object_t*)p_handle->p_dev->p_object;
    TIM_TypeDef *instance = p_object->p_config->instance;
    py32_pwm_info_t* p_info = p_object->p_info;

    // 当输出 高电平有效时，LL_TIM_OCMODE_PWM1 控制占空比为0->CCR前半段，LL_TIM_OCMODE_PWM2控制占空比为CCR->CNT后半段
    LL_TIM_OC_InitTypeDef oc_init = {0};
    oc_init.OCState = LL_TIM_OCSTATE_ENABLE; 
    oc_init.OCPolarity = LL_TIM_OCPOLARITY_HIGH; 
    oc_init.OCMode = (p_handle->mode == HTD_PWM_MODE_HL) ? LL_TIM_OCMODE_PWM1 : LL_TIM_OCMODE_PWM2;
    for (uint32_t i=0; i<ARRAY_COUNT(p_handle->pin_num); ++i) {
        if (p_handle->pin_num[i] == PIN_NUM_INVALID || 0 == __GET_BIT(ch_bit, i)) {
            continue;
        }
        print_warning("start: ch_bit=0x%08x, i=%d, p_info->dma_ch_idx=%u", ch_bit, i, p_info->dma_ch_idx);
        p_info->ch_onoff[i] = true;
        if (p_info->p_duty_array[i]) {
            oc_init.CompareValue = 0;
            if (p_object->p_config->dma_handle && p_info->dma_ch_idx == i) {
                // 连续PWM+DMA
                LL_TIM_OC_Init(instance, py32_tim_channel_table[i], &oc_init); 
                py32_pwm_dma_init(p_object, i, p_info->p_duty_array[i]);
            } else {
                // 连续PWM+中断
                p_info->p_duty_array[i]->duty_array_size += 2;
                LL_TIM_OC_Init(instance, py32_tim_channel_table[i], &oc_init);
                LL_TIM_EnableIT_UPDATE(instance);
            }
            continue;
        }

        // 普通 PWM
        oc_init.CompareValue = p_info->duty[i];
        LL_TIM_OC_Init(instance, py32_tim_channel_table[i], &oc_init);
    }

    // 强制产生一次更新事件
    //LL_TIM_GenerateEvent_UPDATE(instance);
    
    // 定时器开始计数
    //print_debug("duty=%u, period=%u", LL_TIM_OC_GetCompareCH3(instance), LL_TIM_GetAutoReload(instance));
    LL_TIM_EnableCounter(instance);
    return ERROR_CODE_SUCCESS;
}

// @brief 停止定时器
static int32_t drv_pwm_stop(htd_pwm_handle_t* p_handle, uint32_t ch_bit)
{
    py32_pwm_object_t* p_object = (py32_pwm_object_t*)p_handle->p_dev->p_object;
    TIM_TypeDef *instance = p_object->p_config->instance;
    py32_pwm_info_t* p_info = p_object->p_info;

    for (uint32_t i=0; i<ARRAY_COUNT(p_handle->pin_num); ++i) {
        if (p_handle->pin_num[i] == PIN_NUM_INVALID || 0 == __GET_BIT(ch_bit, i)) {
            continue;
        }
        p_info->ch_onoff[i] = false;
        py32_pwm_ch_disable(instance, i);
        if (p_info->p_duty_array[i]) {
            p_info->p_duty_array[i]->loop_offset = 0;
            p_info->p_duty_array[i]->duty_array_offset = 0;
            if (p_info->dma_ch_idx == i) {
                py32_pwm_dma_uninit(p_object);
            }
        }
    }
    return ERROR_CODE_SUCCESS;
}

// @brief 控制句柄
static int32_t drv_pwm_ctrl_handle(void* handle, htd_pwm_cmd_t cmd, void* p_param, uint32_t param_len)
{
    htd_pwm_handle_t* p_handle = (htd_pwm_handle_t*)handle;
    if (cmd == HTD_PWM_CMD_OPEN) {
        return drv_pwm_open(p_handle, (const htd_pwm_user_config_t*)p_param);
    } 
    if (cmd == HTD_PWM_CMD_CLOSE) {
        return drv_pwm_close(p_handle);
    }
    if (cmd == HTD_PWM_CMD_START) {
        return drv_pwm_start(p_handle, UINT32_VAL(p_param));
    }
    if (cmd == HTD_PWM_CMD_STOP) {
        return drv_pwm_stop(p_handle, UINT32_VAL(p_param));
    }
    // 设置占空比
    if (cmd == HTD_PWM_CMD_DUTY_SET) {
        return drv_pwm_duty_set(p_handle, (htd_pwm_duty_param_t*)p_param);
    }
    // 设置占空比数组
    if (cmd == HTD_PWM_CMD_DUTY_ARRAY_SET) {
        return drv_pwm_duty_array_set(p_handle, (htd_pwm_duty_array_param_t*)p_param);
    }
    // 设置周期
    if (cmd == HTD_PWM_CMD_PERIOD_SET) {
        return drv_pwm_period_set(p_handle, UINT16_VAL(p_param));
    }
    // 检查是否正在运行
    if (cmd == HTD_PWM_CMD_ACTIVE_CHECK) {
        return drv_pwm_is_active(p_handle, UINT8_VAL(p_param));
    }
    return (-ERROR_CODE_INVALID_PARAM);
}

// @brief 中断句柄
static void drv_pwm_irq_handle(py32_pwm_object_t* p_object)
{
    if (p_object->p_info == NULL) {
        return;
    }

    bool flag = true;
    pwm_duty_array_info_t* p_duty_array;
    py32_pwm_info_t* p_info = p_object->p_info;
    for (uint32_t i=0; i<ARRAY_COUNT(p_object->p_info->p_duty_array); ++i) {
        p_duty_array = p_object->p_info->p_duty_array[i];
        if (p_duty_array == NULL || p_info->ch_onoff[i] == false || p_info->dma_ch_idx == i) {
            continue;
        }
        flag = false;
        if (p_duty_array->duty_bytes == 1) {
            py32_pwm_duty_set(p_object->p_config->instance, i, p_duty_array->p_duty_array[p_duty_array->duty_array_offset]);
        } else if (p_duty_array->duty_bytes == 2) {
            py32_pwm_duty_set(p_object->p_config->instance, i, *(uint16_t*)&p_duty_array->p_duty_array[p_duty_array->duty_array_offset * 2]);
        } else {
            py32_pwm_duty_set(p_object->p_config->instance, i, *(uint32_t*)&p_duty_array->p_duty_array[p_duty_array->duty_array_offset * 4]);
        }
        
        p_duty_array->duty_array_offset++;
        if (p_duty_array->duty_array_offset >= p_duty_array->duty_array_size) {
            p_duty_array->duty_array_offset = 0;
            if (p_duty_array->loop_count != 0xffffffff) {
                p_duty_array->loop_offset++;
                if (p_duty_array->loop_offset >= p_duty_array->loop_count) {
                    py32_pwm_ch_disable(p_object->p_config->instance, i);
                    p_object->p_info->ch_onoff[i] = false;
                }
            }
        }
    }
    if (flag) {
        LL_TIM_DisableIT_UPDATE(p_object->p_config->instance);
    }
}

// @brief DMA TC 中断句柄
static void drv_pwm_dma_tc_irq_handle(py32_pwm_object_t* p_object)
{
    if (p_object->p_info == NULL) {
        return;
    }
    if (p_object->p_info->dma_ch_idx == 0xff) {
        print_debug("dma irq");
        return;
    }

    uint8_t dma_channel = p_object->p_info->dma_ch.channel;
    DMA_TypeDef* dma_instance = p_object->p_info->dma_ch.ll_instance;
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
        return;
    }
    
    // 使用 DMA 实现多次占空比循环配置，需要注意DMA的重新配置时间不能大于PWM周期时间，否则会有空格不连续
    pwm_duty_array_info_t* p_duty_array = p_object->p_info->p_duty_array[p_object->p_info->dma_ch_idx];
    p_duty_array->loop_offset++;
    if (p_duty_array->loop_offset < p_duty_array->loop_count) {
        LL_TIM_ClearFlag_UPDATE(p_object->p_config->instance); 
        LL_TIM_DisableDMAReq_UPDATE(p_object->p_config->instance);
        
        LL_DMA_DisableChannel(dma_instance, dma_channel);
        LL_DMA_SetMemoryAddress(dma_instance, dma_channel, (uint32_t)p_duty_array->p_duty_array);
        if (p_duty_array->loop_offset + 1 == p_duty_array->loop_count) {
            LL_DMA_SetDataLength(dma_instance, dma_channel, p_duty_array->duty_array_size+2);
        } else {
            LL_DMA_SetDataLength(dma_instance, dma_channel, p_duty_array->duty_array_size);
        }
        LL_DMA_EnableChannel(dma_instance, dma_channel);
        // 重新使能定时器重载更新DMA
        LL_TIM_EnableDMAReq_UPDATE(p_object->p_config->instance);
    } else {
        p_object->p_info->ch_onoff[p_object->p_info->dma_ch_idx] = false;
        py32_pwm_dma_uninit(p_object);
        py32_pwm_ch_disable(p_object->p_config->instance, p_object->p_info->dma_ch_idx);
        print_debug("dma finish");
    }
}

//////////////////////////////////////////////////////////////////////
#if defined(BSP_USING_TIM1_MODE_PWM) && defined(TIM1)
    void HTD_TIM1_PWM_UP_IRQHandler(void) {drv_pwm_irq_handle(&m_pwm_objects[PWM1_INDEX]);}
    void HTD_TIM1_DMA_PWM_IRQHandler(void) {drv_pwm_dma_tc_irq_handle(&m_pwm_objects[PWM1_INDEX]);}
    static const py32_pwm_config_t m_PWM1_config = {
        .instance = TIM1,
        .irq_type = HTD_TIM1_CC_IRQn,
        .pin_num = {PIN_NUM_GET(A, 8), PIN_NUM_GET(A, 9), PIN_NUM_GET(A, 10), PIN_NUM_GET(A, 11)},
        .pin_num_af = {LL_GPIO_AF_4, LL_GPIO_AF_4, LL_GPIO_AF_4, LL_GPIO_AF_4},
    #if defined(BSP_TIM1_USING_DMA)
        .dma_request = DMA_CHANNEL_MAP_TIM1_UP, // 没有定义说明不支持DMA，编译报错
        .dma_handle = &HTD_TIM1_DMA_PWM_IRQHandler,
    #else
        .dma_handle = NULL,
    #endif
    };
    HTD_DEV_REGISTER(pwm1, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[PWM1_INDEX]);
#endif 
#if defined(BSP_USING_TIM2_MODE_PWM) && defined(TIM2)
    void HTD_TIM2_PWM_UP_IRQHandler(void) {drv_pwm_irq_handle(&m_pwm_objects[PWM2_INDEX]);}
    void HTD_TIM2_DMA_PWM_IRQHandler(void) {drv_pwm_dma_tc_irq_handle(&m_pwm_objects[PWM2_INDEX]);}
    static const py32_pwm_config_t m_PWM2_config = {
        .instance = TIM2,
        .irq_type = HTD_TIM2_CC_IRQn,
        .pin_num = {PIN_NUM_GET(A, 15), PIN_NUM_GET(B, 3), PIN_NUM_GET(B, 10), PIN_NUM_GET(B, 11)},
        .pin_num_af = {LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6},
    #if defined(BSP_TIM2_USING_DMA)
        .dma_request = DMA_CHANNEL_MAP_TIM2_UP, // 没有定义说明不支持DMA，编译报错
        .dma_handle = &HTD_TIM2_DMA_PWM_IRQHandler,
    #else
        .dma_handle = NULL,
    #endif
    };
    HTD_DEV_REGISTER(pwm2, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[PWM2_INDEX]);
#endif
#if defined(BSP_USING_TIM3_MODE_PWM) && defined(TIM3)
    void HTD_TIM3_PWM_UP_IRQHandler(void) {drv_pwm_irq_handle(&m_pwm_objects[PWM3_INDEX]);}
    void HTD_TIM3_DMA_PWM_IRQHandler(void) {drv_pwm_dma_tc_irq_handle(&m_pwm_objects[PWM3_INDEX]);}
    static const py32_pwm_config_t m_PWM3_config = {
        .instance = TIM3,
        .irq_type = HTD_TIM3_CC_IRQn,
        .pin_num = {PIN_NUM_GET(B, 4), PIN_NUM_GET(B, 5), PIN_NUM_GET(B, 0), PIN_NUM_GET(B, 1)},
        .pin_num_af = {LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6},
    #if defined(BSP_TIM3_USING_DMA)
        .dma_request = DMA_CHANNEL_MAP_TIM3_UP, // 没有定义说明不支持DMA，编译报错
        .dma_handle = HTD_TIM3_DMA_PWM_IRQHandler,
    #else
        .dma_handle = NULL,
    #endif
    };
    HTD_DEV_REGISTER(pwm3, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[PWM3_INDEX]);
#endif
#if defined(BSP_USING_TIM4_MODE_PWM) && defined(TIM4)
    void HTD_TIM4_PWM_UP_IRQHandler(void) {drv_pwm_irq_handle(&m_pwm_objects[PWM4_INDEX]);}
    void HTD_TIM4_DMA_PWM_IRQHandler(void) {drv_pwm_dma_tc_irq_handle(&m_pwm_objects[PWM4_INDEX]);}
    static const py32_pwm_config_t m_PWM4_config = {
        .instance = TIM4,
        .irq_type = HTD_TIM4_CC_IRQn,
        .pin_num = {PIN_NUM_GET(B, 6), PIN_NUM_GET(B, 7), PIN_NUM_GET(B, 8), PIN_NUM_GET(B, 9)},
        .pin_num_af = {LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6},
    #if defined(BSP_TIM4_USING_DMA)
        .dma_request = DMA_CHANNEL_MAP_TIM4_UP, // 没有定义说明不支持DMA，编译报错
        .dma_handle = &HTD_TIM4_DMA_PWM_IRQHandler,
    #else
        .dma_handle = NULL,
    #endif
    };
    HTD_DEV_REGISTER(pwm4, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[PWM4_INDEX]);
#endif
#if defined(BSP_USING_TIM5_MODE_PWM) && defined(TIM5)
    void HTD_TIM5_PWM_UP_IRQHandler(void) {drv_pwm_irq_handle(&m_pwm_objects[PWM5_INDEX]);}
    void HTD_TIM5_DMA_PWM_IRQHandler(void) {drv_pwm_dma_tc_irq_handle(&m_pwm_objects[PWM5_INDEX]);}
    static const py32_pwm_config_t m_PWM5_config = {
        .instance = TIM5,
        .irq_type = HTD_TIM5_CC_IRQn,
        .pin_num = {PIN_NUM_GET(A, 0), PIN_NUM_GET(A, 1), PIN_NUM_GET(A, 2), PIN_NUM_GET(A, 3)},
        .pin_num_af = {LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6},
    #if defined(BSP_TIM5_USING_DMA)
        .dma_request = DMA_CHANNEL_MAP_TIM5_UP, // 没有定义说明不支持DMA，编译报错
        .dma_handle = &HTD_TIM5_DMA_PWM_IRQHandler,
    #else
        .dma_handle = NULL,
    #endif
    };
    HTD_DEV_REGISTER(pwm5, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[PWM5_INDEX]);
#endif
#if defined(BSP_USING_TIM6_MODE_PWM) && defined(TIM6)
    void HTD_TIM6_PWM_UP_IRQHandler(void) {drv_pwm_irq_handle(&m_pwm_objects[PWM6_INDEX]);}
    void HTD_TIM6_DMA_PWM_IRQHandler(void) {drv_pwm_dma_tc_irq_handle(&m_pwm_objects[PWM6_INDEX]);}
    static const py32_pwm_config_t m_PWM6_config = {
        .instance = TIM6,
        .irq_type = HTD_TIM6_CC_IRQn,
        .pin_num = {PIN_NUM_INVALID, PIN_NUM_INVALID, PIN_NUM_INVALID, PIN_NUM_INVALID},
        .pin_num_af = {LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6},
    #if defined(BSP_TIM6_USING_DMA)
        .dma_request = DMA_CHANNEL_MAP_TIM6_UP, // 没有定义说明不支持DMA，编译报错
        .dma_handle = &HTD_TIM6_DMA_PWM_IRQHandler,
    #else
        .dma_handle = NULL,
    #endif
    };
    HTD_DEV_REGISTER(pwm6, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[PWM6_INDEX]);
#endif
#if defined(BSP_USING_TIM7_MODE_PWM) && defined(TIM7)
    void HTD_TIM7_PWM_UP_IRQHandler(void) {drv_pwm_irq_handle(&m_pwm_objects[PWM7_INDEX]);}
    void HTD_TIM7_DMA_PWM_IRQHandler(void) {drv_pwm_dma_tc_irq_handle(&m_pwm_objects[PWM7_INDEX]);}
    static const py32_pwm_config_t m_PWM7_config = {
        .instance = TIM7,
        .irq_type = HTD_TIM7_CC_IRQn,
        .pin_num = {PIN_NUM_INVALID, PIN_NUM_INVALID, PIN_NUM_INVALID, PIN_NUM_INVALID},
        .pin_num_af = {LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6, LL_GPIO_AF_6},
    #if defined(BSP_TIM7_USING_DMA)
        .dma_request = DMA_CHANNEL_MAP_TIM7_UP, // 没有定义说明不支持DMA，编译报错
        .dma_handle = &HTD_TIM7_DMA_PWM_IRQHandler,
    #else
        .dma_handle = NULL,
    #endif
    };
    HTD_DEV_REGISTER(pwm7, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[PWM7_INDEX]);
#endif
#if defined(BSP_USING_TIM8_MODE_PWM) && defined(TIM8)
    void HTD_TIM8_PWM_UP_IRQHandler(void) {drv_pwm_irq_handle(&m_pwm_objects[PWM8_INDEX]);}
    void HTD_TIM8_DMA_PWM_IRQHandler(void) {drv_pwm_dma_tc_irq_handle(&m_pwm_objects[PWM8_INDEX]);}
    static const py32_pwm_config_t m_PWM8_config = {
        .instance = TIM8,
        .irq_type = HTD_TIM8_CC_IRQn,
        .pin_num = {PIN_NUM_GET(C, 6), PIN_NUM_GET(C, 7), PIN_NUM_GET(C, 8), PIN_NUM_GET(C, 9)},
        .pin_num_af = {LL_GPIO_AF_5, LL_GPIO_AF_5, LL_GPIO_AF_5, LL_GPIO_AF_5},
    #if defined(BSP_TIM8_USING_DMA)
        .dma_request = DMA_CHANNEL_MAP_TIM8_UP, // 没有定义说明不支持DMA，编译报错
        .dma_handle = &HTD_TIM8_DMA_PWM_IRQHandler,
    #else
        .dma_handle = NULL,
    #endif
    };
    HTD_DEV_REGISTER(pwm8, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[PWM8_INDEX]);
#endif
#if defined(BSP_USING_TIM9_MODE_PWM) && defined(TIM9)
    void HTD_TIM9_PWM_UP_IRQHandler(void) {drv_pwm_irq_handle(&m_pwm_objects[PWM9_INDEX]);}
    void HTD_TIM9_DMA_PWM_IRQHandler(void) {drv_pwm_dma_tc_irq_handle(&m_pwm_objects[PWM9_INDEX]);}
    static const py32_pwm_config_t m_PWM9_config = {
        .instance = TIM9,
        .irq_type = HTD_TIM9_CC_IRQn,
        .pin_num = {PIN_NUM_GET(E, 5), PIN_NUM_GET(E, 6), PIN_NUM_INVALID, PIN_NUM_INVALID},
        .pin_num_af = {LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8},
    #if defined(BSP_TIM9_USING_DMA)
        .dma_request = DMA_CHANNEL_MAP_TIM9_UP, // 没有定义说明不支持DMA，编译报错
        .dma_handle = &HTD_TIM9_DMA_PWM_IRQHandler,
    #else
        .dma_handle = NULL,
    #endif
    };
    HTD_DEV_REGISTER(pwm9, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[PWM9_INDEX]);
#endif
#if defined(BSP_USING_TIM10_MODE_PWM) && defined(TIM10)
    void HTD_TIM10_PWM_UP_IRQHandler(void) {drv_pwm_irq_handle(&m_pwm_objects[PWM10_INDEX]);}
    void HTD_TIM10_DMA_PWM_IRQHandler(void) {drv_pwm_dma_tc_irq_handle(&m_pwm_objects[PWM10_INDEX]);}
    static const py32_pwm_config_t m_PWM10_config = {
        .instance = TIM10,
        .irq_type = HTD_TIM10_CC_IRQn,
        .pin_num = {PIN_NUM_GET(B, 8), PIN_NUM_INVALID, PIN_NUM_INVALID, PIN_NUM_INVALID},
        .pin_num_af = {LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8},
    #if defined(BSP_TIM10_USING_DMA)
        .dma_request = DMA_CHANNEL_MAP_TIM10_UP, // 没有定义说明不支持DMA，编译报错
        .dma_handle = &HTD_TIM10_DMA_PWM_IRQHandler,
    #else
        .dma_handle = NULL,
    #endif
    };
    HTD_DEV_REGISTER(pwm10, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[PWM10_INDEX]);
#endif
#if defined(BSP_USING_TIM11_MODE_PWM) && defined(TIM11)
    void HTD_TIM11_PWM_UP_IRQHandler(void) {drv_pwm_irq_handle(&m_pwm_objects[PWM11_INDEX]);}
    void HTD_TIM11_DMA_PWM_IRQHandler(void) {drv_pwm_dma_tc_irq_handle(&m_pwm_objects[PWM11_INDEX]);}
    static const py32_pwm_config_t m_PWM11_config = {
        .instance = TIM11,
        .irq_type = HTD_TIM11_CC_IRQn,
        .pin_num = {PIN_NUM_GET(B, 9), PIN_NUM_INVALID, PIN_NUM_INVALID, PIN_NUM_INVALID},
        .pin_num_af = {LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8},
    #if defined(BSP_TIM11_USING_DMA)
        .dma_request = DMA_CHANNEL_MAP_TIM11_UP,    // 没有定义说明不支持DMA，编译报错
        .dma_handle = &HTD_TIM11_DMA_PWM_IRQHandler,
    #else
        .dma_handle = NULL,
    #endif
    };
    HTD_DEV_REGISTER(pwm11, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[PWM11_INDEX]);
#endif
#if defined(BSP_USING_TIM12_MODE_PWM) && defined(TIM12)
    void HTD_TIM12_PWM_UP_IRQHandler(void) {drv_pwm_irq_handle(&m_pwm_objects[PWM12_INDEX]);}
    void HTD_TIM12_DMA_PWM_IRQHandler(void) {drv_pwm_dma_tc_irq_handle(&m_pwm_objects[PWM12_INDEX]);}
    static const py32_pwm_config_t m_PWM12_config = {
        .instance = TIM12,
        .irq_type = HTD_TIM12_CC_IRQn,
        .pin_num = {PIN_NUM_GET(B, 14), PIN_NUM_GET(B, 15), PIN_NUM_INVALID, PIN_NUM_INVALID},
        .pin_num_af = {LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8},
    #if defined(BSP_TIM12_USING_DMA)
        .dma_request = DMA_CHANNEL_MAP_TIM12_UP,    // 没有定义说明不支持DMA，编译报错
        .dma_handle = &HTD_TIM12_DMA_PWM_IRQHandler,
    #else
        .dma_handle = NULL,
    #endif
    };
    HTD_DEV_REGISTER(pwm12, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[PWM12_INDEX]);
#endif
#if defined(BSP_USING_TIM13_MODE_PWM) && defined(TIM13)
    void HTD_TIM13_PWM_UP_IRQHandler(void) {drv_pwm_irq_handle(&m_pwm_objects[PWM13_INDEX]);}
    void HTD_TIM13_DMA_PWM_IRQHandler(void) {drv_pwm_dma_tc_irq_handle(&m_pwm_objects[PWM13_INDEX]);}
    static const py32_pwm_config_t m_PWM13_config = {
        .instance = TIM13,
        .irq_type = HTD_TIM13_CC_IRQn,
        .pin_num = {PIN_NUM_GET(A, 6), PIN_NUM_INVALID, PIN_NUM_INVALID, PIN_NUM_INVALID},
        .pin_num_af = {LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8},
    #if defined(BSP_TIM13_USING_DMA)
        .dma_request = DMA_CHANNEL_MAP_TIM13_UP,    // 没有定义说明不支持DMA，编译报错
        .dma_handle = &HTD_TIM13_DMA_PWM_IRQHandler,
    #else
        .dma_handle = NULL,
    #endif
    };
    HTD_DEV_REGISTER(pwm13, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[PWM13_INDEX]);
#endif
#if defined(BSP_USING_TIM14_MODE_PWM) && defined(TIM14)
    void HTD_TIM14_PWM_UP_IRQHandler(void) {drv_pwm_irq_handle(&m_pwm_objects[PWM14_INDEX]);}
    void HTD_TIM14_DMA_PWM_IRQHandler(void) {drv_pwm_dma_tc_irq_handle(&m_pwm_objects[PWM14_INDEX]);}
    static const py32_pwm_config_t m_PWM14_config = {
        .instance = TIM14,
        .irq_type = HTD_TIM14_CC_IRQn,
        .pin_num = {PIN_NUM_GET(A, 7), PIN_NUM_INVALID, PIN_NUM_INVALID, PIN_NUM_INVALID},
        .pin_num_af = {LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8, LL_GPIO_AF_8},
    #if defined(BSP_TIM14_USING_DMA)
        .dma_request = DMA_CHANNEL_MAP_TIM14_UP,    // 没有定义说明不支持DMA，编译报错
        .dma_handle = &HTD_TIM14_DMA_PWM_IRQHandler,
    #else
        .dma_handle = NULL,
    #endif
    };
    HTD_DEV_REGISTER(pwm14, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[PWM14_INDEX]);
#endif


// @brief 初始化
static int32_t drv_tim_pwm_init(void)
{
    for (uint32_t i=0; i<ARRAY_COUNT(m_pwm_objects); ++i) {
        htd_memset(&m_pwm_objects[i], 0, sizeof(m_pwm_objects));
        
    #if defined(BSP_USING_TIM1_MODE_PWM) && defined(TIM1)
        if (i == PWM1_INDEX) {
            m_pwm_objects[i].p_config = &m_PWM1_config;
        }
    #endif 
    #if defined(BSP_USING_TIM2_MODE_PWM) && defined(TIM2)
        if (i == PWM2_INDEX) {
            m_pwm_objects[i].p_config = &m_PWM2_config;
        }
    #endif 
    #if defined(BSP_USING_TIM3_MODE_PWM) && defined(TIM3)
        if (i == PWM3_INDEX) {
            m_pwm_objects[i].p_config = &m_PWM3_config;
        }
    #endif 
    #if defined(BSP_USING_TIM4_MODE_PWM) && defined(TIM4)
        if (i == PWM4_INDEX) {
            m_pwm_objects[i].p_config = &m_PWM4_config;
        }
    #endif 
    #if defined(BSP_USING_TIM5_MODE_PWM) && defined(TIM5)
        if (i == PWM5_INDEX) {
            m_pwm_objects[i].p_config = &m_PWM5_config;
        }
    #endif 
    #if defined(BSP_USING_TIM6_MODE_PWM) && defined(TIM6)
        if (i == PWM6_INDEX) {
            m_pwm_objects[i].p_config = &m_PWM6_config;
        }
    #endif 
    #if defined(BSP_USING_TIM7_MODE_PWM) && defined(TIM7)
        if (i == PWM7_INDEX) {
            m_pwm_objects[i].p_config = &m_PWM7_config;
        }
    #endif 
    #if defined(BSP_USING_TIM8_MODE_PWM) && defined(TIM8)
        if (i == PWM8_INDEX) {
            m_pwm_objects[i].p_config = &m_PWM8_config;
        }
    #endif 
    #if defined(BSP_USING_TIM9_MODE_PWM) && defined(TIM9)
        if (i == PWM9_INDEX) {
            m_pwm_objects[i].p_config = &m_PWM9_config;
        }
    #endif 
    #if defined(BSP_USING_TIM10_MODE_PWM) && defined(TIM10)
        if (i == PWM10_INDEX) {
            m_pwm_objects[i].p_config = &m_PWM10_config;
        }
    #endif 
    #if defined(BSP_USING_TIM11_MODE_PWM) && defined(TIM11)
            if (i == PWM11_INDEX) {
                m_pwm_objects[i].p_config = &m_PWM11_config;
            }
    #endif 
    #if defined(BSP_USING_TIM12_MODE_PWM) && defined(TIM12)
        if (i == PWM12_INDEX) {
            m_pwm_objects[i].p_config = &m_PWM12_config;
        }
    #endif 
    #if defined(BSP_USING_TIM13_MODE_PWM) && defined(TIM13)
        if (i == PWM13_INDEX) {
            m_pwm_objects[i].p_config = &m_PWM13_config;
        }
    #endif 
    #if defined(BSP_USING_TIM14_MODE_PWM) && defined(TIM14)
        if (i == PWM14_INDEX) {
            m_pwm_objects[i].p_config = &m_PWM14_config;
        }
    #endif 
    }
    return 0;
}
DEVICE_INIT_FUNC_REGISTER(drv_tim_pwm_init);
#endif /**/

