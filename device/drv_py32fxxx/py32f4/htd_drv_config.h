// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_DRV_CONFIG_PY32F4XX_H_
#define _HTD_DRV_CONFIG_PY32F4XX_H_

#include "htd_drv_gpio.h"

#ifdef __cplusplus
extern "C" {
#endif


//////////////////////////////////////////////////////////////////////
// 查看芯片手册 <端口n 复用功能映射表>
#if defined(SOC_SERIES_PY32F403XX)
    #define HTD_I2C1_SCL_AF(pin_num)        LL_GPIO_AF1_I2C1
    #define HTD_I2C1_SDA_AF(pin_num)        LL_GPIO_AF1_I2C1
    
    #define HTD_I2C2_SCL_AF(pin_num)        LL_GPIO_AF1_I2C2
    #define HTD_I2C2_SDA_AF(pin_num)        LL_GPIO_AF1_I2C2

    #define HTD_SPI1_SCK_AF(pin_num)        ((pin_num == PIN_NUM_GET(C, 10)) ? LL_GPIO_AF14_SPI1 : LL_GPIO_AF3_SPI1)
    #define HTD_SPI1_MOSI_AF(pin_num)       ((pin_num == PIN_NUM_GET(C, 12)) ? LL_GPIO_AF14_SPI1 : LL_GPIO_AF3_SPI1)
    #define HTD_SPI1_MISO_AF(pin_num)       LL_GPIO_AF3_SPI1
    
    #define HTD_SPI2_SCK_AF(pin_num)        LL_GPIO_AF3_SPI2
    #define HTD_SPI2_MOSI_AF(pin_num)       LL_GPIO_AF3_SPI2
    #define HTD_SPI2_MISO_AF(pin_num)       LL_GPIO_AF3_SPI2
    
    #define HTD_SPI3_SCK_AF(pin_num)        ((pin_num == PIN_NUM_GET(B, 0)) ? LL_GPIO_AF14_SPI3 : LL_GPIO_AF2_SPI3)
    #define HTD_SPI3_MOSI_AF(pin_num)       LL_GPIO_AF2_SPI3
    #define HTD_SPI3_MISO_AF(pin_num)       LL_GPIO_AF2_SPI3

    #define HTD_UART1_RX_AF(pin_num)        LL_GPIO_AF2_USART1
    #define HTD_UART1_TX_AF(pin_num)        LL_GPIO_AF2_USART1

    #define HTD_UART2_RX_AF(pin_num)        LL_GPIO_AF2_USART2
    #define HTD_UART2_TX_AF(pin_num)        LL_GPIO_AF2_USART2

    #define HTD_UART3_RX_AF(pin_num)        LL_GPIO_AF2_USART3
    #define HTD_UART3_TX_AF(pin_num)        LL_GPIO_AF2_USART3

    #define HTD_UART4_RX_AF(pin_num)        LL_GPIO_AF1_USART4
    #define HTD_UART4_TX_AF(pin_num)        LL_GPIO_AF1_USART4

    #define HTD_UART5_RX_AF(pin_num)        LL_GPIO_AF1_USART5
    #define HTD_UART5_TX_AF(pin_num)        LL_GPIO_AF1_USART5

    #define HTD_TIM1_CH1_AF(pin_num)        LL_GPIO_AF4_TIM1
    #define HTD_TIM1_CH2_AF(pin_num)        LL_GPIO_AF4_TIM1
    #define HTD_TIM1_CH3_AF(pin_num)        LL_GPIO_AF4_TIM1
    #define HTD_TIM1_CH4_AF(pin_num)        LL_GPIO_AF4_TIM1
#endif


//////////////////////////////////////////////////////////////////////
// UART1_TX/UART1_RX
#if defined(DMA_CHANNEL_MAP_USART1_WR)
    #define UART1_TX_DMA_REQUEST            DMA_CHANNEL_MAP_USART1_WR
    #define UART1_TX_DMA_INSTANCE           UART1_TX_DMA_IRQHandler
#endif
#if defined(DMA_CHANNEL_MAP_USART1_RD)
    #define UART1_RX_DMA_REQUEST            DMA_CHANNEL_MAP_USART1_RD
    #define UART1_RX_DMA_INSTANCE           UART1_RX_DMA_IRQHandler
#endif
// UART2_TX/UART2_RX
#if defined(DMA_CHANNEL_MAP_USART2_WR)
    #define UART2_TX_DMA_REQUEST            DMA_CHANNEL_MAP_USART2_WR
    #define UART2_TX_DMA_INSTANCE           UART2_TX_DMA_IRQHandler
#endif
#if defined(DMA_CHANNEL_MAP_USART2_RD)
    #define UART2_RX_DMA_REQUEST            DMA_CHANNEL_MAP_USART2_RD
    #define UART2_RX_DMA_INSTANCE           UART2_RX_DMA_IRQHandler
#endif
// UART3_TX/UART3_RX
#if defined(DMA_CHANNEL_MAP_USART3_WR)
    #define UART3_TX_DMA_REQUEST            DMA_CHANNEL_MAP_USART3_WR
    #define UART3_TX_DMA_INSTANCE           UART3_TX_DMA_IRQHandler
#endif
#if defined(DMA_CHANNEL_MAP_USART3_RD)
    #define UART3_RX_DMA_REQUEST            DMA_CHANNEL_MAP_USART3_RD
    #define UART3_RX_DMA_INSTANCE           UART3_RX_DMA_IRQHandler
#endif
// UART4_TX/UART4_RX
#if defined(DMA_CHANNEL_MAP_USART4_WR)
    #define UART4_TX_DMA_REQUEST            DMA_CHANNEL_MAP_USART4_WR
    #define UART4_TX_DMA_INSTANCE           UART4_TX_DMA_IRQHandler
#endif
#if defined(DMA_CHANNEL_MAP_USART4_RD)
    #define UART4_RX_DMA_REQUEST            DMA_CHANNEL_MAP_USART4_RD
    #define UART4_RX_DMA_INSTANCE           UART4_RX_DMA_IRQHandler
#endif
// UART5_TX/UART5_RX
#if defined(DMA_CHANNEL_MAP_USART5_WR)
    #define UART5_TX_DMA_REQUEST            DMA_CHANNEL_MAP_USART5_WR
    #define UART5_TX_DMA_INSTANCE           UART5_TX_DMA_IRQHandler
#endif
#if defined(DMA_CHANNEL_MAP_USART5_RD)
    #define UART5_RX_DMA_REQUEST            DMA_CHANNEL_MAP_USART5_RD
    #define UART5_RX_DMA_INSTANCE           UART5_RX_DMA_IRQHandler
#endif


// SPIM1_TX/SPIM1_RX
#if defined(DMA_CHANNEL_MAP_SPI1_WR)
    #define SPIM1_TX_DMA_REQUEST            DMA_CHANNEL_MAP_SPI1_WR
    #define SPIM1_TX_DMA_INSTANCE           SPIM1_TX_DMA_IRQHandler
#endif
#if defined(DMA_CHANNEL_MAP_SPI1_RD)
    #define SPIM1_RX_DMA_REQUEST            DMA_CHANNEL_MAP_SPI1_RD
    #define SPIM1_RX_DMA_INSTANCE           SPIM1_RX_DMA_IRQHandler
#endif
// SPIM2_TX/SPIM2_RX
#if defined(DMA_CHANNEL_MAP_SPI2_WR)
    #define SPIM2_TX_DMA_REQUEST            DMA_CHANNEL_MAP_SPI2_WR
    #define SPIM2_TX_DMA_INSTANCE           SPIM2_TX_DMA_IRQHandler
#endif
#if defined(DMA_CHANNEL_MAP_SPI2_RD)
    #define SPIM2_RX_DMA_REQUEST            DMA_CHANNEL_MAP_SPI2_RD
    #define SPIM2_RX_DMA_INSTANCE           SPIM2_RX_DMA_IRQHandler
#endif
// SPIM3_TX/SPIM3_RX
#if defined(DMA_CHANNEL_MAP_SPI3_WR)
    #define SPIM3_TX_DMA_REQUEST            DMA_CHANNEL_MAP_SPI3_WR
    #define SPIM3_TX_DMA_INSTANCE           SPIM3_TX_DMA_IRQHandler
#endif
#if defined(DMA_CHANNEL_MAP_SPI3_RD)
    #define SPIM3_RX_DMA_REQUEST            DMA_CHANNEL_MAP_SPI3_RD
    #define SPIM3_RX_DMA_INSTANCE           SPIM3_RX_DMA_IRQHandler
#endif
// SPIM4_TX/SPIM4_RX
#if defined(DMA_CHANNEL_MAP_SPI4_WR)
    #define SPIM4_TX_DMA_REQUEST            DMA_CHANNEL_MAP_SPI4_WR
    #define SPIM4_TX_DMA_INSTANCE           SPIM4_TX_DMA_IRQHandler
#endif
#if defined(DMA_CHANNEL_MAP_SPI4_RD)
    #define SPIM4_RX_DMA_REQUEST            DMA_CHANNEL_MAP_SPI4_RD
    #define SPIM4_RX_DMA_INSTANCE           SPIM4_RX_DMA_IRQHandler
#endif



//////////////////////////////////////////////////////////////////////
void HTD_ADC1_IRQHandler(void);
void HTD_ADC2_IRQHandler(void);
void HTD_ADC3_IRQHandler(void);





//////////////////////////////////////////////////////////////////////
#if defined(TIM1)
    void HTD_TIM1_CH1_UP_IRQHandler(void);
    void HTD_TIM1_CH2_UP_IRQHandler(void);
    void HTD_TIM1_CH3_UP_IRQHandler(void);
    void HTD_TIM1_CH4_UP_IRQHandler(void);
    void HTD_TIM1_CH1_OCC_IRQHandler(void);
    void HTD_TIM1_CH2_OCC_IRQHandler(void);
    void HTD_TIM1_CH3_OCC_IRQHandler(void);
    void HTD_TIM1_CH4_OCC_IRQHandler(void);
    void HTD_TIM1_PWM_UP_IRQHandler(void);
    #define HTD_TIM1_UP_IRQn            TIM1_CC_IRQn
    #define HTD_TIM1_CC_IRQn            TIM1_CC_IRQn
    #define HTD_TIM1_CH_FLAG            (__BIT(0)|__BIT(1)|__BIT(2)|__BIT(3))
#endif
#if defined(TIM2)
    void HTD_TIM2_CH1_UP_IRQHandler(void);
    void HTD_TIM2_CH2_UP_IRQHandler(void);
    void HTD_TIM2_CH3_UP_IRQHandler(void);
    void HTD_TIM2_CH4_UP_IRQHandler(void);
    void HTD_TIM2_CH1_OCC_IRQHandler(void);
    void HTD_TIM2_CH2_OCC_IRQHandler(void);
    void HTD_TIM2_CH3_OCC_IRQHandler(void);
    void HTD_TIM2_CH4_OCC_IRQHandler(void);
    void HTD_TIM2_PWM_UP_IRQHandler(void);
    #define HTD_TIM2_UP_IRQn            TIM2_IRQn
    #define HTD_TIM2_CC_IRQn            TIM2_IRQn
    #define HTD_TIM2_CH_FLAG            (__BIT(0)|__BIT(1)|__BIT(2)|__BIT(3))
#endif
#if defined(TIM3)
    void HTD_TIM3_CH1_UP_IRQHandler(void);
    void HTD_TIM3_CH2_UP_IRQHandler(void);
    void HTD_TIM3_CH3_UP_IRQHandler(void);
    void HTD_TIM3_CH4_UP_IRQHandler(void);
    void HTD_TIM3_CH1_OCC_IRQHandler(void);
    void HTD_TIM3_CH2_OCC_IRQHandler(void);
    void HTD_TIM3_CH3_OCC_IRQHandler(void);
    void HTD_TIM3_CH4_OCC_IRQHandler(void);
    void HTD_TIM3_PWM_UP_IRQHandler(void);
    #define HTD_TIM3_UP_IRQn            TIM3_IRQn
    #define HTD_TIM3_CC_IRQn            TIM3_IRQn
    #define HTD_TIM3_CH_FLAG            (__BIT(0)|__BIT(1)|__BIT(2)|__BIT(3))
#endif
#if defined(TIM4)
    void HTD_TIM4_CH1_UP_IRQHandler(void);
    void HTD_TIM4_CH2_UP_IRQHandler(void);
    void HTD_TIM4_CH3_UP_IRQHandler(void);
    void HTD_TIM4_CH4_UP_IRQHandler(void);
    void HTD_TIM4_CH1_OCC_IRQHandler(void);
    void HTD_TIM4_CH2_OCC_IRQHandler(void);
    void HTD_TIM4_CH3_OCC_IRQHandler(void);
    void HTD_TIM4_CH4_OCC_IRQHandler(void);
    void HTD_TIM4_PWM_UP_IRQHandler(void);
    #define HTD_TIM4_UP_IRQn            TIM4_IRQn
    #define HTD_TIM4_CC_IRQn            TIM4_IRQn
    #define HTD_TIM4_CH_FLAG            (__BIT(0)|__BIT(1)|__BIT(2)|__BIT(3))
#endif
#if defined(TIM5)
    void HTD_TIM5_CH1_UP_IRQHandler(void);
    void HTD_TIM5_CH2_UP_IRQHandler(void);
    void HTD_TIM5_CH3_UP_IRQHandler(void);
    void HTD_TIM5_CH4_UP_IRQHandler(void);
    void HTD_TIM5_CH1_OCC_IRQHandler(void);
    void HTD_TIM5_CH2_OCC_IRQHandler(void);
    void HTD_TIM5_CH3_OCC_IRQHandler(void);
    void HTD_TIM5_CH4_OCC_IRQHandler(void);
    void HTD_TIM5_PWM_UP_IRQHandler(void);
    #define HTD_TIM5_UP_IRQn            TIM5_IRQn
    #define HTD_TIM5_CC_IRQn            TIM5_IRQn
    #define HTD_TIM5_CH_FLAG            (__BIT(0)|__BIT(1)|__BIT(2)|__BIT(3))
#endif
#if defined(TIM6)
    void HTD_TIM6_CH1_UP_IRQHandler(void);
    void HTD_TIM6_CH2_UP_IRQHandler(void);
    void HTD_TIM6_CH3_UP_IRQHandler(void);
    void HTD_TIM6_CH4_UP_IRQHandler(void);
    void HTD_TIM6_CH1_OCC_IRQHandler(void);
    void HTD_TIM6_CH2_OCC_IRQHandler(void);
    void HTD_TIM6_CH3_OCC_IRQHandler(void);
    void HTD_TIM6_CH4_OCC_IRQHandler(void);
    void HTD_TIM6_PWM_UP_IRQHandler(void);
    #define HTD_TIM6_UP_IRQn            TIM6_IRQn
    #define HTD_TIM6_CC_IRQn            TIM6_IRQn
    #define HTD_TIM6_CH_FLAG            (0)
#endif
#if defined(TIM7)
    void HTD_TIM7_CH1_UP_IRQHandler(void);
    void HTD_TIM7_CH2_UP_IRQHandler(void);
    void HTD_TIM7_CH3_UP_IRQHandler(void);
    void HTD_TIM7_CH4_UP_IRQHandler(void);
    void HTD_TIM7_CH1_OCC_IRQHandler(void);
    void HTD_TIM7_CH2_OCC_IRQHandler(void);
    void HTD_TIM7_CH3_OCC_IRQHandler(void);
    void HTD_TIM7_CH4_OCC_IRQHandler(void);
    void HTD_TIM7_PWM_UP_IRQHandler(void);
    #define HTD_TIM7_UP_IRQn            TIM7_IRQn
    #define HTD_TIM7_CC_IRQn            TIM7_IRQn
    #define HTD_TIM7_CH_FLAG            (0)
#endif
#if defined(TIM8)
    void HTD_TIM8_CH1_UP_IRQHandler(void);
    void HTD_TIM8_CH2_UP_IRQHandler(void);
    void HTD_TIM8_CH3_UP_IRQHandler(void);
    void HTD_TIM8_CH4_UP_IRQHandler(void);
    void HTD_TIM8_CH1_OCC_IRQHandler(void);
    void HTD_TIM8_CH2_OCC_IRQHandler(void);
    void HTD_TIM8_CH3_OCC_IRQHandler(void);
    void HTD_TIM8_CH4_OCC_IRQHandler(void);
    void HTD_TIM8_PWM_UP_IRQHandler(void);
    #define HTD_TIM8_UP_IRQn            TIM8_CC_IRQn
    #define HTD_TIM8_CC_IRQn            TIM8_CC_IRQn
    #define HTD_TIM8_CH_FLAG            (__BIT(0)|__BIT(1)|__BIT(2)|__BIT(3))
#endif
#if defined(TIM9)
    void HTD_TIM9_CH1_UP_IRQHandler(void);
    void HTD_TIM9_CH2_UP_IRQHandler(void);
    void HTD_TIM9_CH3_UP_IRQHandler(void);
    void HTD_TIM9_CH4_UP_IRQHandler(void);
    void HTD_TIM9_CH1_OCC_IRQHandler(void);
    void HTD_TIM9_CH2_OCC_IRQHandler(void);
    void HTD_TIM9_CH3_OCC_IRQHandler(void);
    void HTD_TIM9_CH4_OCC_IRQHandler(void);
    void HTD_TIM9_PWM_UP_IRQHandler(void);
    #define HTD_TIM9_UP_IRQn            TIM9_IRQn
    #define HTD_TIM9_CC_IRQn            TIM9_IRQn
    #define HTD_TIM9_CH_FLAG            (__BIT(0)|__BIT(1))
#endif
#if defined(TIM10)
    void HTD_TIM10_CH1_UP_IRQHandler(void);
    void HTD_TIM10_CH2_UP_IRQHandler(void);
    void HTD_TIM10_CH3_UP_IRQHandler(void);
    void HTD_TIM10_CH4_UP_IRQHandler(void);
    void HTD_TIM10_CH1_OCC_IRQHandler(void);
    void HTD_TIM10_CH2_OCC_IRQHandler(void);
    void HTD_TIM10_CH3_OCC_IRQHandler(void);
    void HTD_TIM10_CH4_OCC_IRQHandler(void);
    void HTD_TIM10_PWM_UP_IRQHandler(void);
    #define HTD_TIM10_UP_IRQn            TIM10_IRQn
    #define HTD_TIM10_CC_IRQn            TIM10_IRQn
    #define HTD_TIM10_CH_FLAG            (__BIT(0))
#endif
#if defined(TIM11)
    void HTD_TIM11_CH1_UP_IRQHandler(void);
    void HTD_TIM11_CH2_UP_IRQHandler(void);
    void HTD_TIM11_CH3_UP_IRQHandler(void);
    void HTD_TIM11_CH4_UP_IRQHandler(void);
    void HTD_TIM11_CH1_OCC_IRQHandler(void);
    void HTD_TIM11_CH2_OCC_IRQHandler(void);
    void HTD_TIM11_CH3_OCC_IRQHandler(void);
    void HTD_TIM11_CH4_OCC_IRQHandler(void);
    void HTD_TIM11_PWM_UP_IRQHandler(void);
    #define HTD_TIM11_UP_IRQn            TIM11_IRQn
    #define HTD_TIM11_CC_IRQn            TIM11_IRQn
    #define HTD_TIM11_CH_FLAG            (__BIT(0))
#endif
#if defined(TIM12)
    void HTD_TIM12_CH1_UP_IRQHandler(void);
    void HTD_TIM12_CH2_UP_IRQHandler(void);
    void HTD_TIM12_CH3_UP_IRQHandler(void);
    void HTD_TIM12_CH4_UP_IRQHandler(void);
    void HTD_TIM12_CH1_OCC_IRQHandler(void);
    void HTD_TIM12_CH2_OCC_IRQHandler(void);
    void HTD_TIM12_CH3_OCC_IRQHandler(void);
    void HTD_TIM12_CH4_OCC_IRQHandler(void);
    void HTD_TIM12_PWM_UP_IRQHandler(void);
    #define HTD_TIM12_UP_IRQn            TIM12_IRQn
    #define HTD_TIM12_CC_IRQn            TIM12_IRQn
    #define HTD_TIM12_CH_FLAG            (__BIT(0)|__BIT(1))
#endif
#if defined(TIM13)
    void HTD_TIM13_CH1_UP_IRQHandler(void);
    void HTD_TIM13_CH2_UP_IRQHandler(void);
    void HTD_TIM13_CH3_UP_IRQHandler(void);
    void HTD_TIM13_CH4_UP_IRQHandler(void);
    void HTD_TIM13_CH1_OCC_IRQHandler(void);
    void HTD_TIM13_CH2_OCC_IRQHandler(void);
    void HTD_TIM13_CH3_OCC_IRQHandler(void);
    void HTD_TIM13_CH4_OCC_IRQHandler(void);
    void HTD_TIM13_PWM_UP_IRQHandler(void);
    #define HTD_TIM13_UP_IRQn            TIM13_IRQn
    #define HTD_TIM13_CC_IRQn            TIM13_IRQn
    #define HTD_TIM13_CH_FLAG            (__BIT(0))
#endif
#if defined(TIM14)
    void HTD_TIM14_CH1_UP_IRQHandler(void);
    void HTD_TIM14_CH2_UP_IRQHandler(void);
    void HTD_TIM14_CH3_UP_IRQHandler(void);
    void HTD_TIM14_CH4_UP_IRQHandler(void);
    void HTD_TIM14_CH1_OCC_IRQHandler(void);
    void HTD_TIM14_CH2_OCC_IRQHandler(void);
    void HTD_TIM14_CH3_OCC_IRQHandler(void);
    void HTD_TIM14_CH4_OCC_IRQHandler(void);
    void HTD_TIM14_PWM_UP_IRQHandler(void);
    #define HTD_TIM14_UP_IRQn            TIM14_IRQn
    #define HTD_TIM14_CC_IRQn            TIM14_IRQn
    #define HTD_TIM14_CH_FLAG            (__BIT(0))
#endif




#ifdef __cplusplus
}
#endif
#endif /*_HTD_DRV_CONFIG_PY32F4XX_H_ */

