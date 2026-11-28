// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.config"
#include "htd_drv_common.h"
#include "htd_device.h"
#include "htd_drv_dma.h"


//////////////////////////////////////////////////////////////////////
#if defined(TIM1)
// @brief 定时器 TIM1 比较器中断
void TIM1_CC_IRQHandler(void)
{
#if defined(BSP_USING_TIM1_MODE_TIM)
    if (LL_TIM_IsActiveFlag_CC1(TIM1)) {
        LL_TIM_ClearFlag_CC1(TIM1);
        HTD_TIM1_CH1_UP_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC2(TIM1)) {
        LL_TIM_ClearFlag_CC2(TIM1);
        HTD_TIM1_CH2_UP_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC3(TIM1)) {
        LL_TIM_ClearFlag_CC3(TIM1);
        HTD_TIM1_CH3_UP_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC4(TIM1)) {
        LL_TIM_ClearFlag_CC4(TIM1);
        HTD_TIM1_CH4_UP_IRQHandler();
    }
#elif defined(BSP_USING_TIM1_MODE_OCC)
    if (LL_TIM_IsActiveFlag_CC1(TIM1)) {
        LL_TIM_ClearFlag_CC1(TIM1);
        HTD_TIM1_CH1_OCC_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC2(TIM1)) {
        LL_TIM_ClearFlag_CC2(TIM1);
        HTD_TIM1_CH2_OCC_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC3(TIM1)) {
        LL_TIM_ClearFlag_CC3(TIM1);
        HTD_TIM1_CH3_OCC_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC4(TIM1)) {
        LL_TIM_ClearFlag_CC4(TIM1);
        HTD_TIM1_CH4_OCC_IRQHandler();
    }
#elif defined(BSP_USING_TIM1_MODE_PWM)
    if (LL_TIM_IsActiveFlag_CC1(TIM1)) {
        LL_TIM_ClearFlag_CC1(TIM1);
        HTD_TIM1_CH1_PWM_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC2(TIM1)) {
        LL_TIM_ClearFlag_CC2(TIM1);
        HTD_TIM1_CH2_PWM_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC3(TIM1)) {
        LL_TIM_ClearFlag_CC3(TIM1);
        HTD_TIM1_CH3_PWM_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC4(TIM1)) {
        LL_TIM_ClearFlag_CC4(TIM1);
        HTD_TIM1_CH4_PWM_IRQHandler();
    }
#endif
}
// @brief 定时器 TIM1 中断
void TIM1_IRQHandler(void)
{
#if defined(BSP_USING_TIM1_MODE_PWM)
    if (LL_TIM_IsActiveFlag_UPDATE(TIM1)) {
        LL_TIM_ClearFlag_UPDATE(TIM1);
        HTD_TIM1_PWM_UP_IRQHandler();
    } 
#endif
}
#endif



#if defined(TIM2)
// @brief 定时器2中断
void TIM2_IRQHandler(void)
{
#if defined(BSP_USING_TIM2_MODE_TIM)
    if (LL_TIM_IsActiveFlag_CC1(TIM2)) {
        LL_TIM_ClearFlag_CC1(TIM2);
        HTD_TIM2_CH1_UP_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC2(TIM2)) {
        LL_TIM_ClearFlag_CC2(TIM2);
        HTD_TIM2_CH2_UP_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC3(TIM2)) {
        LL_TIM_ClearFlag_CC3(TIM2);
        HTD_TIM2_CH3_UP_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC4(TIM2)) {
        LL_TIM_ClearFlag_CC4(TIM2);
        HTD_TIM2_CH4_UP_IRQHandler();
    }
#elif defined(BSP_USING_TIM2_MODE_OCC)
    if (LL_TIM_IsActiveFlag_CC1(TIM2)) {
        LL_TIM_ClearFlag_CC1(TIM2);
        HTD_TIM2_CH1_OCC_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC2(TIM2)) {
        LL_TIM_ClearFlag_CC2(TIM2);
        HTD_TIM2_CH2_OCC_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC3(TIM2)) {
        LL_TIM_ClearFlag_CC3(TIM2);
        HTD_TIM2_CH3_OCC_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC4(TIM2)) {
        LL_TIM_ClearFlag_CC4(TIM2);
        HTD_TIM2_CH4_OCC_IRQHandler();
    }
#elif defined(BSP_USING_TIM2_MODE_PWM)
    if (LL_TIM_IsActiveFlag_UPDATE(TIM2)) {
        LL_TIM_ClearFlag_UPDATE(TIM2);
        HTD_TIM2_PWM_UP_IRQHandler();
    } 
#endif
}
#endif 
#if defined(TIM3)
// @brief 定时器3中断
void TIM3_IRQHandler(void)
{
#if defined(BSP_USING_TIM3_MODE_TIM)
    if (LL_TIM_IsActiveFlag_CC1(TIM3)) {
        LL_TIM_ClearFlag_CC1(TIM3);
        HTD_TIM3_CH1_UP_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC2(TIM3)) {
        LL_TIM_ClearFlag_CC2(TIM3);
        HTD_TIM3_CH2_UP_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC3(TIM3)) {
        LL_TIM_ClearFlag_CC3(TIM3);
        HTD_TIM3_CH3_UP_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC4(TIM3)) {
        LL_TIM_ClearFlag_CC4(TIM3);
        HTD_TIM3_CH4_UP_IRQHandler();
    }
#elif defined(BSP_USING_TIM3_MODE_OCC)
    if (LL_TIM_IsActiveFlag_CC1(TIM3)) {
        LL_TIM_ClearFlag_CC1(TIM3);
        HTD_TIM3_CH1_OCC_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC2(TIM3)) {
        LL_TIM_ClearFlag_CC2(TIM3);
        HTD_TIM3_CH2_OCC_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC3(TIM3)) {
        LL_TIM_ClearFlag_CC3(TIM3);
        HTD_TIM3_CH3_OCC_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC4(TIM3)) {
        LL_TIM_ClearFlag_CC4(TIM3);
        HTD_TIM3_CH4_OCC_IRQHandler();
    }
#elif defined(BSP_USING_TIM3_MODE_PWM)
    if (LL_TIM_IsActiveFlag_UPDATE(TIM3)) {
        LL_TIM_ClearFlag_UPDATE(TIM3);
        HTD_TIM3_PWM_UP_IRQHandler();
    } 
#endif
}
#endif 
#if defined(TIM4)
// @brief 定时器4中断
void TIM4_IRQHandler(void)
{
#if defined(BSP_USING_TIM4_MODE_TIM)
    if (LL_TIM_IsActiveFlag_CC1(TIM4)) {
        LL_TIM_ClearFlag_CC1(TIM4);
        HTD_TIM4_CH1_UP_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC2(TIM4)) {
        LL_TIM_ClearFlag_CC2(TIM4);
        HTD_TIM4_CH2_UP_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC3(TIM4)) {
        LL_TIM_ClearFlag_CC3(TIM4);
        HTD_TIM4_CH3_UP_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC4(TIM4)) {
        LL_TIM_ClearFlag_CC4(TIM4);
        HTD_TIM4_CH4_UP_IRQHandler();
    }
#elif defined(BSP_USING_TIM4_MODE_OCC)
    if (LL_TIM_IsActiveFlag_CC1(TIM4)) {
        LL_TIM_ClearFlag_CC1(TIM4);
        HTD_TIM4_CH1_OCC_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC2(TIM4)) {
        LL_TIM_ClearFlag_CC2(TIM4);
        HTD_TIM4_CH2_OCC_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC3(TIM4)) {
        LL_TIM_ClearFlag_CC3(TIM4);
        HTD_TIM4_CH3_OCC_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC4(TIM4)) {
        LL_TIM_ClearFlag_CC4(TIM4);
        HTD_TIM4_CH4_OCC_IRQHandler();
    }
#elif defined(BSP_USING_TIM4_MODE_PWM)
    if (LL_TIM_IsActiveFlag_UPDATE(TIM4)) {
        LL_TIM_ClearFlag_UPDATE(TIM4);
        HTD_TIM4_PWM_UP_IRQHandler();
    } 
#endif
}
#endif 
#if defined(TIM5)
// @brief 定时器5中断
void TIM5_IRQHandler(void)
{
#if defined(BSP_USING_TIM5_MODE_TIM)
    if (LL_TIM_IsActiveFlag_CC1(TIM5)) {
        LL_TIM_ClearFlag_CC1(TIM5);
        HTD_TIM5_CH1_UP_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC2(TIM5)) {
        LL_TIM_ClearFlag_CC2(TIM5);
        HTD_TIM5_CH2_UP_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC3(TIM5)) {
        LL_TIM_ClearFlag_CC3(TIM5);
        HTD_TIM5_CH3_UP_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC4(TIM5)) {
        LL_TIM_ClearFlag_CC4(TIM5);
        HTD_TIM5_CH4_UP_IRQHandler();
    }
#elif defined(BSP_USING_TIM5_MODE_OCC)
    if (LL_TIM_IsActiveFlag_CC1(TIM5)) {
        LL_TIM_ClearFlag_CC1(TIM5);
        HTD_TIM5_CH1_OCC_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC2(TIM5)) {
        LL_TIM_ClearFlag_CC2(TIM5);
        HTD_TIM5_CH2_OCC_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC3(TIM5)) {
        LL_TIM_ClearFlag_CC3(TIM5);
        HTD_TIM5_CH3_OCC_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC4(TIM5)) {
        LL_TIM_ClearFlag_CC4(TIM5);
        HTD_TIM5_CH4_OCC_IRQHandler();
    }
#elif defined(BSP_USING_TIM5_MODE_PWM)
    if (LL_TIM_IsActiveFlag_UPDATE(TIM5)) {
        LL_TIM_ClearFlag_UPDATE(TIM5);
        HTD_TIM5_PWM_UP_IRQHandler();
    } 
#endif
}
#endif 
#if defined(TIM6)
// @brief 定时器6中断
void TIM6_IRQHandler(void)
{
#if defined(BSP_USING_TIM6_MODE_TIM)
    if (LL_TIM_IsActiveFlag_UPDATE(TIM6)) {
        LL_TIM_ClearFlag_UPDATE(TIM6);
        HTD_TIM6_CH1_UP_IRQHandler();
    }
#endif
}
#endif
#if defined(TIM7)
// @brief 定时器7中断
void TIM7_IRQHandler(void)
{
#if defined(BSP_USING_TIM7_MODE_TIM)
    if (LL_TIM_IsActiveFlag_UPDATE(TIM7)) {
        LL_TIM_ClearFlag_UPDATE(TIM7);
        HTD_TIM7_CH1_UP_IRQHandler();
    }
#endif
}
#endif
#if defined(TIM8)
// @brief 定时器8比较器中断
void TIM8_CC_IRQHandler(void)
{
#if defined(BSP_USING_TIM8_MODE_TIM)
    if (LL_TIM_IsActiveFlag_CC1(TIM8)) {
        LL_TIM_ClearFlag_CC1(TIM8);
        HTD_TIM8_CH1_UP_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC2(TIM8)) {
        LL_TIM_ClearFlag_CC2(TIM8);
        HTD_TIM8_CH2_UP_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC3(TIM8)) {
        LL_TIM_ClearFlag_CC3(TIM8);
        HTD_TIM8_CH3_UP_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC4(TIM8)) {
        LL_TIM_ClearFlag_CC4(TIM8);
        HTD_TIM8_CH4_UP_IRQHandler();
    }
#elif defined(BSP_USING_TIM8_MODE_OCC)
    if (LL_TIM_IsActiveFlag_CC1(TIM8)) {
        LL_TIM_ClearFlag_CC1(TIM8);
        HTD_TIM8_CH1_OCC_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC2(TIM8)) {
        LL_TIM_ClearFlag_CC2(TIM8);
        HTD_TIM8_CH2_OCC_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC3(TIM8)) {
        LL_TIM_ClearFlag_CC3(TIM8);
        HTD_TIM8_CH3_OCC_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC4(TIM8)) {
        LL_TIM_ClearFlag_CC4(TIM8);
        HTD_TIM8_CH4_OCC_IRQHandler();
    }
#elif defined(BSP_USING_TIM8_MODE_PWM)
    if (LL_TIM_IsActiveFlag_CC1(TIM8)) {
        LL_TIM_ClearFlag_CC1(TIM8);
        HTD_TIM8_CH1_PWM_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC2(TIM8)) {
        LL_TIM_ClearFlag_CC2(TIM8);
        HTD_TIM8_CH2_PWM_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC3(TIM8)) {
        LL_TIM_ClearFlag_CC3(TIM8);
        HTD_TIM8_CH3_PWM_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC4(TIM8)) {
        LL_TIM_ClearFlag_CC4(TIM8);
        HTD_TIM8_CH4_PWM_IRQHandler();
    }
#endif
}
// @brief 
void TIM8_IRQHandler(void)
{
#if defined(BSP_USING_TIM8_MODE_PWM)
    if (LL_TIM_IsActiveFlag_UPDATE(TIM8)) {
        LL_TIM_ClearFlag_UPDATE(TIM8);
        HTD_TIM8_PWM_UP_IRQHandler();
    } 
#endif

}
#endif
#if defined(TIM9)
// @brief 定时器9中断
void TIM9_IRQHandler(void)
{
#if defined(BSP_USING_TIM9_MODE_TIM)
    if (LL_TIM_IsActiveFlag_CC1(TIM9)) {
        LL_TIM_ClearFlag_CC1(TIM9);
        HTD_TIM9_CH1_UP_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC2(TIM9)) {
        LL_TIM_ClearFlag_CC2(TIM9);
        HTD_TIM9_CH2_UP_IRQHandler();
    } 
#elif defined(BSP_USING_TIM9_MODE_OCC)
    if (LL_TIM_IsActiveFlag_CC1(TIM9)) {
        LL_TIM_ClearFlag_CC1(TIM9);
        HTD_TIM9_CH1_OCC_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC2(TIM9)) {
        LL_TIM_ClearFlag_CC2(TIM9);
        HTD_TIM9_CH2_OCC_IRQHandler();
    } 
#elif defined(BSP_USING_TIM9_MODE_PWM)
    if (LL_TIM_IsActiveFlag_UPDATE(TIM9)) {
        LL_TIM_ClearFlag_UPDATE(TIM9);
        HTD_TIM9_PWM_UP_IRQHandler();
    } 
#endif
}
#endif

#if defined(TIM10)
// @brief 定时器10中断
void TIM10_IRQHandler(void)
{
#if defined(BSP_USING_TIM10_MODE_TIM)
    if (LL_TIM_IsActiveFlag_CC1(TIM10)) {
        LL_TIM_ClearFlag_CC1(TIM10);
        HTD_TIM10_CH1_UP_IRQHandler();
    } 
#elif defined(BSP_USING_TIM10_MODE_OCC)
    if (LL_TIM_IsActiveFlag_CC1(TIM10)) {
        LL_TIM_ClearFlag_CC1(TIM10);
        HTD_TIM10_CH1_OCC_IRQHandler();
    }
#elif defined(BSP_USING_TIM10_MODE_PWM)
    if (LL_TIM_IsActiveFlag_UPDATE(TIM10)) {
        LL_TIM_ClearFlag_UPDATE(TIM10);
        HTD_TIM10_PWM_UP_IRQHandler();
    } 
#endif
}
#endif
#if defined(TIM11)
// @brief 定时器11中断
void TIM11_IRQHandler(void)
{
#if defined(BSP_USING_TIM11_MODE_TIM)
    if (LL_TIM_IsActiveFlag_CC1(TIM11)) {
        LL_TIM_ClearFlag_CC1(TIM11);
        HTD_TIM11_CH1_UP_IRQHandler();
    } 
#elif defined(BSP_USING_TIM11_MODE_OCC)
    if (LL_TIM_IsActiveFlag_CC1(TIM11)) {
        LL_TIM_ClearFlag_CC1(TIM11);
        HTD_TIM11_CH1_OCC_IRQHandler();
    } 
#elif defined(BSP_USING_TIM11_MODE_PWM)
    if (LL_TIM_IsActiveFlag_UPDATE(TIM11)) {
        LL_TIM_ClearFlag_UPDATE(TIM11);
        HTD_TIM11_PWM_UP_IRQHandler();
    } 
#endif
}
#endif
#if defined(TIM12)
// @brief 定时器12中断
void TIM12_IRQHandler(void)
{
#if defined(BSP_USING_TIM12_MODE_TIM)
    if (LL_TIM_IsActiveFlag_CC1(TIM12)) {
        LL_TIM_ClearFlag_CC1(TIM12);
        HTD_TIM12_CH1_UP_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC2(TIM12)) {
        LL_TIM_ClearFlag_CC2(TIM12);
        HTD_TIM12_CH2_UP_IRQHandler();
    } 
#elif defined(BSP_USING_TIM12_MODE_OCC)
    if (LL_TIM_IsActiveFlag_CC1(TIM12)) {
        LL_TIM_ClearFlag_CC1(TIM12);
        HTD_TIM12_CH1_OCC_IRQHandler();
    } else if (LL_TIM_IsActiveFlag_CC2(TIM12)) {
        LL_TIM_ClearFlag_CC2(TIM12);
        HTD_TIM12_CH2_OCC_IRQHandler();
    } 
#elif defined(BSP_USING_TIM12_MODE_PWM)
    if (LL_TIM_IsActiveFlag_UPDATE(TIM12)) {
        LL_TIM_ClearFlag_UPDATE(TIM12);
        HTD_TIM12_PWM_UP_IRQHandler();
    } 
#endif
}
#endif
#if defined(TIM13)
// @brief 定时器13中断
void TIM13_IRQHandler(void)
{
#if defined(BSP_USING_TIM13_MODE_TIM)
    if (LL_TIM_IsActiveFlag_CC1(TIM13)) {
        LL_TIM_ClearFlag_CC1(TIM13);
        HTD_TIM13_CH1_UP_IRQHandler();
    } 
#elif defined(BSP_USING_TIM13_MODE_OCC)
    if (LL_TIM_IsActiveFlag_CC1(TIM13)) {
        LL_TIM_ClearFlag_CC1(TIM13);
        HTD_TIM13_CH1_OCC_IRQHandler();
    } 
#elif defined(BSP_USING_TIM13_MODE_PWM)
    if (LL_TIM_IsActiveFlag_UPDATE(TIM13)) {
        LL_TIM_ClearFlag_UPDATE(TIM13);
        HTD_TIM13_PWM_UP_IRQHandler();
    } 
#endif
}
#endif
#if defined(TIM14)
// @brief 定时器14中断
void TIM14_IRQHandler(void)
{
#if defined(BSP_USING_TIM14_MODE_TIM)
    if (LL_TIM_IsActiveFlag_CC1(TIM14)) {
        LL_TIM_ClearFlag_CC1(TIM14);
        HTD_TIM14_CH1_UP_IRQHandler();
    } 
#elif defined(BSP_USING_TIM14_MODE_OCC)
    if (LL_TIM_IsActiveFlag_CC1(TIM14)) {
        LL_TIM_ClearFlag_CC1(TIM14);
        HTD_TIM14_CH1_OCC_IRQHandler();
    } 
#elif defined(BSP_USING_TIM14_MODE_PWM)
    if (LL_TIM_IsActiveFlag_UPDATE(TIM14)) {
        LL_TIM_ClearFlag_UPDATE(TIM14);
        HTD_TIM14_PWM_UP_IRQHandler();
    } 
#endif
}
#endif



//////////////////////////////////////////////////////////////////////
#if defined(ADC1) || defined(ADC2)
// @brief ADC1 和 ADC2 中断
void ADC1_2_IRQHandler(void)
{
#if defined(BSP_USING_ADC1)
    if (LL_ADC_IsActiveFlag_EOS(ADC1) || LL_ADC_IsActiveFlag_AWD1(ADC1)) {
        HTD_ADC1_IRQHandler();
    }
#endif
#if defined(BSP_USING_ADC2)
    if (LL_ADC_IsActiveFlag_EOS(ADC2) || LL_ADC_IsActiveFlag_AWD1(ADC2)) {
        HTD_ADC2_IRQHandler();
    }
#endif
}
#endif
#if defined(ADC3)
void ADC3_IRQHandler(void)
{
#if defined(BSP_USING_ADC3)
    if (LL_ADC_IsActiveFlag_EOS(ADC3) || LL_ADC_IsActiveFlag_AWD1(ADC3)) {
        HTD_ADC3_IRQHandler();
    }
#endif
}
#endif

