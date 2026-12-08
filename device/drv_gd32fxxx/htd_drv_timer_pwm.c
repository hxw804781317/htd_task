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
// 实例索引固定等于 TIMER 编号，与 timer / 中断桥保持一致
#define PWM_OBJECT_COUNT                GD32_TIM_COUNT

// PWM 配置
typedef struct {
    uint32_t  instance;         // TIMER0..TIMER13
    uint8_t   ch_num;           // 该实例可用的比较通道数，0 表示没有输出通道
    IRQn_Type cc_irq;           // 比较中断 / 通用向量
    IRQn_Type up_irq;           // 更新中断向量，与 cc_irq 相同时表示共用一个向量
} gd32_pwm_config_t;

// 占空比数组信息
typedef struct {
    uint8_t  duty_bytes;                        // 数组元素位长，1、2、4
    uint8_t* p_duty_array;
    uint16_t duty_array_size;
    uint16_t duty_array_offset;
    uint32_t loop_count;                        // 0xffffffff 代表执行无数遍
    uint32_t loop_offset;
} gd32_pwm_duty_array_t;

// PWM 信息
typedef struct {
    htd_pwm_handle_t* who;
    uint16_t duty[4];
    gd32_pwm_duty_array_t* p_duty_array[4];
    bool ch_onoff[4];
} gd32_pwm_info_t;

// PWM
typedef struct {
    const gd32_pwm_config_t* p_config;
    gd32_pwm_info_t* p_info;
    uint8_t idx;                // 固定实例索引
} gd32_pwm_object_t;
static gd32_pwm_object_t m_pwm_objects[PWM_OBJECT_COUNT];


//////////////////////////////////////////////////////////////////////
// @brief 通道的输出比较配置：PWM 模式 + 预装载
// @param oc_mode 0: PWM1(先高后低) 1: PWM2(先低后高)
static void gd32_pwm_ch_mode_set(uint32_t timerx, uint8_t ch_idx, uint32_t oc_mode)
{
    uint32_t mode = (oc_mode == 0) ? 6u : 7u;      // 110: PWM1, 111: PWM2
    if (ch_idx == 0 || ch_idx == 1) {
        uint32_t chctl0 = TIMER_CHCTL0(timerx);
        if (ch_idx == 0) {
            chctl0 &= ~(TIMER_CHCTL0_CH0COMCTL);
            chctl0 |= (mode << 4);
            chctl0 |= TIMER_CHCTL0_CH0COMSEN;       // 预装载使能
        } else {
            chctl0 &= ~(TIMER_CHCTL0_CH1COMCTL);
            chctl0 |= (mode << 12);
            chctl0 |= TIMER_CHCTL0_CH1COMSEN;
        }
        TIMER_CHCTL0(timerx) = chctl0;
    } else if (ch_idx == 2 || ch_idx == 3) {
        uint32_t chctl1 = TIMER_CHCTL1(timerx);
        if (ch_idx == 2) {
            chctl1 &= ~(TIMER_CHCTL1_CH2COMCTL);
            chctl1 |= (mode << 4);
            chctl1 |= TIMER_CHCTL1_CH2COMSEN;
        } else {
            chctl1 &= ~(TIMER_CHCTL1_CH3COMCTL);
            chctl1 |= (mode << 12);
            chctl1 |= TIMER_CHCTL1_CH3COMSEN;
        }
        TIMER_CHCTL1(timerx) = chctl1;
    }
}

// @brief 使能比较通道输出
static void gd32_pwm_ch_enable(uint32_t timerx, uint8_t ch_idx)
{
    TIMER_CHCTL2(timerx) |= GD32_TIM_CH_EN(ch_idx);
}

// @brief 禁用比较通道输出
static void gd32_pwm_ch_disable(uint32_t timerx, uint8_t ch_idx)
{
    TIMER_CHCTL2(timerx) &= ~GD32_TIM_CH_EN(ch_idx);
}

// @brief 设置比较值
static void gd32_pwm_ch_duty_set(uint32_t timerx, uint8_t ch_idx, uint16_t duty)
{
    GD32_TIM_CCR(timerx, ch_idx) = duty;
}

// @brief 取出 AF 号（F10x/F30x 无 AF 号，由引脚复用层忽略）
static uint8_t gd32_pwm_af_get(uint32_t idx)
{
#if defined(GPIO_OMODE)
    // F4xx：TIMER0/1 用 AF1，TIMER2/3/4 用 AF2，TIMER7..13 用 AF3
    static const uint8_t af_table[PWM_OBJECT_COUNT] = {
        1, 1, 2, 2, 2, 0, 0, 3, 3, 3, 3, 9, 9, 9,
    };
    return (idx < PWM_OBJECT_COUNT) ? af_table[idx] : 0;
#else
    (void)idx;
    return 0;
#endif
}

// 自适配引脚表：只有 F4xx 提供，其他系列必须显式给引脚
#if defined(GPIO_OMODE)
#define GD32_PWM_PIN_AUTO               1
static const pin_num_t m_pwm_pin_table[PWM_OBJECT_COUNT][4] = {
    {PIN_NUM_GET(A,8),  PIN_NUM_GET(A,9),  PIN_NUM_GET(A,10), PIN_NUM_GET(A,11)},   // TIMER0
    {PIN_NUM_GET(A,0),  PIN_NUM_GET(A,1),  PIN_NUM_GET(A,2),  PIN_NUM_GET(A,3)},    // TIMER1
    {PIN_NUM_GET(A,6),  PIN_NUM_GET(A,7),  PIN_NUM_GET(B,0),  PIN_NUM_GET(B,1)},    // TIMER2
    {PIN_NUM_GET(B,6),  PIN_NUM_GET(B,7),  PIN_NUM_GET(B,8),  PIN_NUM_GET(B,9)},    // TIMER3
    {PIN_NUM_GET(A,0),  PIN_NUM_GET(A,1),  PIN_NUM_GET(A,2),  PIN_NUM_GET(A,3)},    // TIMER4
    {PIN_NUM_INVALID,   PIN_NUM_INVALID,   PIN_NUM_INVALID,   PIN_NUM_INVALID},     // TIMER5
    {PIN_NUM_INVALID,   PIN_NUM_INVALID,   PIN_NUM_INVALID,   PIN_NUM_INVALID},     // TIMER6
    {PIN_NUM_GET(C,6),  PIN_NUM_GET(C,7),  PIN_NUM_GET(C,8),  PIN_NUM_GET(C,9)},    // TIMER7
    {PIN_NUM_GET(A,2),  PIN_NUM_GET(A,3),  PIN_NUM_INVALID,   PIN_NUM_INVALID},     // TIMER8
    {PIN_NUM_GET(B,8),  PIN_NUM_INVALID,   PIN_NUM_INVALID,   PIN_NUM_INVALID},     // TIMER9
    {PIN_NUM_GET(B,9),  PIN_NUM_INVALID,   PIN_NUM_INVALID,   PIN_NUM_INVALID},     // TIMER10
    {PIN_NUM_GET(B,14), PIN_NUM_GET(B,15), PIN_NUM_INVALID,   PIN_NUM_INVALID},     // TIMER11
    {PIN_NUM_GET(A,6),  PIN_NUM_INVALID,   PIN_NUM_INVALID,   PIN_NUM_INVALID},     // TIMER12
    {PIN_NUM_GET(A,7),  PIN_NUM_INVALID,   PIN_NUM_INVALID,   PIN_NUM_INVALID},     // TIMER13
};
#endif

// @brief 推进一次占空比数组
static void gd32_pwm_duty_array_next(gd32_pwm_object_t* p_object, uint8_t ch_idx)
{
    gd32_pwm_duty_array_t* p_array = p_object->p_info->p_duty_array[ch_idx];
    uint16_t duty;

    if (p_array->duty_bytes == 1) {
        duty = p_array->p_duty_array[p_array->duty_array_offset];
    } else if (p_array->duty_bytes == 2) {
        duty = *(uint16_t*)&p_array->p_duty_array[p_array->duty_array_offset * 2];
    } else {
        duty = (uint16_t)(*(uint32_t*)&p_array->p_duty_array[p_array->duty_array_offset * 4]);
    }
    gd32_pwm_ch_duty_set(p_object->p_config->instance, ch_idx, duty);

    p_array->duty_array_offset++;
    if (p_array->duty_array_offset >= p_array->duty_array_size) {
        p_array->duty_array_offset = 0;
        if (p_array->loop_count != 0xffffffff) {
            p_array->loop_offset++;
            if (p_array->loop_offset >= p_array->loop_count) {
                // 播放结束：关通道，由中断入口统一关中断
                gd32_pwm_ch_disable(p_object->p_config->instance, ch_idx);
                p_object->p_info->ch_onoff[ch_idx] = false;
            }
        }
    }
}

// @brief 释放某个通道的占空比数组
static void gd32_pwm_duty_array_free(gd32_pwm_object_t* p_object, uint8_t ch_idx)
{
    gd32_pwm_duty_array_t* p_array = p_object->p_info->p_duty_array[ch_idx];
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
    gd32_pwm_object_t* p_object = (gd32_pwm_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_config == NULL) {
        print_error("pwm instance not opened.");
        return (-ERROR_CODE_INVALID_STATE);
    }
    if (p_object->p_info) {
        print_error("pwm has opened.");
        return (-ERROR_CODE_BUSY);
    }

    const gd32_pwm_config_t* p_config = p_object->p_config;
    if (p_config->ch_num == 0) {
        print_error("pwm instance has no channel.");
        return (-ERROR_CODE_NOT_SUPPORTED);
    }
    uint32_t idx = p_object->idx;

    uint32_t i;
    bool flag = true;

    if (p_user_config->pin_auto != PIN_NUM_INVALID) {
#ifdef GD32_PWM_PIN_AUTO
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
            drv_pin_af_pwm(p_handle->pin_num[i], gd32_pwm_af_get(idx),
                           (p_handle->mode == HTD_PWM_MODE_HL) ? 0 : 1);
        }
    }

    p_object->p_info = (gd32_pwm_info_t*)htd_drv_malloc(sizeof(gd32_pwm_info_t));
    ASSERT(p_object->p_info);
    htd_memset(p_object->p_info, 0, sizeof(gd32_pwm_info_t));

    // 使能时钟
    gd32_timer_clock_enable(p_config->instance, true);

    uint32_t timerx = p_config->instance;
    TIMER_CTL0(timerx) = 0;
    TIMER_CHCTL2(timerx) = 0;
    TIMER_CHCTL0(timerx) = 0;
    TIMER_CHCTL1(timerx) = 0;
    TIMER_DMAINTEN(timerx) = 0;
    TIMER_PSC(timerx) = p_handle->prescaler;
    TIMER_CAR(timerx) = 0xffff;
    TIMER_CNT(timerx) = 0;
    TIMER_SWEVG(timerx) = TIMER_SWEVG_UPG;      // 立刻装载 PSC
    TIMER_INTF(timerx) = 0;
    // 向上计数 + 自动重载预装载（周期/占空比在更新事件后生效）
    TIMER_CTL0(timerx) = TIMER_CTL0_ARSE;
    // 高级定时器需要打开主输出
    if ((idx == 0) || (idx == 7)) {
        TIMER_CCHP(timerx) |= TIMER_CCHP_POEN;
    }

    // 使能中断向量
    nvic_irq_enable(p_config->cc_irq, 0, 0);
    if (p_config->up_irq != p_config->cc_irq) {
        nvic_irq_enable(p_config->up_irq, 0, 0);
    }

    p_object->p_info->who = p_handle;
    p_handle->freq_hz = gd32_timer_clock_get(timerx);
    p_handle->period = 0xffff;
    print_debug("pwm open success.");
    return ERROR_CODE_SUCCESS;
}

// @brief 关闭 PWM
static int32_t drv_pwm_close(htd_pwm_handle_t* p_handle)
{
    gd32_pwm_object_t* p_object = (gd32_pwm_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL || p_object->p_info->who != p_handle) {
        print_error("pwm close failed.");
        return (-ERROR_CODE_INVALID_STATE);
    }

    const gd32_pwm_config_t* p_config = p_object->p_config;
    uint32_t timerx = p_config->instance;

    for (uint32_t i=0; i<ARRAY_COUNT(p_handle->pin_num); ++i) {
        gd32_pwm_ch_disable(timerx, (uint8_t)i);
        gd32_pwm_duty_array_free(p_object, (uint8_t)i);
    }

    TIMER_CTL0(timerx) &= ~TIMER_CTL0_CEN;
    TIMER_DMAINTEN(timerx) = 0;
    TIMER_CHCTL2(timerx) = 0;
    TIMER_INTF(timerx) = 0;
    if ((p_object->idx == 0) || (p_object->idx == 7)) {
        TIMER_CCHP(timerx) &= ~TIMER_CCHP_POEN;
    }

    nvic_irq_disable(p_config->cc_irq);
    if (p_config->up_irq != p_config->cc_irq) {
        nvic_irq_disable(p_config->up_irq);
    }
    gd32_timer_clock_enable(timerx, false);

    htd_drv_free(p_object->p_info);
    p_object->p_info = NULL;
    return ERROR_CODE_SUCCESS;
}

// @brief 设置周期
static int32_t drv_pwm_period_set(htd_pwm_handle_t* p_handle, uint16_t period)
{
    gd32_pwm_object_t* p_object = (gd32_pwm_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL || p_object->p_info->who != p_handle) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    print_debug("set period: %u", period);
    p_handle->period = period;
    TIMER_CAR(p_object->p_config->instance) = period;
    return ERROR_CODE_SUCCESS;
}

// @brief 设置占空比，通道可以在运行中修改
static int32_t drv_pwm_duty_set(htd_pwm_handle_t* p_handle, htd_pwm_duty_param_t* p_param)
{
    gd32_pwm_object_t* p_object = (gd32_pwm_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL || p_object->p_info->who != p_handle) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    if (p_param->ch_idx >= ARRAY_COUNT(p_handle->pin_num)) {
        return (-ERROR_CODE_INVALID_PARAM);
    }
    print_debug("set duty: %d->%u, period=%u", p_param->ch_idx, p_param->duty, p_handle->period);
    ASSERT(p_param->duty <= p_handle->period);

    // 换成单点占空比前，先释放该通道的数组
    gd32_pwm_duty_array_free(p_object, p_param->ch_idx);

    p_object->p_info->duty[p_param->ch_idx] = p_param->duty;
    gd32_pwm_ch_duty_set(p_object->p_config->instance, p_param->ch_idx, p_param->duty);

    // 没有连续 PWM，关更新中断
    for (uint32_t i=0; i<ARRAY_COUNT(p_object->p_info->p_duty_array); ++i) {
        if (p_object->p_info->p_duty_array[i]) {
            return ERROR_CODE_SUCCESS;
        }
    }
    TIMER_DMAINTEN(p_object->p_config->instance) &= ~TIMER_DMAINTEN_UPIE;
    return ERROR_CODE_SUCCESS;
}

// @brief 设置占空比数组，配置时该通道必须停止
static int32_t drv_pwm_duty_array_set(htd_pwm_handle_t* p_handle, htd_pwm_duty_array_param_t* p_param)
{
    gd32_pwm_object_t* p_object = (gd32_pwm_object_t*)p_handle->p_dev->p_object;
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

    gd32_pwm_duty_array_free(p_object, p_param->ch_idx);

    uint32_t bytes = (uint32_t)p_param->duty_array_size * p_param->duty_bytes;
    gd32_pwm_duty_array_t* p_array = (gd32_pwm_duty_array_t*)htd_drv_malloc(sizeof(gd32_pwm_duty_array_t));
    ASSERT(p_array);
    htd_memset(p_array, 0, sizeof(gd32_pwm_duty_array_t));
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
    gd32_pwm_object_t* p_object = (gd32_pwm_object_t*)p_handle->p_dev->p_object;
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
    gd32_pwm_object_t* p_object = (gd32_pwm_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL || p_object->p_info->who != p_handle) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    uint32_t timerx = p_object->p_config->instance;
    gd32_pwm_info_t* p_info = p_object->p_info;

    for (uint32_t i=0; i<ARRAY_COUNT(p_handle->pin_num); ++i) {
        if (p_handle->pin_num[i] == PIN_NUM_INVALID || 0 == __GET_BIT(ch_bit, i)) {
            continue;
        }
        p_info->ch_onoff[i] = true;
        // HL 用 PWM1(先高后低)，LH 用 PWM2(先低后高)
        gd32_pwm_ch_mode_set(timerx, (uint8_t)i, (p_handle->mode == HTD_PWM_MODE_HL) ? 0 : 1);
        if (p_info->p_duty_array[i]) {
            gd32_pwm_ch_duty_set(timerx, (uint8_t)i, 0);
            p_info->p_duty_array[i]->duty_array_offset = 0;
            p_info->p_duty_array[i]->loop_offset = 0;
            TIMER_DMAINTEN(timerx) |= TIMER_DMAINTEN_UPIE;
        } else {
            gd32_pwm_ch_duty_set(timerx, (uint8_t)i, p_info->duty[i]);
        }
        gd32_pwm_ch_enable(timerx, (uint8_t)i);
    }
    TIMER_CTL0(timerx) |= TIMER_CTL0_CEN;
    return ERROR_CODE_SUCCESS;
}

// @brief 停止通道
static int32_t drv_pwm_stop(htd_pwm_handle_t* p_handle, uint32_t ch_bit)
{
    gd32_pwm_object_t* p_object = (gd32_pwm_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL || p_object->p_info->who != p_handle) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    uint32_t timerx = p_object->p_config->instance;
    gd32_pwm_info_t* p_info = p_object->p_info;

    for (uint32_t i=0; i<ARRAY_COUNT(p_handle->pin_num); ++i) {
        if (p_handle->pin_num[i] == PIN_NUM_INVALID || 0 == __GET_BIT(ch_bit, i)) {
            continue;
        }
        p_info->ch_onoff[i] = false;
        gd32_pwm_ch_disable(timerx, (uint8_t)i);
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
        TIMER_CTL0(timerx) &= ~TIMER_CTL0_CEN;
        TIMER_DMAINTEN(timerx) &= ~TIMER_DMAINTEN_UPIE;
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
void gd32_pwm_irq_entry(uint32_t idx)
{
    if (idx >= PWM_OBJECT_COUNT) {
        return ;
    }
    gd32_pwm_object_t* p_object = &m_pwm_objects[idx];
    if (p_object->p_info == NULL) {
        return ;
    }
    uint32_t timerx = p_object->p_config->instance;
    if ((TIMER_INTF(timerx) & TIMER_INTF_UPIF) == 0) {
        return ;
    }
    TIMER_INTF(timerx) = ~TIMER_INTF_UPIF;

    bool any = false;
    for (uint32_t i=0; i<ARRAY_COUNT(p_object->p_info->p_duty_array); ++i) {
        if (p_object->p_info->p_duty_array[i] == NULL || p_object->p_info->ch_onoff[i] == false) {
            continue;
        }
        gd32_pwm_duty_array_next(p_object, (uint8_t)i);
        if (p_object->p_info->ch_onoff[i]) {
            any = true;
        }
    }
    if (!any) {
        TIMER_DMAINTEN(timerx) &= ~TIMER_DMAINTEN_UPIE;
    }
}

//////////////////////////////////////////////////////////////////////
#if defined(BSP_USING_TIM1_MODE_PWM) && defined(TIMER0)
    static const gd32_pwm_config_t m_pwm0_config = {TIMER0, 4, GD32_TIM0_CC_IRQN, GD32_TIM0_UP_IRQN};
    HTD_DEV_REGISTER(pwm0, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[0]);
#endif
#if defined(BSP_USING_TIM2_MODE_PWM) && defined(TIMER1)
    static const gd32_pwm_config_t m_pwm1_config = {TIMER1, 4, GD32_TIM1_IRQN, GD32_TIM1_IRQN};
    HTD_DEV_REGISTER(pwm1, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[1]);
#endif
#if defined(BSP_USING_TIM3_MODE_PWM) && defined(TIMER2)
    static const gd32_pwm_config_t m_pwm2_config = {TIMER2, 4, GD32_TIM2_IRQN, GD32_TIM2_IRQN};
    HTD_DEV_REGISTER(pwm2, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[2]);
#endif
#if defined(BSP_USING_TIM4_MODE_PWM) && defined(TIMER3)
    static const gd32_pwm_config_t m_pwm3_config = {TIMER3, 4, GD32_TIM3_IRQN, GD32_TIM3_IRQN};
    HTD_DEV_REGISTER(pwm3, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[3]);
#endif
#if defined(BSP_USING_TIM5_MODE_PWM) && defined(TIMER4)
    static const gd32_pwm_config_t m_pwm4_config = {TIMER4, 4, GD32_TIM4_IRQN, GD32_TIM4_IRQN};
    HTD_DEV_REGISTER(pwm4, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[4]);
#endif
#if defined(BSP_USING_TIM8_MODE_PWM) && defined(TIMER7)
    static const gd32_pwm_config_t m_pwm7_config = {TIMER7, 4, GD32_TIM7_CC_IRQN, GD32_TIM7_UP_IRQN};
    HTD_DEV_REGISTER(pwm7, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[7]);
#endif
#if defined(BSP_USING_TIM9_MODE_PWM) && (GD32_TIM_COUNT > 8)
    static const gd32_pwm_config_t m_pwm8_config = {TIMER8, 2, GD32_TIM8_IRQN, GD32_TIM8_IRQN};
    HTD_DEV_REGISTER(pwm8, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[8]);
#endif
#if defined(BSP_USING_TIM10_MODE_PWM) && (GD32_TIM_COUNT > 9)
    static const gd32_pwm_config_t m_pwm9_config = {TIMER9, 1, GD32_TIM9_IRQN, GD32_TIM9_IRQN};
    HTD_DEV_REGISTER(pwm9, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[9]);
#endif
#if defined(BSP_USING_TIM11_MODE_PWM) && (GD32_TIM_COUNT > 10)
    static const gd32_pwm_config_t m_pwm10_config = {TIMER10, 1, GD32_TIM10_IRQN, GD32_TIM10_IRQN};
    HTD_DEV_REGISTER(pwm10, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[10]);
#endif
#if defined(BSP_USING_TIM12_MODE_PWM) && (GD32_TIM_COUNT > 11)
    static const gd32_pwm_config_t m_pwm11_config = {TIMER11, 2, GD32_TIM11_IRQN, GD32_TIM11_IRQN};
    HTD_DEV_REGISTER(pwm11, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[11]);
#endif
#if defined(BSP_USING_TIM13_MODE_PWM) && (GD32_TIM_COUNT > 12)
    static const gd32_pwm_config_t m_pwm12_config = {TIMER12, 1, GD32_TIM12_IRQN, GD32_TIM12_IRQN};
    HTD_DEV_REGISTER(pwm12, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[12]);
#endif
#if defined(BSP_USING_TIM14_MODE_PWM) && (GD32_TIM_COUNT > 13)
    static const gd32_pwm_config_t m_pwm13_config = {TIMER13, 1, GD32_TIM13_IRQN, GD32_TIM13_IRQN};
    HTD_DEV_REGISTER(pwm13, HTD_PWM_DEV_IDENTIFY, drv_pwm_ctrl_handle, &m_pwm_objects[13]);
#endif

// @brief 初始化：把每个实例的配置挂到对象上
static int32_t drv_tim_pwm_init(void)
{
    htd_memset(m_pwm_objects, 0, sizeof(m_pwm_objects));
    for (uint32_t i=0; i<PWM_OBJECT_COUNT; ++i) {
        m_pwm_objects[i].idx = (uint8_t)i;
        m_pwm_objects[i].p_config = NULL;
    }
#if defined(BSP_USING_TIM1_MODE_PWM) && defined(TIMER0)
    m_pwm_objects[0].p_config = &m_pwm0_config;
#endif
#if defined(BSP_USING_TIM2_MODE_PWM) && defined(TIMER1)
    m_pwm_objects[1].p_config = &m_pwm1_config;
#endif
#if defined(BSP_USING_TIM3_MODE_PWM) && defined(TIMER2)
    m_pwm_objects[2].p_config = &m_pwm2_config;
#endif
#if defined(BSP_USING_TIM4_MODE_PWM) && defined(TIMER3)
    m_pwm_objects[3].p_config = &m_pwm3_config;
#endif
#if defined(BSP_USING_TIM5_MODE_PWM) && defined(TIMER4)
    m_pwm_objects[4].p_config = &m_pwm4_config;
#endif
#if defined(BSP_USING_TIM8_MODE_PWM) && defined(TIMER7)
    m_pwm_objects[7].p_config = &m_pwm7_config;
#endif
#if defined(BSP_USING_TIM9_MODE_PWM) && (GD32_TIM_COUNT > 8)
    m_pwm_objects[8].p_config = &m_pwm8_config;
#endif
#if defined(BSP_USING_TIM10_MODE_PWM) && (GD32_TIM_COUNT > 9)
    m_pwm_objects[9].p_config = &m_pwm9_config;
#endif
#if defined(BSP_USING_TIM11_MODE_PWM) && (GD32_TIM_COUNT > 10)
    m_pwm_objects[10].p_config = &m_pwm10_config;
#endif
#if defined(BSP_USING_TIM12_MODE_PWM) && (GD32_TIM_COUNT > 11)
    m_pwm_objects[11].p_config = &m_pwm11_config;
#endif
#if defined(BSP_USING_TIM13_MODE_PWM) && (GD32_TIM_COUNT > 12)
    m_pwm_objects[12].p_config = &m_pwm12_config;
#endif
#if defined(BSP_USING_TIM14_MODE_PWM) && (GD32_TIM_COUNT > 13)
    m_pwm_objects[13].p_config = &m_pwm13_config;
#endif
    return ERROR_CODE_SUCCESS;
}
DEVICE_INIT_FUNC_REGISTER(drv_tim_pwm_init);

#endif /* BSP_USING_TIMx_MODE_PWM */
