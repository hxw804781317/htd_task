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
// DMA0-Ch0: ADC0/TIMER1_CH2/TIMER3_CH0


// DMA0-CH1(SPI0_RX/USART2_TX/TIMER0_CH0/TIMER1_UP/TIMER2_CH2)
#if defined(BSP_SPIM0_RX_USING_DMA) && !defined(SPIM0_RX_DMA_INSTANCE)
    #define SPIM0_RX_DMA_INSTANCE           (DMA0 + DMA_CH1)
    #define SPIM0_RX_DMA_IRQHandler         DMA0_Channel1_IRQHandler
#elif defined(BSP_UART2_TX_USING_DMA) && !defined(UART2_TX_DMA_INSTANCE)
    #define UART2_TX_DMA_INSTANCE           (DMA0 + DMA_CH1)
    #define UART2_TX_DMA_IRQHandler         DMA0_Channel1_IRQHandler
#endif

// DMA0-CH2(SPI0_TX/USART2_RX/TIMER0_CH1/TIMER2_CH3/TIMER2_UP)
#if defined(BSP_SPIM0_TX_USING_DMA) && !defined(SPIM0_TX_DMA_INSTANCE)
    #define SPIM0_TX_DMA_INSTANCE           (DMA0 + DMA_CH2)
    #define SPIM0_TX_DMA_IRQHandler         DMA0_Channel2_IRQHandler
#elif defined(BSP_UART2_RX_USING_DMA) && !defined(UART2_RX_DMA_INSTANCE)
    #define UART2_RX_DMA_INSTANCE           (DMA0 + DMA_CH2)
    #define UART2_TX_DMA_IRQHandler         DMA0_Channel2_IRQHandler
#endif

// DMA0-CH3(SPI1_RX/I2S1_RX/USART0_TX/I2C1_TX/TIMER0_CH3/TIMER0_TG/TIMER0_CMT/TIMER0_CH1)
#if defined(BSP_SPIM1_RX_USING_DMA) && !defined(SPIM1_RX_DMA_INSTANCE)
    #define SPIM1_RX_DMA_INSTANCE           (DMA0 + DMA_CH3)
    #define SPIM1_RX_DMA_IRQHandler         DMA0_Channel3_IRQHandler
#elif defined(BSP_UART0_TX_USING_DMA) && !defined(UART0_TX_DMA_INSTANCE)
    #define UART0_TX_DMA_INSTANCE           (DMA0 + DMA_CH3)
    #define UART0_TX_DMA_IRQHandler         DMA0_Channel3_IRQHandler
#endif

// DMA0-CH4(SPI1_TX/I2S1_TX/USART0_RX/I2C1_RX/TIMER0_UP/TIMER1_CH0/TIMER3_CH2)
#if defined(BSP_SPIM1_TX_USING_DMA) && !defined(SPIM0_TX_DMA_INSTANCE)
    #define SPIM1_TX_DMA_INSTANCE           (DMA0 + DMA_CH4)
    #define SPIM1_TX_DMA_IRQHandler         DMA0_Channel4_IRQHandler
#elif defined(BSP_UART0_RX_USING_DMA) && !defined(UART0_RX_DMA_INSTANCE)
    #define UART0_RX_DMA_INSTANCE           (DMA0 + DMA_CH4)
    #define UART0_RX_DMA_IRQHandler         DMA0_Channel4_IRQHandler
#endif

// DMA0-CH5(USART1_RX/I2C0_TX/TIMER0_CH2/TIMER2_CH0/TIMER2_TG)
#if defined(BSP_UART1_RX_USING_DMA) && !defined(UART1_RX_DMA_INSTANCE)
    #define UART1_RX_DMA_INSTANCE           (DMA0 + DMA_CH5)
    #define UART1_RX_DMA_IRQHandler         DMA0_Channel5_IRQHandler
#endif

// DMA0-CH6(USART1_TX/I2C0_RX/TIMER1_CH1/TIMER1_CH3/TIMER3_UP)
#if defined(BSP_UART1_TX_USING_DMA) && !defined(UART1_TX_DMA_INSTANCE)
    #define UART1_TX_DMA_INSTANCE           (DMA0 + DMA_CH6)
    #define UART1_TX_DMA_IRQHandler         DMA0_Channel6_IRQHandler
#endif

// DMA1-CH0(SPI2_RX/I2S2_RX/TIMER4_CH3/TIMER4_TG/TIMER7_CH2/TIMER7_UP)
#if defined(BSP_SPIM2_RX_USING_DMA) && !defined(SPIM2_RX_DMA_INSTANCE)
    #define SPIM2_RX_DMA_INSTANCE           (DMA1 + DMA_CH0)
    #define SPIM2_RX_DMA_IRQHandler         DMA1_Channel0_IRQHandler
#endif

// DMA1-CH1(SPI2_TX/I2S2_TX/TIMER4_CH2/TIMER4_UP/TIMER7_CH3/TIMER7_TG/TIMER7_CMT)
#if defined(BSP_SPIM2_TX_USING_DMA) && !defined(SPIM2_TX_DMA_INSTANCE)
    #define SPIM2_TX_DMA_INSTANCE           (DMA1 + DMA_CH1)
    #define SPIM2_TX_DMA_IRQHandler         DMA1_Channel1_IRQHandler
#endif

// DMA1-CH2(UART3_RX/TIMER5_UP/DAC_CH0/TIMER7_CH0)
#if defined(BSP_UART3_RX_USING_DMA) && !defined(UART3_RX_DMA_INSTANCE)
    #define UART3_RX_DMA_INSTANCE           (DMA1 + DMA_CH2)
    #define UART3_RX_DMA_IRQHandler         DMA1_Channel2_IRQHandler
#endif

// DMA1-CH3(SDIO/TIMER4_CH1/TIMER6_UP/DAC_CH1)

// DMA1-CH4(ADC2/UART3_TX/TIMER4_CH0/TIMER7_CH1)
#if defined(BSP_UART3_TX_USING_DMA) && !defined(UART3_TX_DMA_INSTANCE)
    #define UART3_TX_DMA_INSTANCE           (DMA1 + DMA_CH4)
    #define UART3_TX_DMA_IRQHandler         DMA1_Channel4_IRQHandler
#endif






//////////////////////////////////////////////////////////////////////
// @brief 备份区写
__STATIC_INLINE void bkp_data_write(bkp_data_register_enum register_number, uint16_t data)
{
    bkp_write_data(register_number, data);
}
// @brief 备份区读
__STATIC_INLINE uint16_t bkp_data_read(bkp_data_register_enum register_number)
{
    return bkp_read_data(register_number);
}



#ifdef __cplusplus
}
#endif
#endif /*_HTD_DRV_CONFIG_H_ */

