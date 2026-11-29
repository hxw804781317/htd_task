// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.rtc"
#include "htd_drv_common.h"
#include "htd_device.h"
#include "htd_drv_rtc.h"


#if defined(BSP_USING_RTC) && defined(RTC) && defined(RTC_DATE)
//////////////////////////////////////////////////////////////////////
// @brief 
static uint8_t byte2bcd(uint8_t number)
{
    uint32_t bcd = 0U;
    while (number >= 10U) {
        bcd++;
        number -= 10U;
    }
    return ((uint8_t)(bcd << 4U) | number);
}

// @brief 
static uint8_t bcd2byte(uint8_t number)
{
    uint32_t tens = 0U;
    tens = (((uint32_t)number & 0xF0U) >> 4U) * 10U;
    return (uint8_t)(tens + ((uint32_t)number & 0x0FU));
}

// @brief 同步RTC寄存器(休眠唤醒后需要调用一次)
void htd_rtc_register_sync_wait(void)
{
    rtc_register_sync_wait();
}

// @brief 设置时间(年月日时分秒)
int32_t htd_rtc_time_set(htd_time_t* p_time)
{
#if defined(BSP_CLOCK_USE_XTAL32768)
    uint32_t rtc_freq = LXTAL_VALUE;
#else
    uint32_t rtc_freq = IRC32K_VALUE;
#endif
    
    rtc_parameter_struct rtc_initpara;
    rtc_initpara.factor_asyn = RTC_ASYN_PRE_DIV;
    rtc_initpara.factor_syn = rtc_freq / (RTC_ASYN_PRE_DIV+1) - 1;
    rtc_initpara.day_of_week = RTC_SATURDAY;
    rtc_initpara.display_format = RTC_24HOUR;
    rtc_initpara.am_pm = RTC_AM;
    rtc_initpara.year = byte2bcd(p_time->year - 2000);
    rtc_initpara.month = byte2bcd(p_time->month);
    rtc_initpara.date = byte2bcd(p_time->day);
    rtc_initpara.hour = byte2bcd(p_time->hour);
    rtc_initpara.minute = byte2bcd(p_time->min);
    rtc_initpara.second = byte2bcd(p_time->second);
    rtc_initpara.day_of_week = (p_time->wday == 0 || p_time->wday > 6) ? 7 : p_time->wday;
    rtc_init(&rtc_initpara);
    return 0;
}

// @brief 获取当前的时间(年月日时分秒)
htd_time_t htd_rtc_time_get(void)
{
    htd_time_t time;
    rtc_parameter_struct rtc_initpara_struct;
    
    // 等待寄存器同步标志RSF=1，保证读取稳定
    rtc_current_time_get(&rtc_initpara_struct);
    
    time.second = bcd2byte(rtc_initpara_struct.second);
    time.min = bcd2byte(rtc_initpara_struct.minute);
    time.hour = bcd2byte(rtc_initpara_struct.hour);
    time.day = bcd2byte(rtc_initpara_struct.date);
    time.month = bcd2byte(rtc_initpara_struct.month);
    time.year = bcd2byte(rtc_initpara_struct.year) + 2000;
    time.wday = rtc_initpara_struct.day_of_week;
    if (time.wday > 6) {
        time.wday = 0;
    }
    return time;
}

// @brief 获取当前的时间戳
uint32_t htd_rtc_timestamps_get(void)
{
    htd_time_t time = htd_rtc_time_get();
    return htd_time2timestamps(&time);
}

// @brief 备份区数据; 
// @param bkp_idx 备份区序号
// @return 返回获取到的数据长度
int32_t htd_rtc_bkp_data_get(uint8_t bkp_idx, uint8_t* p_data, uint32_t data_len)
{
#ifdef RTC_BACKUP_SUPPORT
    if (bkp_idx + 1 < RTC_BKP_NUMBER) {
        uint32_t addr = (uint32_t)&RTC_BKP0 + ((bkp_idx+1) * sizeof(void*));
        uint16_t data = *(uint32_t*)addr;
        memcpy(p_data, &data, sizeof(uint16_t));
        return sizeof(uint16_t);
    } 
#endif
    return 0;
}

// @brief 设置备份区数据
// @param bkp_idx 备份区序号
// @return 返回设置的数据长度
int32_t htd_rtc_bkp_data_set(uint8_t bkp_idx, const uint8_t* p_data, uint32_t data_len)
{
#ifdef RTC_BACKUP_SUPPORT
    if (bkp_idx + 1 < RTC_BKP_NUMBER) {
        uint32_t addr = (uint32_t)&RTC_BKP0 + ((bkp_idx+1) * sizeof(void*));
        uint32_t data;
        if (data_len == 1) {
            data = p_data[0];
        } else {
            data = *(uint16_t*)p_data;
            data_len = sizeof(uint16_t);
        }
        *(uint32_t*)addr = data;
        return data_len;
    } 
#endif
    return 0;
}

// @brief 配置RTC
static void drv_rtc_clock_config(void)
{
    // 配置时钟
#if defined(BSP_CLOCK_USE_XTAL32768)
    rcu_osci_on(RCU_LXTAL);
    if (SUCCESS != rcu_osci_stab_wait(RCU_LXTAL)) {
        ASSERT(0);
    }
    rcu_rtc_clock_config(RCU_RTCSRC_LXTAL);
#else
    rcu_osci_on(RCU_IRC32K);
    if (SUCCESS != rcu_osci_stab_wait(RCU_IRC32K)) {
        ASSERT(0);
    }
    rcu_rtc_clock_config(RCU_RTCSRC_IRC32K);
#endif
    // 使能时钟
    rcu_periph_clock_enable(RCU_RTC);
    htd_rtc_register_sync_wait();
}


// @brief 初始化 RTC
int32_t htd_rtc_init(uint32_t start_timestamps)
{
    // 使能电源管理时钟
    rcu_periph_clock_enable(RCU_PMU);
    // 使能备份域写入
    pmu_backup_write_enable();
    // 配置时钟
    drv_rtc_clock_config();

#if 1
    if (RTC_BKP0 == RTC_INIT_FLAG) {
        return 0;
    } 
#endif

    // 配置唤醒
    rtc_wakeup_clock_set(WAKEUP_RTCCK_DIV16);
    rtc_wakeup_disable();

    // 设置默认的rtc时间
    htd_time_t time;
    if (start_timestamps == 0xffffffff) {
        time.year = __YEAR__;
        time.month = __MONTH__;
        time.day = __DAY__;
        time.hour = __HOUR__;
        time.min = __MINUTE__;
        time.second = __SECOND__;
        start_timestamps = htd_time2timestamps(&time);
        time.wday = htd_timestamps2week(start_timestamps);
    } else {
        htd_timestamps2time(start_timestamps, &time);
    }
    htd_rtc_time_set(&time);
    // 写入备份域标记
    RTC_BKP0 = RTC_INIT_FLAG;
    print_warning("set rtc time: %04d-%02d-%02d %02d-%02d-%02d", time.year, time.month, time.day, time.hour, time.min, time.second);
    return 0;
}

// @brief 获取亚秒频率
uint32_t drv_rtc_ss_freq_get(void)
{
#if defined(BSP_CLOCK_USE_XTAL32768)
    return (LXTAL_VALUE / (RTC_ASYN_PRE_DIV + 1));
#else
    return (IRC32K_VALUE / (RTC_ASYN_PRE_DIV + 1));
#endif
}

// @brief 获取当前亚秒
uint32_t drv_rtc_ss_ticks_get(void)
{
    return drv_rtc_ss_freq_get() - rtc_subsecond_get();
}

// @brief 使能RTC唤醒
int32_t drv_rtc_wkup_enable_set(bool is_enable, uint32_t ticks)
{
    // 清除RTC闹钟标志
    rtc_flag_clear(RTC_FLAG_WT);
    // 清除 EXTI_22 挂起标志，防止重复触发
    exti_flag_clear(EXTI_22);
    if (is_enable) {
        exti_init(EXTI_22, EXTI_INTERRUPT, EXTI_TRIG_RISING);
        
        if (SUCCESS != rtc_wakeup_timer_set(ticks)) {
            return -1;
        }
        rtc_wakeup_enable();
        nvic_irq_enable(RTC_WKUP_IRQn, 0, 0);
        rtc_interrupt_enable(RTC_INT_WAKEUP);
    } else {
        nvic_irq_disable(RTC_WKUP_IRQn);
        rtc_interrupt_disable(RTC_INT_WAKEUP);
        rtc_wakeup_disable();
    }
    return 0;
}
#endif /*defined(BSP_USING_RTC) && defined(RTC) && defined(RTC_DATE)*/

