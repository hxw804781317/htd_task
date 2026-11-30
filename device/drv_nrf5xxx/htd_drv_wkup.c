//#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.wkup"
#include "htd_device.h"
#include "htd_drv_common.h"
#include "htd_drv_wkup.h"
#include "nrf.h"
#include "nrf_drv_rtc.h"
#include "nrfx_rtc.h"



#if defined(BSP_USING_RTC) && (defined(NRFX_RTC_ENABLED) && NRFX_RTC_ENABLED == 1)
// 使用 NRF_POWER->GPREGRET 做为基础秒数加秒计数器作为 RTC 时钟
//////////////////////////////////////////////////////////////////////
static const nrf_drv_rtc_t ms_rtc_handle = NRF_DRV_RTC_INSTANCE(2);
static volatile uint64_t m_tick_total;


// @brief RTC 中断句柄
static void drv_rtc_int_handler(nrf_drv_rtc_int_type_t int_type)
{
    if (int_type == NRFX_RTC_INT_COMPARE0) {
        uint32_t now_tick = nrf_drv_rtc_counter_get(&ms_rtc_handle);
        nrfx_rtc_cc_disable(&ms_rtc_handle, 0);
        print_debug("compare0 int: now_tick=%u", now_tick);
    } else if (int_type == NRFX_RTC_INT_OVERFLOW) {
        // 溢出累计系统 ticks
        m_tick_total += RTC_COUNTER_COUNTER_Msk + 1;
        print_warning("---overflow---");
    }
}

// @brief 获取亚秒频率
__STATIC_INLINE uint32_t drv_rtc_ss_freq_get(void)
{
    return 32768;
}

// @brief 获取 CPU 运行tick数
uint64_t htd_wkup_timer_tick_get(void)
{
    uint32_t now_ticks;
    uint64_t run_ticks;
    uint64_t start_ticks;
    for (;;) {
        start_ticks = m_tick_total;
        now_ticks = nrf_drv_rtc_counter_get(&ms_rtc_handle); 
        // 如果 pm_rtc_handler 中断修改 m_tick_total 值，需要重新计算
        if (start_ticks == m_tick_total) {
            run_ticks = start_ticks + now_ticks;
            break;
        }
    }
    return run_ticks;
}

// @brief 休眠毫秒转ticks数
uint32_t htd_wkup_timer_ms2ticks(uint32_t time_ms)
{
    return time_ms * drv_rtc_ss_freq_get() / 1000;
}

// @brief 唤醒ticks数转毫秒 
uint32_t htd_wkup_timer_ticks2ms(uint64_t ticks)
{
    return 1000 * ticks / drv_rtc_ss_freq_get();
}

// @brief 设置多少个毫秒后唤醒系统, 休眠前调用
uint32_t htd_wkup_timer_ms_set(uint32_t time_ms)
{
    uint32_t start_ticks = nrf_drv_rtc_counter_get(&ms_rtc_handle); 
    uint32_t sleep_ticks = htd_wkup_timer_ms2ticks(time_ms);
    if (sleep_ticks) {
        uint32_t next_tick = sleep_ticks + start_ticks;
        next_tick &= RTC_COUNTER_COUNTER_Msk;
        nrfx_rtc_cc_set(&ms_rtc_handle, 0, next_tick, true);
        return start_ticks;
    }
    return 0;
}

// @brief 获取休眠了多少ticks数，唤醒后调用
uint32_t htd_wkup_timer_sleep_ticks_get(uint32_t prev_ticks)
{
    uint32_t now_ticks = nrf_drv_rtc_counter_get(&ms_rtc_handle); 
    return ((now_ticks - prev_ticks) & RTC_COUNTER_COUNTER_Msk);
}

// @brief 初始化唤醒定时器
int32_t htd_wkup_timer_init(void)
{
    static uint8_t m_init_flag = 0;
    if (m_init_flag != 0) {
        return 0;
    }
    m_init_flag = 0xA5;

#if !defined(BSP_USING_BLE_SOFTDEVICE)
    if (!(NRF_CLOCK->LFCLKSTAT & CLOCK_LFCLKSTAT_STATE_Msk)) {
        // 如果板子有 32.768kHz 晶振，必须选 Xtal
        NRF_CLOCK->LFCLKSRC = (CLOCK_LFCLKSRC_SRC_Xtal << CLOCK_LFCLKSRC_SRC_Pos);
        // 启动
        NRF_CLOCK->TASKS_LFCLKSTART = 1;
        // 等待启动完成
        while (NRF_CLOCK->EVENTS_LFCLKSTARTED == 0);
        // 清除事件
        NRF_CLOCK->EVENTS_LFCLKSTARTED = 0;
    } 
#endif

    m_tick_total = 0;

    // 频率32768
    nrf_drv_rtc_config_t config = NRF_DRV_RTC_DEFAULT_CONFIG;
    config.prescaler = 0;
    int32_t err_code = nrf_drv_rtc_init(&ms_rtc_handle, &config, drv_rtc_int_handler);
    APP_ERROR_CHECK(err_code);
    nrf_drv_rtc_tick_disable(&ms_rtc_handle);

    // 启动
    nrf_drv_rtc_counter_clear(&ms_rtc_handle);
    //ms_rtc_handle.p_reg->TASKS_TRIGOVRFLW = 1;            // 调试overflow
    nrf_drv_rtc_enable(&ms_rtc_handle);
    nrf_drv_rtc_overflow_enable(&ms_rtc_handle, true);
    htd_delay_ms(2);
    return 0;
}
#endif /**/


