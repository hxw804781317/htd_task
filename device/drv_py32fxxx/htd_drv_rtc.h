// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_DRV_RTC_H_
#define _HTD_DRV_RTC_H_

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// 初始化标记
#define RTC_INIT_FLAG               0xA5B7

// 该值越大，功耗越低, 反之功耗越高，取值范围(0\1\3\7\15\31)；但功耗相差不大
#define RTC_ASYN_PRE_DIV            15

// 是否支持亚秒功能，部分芯片HAL有定义
#if defined(SOC_SERIES_PY32F4)
    #define RTC_SS_SUPPORT          1
#endif /**/
// 是否支持唤醒功能，部分芯片HAL有定义
#if defined(SOC_SERIES_PY32F4)
    #define RTC_WAKEUP_SUPPORT      0
#endif
// 是否支持备份区功能，部分芯片HAL有定义
#if defined(SOC_SERIES_PY32F4)
    #define RTC_BACKUP_SUPPORT      1
#endif



// @brief 获取亚秒频率
uint32_t drv_rtc_ss_freq_get(void);
// @brief 获取当前亚秒
uint32_t drv_rtc_ss_ticks_get(void);
// @brief 使能RTC闹钟
void drv_rtc_alarm_enable_set(bool is_enable, uint32_t tick_seconds);
// @brief 使能RTC唤醒
int32_t drv_rtc_wkup_enable_set(bool is_enable, uint32_t ticks);





#ifdef __cplusplus
}
#endif
#endif /*_HTD_DRV_RTC_H_*/

