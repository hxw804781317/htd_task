#ifndef _DRV_TIMER_H_
#define _DRV_TIMER_H_

#include "htd_dev_gpio.h"

#ifdef __cplusplus
extern "C" {
#endif


enum {
    #if defined(BSP_USING_TIM1) && defined(TIM1)
        TIM1_INDEX,
    #endif
    #if defined(BSP_USING_TIM2) && defined(TIM2)
        TIM2_INDEX,
    #endif
    #if defined(BSP_USING_TIM3) && defined(TIM3)
        TIM3_INDEX,
    #endif
    #if defined(BSP_USING_TIM4) && defined(TIM4)
        TIM4_INDEX,
    #endif
    #if defined(BSP_USING_TIM5) && defined(TIM5)
        TIM5_INDEX,
    #endif
    #if defined(BSP_USING_TIM6) && defined(TIM6)
        TIM6_INDEX,
    #endif
    #if defined(BSP_USING_TIM7) && defined(TIM7)
        TIM7_INDEX,
    #endif
    #if defined(BSP_USING_TIM8) && defined(TIM8)
        TIM8_INDEX,
    #endif
    #if defined(BSP_USING_TIM9) && defined(TIM9)
        TIM9_INDEX,
    #endif
    #if defined(BSP_USING_TIM10) && defined(TIM10)
        TIM10_INDEX,
    #endif
    #if defined(BSP_USING_TIM11) && defined(TIM11)
        TIM11_INDEX,
    #endif
    #if defined(BSP_USING_TIM12) && defined(TIM12)
        TIM12_INDEX,
    #endif
    #if defined(BSP_USING_TIM13) && defined(TIM13)
        TIM13_INDEX,
    #endif
    #if defined(BSP_USING_TIM14) && defined(TIM14)
        TIM14_INDEX,
    #endif
    #if defined(BSP_USING_TIM15) && defined(TIM15)
        TIM15_INDEX,
    #endif
    #if defined(BSP_USING_TIM16) && defined(TIM16)
        TIM16_INDEX,
    #endif
    #if defined(BSP_USING_TIM17) && defined(TIM17)
        TIM17_INDEX,
    #endif
    TIM_MAX,
};

#define TIM_DEV_INFO_CONFIG {                   \
        .maxfreq = 1000000,                     \
        .minfreq = 2000,                        \
        .maxcnt  = 0xFFFF,                      \
        .cntmode = HWTIMER_CNTMODE_UP,          \
    }



#if defined(TIM2)
    #define TIM2_CONFIG {                   \
        .who = NULL,                        \
        .tim_handle.Instance = TIM2,        \
        .tim_irqn = TIM2_IRQn,              \
    }
#endif
#if defined(TIM3)
    #define TIM3_CONFIG {                   \
        .who = NULL,                        \
        .tim_handle.Instance = TIM3,        \
        .tim_irqn = TIM3_IRQn,              \
    }
#endif 
#if defined(TIM4)
    #define TIM4_CONFIG {                   \
        .who = NULL,                        \
        .tim_handle.Instance = TIM4,        \
        .tim_irqn = TIM4_IRQn,              \
    }
#endif
#if defined(TIM5)
    #define TIM5_CONFIG {                   \
        .who = NULL,                        \
        .tim_handle.Instance = TIM5,        \
        .tim_irqn = TIM5_IRQn,              \
    }
#endif


#ifdef __cplusplus
}
#endif
#endif /*_DRV_TIMER_H_*/

