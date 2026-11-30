//#define DEBUG_LVL           4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG           "drv.pm"
#include "htd_device.h"
#include "htd_drv_common.h"
#include "nrf_delay.h"
#include "nrf_drv_rtc.h"
#include "nrfx_rtc.h"
#include "nrf_sdh.h"
#include "nrf_power.h"
#include "htd_drv_rtc.h"
#include "sdk_config.h"



//////////////////////////////////////////////////////////////////////
HTD_SECTION_DEF(HTD_PM_SLEEP_SECTION_NAME, pm_sleep_cb_intance_t);
static const uint32_t* m_sleep_section_start;
static const uint32_t* m_sleep_section_end;
// 监督 CPU 运行占比
static uint32_t m_cpu_monitor_start_ms = 0;
static uint32_t m_cpu_monitor_sleep_ticks = 0;
static uint8_t m_cpu_usage_percent = 0;


// @brief 初始化
int32_t htd_pm_init(system_clock_config_handle_t handle)
{
    // 初始化 RTC
    htd_wkup_timer_init();
    
    // 配置M系列内核，进入低功耗模式后，能被“挂起”状态的中断唤醒
    SCB->SCR |= SCB_SCR_SEVONPEND_Msk;

    // 初始化全局变量
    m_sleep_section_start = (uint32_t*)HTD_SECTION_START_ADDR(HTD_PM_SLEEP_SECTION_NAME);
    m_sleep_section_end = (uint32_t*)HTD_SECTION_END_ADDR(HTD_PM_SLEEP_SECTION_NAME);
    m_cpu_monitor_sleep_ticks = 0;
    m_cpu_monitor_start_ms = htd_pm_cpu_time_ms_get();
    return 0;
}

// @brief CPU 监督
static void drv_pm_cpu_monitor(uint32_t sleep_ticks)
{
    uint32_t total_ticks;
    uint32_t now_ms = htd_pm_cpu_time_ms_get();
    uint32_t inter_ms = htd_time_ms_diff(now_ms, m_cpu_monitor_start_ms);
    m_cpu_monitor_sleep_ticks += sleep_ticks;
    if (inter_ms >= CPU_USAGE_INTER_MS) {
        total_ticks = htd_wkup_timer_ms2ticks(inter_ms);
        m_cpu_usage_percent = (total_ticks - m_cpu_monitor_sleep_ticks) * 100 / total_ticks; 
        m_cpu_monitor_start_ms = now_ms;
        m_cpu_monitor_sleep_ticks = 0;
    }
}

// @brief 进入待机模式
void drv_pm_standby_mode(void)
{

}

// @brief 进入休眠模式
void drv_pm_sleep_mode(void)
{
#if defined(BSP_USING_BLE_SOFTDEVICE) && BSP_USING_BLE_SOFTDEVICE
    if (nrf_sdh_is_enabled()) {
        ret_code_t ret_code = sd_app_evt_wait();
        ASSERT((ret_code == NRF_SUCCESS) || (ret_code == NRF_ERROR_SOFTDEVICE_NOT_ENABLED));
        UNUSED_VARIABLE(ret_code);
    } else
#endif /*defined(BSP_USING_BLE_SOFTDEVICE) && BSP_USING_BLE_SOFTDEVICE*/
    {
        __WFE();        // Wait for an event.
        __SEV();        // Clear the internal event register.
        __WFE();
    }
}

// @brief 运行
uint32_t htd_pm_run(uint32_t sleep_ms)
{
    if (sleep_ms > CPU_USAGE_INTER_MS) {
        sleep_ms = CPU_USAGE_INTER_MS;
    }

    // 进入睡眠前回调
    pm_sleep_cb_intance_t* p_instance;
    const uint32_t* p_item = htd_section_first_item_get(m_sleep_section_start, m_sleep_section_end);
    while (p_item) {
        p_instance = (pm_sleep_cb_intance_t*)p_item;
        if (p_instance->magic == HTD_PM_SLEEP_MAGIC) {
            p_instance->before_sleep_func(p_instance->before_sleep_func_arg);
        }
        p_item = htd_section_next_item_get(p_item, m_sleep_section_end, sizeof(pm_sleep_cb_intance_t));
    }

    // 设置唤醒的时间点
    uint32_t sleep_ticks = 0;
    uint32_t start_ticks = htd_wkup_timer_ms_set(sleep_ms);
    if (start_ticks) {
        // 进入睡眠
        drv_pm_sleep_mode();
        // 获取休眠时长
        sleep_ticks = htd_wkup_timer_sleep_ticks_get(start_ticks);
        sleep_ms = htd_wkup_timer_ticks2ms(sleep_ticks);

        htd_os_step_tick(sleep_ms);
        print_debug("sleep_ms=%u, sleep_ticks=%u->%u", sleep_ms, start_ticks, sleep_ticks);
    }

    // 退出睡眠回调
    p_item = htd_section_first_item_get(m_sleep_section_start, m_sleep_section_end);
    while (p_item) {
        p_instance = (pm_sleep_cb_intance_t*)p_item;
        if (p_instance->magic == HTD_PM_SLEEP_MAGIC) {
            p_instance->after_sleep_func(p_instance->after_sleep_func_arg);
        }
        p_item = htd_section_next_item_get(p_item, m_sleep_section_end, sizeof(pm_sleep_cb_intance_t));
    }
    drv_pm_cpu_monitor(sleep_ticks);

    // 喂狗
    htd_dev_wdt_feed();
    return sleep_ms;
}

// @brief 获取CPU运行百分比
uint8_t htd_pm_cpu_usage(void)
{
    return m_cpu_usage_percent;
}

// @brief 获取 CPU 运行毫秒数
uint32_t htd_pm_cpu_time_ms_get(void)
{
    return htd_rtc_time_ms_get();
}

// @brief 重启
void htd_pm_reboot(void)
{
    NVIC_SystemReset();
    while (1);
}

// @brief 关机
void htd_pm_shutdown(void)
{
#if (defined(BSP_USING_BLE_SOFTDEVICE) && BSP_USING_BLE_SOFTDEVICE)
    if (nrf_sdh_is_enabled()) {
        ret_code_t ret_code = sd_power_system_off();
        ASSERT((ret_code == NRF_SUCCESS) || (ret_code == NRF_ERROR_SOFTDEVICE_NOT_ENABLED));
        UNUSED_VARIABLE(ret_code);
    }
#endif //(defined(BSP_USING_BLE_SOFTDEVICE) && BSP_USING_BLE_SOFTDEVICE)
    nrf_power_system_off();
}

// @brief 遍历所有回调区块
void htd_pm_section_show(void)
{
    pm_sleep_cb_intance_t* p_instance;
    const uint32_t* p_item = htd_section_first_item_get(m_sleep_section_start, m_sleep_section_end);
    while (p_item) {
        p_instance = (pm_sleep_cb_intance_t*)p_item;
        if (p_instance->magic == HTD_PM_SLEEP_MAGIC) {
            print_warning("PM section name: %s_%d", p_instance->p_name, p_instance->priority);
        }
        p_item = htd_section_next_item_get(p_item, m_sleep_section_end, sizeof(pm_sleep_cb_intance_t));
    }
}


