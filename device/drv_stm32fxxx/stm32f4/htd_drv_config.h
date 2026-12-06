// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_DRV_CONFIG_STM32F4XX_H_
#define _HTD_DRV_CONFIG_STM32F4XX_H_

#include <stdint.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>

#if defined(SOC_SERIES_STM32F4)
#ifdef __cplusplus
extern "C" {
#endif


////////////////////////////////GPIO中断号//////////////////////////////////////
#ifndef EXTI5_IRQn
    #define EXTI5_IRQn                      EXTI9_5_IRQn
#endif
#ifndef EXTI6_IRQn
    #define EXTI6_IRQn                      EXTI9_5_IRQn
#endif
#ifndef EXTI7_IRQn
    #define EXTI7_IRQn                      EXTI9_5_IRQn
#endif
#ifndef EXTI8_IRQn
    #define EXTI8_IRQn                      EXTI9_5_IRQn
#endif
#ifndef EXTI9_IRQn
    #define EXTI9_IRQn                      EXTI9_5_IRQn
#endif
#ifndef EXTI10_IRQn
    #define EXTI10_IRQn                     EXTI15_10_IRQn
#endif
#ifndef EXTI11_IRQn
    #define EXTI11_IRQn                     EXTI15_10_IRQn
#endif
#ifndef EXTI12_IRQn
    #define EXTI12_IRQn                     EXTI15_10_IRQn
#endif
#ifndef EXTI13_IRQn
    #define EXTI13_IRQn                     EXTI15_10_IRQn
#endif
#ifndef EXTI14_IRQn
    #define EXTI14_IRQn                     EXTI15_10_IRQn
#endif
#ifndef EXTI15_IRQn
    #define EXTI15_IRQn                     EXTI15_10_IRQn
#endif



//////////////////////////////////////////////////////////////////////
typedef DMA_Stream_TypeDef DMA_Stream_TypeDef_t;

// 定义 DMA 通道 信息
typedef struct {
    DMA_Stream_TypeDef_t* instance;
    IRQn_Type irqn;
} stm32_dma_ch_t;




//////////////////////////////////////////////////////////////////////
/* DMA1 stream0 */
#if defined(BSP_SPIM3_RX_USING_DMA) && !defined(SPIM3_RX_DMA_INSTANCE)
    #define SPIM3_RX_DMA_IRQHandler         DMA1_Stream0_IRQHandler
    #define SPIM3_RX_DMA_INSTANCE           DMA1_Stream0
    #define SPIM3_RX_DMA_CHANNEL            DMA_CHANNEL_0
    #define SPIM3_RX_DMA_IRQ                DMA1_Stream0_IRQn
#elif defined(BSP_UART5_RX_USING_DMA) && !defined(UART5_RX_DMA_INSTANCE)
    #define UART5_RX_DMA_IRQHandler         DMA1_Stream0_IRQHandler
    #define UART5_RX_DMA_INSTANCE           DMA1_Stream0
    #define UART5_RX_DMA_CHANNEL            DMA_CHANNEL_4
    #define UART5_RX_DMA_IRQ                DMA1_Stream0_IRQn
#elif defined(BSP_UART8_TX_USING_DMA) && !defined(UART8_TX_DMA_INSTANCE)
    #define UART8_TX_DMA_IRQHandler         DMA1_Stream0_IRQHandler
    #define UART8_TX_DMA_INSTANCE           DMA1_Stream0
    #define UART8_TX_DMA_CHANNEL            DMA_CHANNEL_5
    #define UART8_TX_DMA_IRQ                DMA1_Stream0_IRQn
#elif defined(BSP_I2CM1_RX_USING_DMA) && !defined(I2C1_RX_DMA_INSTANCE)
    #define I2C1_RX_DMA_IRQHandler          DMA1_Stream0_IRQHandler
    #define I2C1_RX_DMA_INSTANCE            DMA1_Stream0
    #define I2C1_RX_DMA_CHANNEL             DMA_CHANNEL_1
    #define I2C1_RX_DMA_IRQ                 DMA1_Stream0_IRQn
#endif

/* DMA1 stream1 */
#if defined(BSP_UART3_RX_USING_DMA) && !defined(UART3_RX_DMA_INSTANCE)
    #define UART3_RX_DMA_IRQHandler         DMA1_Stream1_IRQHandler
    #define UART3_RX_DMA_INSTANCE           DMA1_Stream1
    #define UART3_RX_DMA_CHANNEL            DMA_CHANNEL_4
    #define UART3_RX_DMA_IRQ                DMA1_Stream1_IRQn
#elif defined(BSP_UART7_TX_USING_DMA) && !defined(UART7_TX_DMA_INSTANCE)
    #define UART7_TX_DMA_IRQHandler         DMA1_Stream1_IRQHandler
    #define UART7_TX_DMA_INSTANCE           DMA1_Stream1
    #define UART7_TX_DMA_CHANNEL            DMA_CHANNEL_5
    #define UART7_TX_DMA_IRQ                DMA1_Stream1_IRQn
#endif

/* DMA1 stream2 */
#if defined(BSP_SPIM3_RX_USING_DMA) && !defined(SPIM3_RX_DMA_INSTANCE)
    #define SPIM3_RX_DMA_IRQHandler         DMA1_Stream2_IRQHandler
    #define SPIM3_RX_DMA_INSTANCE           DMA1_Stream2
    #define SPIM3_RX_DMA_CHANNEL            DMA_CHANNEL_0
    #define SPIM3_RX_DMA_IRQ                DMA1_Stream2_IRQn
#elif defined(BSP_UART4_RX_USING_DMA) && !defined(UART4_RX_DMA_INSTANCE)
    #define UART4_RX_DMA_IRQHandler         DMA1_Stream2_IRQHandler
    #define UART4_RX_DMA_INSTANCE           DMA1_Stream2
    #define UART4_RX_DMA_CHANNEL            DMA_CHANNEL_4
    #define UART4_RX_DMA_IRQ                DMA1_Stream2_IRQn
#elif defined(BSP_I2CM2_RX_USING_DMA) && !defined(I2C2_RX_DMA_INSTANCE)
    #define I2C2_RX_DMA_IRQHandler          DMA1_Stream2_IRQHandler
    #define I2C2_RX_DMA_INSTANCE            DMA1_Stream2
    #define I2C2_RX_DMA_CHANNEL             DMA_CHANNEL_7
    #define I2C2_RX_DMA_IRQ                 DMA1_Stream2_IRQn
#elif defined(BSP_I2CM3_RX_USING_DMA) && !defined(I2C3_RX_DMA_INSTANCE)
    #define I2C3_RX_DMA_IRQHandler          DMA1_Stream2_IRQHandler
    #define I2C3_RX_DMA_INSTANCE            DMA1_Stream2
    #define I2C3_RX_DMA_CHANNEL             DMA_CHANNEL_3
    #define I2C3_RX_DMA_IRQ                 DMA1_Stream2_IRQn
#endif

/* DMA1 stream3 */
#if defined(BSP_SPIM2_RX_USING_DMA) && !defined(SPIM2_RX_DMA_INSTANCE)
    #define SPIM2_RX_DMA_IRQHandler         DMA1_Stream3_IRQHandler
    #define SPIM2_RX_DMA_INSTANCE           DMA1_Stream3
    #define SPIM2_RX_DMA_CHANNEL            DMA_CHANNEL_0
    #define SPIM2_RX_DMA_IRQ                DMA1_Stream3_IRQn
#elif defined(BSP_UART3_TX_USING_DMA) && !defined(UART3_TX_DMA_INSTANCE)
    #define UART3_TX_DMA_IRQHandler         DMA1_Stream3_IRQHandler
    #define UART3_TX_DMA_INSTANCE           DMA1_Stream3
    #define UART3_TX_DMA_CHANNEL            DMA_CHANNEL_4
    #define UART3_TX_DMA_IRQ                DMA1_Stream3_IRQn
#elif defined(BSP_UART7_RX_USING_DMA) && !defined(UART7_RX_DMA_INSTANCE)
    #define UART7_RX_DMA_IRQHandler         DMA1_Stream3_IRQHandler
    #define UART7_RX_DMA_INSTANCE           DMA1_Stream3
    #define UART7_RX_DMA_CHANNEL            DMA_CHANNEL_5
    #define UART7_RX_DMA_IRQ                DMA1_Stream3_IRQn
#elif defined(BSP_I2CM2_RX_USING_DMA) && !defined(I2C2_RX_DMA_INSTANCE)
    #define I2C2_RX_DMA_IRQHandler          DMA1_Stream3_IRQHandler
    #define I2C2_RX_DMA_INSTANCE            DMA1_Stream3
    #define I2C2_RX_DMA_CHANNEL             DMA_CHANNEL_7
    #define I2C2_RX_DMA_IRQ                 DMA1_Stream3_IRQn
#endif

/* DMA1 stream4 */
#if defined(BSP_SPIM2_TX_USING_DMA) && !defined(SPIM2_TX_DMA_INSTANCE)
    #define SPIM2_TX_DMA_IRQHandler         DMA1_Stream4_IRQHandler
    #define SPIM2_TX_DMA_INSTANCE           DMA1_Stream4
    #define SPIM2_TX_DMA_CHANNEL            DMA_CHANNEL_0
    #define SPIM2_TX_DMA_IRQ                DMA1_Stream4_IRQn
#elif defined(BSP_UART4_TX_USING_DMA) && !defined(UART4_TX_DMA_INSTANCE)
    #define UART4_TX_DMA_IRQHandler         DMA1_Stream4_IRQHandler
    #define UART4_TX_DMA_INSTANCE           DMA1_Stream4
    #define UART4_TX_DMA_CHANNEL            DMA_CHANNEL_4
    #define UART4_TX_DMA_IRQ                DMA1_Stream4_IRQn
#elif defined(BSP_UART3_TX_USING_DMA) && !defined(UART3_TX_DMA_INSTANCE)
    #define UART3_TX_DMA_IRQHandler         DMA1_Stream4_IRQHandler
    #define UART3_TX_DMA_INSTANCE           DMA1_Stream4
    #define UART3_TX_DMA_CHANNEL            DMA_CHANNEL_7
    #define UART3_TX_DMA_IRQ                DMA1_Stream4_IRQn
#elif defined(BSP_I2CM3_TX_USING_DMA) && !defined(I2C3_TX_DMA_INSTANCE)
    #define I2C3_TX_DMA_IRQHandler          DMA1_Stream4_IRQHandler
    #define I2C3_TX_DMA_INSTANCE            DMA1_Stream4
    #define I2C3_TX_DMA_CHANNEL             DMA_CHANNEL_3
    #define I2C3_TX_DMA_IRQ                 DMA1_Stream4_IRQn
#endif

/* DMA1 stream5 */
#if defined(BSP_SPIM3_TX_USING_DMA) && !defined(SPIM3_TX_DMA_INSTANCE)
    #define SPIM3_TX_DMA_IRQHandler         DMA1_Stream5_IRQHandler
    #define SPIM3_TX_DMA_INSTANCE           DMA1_Stream5
    #define SPIM3_TX_DMA_CHANNEL            DMA_CHANNEL_0
    #define SPIM3_TX_DMA_IRQ                DMA1_Stream5_IRQn
#elif defined(BSP_UART2_RX_USING_DMA) && !defined(UART2_RX_DMA_INSTANCE)
    #define UART2_RX_DMA_IRQHandler         DMA1_Stream5_IRQHandler
    #define UART2_RX_DMA_INSTANCE           DMA1_Stream5
    #define UART2_RX_DMA_CHANNEL            DMA_CHANNEL_4
    #define UART2_RX_DMA_IRQ                DMA1_Stream5_IRQn
#elif defined(BSP_I2CM1_RX_USING_DMA) && !defined(I2C1_RX_DMA_INSTANCE)
    #define I2C1_RX_DMA_IRQHandler          DMA1_Stream5_IRQHandler
    #define I2C1_RX_DMA_INSTANCE            DMA1_Stream5
    #define I2C1_RX_DMA_CHANNEL             DMA_CHANNEL_1
    #define I2C1_RX_DMA_IRQ                 DMA1_Stream5_IRQn
#endif

/* DMA1 stream6 */
#if defined(BSP_UART2_TX_USING_DMA) && !defined(UART2_TX_DMA_INSTANCE)
    #define UART2_TX_DMA_IRQHandler         DMA1_Stream6_IRQHandler
    #define UART2_TX_DMA_INSTANCE           DMA1_Stream6
    #define UART2_TX_DMA_CHANNEL            DMA_CHANNEL_4
    #define UART2_TX_DMA_IRQ                DMA1_Stream6_IRQn
#elif defined(BSP_UART8_RX_USING_DMA) && !defined(UART8_RX_DMA_INSTANCE)
    #define UART8_RX_DMA_IRQHandler         DMA1_Stream6_IRQHandler
    #define UART8_RX_DMA_INSTANCE           DMA1_Stream6
    #define UART8_RX_DMA_CHANNEL            DMA_CHANNEL_5
    #define UART8_RX_DMA_IRQ                DMA1_Stream6_IRQn
#elif defined(BSP_I2CM1_TX_USING_DMA) && !defined(I2C1_TX_DMA_INSTANCE)
    #define I2C1_TX_DMA_IRQHandler          DMA1_Stream6_IRQHandler
    #define I2C1_TX_DMA_INSTANCE            DMA1_Stream6
    #define I2C1_TX_DMA_CHANNEL             DMA_CHANNEL_1
    #define I2C1_TX_DMA_IRQ                 DMA1_Stream6_IRQn
#endif


/* DMA1 stream7 */
#if defined(BSP_SPIM3_TX_USING_DMA) && !defined(SPIM3_TX_DMA_INSTANCE)
    #define SPIM3_TX_DMA_IRQHandler         DMA1_Stream7_IRQHandler
    #define SPIM3_TX_DMA_INSTANCE           DMA1_Stream7
    #define SPIM3_TX_DMA_CHANNEL            DMA_CHANNEL_0
    #define SPIM3_TX_DMA_IRQ                DMA1_Stream7_IRQn
#elif defined(BSP_UART5_TX_USING_DMA) && !defined(UART5_TX_DMA_INSTANCE)
    #define UART5_TX_DMA_IRQHandler         DMA1_Stream7_IRQHandler
    #define UART5_TX_DMA_INSTANCE           DMA1_Stream7
    #define UART5_TX_DMA_CHANNEL            DMA_CHANNEL_4
    #define UART5_TX_DMA_IRQ                DMA1_Stream7_IRQn
#elif defined(BSP_I2CM1_TX_USING_DMA) && !defined(I2C1_TX_DMA_INSTANCE)
    #define I2C1_TX_DMA_IRQHandler          DMA1_Stream7_IRQHandler
    #define I2C1_TX_DMA_INSTANCE            DMA1_Stream7
    #define I2C1_TX_DMA_CHANNEL             DMA_CHANNEL_1
    #define I2C1_TX_DMA_IRQ                 DMA1_Stream7_IRQn
#elif defined(BSP_I2CM2_TX_USING_DMA) && !defined(I2C2_TX_DMA_INSTANCE)
    #define I2C2_TX_DMA_IRQHandler          DMA1_Stream7_IRQHandler
    #define I2C2_TX_DMA_INSTANCE            DMA1_Stream7
    #define I2C2_TX_DMA_CHANNEL             DMA_CHANNEL_7
    #define I2C2_TX_DMA_IRQ                 DMA1_Stream7_IRQn
#endif

/* DMA2 stream0 */
#if defined(BSP_ADC1_USING_DMA) && !defined(ADC1_DMA_INSTANCE)
    #define ADC1_DMA_IRQHandler             DMA2_Stream0_IRQHandler
    #define ADC1_DMA_INSTANCE               DMA2_Stream0
    #define ADC1_DMA_CHANNEL                DMA_CHANNEL_0
    #define ADC1_DMA_IRQ                    DMA2_Stream0_IRQn
#elif defined(BSP_ADC3_USING_DMA) && !defined(ADC3_DMA_INSTANCE)
    #define ADC3_DMA_IRQHandler             DMA2_Stream0_IRQHandler
    #define ADC3_DMA_INSTANCE               DMA2_Stream0
    #define ADC3_DMA_CHANNEL                DMA_CHANNEL_2
    #define ADC3_DMA_IRQ                    DMA2_Stream0_IRQn
#elif defined(BSP_SPIM1_RX_USING_DMA) && !defined(SPIM1_RX_DMA_INSTANCE)
    #define SPIM1_RX_DMA_IRQHandler         DMA2_Stream0_IRQHandler
    #define SPIM1_RX_DMA_INSTANCE           DMA2_Stream0
    #define SPIM1_RX_DMA_CHANNEL            DMA_CHANNEL_3
    #define SPIM1_RX_DMA_IRQ                DMA2_Stream0_IRQn
#elif defined(BSP_SPIM4_RX_USING_DMA) && !defined(SPIM4_RX_DMA_INSTANCE)
    #define SPIM4_RX_DMA_IRQHandler         DMA2_Stream0_IRQHandler
    #define SPIM4_RX_DMA_INSTANCE           DMA2_Stream0
    #define SPIM4_RX_DMA_CHANNEL            DMA_CHANNEL_4
    #define SPIM4_RX_DMA_IRQ                DMA2_Stream0_IRQn
#elif defined(BSP_MEMTOMEM0_USING_DMA) && !defined(MEMTOMEM0_DMA_INSTANCE)
    #define MEMTOMEM0_DMA_IRQHandler        DMA2_Stream0_IRQHandler
    #define MEMTOMEM0_DMA_INSTANCE          DMA2_Stream0
    #define MEMTOMEM0_DMA_CHANNEL           DMA_CHANNEL_7
    #define MEMTOMEM0_DMA_IRQ               DMA2_Stream0_IRQn
#endif

/* DMA2 stream1 */
#if defined(BSP_ADC3_USING_DMA) && !defined(ADC3_DMA_INSTANCE)
    #define ADC3_DMA_IRQHandler             DMA2_Stream1_IRQHandler
    #define ADC3_DMA_INSTANCE               DMA2_Stream1
    #define ADC3_DMA_CHANNEL                DMA_CHANNEL_2
    #define ADC3_DMA_IRQ                    DMA2_Stream1_IRQn
#elif defined(BSP_MEMTOMEM1_USING_DMA) && !defined(MEMTOMEM1_DMA_INSTANCE)
    #define MEMTOMEM1_DMA_IRQHandler        DMA2_Stream1_IRQHandler
    #define MEMTOMEM1_DMA_INSTANCE          DMA2_Stream1
    #define MEMTOMEM1_DMA_CHANNEL           DMA_CHANNEL_3
    #define MEMTOMEM1_DMA_IRQ               DMA2_Stream1_IRQn
#elif defined(BSP_SPIM4_TX_USING_DMA) && !defined(SPIM4_TX_DMA_INSTANCE)
    #define SPIM4_TX_DMA_IRQHandler         DMA2_Stream1_IRQHandler
    #define SPIM4_TX_DMA_INSTANCE           DMA2_Stream1
    #define SPIM4_TX_DMA_CHANNEL            DMA_CHANNEL_4
    #define SPIM4_TX_DMA_IRQ                DMA2_Stream1_IRQn
#elif defined(BSP_UART6_RX_USING_DMA) && !defined(UART6_RX_DMA_INSTANCE)
    #define UART6_RX_DMA_IRQHandler         DMA2_Stream1_IRQHandler
    #define UART6_RX_DMA_INSTANCE           DMA2_Stream1
    #define UART6_RX_DMA_CHANNEL            DMA_CHANNEL_5
    #define UART6_RX_DMA_IRQ                DMA2_Stream1_IRQn
#endif

/* DMA2 stream2 */
#if defined(BSP_ADC2_USING_DMA) && !defined(ADC2_DMA_INSTANCE)
    #define ADC2_DMA_IRQHandler             DMA2_Stream2_IRQHandler
    #define ADC2_DMA_INSTANCE               DMA2_Stream2
    #define ADC2_DMA_CHANNEL                DMA_CHANNEL_1
    #define ADC2_DMA_IRQ                    DMA2_Stream2_IRQn
#elif defined(BSP_MEMTOMEM2_USING_DMA) && !defined(MEMTOMEM2_DMA_INSTANCE)
    #define MEMTOMEM2_DMA_IRQHandler        DMA2_Stream2_IRQHandler
    #define MEMTOMEM2_DMA_INSTANCE          DMA2_Stream2
    #define MEMTOMEM2_DMA_CHANNEL           DMA_CHANNEL_2
    #define MEMTOMEM2_DMA_IRQ               DMA2_Stream2_IRQn
#elif defined(BSP_SPIM1_RX_USING_DMA) && !defined(SPIM1_RX_DMA_INSTANCE)
    #define SPIM1_RX_DMA_IRQHandler         DMA2_Stream2_IRQHandler
    #define SPIM1_RX_DMA_INSTANCE           DMA2_Stream2
    #define SPIM1_RX_DMA_CHANNEL            DMA_CHANNEL_3
    #define SPIM1_RX_DMA_IRQ                DMA2_Stream2_IRQn
#elif defined(BSP_UART1_RX_USING_DMA) && !defined(UART1_RX_DMA_INSTANCE)
    #define UART1_RX_DMA_IRQHandler         DMA2_Stream2_IRQHandler
    #define UART1_RX_DMA_INSTANCE           DMA2_Stream2
    #define UART1_RX_DMA_CHANNEL            DMA_CHANNEL_4
    #define UART1_RX_DMA_IRQ                DMA2_Stream2_IRQn
#elif defined(BSP_UART6_RX_USING_DMA) && !defined(UART6_RX_DMA_INSTANCE)
    #define UART6_RX_DMA_IRQHandler         DMA2_Stream2_IRQHandler
    #define UART6_RX_DMA_INSTANCE           DMA2_Stream2
    #define UART6_RX_DMA_CHANNEL            DMA_CHANNEL_5
    #define UART6_RX_DMA_IRQ                DMA2_Stream2_IRQn
#endif

/* DMA2 stream3 */
#if defined(BSP_MEMTOMEM3_USING_DMA) && !defined(MEMTOMEM3_DMA_INSTANCE)
    #define MEMTOMEM3_DMA_IRQHandler        DMA2_Stream3_IRQHandler
    #define MEMTOMEM3_DMA_INSTANCE          DMA2_Stream3
    #define MEMTOMEM3_DMA_CHANNEL           DMA_CHANNEL_0
    #define MEMTOMEM3_DMA_IRQ               DMA2_Stream3_IRQn
#elif defined(BSP_ADC2_USING_DMA) && !defined(ADC2_DMA_INSTANCE)
    #define ADC2_DMA_IRQHandler             DMA2_Stream3_IRQHandler
    #define ADC2_DMA_INSTANCE               DMA2_Stream3
    #define ADC2_DMA_CHANNEL                DMA_CHANNEL_1
    #define ADC2_DMA_IRQ                    DMA2_Stream3_IRQn
#elif defined(BSP_SPIM5_RX_USING_DMA) && !defined(SPIM5_RX_DMA_INSTANCE)
    #define SPIM5_RX_DMA_IRQHandler         DMA2_Stream3_IRQHandler
    #define SPIM5_RX_DMA_INSTANCE           DMA2_Stream3
    #define SPIM5_RX_DMA_CHANNEL            DMA_CHANNEL_2
    #define SPIM5_RX_DMA_IRQ                DMA2_Stream3_IRQn
#elif defined(BSP_SPIM1_TX_USING_DMA) && !defined(SPIM1_TX_DMA_INSTANCE)
    #define SPIM1_TX_DMA_IRQHandler         DMA2_Stream3_IRQHandler
    #define SPIM1_TX_DMA_INSTANCE           DMA2_Stream3
    #define SPIM1_TX_DMA_CHANNEL            DMA_CHANNEL_3
    #define SPIM1_TX_DMA_IRQ                DMA2_Stream3_IRQn
#elif defined(BSP_SDIO_RX_USING_DMA) && !defined(SDIO_RX_DMA_INSTANCE)
    #define SDIO_RX_DMA_IRQHandler          DMA2_Stream3_IRQHandler
    #define SDIO_RX_DMA_INSTANCE            DMA2_Stream3
    #define SDIO_RX_DMA_CHANNEL             DMA_CHANNEL_4
    #define SDIO_RX_DMA_IRQ                 DMA2_Stream3_IRQn
#elif defined(BSP_SPIM4_RX_USING_DMA) && !defined(SPIM4_RX_DMA_INSTANCE)
    #define SPIM4_RX_DMA_IRQHandler         DMA2_Stream3_IRQHandler
    #define SPIM4_RX_DMA_INSTANCE           DMA2_Stream3
    #define SPIM4_RX_DMA_CHANNEL            DMA_CHANNEL_5
    #define SPIM4_RX_DMA_IRQ                DMA2_Stream3_IRQn
#endif

/* DMA2 stream4 */
#if defined(BSP_ADC1_USING_DMA) && !defined(ADC1_DMA_INSTANCE)
    #define ADC1_DMA_IRQHandler             DMA2_Stream4_IRQHandler
    #define ADC1_DMA_INSTANCE               DMA2_Stream4
    #define ADC1_DMA_CHANNEL                DMA_CHANNEL_0
    #define ADC1_DMA_IRQ                    DMA2_Stream4_IRQn
#elif defined(BSP_SPIM5_TX_USING_DMA) && !defined(SPIM5_TX_DMA_INSTANCE)
    #define SPIM5_TX_DMA_IRQHandler         DMA2_Stream4_IRQHandler
    #define SPIM5_TX_DMA_INSTANCE           DMA2_Stream4
    #define SPIM5_TX_DMA_CHANNEL            DMA_CHANNEL_2
    #define SPIM5_TX_DMA_IRQ                DMA2_Stream4_IRQn
#elif defined(BSP_MEMTOMEM4_USING_DMA) && !defined(MEMTOMEM4_DMA_INSTANCE)
    #define MEMTOMEM4_DMA_IRQHandler        DMA2_Stream4_IRQHandler
    #define MEMTOMEM4_DMA_INSTANCE          DMA2_Stream4
    #define MEMTOMEM4_DMA_CHANNEL           DMA_CHANNEL_4
    #define MEMTOMEM4_DMA_IRQ               DMA2_Stream4_IRQn
#elif defined(BSP_SPIM4_TX_USING_DMA) && !defined(SPIM4_TX_DMA_INSTANCE)
    #define SPIM4_TX_DMA_IRQHandler         DMA2_Stream4_IRQHandler
    #define SPIM4_TX_DMA_INSTANCE           DMA2_Stream4
    #define SPIM4_TX_DMA_CHANNEL            DMA_CHANNEL_5
    #define SPIM4_TX_DMA_IRQ                DMA2_Stream4_IRQn
#endif

/* DMA2 stream5 */
#if defined(BSP_SPIM6_TX_USING_DMA) && !defined(SPIM6_TX_DMA_INSTANCE)
    #define SPIM6_TX_DMA_IRQHandler         DMA2_Stream5_IRQHandler
    #define SPIM6_TX_DMA_INSTANCE           DMA2_Stream5
    #define SPIM6_TX_DMA_CHANNEL            DMA_CHANNEL_1
    #define SPIM6_TX_DMA_IRQ                DMA2_Stream5_IRQn
#elif defined(BSP_SPIM1_TX_USING_DMA) && !defined(SPIM1_TX_DMA_INSTANCE)
    #define SPIM1_TX_DMA_IRQHandler         DMA2_Stream5_IRQHandler
    #define SPIM1_TX_DMA_INSTANCE           DMA2_Stream5
    #define SPIM1_TX_DMA_CHANNEL            DMA_CHANNEL_3
    #define SPIM1_TX_DMA_IRQ                DMA2_Stream5_IRQn
#elif defined(BSP_UART1_RX_USING_DMA) && !defined(UART1_RX_DMA_INSTANCE)
    #define UART1_RX_DMA_IRQHandler         DMA2_Stream5_IRQHandler
    #define UART1_RX_DMA_INSTANCE           DMA2_Stream5
    #define UART1_RX_DMA_CHANNEL            DMA_CHANNEL_4
    #define UART1_RX_DMA_IRQ                DMA2_Stream5_IRQn
#elif defined(BSP_MEMTOMEM5_USING_DMA) && !defined(MEMTOMEM5_DMA_INSTANCE)
    #define MEMTOMEM5_DMA_IRQHandler        DMA2_Stream5_IRQHandler
    #define MEMTOMEM5_DMA_INSTANCE          DMA2_Stream5
    #define MEMTOMEM5_DMA_CHANNEL           DMA_CHANNEL_5
    #define MEMTOMEM5_DMA_IRQ               DMA2_Stream5_IRQn
#elif defined(BSP_SPIM5_RX_USING_DMA)  && !defined(SPIM5_RX_DMA_INSTANCE)
    #define SPIM5_RX_DMA_IRQHandler         DMA2_Stream5_IRQHandler
    #define SPIM5_RX_DMA_INSTANCE           DMA2_Stream5
    #define SPIM5_RX_DMA_CHANNEL            DMA_CHANNEL_7
    #define SPIM5_RX_DMA_IRQ                DMA2_Stream5_IRQn
#endif

/* DMA2 stream6 */
#if defined(BSP_SPIM6_RX_USING_DMA) && !defined(SPIM6_RX_DMA_INSTANCE)
    #define SPIM6_RX_DMA_IRQHandler          DMA2_Stream6_IRQHandler
    #define SPIM6_RX_DMA_INSTANCE            DMA2_Stream6
    #define SPIM6_RX_DMA_CHANNEL             DMA_CHANNEL_1
    #define SPIM6_RX_DMA_IRQ                 DMA2_Stream6_IRQn
#elif defined(BSP_MEMTOMEM6_USING_DMA) && !defined(MEMTOMEM6_DMA_INSTANCE)
    #define MEMTOMEM6_DMA_IRQHandler        DMA2_Stream6_IRQHandler
    #define MEMTOMEM6_DMA_INSTANCE          DMA2_Stream6
    #define MEMTOMEM6_DMA_CHANNEL           DMA_CHANNEL_3
    #define MEMTOMEM6_DMA_IRQ               DMA2_Stream6_IRQn
#elif defined(BSP_SDIO_TX_USING_DMA) && !defined(SDIO_TX_DMA_INSTANCE)
    #define SDIO_TX_DMA_IRQHandler          DMA2_Stream6_IRQHandler
    #define SDIO_TX_DMA_INSTANCE            DMA2_Stream6
    #define SDIO_TX_DMA_CHANNEL             DMA_CHANNEL_4
    #define SDIO_TX_DMA_IRQ                 DMA2_Stream6_IRQn
#elif defined(BSP_UART6_TX_USING_DMA) && !defined(UART6_TX_DMA_INSTANCE)
    #define UART6_TX_DMA_IRQHandler         DMA2_Stream6_IRQHandler
    #define UART6_TX_DMA_INSTANCE           DMA2_Stream6
    #define UART6_TX_DMA_CHANNEL            DMA_CHANNEL_5
    #define UART6_TX_DMA_IRQ                DMA2_Stream6_IRQn
#elif defined(BSP_SPIM5_TX_USING_DMA) && !defined(SPIM5_TX_DMA_INSTANCE)
    #define SPIM5_TX_DMA_IRQHandler         DMA2_Stream6_IRQHandler
    #define SPIM5_TX_DMA_INSTANCE           DMA2_Stream6
    #define SPIM5_TX_DMA_CHANNEL            DMA_CHANNEL_7
    #define SPIM5_TX_DMA_IRQ                DMA2_Stream6_IRQn
#endif

/* DMA2 stream7 */
#if defined(BSP_UART1_TX_USING_DMA) && !defined(UART1_TX_DMA_INSTANCE)
    #define UART1_TX_DMA_IRQHandler         DMA2_Stream7_IRQHandler
    #define UART1_TX_DMA_INSTANCE           DMA2_Stream7
    #define UART1_TX_DMA_CHANNEL            DMA_CHANNEL_4
    #define UART1_TX_DMA_IRQ                DMA2_Stream7_IRQn
#elif defined(BSP_UART6_TX_USING_DMA) && !defined(UART6_TX_DMA_INSTANCE)
    #define UART6_TX_DMA_IRQHandler         DMA2_Stream7_IRQHandler
    #define UART6_TX_DMA_INSTANCE           DMA2_Stream7
    #define UART6_TX_DMA_CHANNEL            DMA_CHANNEL_5
    #define UART6_TX_DMA_IRQ                DMA2_Stream7_IRQn
#elif defined(BSP_MEMTOMEM7_USING_DMA) && !defined(MEMTOMEM7_DMA_INSTANCE)
    #define MEMTOMEM7_DMA_IRQHandler        DMA2_Stream7_IRQHandler
    #define MEMTOMEM7_DMA_INSTANCE          DMA2_Stream7
    #define MEMTOMEM7_DMA_CHANNEL           DMA_CHANNEL_6
    #define MEMTOMEM7_DMA_IRQ               DMA2_Stream7_IRQn
#endif





//////////////////////////////////////////////////////////////////////
// QUADSPI 引脚复用：STM32F4 的 QUADSPI 引脚分布在 AF9/AF10 上，
// 具体复用号请对照芯片手册 <端口n 复用功能映射表>，与下面默认值不一致时在此覆盖。
// 默认按 STM32F4 评估板接法：PB6(BK1_NCS) 走 AF10，PB2(CLK)/PD11~PD13/PE2 走 AF9
#if defined(QUADSPI)
    #ifndef HTD_QSPI1_PIN_AF
        #define HTD_QSPI1_PIN_AF(pin_num)   (((pin_num) == PIN_NUM_GET(B, 6)) ? GPIO_AF10_QUADSPI : GPIO_AF9_QUADSPI)
    #endif
#endif


#ifdef __cplusplus
}
#endif
#endif /*defined(SOC_SERIES_STM32F4)*/
#endif /*_HTD_DRV_CONFIG_STM32F4XX_H_ */

