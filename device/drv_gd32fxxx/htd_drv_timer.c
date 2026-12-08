// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.tim"
#include "htd_device.h"
#include "htd_drv_common.h"
#include "htd_drv_gpio.h"
#include "htd_drv_clock.h"
#include "htd_drv_timer.h"

#if defined(BSP_USING_TIM1_MODE_TIM) || defined(BSP_USING_TIM2_MODE_TIM) || defined(BSP_USING_TIM3_MODE_TIM) || \
    defined(BSP_USING_TIM4_MODE_TIM) || defined(BSP_USING_TIM5_MODE_TIM) || defined(BSP_USING_TIM6_MODE_TIM) || \
    defined(BSP_USING_TIM7_MODE_TIM) || defined(BSP_USING_TIM8_MODE_TIM) || defined(BSP_USING_TIM9_MODE_TIM) || \
    defined(BSP_USING_TIM10_MODE_TIM)|| defined(BSP_USING_TIM11_MODE_TIM)|| defined(BSP_USING_TIM12_MODE_TIM)|| \
    defined(BSP_USING_TIM13_MODE_TIM)|| defined(BSP_USING_TIM14_MODE_TIM)
//////////////////////////////////////////////////////////////////////
// 实例索引固定等于 TIMER 编号（GD32 由 TIMER0 起编号），中断向量表可以直接换算
#define TIM_OBJECT_COUNT                GD32_TIM_COUNT
#define TIM_COMPARE_MAX_VAL             (65535 - 100)
#define TIM_CH_BIT(n)                   (1u << (n))
#define TIM_CH_4                        (TIM_CH_BIT(0)|TIM_CH_BIT(1)|TIM_CH_BIT(2)|TIM_CH_BIT(3))
#define TIM_CH_2                        (TIM_CH_BIT(0)|TIM_CH_BIT(1))
#define TIM_CH_1                        (TIM_CH_BIT(0))

typedef struct {
    uint32_t  instance;         // TIMER0..TIMER13
    uint8_t   channel;          // 该实例可用的逻辑通道位图
    IRQn_Type irq_type;         // CC / UP 中断号
} gd32_timer_config_t;

typedef struct {
    uint32_t ch_use;
    htd_timer_handle_t *who[4];
} gd32_timer_info_t;

typedef struct {
    const gd32_timer_config_t *p_config;
    gd32_timer_info_t* p_info;
} gd32_timer_object_t;
static gd32_timer_object_t m_timer_objects[TIM_OBJECT_COUNT];


//////////////////////////////////////////////////////////////////////
// 底层操作：只用 GD32 各系列一致的 TIMER 寄存器
static inline void gd32_tim_counter_enable(uint32_t timerx, bool is_enable)
{
    if (is_enable) {
        TIMER_CTL0(timerx) |= TIMER_CTL0_CEN;
    } else {
        TIMER_CTL0(timerx) &= ~TIMER_CTL0_CEN;
    }
}

static inline uint16_t gd32_tim_counter_get(uint32_t timerx)
{
    return (uint16_t)TIMER_CNT(timerx);
}

static inline uint16_t gd32_tim_arr_get(uint32_t timerx)
{
    return (uint16_t)TIMER_CAR(timerx);
}

static inline void gd32_tim_intf_clear(uint32_t timerx, uint32_t mask)
{
    TIMER_INTF(timerx) = ~mask;
}

// @brief 基础时基配置：向上计数、1us 分辨率
static void gd32_tim_base_config(uint32_t timerx, uint32_t prescaler, uint32_t autoreload, bool has_channel)
{
    TIMER_CTL0(timerx) = 0;                     // 向上计数、时钟不分频
    TIMER_PSC(timerx) = prescaler;
    TIMER_CAR(timerx) = autoreload;
    TIMER_CNT(timerx) = 0;
    if (has_channel) {
        // 比较输出全部冻结，本驱动只用比较事件，不驱动引脚
        TIMER_CHCTL0(timerx) &= ~(TIMER_CHCTL0_CH0COMCTL | TIMER_CHCTL0_CH1COMCTL);
        TIMER_CHCTL1(timerx) &= ~(TIMER_CHCTL1_CH2COMCTL | TIMER_CHCTL1_CH3COMCTL);
        TIMER_CHCTL2(timerx) = 0;
    }
    TIMER_SWEVG(timerx) = TIMER_SWEVG_UPG;      // 立刻装载 PSC
    TIMER_INTF(timerx) = 0;
}

// @brief 关闭某个比较通道（中断 + 输出 + 标志）
static void gd32_tim_cc_stop(uint32_t timerx, uint32_t ch_idx)
{
    if (ch_idx >= 4) {
        return;
    }
    TIMER_DMAINTEN(timerx) &= ~GD32_TIM_CH_IE(ch_idx);
    TIMER_CHCTL2(timerx) &= ~GD32_TIM_CH_EN(ch_idx);
    gd32_tim_intf_clear(timerx, GD32_TIM_CH_IF(ch_idx));
}

// @brief 比较值写入
static void gd32_tim_cc_compare_set(uint32_t timerx, uint32_t ch_idx, uint16_t compare_val)
{
    if (ch_idx >= 4) {
        return;
    }
    gd32_tim_intf_clear(timerx, GD32_TIM_CH_IF(ch_idx));
    GD32_TIM_CCR(timerx, ch_idx) = compare_val;
}

// @brief 比较中断开关
static void gd32_tim_cc_it_enable(uint32_t timerx, uint32_t ch_idx, bool is_enable)
{
    if (ch_idx >= 4) {
        return;
    }
    if (is_enable) {
        TIMER_DMAINTEN(timerx) |= GD32_TIM_CH_IE(ch_idx);
    } else {
        TIMER_DMAINTEN(timerx) &= ~GD32_TIM_CH_IE(ch_idx);
    }
}

// @brief 取某个实例的静态配置，未使能返回 NULL
static const gd32_timer_config_t* gd32_timer_config_get(uint32_t idx)
{
    switch (idx) {
    #if defined(BSP_USING_TIM1_MODE_TIM) && defined(TIMER0)
        case 0: { static const gd32_timer_config_t c = {TIMER0, TIM_CH_4, GD32_TIM0_CC_IRQN}; return &c; }
    #endif
    #if defined(BSP_USING_TIM2_MODE_TIM) && defined(TIMER1)
        case 1: { static const gd32_timer_config_t c = {TIMER1, TIM_CH_4, GD32_TIM1_IRQN}; return &c; }
    #endif
    #if defined(BSP_USING_TIM3_MODE_TIM) && defined(TIMER2)
        case 2: { static const gd32_timer_config_t c = {TIMER2, TIM_CH_4, GD32_TIM2_IRQN}; return &c; }
    #endif
    #if defined(BSP_USING_TIM4_MODE_TIM) && defined(TIMER3)
        case 3: { static const gd32_timer_config_t c = {TIMER3, TIM_CH_4, GD32_TIM3_IRQN}; return &c; }
    #endif
    #if defined(BSP_USING_TIM5_MODE_TIM) && defined(TIMER4)
        case 4: { static const gd32_timer_config_t c = {TIMER4, TIM_CH_4, GD32_TIM4_IRQN}; return &c; }
    #endif
    #if defined(BSP_USING_TIM6_MODE_TIM) && defined(TIMER5)
        case 5: { static const gd32_timer_config_t c = {TIMER5, 0, GD32_TIM5_IRQN}; return &c; }
    #endif
    #if defined(BSP_USING_TIM7_MODE_TIM) && defined(TIMER6)
        case 6: { static const gd32_timer_config_t c = {TIMER6, 0, GD32_TIM6_IRQN}; return &c; }
    #endif
    #if defined(BSP_USING_TIM8_MODE_TIM) && defined(TIMER7)
        case 7: { static const gd32_timer_config_t c = {TIMER7, TIM_CH_4, GD32_TIM7_CC_IRQN}; return &c; }
    #endif
    #if defined(BSP_USING_TIM9_MODE_TIM) && (GD32_TIM_COUNT > 8)
        case 8: { static const gd32_timer_config_t c = {TIMER8, TIM_CH_2, GD32_TIM8_IRQN}; return &c; }
    #endif
    #if defined(BSP_USING_TIM10_MODE_TIM) && (GD32_TIM_COUNT > 9)
        case 9: { static const gd32_timer_config_t c = {TIMER9, TIM_CH_1, GD32_TIM9_IRQN}; return &c; }
    #endif
    #if defined(BSP_USING_TIM11_MODE_TIM) && (GD32_TIM_COUNT > 10)
        case 10: { static const gd32_timer_config_t c = {TIMER10, TIM_CH_1, GD32_TIM10_IRQN}; return &c; }
    #endif
    #if defined(BSP_USING_TIM12_MODE_TIM) && (GD32_TIM_COUNT > 11)
        case 11: { static const gd32_timer_config_t c = {TIMER11, TIM_CH_2, GD32_TIM11_IRQN}; return &c; }
    #endif
    #if defined(BSP_USING_TIM13_MODE_TIM) && (GD32_TIM_COUNT > 12)
        case 12: { static const gd32_timer_config_t c = {TIMER12, TIM_CH_1, GD32_TIM12_IRQN}; return &c; }
    #endif
    #if defined(BSP_USING_TIM14_MODE_TIM) && (GD32_TIM_COUNT > 13)
        case 13: { static const gd32_timer_config_t c = {TIMER13, TIM_CH_1, GD32_TIM13_IRQN}; return &c; }
    #endif
        default: return NULL;
    }
}

// @brief 实例 → 固定索引
int32_t gd32_timer_instance_idx_get(uint32_t timerx)
{
    for (int32_t i=0; i<TIM_OBJECT_COUNT; ++i) {
        if (m_timer_objects[i].p_config && (m_timer_objects[i].p_config->instance == timerx)) {
            return i;
        }
    }
    return -1;
}

// @brief 使能定时器外设时钟
void gd32_timer_clock_enable(uint32_t timerx, bool is_enable)
{
#if defined(TIMER0)
    if (timerx == TIMER0) {
        if (is_enable) { rcu_periph_clock_enable(RCU_TIMER0); } else { rcu_periph_clock_disable(RCU_TIMER0); }
        return;
    }
#endif
#if defined(TIMER1)
    if (timerx == TIMER1) {
        if (is_enable) { rcu_periph_clock_enable(RCU_TIMER1); } else { rcu_periph_clock_disable(RCU_TIMER1); }
        return;
    }
#endif
#if defined(TIMER2)
    if (timerx == TIMER2) {
        if (is_enable) { rcu_periph_clock_enable(RCU_TIMER2); } else { rcu_periph_clock_disable(RCU_TIMER2); }
        return;
    }
#endif
#if defined(TIMER3)
    if (timerx == TIMER3) {
        if (is_enable) { rcu_periph_clock_enable(RCU_TIMER3); } else { rcu_periph_clock_disable(RCU_TIMER3); }
        return;
    }
#endif
#if defined(TIMER4)
    if (timerx == TIMER4) {
        if (is_enable) { rcu_periph_clock_enable(RCU_TIMER4); } else { rcu_periph_clock_disable(RCU_TIMER4); }
        return;
    }
#endif
#if defined(TIMER5)
    if (timerx == TIMER5) {
        if (is_enable) { rcu_periph_clock_enable(RCU_TIMER5); } else { rcu_periph_clock_disable(RCU_TIMER5); }
        return;
    }
#endif
#if defined(TIMER6)
    if (timerx == TIMER6) {
        if (is_enable) { rcu_periph_clock_enable(RCU_TIMER6); } else { rcu_periph_clock_disable(RCU_TIMER6); }
        return;
    }
#endif
#if defined(TIMER7)
    if (timerx == TIMER7) {
        if (is_enable) { rcu_periph_clock_enable(RCU_TIMER7); } else { rcu_periph_clock_disable(RCU_TIMER7); }
        return;
    }
#endif
#if (GD32_TIM_COUNT > 8)
    if (timerx == TIMER8) {
        if (is_enable) { rcu_periph_clock_enable(RCU_TIMER8); } else { rcu_periph_clock_disable(RCU_TIMER8); }
        return;
    }
#endif
#if (GD32_TIM_COUNT > 9)
    if (timerx == TIMER9) {
        if (is_enable) { rcu_periph_clock_enable(RCU_TIMER9); } else { rcu_periph_clock_disable(RCU_TIMER9); }
        return;
    }
#endif
#if (GD32_TIM_COUNT > 10)
    if (timerx == TIMER10) {
        if (is_enable) { rcu_periph_clock_enable(RCU_TIMER10); } else { rcu_periph_clock_disable(RCU_TIMER10); }
        return;
    }
#endif
#if (GD32_TIM_COUNT > 11)
    if (timerx == TIMER11) {
        if (is_enable) { rcu_periph_clock_enable(RCU_TIMER11); } else { rcu_periph_clock_disable(RCU_TIMER11); }
        return;
    }
#endif
#if (GD32_TIM_COUNT > 12)
    if (timerx == TIMER12) {
        if (is_enable) { rcu_periph_clock_enable(RCU_TIMER12); } else { rcu_periph_clock_disable(RCU_TIMER12); }
        return;
    }
#endif
#if (GD32_TIM_COUNT > 13)
    if (timerx == TIMER13) {
        if (is_enable) { rcu_periph_clock_enable(RCU_TIMER13); } else { rcu_periph_clock_disable(RCU_TIMER13); }
        return;
    }
#endif
}

// @brief 获取定时器输入时钟：APB 分频不为 1 时，定时器时钟是 PCLK 的 2 倍
uint32_t gd32_timer_clock_get(uint32_t timerx)
{
    bool is_apb2 = false;
#if defined(TIMER0)
    if (timerx == TIMER0) { is_apb2 = true; }
#endif
#if defined(TIMER7)
    if (timerx == TIMER7) { is_apb2 = true; }
#endif
#if (GD32_TIM_COUNT > 8)
    if (timerx >= TIMER8) { is_apb2 = true; }      // TIMER8..13 都在 APB2
#endif
    uint32_t ahb = rcu_clock_freq_get(CK_AHB);
    uint32_t pclk = is_apb2 ? rcu_clock_freq_get(CK_APB2) : rcu_clock_freq_get(CK_APB1);
    return (pclk == ahb) ? pclk : (pclk * 2);
}

// @brief 1us 对应的预分频值
static uint32_t gd32_timer_1us_prescaler_get(uint32_t timerx)
{
    uint32_t clk = gd32_timer_clock_get(timerx);
    if (clk < 1000000) {
        return 0;
    }
    return (clk / 1000000) - 1;
}

// @brief 找空闲比较通道
static int32_t gd32_timer_idle_channel_get(gd32_timer_object_t* p_object)
{
    const gd32_timer_config_t* p_config = p_object->p_config;
    gd32_timer_info_t* p_info = p_object->p_info;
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
    gd32_timer_object_t* p_object = (gd32_timer_object_t*)p_handle->p_dev->p_object;
    const gd32_timer_config_t* p_config = p_object->p_config;
    if (NULL == p_object->p_info) {
        p_object->p_info = (gd32_timer_info_t*)htd_drv_malloc(sizeof(gd32_timer_info_t));
        ASSERT(p_object->p_info);
        htd_memset(p_object->p_info, 0, sizeof(gd32_timer_info_t));

        gd32_timer_clock_enable(p_config->instance, true);
        gd32_tim_base_config(p_config->instance, gd32_timer_1us_prescaler_get(p_config->instance), 0xffff, true);
        gd32_tim_cc_stop(p_config->instance, 0);
        nvic_irq_enable(p_config->irq_type, 0, 0);
        gd32_tim_counter_enable(p_config->instance, true);
    } else {
        ch_idx = gd32_timer_idle_channel_get(p_object);
        if (ch_idx < 0) {
            return (-ERROR_CODE_BUSY);
        }
        gd32_tim_cc_stop(p_config->instance, ch_idx);
    }

    gd32_timer_info_t* p_info = p_object->p_info;
    p_info->ch_use |= TIM_CH_BIT(ch_idx);
    p_info->who[ch_idx] = p_handle;
    p_handle->state = HTD_TIMER_STATE_STOP;
    print_debug("timer[%s] create success. ch_idx=%d, ch_use=0x%08x", p_handle->name, ch_idx, p_info->ch_use);
    return ERROR_CODE_SUCCESS;
}

static int32_t drv_timer_cc_destroy(htd_timer_handle_t* p_handle)
{
    gd32_timer_object_t* p_object = (gd32_timer_object_t*)p_handle->p_dev->p_object;
    gd32_timer_info_t* p_info = p_object->p_info;
    if (p_info == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }

    bool found = false;
    for (uint32_t i=0; i<ARRAY_COUNT(p_info->who); ++i) {
        if (p_info->who[i] != p_handle) {
            continue;
        }
        p_info->ch_use &= (~TIM_CH_BIT(i));
        p_info->who[i] = NULL;
        gd32_tim_cc_stop(p_object->p_config->instance, i);
        found = true;
    }
    // 其他通道还在用、但这个句柄已经注销过了，同样属于重复销毁
    if (!found) {
        return (-ERROR_CODE_INVALID_STATE);
    }

    if (p_info->ch_use == 0) {
        htd_drv_free(p_info);
        p_object->p_info = NULL;
        const gd32_timer_config_t* p_config = p_object->p_config;
        nvic_irq_disable(p_config->irq_type);
        gd32_tim_counter_enable(p_config->instance, false);
        TIMER_SWEVG(p_config->instance) = TIMER_SWEVG_UPG;
        gd32_timer_clock_enable(p_config->instance, false);
    }
    return 0;
}

static int32_t drv_timer_cc_restart(htd_timer_handle_t* p_handle)
{
    gd32_timer_object_t* p_object = (gd32_timer_object_t*)p_handle->p_dev->p_object;
    uint32_t timerx = p_object->p_config->instance;
    gd32_timer_info_t* p_info = p_object->p_info;
    if (p_info == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }

    p_handle->elapsed_us = 0;
    p_handle->start_us = gd32_tim_counter_get(timerx);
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
    gd32_tim_cc_compare_set(timerx, ch_idx, p_handle->compare_def);
    gd32_tim_cc_it_enable(timerx, ch_idx, true);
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
    gd32_timer_object_t* p_object = (gd32_timer_object_t*)p_handle->p_dev->p_object;
    gd32_timer_info_t* p_info = p_object->p_info;
    if (p_info == NULL) {
        return ERROR_CODE_SUCCESS;
    }
    for (uint32_t i=0; i<ARRAY_COUNT(p_info->who); ++i) {
        if (p_handle == p_info->who[i]) {
            gd32_tim_cc_stop(p_object->p_config->instance, i);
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
static void drv_timer_cc_irq_handle(gd32_timer_object_t* p_object, uint8_t channel_idx)
{
    if (p_object->p_info == NULL) {
        return;
    }
    htd_timer_handle_t* p_handle = p_object->p_info->who[channel_idx];
    if (p_handle == NULL || p_handle->state == HTD_TIMER_STATE_STOP) {
        return;
    }

    uint32_t timerx = p_object->p_config->instance;
    uint16_t now_us = gd32_tim_counter_get(timerx);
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
            gd32_tim_cc_compare_set(timerx, channel_idx, p_handle->compare_def);
            return;
        }
        // 剩下不到 3us，死等
        while (data_diff(gd32_tim_counter_get(timerx), p_handle->start_us, 0xffff) < diff_us);
        p_handle->start_us = gd32_tim_counter_get(timerx);
        p_handle->elapsed_us += diff_us;
    }

    diff_us = gd32_tim_counter_get(timerx);
    p_handle->notify_handle(p_handle);
    p_handle->elapsed_us = 0;
    if (p_handle->mode == HTD_TIMER_MODE_REPEAT) {
        if (p_handle->timeout_us > TIM_COMPARE_MAX_VAL) {
            p_handle->compare_def = p_handle->start_us + TIM_COMPARE_MAX_VAL;
        } else {
            p_handle->compare_def = p_handle->start_us + p_handle->timeout_us;
        }
        gd32_tim_cc_compare_set(timerx, channel_idx, p_handle->compare_def);
        print_debug("exe cnt=%u, compare_def=%u", diff_us, p_handle->compare_def);
    } else {
        drv_timer_cc_stop(p_handle);
        print_debug("exe cnt=%u, compare_def=%u", diff_us, p_handle->compare_def);
    }
}


//////////////////////////////////////////////////////////////////////
// 普通定时器：整颗 TIMER 只给一个句柄，靠更新中断计时
static int32_t drv_timer_up_create(htd_timer_handle_t* p_handle)
{
    gd32_timer_object_t* p_object = (gd32_timer_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info) {
        return (-ERROR_CODE_BUSY);
    }

    const gd32_timer_config_t* p_config = p_object->p_config;
    p_object->p_info = (gd32_timer_info_t*)htd_drv_malloc(sizeof(gd32_timer_info_t));
    ASSERT(p_object->p_info);
    htd_memset(p_object->p_info, 0, sizeof(gd32_timer_info_t));

    gd32_timer_clock_enable(p_config->instance, true);
    gd32_tim_base_config(p_config->instance, gd32_timer_1us_prescaler_get(p_config->instance), 0xffff, (p_config->channel != 0));
    nvic_irq_enable(p_config->irq_type, 0, 0);
    p_object->p_info->who[0] = p_handle;
    print_debug("TIM(%s) up create success.", p_handle->p_dev->p_name);
    return ERROR_CODE_SUCCESS;
}

static int32_t drv_timer_up_destroy(htd_timer_handle_t* p_handle)
{
    gd32_timer_object_t* p_object = (gd32_timer_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }

    htd_drv_free(p_object->p_info);
    p_object->p_info = NULL;

    const gd32_timer_config_t* p_config = p_object->p_config;
    nvic_irq_disable(p_config->irq_type);
    gd32_tim_counter_enable(p_config->instance, false);
    gd32_tim_intf_clear(p_config->instance, TIMER_INTF_UPIF);
    TIMER_DMAINTEN(p_config->instance) &= ~TIMER_DMAINTEN_UPIE;
    gd32_timer_clock_enable(p_config->instance, false);
    return 0;
}

static int32_t drv_timer_up_restart(htd_timer_handle_t* p_handle)
{
    gd32_timer_object_t* p_object = (gd32_timer_object_t*)p_handle->p_dev->p_object;
    const gd32_timer_config_t* p_config = p_object->p_config;

    p_handle->elapsed_us = 0;
    p_handle->arr_def = (p_handle->timeout_us > 0xffff) ? 0xffff : (p_handle->timeout_us - 1);

    gd32_tim_base_config(p_config->instance, gd32_timer_1us_prescaler_get(p_config->instance), p_handle->arr_def, (p_config->channel != 0));
    gd32_tim_intf_clear(p_config->instance, TIMER_INTF_UPIF);
    TIMER_DMAINTEN(p_config->instance) |= TIMER_DMAINTEN_UPIE;
    print_debug("timer up start: arr_def=%u", p_handle->arr_def);
    gd32_tim_counter_enable(p_config->instance, true);
    return 0;
}

static int32_t drv_timer_up_start(htd_timer_handle_t* p_handle)
{
    return drv_timer_up_restart(p_handle);
}

static int32_t drv_timer_up_stop(htd_timer_handle_t* p_handle)
{
    gd32_timer_object_t* p_object = (gd32_timer_object_t*)p_handle->p_dev->p_object;
    const gd32_timer_config_t* p_config = p_object->p_config;
    gd32_tim_counter_enable(p_config->instance, false);
    gd32_tim_intf_clear(p_config->instance, TIMER_INTF_UPIF);
    TIMER_DMAINTEN(p_config->instance) &= ~TIMER_DMAINTEN_UPIE;
    return 0;
}

// @brief 更新中断处理
static void drv_timer_up_irq_handle(gd32_timer_object_t* p_object)
{
    if (p_object->p_info == NULL) {
        return;
    }
    htd_timer_handle_t* p_handle = p_object->p_info->who[0];
    if (p_handle == NULL) {
        return;
    }

    uint32_t timerx = p_object->p_config->instance;
    uint32_t arr = gd32_tim_arr_get(timerx);
    uint32_t diff_us = arr + 1;
    p_handle->elapsed_us += diff_us;
    if (p_handle->elapsed_us < p_handle->timeout_us) {
        diff_us = p_handle->timeout_us - p_handle->elapsed_us;
        if (diff_us > arr) {
            return;
        }
        if (diff_us > gd32_tim_counter_get(timerx) + 3) {
            TIMER_CAR(timerx) = (uint16_t)diff_us;
            print_debug("arr reset: %u", diff_us);
            return;
        }
        while (diff_us >= gd32_tim_counter_get(timerx) + 1);
    }

    diff_us = gd32_tim_counter_get(timerx);
    p_handle->notify_handle(p_handle);
    p_handle->elapsed_us = 0;
    if (p_handle->mode == HTD_TIMER_MODE_ONESHOT) {
        drv_timer_up_stop(p_handle);
        print_debug("exe cnt=%u", diff_us);
    } else {
        TIMER_CAR(timerx) = p_handle->arr_def;
        print_debug("exe cnt=%u, arr=%u", diff_us, p_handle->arr_def);
    }
}

// @brief 控制句柄
static int32_t drv_timer_ctrl_handle(void* handle, htd_timer_cmd_t cmd, void* p_param, uint32_t param_len)
{
    htd_timer_handle_t* p_handle = (htd_timer_handle_t*)handle;
    gd32_timer_object_t* p_object = (gd32_timer_object_t*)p_handle->p_dev->p_object;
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
void gd32_timer_cc_irq_entry(uint32_t idx, uint8_t ch_idx)
{
    if (idx >= TIM_OBJECT_COUNT) { return; }
    gd32_timer_object_t* p_object = &m_timer_objects[idx];
    if (p_object->p_config == NULL || p_object->p_config->channel == 0) { return; }
    if (ch_idx >= 4) { return; }

    uint32_t timerx = p_object->p_config->instance;
    if (TIMER_INTF(timerx) & GD32_TIM_CH_IF(ch_idx)) {
        gd32_tim_intf_clear(timerx, GD32_TIM_CH_IF(ch_idx));
        drv_timer_cc_irq_handle(p_object, ch_idx);
    }
}

void gd32_timer_up_irq_entry(uint32_t idx)
{
    if (idx >= TIM_OBJECT_COUNT) { return; }
    gd32_timer_object_t* p_object = &m_timer_objects[idx];
    if (p_object->p_config == NULL) { return; }
    gd32_tim_intf_clear(p_object->p_config->instance, TIMER_INTF_UPIF);
    if (p_object->p_config->channel == 0) {
        drv_timer_up_irq_handle(p_object);
    }
}


//////////////////////////////////////////////////////////////////////
// 设备注册（GD32 的 TIMER0..13 对应 tim0..tim13）
#if defined(BSP_USING_TIM1_MODE_TIM) && defined(TIMER0)
    HTD_DEV_REGISTER(tim0, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[0]);
#endif
#if defined(BSP_USING_TIM2_MODE_TIM) && defined(TIMER1)
    HTD_DEV_REGISTER(tim1, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[1]);
#endif
#if defined(BSP_USING_TIM3_MODE_TIM) && defined(TIMER2)
    HTD_DEV_REGISTER(tim2, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[2]);
#endif
#if defined(BSP_USING_TIM4_MODE_TIM) && defined(TIMER3)
    HTD_DEV_REGISTER(tim3, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[3]);
#endif
#if defined(BSP_USING_TIM5_MODE_TIM) && defined(TIMER4)
    HTD_DEV_REGISTER(tim4, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[4]);
#endif
#if defined(BSP_USING_TIM6_MODE_TIM) && defined(TIMER5)
    HTD_DEV_REGISTER(tim5, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[5]);
#endif
#if defined(BSP_USING_TIM7_MODE_TIM) && defined(TIMER6)
    HTD_DEV_REGISTER(tim6, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[6]);
#endif
#if defined(BSP_USING_TIM8_MODE_TIM) && defined(TIMER7)
    HTD_DEV_REGISTER(tim7, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[7]);
#endif
#if defined(BSP_USING_TIM9_MODE_TIM) && (GD32_TIM_COUNT > 8)
    HTD_DEV_REGISTER(tim8, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[8]);
#endif
#if defined(BSP_USING_TIM10_MODE_TIM) && (GD32_TIM_COUNT > 9)
    HTD_DEV_REGISTER(tim9, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[9]);
#endif
#if defined(BSP_USING_TIM11_MODE_TIM) && (GD32_TIM_COUNT > 10)
    HTD_DEV_REGISTER(tim10, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[10]);
#endif
#if defined(BSP_USING_TIM12_MODE_TIM) && (GD32_TIM_COUNT > 11)
    HTD_DEV_REGISTER(tim11, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[11]);
#endif
#if defined(BSP_USING_TIM13_MODE_TIM) && (GD32_TIM_COUNT > 12)
    HTD_DEV_REGISTER(tim12, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[12]);
#endif
#if defined(BSP_USING_TIM14_MODE_TIM) && (GD32_TIM_COUNT > 13)
    HTD_DEV_REGISTER(tim13, HTD_TIMER_DEV_IDENTIFY, drv_timer_ctrl_handle, &m_timer_objects[13]);
#endif

// @brief 初始化
static int32_t drv_timer_init(void)
{
    for (uint32_t i=0; i<TIM_OBJECT_COUNT; ++i) {
        htd_memset(&m_timer_objects[i], 0, sizeof(m_timer_objects[i]));
        m_timer_objects[i].p_config = gd32_timer_config_get(i);
    }
    return 0;
}
DEVICE_INIT_FUNC_REGISTER(drv_timer_init);
#endif /* BSP_USING_TIMx_MODE_TIM */
