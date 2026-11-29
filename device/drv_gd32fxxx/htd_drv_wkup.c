// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
//#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.wkup"
#include "htd_drv_common.h"
#include "htd_device.h"
#include "htd_drv_wkup.h"
#include "htd_drv_rtc.h"


#if defined(SOC_SERIES_GD32F4)              // 使用RTC唤醒(精准), 亚秒计时(精准)
//////////////////////////////////////////////////////////////////////
static uint32_t m_rtc_int_count = 0;


// @brief 获取亚秒ticks数
static uint32_t htd_wkup_timer_ticks_get(void)
{
    uint32_t sub_seconds = drv_rtc_ss_ticks_get();
    htd_time_t cdr = htd_rtc_time_get();
    uint32_t seconds = cdr.hour * 3600 + cdr.min * 60 + cdr.second;
    uint32_t ticks = seconds * drv_rtc_ss_freq_get() + sub_seconds;
    print_debug("seconds=%u, ticks=%u, SubSeconds=%u", seconds, ticks, sub_seconds);
    return ticks;
}

// @brief 休眠毫秒转ticks数
uint32_t htd_wkup_timer_ms2ticks(uint32_t time_ms)
{
    return time_ms * drv_rtc_ss_freq_get() / 1000;
}

// @brief 唤醒ticks数转毫秒 
uint32_t htd_wkup_timer_ticks2ms(uint32_t ticks)
{
    return 1000 * ticks / drv_rtc_ss_freq_get();
}

// @brief 设置多少个毫秒后唤醒系统, 休眠前调用；返回0表示不能进入休眠
uint32_t htd_wkup_timer_ms_set(uint32_t time_ms)
{
    if (time_ms == 0) {
        return 0;
    }
    
    // 记录当前亚秒时间点
    uint32_t now_ticks = htd_wkup_timer_ticks_get();
    // 配置唤醒
    uint32_t ticks = time_ms * drv_rtc_ss_freq_get() / 1000;
    if (ticks > 0xffff) {
        ticks = 0xffff;
    }
    // 使能RTC唤醒中断
    if (0 != drv_rtc_wkup_enable_set(true, ticks)) {
        ASSERT(0);
        return 0;
    }
    
    print_debug("wkup timer: time_ms=%u, ticks=%u", time_ms, ticks);
    return now_ticks;
}

// @brief 获取休眠了多少ticks数，唤醒后调用
uint32_t htd_wkup_timer_sleep_ticks_get(uint32_t prev_ticks)
{
    uint32_t diff_ticks, max_ticks;
    uint32_t now_ticks; 
    // 禁用唤醒
    drv_rtc_wkup_enable_set(false, 0);
    // 计算耗时
    now_ticks = htd_wkup_timer_ticks_get(); 
    if (prev_ticks <= now_ticks) {
        diff_ticks = now_ticks - prev_ticks;
    } else {
        max_ticks = 24 * 3600 * drv_rtc_ss_freq_get();
        diff_ticks = max_ticks - prev_ticks + now_ticks;
    }
    print_debug("m_int_count=%d. ticks=%u->%u, diff_ticks=%u", m_rtc_int_count, prev_ticks, now_ticks, diff_ticks);
    return diff_ticks;
}

// @brief 初始化唤醒定时器
int32_t htd_wkup_timer_init(void)
{
    return 0;
}

// @brief RTC 唤醒中断
void RTC_WKUP_IRQHandler(void)
{
    if (rtc_flag_get(RTC_FLAG_WT) != RESET) {
        m_rtc_int_count++;
        drv_rtc_wkup_enable_set(false, 0);
    }
}

#elif defined(SOC_SERIES_GD32F1) || defined(SOC_SERIES_GD32F2) || defined(SOC_SERIES_GD32F3)
// 使用RTC闹钟秒唤醒(不精准), 亚秒计时(精准)
//////////////////////////////////////////////////////////////////////
static uint32_t m_alarm_int_count = 0;

// @brief 休眠毫秒转ticks数
uint32_t htd_wkup_timer_ms2ticks(uint32_t time_ms)
{
    return time_ms * drv_rtc_ss_freq_get() / 1000;
}

// @brief 唤醒ticks数转毫秒 
uint32_t htd_wkup_timer_ticks2ms(uint32_t ticks)
{
    return 1000 * ticks / drv_rtc_ss_freq_get();
}

// @brief 设置多少个毫秒后唤醒系统, 休眠前调用；返回0表示不能进入休眠
uint32_t htd_wkup_timer_ms_set(uint32_t time_ms)
{
    // 计算目标秒数
    uint32_t ss_freq = drv_rtc_ss_freq_get();
    uint32_t now_seconds = htd_rtc_timestamps_get();
    uint32_t now_ticks = drv_rtc_ss_ticks_get();
    uint32_t dst_ticks = now_ticks + htd_wkup_timer_ms2ticks(time_ms);
    uint32_t add_seconds = dst_ticks / ss_freq;
    if (add_seconds == 0) {
        print_warning("now_ticks=%u, dst_ticks=%u", now_ticks, dst_ticks);
        return 0;
    }

    // 提前唤醒
    add_seconds--;
    if (add_seconds == 0 && now_ticks > ss_freq - 100) {
        // 这里有一定的风险，如果有中断执行时间太长超过100ticks，这里有可能导致配置的闹钟唤醒已经过了
        return 0;
    }
    
    // 闹钟时间
    uint32_t dst_seconds = now_seconds + add_seconds;
    print_debug("now_seconds=%u, add_seconds=%u, ss_ticks=%u", now_seconds, add_seconds, now_ticks);
    drv_rtc_alarm_enable_set(true, dst_seconds);

    now_ticks = (now_seconds % (24*3600)) * ss_freq + now_ticks;
    return now_ticks;
}

// @brief 获取休眠了多少ticks数，唤醒后调用
uint32_t htd_wkup_timer_sleep_ticks_get(uint32_t prev_ticks)
{
    uint32_t ss_freq = drv_rtc_ss_freq_get();
    uint32_t now_ticks = drv_rtc_ss_ticks_get(); 
    uint32_t now_seconds = htd_rtc_timestamps_get();
    now_ticks = (now_seconds % (24*3600)) * ss_freq + now_ticks;
    
    // 计算耗时
    uint32_t diff_ticks, max_ticks;
    if (prev_ticks <= now_ticks) {
        diff_ticks = now_ticks - prev_ticks;
    } else {
        max_ticks = 24 * 3600 * ss_freq;
        diff_ticks = max_ticks - prev_ticks + now_ticks;
    }
    print_debug("now_seconds=%u->%u, ticks=%u->%u, diff_ticks=%u, m_alarm_int_count=%u", now_seconds, htd_rtc_timestamps_get(), prev_ticks, now_ticks, diff_ticks, m_alarm_int_count);
    return diff_ticks;
}

// @brief RTC 闹钟中断
void RTC_Alarm_IRQHandler(void)
{
    if (SET == rtc_flag_get(RTC_FLAG_ALARM)) {
        drv_rtc_alarm_enable_set(false, 0);
        m_alarm_int_count++;
    }
}

// @brief 初始化唤醒定时器
int32_t htd_wkup_timer_init(void)
{
    drv_rtc_alarm_enable_set(false, 0);
    return 0;
}

#else   
//////////////////////////////////////////////////////////////////////
    #error "Please select one wake up type."
#endif

