// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
// 定时器中断向量桥：把 STM32 的真实向量接到 timer / pwm / occ 三个驱动上。
// 三者各自判断实例是否归自己管，未配置的直接返回，所以同一个向量可以安全地依次调用。
#define DEBUG_LVL   1
#define DEBUG_TAG   "drv.tim.irq"
#include "htd_device.h"
#include "htd_drv_common.h"
#include "htd_drv_timer.h"

// 带比较通道的实例：先按通道派发比较中断，再交给 PWM / OCC
#define STM32_TIM_CC_VECTOR(idx, ch_cnt)                    \
    do {                                                    \
        for (uint8_t ch=0; ch<(ch_cnt); ++ch) {             \
            stm32_timer_cc_irq_entry((idx), ch);            \
        }                                                   \
        stm32_pwm_irq_entry(idx);                           \
        stm32_occ_irq_entry(idx);                           \
    } while (0)

// 只有更新中断的实例（TIM6 / TIM7）
#define STM32_TIM_UP_VECTOR(idx)                            \
    do {                                                    \
        stm32_timer_up_irq_entry(idx);                      \
        stm32_pwm_irq_entry(idx);                           \
        stm32_occ_irq_entry(idx);                           \
    } while (0)

#if (defined(BSP_USING_TIM1_MODE_TIM) || defined(BSP_USING_TIM1_MODE_PWM) || defined(BSP_USING_TIM1_MODE_OCC)) && defined(TIM1)
    // @brief TIM1 捕获比较
    void TIM1_CC_IRQHandler(void) { STM32_TIM_CC_VECTOR(0, 4); }
#endif

#if (defined(BSP_USING_TIM2_MODE_TIM) || defined(BSP_USING_TIM2_MODE_PWM) || defined(BSP_USING_TIM2_MODE_OCC)) && defined(TIM2)
    // @brief TIM2
    void TIM2_IRQHandler(void) { STM32_TIM_CC_VECTOR(1, 4); }
#endif

#if (defined(BSP_USING_TIM3_MODE_TIM) || defined(BSP_USING_TIM3_MODE_PWM) || defined(BSP_USING_TIM3_MODE_OCC)) && defined(TIM3)
    // @brief TIM3
    void TIM3_IRQHandler(void) { STM32_TIM_CC_VECTOR(2, 4); }
#endif

#if (defined(BSP_USING_TIM4_MODE_TIM) || defined(BSP_USING_TIM4_MODE_PWM) || defined(BSP_USING_TIM4_MODE_OCC)) && defined(TIM4)
    // @brief TIM4
    void TIM4_IRQHandler(void) { STM32_TIM_CC_VECTOR(3, 4); }
#endif

#if (defined(BSP_USING_TIM5_MODE_TIM) || defined(BSP_USING_TIM5_MODE_PWM) || defined(BSP_USING_TIM5_MODE_OCC)) && defined(TIM5)
    // @brief TIM5
    void TIM5_IRQHandler(void) { STM32_TIM_CC_VECTOR(4, 4); }
#endif

#if (defined(BSP_USING_TIM6_MODE_TIM) || defined(BSP_USING_TIM6_MODE_PWM) || defined(BSP_USING_TIM6_MODE_OCC)) && defined(TIM6)
    // @brief TIM6 基本定时器
    void TIM6_IRQHandler(void) { STM32_TIM_UP_VECTOR(5); }
#endif

#if (defined(BSP_USING_TIM7_MODE_TIM) || defined(BSP_USING_TIM7_MODE_PWM) || defined(BSP_USING_TIM7_MODE_OCC)) && defined(TIM7)
    // @brief TIM7 基本定时器
    void TIM7_IRQHandler(void) { STM32_TIM_UP_VECTOR(6); }
#endif

#if (defined(BSP_USING_TIM8_MODE_TIM) || defined(BSP_USING_TIM8_MODE_PWM) || defined(BSP_USING_TIM8_MODE_OCC)) && defined(TIM8)
    // @brief TIM8 捕获比较
    void TIM8_CC_IRQHandler(void) { STM32_TIM_CC_VECTOR(7, 4); }
#endif

#if (defined(BSP_USING_TIM9_MODE_TIM) || defined(BSP_USING_TIM9_MODE_PWM) || defined(BSP_USING_TIM9_MODE_OCC)) && defined(TIM9)
    // @brief TIM9
    void STM32_TIM9_VECTOR(void) { STM32_TIM_CC_VECTOR(8, 2); }
#endif

#if (defined(BSP_USING_TIM11_MODE_TIM) || defined(BSP_USING_TIM11_MODE_PWM) || defined(BSP_USING_TIM11_MODE_OCC)) && defined(TIM11)
    // @brief TIM11
    void STM32_TIM11_VECTOR(void) { STM32_TIM_CC_VECTOR(10, 1); }
#endif

#if (defined(BSP_USING_TIM12_MODE_TIM) || defined(BSP_USING_TIM12_MODE_PWM) || defined(BSP_USING_TIM12_MODE_OCC)) && defined(TIM12)
    // @brief TIM12
    void STM32_TIM12_VECTOR(void) { STM32_TIM_CC_VECTOR(11, 2); }
#endif

#if (defined(BSP_USING_TIM14_MODE_TIM) || defined(BSP_USING_TIM14_MODE_PWM) || defined(BSP_USING_TIM14_MODE_OCC)) && defined(TIM14)
    // @brief TIM14
    void STM32_TIM14_VECTOR(void) { STM32_TIM_CC_VECTOR(13, 1); }
#endif

// 更新中断向量：TIM1 / TIM8 与 PWM / OCC 的高精度推进共用。
// TIM10 与 TIM1 的更新中断共向量、TIM13 与 TIM8 的更新中断共向量，
// 所以这两个实例的比较中断也在这里一起处理，避免同一个向量被定义两次。
#if defined(STM32_TIM1_UP_VECTOR)
    #if defined(BSP_USING_TIM1_MODE_TIM) || defined(BSP_USING_TIM1_MODE_PWM) || defined(BSP_USING_TIM1_MODE_OCC) || \
        defined(BSP_USING_TIM10_MODE_TIM)|| defined(BSP_USING_TIM10_MODE_PWM)|| defined(BSP_USING_TIM10_MODE_OCC)
        // @brief TIM1 更新中断 / TIM10
        void STM32_TIM1_UP_VECTOR(void)
        {
            STM32_TIM_UP_VECTOR(0);
        #if defined(TIM10) && (defined(BSP_USING_TIM10_MODE_TIM) || defined(BSP_USING_TIM10_MODE_PWM) || defined(BSP_USING_TIM10_MODE_OCC))
            STM32_TIM_CC_VECTOR(9, 1);
        #endif
        }
    #endif
#endif

#if defined(STM32_TIM8_UP_VECTOR)
    #if defined(BSP_USING_TIM8_MODE_TIM) || defined(BSP_USING_TIM8_MODE_PWM) || defined(BSP_USING_TIM8_MODE_OCC) || \
        defined(BSP_USING_TIM13_MODE_TIM)|| defined(BSP_USING_TIM13_MODE_PWM)|| defined(BSP_USING_TIM13_MODE_OCC)
        // @brief TIM8 更新中断 / TIM13
        void STM32_TIM8_UP_VECTOR(void)
        {
            STM32_TIM_UP_VECTOR(7);
        #if defined(TIM13) && (defined(BSP_USING_TIM13_MODE_TIM) || defined(BSP_USING_TIM13_MODE_PWM) || defined(BSP_USING_TIM13_MODE_OCC))
            STM32_TIM_CC_VECTOR(12, 1);
        #endif
        }
    #endif
#endif
