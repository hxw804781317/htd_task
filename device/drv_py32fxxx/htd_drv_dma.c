// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.dma"
#include "htd_drv_common.h"
#include "htd_device.h"
#include "htd_drv_dma.h"


//////////////////////////////////////////////////////////////////////
static dma_irq_handle_t dma_irq_handle_table[DMA1_CH_MAX+DMA2_CH_MAX] = {NULL};


// @brief 获取未使用的 DMA 通道信息 
static int32_t dma_ch_register(py32_dma_ch_t* p_info, dma_irq_handle_t handle)
{
    ASSERT(p_info);
    ASSERT(handle);

    uint32_t position = 0;
    uint32_t idx;
    for (idx=0; idx<ARRAY_COUNT(dma_irq_handle_table); ++idx) {
        if (dma_irq_handle_table[idx] == NULL) {
            dma_irq_handle_table[idx] = handle;
            break;
        }
    }
    if (idx >= ARRAY_COUNT(dma_irq_handle_table)) {
        ASSERT(0);
        return -(ERROR_CODE_INVALID_PARAM);
    }
    
#if defined(DMA1_Channel1)
    if (idx == position) {
        p_info->irqn = DMA1_Channel1_IRQn;
        p_info->channel = LL_DMA_CHANNEL_1;
        p_info->instance = DMA1_Channel1;
        return 0;
    }
    position++;
#endif /*defined(DMA1_Channel1)*/
#if defined(DMA1_Channel2)
    if (idx == position) {
        p_info->channel = LL_DMA_CHANNEL_2;
        p_info->irqn = DMA1_Channel2_IRQn;
        p_info->instance = DMA1_Channel2;
        return 0;
    }
    position++;
#endif /*defined(DMA1_Channel2)*/
#if defined(DMA1_Channel3)
    if (idx == position) {
        p_info->channel = LL_DMA_CHANNEL_3;
        p_info->irqn = DMA1_Channel3_IRQn;
        p_info->instance = DMA1_Channel3;
        return 0;
    }
    position++;
#endif /*defined(DMA1_Channel3)*/
#if defined(DMA1_Channel4)
    if (idx == position) {
        p_info->channel = LL_DMA_CHANNEL_4;
        p_info->irqn = DMA1_Channel4_IRQn;
        p_info->instance = DMA1_Channel4;
        return 0;
    }
    position++;
#endif /*defined(DMA1_Channel4)*/
#if defined(DMA1_Channel5)
    if (idx == position) {
        p_info->channel = LL_DMA_CHANNEL_5;
        p_info->irqn = DMA1_Channel5_IRQn;
        p_info->instance = DMA1_Channel5;
        return 0;
    }
    position++;
#endif /*defined(DMA1_Channel5)*/
#if defined(DMA1_Channel6)
    if (idx == position) {
        p_info->channel = LL_DMA_CHANNEL_6;
        p_info->irqn = DMA1_Channel6_IRQn;
        p_info->instance = DMA1_Channel6;
        return 0;
    }
    position++;
#endif /*defined(DMA1_Channel6)*/
#if defined(DMA1_Channel7)
    if (idx == position) {
        p_info->channel = LL_DMA_CHANNEL_7;
        p_info->irqn = DMA1_Channel7_IRQn;
        p_info->instance = DMA1_Channel7;
        return 0;
    }
    position++;
#endif /*defined(DMA1_Channel7)*/
#if defined(DMA2_Channel1)
    if (idx == position) {
        p_info->channel = LL_DMA_CHANNEL_1;
        p_info->irqn = DMA2_Channel1_IRQn;
        p_info->instance = DMA2_Channel1;
        return 0;
    }
    position++;
#endif /*defined(DMA2_Channel1)*/
#if defined(DMA2_Channel2)
    if (idx == position) {
        p_info->channel = LL_DMA_CHANNEL_2;
        p_info->irqn = DMA2_Channel2_IRQn;
        p_info->instance = DMA2_Channel2;
        return 0;
    }
    position++;
#endif /*defined(DMA2_Channel2)*/
#if defined(DMA2_Channel3)
    if (idx == position) {
        p_info->channel = LL_DMA_CHANNEL_3;
        p_info->irqn = DMA2_Channel3_IRQn;
        p_info->instance = DMA2_Channel3;
        return 0;
    }
    position++;
#endif /*defined(DMA2_Channel3)*/
#if defined(DMA2_Channel4)
    if (idx == position) {
        p_info->channel = LL_DMA_CHANNEL_4;
        p_info->irqn = DMA2_Channel4_IRQn;
        p_info->instance = DMA2_Channel4;
        return 0;
    }
    position++;
#endif /*defined(DMA2_Channel4)*/
#if defined(DMA2_Channel5)
    if (idx == position) {
        p_info->channel = LL_DMA_CHANNEL_5;
        p_info->irqn = DMA2_Channel5_IRQn;
        p_info->instance = DMA2_Channel5;
        return 0;
    }
    position++;
#endif /*defined(DMA2_Channel5)*/
#if defined(DMA2_Channel6)
    if (idx == position) {
        p_info->channel = LL_DMA_CHANNEL_6;
        p_info->irqn = DMA2_Channel6_IRQn;
        p_info->instance = DMA2_Channel6;
        return 0;
    }
    position++;
#endif /*defined(DMA2_Channel6)*/
#if defined(DMA2_Channel7)
    if (idx == position) {
        p_info->channel = LL_DMA_CHANNEL_7;
        p_info->irqn = DMA2_Channel7_IRQn;
        p_info->instance = DMA2_Channel7;
        return 0;
    }
    position++;
#endif /*defined(DMA2_Channel7)*/
    ASSERT(0);
    return -(ERROR_CODE_INVALID_PARAM);
}

// @brief 注销通道号
static void dma_ch_unregister(dma_irq_handle_t handle)
{
    for (uint32_t idx=0; idx < ARRAY_COUNT(dma_irq_handle_table); ++idx) {
        if (dma_irq_handle_table[idx] == handle) {
            dma_irq_handle_table[idx] = NULL;
            return;
        }
    }
}

// @brief DMA 中断句柄
static void dma_channel_irq_handle(uint32_t idx)
{
    if (idx < ARRAY_COUNT(dma_irq_handle_table) && dma_irq_handle_table[idx]) {
        dma_irq_handle_table[idx]();
    }
}

#if defined(DMA1_Channel1)
    // @brief DMA1 channel1 中断
    void DMA1_Channel1_IRQHandler(void){dma_channel_irq_handle(0);}
#endif /*defined(DMA1_Channel1)*/
#if defined(DMA1_Channel2)
    // @brief DMA1 channel2 中断
    void DMA1_Channel2_IRQHandler(void){dma_channel_irq_handle(1);}
#endif /*defined(DMA1_Channel2)*/
#if defined(DMA1_Channel3)
    // @brief DMA1 channel3 中断
    void DMA1_Channel3_IRQHandler(void){dma_channel_irq_handle(2);}
#endif /*defined(DMA1_Channel3)*/
#if defined(DMA1_Channel4)
    // @brief DMA1 channel4 中断
    void DMA1_Channel4_IRQHandler(void){dma_channel_irq_handle(3);}
#endif /*defined(DMA1_Channel4)*/
#if defined(DMA1_Channel5)
    // @brief DMA1 channel5 中断
    void DMA1_Channel5_IRQHandler(void){dma_channel_irq_handle(4);}
#endif /*defined(DMA1_Channel5)*/
#if defined(DMA1_Channel6)
    // @brief DMA1 channel6 中断
    void DMA1_Channel6_IRQHandler(void){dma_channel_irq_handle(5);}
#endif /*defined(DMA1_Channel6)*/
#if defined(DMA1_Channel7)
    // @brief DMA1 channel7 中断
    void DMA1_Channel7_IRQHandler(void){dma_channel_irq_handle(6);}
#endif /*defined(DMA1_Channel7)*/
#if defined(DMA2_Channel1)
    // @brief DMA2 channel1 中断
    void DMA2_Channel1_IRQHandler(void){dma_channel_irq_handle(7);}
#endif /*defined(DMA2_Channel1)*/
#if defined(DMA2_Channel2)
    // @brief DMA2 channel2 中断
    void DMA2_Channel2_IRQHandler(void){dma_channel_irq_handle(8);}
#endif /*defined(DMA2_Channel2)*/
#if defined(DMA2_Channel3)
    // @brief DMA2 channel3 中断
    void DMA2_Channel3_IRQHandler(void){dma_channel_irq_handle(9);}
#endif /*defined(DMA2_Channel3)*/

#if defined(SOC_SERIES_PY32F403XX)
    #if defined(DMA2_Channel4) || defined(DMA2_Channel5)
        // @brief DMA2_4_5 中断
        void DMA2_Channel4_5_IRQHandler(void) {
            if (DMA2->ISR & (DMA_ISR_GIF4|DMA_ISR_TCIF4|DMA_ISR_HTIF4|DMA_ISR_TEIF4)) {
                dma_channel_irq_handle(10);
            }
            if (DMA2->ISR & (DMA_ISR_GIF5|DMA_ISR_TCIF5|DMA_ISR_HTIF5|DMA_ISR_TEIF5)) {
                dma_channel_irq_handle(11);
            }
        }
    #endif
#else
    #if defined(DMA2_Channel4)
        // @brief DMA2 channel4 中断
        void DMA2_Channel4_IRQHandler(void){dma_channel_irq_handle(10);}
    #endif /*defined(DMA2_Channel4)*/
    #if defined(DMA2_Channel5)
        // @brief DMA2 channel5 中断
        void DMA2_Channel5_IRQHandler(void){dma_channel_irq_handle(11);}
    #endif /*defined(DMA2_Channel5)*/
#endif

#if defined(DMA2_Channel6)
    // @brief DMA2 channel6 中断
    void DMA2_Channel6_IRQHandler(void){dma_channel_irq_handle(12);}
#endif /*defined(DMA2_Channel6)*/
#if defined(DMA2_Channel7)
    // @brief DMA2 channel7 中断
    void DMA2_Channel7_IRQHandler(void){dma_channel_irq_handle(13);}
#endif /*defined(DMA2_Channel7)*/


// @brief 获取未使用的 DMA 通道信息 
int32_t drv_dma_ch_register(bool is_ll, py32_dma_ch_t* p_info, void* handle)
{
    int32_t ret = dma_ch_register(p_info, (dma_irq_handle_t)handle);
    if (is_ll) {
        if ((uintptr_t)p_info->instance >= DMA2_BASE) {
            p_info->ll_instance = DMA2;
        } else {
            p_info->ll_instance = DMA1;
        }
    }
    return ret;
}
// @brief 清空通道号
void drv_dma_ch_unregister(void* handle)
{
    dma_ch_unregister((dma_irq_handle_t)handle);
}

// @brief DMA 映射
void drv_dma_ch_map(DMA_TypeDef* instance, uint32_t ll_dma_channel, uint32_t MapReqNum)
{
    uint32_t position;  
    
    assert_param(IS_DMA_MAP_VALUE(MapReqNum));
    __HAL_RCC_SYSCFG_CLK_ENABLE();
    
    if (instance == DMA1) {
        position = ll_dma_channel - 1;
    } else {
        position = ll_dma_channel + 6;
    }
    MODIFY_REG((SYSCFG->CFGR[2 + (position >> 2)]), (0x7F << (8u * (position & 0x03u))), (MapReqNum << (8u * (position & 0x03u))));
}


