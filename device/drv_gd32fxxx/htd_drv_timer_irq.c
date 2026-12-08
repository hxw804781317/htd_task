// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
// 定时器中断向量桥：把 GD32 的真实向量接到 timer / pwm / occ 三个驱动上。
// 三个驱动各自判断实例是否归自己管，未配置的直接返回，所以同一个向量可以安全地依次调用。
#define DEBUG_LVL   1
#define DEBUG_TAG   "drv.tim.irq"
#include "htd_device.h"
#include "htd_drv_common.h"
#include "htd_drv_timer.h"

// 各实例是否被任意模式占用（timer / pwm / occ 任一）
#if defined(BSP_USING_TIM1_MODE_TIM) || defined(BSP_USING_TIM1_MODE_PWM) || defined(BSP_USING_TIM1_MODE_OCC)
    #define GD32_TIM1_USED              1
#endif
#if defined(BSP_USING_TIM2_MODE_TIM) || defined(BSP_USING_TIM2_MODE_PWM) || defined(BSP_USING_TIM2_MODE_OCC)
    #define GD32_TIM2_USED              1
#endif
#if defined(BSP_USING_TIM3_MODE_TIM) || defined(BSP_USING_TIM3_MODE_PWM) || defined(BSP_USING_TIM3_MODE_OCC)
    #define GD32_TIM3_USED              1
#endif
#if defined(BSP_USING_TIM4_MODE_TIM) || defined(BSP_USING_TIM4_MODE_PWM) || defined(BSP_USING_TIM4_MODE_OCC)
    #define GD32_TIM4_USED              1
#endif
#if defined(BSP_USING_TIM5_MODE_TIM) || defined(BSP_USING_TIM5_MODE_PWM) || defined(BSP_USING_TIM5_MODE_OCC)
    #define GD32_TIM5_USED              1
#endif
#if defined(BSP_USING_TIM6_MODE_TIM) || defined(BSP_USING_TIM6_MODE_PWM) || defined(BSP_USING_TIM6_MODE_OCC)
    #define GD32_TIM6_USED              1
#endif
#if defined(BSP_USING_TIM7_MODE_TIM) || defined(BSP_USING_TIM7_MODE_PWM) || defined(BSP_USING_TIM7_MODE_OCC)
    #define GD32_TIM7_USED              1
#endif
#if GD32_TIM_COUNT > 8
#if defined(BSP_USING_TIM8_MODE_TIM) || defined(BSP_USING_TIM8_MODE_PWM) || defined(BSP_USING_TIM8_MODE_OCC)
    #define GD32_TIM8_USED              1
#endif
#if defined(BSP_USING_TIM9_MODE_TIM) || defined(BSP_USING_TIM9_MODE_PWM) || defined(BSP_USING_TIM9_MODE_OCC)
    #define GD32_TIM9_USED              1
#endif
#if defined(BSP_USING_TIM10_MODE_TIM)|| defined(BSP_USING_TIM10_MODE_PWM)|| defined(BSP_USING_TIM10_MODE_OCC)
    #define GD32_TIM10_USED             1
#endif
#if defined(BSP_USING_TIM11_MODE_TIM)|| defined(BSP_USING_TIM11_MODE_PWM)|| defined(BSP_USING_TIM11_MODE_OCC)
    #define GD32_TIM11_USED             1
#endif
#if defined(BSP_USING_TIM12_MODE_TIM)|| defined(BSP_USING_TIM12_MODE_PWM)|| defined(BSP_USING_TIM12_MODE_OCC)
    #define GD32_TIM12_USED             1
#endif
#if defined(BSP_USING_TIM13_MODE_TIM)|| defined(BSP_USING_TIM13_MODE_PWM)|| defined(BSP_USING_TIM13_MODE_OCC)
    #define GD32_TIM13_USED             1
#endif
#endif /* GD32_TIM_COUNT > 8 */

//////////////////////////////////////////////////////////////////////
// 带比较通道的实例：先按通道派发比较中断，再交给 PWM / OCC
#define GD32_TIM_CC_VECTOR(idx, ch_cnt)                     \
    do {                                                    \
        for (uint8_t ch=0; ch<(ch_cnt); ++ch) {             \
            gd32_timer_cc_irq_entry((idx), ch);             \
        }                                                   \
        gd32_pwm_irq_entry(idx);                            \
        gd32_occ_irq_entry(idx);                            \
    } while (0)

// 只有更新中断的实例（TIMER5 / TIMER6）
#define GD32_TIM_UP_VECTOR(idx)                             \
    do {                                                    \
        gd32_timer_up_irq_entry(idx);                       \
        gd32_pwm_irq_entry(idx);                            \
        gd32_occ_irq_entry(idx);                            \
    } while (0)

// TIMER1..4 的更新中断与比较中断共用一个向量
#define GD32_TIM_ALL_VECTOR(idx, ch_cnt)                    \
    do {                                                    \
        GD32_TIM_CC_VECTOR((idx), (ch_cnt));                \
        gd32_timer_up_irq_entry(idx);                       \
    } while (0)

//////////////////////////////////////////////////////////////////////
// TIMER0：通道比较单独一个向量
#if defined(GD32_TIM1_USED)
    // @brief TIMER0 通道比较中断
    void GD32_TIM0_CC_VECTOR(void) { GD32_TIM_CC_VECTOR(0, 4); }
#endif

#if defined(GD32_TIM2_USED)
    // @brief TIMER1
    void GD32_TIM1_VECTOR(void) { GD32_TIM_ALL_VECTOR(1, 4); }
#endif
#if defined(GD32_TIM3_USED)
    // @brief TIMER2
    void GD32_TIM2_VECTOR(void) { GD32_TIM_ALL_VECTOR(2, 4); }
#endif
#if defined(GD32_TIM4_USED)
    // @brief TIMER3
    void GD32_TIM3_VECTOR(void) { GD32_TIM_ALL_VECTOR(3, 4); }
#endif
#if defined(GD32_TIM5_USED)
    // @brief TIMER4
    void GD32_TIM4_VECTOR(void) { GD32_TIM_ALL_VECTOR(4, 4); }
#endif

#if defined(GD32_TIM6_USED)
    // @brief TIMER5 基本定时器，只有更新中断
    void GD32_TIM5_VECTOR(void) { GD32_TIM_UP_VECTOR(5); }
#endif
#if defined(GD32_TIM7_USED)
    // @brief TIMER6 基本定时器，只有更新中断
    void GD32_TIM6_VECTOR(void) { GD32_TIM_UP_VECTOR(6); }
#endif

// TIMER7：通道比较单独一个向量
#if defined(GD32_TIM8_USED)
    // @brief TIMER7 通道比较中断
    void GD32_TIM7_CC_VECTOR(void) { GD32_TIM_CC_VECTOR(7, 4); }
#endif

//////////////////////////////////////////////////////////////////////
// TIMER0 的更新向量：TIMER0 的更新中断 + TIMER9 的比较中断（两者共向量）
#if defined(GD32_TIM1_USED) || defined(GD32_TIM9_USED)
    // @brief TIMER0 更新 / TIMER9 比较
    void GD32_TIM0_UP_VECTOR(void)
    {
    #if defined(GD32_TIM1_USED)
        GD32_TIM_UP_VECTOR(0);
    #endif
    #if defined(GD32_TIM9_USED)
        GD32_TIM_CC_VECTOR(9, 1);
    #endif
    }
#endif

// TIMER7 的更新向量：TIMER7 的更新中断 + TIMER12 的比较中断
#if defined(GD32_TIM8_USED) || defined(GD32_TIM12_USED)
    // @brief TIMER7 更新 / TIMER12 比较
    void GD32_TIM7_UP_VECTOR(void)
    {
    #if defined(GD32_TIM8_USED)
        GD32_TIM_UP_VECTOR(7);
    #endif
    #if defined(GD32_TIM12_USED)
        GD32_TIM_CC_VECTOR(12, 1);
    #endif
    }
#endif

// TIMER0 的刹车向量：TIMER8 的比较中断（TIMER0 的 BRK 中断本驱动不使用）
#if defined(GD32_TIM8_USED)
    // @brief TIMER8 比较（挂在 TIMER0 的刹车向量上）
    void GD32_TIM0_BRK_VECTOR(void) { GD32_TIM_CC_VECTOR(8, 2); }
#endif

// TIMER0 的触发/换相向量：TIMER10 的比较中断
#if defined(GD32_TIM10_USED)
    // @brief TIMER10 比较（挂在 TIMER0 的触发/换相向量上）
    void GD32_TIM0_TRG_CMT_VECTOR(void) { GD32_TIM_CC_VECTOR(10, 1); }
#endif

// TIMER7 的刹车向量：TIMER11 的比较中断
#if defined(GD32_TIM11_USED)
    // @brief TIMER11 比较（挂在 TIMER7 的刹车向量上）
    void GD32_TIM7_BRK_VECTOR(void) { GD32_TIM_CC_VECTOR(11, 2); }
#endif

// TIMER7 的触发/换相向量：TIMER13 的比较中断
#if defined(GD32_TIM13_USED)
    // @brief TIMER13 比较（挂在 TIMER7 的触发/换相向量上）
    void GD32_TIM7_TRG_CMT_VECTOR(void) { GD32_TIM_CC_VECTOR(13, 1); }
#endif
