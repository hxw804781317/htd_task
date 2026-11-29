// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.common"
#include "htd_device.h"
#include "htd_drv_common.h"


//////////////////////////////////////////////////////////////////////
#if defined(ARCH_ARM_CORTEX_M4) || defined(ARCH_ARM_CORTEX_M3)
// @brief 延迟us
void htd_delay_us(uint32_t us)
{
    if (us == 0) {
        return ;
    }

    extern uint32_t SystemCoreClock;
    uint32_t time_cycles = us * (SystemCoreClock / 1000000);

    // 保存并启动 DWT
    uint32_t core_debug = CoreDebug->DEMCR;
    CoreDebug->DEMCR = core_debug | CoreDebug_DEMCR_TRCENA_Msk;
    // Save the current state of the CTRL register in the DWT block. Make sure
    // that the cycle counter is enabled.
    uint32_t dwt_ctrl = DWT->CTRL;
    DWT->CTRL = dwt_ctrl | DWT_CTRL_CYCCNTENA_Msk;
    // Store start value of the cycle counter.
    uint32_t cyccnt_initial = DWT->CYCCNT;
    // 等待延迟的时间
    while ((DWT->CYCCNT - cyccnt_initial) < time_cycles){}
    // 恢复原始状态
    DWT->CTRL = dwt_ctrl;
    CoreDebug->DEMCR = core_debug;
}

// @brief 延迟毫秒
void htd_delay_ms(uint32_t ms)
{
    while (ms > 5000) {
        htd_delay_us(5000*1000);
        ms -= 5000;
    }
    htd_delay_us(ms * 1000);
}
#endif




//////////////////////////////////////////////////////////////////////
#if 0
static htd_heap_dev_t* m_drv_heap = NULL;

// @brief 申请内存
void* htd_drv_malloc(uint32_t size)
{
    void* p_ptr = NULL;
    if (m_drv_heap) {
        p_ptr = m_drv_heap->alloc_handle(m_drv_heap, size, htd_drv_malloc);
        if (p_ptr) {
            return p_ptr;
        }
    }
    return NULL;
}

// @brief 释放内存
void htd_drv_free(void* p_ptr)
{
    if (m_drv_heap) {
        m_drv_heap->free_handle(p_ptr);
    }
}

// @brief 初始化堆
int32_t htd_drv_heap_init(void)
{
    m_drv_heap = htd_heap_ff_init((void*)RAMDTCM_BASE, RAMDTCM_SIZE);
    ASSERT(m_drv_heap);
    return 0;
}
DEVICE_INIT_FUNC_REGISTER(htd_drv_heap_init);

#else
// @brief 申请内存
void* htd_drv_malloc(uint32_t size)
{
    return htd_malloc(size);
}
// @brief 释放内存
void htd_drv_free(void* p_ptr)
{
    htd_free(p_ptr);
}
#endif



//////////////////////////////////////////////////////////////////////
// @brief 获取时钟频率(单位HZ)
uint32_t htd_rcc_freq_hz_get(void)
{
    return rcu_clock_freq_get(CK_SYS);
}

// @brief 获取芯片id
uint32_t htd_mcu_id_get(uint8_t* p_id, uint32_t id_len)
{
    if (id_len > UID_LEN) {
        id_len = UID_LEN;
    }
    memcpy(p_id, (void*)UID_BASE, id_len);
    return id_len;
}

// @brief 获取内存堆信息，返回总共多少个内存堆
// @param idx 第几块内存，partition_count 获取多少块内存信息
uint32_t htd_heap_partition_get(htd_ram_partition_t* p_info, uint32_t partition_count, uint32_t idx)
{
    htd_ram_partition_t* p_start = p_info;

#ifdef SRAM_BASE
    if (idx == 0) {
        if (partition_count) {
            p_info->addr = HTD_HEAP_BEGIN;
            p_info->size = SRAM_BASE + SRAM_SIZE- HTD_HEAP_BEGIN;
            partition_count--;
            p_info++;
        }
    } else {
        idx--;
    }
#endif
    return p_info - p_start;
}

// @brief 显示设备信息
void htd_dev_info_show(void)
{
    
}


