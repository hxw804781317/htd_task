// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.common"
#include "htd_drv_common.h"
#include "htd_device.h"


//////////////////////////////////////////////////////////////////////
#if defined(ARCH_ARM_CORTEX_M4) || defined(ARCH_ARM_CORTEX_M3) || defined(ARCH_ARM_CORTEX_M7) 
// @brief 延迟us
void htd_delay_us(uint32_t us)
{
    if (us == 0) {
        return ;
    }
    extern uint32_t SystemCoreClock;
    uint32_t cycles = us * (SystemCoreClock / 1000000);

    uint32_t core_debug = CoreDebug->DEMCR;
    CoreDebug->DEMCR = core_debug | CoreDebug_DEMCR_TRCENA_Msk;
    // Save the current state of the CTRL register in the DWT block. Make sure
    // that the cycle counter is enabled.
    uint32_t dwt_ctrl = DWT->CTRL;
    DWT->CTRL = dwt_ctrl | DWT_CTRL_CYCCNTENA_Msk;
    // Store start value of the cycle counter.
    uint32_t cyccnt_initial = DWT->CYCCNT;
    // 等待延迟的时间
    while ((DWT->CYCCNT - cyccnt_initial) < cycles){}
    // 恢复原始状态
    DWT->CTRL = dwt_ctrl;
    CoreDebug->DEMCR = core_debug;
}

// @brief 延迟毫秒
void htd_delay_ms(uint32_t ms)
{
    // 4200, SystemCoreClock 不能超过1000000000，也就是1G，否则有可能溢出
    while (ms > 4200) {
        htd_delay_us(4200 * 1000);
        ms -= 4200;
    }
    htd_delay_us(ms * 1000);
}
#endif




//////////////////////////////////////////////////////////////////////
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



//////////////////////////////////////////////////////////////////////
// @brief 获取时钟频率(单位HZ)
uint32_t htd_rcc_freq_hz_get(void)
{
    uint32_t clock_source = RCC->CFGR & RCC_CFGR_SWS;
    if (clock_source == RCC_CFGR_SWS_HSI) {
        return HSI_VALUE;
    }
    if (clock_source == RCC_CFGR_SWS_HSE) {
        return HSE_VALUE;
    }
#ifdef RCC_CFGR_SWS_PLL
    if (clock_source == RCC_CFGR_SWS_PLL) {
        return HAL_RCC_GetSysClockFreq(); // This function returns the PLL clock frequency
    }
#endif
#ifdef RCC_CFGR_SWS_PLL1
    if (clock_source == RCC_CFGR_SWS_PLL1) {
        return HAL_RCC_GetSysClockFreq(); // This function returns the PLL clock frequency
    }
#endif

    ASSERT(0);
    return 0;
}

// @brief 获取芯片id
uint32_t htd_mcu_id_get(uint8_t* p_id, uint32_t id_len)
{
    uint32_t val;
    uint32_t copy_len;
    uint8_t* p_start = p_id;
    if (id_len) {
        val = HAL_GetUIDw2();
        copy_len = sizeof(uint32_t);
        if (id_len < copy_len) {
            copy_len = id_len;
        }
        htd_memcpy(p_id, &val, copy_len);
        p_id += copy_len;
        id_len -= copy_len;
    }
    if (id_len) {
        val = HAL_GetUIDw1();
        copy_len = sizeof(uint32_t);
        if (id_len < copy_len) {
            copy_len = id_len;
        }
        htd_memcpy(p_id, &val, copy_len);
        p_id += copy_len;
        id_len -= copy_len;
    }
    if (id_len) {
        val = HAL_GetUIDw0();
        copy_len = sizeof(uint32_t);
        if (id_len < copy_len) {
            copy_len = id_len;
        }
        htd_memcpy(p_id, &val, copy_len);
        p_id += copy_len;
        id_len -= copy_len;
    }
    return (uint32_t)(p_id - p_start);
}

// @brief 获取内存堆信息，返回总共多少个内存堆
// @param idx 第几块内存，partition_count 获取多少块内存信息
uint32_t htd_heap_partition_get(htd_ram_partition_t* p_info, uint32_t partition_count, uint32_t idx)
{
    htd_ram_partition_t* p_start = p_info;

#ifdef D1_AXISRAM_BASE
    // 第一块 AXI
    if (idx == 0) {
        if (partition_count) {
            p_info->addr = HTD_HEAP_BEGIN;
            p_info->size = D1_AXISRAM_BASE + D1_AXISRAM_SIZE - HTD_HEAP_BEGIN;
            partition_count--;
            p_info++;
        }
    } else {
        idx--;
    }
#endif
#ifdef D2_AHBSRAM_BASE
    // 第二块；SRAM1+SRAM2+SRAM3
    if (idx == 0) {
        if (partition_count) {
            p_info->addr = D2_AHBSRAM_BASE;
            p_info->size = D2_AHBSRAM_SIZE;  
            partition_count--;
            p_info++;
        }
    } else {
        idx--;
    }
#endif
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
    return (uint32_t)(p_info - p_start);
}

// @brief 显示设备信息
void htd_dev_info_show(void)
{
    
}


