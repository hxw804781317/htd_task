// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_DRV_DMA_H_
#define _HTD_DRV_DMA_H_

#include "htd_drv_common.h"

#ifdef __cplusplus
extern "C" {
#endif


// DMA 中断函数



//////////////////////////////////////////////////////////////////////
typedef DMA_Channel_TypeDef DMA_Stream_TypeDef_t;
typedef void (*dma_irq_handle_t)(void);


// 定义 DMA 通道 信息
typedef struct {
    DMA_Stream_TypeDef_t* instance;
    DMA_TypeDef* ll_instance;
    uint32_t request;
    uint8_t channel;
    IRQn_Type irqn;
} py32_dma_ch_t;


#ifndef DMA2_Channel5_IRQn
    #define DMA2_Channel5_IRQn      DMA2_Channel4_5_IRQn
#endif

#ifdef DMA1
    #ifdef DMA1_Channel7
        #define DMA1_Channel_MAX            DMA1_Channel7
        #define DMA1_CH_MAX                 7
    #elif defined(DMA1_Channel6)
        #define DMA1_Channel_MAX            DMA1_Channel6
        #define DMA1_CH_MAX                 6
    #else
        #define DMA1_Channel_MAX            DMA1_Channel5
        #define DMA1_CH_MAX                 5
    #endif
#endif
#ifdef DMA2
    #ifdef DMA2_Channel7
        #define DMA2_Channel_MAX            DMA2_Channel7
        #define DMA2_CH_MAX                 7
    #elif defined(DMA2_Channel6)
        #define DMA2_Channel_MAX            DMA2_Channel6
        #define DMA2_CH_MAX                 6
    #else
        #define DMA2_Channel_MAX            DMA2_Channel5
        #define DMA2_CH_MAX                 5
    #endif
#endif


// @brief 获取未使用的 DMA 通道信息 
int32_t drv_dma_ch_register(bool is_bdma, py32_dma_ch_t* p_info, void* handle);
// @brief 清空通道号
void drv_dma_ch_unregister(void* handle);
// @brief DMA 映射
void drv_dma_ch_map(DMA_TypeDef* instance, uint32_t ll_dma_channel, uint32_t MapReqNum);




#ifdef __cplusplus
}
#endif
#endif /*_HTD_DRV_DMA_H_ */

