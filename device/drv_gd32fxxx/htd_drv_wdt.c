// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.wdt"
#include "htd_drv_common.h"
#include "htd_device.h"


#if defined(BSP_USING_WDT) && defined(FWDGT) && 1
//////////////////////////////////////////////////////////////////////
#if 0
    FWDG 独立看门狗，使用内部时钟LSI，40000HZ；计数器递减至0时触发复位
    WWDG 窗口看门狗，使用PCLK1时钟，默认36*1000*1000HZ；计数器递减超出窗口则复位
    WWDG在计数器降至0x40时支持提前唤醒中断，可用于紧急数据备份；IWDG无此功能
    FWDG适合监控系统级异常（如死循环、硬件故障），WWDG更适合软件时效性监测（如防止程序长时间阻塞）
#endif

#if defined(IRC40K_VALUE)
    #define WDT_CLK_FREQ        IRC40K_VALUE
#elif defined(IRC32K_VALUE)
    #define WDT_CLK_FREQ        IRC32K_VALUE
#endif

// @brief 启动看门狗
int32_t drv_wdt_init(uint32_t timeout_ms)
{
    ASSERT(WDT_CLK_FREQ > 0);
    // 使能时钟
    // rcu_periph_clock_enable(RCU_FWDGT);
    // 配置看门狗时间
    uint32_t count = timeout_ms / (WDT_CLK_FREQ / 64);
    fwdgt_config(count, FWDGT_PSC_DIV64);
    // 使能看门狗
    fwdgt_enable();

    fwdgt_counter_reload();
    return 0;
}

// @brief 
int32_t drv_wdt_deinit(void)
{
    // GD32 独立看门狗一旦开启，无法软件关闭
    return 0;
}

// @brief 喂狗
void drv_wdt_feed(void)
{
    fwdgt_counter_reload();
}
#endif /**/

