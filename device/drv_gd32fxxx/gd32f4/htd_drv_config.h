// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_DRV_CONFIG_H_
#define _HTD_DRV_CONFIG_H_

#include "htd_drv_gpio.h"

#ifdef __cplusplus
extern "C" {
#endif




//////////////////////////////////////////////////////////////////////
#ifndef USART_STAT
    #define USART_STAT                      USART_STAT0
#endif




//////////////////////////////////////////////////////////////////////
#ifdef BSP_SPIM0_USING_DMA
    #define BSP_SPIM0_TX_USING_DMA          1
    #define BSP_SPIM0_RX_USING_DMA          1
#endif
#ifdef BSP_SPIM1_USING_DMA
    #define BSP_SPIM1_TX_USING_DMA          1
    #define BSP_SPIM1_RX_USING_DMA          1
#endif
#ifdef BSP_SPIM2_USING_DMA
    #define BSP_SPIM2_TX_USING_DMA          1
    #define BSP_SPIM2_RX_USING_DMA          1
#endif
#ifdef BSP_SPIM3_USING_DMA
    #define BSP_SPIM3_TX_USING_DMA          1
    #define BSP_SPIM3_RX_USING_DMA          1
#endif
#ifdef BSP_SPIM4_USING_DMA
    #define BSP_SPIM4_TX_USING_DMA          1
    #define BSP_SPIM4_RX_USING_DMA          1
#endif
#ifdef BSP_SPIM5_USING_DMA
    #define BSP_SPIM5_TX_USING_DMA          1
    #define BSP_SPIM5_RX_USING_DMA          1
#endif
#ifdef BSP_SPIM6_USING_DMA
    #define BSP_SPIM6_TX_USING_DMA          1
    #define BSP_SPIM6_RX_USING_DMA          1
#endif



//////////////////////////////////////////////////////////////////////
#define BSP_DMA_USE_REQUEST                 1

// DMA0-Ch0: SPI2_RX/I2C0_RX/UART4_RX/UART7_TX/I2S2_ADD_RX/TIMER3_CH0/TIMER4_CH2/TIMER4_UP
#if defined(BSP_SPIM2_RX_USING_DMA) && !defined(SPIM2_RX_DMA_INSTANCE)
    #define SPIM2_RX_DMA_INSTANCE           (DMA0 + DMA_CH0)
    #define SPIM2_RX_DMA_IRQHandler         DMA0_Channel0_IRQHandler
    #define SPIM2_RX_DMA_REQUEST            DMA_SUBPERI0
#elif defined(BSP_UART4_RX_USING_DMA) && !defined(UART4_RX_DMA_INSTANCE)
    #define UART4_RX_DMA_INSTANCE           (DMA0 + DMA_CH0)
    #define UART4_RX_DMA_IRQHandler         DMA0_Channel0_IRQHandler
    #define UART4_RX_DMA_REQUEST            DMA_SUBPERI4
#elif defined(BSP_UART7_TX_USING_DMA) && !defined(UART7_TX_DMA_INSTANCE)
    #define UART7_TX_DMA_INSTANCE           (DMA0 + DMA_CH0)
    #define UART7_TX_DMA_IRQHandler         DMA0_Channel0_IRQHandler
    #define UART7_TX_DMA_REQUEST            DMA_SUBPERI5
#endif

// DMA0-CH1(USART2_RX/UART6_TX/TIMER1_CH2/TIMER1_UP/TIMER4_CH3/TIMER4_TG/TIMER5_UP)
#if defined(BSP_UART2_RX_USING_DMA) && !defined(UART2_RX_DMA_INSTANCE)
    #define UART2_RX_DMA_INSTANCE           (DMA0 + DMA_CH1)
    #define UART2_RX_DMA_IRQHandler         DMA0_Channel1_IRQHandler
    #define UART2_RX_DMA_REQUEST            DMA_SUBPERI4
#elif defined(BSP_UART6_TX_USING_DMA) && !defined(UART6_TX_DMA_INSTANCE)
    #define UART6_TX_DMA_INSTANCE           (DMA0 + DMA_CH1)
    #define UART6_TX_DMA_IRQHandler         DMA0_Channel1_IRQHandler
    #define UART6_TX_DMA_REQUEST            DMA_SUBPERI5
#endif

// DMA0-CH2(SPI2_RX/TIMER6_UP/I2S2_ADD_RX/I2C2_RX/UART3_RX/TIMER2_CH3/TIMER2_UP/TIMER4_CH0/I2C1_RX 
#if defined(BSP_SPIM2_RX_USING_DMA) && !defined(SPIM2_RX_DMA_INSTANCE)
    #define SPIM2_RX_DMA_INSTANCE           (DMA0 + DMA_CH2)
    #define SPIM2_RX_DMA_IRQHandler         DMA0_Channel2_IRQHandler
    #define SPIM2_RX_DMA_REQUEST            DMA_SUBPERI0
#elif defined(BSP_UART3_RX_USING_DMA) && !defined(UART3_RX_DMA_INSTANCE)
    #define UART3_RX_DMA_INSTANCE           (DMA0 + DMA_CH2)
    #define UART3_RX_DMA_IRQHandler         DMA0_Channel2_IRQHandler
    #define UART3_RX_DMA_REQUEST            DMA_SUBPERI4
#endif

// DMA0-CH3(SPI1_RX/TIMER3_CH1/I2S1_ADD_RX/USART2_TX/UART6_RX/TIMER4_CH3/TIMER4_TG/I2C1_RX)
#if defined(BSP_SPIM1_RX_USING_DMA) && !defined(SPIM1_RX_DMA_INSTANCE)
    #define SPIM1_RX_DMA_INSTANCE           (DMA0 + DMA_CH3)
    #define SPIM1_RX_DMA_IRQHandler         DMA0_Channel3_IRQHandler
    #define SPIM1_RX_DMA_REQUEST            DMA_SUBPERI0
#elif defined(BSP_UART2_TX_USING_DMA) && !defined(UART2_TX_DMA_INSTANCE)
    #define UART2_TX_DMA_INSTANCE           (DMA0 + DMA_CH3)
    #define UART2_TX_DMA_IRQHandler         DMA0_Channel3_IRQHandler
    #define UART2_TX_DMA_REQUEST            DMA_SUBPERI4
#elif defined(BSP_UART6_RX_USING_DMA) && !defined(UART6_RX_DMA_INSTANCE)
    #define UART6_RX_DMA_INSTANCE           (DMA0 + DMA_CH3)
    #define UART6_RX_DMA_IRQHandler         DMA0_Channel3_IRQHandler
    #define UART6_RX_DMA_REQUEST            DMA_SUBPERI5
#endif

// DMA0-CH4(SPI1_TX/TIMER6_UP/I2S1_ADD_TX/I2C2_TX/USART2_TX/USART3_TX/I2C1_RX/TIMER2_CH0/TIMER2_TG/TIMER4_CH1)
#if defined(BSP_SPIM1_TX_USING_DMA) && !defined(SPIM0_TX_DMA_INSTANCE)
    #define SPIM1_TX_DMA_INSTANCE           (DMA0 + DMA_CH4)
    #define SPIM1_TX_DMA_IRQHandler         DMA0_Channel4_IRQHandler
    #define SPIM1_TX_DMA_REQUEST            DMA_SUBPERI0
#elif defined(BSP_UART2_TX_USING_DMA) && !defined(UART2_TX_DMA_INSTANCE)
    #define UART2_TX_DMA_INSTANCE           (DMA0 + DMA_CH4)
    #define UART2_TX_DMA_IRQHandler         DMA0_Channel4_IRQHandler
    #define UART2_TX_DMA_REQUEST            DMA_SUBPERI7
#elif defined(BSP_UART3_TX_USING_DMA) && !defined(UART3_TX_DMA_INSTANCE)
    #define UART3_TX_DMA_INSTANCE           (DMA0 + DMA_CH4)
    #define UART3_TX_DMA_IRQHandler         DMA0_Channel4_IRQHandler
    #define UART3_TX_DMA_REQUEST            DMA_SUBPERI4
#endif

// DMA0-CH5(SPI2_TX/I2C0_RX/I2S2_ADD_TX/TIMER1_CH0/UART1_RX/TIMER2_CH1/DAC0)
#if defined(BSP_SPIM2_TX_USING_DMA) && !defined(SPIM2_TX_DMA_INSTANCE)
    #define SPIM2_TX_DMA_INSTANCE           (DMA0 + DMA_CH5)
    #define SPIM2_TX_DMA_IRQHandler         DMA0_Channel5_IRQHandler
    #define SPIM2_TX_DMA_REQUEST            DMA_SUBPERI0
#elif defined(BSP_UART1_RX_USING_DMA) && !defined(UART1_RX_DMA_INSTANCE)
    #define UART1_RX_DMA_INSTANCE           (DMA0 + DMA_CH5)
    #define UART1_RX_DMA_IRQHandler         DMA0_Channel5_IRQHandler
    #define UART1_RX_DMA_REQUEST            DMA_SUBPERI4
#endif

// DMA0-CH6(USART1_TX/UART7_RX/I2C0_TX/TIMER1_CH1/TIMER1_CH3/TIMER3_UP/TIMER4_UP/DAC1)
#if defined(BSP_UART1_TX_USING_DMA) && !defined(UART1_TX_DMA_INSTANCE)
    #define UART1_TX_DMA_INSTANCE           (DMA0 + DMA_CH6)
    #define UART1_TX_DMA_IRQHandler         DMA0_Channel6_IRQHandler
    #define UART1_TX_DMA_REQUEST            DMA_SUBPERI4
#elif defined(BSP_UART7_RX_USING_DMA) && !defined(UART7_RX_DMA_INSTANCE)
    #define UART7_RX_DMA_INSTANCE           (DMA0 + DMA_CH6)
    #define UART7_RX_DMA_IRQHandler         DMA0_Channel6_IRQHandler
    #define UART7_RX_DMA_REQUEST            DMA_SUBPERI5
#endif

// DMA0-CH7(SPI2_TX/I2C0_TX/TIMER3_CH2/TIMER1_UP/TIMER1_CH3/UART4_TX/TIMER2_CH2/I2C1_TX)
#if defined(BSP_SPIM2_TX_USING_DMA) && !defined(SPIM2_TX_DMA_INSTANCE)
    #define SPIM2_TX_DMA_INSTANCE           (DMA0 + DMA_CH7)
    #define SPIM2_TX_DMA_IRQHandler         DMA0_Channel7_IRQHandler
    #define SPIM2_TX_DMA_REQUEST            DMA_SUBPERI0
#elif defined(BSP_UART4_TX_USING_DMA) && !defined(UART4_TX_DMA_INSTANCE)
    #define UART4_TX_DMA_INSTANCE           (DMA0 + DMA_CH7)
    #define UART4_TX_DMA_IRQHandler         DMA0_Channel7_IRQHandler
    #define UART4_TX_DMA_REQUEST            DMA_SUBPERI4
#endif

// DMA1-CH0(ADC0/ADC2/SPI0_RX/SPI3_RX/TIMER0_TG)
#if defined(BSP_SPIM0_RX_USING_DMA) && !defined(SPIM0_RX_DMA_INSTANCE)
    #define SPIM0_RX_DMA_INSTANCE           (DMA1 + DMA_CH0)
    #define SPIM0_RX_DMA_IRQHandler         DMA1_Channel0_IRQHandler
    #define SPIM0_RX_DMA_REQUEST            DMA_SUBPERI3
#elif defined(BSP_SPIM3_RX_USING_DMA) && !defined(SPIM3_RX_DMA_INSTANCE)
    #define SPIM3_RX_DMA_INSTANCE           (DMA1 + DMA_CH0)
    #define SPIM3_RX_DMA_IRQHandler         DMA1_Channel0_IRQHandler
    #define SPIM3_RX_DMA_REQUEST            DMA_SUBPERI4
#endif

// DMA1-CH1(DCI/ADC2/SPI3_TX/UART5_RX/TIMER0_CH0/TIMER7_UP)
#if defined(BSP_SPIM3_TX_USING_DMA) && !defined(SPIM3_TX_DMA_INSTANCE)
    #define SPIM3_TX_DMA_INSTANCE           (DMA1 + DMA_CH1)
    #define SPIM3_TX_DMA_IRQHandler         DMA1_Channel1_IRQHandler
    #define SPIM3_TX_DMA_REQUEST            DMA_SUBPERI4
#elif defined(BSP_UART5_RX_USING_DMA) && !defined(UART5_RX_DMA_INSTANCE)
    #define UART5_RX_DMA_INSTANCE           (DMA1 + DMA_CH1)
    #define UART5_RX_DMA_IRQHandler         DMA1_Channel1_IRQHandler
    #define UART5_RX_DMA_REQUEST            DMA_SUBPERI5
#endif

// DMA1-CH2(ADC1/SPI0_RX/UART0_RX/UART5_RX/TIMER7_CH0/TIMER7_CH1/TIMER7_CH2/TIMER0_CH1/TIMER7_CH0)
#if defined(BSP_SPIM0_RX_USING_DMA) && !defined(SPIM0_RX_DMA_INSTANCE)
    #define SPIM0_RX_DMA_INSTANCE           (DMA1 + DMA_CH2)
    #define SPIM0_RX_DMA_IRQHandler         DMA1_Channel2_IRQHandler
    #define SPIM0_RX_DMA_REQUEST            DMA_SUBPERI3
#elif defined(BSP_UART0_RX_USING_DMA) && !defined(UART0_RX_DMA_INSTANCE)
    #define UART0_RX_DMA_INSTANCE           (DMA1 + DMA_CH2)
    #define UART0_RX_DMA_IRQHandler         DMA1_Channel2_IRQHandler
    #define UART0_RX_DMA_REQUEST            DMA_SUBPERI4
#elif defined(BSP_UART5_RX_USING_DMA) && !defined(UART5_RX_DMA_INSTANCE)
    #define UART5_RX_DMA_INSTANCE           (DMA1 + DMA_CH2)
    #define UART5_RX_DMA_IRQHandler         DMA1_Channel2_IRQHandler
    #define UART5_RX_DMA_REQUEST            DMA_SUBPERI5
#endif

// DMA1-CH3(ADC1/SPI4_RX/SPI0_TX/SPI3_RX/TIMER0_CH3/TIMER7_CH1)
#if defined(BSP_SPIM0_TX_USING_DMA) && !defined(SPIM0_TX_DMA_INSTANCE)
    #define SPIM0_TX_DMA_INSTANCE           (DMA1 + DMA_CH3)
    #define SPIM0_TX_DMA_IRQHandler         DMA1_Channel3_IRQHandler
    #define SPIM0_TX_DMA_REQUEST            DMA_SUBPERI3
#elif defined(BSP_SPIM3_RX_USING_DMA) && !defined(SPIM3_RX_DMA_INSTANCE)
    #define SPIM3_RX_DMA_INSTANCE           (DMA1 + DMA_CH3)
    #define SPIM3_RX_DMA_IRQHandler         DMA1_Channel3_IRQHandler
    #define SPIM3_RX_DMA_REQUEST            DMA_SUBPERI5
#elif defined(BSP_SPIM4_RX_USING_DMA) && !defined(SPIM4_RX_DMA_INSTANCE)
    #define SPIM4_RX_DMA_INSTANCE           (DMA1 + DMA_CH3)
    #define SPIM4_RX_DMA_IRQHandler         DMA1_Channel3_IRQHandler
    #define SPIM4_RX_DMA_REQUEST            DMA_SUBPERI2
#endif

// DMA1-CH4(ADC0/SPI4_TX/SPI3_TX/TIMER0_CH3/TIMER0_TG/TIMER0_CMT/TIMER7_CH2)
#if defined(BSP_SPIM3_TX_USING_DMA) && !defined(SPIM3_TX_DMA_INSTANCE)
    #define SPIM3_TX_DMA_INSTANCE           (DMA1 + DMA_CH4)
    #define SPIM3_TX_DMA_IRQHandler         DMA1_Channel4_IRQHandler
    #define SPIM3_TX_DMA_REQUEST            DMA_SUBPERI5
#elif defined(BSP_SPIM4_TX_USING_DMA) && !defined(SPIM4_TX_DMA_INSTANCE)
    #define SPIM4_TX_DMA_INSTANCE           (DMA1 + DMA_CH4)
    #define SPIM4_TX_DMA_IRQHandler         DMA1_Channel4_IRQHandler
    #define SPIM4_TX_DMA_REQUEST            DMA_SUBPERI2
#endif

// DMA1-CH5(SPI5_TX/SPI0_TX/UART0_RX/TIMER0_UP/SPI4_RX)
#if defined(BSP_SPIM0_TX_USING_DMA) && !defined(SPIM0_TX_DMA_INSTANCE)
    #define SPIM0_TX_DMA_INSTANCE           (DMA1 + DMA_CH5)
    #define SPIM0_TX_DMA_IRQHandler         DMA1_Channel5_IRQHandler
    #define SPIM0_TX_DMA_REQUEST            DMA_SUBPERI3
#elif defined(BSP_SPIM4_RX_USING_DMA) && !defined(SPIM4_RX_DMA_INSTANCE)
    #define SPIM4_RX_DMA_INSTANCE           (DMA1 + DMA_CH5)
    #define SPIM4_RX_DMA_IRQHandler         DMA1_Channel5_IRQHandler
    #define SPIM4_RX_DMA_REQUEST            DMA_SUBPERI7
#elif defined(BSP_SPIM5_TX_USING_DMA) && !defined(SPIM5_TX_DMA_INSTANCE)
    #define SPIM5_TX_DMA_INSTANCE           (DMA1 + DMA_CH5)
    #define SPIM5_TX_DMA_IRQHandler         DMA1_Channel5_IRQHandler
    #define SPIM5_TX_DMA_REQUEST            DMA_SUBPERI1
#elif defined(BSP_UART0_RX_USING_DMA) && !defined(UART0_RX_DMA_INSTANCE)
    #define UART0_RX_DMA_INSTANCE           (DMA1 + DMA_CH5)
    #define UART0_RX_DMA_IRQHandler         DMA1_Channel5_IRQHandler
    #define UART0_RX_DMA_REQUEST            DMA_SUBPERI4
#endif

// DMA1-CH6(SPI5_RX/SDIO/UART5_TX/TIMER0_CH2/SPI4_TX/TIMER0_CH0/TIMER0_CH1/TIMER0_CH2)
#if defined(BSP_SPIM4_TX_USING_DMA) && !defined(SPIM4_TX_DMA_INSTANCE)
    #define SPIM4_TX_DMA_INSTANCE           (DMA1 + DMA_CH6)
    #define SPIM4_TX_DMA_IRQHandler         DMA1_Channel6_IRQHandler
    #define SPIM4_TX_DMA_REQUEST            DMA_SUBPERI7
#elif defined(BSP_SPIM5_RX_USING_DMA) && !defined(SPIM5_RX_DMA_INSTANCE)
    #define SPIM5_RX_DMA_INSTANCE           (DMA1 + DMA_CH6)
    #define SPIM5_RX_DMA_IRQHandler         DMA1_Channel6_IRQHandler
    #define SPIM5_RX_DMA_REQUEST            DMA_SUBPERI1
#elif defined(BSP_UART5_TX_USING_DMA) && !defined(UART5_TX_DMA_INSTANCE)
    #define UART5_TX_DMA_INSTANCE           (DMA1 + DMA_CH6)
    #define UART5_TX_DMA_IRQHandler         DMA1_Channel6_IRQHandler
    #define UART5_TX_DMA_REQUEST            DMA_SUBPERI5
#endif

// DMA1-CH7(DCI/UART0_TX/UART5_TX/TIMER7_CH3/TIMER7_TG/TIMER7_CMT)
#if defined(BSP_UART0_TX_USING_DMA) && !defined(UART0_TX_DMA_INSTANCE)
    #define UART0_TX_DMA_INSTANCE           (DMA1 + DMA_CH7)
    #define UART0_TX_DMA_IRQHandler         DMA1_Channel7_IRQHandler
    #define UART0_TX_DMA_REQUEST            DMA_SUBPERI4
#elif defined(BSP_UART5_TX_USING_DMA) && !defined(UART5_TX_DMA_INSTANCE)
    #define UART5_TX_DMA_INSTANCE           (DMA1 + DMA_CH7)
    #define UART5_TX_DMA_IRQHandler         DMA1_Channel7_IRQHandler
    #define UART5_TX_DMA_REQUEST            DMA_SUBPERI5
#endif


#ifdef __cplusplus
}
#endif
#endif /*_HTD_DRV_CONFIG_H_ */

