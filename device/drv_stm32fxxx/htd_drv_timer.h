// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_DRV_TIMER_H_
#define _HTD_DRV_TIMER_H_

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// 实例索引固定按 TIM 编号 - 1，未使能的实例配置为 NULL
#define STM32_TIM_IDX_GET(instance)     (stm32_timer_instance_idx_get(instance))

// IRQn 是枚举而不是宏，不能拿 #if defined() 探测，只能按系列展开：
//   F0 : TIM1 的更新中断合并进 TIM1_BRK_UP_TRG_COM，没有 TIM8/9/10/11/12/13
//   F1 : TIM1_UP / TIM8_UP 独立，TIM9..14 挂 TIM1/TIM8
//   F3 : TIM1 的更新中断与 TIM16 共向量
//   F2/F4/F7 : TIM1 的更新中断与 TIM10 共向量，TIM8 与 TIM13 共向量
#if defined(SOC_SERIES_STM32F0)
    #define STM32_TIM1_UP_IRQN      TIM1_BRK_UP_TRG_COM_IRQn
    #define STM32_TIM1_UP_VECTOR    TIM1_BRK_UP_TRG_COM_IRQHandler
#elif defined(SOC_SERIES_STM32F1)
    #define STM32_TIM1_UP_IRQN      TIM1_UP_IRQn
    #define STM32_TIM1_UP_VECTOR    TIM1_UP_IRQHandler
#elif defined(SOC_SERIES_STM32F3)
    #define STM32_TIM1_UP_IRQN      TIM1_UP_TIM16_IRQn
    #define STM32_TIM1_UP_VECTOR    TIM1_UP_TIM16_IRQHandler
#else
    #define STM32_TIM1_UP_IRQN      TIM1_UP_TIM10_IRQn
    #define STM32_TIM1_UP_VECTOR    TIM1_UP_TIM10_IRQHandler
#endif

#if defined(SOC_SERIES_STM32F1) || defined(SOC_SERIES_STM32F3)
    // F1/F3 的 TIM8 更新中断独占一个向量
    #define STM32_TIM8_UP_IRQN      TIM8_UP_IRQn
    #define STM32_TIM8_UP_VECTOR    TIM8_UP_IRQHandler
#elif !defined(SOC_SERIES_STM32F0)
    #define STM32_TIM8_UP_IRQN      TIM8_UP_TIM13_IRQn
    #define STM32_TIM8_UP_VECTOR    TIM8_UP_TIM13_IRQHandler
#endif

// TIM6 在 F0/F2 与 DAC 共用向量，其余系列独立
#if defined(SOC_SERIES_STM32F1) || defined(SOC_SERIES_STM32F4)
    #define STM32_TIM6_IRQN         TIM6_IRQn
#else
    // F0/F2/F3/F7 的 TIM6 与 DAC 共用向量
    #define STM32_TIM6_IRQN         TIM6_DAC_IRQn
#endif
#define STM32_TIM7_IRQN             TIM7_IRQn

#if defined(SOC_SERIES_STM32F3)
    // F303 没有 TIM9..14 外设，ST 只给了与 TIM8 共享向量的别名
    #define STM32_TIM12_IRQN        TIM8_BRK_IRQn
    #define STM32_TIM12_VECTOR      TIM8_BRK_IRQHandler
    #define STM32_TIM13_IRQN        TIM8_UP_IRQn
    #define STM32_TIM13_VECTOR      TIM8_UP_IRQHandler
    #define STM32_TIM14_IRQN        TIM8_TRG_COM_IRQn
    #define STM32_TIM14_VECTOR      TIM8_TRG_COM_IRQHandler
#elif defined(SOC_SERIES_STM32F0)
    // F0 只有 TIM14 有独立向量
    #define STM32_TIM14_IRQN        TIM14_IRQn
    #define STM32_TIM14_VECTOR      TIM14_IRQHandler
#else
    #define STM32_TIM9_IRQN         TIM1_BRK_TIM9_IRQn
    #define STM32_TIM9_VECTOR       TIM1_BRK_TIM9_IRQHandler
    #define STM32_TIM10_IRQN        TIM1_UP_TIM10_IRQn
    #define STM32_TIM10_VECTOR      TIM1_UP_TIM10_IRQHandler
    #define STM32_TIM11_IRQN        TIM1_TRG_COM_TIM11_IRQn
    #define STM32_TIM11_VECTOR      TIM1_TRG_COM_TIM11_IRQHandler
    #define STM32_TIM12_IRQN        TIM8_BRK_TIM12_IRQn
    #define STM32_TIM12_VECTOR      TIM8_BRK_TIM12_IRQHandler
    #define STM32_TIM13_IRQN        TIM8_UP_TIM13_IRQn
    #define STM32_TIM13_VECTOR      TIM8_UP_TIM13_IRQHandler
    #define STM32_TIM14_IRQN        TIM8_TRG_COM_TIM14_IRQn
    #define STM32_TIM14_VECTOR      TIM8_TRG_COM_TIM14_IRQHandler
#endif

// @brief 获取定时器输入时钟（Hz），已计入 APB 预分频的 ×2 规则
uint32_t stm32_timer_clock_get(TIM_TypeDef *instance);
// @brief 实例指针 → 固定索引（不是本驱动管理的实例返回 -1）
int32_t stm32_timer_instance_idx_get(TIM_TypeDef *instance);

// @brief 中断入口，由 htd_drv_timer_irq.c 中的真实向量调用
void stm32_timer_cc_irq_entry(uint32_t idx, uint8_t ch_idx);
void stm32_timer_up_irq_entry(uint32_t idx);
void stm32_pwm_irq_entry(uint32_t idx);
void stm32_occ_irq_entry(uint32_t idx);

#ifdef __cplusplus
}
#endif
#endif /*_HTD_DRV_TIMER_H_*/
