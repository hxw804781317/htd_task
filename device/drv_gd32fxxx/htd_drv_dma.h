// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_DRV_DMA_H_
#define _HTD_DRV_DMA_H_

#include "htd_drv_common.h"

#ifdef __cplusplus
extern "C" {
#endif


// DMA 中断函数
typedef void (*dma_irq_handle_t)(void);


// 定义 DMA 通道信息
typedef struct {
    int32_t instance;
    dma_channel_enum ch;
    IRQn_Type irqn;
} gd32_dma_ch_t;

// @brief 获取未使用的 DMA 通道信息 
int32_t drv_dma_ch_register(bool is_bdma, gd32_dma_ch_t* p_info, void* handle);
// @brief 清空通道号
void drv_dma_ch_unregister(void* handle);


// @brief 初始化dma
void htd_serials_dma_init(gd32_dma_ch_t* p_dma, bool is_tx, uint32_t periph_addr, uint32_t mem_addr, uint32_t mem_number);
// @brief 配置内存地址
void htd_serials_dma_memory_address_config(gd32_dma_ch_t* p_dma, uint32_t address, uint32_t len);
// @brief 配置内存增长模式
void htd_serials_dma_memory_address_generation_config(gd32_dma_ch_t* p_dma, bool is_crease_enable);


#ifdef __cplusplus
}
#endif
#endif /*_HTD_DRV_DMA_H_ */

