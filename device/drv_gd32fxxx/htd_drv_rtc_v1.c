// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.rtc"
#include "htd_drv_common.h"
#include "htd_device.h"
#include "htd_drv_rtc.h"


#if defined(BSP_USING_RTC) && defined(RTC) && (!defined(RTC_DATE))
//////////////////////////////////////////////////////////////////////
// @brief 同步RTC寄存器(休眠唤醒后需要调用一次)
void htd_rtc_register_sync_wait(void)
{
    rtc_register_sync_wait();
}

// @brief 获取当前的时间戳
uint32_t htd_rtc_timestamps_get(void)
{
    return rtc_counter_get();
}

// @brief 设置时间(年月日时分秒)
int32_t htd_rtc_time_set(htd_time_t* p_time)
{
    uint32_t timestamps = htd_time2timestamps(p_time);
    rtc_counter_set(timestamps);
    rtc_lwoff_wait();
    return 0;
}

// @brief 备份区数据; 
// @param bkp_idx 备份区序号
// @return 返回获取到的数据长度
int32_t htd_rtc_bkp_data_get(uint8_t bkp_idx, uint8_t* p_data, uint32_t data_len)
{
#ifdef RTC_BACKUP_SUPPORT
    if (bkp_idx + 1 < RTC_BKP_NUMBER) {
        uint16_t data = bkp_data_read((bkp_data_register_enum)(BKP_DATA_0 + bkp_idx + 1));
        if (data_len > sizeof(data)) {
            data_len = sizeof(data);
        }
        memcpy(p_data, &data, data_len);
        return data_len;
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
        uint32_t data;
        if (data_len == 1) {
            data = p_data[0];
        } else {
            data = *(uint16_t*)p_data;
            data_len = sizeof(uint16_t);
        }
        bkp_data_write((bkp_data_register_enum)(BKP_DATA_0 + bkp_idx + 1), data);
        return data_len;
    } 
#endif
    return 0;
}

// @brief 配置RTC
static void drv_rtc_configuration(void)
{
    // 配置时钟源
#if defined(BSP_CLOCK_USE_XTAL32768)
    rcu_osci_on(RCU_LXTAL);
    rcu_osci_stab_wait(RCU_LXTAL);
    rcu_rtc_clock_config(RCU_RTCSRC_LXTAL);
#else
    rcu_osci_on(RCU_IRC40K);
    rcu_osci_stab_wait(RCU_IRC40K);
    rcu_rtc_clock_config(RCU_RTCSRC_IRC40K);
#endif
    
    // 使能时钟
    rcu_periph_clock_enable(RCU_RTC);
    rtc_register_sync_wait();
    rtc_lwoff_wait();
    
#if 0
    // 使能时钟秒中断
    rtc_interrupt_enable(RTC_INT_SECOND);
    /* wait until last write operation on RTC registers has finished */
    rtc_lwoff_wait();
#endif
    
    // 设置时钟频率
#if defined(BSP_CLOCK_USE_XTAL32768)
    rtc_prescaler_set(32767);
    rtc_lwoff_wait();
#else
    rtc_prescaler_set(40000);
    rtc_lwoff_wait();
#endif
}

// @brief 初始化 RTC
int32_t htd_rtc_init(uint32_t start_timestamps)
{
    // 使能电源管理时钟
    rcu_periph_clock_enable(RCU_PMU);
    // 使能备份域时钟
    rcu_periph_clock_enable(RCU_BKPI);
    // 使能备份域写入
    pmu_backup_write_enable();

#if 0
    // 复位备份域，会清空之前的配置
    rcu_bkp_reset_enable();
    rcu_bkp_reset_disable();
#endif

    // 
    uint32_t rtc_src = GET_BITS(RCU_BDCTL, 8, 9);
    if ((bkp_data_read(BKP_DATA_0) == RTC_INIT_FLAG) && (0x00 != rtc_src)){
        rtc_register_sync_wait();
        return 0;
    } 

    // 重置备份域
    bkp_deinit();
    // 配置时钟
    drv_rtc_configuration();
    // 写入备份域标记
    bkp_data_write(BKP_DATA_0, RTC_INIT_FLAG);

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
    return 0;
}

// @brief 获取亚秒频率
uint32_t drv_rtc_ss_freq_get(void)
{
#if defined(BSP_CLOCK_USE_XTAL32768)
    return LXTAL_VALUE;
#else
    return IRC40K_VALUE;
#endif
}

// @brief 获取当前亚秒
uint32_t drv_rtc_ss_ticks_get(void)
{
    uint32_t div_val = rtc_divider_get();
    return drv_rtc_ss_freq_get() - div_val;
}

// @brief 使能RTC闹钟
void drv_rtc_alarm_enable_set(bool is_enable, uint32_t tick_seconds)
{
    // 清除RTC闹钟标志
    rtc_flag_clear(RTC_FLAG_ALARM);
    // 清除EXTI17挂起标志，防止重复触发
    exti_flag_clear(EXTI_17);
    
    if (is_enable) {
        exti_init(EXTI_17, EXTI_INTERRUPT, EXTI_TRIG_RISING);
        nvic_irq_enable(RTC_Alarm_IRQn, 0, 0);
        rtc_lwoff_wait();
        rtc_alarm_config(tick_seconds);
        //rtc_lwoff_wait();
        rtc_interrupt_enable(RTC_INT_ALARM);
        
    } else {
        nvic_irq_disable(RTC_Alarm_IRQn);
        rtc_lwoff_wait();
        rtc_interrupt_disable(RTC_INT_ALARM);
    }
}
#endif /*defined(BSP_USING_RTC) && defined(RTC) && (!defined(RTC_DATE))*/


