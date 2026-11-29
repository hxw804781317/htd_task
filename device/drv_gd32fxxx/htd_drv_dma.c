// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.dma"
#include "htd_drv_common.h"
#include "htd_device.h"
#include "htd_drv_dma.h"


// @brief 获取未使用的 DMA 通道信息 
int32_t drv_dma_ch_register(bool is_bdma, gd32_dma_ch_t* p_info, void* handle)
{
    uint32_t instance = (uint32_t)handle;
#if defined(DMA0)
    if (instance == DMA0 + DMA_CH0) {
        p_info->instance = DMA0;
        p_info->ch = DMA_CH0;
        p_info->irqn = DMA0_Channel0_IRQn;
        return 0;
    } 
    if (instance == DMA0 + DMA_CH1) {
        p_info->instance = DMA0;
        p_info->ch = DMA_CH1;
        p_info->irqn = DMA0_Channel1_IRQn;
        return 0;
    } 
    if (instance == DMA0 + DMA_CH2) {
        p_info->instance = DMA0;
        p_info->ch = DMA_CH2;
        p_info->irqn = DMA0_Channel2_IRQn;
        return 0;
    } 
    if (instance == DMA0 + DMA_CH3) {
        p_info->instance = DMA0;
        p_info->ch = DMA_CH3;
        p_info->irqn = DMA0_Channel3_IRQn;
        return 0;
    } 
    if (instance == DMA0 + DMA_CH4) {
        p_info->instance = DMA0;
        p_info->ch = DMA_CH4;
        p_info->irqn = DMA0_Channel4_IRQn;
        return 0;
    } 
    if (instance == DMA0 + DMA_CH5) {
        p_info->instance = DMA0;
        p_info->ch = DMA_CH5;
        p_info->irqn = DMA0_Channel5_IRQn;
        return 0;
    } 
    if (instance == DMA0 + DMA_CH6) {
        p_info->instance = DMA0;
        p_info->ch = DMA_CH6;
        p_info->irqn = DMA0_Channel6_IRQn;
        return 0;
    } 
#if defined(SOC_SERIES_GD32F4)
    if (instance == DMA0 + DMA_CH7) {
        p_info->instance = DMA0;
        p_info->ch = DMA_CH7;
        p_info->irqn = DMA0_Channel7_IRQn;
        return 0;
    }
#endif
#endif /*defined(DMA0)*/
#if defined(DMA1)
    if (instance == DMA1 + DMA_CH0) {
        p_info->instance = DMA1;
        p_info->ch = DMA_CH0;
        p_info->irqn = DMA1_Channel0_IRQn;
        return 0;
    } 
    if (instance == DMA1 + DMA_CH1) {
        p_info->instance = DMA1;
        p_info->ch = DMA_CH1;
        p_info->irqn = DMA1_Channel1_IRQn;
        return 0;
    } 
    if (instance == DMA1 + DMA_CH2) {
        p_info->instance = DMA1;
        p_info->ch = DMA_CH2;
        p_info->irqn = DMA1_Channel2_IRQn;
        return 0;
    } 
    if (instance == DMA1 + DMA_CH3) {
        p_info->instance = DMA1;
        p_info->ch = DMA_CH3;
        p_info->irqn = DMA1_Channel3_IRQn;
        return 0;
    } 
    if (instance == DMA1 + DMA_CH4) {
        p_info->instance = DMA1;
        p_info->ch = DMA_CH4;
        p_info->irqn = DMA1_Channel4_IRQn;
        return 0;
    } 
#if defined(SOC_SERIES_GD32F2) || defined(SOC_SERIES_GD32F4)
    if (instance == DMA1 + DMA_CH5) {
        p_info->instance = DMA1;
        p_info->ch = DMA_CH5;
        p_info->irqn = DMA1_Channel5_IRQn;
        return 0;
    } 
    if (instance == DMA1 + DMA_CH6) {
        p_info->instance = DMA1;
        p_info->ch = DMA_CH6;
        p_info->irqn = DMA1_Channel6_IRQn;
        return 0;
    }
#endif
#if defined(SOC_SERIES_GD32F4)
    if (instance == DMA1 + DMA_CH7) {
        p_info->instance = DMA1;
        p_info->ch = DMA_CH7;
        p_info->irqn = DMA1_Channel7_IRQn;
        return 0;
    }
#endif
#endif /*defined(DMA1)*/
    ASSERT(0);
    return 0;
}
// @brief 清空通道号
void drv_dma_ch_unregister(void* handle)
{
    
}


// @brief 初始化dma
void htd_serials_dma_init(gd32_dma_ch_t* p_dma, bool is_tx, uint32_t periph_addr, uint32_t mem_addr, uint32_t mem_number)
{
    dma_deinit(p_dma->instance, p_dma->ch);

#if defined(SOC_SERIES_GD32F4)
    dma_single_data_parameter_struct dma_init_struct;
    dma_single_data_para_struct_init(&dma_init_struct);
    dma_init_struct.direction = is_tx ? DMA_MEMORY_TO_PERIPH : DMA_PERIPH_TO_MEMORY;
    dma_init_struct.memory0_addr = mem_addr;
    dma_init_struct.number = mem_number;
    dma_init_struct.memory_inc = DMA_MEMORY_INCREASE_ENABLE;
    dma_init_struct.periph_addr = periph_addr;
    dma_init_struct.periph_inc = DMA_PERIPH_INCREASE_DISABLE;
    dma_init_struct.periph_memory_width = DMA_PERIPH_WIDTH_8BIT;
    dma_init_struct.priority = DMA_PRIORITY_ULTRA_HIGH;
    dma_init_struct.circular_mode = DMA_CIRCULAR_MODE_DISABLE;
    dma_single_data_mode_init(p_dma->instance, p_dma->ch, &dma_init_struct);
    dma_memory_width_config(p_dma->instance, p_dma->ch, DMA_MEMORY_WIDTH_8BIT);
#else
    dma_parameter_struct dma_init_struct;
    dma_struct_para_init(&dma_init_struct);
    dma_init_struct.direction = is_tx ? DMA_MEMORY_TO_PERIPHERAL : DMA_PERIPHERAL_TO_MEMORY;
    dma_init_struct.memory_addr = mem_addr;
    dma_init_struct.number = mem_number;
    dma_init_struct.memory_inc = DMA_MEMORY_INCREASE_ENABLE;
    dma_init_struct.memory_width = DMA_MEMORY_WIDTH_8BIT;
    dma_init_struct.periph_addr = periph_addr;
    dma_init_struct.periph_inc = DMA_PERIPH_INCREASE_DISABLE;
    dma_init_struct.periph_width = DMA_PERIPHERAL_WIDTH_8BIT;
    dma_init_struct.priority = DMA_PRIORITY_ULTRA_HIGH;
    dma_init(p_dma->instance, p_dma->ch, &dma_init_struct);
    dma_memory_to_memory_disable(p_dma->instance, p_dma->ch);
#endif
}

// @brief 配置内存地址
void htd_serials_dma_memory_address_config(gd32_dma_ch_t* p_dma, uint32_t address, uint32_t len)
{
#if defined(SOC_SERIES_GD32F4)
    dma_memory_address_config(p_dma->instance, p_dma->ch, DMA_MEMORY_0, address);
#else
    dma_memory_address_config(p_dma->instance, p_dma->ch, address);
#endif
    dma_transfer_number_config(p_dma->instance, p_dma->ch, len);
}

// @brief 配置内存增长模式
void htd_serials_dma_memory_address_generation_config(gd32_dma_ch_t* p_dma, bool is_crease_enable)
{
#if defined(SOC_SERIES_GD32F4)
    dma_memory_address_generation_config(p_dma->instance, p_dma->ch, is_crease_enable ? DMA_MEMORY_INCREASE_ENABLE : DMA_MEMORY_INCREASE_DISABLE);
#else
    if (is_crease_enable) {
        dma_memory_increase_enable(p_dma->instance, p_dma->ch);
    } else {
        dma_memory_increase_disable(p_dma->instance, p_dma->ch);
    }
#endif
}



