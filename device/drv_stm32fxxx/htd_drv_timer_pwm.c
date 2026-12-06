// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   1           // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.pwm"
#include "htd_device.h"
#include "htd_drv_common.h"
#include "htd_drv_gpio.h"
#include "htd_drv_timer.h"

#if defined(BSP_USING_TIM1_MODE_PWM) || defined(BSP_USING_TIM2_MODE_PWM) || defined(BSP_USING_TIM3_MODE_PWM) || \
    defined(BSP_USING_TIM4_MODE_PWM) || defined(BSP_USING_TIM5_MODE_PWM) || defined(BSP_USING_TIM6_MODE_PWM) || \
    defined(BSP_USING_TIM7_MODE_PWM) || defined(BSP_USING_TIM8_MODE_PWM) || defined(BSP_USING_TIM9_MODE_PWM) || \
    defined(BSP_USING_TIM10_MODE_PWM)|| defined(BSP_USING_TIM11_MODE_PWM)|| defined(BSP_USING_TIM12_MODE_PWM)|| \
    defined(BSP_USING_TIM13_MODE_PWM)|| defined(BSP_USING_TIM14_MODE_PWM)
//////////////////////////////////////////////////////////////////////
// 实例索引固定等于 TIM 编号 - 1，与 timer / 中断桥保持一致
#define PWM_OBJECT_COUNT                14

// PWM 配置
typedef struct {
    TIM_TypeDef* instance;
    uint8_t      ch_num;        // 该实例可用的比较通道数，0 表示没有输出通道
    IRQn_Type    cc_irq;        // 比较中断 / 通用向量
    IRQn_Type    up_irq;        // 更新中断向量，与 cc_irq 相同时表示共用一个向量
} stm32_pwm_config_t;

// 占空比数组信息
typedef struct {
    uint8_t  duty_bytes;                        // 数组元素位长，1、2、4
    uint8_t* p_duty_array;
    uint16_t duty_array_size;
    uint16_t duty_array_offset;
    uint32_t loop_count;                        // 0xffffffff 代表执行无数遍
    uint32_t loop_offset;
} stm32_pwm_duty_array_t;

// PWM 信息
typedef struct {
    htd_pwm_handle_t* who;
    uint16_t duty[4];
    stm32_pwm_duty_array_t* p_duty_array[4];
    bool ch_onoff[4];
} stm32_pwm_info_t;

// PWM
typedef struct {
    const stm32_pwm_config_t* p_config;
    stm32_pwm_info_t* p_info;
    uint8_t idx;                // 固定实例索引
} stm32_pwm_object_t;
static stm32_pwm_object_t m_pwm_objects[PWM_OBJECT_COUNT];


//////////////////////////////////////////////////////////////////////
// @brief 通道的 CCMR 配置：输出比较模式 + 预装载
// @param oc_mode 0: PWM1(先高后低) 1: PWM2(先低后高)
static void stm32_pwm_ch_mode_set(TIM_TypeDef* instance, uint8_t ch_idx, uint32_t oc_mode)
{
    uint32_t mode = (oc_mode == 0) ? 6u : 7u;      // 110: PWM1, 111: PWM2
    volatile uint32_t* p_ccmr;
    uint32_t shift;
    uint32_t preload_bit;

    if (ch_idx == 0 || ch_idx == 1) {
        p_ccmr = &instance->CCMR1;
        shift = (ch_idx == 0) ? 4u : 12u;
        preload_bit = (ch_idx == 0) ? (1u << 3) : (1u << 11);
    } else if (ch_idx == 2 || ch_idx == 3) {
        p_ccmr = &instance->CCMR2;
        shift = (ch_idx == 2) ? 4u : 12u;
        preload_bit = (ch_idx == 2) ? (1u << 3) : (1u << 11);
    } else {
        return ;
    }
    *p_ccmr = (*p_ccmr & ~(7u << shift)) | (mode << shift) | preload_bit;
}

// @brief 使能比较通道输出
static void stm32_pwm_ch_enable(TIM_TypeDef* instance, uint8_t ch_idx)
{
    instance->CCER |= (1u << (ch_idx * 4));
}

// @brief 禁用比较通道输出
static void stm32_pwm_ch_disable(TIM_TypeDef* instance, uint8_t ch_idx)
{
    instance->CCER &= ~(1u << (ch_idx * 4));
}

// @brief 设置比较值
static void stm32_pwm_ch_duty_set(TIM_TypeDef* instance, uint8_t ch_idx, uint16_t duty)
{
    volatile uint32_t* p_ccr = &instance->CCR1 + ch_idx;
    *p_ccr = duty;
}

// @brief 取出 AF 号（F1 无 AF 号，填 0 由引脚复用层忽略）
static uint8_t stm32_pwm_af_get(uint32_t idx)
{
    static const uint8_t af_table[PWM_OBJECT_COUNT] = {
        1,      // TIM1
        1,      // TIM2
        2,      // TIM3
        2,      // TIM4
        2,      // TIM5
        0,      // TIM6
        0,      // TIM7
        3,      // TIM8
        3,      // TIM9
        3,      // TIM10
        3,      // TIM11
        9,      // TIM12
        9,      // TIM13
        9,      // TIM14
    };
    return (idx < PWM_OBJECT_COUNT) ? af_table[idx] : 0;
}

// 自适配引脚表：只有 F2/F4/F7 各通道的标准引脚一致，其他系列要求用户显式给引脚
#if defined(SOC_SERIES_STM32F2) || defined(SOC_SERIES_STM32F4) || defined(SOC_SERIES_STM32F7)
#define STM32_PWM_PIN_AUTO              1
static const pin_num_t m_pwm_pin_table[PWM_OBJECT_COUNT][4] = {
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

// @brief 推进一次占空比数组
static void stm32_pwm_duty_array_next(stm32_pwm_object_t* p_object, uint8_t ch_idx)
{
    stm32_pwm_duty_array_t* p_array = p_object->p_info->p_duty_array[ch_idx];
    uint16_t duty;

    if (p_array->duty_bytes == 1) {
        duty = p_array->p_duty_array[p_array->duty_array_offset];
    } else if (p_array->duty_bytes == 2) {
        duty = *(uint16_t*)&p_array->p_duty_array[p_array->duty_array_offset * 2];
    } else {
        duty = (uint16_t)(*(uint32_t*)&p_array->p_duty_array[p_array->duty_array_offset * 4]);
    }
    stm32_pwm_ch_duty_set(p_object->p_config->instance, ch_idx, duty);

    p_array->duty_array_offset++;
    if (p_array->duty_array_offset >= p_array->duty_array_size) {
        p_array->duty_array_offset = 0;
        if (p_array->loop_count != 0xffffffff) {
            p_array->loop_offset++;
            if (p_array->loop_offset >= p_array->loop_count) {
                // 播放结束：关通道，由中断入口统一关中断
                stm32_pwm_ch_disable(p_object->p_config->instance, ch_idx);
                p_object->p_info->ch_onoff[ch_idx] = false;
            }
        }
    }
}

// @brief 释放某个通道的占空比数组
static void stm32_pwm_duty_array_free(stm32_pwm_object_t* p_object, uint8_t ch_idx)
{
    stm32_pwm_duty_array_t* p_array = p_object->p_info->p_duty_array[ch_idx];
    if (p_array == NULL) {
        return ;
    }
    if (p_array->p_duty_array) {
        htd_drv_free(p_array->p_duty_array);
    }
    htd_drv_free(p_array);
    p_object->p_info->p_duty_array[ch_idx] = NULL;
}

// @brief 打开 PWM
static int32_t drv_pwm_open(htd_pwm_handle_t* p_handle, const htd_pwm_user_config_t* p_user_config)
{
    stm32_pwm_object_t* p_object = (stm32_pwm_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_config == NULL) {
        print_error("pwm instance not opened.");
        return (-ERROR_CODE_INVALID_STATE);
    }
    if (p_object->p_info) {
        print_error("pwm has opened.");
        return (-ERROR_CODE_BUSY);
    }

    const stm32_pwm_config_t* p_config = p_object->p_config;
    if (p_config->ch_num == 0) {
        print_error("pwm instance has no channel.");
        return (-ERROR_CODE_NOT_SUPPORTED);
    }
    uint32_t idx = p_object->idx;

    uint32_t i;
    bool flag = true;

    if (p_user_config->pin_auto != PIN_NUM_INVALID) {
#ifdef STM32_PWM_PIN_AUTO
        // 引脚自适配通道
        for (i=0; i<p_config->ch_num; ++i) {
            if (m_pwm_pin_table[idx][i] == p_user_config->pin_auto) {
                flag = false;
                p_handle->pwm_channel = (uint8_t)i;
                break;
            }
        }
        if (flag) {
            print_error("pwm pin auto failed, pin=%d", p_user_config->pin_auto);
            return (-ERROR_CODE_INVALID_PARAM);
        }
        for (i=0; i<ARRAY_COUNT(p_handle->pin_num); ++i) {
            p_handle->pin_num[i] = (i == p_handle->pwm_channel) ? p_user_config->pin_auto : PIN_NUM_INVALID;
        }
#else
        print_error("pwm pin auto not support on this series.");
        return (-ERROR_CODE_NOT_SUPPORTED);
#endif
    } else {
        // 用户指定引脚；超出该实例通道数的丢弃
        for (i=0; i<ARRAY_COUNT(p_handle->pin_num); ++i) {
            if (p_handle->pin_num[i] == PIN_NUM_INVALID) {
                continue;
            }
            if (i >= p_config->ch_num) {
                p_handle->pin_num[i] = PIN_NUM_INVALID;
                continue;
            }
            flag = false;
        }
        if (flag) {
            print_error("pwm no pin.");
            return (-ERROR_CODE_INVALID_PARAM);
        }
    }

    // 引脚复用
    for (i=0; i<ARRAY_COUNT(p_handle->pin_num); ++i) {
        if (p_handle->pin_num[i] != PIN_NUM_INVALID) {
            drv_pin_af_pwm(p_handle->pin_num[i], stm32_pwm_af_get(idx),
                           (p_handle->mode == HTD_PWM_MODE_HL) ? 0 : 1);
        }
    }

    p_object->p_info = (stm32_pwm_info_t*)htd_drv_malloc(sizeof(stm32_pwm_info_t));
    ASSERT(p_object->p_info);
    htd_memset(p_object->p_info, 0, sizeof(stm32_pwm_info_t));

    // 使能时钟
    drv_clock_timer_enable(p_config->instance, true);

    TIM_TypeDef* instance = p_config->instance;
    instance->CR1 = 0;
    instance->CCER = 0;
    instance->CCMR1 = 0;
    instance->CCMR2 = 0;
    instance->DIER = 0;
    instance->PSC = p_handle->prescaler;
    instance->ARR = 0xffff;
    instance->CNT = 0;
    instance->EGR = TIM_EGR_UG;         // 立刻装载 PSC
    instance->SR = 0;
    // 向上计数 + ARR 预装载（周期/占空比在更新事件后生效）
    instance->CR1 = TIM_CR1_ARPE;
    // 高级定时器需要打开主输出
    if ((idx == 0) || (idx == 7)) {
        instance->BDTR |= TIM_BDTR_MOE;
    }

    // 使能中断向量
    HAL_NVIC_SetPriority(p_config->cc_irq, 0, 0);
    HAL_NVIC_EnableIRQ(p_config->cc_irq);
    if (p_config->up_irq != p_config->cc_irq) {
        HAL_NVIC_SetPriority(p_config->up_irq, 0, 0);
        HAL_NVIC_EnableIRQ(p_config->up_irq);
    }

    p_object->p_info->who = p_handle;
    p_handle->freq_hz = stm32_timer_clock_get(instance);
    p_handle->period = 0xffff;
    print_debug("pwm open success.");
    return ERROR_CODE_SUCCESS;
}

// @brief 关闭 PWM
static int32_t drv_pwm_close(htd_pwm_handle_t* p_handle)
{
    stm32_pwm_object_t* p_object = (stm32_pwm_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL || p_object->p_info->who != p_handle) {
        print_error("pwm close failed.");
        return (-ERROR_CODE_INVALID_STATE);
    }

    const stm32_pwm_config_t* p_config = p_object->p_config;
    TIM_TypeDef* instance = p_config->instance;

    for (uint32_t i=0; i<ARRAY_COUNT(p_handle->pin_num); ++i) {
        stm32_pwm_ch_disable(instance, (uint8_t)i);
        stm32_pwm_duty_array_free(p_object, (uint8_t)i);
    }

    instance->CR1 &= ~TIM_CR1_CEN;
    instance->DIER = 0;
    instance->CCER = 0;
    instance->SR = 0;
    if ((p_object->idx == 0) || (p_object->idx == 7)) {
        instance->BDTR &= ~TIM_BDTR_MOE;
    }

    HAL_NVIC_DisableIRQ(p_config->cc_irq);
    if (p_config->up_irq != p_config->cc_irq) {
        HAL_NVIC_DisableIRQ(p_config->up_irq);
    }
    drv_clock_timer_enable(instance, false);

    htd_drv_free(p_object->p_info);
    p_object->p_info = NULL;
    return ERROR_CODE_SUCCESS;
}

// @brief 设置周期
static int32_t drv_pwm_period_set(htd_pwm_handle_t* p_handle, uint16_t period)
{
    stm32_pwm_object_t* p_object = (stm32_pwm_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL || p_object->p_info->who != p_handle) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    print_debug("set period: %u", period);
    p_handle->period = period;
    p_object->p_config->instance->ARR = period;
    return ERROR_CODE_SUCCESS;
}

// @brief 设置占空比，通道可以在运行中修改
static int32_t drv_pwm_duty_set(htd_pwm_handle_t* p_handle, htd_pwm_duty_param_t* p_param)
{
    stm32_pwm_object_t* p_object = (stm32_pwm_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL || p_object->p_info->who != p_handle) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    if (p_param->ch_idx >= ARRAY_COUNT(p_handle->pin_num)) {
        return (-ERROR_CODE_INVALID_PARAM);
    }
    print_debug("set duty: %d->%u, period=%u", p_param->ch_idx, p_param->duty, p_handle->period);
    ASSERT(p_param->duty <= p_handle->period);

    // 换成单点占空比前，先释放该通道的数组
    stm32_pwm_duty_array_free(p_object, p_param->ch_idx);

    p_object->p_info->duty[p_param->ch_idx] = p_param->duty;
    stm32_pwm_ch_duty_set(p_object->p_config->instance, p_param->ch_idx, p_param->duty);

    // 没有连续 PWM，关更新中断
    for (uint32_t i=0; i<ARRAY_COUNT(p_object->p_info->p_duty_array); ++i) {
        if (p_object->p_info->p_duty_array[i]) {
            return ERROR_CODE_SUCCESS;
        }
    }
    p_object->p_config->instance->DIER &= ~TIM_DIER_UIE;
    return ERROR_CODE_SUCCESS;
}

// @brief 设置占空比数组，配置时该通道必须停止
static int32_t drv_pwm_duty_array_set(htd_pwm_handle_t* p_handle, htd_pwm_duty_array_param_t* p_param)
{
    stm32_pwm_object_t* p_object = (stm32_pwm_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL || p_object->p_info->who != p_handle) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    if (p_param->ch_idx >= ARRAY_COUNT(p_handle->pin_num)) {
        return (-ERROR_CODE_INVALID_PARAM);
    }
    if (p_param->duty_array_size == 0 || p_param->p_duty_array == NULL) {
        return (-ERROR_CODE_INVALID_PARAM);
    }
    if (p_param->duty_bytes != 1 && p_param->duty_bytes != 2 && p_param->duty_bytes != 4) {
        return (-ERROR_CODE_INVALID_PARAM);
    }
    if (p_object->p_info->ch_onoff[p_param->ch_idx]) {
        print_error("duty array set while channel running.");
        return (-ERROR_CODE_BUSY);
    }

    stm32_pwm_duty_array_free(p_object, p_param->ch_idx);

    uint32_t bytes = (uint32_t)p_param->duty_array_size * p_param->duty_bytes;
    stm32_pwm_duty_array_t* p_array = (stm32_pwm_duty_array_t*)htd_drv_malloc(sizeof(stm32_pwm_duty_array_t));
    ASSERT(p_array);
    htd_memset(p_array, 0, sizeof(stm32_pwm_duty_array_t));
    p_array->p_duty_array = (uint8_t*)htd_drv_malloc(bytes);
    ASSERT(p_array->p_duty_array);
    htd_memcpy(p_array->p_duty_array, p_param->p_duty_array, bytes);
    p_array->duty_bytes = p_param->duty_bytes;
    p_array->duty_array_size = p_param->duty_array_size;
    p_array->loop_count = p_param->loop_count;
    p_object->p_info->p_duty_array[p_param->ch_idx] = p_array;
    return ERROR_CODE_SUCCESS;
}

// @brief 检查通道是否正在运行
static int32_t drv_pwm_is_active(htd_pwm_handle_t* p_handle, uint8_t ch_idx)
{
    stm32_pwm_object_t* p_object = (stm32_pwm_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL || p_object->p_info->who != p_handle) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    if (ch_idx >= ARRAY_COUNT(p_object->p_info->ch_onoff)) {
        return (-ERROR_CODE_INVALID_PARAM);
    }
    return p_object->p_info->ch_onoff[ch_idx];
}

// @brief 启动通道
static int32_t drv_pwm_start(htd_pwm_handle_t* p_handle, uint32_t ch_bit)
{
    stm32_pwm_object_t* p_object = (stm32_pwm_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL || p_object->p_info->who != p_handle) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    TIM_TypeDef* instance = p_object->p_config->instance;
    stm32_pwm_info_t* p_info = p_object->p_info;

    for (uint32_t i=0; i<ARRAY_COUNT(p_handle->pin_num); ++i) {
        if (p_handle->pin_num[i] == PIN_NUM_INVALID || 0 == __GET_BIT(ch_bit, i)) {
            continue;
        }
        p_info->ch_onoff[i] = true;
        // HL 用 PWM1(先高后低)，LH 用 PWM2(先低后高)
        stm32_pwm_ch_mode_set(instance, (uint8_t)i, (p_handle->mode == HTD_PWM_MODE_HL) ? 0 : 1);
        if (p_info->p_duty_array[i]) {
            stm32_pwm_ch_duty_set(instance, (uint8_t)i, 0);
            p_info->p_duty_array[i]->duty_array_offset = 0;
            p_info->p_duty_array[i]->loop_offset = 0;
            instance->DIER |= TIM_DIER_UIE;
        } else {
            stm32_pwm_ch_duty_set(instance, (uint8_t)i, p_info->duty[i]);
        }
        stm32_pwm_ch_enable(instance, (uint8_t)i);
    }
    instance->CR1 |= TIM_CR1_CEN;
    return ERROR_CODE_SUCCESS;
}

// @brief 停止通道
static int32_t drv_pwm_stop(htd_pwm_handle_t* p_handle, uint32_t ch_bit)
{
    stm32_pwm_object_t* p_object = (stm32_pwm_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL || p_object->p_info->who != p_handle) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    TIM_TypeDef* instance = p_object->p_config->instance;
    stm32_pwm_info_t* p_info = p_object->p_info;

    for (uint32_t i=0; i<ARRAY_COUNT(p_handle->pin_num); ++i) {
        if (p_handle->pin_num[i] == PIN_NUM_INVALID || 0 == __GET_BIT(ch_bit, i)) {
            continue;
        }
        p_info->ch_onoff[i] = false;
        stm32_pwm_ch_disable(instance, (uint8_t)i);
        if (p_info->p_duty_array[i]) {
            p_info->p_duty_array[i]->duty_array_offset = 0;
            p_info->p_duty_array[i]->loop_offset = 0;
        }
    }

    // 所有通道都停了才关计数器
    bool any = false;
    for (uint32_t i=0; i<ARRAY_COUNT(p_info->ch_onoff); ++i) {
        if (p_info->ch_onoff[i]) {
            any = true;
            break;
        }
    }
    if (!any) {
        instance->CR1 &= ~TIM_CR1_CEN;
        instance->DIER &= ~TIM_DIER_UIE;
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
    if (cmd == HTD_PWM_CMD_DUTY_SET) {
        return drv_pwm_duty_set(p_handle, (htd_pwm_duty_param_t*)p_param);
    }
    if (cmd == HTD_PWM_CMD_DUTY_ARRAY_SET) {
        return drv_pwm_duty_array_set(p_handle, (htd_pwm_duty_array_param_t*)p_param);
    }
    if (cmd == HTD_PWM_CMD_PERIOD_SET) {
        return drv_pwm_period_set(p_handle, UINT16_VAL(p_param));
    }
    if (cmd == HTD_PWM_CMD_ACTIVE_CHECK) {
        return drv_pwm_is_active(p_handle, UINT8_VAL(p_param));
    }
    return (-ERROR_CODE_INVALID_PARAM);
}

// @brief 更新中断入口，由 htd_drv_timer_irq.c 调用
void stm32_pwm_irq_entry(uint32_t idx)
{
    if (idx >= PWM_OBJECT_COUNT) {
        return ;
    }
    stm32_pwm_object_t* p_object = &m_pwm_objects[idx];
    if (p_object->p_info == NULL) {
        return ;
    }
    TIM_TypeDef* instance = p_object->p_config->instance;
    if ((instance->SR & TIM_SR_UIF) == 0) {
        return ;
    }
    instance->SR = ~TIM_SR_UIF;

    bool any = false;
    for (uint32_t i=0; i<ARRAY_COUNT(p_object->p_info->p_duty_array); ++i) {
        if (p_object->p_info->p_duty_array[i] == NULL || p_object->p_info->ch_onoff[i] == false) {
            continue;
        }
        stm32_pwm_duty_array_next(p_object, (uint8_t)i);
        if (p_object->p_info->ch_onoff[i]) {
            any = true;
        }
    }
    if (!any) {
        instance->DIER &= ~TIM_DIER_UIE;
    }
}

//////////////////////////////////////////////////////////////////////
#if defined(BSP_USING_TIM1_MODE_PWM) && defined(TIM1)
    static const stm32_pwm_config_t m_pwm1_config = {TIM1, 4, TIM1_CC_IRQn, STM32_TIM1_UP_IRQN};
    HTD_DEV_REGISTER(pwm1, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[0]);
#endif
#if defined(BSP_USING_TIM2_MODE_PWM) && defined(TIM2)
    static const stm32_pwm_config_t m_pwm2_config = {TIM2, 4, TIM2_IRQn, TIM2_IRQn};
    HTD_DEV_REGISTER(pwm2, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[1]);
#endif
#if defined(BSP_USING_TIM3_MODE_PWM) && defined(TIM3)
    static const stm32_pwm_config_t m_pwm3_config = {TIM3, 4, TIM3_IRQn, TIM3_IRQn};
    HTD_DEV_REGISTER(pwm3, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[2]);
#endif
#if defined(BSP_USING_TIM4_MODE_PWM) && defined(TIM4)
    static const stm32_pwm_config_t m_pwm4_config = {TIM4, 4, TIM4_IRQn, TIM4_IRQn};
    HTD_DEV_REGISTER(pwm4, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[3]);
#endif
#if defined(BSP_USING_TIM5_MODE_PWM) && defined(TIM5)
    static const stm32_pwm_config_t m_pwm5_config = {TIM5, 4, TIM5_IRQn, TIM5_IRQn};
    HTD_DEV_REGISTER(pwm5, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[4]);
#endif
#if defined(BSP_USING_TIM8_MODE_PWM) && defined(TIM8)
    static const stm32_pwm_config_t m_pwm8_config = {TIM8, 4, TIM8_CC_IRQn, STM32_TIM8_UP_IRQN};
    HTD_DEV_REGISTER(pwm8, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[7]);
#endif
#if defined(BSP_USING_TIM9_MODE_PWM) && defined(TIM9)
    static const stm32_pwm_config_t m_pwm9_config = {TIM9, 2, STM32_TIM9_IRQN, STM32_TIM9_IRQN};
    HTD_DEV_REGISTER(pwm9, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[8]);
#endif
#if defined(BSP_USING_TIM10_MODE_PWM) && defined(TIM10)
    static const stm32_pwm_config_t m_pwm10_config = {TIM10, 1, STM32_TIM10_IRQN, STM32_TIM10_IRQN};
    HTD_DEV_REGISTER(pwm10, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[9]);
#endif
#if defined(BSP_USING_TIM11_MODE_PWM) && defined(TIM11)
    static const stm32_pwm_config_t m_pwm11_config = {TIM11, 1, STM32_TIM11_IRQN, STM32_TIM11_IRQN};
    HTD_DEV_REGISTER(pwm11, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[10]);
#endif
#if defined(BSP_USING_TIM12_MODE_PWM) && defined(TIM12)
    static const stm32_pwm_config_t m_pwm12_config = {TIM12, 2, STM32_TIM12_IRQN, STM32_TIM12_IRQN};
    HTD_DEV_REGISTER(pwm12, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[11]);
#endif
#if defined(BSP_USING_TIM13_MODE_PWM) && defined(TIM13)
    static const stm32_pwm_config_t m_pwm13_config = {TIM13, 1, STM32_TIM13_IRQN, STM32_TIM13_IRQN};
    HTD_DEV_REGISTER(pwm13, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[12]);
#endif
#if defined(BSP_USING_TIM14_MODE_PWM) && defined(TIM14)
    static const stm32_pwm_config_t m_pwm14_config = {TIM14, 1, STM32_TIM14_IRQN, STM32_TIM14_IRQN};
    HTD_DEV_REGISTER(pwm14, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[13]);
#endif

// @brief 初始化：把每个实例的配置挂到对象上
static int32_t drv_tim_pwm_init(void)
{
    htd_memset(m_pwm_objects, 0, sizeof(m_pwm_objects));
    for (uint32_t i=0; i<PWM_OBJECT_COUNT; ++i) {
        m_pwm_objects[i].idx = (uint8_t)i;
        m_pwm_objects[i].p_config = NULL;
    }
#if defined(BSP_USING_TIM1_MODE_PWM) && defined(TIM1)
    m_pwm_objects[0].p_config = &m_pwm1_config;
#endif
#if defined(BSP_USING_TIM2_MODE_PWM) && defined(TIM2)
    m_pwm_objects[1].p_config = &m_pwm2_config;
#endif
#if defined(BSP_USING_TIM3_MODE_PWM) && defined(TIM3)
    m_pwm_objects[2].p_config = &m_pwm3_config;
#endif
#if defined(BSP_USING_TIM4_MODE_PWM) && defined(TIM4)
    m_pwm_objects[3].p_config = &m_pwm4_config;
#endif
#if defined(BSP_USING_TIM5_MODE_PWM) && defined(TIM5)
    m_pwm_objects[4].p_config = &m_pwm5_config;
#endif
#if defined(BSP_USING_TIM8_MODE_PWM) && defined(TIM8)
    m_pwm_objects[7].p_config = &m_pwm8_config;
#endif
#if defined(BSP_USING_TIM9_MODE_PWM) && defined(TIM9)
    m_pwm_objects[8].p_config = &m_pwm9_config;
#endif
#if defined(BSP_USING_TIM10_MODE_PWM) && defined(TIM10)
    m_pwm_objects[9].p_config = &m_pwm10_config;
#endif
#if defined(BSP_USING_TIM11_MODE_PWM) && defined(TIM11)
    m_pwm_objects[10].p_config = &m_pwm11_config;
#endif
#if defined(BSP_USING_TIM12_MODE_PWM) && defined(TIM12)
    m_pwm_objects[11].p_config = &m_pwm12_config;
#endif
#if defined(BSP_USING_TIM13_MODE_PWM) && defined(TIM13)
    m_pwm_objects[12].p_config = &m_pwm13_config;
#endif
#if defined(BSP_USING_TIM14_MODE_PWM) && defined(TIM14)
    m_pwm_objects[13].p_config = &m_pwm14_config;
#endif
    return ERROR_CODE_SUCCESS;
}
DEVICE_INIT_FUNC_REGISTER(drv_tim_pwm_init);

#endif /* BSP_USING_TIMx_MODE_PWM */
