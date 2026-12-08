// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_DRV_TIMER_H_
#define _HTD_DRV_TIMER_H_

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

//////////////////////////////////////////////////////////////////////
// 系列判别：GD32 的系列宏由各 SDK 头文件 / 工程宏给出，四个系列的寄存器与向量命名差异较大
#if defined(GD32F10X_MD) || defined(GD32F10X_MD_VL) || defined(GD32F10X_HD) || \
    defined(GD32F10X_HD_VL) || defined(GD32F10X_XD) || defined(GD32F10X_CL)
    #define GD32_SERIES_F10X            1
#endif
#if defined(GD32F20X_CL) || defined(GD32F20X_HD)
    #define GD32_SERIES_F20X            1
#endif
#if defined(GD32F30X_CL) || defined(GD32F30X_HD) || defined(GD32F30X_XD)
    #define GD32_SERIES_F30X            1
#endif
#if defined(GPIO_OMODE)             // F4xx 的 GPIO 才有 OMODE 寄存器
    #define GD32_SERIES_F4XX            1
#endif

// 实例上限：F10x 只到 TIMER7，F20x / F30x / F4xx 有 TIMER0..13。
// 实例索引固定 = TIMER 编号，未使能的槽位留给 BSP 宏决定。
#if defined(GD32_SERIES_F10X)
    #define GD32_TIM_COUNT              8
#else
    #define GD32_TIM_COUNT              14
#endif

//////////////////////////////////////////////////////////////////////
// 通道 0..3 的比较寄存器（CH0CV..CH3CV 连续排列，偏移 0x34 + 4*n）
// 用 volatile 指针解引用，保证既可以读也可以赋值
#define GD32_TIM_CCR_ADDR(timerx, ch)   ((uint32_t)(timerx) + 0x34U + 4U * (uint32_t)(ch))
#define GD32_TIM_CCR(timerx, ch)        (*(volatile uint32_t *)GD32_TIM_CCR_ADDR(timerx, ch))

// 通道中断使能位 / 标志位（DMAINTEN / INTF 里每个通道 1 位，从 bit1 开始）
#define GD32_TIM_CH_IE(ch)              ((uint32_t)(TIMER_DMAINTEN_CH0IE << (ch)))
#define GD32_TIM_CH_IF(ch)              ((uint32_t)(TIMER_INTF_CH0IF << (ch)))
// 通道输出使能位（CHCTL2 里每个通道 4 位一组）
#define GD32_TIM_CH_EN(ch)              ((uint32_t)(TIMER_CHCTL2_CH0EN << (4 * (ch))))
// 通道输出比较模式位
#define GD32_TIM_CH_COMCTL_MASK(ch)     ((ch) == 0 ? TIMER_CHCTL0_CH0COMCTL : \
                                        (ch) == 1 ? TIMER_CHCTL0_CH1COMCTL : \
                                        (ch) == 2 ? TIMER_CHCTL1_CH2COMCTL : TIMER_CHCTL1_CH3COMCTL)

//////////////////////////////////////////////////////////////////////
// 中断向量号：GD32 四个系列（F10x / F20x / F30x / F4xx）的向量布局一致，
// 但与 STM32F1 相同位置；各系列头文件给出的别名不同（F4xx 只有 TIMER0_UP_TIMER9_IRQn，
// F10x 只有 TIMER0_UP_IRQn，F4xx 的 TIMER5 叫 TIMER5_DAC_IRQn），
// 所以这里直接用向量号，避免依赖某一种别名。
#define GD32_IRQN(n)                    ((IRQn_Type)(n))
#define GD32_TIM0_BRK_IRQN              GD32_IRQN(24)
#define GD32_TIM0_UP_IRQN               GD32_IRQN(25)
#define GD32_TIM0_TRG_CMT_IRQN          GD32_IRQN(26)
#define GD32_TIM0_CC_IRQN               GD32_IRQN(27)
#define GD32_TIM1_IRQN                  GD32_IRQN(28)
#define GD32_TIM2_IRQN                  GD32_IRQN(29)
#define GD32_TIM3_IRQN                  GD32_IRQN(30)
#define GD32_TIM7_BRK_IRQN              GD32_IRQN(43)
#define GD32_TIM7_UP_IRQN               GD32_IRQN(44)
#define GD32_TIM7_TRG_CMT_IRQN          GD32_IRQN(45)
#define GD32_TIM7_CC_IRQN               GD32_IRQN(46)
#define GD32_TIM4_IRQN                  GD32_IRQN(50)
#define GD32_TIM5_IRQN                  GD32_IRQN(54)
#define GD32_TIM6_IRQN                  GD32_IRQN(55)

// TIMER8..13 没有独立向量，挂在 TIMER0 / TIMER7 的向量上
#define GD32_TIM8_IRQN                  GD32_TIM0_BRK_IRQN
#define GD32_TIM9_IRQN                  GD32_TIM0_UP_IRQN
#define GD32_TIM10_IRQN                 GD32_TIM0_TRG_CMT_IRQN
#define GD32_TIM11_IRQN                 GD32_TIM7_BRK_IRQN
#define GD32_TIM12_IRQN                 GD32_TIM7_UP_IRQN
#define GD32_TIM13_IRQN                 GD32_TIM7_TRG_CMT_IRQN

//////////////////////////////////////////////////////////////////////
// 中断服务函数名：F10x 是短名（TIMER0_BRK_IRQHandler），
// F20x / F30x / F4xx 把 TIMER8..13 的名字并进了别名（TIMER0_BRK_TIMER8_IRQHandler），
// F4xx 的 TIMER5 还带 DAC（TIMER5_DAC_IRQHandler）。向量桥用这里的宏声明函数名。
#define GD32_TIM0_CC_VECTOR             TIMER0_Channel_IRQHandler
#define GD32_TIM1_VECTOR                TIMER1_IRQHandler
#define GD32_TIM2_VECTOR                TIMER2_IRQHandler
#define GD32_TIM3_VECTOR                TIMER3_IRQHandler
#define GD32_TIM4_VECTOR                TIMER4_IRQHandler
#define GD32_TIM6_VECTOR                TIMER6_IRQHandler
#define GD32_TIM7_CC_VECTOR             TIMER7_Channel_IRQHandler

#if defined(GD32_SERIES_F10X)
    #define GD32_TIM0_BRK_VECTOR        TIMER0_BRK_IRQHandler
    #define GD32_TIM0_UP_VECTOR         TIMER0_UP_IRQHandler
    #define GD32_TIM0_TRG_CMT_VECTOR    TIMER0_TRG_CMT_IRQHandler
    #define GD32_TIM7_BRK_VECTOR        TIMER7_BRK_IRQHandler
    #define GD32_TIM7_UP_VECTOR         TIMER7_UP_IRQHandler
    #define GD32_TIM7_TRG_CMT_VECTOR    TIMER7_TRG_CMT_IRQHandler
    #define GD32_TIM5_VECTOR            TIMER5_IRQHandler
#else
    #define GD32_TIM0_BRK_VECTOR        TIMER0_BRK_TIMER8_IRQHandler
    #define GD32_TIM0_UP_VECTOR         TIMER0_UP_TIMER9_IRQHandler
    #define GD32_TIM0_TRG_CMT_VECTOR    TIMER0_TRG_CMT_TIMER10_IRQHandler
    #define GD32_TIM7_BRK_VECTOR        TIMER7_BRK_TIMER11_IRQHandler
    #define GD32_TIM7_UP_VECTOR         TIMER7_UP_TIMER12_IRQHandler
    #define GD32_TIM7_TRG_CMT_VECTOR    TIMER7_TRG_CMT_TIMER13_IRQHandler
    #if defined(GD32_SERIES_F4XX)
        #define GD32_TIM5_VECTOR        TIMER5_DAC_IRQHandler
    #else
        #define GD32_TIM5_VECTOR        TIMER5_IRQHandler
    #endif
#endif

// @brief 获取定时器输入时钟（Hz），已计入 APB 分频的 ×2 规则
uint32_t gd32_timer_clock_get(uint32_t timerx);
// @brief 实例 → 固定索引（不是本驱动管理的实例返回 -1）
int32_t gd32_timer_instance_idx_get(uint32_t timerx);
// @brief 使能定时器外设时钟
void gd32_timer_clock_enable(uint32_t timerx, bool is_enable);

// @brief 中断入口，由 htd_drv_timer_irq.c 中的真实向量调用
void gd32_timer_cc_irq_entry(uint32_t idx, uint8_t ch_idx);
void gd32_timer_up_irq_entry(uint32_t idx);
void gd32_pwm_irq_entry(uint32_t idx);
void gd32_occ_irq_entry(uint32_t idx);

#ifdef __cplusplus
}
#endif
#endif /*_HTD_DRV_TIMER_H_*/
