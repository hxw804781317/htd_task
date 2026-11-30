#define DEBUG_LVL       4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "drv.timer"
#include "htd_device.h"
#include "nrf_drv_wdt.h"



#if defined(BSP_USING_WDT)
//////////////////////////////////////////////////////////////////////
nrf_drv_wdt_channel_id m_wdt_channel_id;

// @brief 看门狗事件
void wdt_event_handler(void)
{
    //NOTE: The max amount of time we can spend in WDT interrupt is two cycles of 32768[Hz] clock - after that, reset occurs
}

// @brief 启动看门狗
int32_t drv_wdt_init(uint32_t timeout_ms)
{
    uint32_t err_code;

    //配置看门狗
    nrf_drv_wdt_config_t config = NRF_DRV_WDT_DEAFULT_CONFIG;
    
    err_code = nrf_drv_wdt_init(&config, wdt_event_handler);
    APP_ERROR_CHECK(err_code);
    
    err_code = nrf_drv_wdt_channel_alloc(&m_wdt_channel_id);
    APP_ERROR_CHECK(err_code);

    nrf_drv_wdt_enable();
    return err_code;
}

// @brief 
int32_t drv_wdt_deinit(void)
{
    return 0;
}

// @brief 喂狗
void drv_wdt_feed(void)
{
    nrf_drv_wdt_channel_feed(m_wdt_channel_id);
}

#endif /*defined(BSP_USING_WDT)*/

