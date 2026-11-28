// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
//#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.rtc"
#include "htd_drv_common.h"
#include "htd_device.h"
#include "htd_drv_rtc.h"


#if defined(BSP_USING_RTC) && defined(RTC) && 1
//////////////////////////////////////////////////////////////////////
// @brief 同步RTC寄存器(休眠唤醒后需要调用一次)
void htd_rtc_register_sync_wait(void)
{
    uint32_t start_ms = htd_time_ms_get();
    LL_RTC_ClearFlag_RS(RTC);
    while (!LL_RTC_IsActiveFlag_RS(RTC)) {
        if (htd_time_ms_diff(htd_time_ms_get(), start_ms) >= 3000) {
            return ;
        }
        htd_delay_us(10);
    }
}

// @brief 获取当前的时间戳
uint32_t htd_rtc_timestamps_get(void)
{
    LL_RTC_WaitForSynchro(RTC);
    return LL_RTC_TIME_Get(RTC);
}

// @brief 设置时间(年月日时分秒)
int32_t htd_rtc_time_set(htd_time_t* p_time)
{
    uint32_t timestamps = htd_time2timestamps(p_time);
    if (LL_RTC_TIME_SetCounter(RTC, timestamps) != SUCCESS) {
        return -1;
    }

#if 0
    // 修改闹钟
    uint32_t alarm_counter = LL_RTC_ALARM_Get(RTC);
    if (alarm_counter == 0xffffffff) {
        return 0;
    }
    while (alarm_counter < timestamps) {
        alarm_counter += 24*3600;
    }
    LL_RTC_ALARM_Set(RTC, alarm_counter);
#endif
    return 0;
}

// @brief 备份区数据; 
// @param bkp_idx 备份区序号
// @return 返回获取到的数据长度
int32_t htd_rtc_bkp_data_get(uint8_t bkp_idx, uint8_t* p_data, uint32_t data_len)
{
#ifdef RTC_BACKUP_SUPPORT
    if (bkp_idx + 1 < RTC_BKP_NUMBER) {
        uint16_t data = LL_RTC_BKP_GetRegister(BKP, LL_RTC_BKP_DR1 + bkp_idx + 1);
        if (data_len > sizeof(data)) {
            data_len = sizeof(data);
        }
        htd_memcpy(p_data, &data, data_len);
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
        LL_RTC_BKP_SetRegister(BKP, LL_RTC_BKP_DR1 + bkp_idx + 1, data);
        return data_len;
    } 
#endif
    return 0;
}

// @brief 初始化 RTC
int32_t htd_rtc_init(uint32_t start_timestamps)
{
    LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_PWR);
    LL_PWR_EnableBkUpAccess();
    
    // 判断是否已经初始化
    if (LL_RTC_BKP_GetRegister(BKP, LL_RTC_BKP_DR1) == RTC_INIT_FLAG) {
        htd_rtc_register_sync_wait();
        return 0;
    }
    
    // 配置时钟
    uint32_t clock_freq;
#ifdef BSP_CLOCK_USE_XTAL32768
    LL_RCC_ForceBackupDomainReset();
    LL_RCC_ReleaseBackupDomainReset();
    // 使能 LSE
    LL_RCC_LSE_SetDriveCapability(LL_RCC_LSEDRIVE_HIGH);
    LL_RCC_LSE_Enable();
    while (LL_RCC_LSE_IsReady() != 1) {}
    LL_RCC_SetRTCClockSource(LL_RCC_RTC_CLKSOURCE_LSE);
    clock_freq = LSE_VALUE;
#else
    // 使能 LSI
    LL_RCC_LSI_Enable();
    while (LL_RCC_LSI_IsReady() != 1) {}
    /* Reset backup domain only if LSI is not yet selected as RTC clock source */
    if (LL_RCC_GetRTCClockSource() != LL_RCC_RTC_CLKSOURCE_LSI) {
        LL_RCC_ForceBackupDomainReset();
        LL_RCC_ReleaseBackupDomainReset();
        LL_RCC_SetRTCClockSource(LL_RCC_RTC_CLKSOURCE_LSI);
    }
    clock_freq = LSI_VALUE;
#endif
    // 使能 RTC 时钟
    LL_RCC_EnableRTC();
    
    // 配置分频, 频率为1Hz
    LL_RTC_InitTypeDef rtc_initstruct = {0};
    rtc_initstruct.AsynchPrescaler = clock_freq - 1;
    rtc_initstruct.OutPutSource = LL_RTC_CALIB_OUTPUT_NONE;
    LL_RTC_DeInit(RTC);
    if (LL_RTC_Init(RTC, &rtc_initstruct) != SUCCESS) {
        print_error("rtc init failed.");
        return (-ERROR_CODE_FAILED);
    }

    // 清除标记位
    LL_RTC_ClearFlag_ALR(RTC);
    LL_RTC_ClearFlag_OW(RTC);
    LL_RTC_ClearFlag_SEC(RTC);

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
    LL_RTC_BKP_SetRegister(BKP, LL_RTC_BKP_DR1, RTC_INIT_FLAG);
    return 0;
}

// @brief 获取亚秒频率
uint32_t drv_rtc_ss_freq_get(void)
{
#if defined(BSP_CLOCK_USE_XTAL32768)
    return LSE_VALUE;
#else
    return LSI_VALUE;
#endif
}
// @brief 获取当前亚秒
uint32_t drv_rtc_ss_ticks_get(void)
{
    //LL_RTC_WaitForSynchro(RTC);
    return drv_rtc_ss_freq_get() - LL_RTC_GetDivider(RTC);
}

// @brief 使能RTC闹钟
void drv_rtc_alarm_enable_set(bool is_enable, uint32_t tick_seconds)
{
    // 清除闹钟标记位
    LL_RTC_ClearFlag_ALR(RTC);
    if (is_enable) {
        print_debug("set alarm: %u->%u", tick_seconds, htd_rtc_timestamps_get());
        if (LL_RTC_ALARM_SetCounter(RTC, tick_seconds) != SUCCESS) {
            print_error("set rtc alarm failed.");
            ASSERT(0);
        }
        // 使能闹钟中断
        LL_RTC_EnableIT_ALR(RTC);
        // 配置 RTC 中断
        NVIC_SetPriority(RTC_Alarm_IRQn, 0x00);
        NVIC_EnableIRQ(RTC_Alarm_IRQn);
        LL_EXTI_EnableIT(LL_EXTI_LINE_17);
        LL_EXTI_EnableRisingTrig(LL_EXTI_LINE_17);
    } else {
        // 禁用闹钟中断
        LL_RTC_DisableIT_ALR(RTC);
        NVIC_DisableIRQ(RTC_Alarm_IRQn);
        LL_EXTI_DisableIT(LL_EXTI_LINE_17);
    }
}

#endif /*defined(BSP_USING_RTC)*/

