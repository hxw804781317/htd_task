// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.wdt"
#include "htd_drv_common.h"
#include "htd_device.h"


#if defined(BSP_USING_WDT) && defined(IWDG) && 1
//////////////////////////////////////////////////////////////////////
#if 0
    IWDG 独立看门狗，使用内部时钟LSI，40000HZ；计数器递减至0时触发复位
    WWDG 窗口看门狗，使用PCLK1时钟，默认36*1000*1000HZ；计数器递减超出窗口则复位
    WWDG在计数器降至0x40时支持提前唤醒中断，可用于紧急数据备份；IWDG无此功能
    IWDG适合监控系统级异常（如死循环、硬件故障），WWDG更适合软件时效性监测（如防止程序长时间阻塞）
#endif


// @brief 初始化看门狗
int32_t htd_dev_wdt_init(void)
{
    ASSERT(LSI_VALUE > 0);

    // 使能
    LL_IWDG_Enable(IWDG);
    // 允许写入
    LL_IWDG_EnableWriteAccess(IWDG);
    // 设置分频
    LL_IWDG_SetPrescaler(IWDG, IWDG_PRESCALER_256);
    // 设置重载值
    uint32_t reload_count = BSP_WDT_TIMEOUT_MS * LSI_VALUE / 256;
    LL_IWDG_SetReloadCounter(IWDG, reload_count);
    // 等待看门狗运行起来
    uint32_t start_tick = HAL_GetTick();
    while (!LL_IWDG_IsReady(IWDG)) {
        if ((HAL_GetTick() - start_tick) > 48) {
            return -1;
        }
    }
    // 喂狗
    htd_dev_wdt_feed();
    return 0;
}

// @brief 去初始化看门狗
int32_t htd_dev_wdt_deinit(void)
{
    return 0;
}

// @brief 喂狗
void htd_dev_wdt_feed(void)
{
    LL_IWDG_ReloadCounter(IWDG);
}

#endif /**/

