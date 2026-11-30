#define DEBUG_LVL             4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG           "drv.rtc"
#include "htd_device.h"
#include "htd_dev_rtc.h"
#include "nrf.h"
#include "nrf_drv_rtc.h"
#include "nrfx_rtc.h"
#include "htd_drv_wkup.h"



#if defined(BSP_USING_RTC) && (defined(NRFX_RTC_ENABLED) && NRFX_RTC_ENABLED == 1)
// 使用 NRF_POWER->GPREGRET 做为基础秒数加秒计数器作为 RTC 时钟
//////////////////////////////////////////////////////////////////////
static volatile uint64_t m_timestamps_vref_ticks;
static uint32_t m_timestamps_vref = 0;       // NRF_POWER->GPREGRET


// @brief 获取 CPU 运行毫秒数
uint32_t htd_rtc_time_ms_get(void)
{
    uint64_t run_ticks = htd_wkup_timer_tick_get();
    return htd_wkup_timer_ticks2ms(run_ticks);
}

// @brief 设置时间(年月日时分秒，参数包含时区)
int32_t htd_rtc_time_set(htd_time_t* p_time)
{
    m_timestamps_vref_ticks = htd_wkup_timer_tick_get();
    m_timestamps_vref = htd_time2timestamps(p_time) - htd_rtc_timezone_get();
    return 0;
}

// @brief 获取当前的时间(年月日时分秒，包含时区)
htd_time_t htd_rtc_time_get(void)
{
    htd_time_t time;
    uint32_t timestamps = htd_rtc_timestamps_get() + htd_rtc_timezone_get();
    htd_timestamps2time(timestamps, &time);
    return time;
}

// @brief 获取当前的RTC时间戳(不包含时区)
uint32_t htd_rtc_timestamps_get(void)
{
    uint64_t now_ticks = htd_wkup_timer_tick_get();
    uint32_t inter_timestamps = (now_ticks - m_timestamps_vref_ticks) / 32768;
    return m_timestamps_vref + inter_timestamps;
}

// @brief 初始化 RTC
// @param start_timestamps 起始时间戳，如果为0xffffffff, 则为默认时间2020-1-1 0:0:0
int32_t htd_rtc_init(uint32_t start_timestamps)
{
    htd_wkup_timer_init();
    m_timestamps_vref_ticks = htd_wkup_timer_tick_get();
    if (start_timestamps == 0xffffffff) {
        htd_time_t time;
        time.year = __YEAR__;
        time.month = __MONTH__;
        time.day = __DAY__;
        time.hour = __HOUR__;
        time.min = __MINUTE__;
        time.second = __SECOND__;
        start_timestamps = htd_time2timestamps(&time);
    } 
    m_timestamps_vref = start_timestamps - htd_rtc_timezone_get();
    return 0;
}
#endif /*defined(BSP_USING_RTC)*/

