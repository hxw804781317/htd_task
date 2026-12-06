// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.tim"
#include "htd_device.h"
#include "htd_drv_common.h"
#include "htd_drv_gpio.h"
#include "htd_drv_timer.h"

#if defined(BSP_USING_TIM1_MODE_TIM) || defined(BSP_USING_TIM2_MODE_TIM) || defined(BSP_USING_TIM3_MODE_TIM) || \
    defined(BSP_USING_TIM4_MODE_TIM) || defined(BSP_USING_TIM5_MODE_TIM) || defined(BSP_USING_TIM6_MODE_TIM) || \
    defined(BSP_USING_TIM7_MODE_TIM) || defined(BSP_USING_TIM8_MODE_TIM) || defined(BSP_USING_TIM9_MODE_TIM) || \
    defined(BSP_USING_TIM10_MODE_TIM)|| defined(BSP_USING_TIM11_MODE_TIM)|| defined(BSP_USING_TIM12_MODE_TIM)|| \
    defined(BSP_USING_TIM13_MODE_TIM)|| defined(BSP_USING_TIM14_MODE_TIM)
//////////////////////////////////////////////////////////////////////
// 实例索引固定等于 TIM 编号 - 1，中断向量表可以直接换算
#define TIM_OBJECT_COUNT                14
#define TIM_COMPARE_MAX_VAL             (65535 - 100)
#define TIM_CH_BIT(n)                   (1u << (n))
#define TIM_CH_4                        (TIM_CH_BIT(0)|TIM_CH_BIT(1)|TIM_CH_BIT(2)|TIM_CH_BIT(3))
#define TIM_CH_2                        (TIM_CH_BIT(0)|TIM_CH_BIT(1))
#define TIM_CH_1                        (TIM_CH_BIT(0))

typedef struct {
    TIM_TypeDef *instance;
    uint8_t      channel;       // 该实例可用的逻辑通道位图
    IRQn_Type    irq_type;      // CC / UP 中断号
} stm32_timer_config_t;

typedef struct {
    uint32_t ch_use;
    htd_timer_handle_t *who[4];
} stm32_timer_info_t;

typedef struct {
    const stm32_timer_config_t *p_config;
    stm32_timer_info_t* p_info;
} stm32_timer_object_t;
static stm32_timer_object_t m_timer_objects[TIM_OBJECT_COUNT];


//////////////////////////////////////////////////////////////////////
// 底层操作：只碰全系列一致的 TIM 寄存器，绕开各系列 HAL 句柄差异
static inline void stm32_tim_counter_enable(TIM_TypeDef *instance, bool is_enable)
{
    if (is_enable) {
        instance->CR1 |= TIM_CR1_CEN;
    } else {
        instance->CR1 &= (uint16_t)(~TIM_CR1_CEN);
    }
}

static inline uint16_t stm32_tim_counter_get(TIM_TypeDef *instance)
{
    return (uint16_t)instance->CNT;
}

static inline uint16_t stm32_tim_arr_get(TIM_TypeDef *instance)
{
    return (uint16_t)instance->ARR;
}

static inline void stm32_tim_sr_clear(TIM_TypeDef *instance, uint16_t mask)
{
    instance->SR = (uint16_t)(~mask);
}

// @brief 基础时基配置：向上计数、1us 分辨率
static void stm32_tim_base_config(TIM_TypeDef *instance, uint32_t prescaler, uint32_t autoreload, bool has_channel)
{
    instance->CR1 = 0;                      // 向上计数、时钟不分频
    instance->PSC = prescaler;
    instance->ARR = autoreload;
    instance->CNT = 0;
    if (has_channel) {
        instance->CCMR1 = 0;                // 比较输出冻结，本驱动只用比较事件
        instance->CCMR2 = 0;
        instance->CCER  = 0;                // 输出全部关闭，不需要 GPIO
    }
    instance->EGR = TIM_EGR_UG;             // 立刻装载 PSC
    instance->SR  = 0;
}

// @brief 关闭某个比较通道（中断 + 输出 + 标志）
static void stm32_tim_cc_stop(TIM_TypeDef *instance, uint32_t ch_idx)
{
    switch (ch_idx) {
        case 0: instance->DIER &= (uint16_t)(~TIM_DIER_CC1IE); instance->CCER &= (uint16_t)(~TIM_CCER_CC1E); stm32_tim_sr_clear(instance, TIM_SR_CC1IF); break;
        case 1: instance->DIER &= (uint16_t)(~TIM_DIER_CC2IE); instance->CCER &= (uint16_t)(~TIM_CCER_CC2E); stm32_tim_sr_clear(instance, TIM_SR_CC2IF); break;
        case 2: instance->DIER &= (uint16_t)(~TIM_DIER_CC3IE); instance->CCER &= (uint16_t)(~TIM_CCER_CC3E); stm32_tim_sr_clear(instance, TIM_SR_CC3IF); break;
        case 3: instance->DIER &= (uint16_t)(~TIM_DIER_CC4IE); instance->CCER &= (uint16_t)(~TIM_CCER_CC4E); stm32_tim_sr_clear(instance, TIM_SR_CC4IF); break;
        default: break;
    }
}

// @brief 比较值写入
static void stm32_tim_cc_compare_set(TIM_TypeDef *instance, uint32_t ch_idx, uint16_t compare_val)
{
    switch (ch_idx) {
        case 0: stm32_tim_sr_clear(instance, TIM_SR_CC1IF); instance->CCR1 = compare_val; break;
        case 1: stm32_tim_sr_clear(instance, TIM_SR_CC2IF); instance->CCR2 = compare_val; break;
        case 2: stm32_tim_sr_clear(instance, TIM_SR_CC3IF); instance->CCR3 = compare_val; break;
        default: stm32_tim_sr_clear(instance, TIM_SR_CC4IF); instance->CCR4 = compare_val; break;
    }
}

// @brief 比较中断开关
static void stm32_tim_cc_it_enable(TIM_TypeDef *instance, uint32_t ch_idx, bool is_enable)
{
    uint16_t mask = 0;
    switch (ch_idx) {
        case 0: mask = TIM_DIER_CC1IE; break;
        case 1: mask = TIM_DIER_CC2IE; break;
        case 2: mask = TIM_DIER_CC3IE; break;
        default: mask = TIM_DIER_CC4IE; break;
    }
    if (is_enable) {
        instance->DIER |= mask;
    } else {
        instance->DIER &= (uint16_t)(~mask);
    }
}

// @brief 取某个实例的静态配置，未使能返回 NULL
static const stm32_timer_config_t* stm32_timer_config_get(uint32_t idx)
{
    switch (idx) {
    #if defined(BSP_USING_TIM1_MODE_TIM) && defined(TIM1)
        case 0: { static const stm32_timer_config_t c = {TIM1, TIM_CH_4, TIM1_CC_IRQn}; return &c; }
    #endif
    #if defined(BSP_USING_TIM2_MODE_TIM) && defined(TIM2)
        case 1: { static const stm32_timer_config_t c = {TIM2, TIM_CH_4, TIM2_IRQn}; return &c; }
    #endif
    #if defined(BSP_USING_TIM3_MODE_TIM) && defined(TIM3)
        case 2: { static const stm32_timer_config_t c = {TIM3, TIM_CH_4, TIM3_IRQn}; return &c; }
    #endif
    #if defined(BSP_USING_TIM4_MODE_TIM) && defined(TIM4)
        case 3: { static const stm32_timer_config_t c = {TIM4, TIM_CH_4, TIM4_IRQn}; return &c; }
    #endif
    #if defined(BSP_USING_TIM5_MODE_TIM) && defined(TIM5)
        case 4: { static const stm32_timer_config_t c = {TIM5, TIM_CH_4, TIM5_IRQn}; return &c; }
    #endif
    #if defined(BSP_USING_TIM6_MODE_TIM) && defined(TIM6)
        case 5: { static const stm32_timer_config_t c = {TIM6, 0, STM32_TIM6_IRQN}; return &c; }
    #endif
    #if defined(BSP_USING_TIM7_MODE_TIM) && defined(TIM7)
        case 6: { static const stm32_timer_config_t c = {TIM7, 0, STM32_TIM7_IRQN}; return &c; }
    #endif
    #if defined(BSP_USING_TIM8_MODE_TIM) && defined(TIM8)
        case 7: { static const stm32_timer_config_t c = {TIM8, TIM_CH_4, TIM8_CC_IRQn}; return &c; }
    #endif
    #if defined(BSP_USING_TIM9_MODE_TIM) && defined(TIM9)
        case 8: { static const stm32_timer_config_t c = {TIM9, TIM_CH_2, STM32_TIM9_IRQN}; return &c; }
    #endif
    #if defined(BSP_USING_TIM10_MODE_TIM) && defined(TIM10)
        case 9: { static const stm32_timer_config_t c = {TIM10, TIM_CH_1, STM32_TIM10_IRQN}; return &c; }
    #endif
    #if defined(BSP_USING_TIM11_MODE_TIM) && defined(TIM11)
        case 10: { static const stm32_timer_config_t c = {TIM11, TIM_CH_1, STM32_TIM11_IRQN}; return &c; }
    #endif
    #if defined(BSP_USING_TIM12_MODE_TIM) && defined(TIM12)
        case 11: { static const stm32_timer_config_t c = {TIM12, TIM_CH_2, STM32_TIM12_IRQN}; return &c; }
    #endif
    #if defined(BSP_USING_TIM13_MODE_TIM) && defined(TIM13)
        case 12: { static const stm32_timer_config_t c = {TIM13, TIM_CH_1, STM32_TIM13_IRQN}; return &c; }
    #endif
    #if defined(BSP_USING_TIM14_MODE_TIM) && defined(TIM14)
        case 13: { static const stm32_timer_config_t c = {TIM14, TIM_CH_1, STM32_TIM14_IRQN}; return &c; }
    #endif
        default: return NULL;
    }
}

// @brief 实例指针 → 固定索引
int32_t stm32_timer_instance_idx_get(TIM_TypeDef *instance)
{
    for (int32_t i=0; i<TIM_OBJECT_COUNT; ++i) {
        if (m_timer_objects[i].p_config && (m_timer_objects[i].p_config->instance == instance)) {
            return i;
        }
    }
    return -1;
}

// @brief 获取时钟频率：APB 预分频不为 1 时，定时器时钟是 PCLK 的 2 倍
uint32_t stm32_timer_clock_get(TIM_TypeDef *instance)
{
    uint32_t hclk = HAL_RCC_GetHCLKFreq();
    bool is_apb2 = false;
#if defined(TIM1)
    if (instance == TIM1) { is_apb2 = true; }
#endif
#if defined(TIM8)
    if (instance == TIM8) { is_apb2 = true; }
#endif
#if defined(TIM9)
    if (instance == TIM9) { is_apb2 = true; }
#endif
#if defined(TIM10)
    if (instance == TIM10) { is_apb2 = true; }
#endif
#if defined(TIM11)
    if (instance == TIM11) { is_apb2 = true; }
#endif
#if defined(SOC_SERIES_STM32F0)
    is_apb2 = false;                        // F0 只有一条 APB
#endif
#if defined(SOC_SERIES_STM32F0)
    // F0 只有一条 APB，TIM1 也挂在这条总线上
    uint32_t pclk = HAL_RCC_GetPCLK1Freq();
#else
    uint32_t pclk = (is_apb2) ? HAL_RCC_GetPCLK2Freq() : HAL_RCC_GetPCLK1Freq();
#endif
    return (pclk == hclk) ? pclk : (pclk * 2);
}

// @brief 1us 对应的预分频值
static uint32_t stm32_timer_1us_prescaler_get(TIM_TypeDef *instance)
{
    uint32_t clk = stm32_timer_clock_get(instance);
    if (clk < 1000000) {
        return 0;
    }
    return (clk / 1000000) - 1;
}

// @brief 找空闲比较通道
static int32_t stm32_timer_idle_channel_get(stm32_timer_object_t* p_object)
{
    const stm32_timer_config_t* p_config = p_object->p_config;
    stm32_timer_info_t* p_info = p_object->p_info;
    for (int32_t i=0; i<4; ++i) {
        if (__GET_BIT(p_config->channel, i) && (0 == (p_info->ch_use & TIM_CH_BIT(i)))) {
            print_debug("idle channel: %u, ch_use=0x%08x", i, p_info->ch_use);
            return i;
        }
    }
    return -1;
}


//////////////////////////////////////////////////////////////////////
// 比较定时器：每个通道就是一个独立的 us 定时器
static int32_t drv_timer_cc_create(htd_timer_handle_t* p_handle)
{
    int32_t ch_idx = 0;
    stm32_timer_object_t* p_object = (stm32_timer_object_t*)p_handle->p_dev->p_object;
    const stm32_timer_config_t* p_config = p_object->p_config;
    if (NULL == p_object->p_info) {
        p_object->p_info = (stm32_timer_info_t*)htd_drv_malloc(sizeof(stm32_timer_info_t));
        ASSERT(p_object->p_info);
        htd_memset(p_object->p_info, 0, sizeof(stm32_timer_info_t));

        drv_clock_timer_enable(p_config->instance, true);
        stm32_tim_base_config(p_config->instance, stm32_timer_1us_prescaler_get(p_config->instance), 0xffff, true);
        stm32_tim_cc_stop(p_config->instance, 0);
        HAL_NVIC_SetPriority(p_config->irq_type, 0, 0);
        HAL_NVIC_EnableIRQ(p_config->irq_type);
        stm32_tim_counter_enable(p_config->instance, true);
    } else {
        ch_idx = stm32_timer_idle_channel_get(p_object);
        if (ch_idx < 0) {
            return (-ERROR_CODE_BUSY);
        }
        stm32_tim_cc_stop(p_config->instance, ch_idx);
    }

    stm32_timer_info_t* p_info = p_object->p_info;
    p_info->ch_use |= TIM_CH_BIT(ch_idx);
    p_info->who[ch_idx] = p_handle;
    p_handle->state = HTD_TIMER_STATE_STOP;
    print_debug("timer[%s] create success. ch_idx=%d, ch_use=0x%08x", p_handle->name, ch_idx, p_info->ch_use);
    return ERROR_CODE_SUCCESS;
}

static int32_t drv_timer_cc_destroy(htd_timer_handle_t* p_handle)
{
    stm32_timer_object_t* p_object = (stm32_timer_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    
    stm32_timer_info_t* p_info = p_object->p_info;
    bool found = false;
    for (uint32_t i=0; i<ARRAY_COUNT(p_info->who); ++i) {
        if (p_info->who[i] != p_handle) {
            continue;
        }
        p_info->ch_use &= (~TIM_CH_BIT(i));
        p_info->who[i] = NULL;
        stm32_tim_cc_stop(p_object->p_config->instance, i);
        found = true;
    }
    if (!found) {
        return (-ERROR_CODE_INVALID_STATE);
    }

    if (p_info->ch_use == 0) {
        htd_drv_free(p_info);
        p_object->p_info = NULL;
        const stm32_timer_config_t* p_config = p_object->p_config;
        HAL_NVIC_DisableIRQ(p_config->irq_type);
        stm32_tim_counter_enable(p_config->instance, false);
        p_config->instance->EGR = TIM_EGR_UG;
        drv_clock_timer_enable(p_config->instance, false);
    }
    return 0;
}

static int32_t drv_timer_cc_restart(htd_timer_handle_t* p_handle)
{
    stm32_timer_object_t* p_object = (stm32_timer_object_t*)p_handle->p_dev->p_object;
    TIM_TypeDef *instance = p_object->p_config->instance;
    stm32_timer_info_t* p_info = p_object->p_info;

    p_handle->elapsed_us = 0;
    p_handle->start_us = stm32_tim_counter_get(instance);
    if (p_handle->timeout_us > TIM_COMPARE_MAX_VAL) {
        p_handle->compare_def = p_handle->start_us + TIM_COMPARE_MAX_VAL;
    } else {
        p_handle->compare_def = p_handle->start_us + p_handle->timeout_us;
    }

    uint32_t ch_idx = 0xffff;
    for (uint32_t i=0; i<ARRAY_COUNT(p_info->who); ++i) {
        if (p_info->who[i] == p_handle) {
            ch_idx = i;
            break;
        }
    }
    if (ch_idx >= ARRAY_COUNT(p_info->who)) {
        return (-ERROR_CODE_FAILED);
    }
    stm32_tim_cc_compare_set(instance, ch_idx, p_handle->compare_def);
    stm32_tim_cc_it_enable(instance, ch_idx, true);
    p_handle->state = HTD_TIMER_STATE_START;
    print_debug("start: start_us=%u, compare_def=%u", p_handle->start_us, p_handle->compare_def);
    return ERROR_CODE_SUCCESS;
}

static int32_t drv_timer_cc_start(htd_timer_handle_t* p_handle)
{
    if (p_handle->state == HTD_TIMER_STATE_START) {
        return ERROR_CODE_SUCCESS;
    }
    return drv_timer_cc_restart(p_handle);
}

static int32_t drv_timer_cc_stop(htd_timer_handle_t* p_handle)
{
    stm32_timer_object_t* p_object = (stm32_timer_object_t*)p_handle->p_dev->p_object;
    stm32_timer_info_t* p_info = p_object->p_info;
    for (uint32_t i=0; i<ARRAY_COUNT(p_info->who); ++i) {
        if (p_handle == p_info->who[i]) {
            stm32_tim_cc_stop(p_object->p_config->instance, i);
            print_debug("timer CH=%d stop.", i + 1);
            break;
        }
    }
    p_handle->state = HTD_TIMER_STATE_STOP;
    return ERROR_CODE_SUCCESS;
}

static int32_t drv_timer_mode_set(htd_timer_handle_t* p_handle)
{
    if (p_handle->state == HTD_TIMER_STATE_STOP) {
        if (p_handle->mode == HTD_TIMER_MODE_REPEAT) {
            drv_timer_cc_restart(p_handle);
        }
    }
    return ERROR_CODE_SUCCESS;
}

// @brief 比较中断处理
static void drv_timer_cc_irq_handle(stm32_timer_object_t* p_object, uint8_t channel_idx)
{
    if (p_object->p_info == NULL) {
        return;
    }
    htd_timer_handle_t* p_handle = p_object->p_info->who[channel_idx];
    if (p_handle == NULL || p_handle->state == HTD_TIMER_STATE_STOP) {
        return;
    }

    TIM_TypeDef *instance = p_object->p_config->instance;
    uint16_t now_us = stm32_tim_counter_get(instance);
    uint32_t diff_us = data_diff(now_us, p_handle->start_us, 0xffff);
    p_handle->elapsed_us += diff_us;
    p_handle->start_us = now_us;
    if (p_handle->elapsed_us < p_handle->timeout_us) {
        diff_us = p_handle->timeout_us - p_handle->elapsed_us;
        if (diff_us > 0xffff) {
            return;
        }
        if (diff_us > 3) {
            p_handle->compare_def = p_handle->compare_def + diff_us;
            stm32_tim_cc_compare_set(instance, channel_idx, p_handle->compare_def);
            return;
        }
        // 剩下不到 3us，死等
        while (data_diff(stm32_tim_counter_get(instance), p_handle->start_us, 0xffff) < diff_us);
        p_handle->start_us = stm32_tim_counter_get(instance);
        p_handle->elapsed_us += diff_us;
    }

    diff_us = stm32_tim_counter_get(instance);
    p_handle->notify_handle(p_handle);
    p_handle->elapsed_us = 0;
    if (p_handle->mode == HTD_TIMER_MODE_REPEAT) {
        if (p_handle->timeout_us > TIM_COMPARE_MAX_VAL) {
            p_handle->compare_def = p_handle->start_us + TIM_COMPARE_MAX_VAL;
        } else {
            p_handle->compare_def = p_handle->start_us + p_handle->timeout_us;
        }
        stm32_tim_cc_compare_set(instance, channel_idx, p_handle->compare_def);
        print_debug("exe cnt=%u, compare_def=%u", diff_us, p_handle->compare_def);
    } else {
        drv_timer_cc_stop(p_handle);
        print_debug("exe cnt=%u, compare_def=%u", diff_us, p_handle->compare_def);
    }
}


//////////////////////////////////////////////////////////////////////
// 普通定时器：整颗 TIM 只给一个句柄，靠更新中断计时
static int32_t drv_timer_up_create(htd_timer_handle_t* p_handle)
{
    stm32_timer_object_t* p_object = (stm32_timer_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info) {
        return (-ERROR_CODE_BUSY);
    }

    const stm32_timer_config_t* p_config = p_object->p_config;
    p_object->p_info = (stm32_timer_info_t*)htd_drv_malloc(sizeof(stm32_timer_info_t));
    ASSERT(p_object->p_info);
    htd_memset(p_object->p_info, 0, sizeof(stm32_timer_info_t));

    drv_clock_timer_enable(p_config->instance, true);
    stm32_tim_base_config(p_config->instance, stm32_timer_1us_prescaler_get(p_config->instance), 0xffff, (p_config->channel != 0));
    HAL_NVIC_SetPriority(p_config->irq_type, 0, 0);
    HAL_NVIC_EnableIRQ(p_config->irq_type);
    p_object->p_info->who[0] = p_handle;
    print_debug("TIM(%s) up create success.", p_handle->p_dev->p_name);
    return ERROR_CODE_SUCCESS;
}

static int32_t drv_timer_up_destroy(htd_timer_handle_t* p_handle)
{
    stm32_timer_object_t* p_object = (stm32_timer_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }

    htd_drv_free(p_object->p_info);
    p_object->p_info = NULL;
    const stm32_timer_config_t* p_config = p_object->p_config;
    HAL_NVIC_DisableIRQ(p_config->irq_type);
    stm32_tim_counter_enable(p_config->instance, false);
    stm32_tim_sr_clear(p_config->instance, TIM_SR_UIF);
    p_config->instance->DIER &= (uint16_t)(~TIM_DIER_UIE);
    drv_clock_timer_enable(p_config->instance, false);
    return 0;
}

static int32_t drv_timer_up_restart(htd_timer_handle_t* p_handle)
{
    stm32_timer_object_t* p_object = (stm32_timer_object_t*)p_handle->p_dev->p_object;
    const stm32_timer_config_t* p_config = p_object->p_config;

    p_handle->elapsed_us = 0;
    p_handle->arr_def = (p_handle->timeout_us > 0xffff) ? 0xffff : (p_handle->timeout_us - 1);

    stm32_tim_base_config(p_config->instance, stm32_timer_1us_prescaler_get(p_config->instance), p_handle->arr_def, (p_config->channel != 0));
    stm32_tim_sr_clear(p_config->instance, TIM_SR_UIF);
    p_config->instance->DIER |= TIM_DIER_UIE;
    print_debug("timer up start: arr_def=%u", p_handle->arr_def);
    stm32_tim_counter_enable(p_config->instance, true);
    return 0;
}

static int32_t drv_timer_up_start(htd_timer_handle_t* p_handle)
{
    return drv_timer_up_restart(p_handle);
}

static int32_t drv_timer_up_stop(htd_timer_handle_t* p_handle)
{
    stm32_timer_object_t* p_object = (stm32_timer_object_t*)p_handle->p_dev->p_object;
    const stm32_timer_config_t* p_config = p_object->p_config;
    stm32_tim_counter_enable(p_config->instance, false);
    stm32_tim_sr_clear(p_config->instance, TIM_SR_UIF);
    p_config->instance->DIER &= (uint16_t)(~TIM_DIER_UIE);
    return 0;
}

// @brief 更新中断处理
static void drv_timer_up_irq_handle(stm32_timer_object_t* p_object)
{
    if (p_object->p_info == NULL) {
        return;
    }
    htd_timer_handle_t* p_handle = p_object->p_info->who[0];
    if (p_handle == NULL) {
        return;
    }

    TIM_TypeDef *instance = p_object->p_config->instance;
    uint32_t arr = stm32_tim_arr_get(instance);
    uint32_t diff_us = arr + 1;
    p_handle->elapsed_us += diff_us;
    if (p_handle->elapsed_us < p_handle->timeout_us) {
        diff_us = p_handle->timeout_us - p_handle->elapsed_us;
        if (diff_us > arr) {
            return;
        }
        if (diff_us > stm32_tim_counter_get(instance) + 3) {
            instance->ARR = (uint16_t)diff_us;
            print_debug("arr reset: %u", diff_us);
            return;
        }
        while (diff_us >= stm32_tim_counter_get(instance) + 1);
    }

    diff_us = stm32_tim_counter_get(instance);
    p_handle->notify_handle(p_handle);
    p_handle->elapsed_us = 0;
    if (p_handle->mode == HTD_TIMER_MODE_ONESHOT) {
        drv_timer_up_stop(p_handle);
        print_debug("exe cnt=%u", diff_us);
    } else {
        instance->ARR = p_handle->arr_def;
        print_debug("exe cnt=%u, arr=%u", diff_us, p_handle->arr_def);
    }
}

// @brief 控制句柄
static int32_t drv_timer_ctrl_handle(void* handle, htd_timer_cmd_t cmd, void* p_param, uint32_t param_len)
{
    htd_timer_handle_t* p_handle = (htd_timer_handle_t*)handle;
    stm32_timer_object_t* p_object = (stm32_timer_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_config->channel) {
        if (cmd == HTD_TIMER_CMD_CREATE)  { return drv_timer_cc_create(p_handle); }
        if (cmd == HTD_TIMER_CMD_DESTROY) { return drv_timer_cc_destroy(p_handle); }
        if (cmd == HTD_TIMER_CMD_START)   { return drv_timer_cc_start(p_handle); }
        if (cmd == HTD_TIMER_CMD_RESTART) { return drv_timer_cc_restart(p_handle); }
        if (cmd == HTD_TIMER_CMD_STOP)    { return drv_timer_cc_stop(p_handle); }
    } else {
        if (cmd == HTD_TIMER_CMD_CREATE)  { return drv_timer_up_create(p_handle); }
        if (cmd == HTD_TIMER_CMD_DESTROY) { return drv_timer_up_destroy(p_handle); }
        if (cmd == HTD_TIMER_CMD_START)   { return drv_timer_up_start(p_handle); }
        if (cmd == HTD_TIMER_CMD_RESTART) { return drv_timer_up_restart(p_handle); }
        if (cmd == HTD_TIMER_CMD_STOP)    { return drv_timer_up_stop(p_handle); }
    }
    if (cmd == HTD_TIMER_CMD_MODE_SET) {
        return drv_timer_mode_set(p_handle);
    }
    return (-ERROR_CODE_INVALID_PARAM);
}


//////////////////////////////////////////////////////////////////////
// 中断入口，供 htd_drv_timer_irq.c 里的真实向量调用
void stm32_timer_cc_irq_entry(uint32_t idx, uint8_t ch_idx)
{
    if (idx >= TIM_OBJECT_COUNT) { return; }
    stm32_timer_object_t* p_object = &m_timer_objects[idx];
    if (p_object->p_config == NULL || p_object->p_config->channel == 0) { return; }
    if (ch_idx >= 4) { return; }

    static const uint16_t cc_flag[4] = {TIM_SR_CC1IF, TIM_SR_CC2IF, TIM_SR_CC3IF, TIM_SR_CC4IF};
    TIM_TypeDef *instance = p_object->p_config->instance;
    if (instance->SR & cc_flag[ch_idx]) {
        stm32_tim_sr_clear(instance, cc_flag[ch_idx]);
        drv_timer_cc_irq_handle(p_object, ch_idx);
    }
}

void stm32_timer_up_irq_entry(uint32_t idx)
{
    if (idx >= TIM_OBJECT_COUNT) { return; }
    stm32_timer_object_t* p_object = &m_timer_objects[idx];
    if (p_object->p_config == NULL) { return; }
    stm32_tim_sr_clear(p_object->p_config->instance, TIM_SR_UIF);
    if (p_object->p_config->channel == 0) {
        drv_timer_up_irq_handle(p_object);
    }
}


//////////////////////////////////////////////////////////////////////
// 设备注册
#if defined(BSP_USING_TIM1_MODE_TIM) && defined(TIM1)
    HTD_DEV_REGISTER(tim1, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[0]);
#endif
#if defined(BSP_USING_TIM2_MODE_TIM) && defined(TIM2)
    HTD_DEV_REGISTER(tim2, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[1]);
#endif
#if defined(BSP_USING_TIM3_MODE_TIM) && defined(TIM3)
    HTD_DEV_REGISTER(tim3, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[2]);
#endif
#if defined(BSP_USING_TIM4_MODE_TIM) && defined(TIM4)
    HTD_DEV_REGISTER(tim4, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[3]);
#endif
#if defined(BSP_USING_TIM5_MODE_TIM) && defined(TIM5)
    HTD_DEV_REGISTER(tim5, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[4]);
#endif
#if defined(BSP_USING_TIM6_MODE_TIM) && defined(TIM6)
    HTD_DEV_REGISTER(tim6, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[5]);
#endif
#if defined(BSP_USING_TIM7_MODE_TIM) && defined(TIM7)
    HTD_DEV_REGISTER(tim7, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[6]);
#endif
#if defined(BSP_USING_TIM8_MODE_TIM) && defined(TIM8)
    HTD_DEV_REGISTER(tim8, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[7]);
#endif
#if defined(BSP_USING_TIM9_MODE_TIM) && defined(TIM9)
    HTD_DEV_REGISTER(tim9, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[8]);
#endif
#if defined(BSP_USING_TIM10_MODE_TIM) && defined(TIM10)
    HTD_DEV_REGISTER(tim10, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[9]);
#endif
#if defined(BSP_USING_TIM11_MODE_TIM) && defined(TIM11)
    HTD_DEV_REGISTER(tim11, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[10]);
#endif
#if defined(BSP_USING_TIM12_MODE_TIM) && defined(TIM12)
    HTD_DEV_REGISTER(tim12, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[11]);
#endif
#if defined(BSP_USING_TIM13_MODE_TIM) && defined(TIM13)
    HTD_DEV_REGISTER(tim13, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[12]);
#endif
#if defined(BSP_USING_TIM14_MODE_TIM) && defined(TIM14)
    HTD_DEV_REGISTER(tim14, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[13]);
#endif

// @brief 初始化
static int32_t drv_timer_init(void)
{
    for (uint32_t i=0; i<TIM_OBJECT_COUNT; ++i) {
        htd_memset(&m_timer_objects[i], 0, sizeof(m_timer_objects[i]));
        m_timer_objects[i].p_config = stm32_timer_config_get(i);
    }
    return 0;
}
DEVICE_INIT_FUNC_REGISTER(drv_timer_init);
#endif /* BSP_USING_TIMx_MODE_TIM */
