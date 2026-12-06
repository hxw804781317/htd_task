// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   1           // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.occ"
#include "htd_device.h"
#include "htd_drv_common.h"
#include "htd_drv_gpio.h"
#include "htd_drv_timer.h"

#if defined(BSP_USING_TIM1_MODE_OCC) || defined(BSP_USING_TIM2_MODE_OCC) || defined(BSP_USING_TIM3_MODE_OCC) || \
    defined(BSP_USING_TIM4_MODE_OCC) || defined(BSP_USING_TIM5_MODE_OCC) || defined(BSP_USING_TIM6_MODE_OCC) || \
    defined(BSP_USING_TIM7_MODE_OCC) || defined(BSP_USING_TIM8_MODE_OCC) || defined(BSP_USING_TIM9_MODE_OCC) || \
    defined(BSP_USING_TIM10_MODE_OCC)|| defined(BSP_USING_TIM11_MODE_OCC)|| defined(BSP_USING_TIM12_MODE_OCC)|| \
    defined(BSP_USING_TIM13_MODE_OCC)|| defined(BSP_USING_TIM14_MODE_OCC)
//////////////////////////////////////////////////////////////////////
// 实例索引固定等于 TIM 编号 - 1，与 timer / pwm / 中断桥保持一致
#define OCC_OBJECT_COUNT                14

// OCC 配置
typedef struct {
    TIM_TypeDef* instance;
    uint8_t      ch_num;
    IRQn_Type    cc_irq;
} stm32_occ_config_t;

// OCC 信息：一个定时器的 4 个通道可以各挂一个句柄
typedef struct {
    uint32_t         ch_use;
    htd_occ_handle_t* who[4];
} stm32_occ_info_t;

typedef struct {
    const stm32_occ_config_t* p_config;
    stm32_occ_info_t* p_info;
    uint8_t idx;
} stm32_occ_object_t;
static stm32_occ_object_t m_occ_objects[OCC_OBJECT_COUNT];


//////////////////////////////////////////////////////////////////////
// 自适配引脚表：与 pwm 一致，只有 F2/F4/F7 的标准引脚相同
#if defined(SOC_SERIES_STM32F2) || defined(SOC_SERIES_STM32F4) || defined(SOC_SERIES_STM32F7)
#define STM32_OCC_PIN_AUTO              1
static const pin_num_t m_occ_pin_table[OCC_OBJECT_COUNT][4] = {
    {PIN_NUM_GET(A,8),  PIN_NUM_GET(A,9),  PIN_NUM_GET(A,10), PIN_NUM_GET(A,11)},   // TIM1
    {PIN_NUM_GET(A,0),  PIN_NUM_GET(A,1),  PIN_NUM_GET(A,2),  PIN_NUM_GET(A,3)},    // TIM2
    {PIN_NUM_GET(A,6),  PIN_NUM_GET(A,7),  PIN_NUM_GET(B,0),  PIN_NUM_GET(B,1)},    // TIM3
    {PIN_NUM_GET(B,6),  PIN_NUM_GET(B,7),  PIN_NUM_GET(B,8),  PIN_NUM_GET(B,9)},    // TIM4
    {PIN_NUM_GET(A,0),  PIN_NUM_GET(A,1),  PIN_NUM_GET(A,2),  PIN_NUM_GET(A,3)},    // TIM5
    {PIN_NUM_INVALID,   PIN_NUM_INVALID,   PIN_NUM_INVALID,   PIN_NUM_INVALID},     // TIM6
    {PIN_NUM_INVALID,   PIN_NUM_INVALID,   PIN_NUM_INVALID,   PIN_NUM_INVALID},     // TIM7
    {PIN_NUM_GET(C,6),  PIN_NUM_GET(C,7),  PIN_NUM_GET(C,8),  PIN_NUM_GET(C,9)},    // TIM8
    {PIN_NUM_GET(A,2),  PIN_NUM_GET(A,3),  PIN_NUM_INVALID,   PIN_NUM_INVALID},     // TIM9
    {PIN_NUM_GET(B,8),  PIN_NUM_INVALID,   PIN_NUM_INVALID,   PIN_NUM_INVALID},     // TIM10
    {PIN_NUM_GET(B,9),  PIN_NUM_INVALID,   PIN_NUM_INVALID,   PIN_NUM_INVALID},     // TIM11
    {PIN_NUM_GET(B,14), PIN_NUM_GET(B,15), PIN_NUM_INVALID,   PIN_NUM_INVALID},     // TIM12
    {PIN_NUM_GET(A,6),  PIN_NUM_INVALID,   PIN_NUM_INVALID,   PIN_NUM_INVALID},     // TIM13
    {PIN_NUM_GET(A,7),  PIN_NUM_INVALID,   PIN_NUM_INVALID,   PIN_NUM_INVALID},     // TIM14
};
#endif

// @brief 设置通道输出模式
// @param oc_mode 3: TOGGLE, 4: FORCED INACTIVE, 5: FORCED ACTIVE
static void stm32_occ_ch_mode_set(TIM_TypeDef* instance, uint8_t ch_idx, uint32_t oc_mode)
{
    volatile uint32_t* p_ccmr;
    uint32_t shift;

    if (ch_idx == 0 || ch_idx == 1) {
        p_ccmr = &instance->CCMR1;
        shift = (ch_idx == 0) ? 4u : 12u;
    } else if (ch_idx == 2 || ch_idx == 3) {
        p_ccmr = &instance->CCMR2;
        shift = (ch_idx == 2) ? 4u : 12u;
    } else {
        return ;
    }
    // 关掉预装载，比较值写完立即生效
    *p_ccmr = (*p_ccmr & ~((7u << shift) | (1u << (shift - 1)))) | (oc_mode << shift);
}

// @brief 使能 / 禁用通道输出
static void stm32_occ_ch_enable(TIM_TypeDef* instance, uint8_t ch_idx, bool is_enable)
{
    if (is_enable) {
        instance->CCER |= (1u << (ch_idx * 4));
    } else {
        instance->CCER &= ~(1u << (ch_idx * 4));
    }
}

// @brief 清某个通道的停止状态
static void stm32_occ_ch_stop(TIM_TypeDef* instance, uint8_t ch_idx)
{
    instance->DIER &= ~(1u << (ch_idx + 1));            // 关 CCxIE
    stm32_occ_ch_enable(instance, ch_idx, false);
    instance->SR = ~(1u << (ch_idx + 1));               // 清 CCxIF
}

// @brief 打开 OCC
static int32_t drv_occ_open(htd_occ_handle_t* p_handle)
{
    stm32_occ_object_t* p_object = (stm32_occ_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_config == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    const stm32_occ_config_t* p_config = p_object->p_config;
    if (p_config->ch_num == 0) {
        return (-ERROR_CODE_NOT_SUPPORTED);
    }

#ifndef STM32_OCC_PIN_AUTO
    (void)p_handle;
    print_error("occ pin mapping not support on this series.");
    return (-ERROR_CODE_NOT_SUPPORTED);
#else
    uint32_t idx = p_object->idx;
    uint32_t ch_idx;
    for (ch_idx=0; ch_idx<p_config->ch_num; ++ch_idx) {
        if (m_occ_pin_table[idx][ch_idx] != PIN_NUM_INVALID && m_occ_pin_table[idx][ch_idx] == p_handle->pin_num) {
            break;
        }
    }
    if (ch_idx >= p_config->ch_num) {
        print_error("occ pin not match, pin=%d", p_handle->pin_num);
        return (-ERROR_CODE_NOT_SUPPORTED);
    }
    if (p_object->p_info && p_object->p_info->who[ch_idx]) {
        print_error("occ has opened. ch=%d", ch_idx);
        return (-ERROR_CODE_BUSY);
    }

    TIM_TypeDef* instance = p_config->instance;
    if (p_object->p_info == NULL) {
        p_object->p_info = (stm32_occ_info_t*)htd_drv_malloc(sizeof(stm32_occ_info_t));
        ASSERT(p_object->p_info);
        htd_memset(p_object->p_info, 0, sizeof(stm32_occ_info_t));

        drv_clock_timer_enable(instance, true);
        instance->CR1 = 0;
        instance->CCER = 0;
        instance->CCMR1 = 0;
        instance->CCMR2 = 0;
        instance->DIER = 0;
        instance->PSC = p_handle->prescaler;
        instance->ARR = 0xffff;
        instance->CNT = 0;
        instance->EGR = TIM_EGR_UG;
        instance->SR = 0;
        instance->CR1 = TIM_CR1_CEN;        // 自由运行，比较值按绝对时间点写入
        if ((idx == 0) || (idx == 7)) {
            instance->BDTR |= TIM_BDTR_MOE;
        }

        HAL_NVIC_SetPriority(p_config->cc_irq, 0, 0);
        HAL_NVIC_EnableIRQ(p_config->cc_irq);
    } else {
        stm32_occ_ch_stop(instance, (uint8_t)ch_idx);
    }

    p_object->p_info->ch_use |= (1u << ch_idx);
    p_object->p_info->who[ch_idx] = p_handle;

    // 极性：HL 先输出高，LH 先输出低
    if (p_handle->mode == HTD_OCC_MODE_HL) {
        instance->CCER &= ~(1u << (ch_idx * 4 + 1));
    } else {
        instance->CCER |= (1u << (ch_idx * 4 + 1));
    }
    drv_pin_af_occ(p_handle->pin_num, 0, (p_handle->mode == HTD_OCC_MODE_HL) ? 0 : 1);

    p_handle->freq_hz = stm32_timer_clock_get(instance) / ((uint32_t)p_handle->prescaler + 1);
    p_handle->state = HTD_OCC_STATE_STOP;
    print_debug("occ open success. idx=%d ch=%d", idx, ch_idx);
    return ERROR_CODE_SUCCESS;
#endif
}

// @brief 关闭 OCC
static int32_t drv_occ_close(htd_occ_handle_t* p_handle)
{
    stm32_occ_object_t* p_object = (stm32_occ_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    const stm32_occ_config_t* p_config = p_object->p_config;
    stm32_occ_info_t* p_info = p_object->p_info;

    for (uint32_t i=0; i<ARRAY_COUNT(p_info->who); ++i) {
        if (p_info->who[i] != p_handle) {
            continue;
        }
        stm32_occ_ch_stop(p_config->instance, (uint8_t)i);
        p_info->ch_use &= ~(1u << i);
        p_info->who[i] = NULL;
        break;
    }

    if (p_info->ch_use == 0) {
        htd_drv_free(p_info);
        p_object->p_info = NULL;

        p_config->instance->CR1 &= ~TIM_CR1_CEN;
        p_config->instance->DIER = 0;
        p_config->instance->CCER = 0;
        p_config->instance->SR = 0;
        if ((p_object->idx == 0) || (p_object->idx == 7)) {
            p_config->instance->BDTR &= ~TIM_BDTR_MOE;
        }
        HAL_NVIC_DisableIRQ(p_config->cc_irq);
        drv_clock_timer_enable(p_config->instance, false);
    }
    return ERROR_CODE_SUCCESS;
}

// @brief 启动多脉冲输出
static int32_t drv_occ_cc_start(htd_occ_handle_t* p_handle)
{
    stm32_occ_object_t* p_object = (stm32_occ_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    if (p_handle->p_pulse_array == NULL || p_handle->pulse_array_size == 0) {
        return (-ERROR_CODE_INVALID_PARAM);
    }
    TIM_TypeDef* instance = p_object->p_config->instance;
    stm32_occ_info_t* p_info = p_object->p_info;

    uint32_t ch_idx = ARRAY_COUNT(p_info->who);
    for (uint32_t i=0; i<ARRAY_COUNT(p_info->who); ++i) {
        if (p_info->who[i] == p_handle) {
            ch_idx = i;
            break;
        }
    }
    if (ch_idx >= ARRAY_COUNT(p_info->who)) {
        return (-ERROR_CODE_INVALID_STATE);
    }

    uint32_t add_tick = p_handle->freq_hz / 1000;   // 1ms 之后触发第一个脉冲
    if (add_tick == 0) {
        add_tick = 1;
    }
    if (add_tick > 65535) {
        add_tick = 65535;
    }

    p_handle->pulse_array_offset = 0;
    p_handle->last_pin_level = 0;
    if (p_handle->mode == HTD_OCC_MODE_HL) {
        if ((p_handle->pulse_array_size & 0x01)) {
            p_handle->last_pin_level = 1;
        }
    } else {
        if ((p_handle->pulse_array_size & 0x01) == 0) {
            p_handle->last_pin_level = 1;
        }
    }

    // 把脉冲宽度换算成绝对时间点（计数器不清零，一直跑）
    uint32_t first = (instance->CNT + add_tick) & 0xffff;
    p_handle->p_pulse_array[0] = (uint16_t)(p_handle->p_pulse_array[0] + first);
    for (uint32_t i=1; i<p_handle->pulse_array_size; ++i) {
        p_handle->p_pulse_array[i] = (uint16_t)(p_handle->p_pulse_array[i] + p_handle->p_pulse_array[i-1]);
    }

    stm32_occ_ch_mode_set(instance, (uint8_t)ch_idx, 3);        // TOGGLE
    *(volatile uint32_t*)(&instance->CCR1 + ch_idx) = p_handle->p_pulse_array[0];
    instance->SR = ~(1u << (ch_idx + 1));
    instance->DIER |= (1u << (ch_idx + 1));
    stm32_occ_ch_enable(instance, (uint8_t)ch_idx, true);

    p_handle->state = HTD_OCC_STATE_START;
    return ERROR_CODE_SUCCESS;
}

// @brief 停止多脉冲输出
static int32_t drv_occ_cc_stop(htd_occ_handle_t* p_handle)
{
    stm32_occ_object_t* p_object = (stm32_occ_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    for (uint32_t i=0; i<ARRAY_COUNT(p_object->p_info->who); ++i) {
        if (p_object->p_info->who[i] == p_handle) {
            stm32_occ_ch_stop(p_object->p_config->instance, (uint8_t)i);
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
        return drv_occ_close(p_handle);
    }
    if (cmd == HTD_OCC_CMD_START) {
        return drv_occ_cc_start(p_handle);
    }
    if (cmd == HTD_OCC_CMD_STOP) {
        return drv_occ_cc_stop(p_handle);
    }
    return (-ERROR_CODE_INVALID_PARAM);
}

// @brief 比较中断入口，由 htd_drv_timer_irq.c 调用
void stm32_occ_irq_entry(uint32_t idx)
{
    if (idx >= OCC_OBJECT_COUNT) {
        return ;
    }
    stm32_occ_object_t* p_object = &m_occ_objects[idx];
    if (p_object->p_info == NULL) {
        return ;
    }
    TIM_TypeDef* instance = p_object->p_config->instance;

    for (uint32_t i=0; i<ARRAY_COUNT(p_object->p_info->who); ++i) {
        if ((instance->SR & (1u << (i + 1))) == 0) {
            continue;
        }
        instance->SR = ~(1u << (i + 1));

        htd_occ_handle_t* p_handle = p_object->p_info->who[i];
        if (p_handle == NULL) {
            continue;
        }
        if (p_handle->p_pulse_array == NULL || p_handle->pulse_array_offset >= p_handle->pulse_array_size) {
            continue;
        }

        *(volatile uint32_t*)(&instance->CCR1 + i) = p_handle->p_pulse_array[p_handle->pulse_array_offset];
        p_handle->pulse_array_offset++;
        if (p_handle->pulse_array_offset >= p_handle->pulse_array_size) {
            // 序列播完：锁到收尾电平，不再翻转
            stm32_occ_ch_mode_set(instance, (uint8_t)i, (p_handle->last_pin_level) ? 5 : 4);
            instance->DIER &= ~(1u << (i + 1));
            p_handle->state = HTD_OCC_STATE_STOP;
            if (p_handle->occ_stop_notify_handle) {
                p_handle->occ_stop_notify_handle(p_handle);
            }
        }
    }
}

//////////////////////////////////////////////////////////////////////
#if defined(BSP_USING_TIM1_MODE_OCC) && defined(TIM1)
    static const stm32_occ_config_t m_occ1_config = {TIM1, 4, TIM1_CC_IRQn};
    HTD_DEV_REGISTER(occ1, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[0]);
#endif
#if defined(BSP_USING_TIM2_MODE_OCC) && defined(TIM2)
    static const stm32_occ_config_t m_occ2_config = {TIM2, 4, TIM2_IRQn};
    HTD_DEV_REGISTER(occ2, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[1]);
#endif
#if defined(BSP_USING_TIM3_MODE_OCC) && defined(TIM3)
    static const stm32_occ_config_t m_occ3_config = {TIM3, 4, TIM3_IRQn};
    HTD_DEV_REGISTER(occ3, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[2]);
#endif
#if defined(BSP_USING_TIM4_MODE_OCC) && defined(TIM4)
    static const stm32_occ_config_t m_occ4_config = {TIM4, 4, TIM4_IRQn};
    HTD_DEV_REGISTER(occ4, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[3]);
#endif
#if defined(BSP_USING_TIM5_MODE_OCC) && defined(TIM5)
    static const stm32_occ_config_t m_occ5_config = {TIM5, 4, TIM5_IRQn};
    HTD_DEV_REGISTER(occ5, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[4]);
#endif
#if defined(BSP_USING_TIM8_MODE_OCC) && defined(TIM8)
    static const stm32_occ_config_t m_occ8_config = {TIM8, 4, TIM8_CC_IRQn};
    HTD_DEV_REGISTER(occ8, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[7]);
#endif
#if defined(BSP_USING_TIM9_MODE_OCC) && defined(TIM9)
    static const stm32_occ_config_t m_occ9_config = {TIM9, 2, STM32_TIM9_IRQN};
    HTD_DEV_REGISTER(occ9, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[8]);
#endif
#if defined(BSP_USING_TIM10_MODE_OCC) && defined(TIM10)
    static const stm32_occ_config_t m_occ10_config = {TIM10, 1, STM32_TIM10_IRQN};
    HTD_DEV_REGISTER(occ10, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[9]);
#endif
#if defined(BSP_USING_TIM11_MODE_OCC) && defined(TIM11)
    static const stm32_occ_config_t m_occ11_config = {TIM11, 1, STM32_TIM11_IRQN};
    HTD_DEV_REGISTER(occ11, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[10]);
#endif
#if defined(BSP_USING_TIM12_MODE_OCC) && defined(TIM12)
    static const stm32_occ_config_t m_occ12_config = {TIM12, 2, STM32_TIM12_IRQN};
    HTD_DEV_REGISTER(occ12, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[11]);
#endif
#if defined(BSP_USING_TIM13_MODE_OCC) && defined(TIM13)
    static const stm32_occ_config_t m_occ13_config = {TIM13, 1, STM32_TIM13_IRQN};
    HTD_DEV_REGISTER(occ13, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[12]);
#endif
#if defined(BSP_USING_TIM14_MODE_OCC) && defined(TIM14)
    static const stm32_occ_config_t m_occ14_config = {TIM14, 1, STM32_TIM14_IRQN};
    HTD_DEV_REGISTER(occ14, HTD_OCC_DEV_IDENTIFY, drv_occ_ctrl_handle, &m_occ_objects[13]);
#endif

// @brief 初始化：把每个实例的配置挂到对象上
static int32_t drv_tim_occ_init(void)
{
    htd_memset(m_occ_objects, 0, sizeof(m_occ_objects));
    for (uint32_t i=0; i<OCC_OBJECT_COUNT; ++i) {
        m_occ_objects[i].idx = (uint8_t)i;
        m_occ_objects[i].p_config = NULL;
    }
#if defined(BSP_USING_TIM1_MODE_OCC) && defined(TIM1)
    m_occ_objects[0].p_config = &m_occ1_config;
#endif
#if defined(BSP_USING_TIM2_MODE_OCC) && defined(TIM2)
    m_occ_objects[1].p_config = &m_occ2_config;
#endif
#if defined(BSP_USING_TIM3_MODE_OCC) && defined(TIM3)
    m_occ_objects[2].p_config = &m_occ3_config;
#endif
#if defined(BSP_USING_TIM4_MODE_OCC) && defined(TIM4)
    m_occ_objects[3].p_config = &m_occ4_config;
#endif
#if defined(BSP_USING_TIM5_MODE_OCC) && defined(TIM5)
    m_occ_objects[4].p_config = &m_occ5_config;
#endif
#if defined(BSP_USING_TIM8_MODE_OCC) && defined(TIM8)
    m_occ_objects[7].p_config = &m_occ8_config;
#endif
#if defined(BSP_USING_TIM9_MODE_OCC) && defined(TIM9)
    m_occ_objects[8].p_config = &m_occ9_config;
#endif
#if defined(BSP_USING_TIM10_MODE_OCC) && defined(TIM10)
    m_occ_objects[9].p_config = &m_occ10_config;
#endif
#if defined(BSP_USING_TIM11_MODE_OCC) && defined(TIM11)
    m_occ_objects[10].p_config = &m_occ11_config;
#endif
#if defined(BSP_USING_TIM12_MODE_OCC) && defined(TIM12)
    m_occ_objects[11].p_config = &m_occ12_config;
#endif
#if defined(BSP_USING_TIM13_MODE_OCC) && defined(TIM13)
    m_occ_objects[12].p_config = &m_occ13_config;
#endif
#if defined(BSP_USING_TIM14_MODE_OCC) && defined(TIM14)
    m_occ_objects[13].p_config = &m_occ14_config;
#endif
    return ERROR_CODE_SUCCESS;
}
DEVICE_INIT_FUNC_REGISTER(drv_tim_occ_init);

#endif /* BSP_USING_TIMx_MODE_OCC */
