#define DEBUG_LVL       4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "ble.adv"
#include "htd_device.h"
#include "nordic_common.h"
#include "sdk_macros.h"
#include "sdk_config.h"

#include "app_util_platform.h"
#include "nrf_ble_gatt.h"
#include "nrf_sdh.h"
#include "nrf_sdh_soc.h"
#include "nrf_sdh_ble.h"
#include "ble.h"
#include "ble_conn_state.h"
#include "ble_gap.h"
#include "ble_gatt.h"
#include "ble_hci.h"
#include "ble_srv_common.h"
#include "ble_advertising.h"

#include "htd_ble_stack.h"
#include "htd_ble_adv.h"



/////////////////////////////////////////////////////////////////////
BLE_ADVERTISING_DEF(m_advertising);              /**< Advertising module instance. */
static uint8_t m_adv_running = false;

// 广播回复 uuid 
static ble_uuid_t m_adv_uuids[] = {
    {0xfff0, BLE_UUID_TYPE_BLE},
    //{BLE_UUID_RUNNING_SPEED_AND_CADENCE, BLE_UUID_TYPE_BLE}
};



// 厂家信息
#if 0
uint32_t advInterval = APP_ADV_INTERVAL;
static uint8_t info[6] = {0x30, 0x31, 0x32, 0x33, 0x34, 0x35};
cosnt static ble_advdata_manuf_data_t manuf = {
    .company_identifier = 0xAA55,
    .data = {
        .size = 0,
        .p_data = NULL,
    },
};
#endif



/////////////////////////////////////////////////////////////////////
// @brief 广播回调函数，由nordic函数库回调
// @param ble_adv_evt 广播事件
// @return 无
static void on_adv_evt(ble_adv_evt_t ble_adv_evt)
{
    switch (ble_adv_evt) {
        case BLE_ADV_EVT_IDLE: {         // 广播空闲，重新启动广播
            m_adv_running = false;
            break;
        }
        case BLE_ADV_EVT_FAST: {
            m_adv_running = true;
            break;
        }
        default: {
            print_warning("ble_adv_evt=%d", ble_adv_evt);
            break;
        }
    }
}

// @breif 初始化广播
void htd_ble_adv_init(uint8_t fast)
{
    uint32_t err_code;
    ble_advertising_init_t init;

    if (htd_ble_adv_is_start()) {
        htd_ble_adv_start(false);
    }

    memset(&init, 0, sizeof(init));
    init.advdata.name_type = BLE_ADVDATA_FULL_NAME;
    init.advdata.include_appearance = false;
    
    // 广播类型
    init.advdata.flags = BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE;   //BLE_GAP_ADV_FLAGS_LE_ONLY_LIMITED_DISC_MODE;
    // 广播回复数据内容
    init.srdata.uuids_complete.uuid_cnt = sizeof(m_adv_uuids) / sizeof(m_adv_uuids[0]);
    init.srdata.uuids_complete.p_uuids = m_adv_uuids;
    // 广播间隔初始化(快速广播)
    init.config.ble_adv_fast_enabled  = true;
    init.config.ble_adv_fast_timeout  = APP_ADV_TIMEOUT_IN_SECONDS;
    if (fast) {
        init.config.ble_adv_fast_interval = APP_ADV_FAST_INTERVAL;
    } else {
        init.config.ble_adv_fast_interval = APP_ADV_SLOW_INTERVAL;
    }
    // 设置广播回调函数
    init.evt_handler = on_adv_evt;
    err_code = ble_advertising_init(&m_advertising, &init);
    print_debug("Init adv err_code=%d", err_code);
    APP_ERROR_CHECK(err_code);

    ble_advertising_conn_cfg_tag_set(&m_advertising, APP_BLE_CONN_CFG_TAG);
}

// @brief 启动句柄
static void adv_start_handle(void* arg)
{
    uint8_t on = ((uint32_t)arg) & 0xFF;
    htd_ble_adv_start(on);
}

// @brief 延迟开/关广播
void htd_ble_adv_delay_ms_start(uint32_t ms, uint8_t on)
{
    print_warning("Delay ctrl adv: time_ms=%d, on=%d", ms, on);
    htd_task_load_timer_function(false, ms, adv_start_handle, (void*)on);
}

// @brief 启动广播
// @param on 开启还是关闭
void htd_ble_adv_start(uint8_t on)
{
    uint32_t err_code;
    
    if (on) {
        if (m_adv_running == false) {
            err_code = ble_advertising_start(&m_advertising, BLE_ADV_MODE_FAST);
            if (err_code != NRF_SUCCESS) {
                print_debug("Start adv failed. err_code=%d", err_code);
                htd_ble_adv_delay_ms_start(5000, true);
            }
        }
    } else {
        sd_ble_gap_adv_stop(m_advertising.adv_handle);
        m_adv_running = false;
    }
}

// @brief 广播是否已经在运行
uint8_t htd_ble_adv_is_start(void)
{
    return m_adv_running;
}

// @brief 解析广播数据
static uint32_t adv_parse_report_data(uint8_t type, const uint8_t* adv_data, uint16_t adv_data_len, const uint8_t** out, uint16_t* out_len)
{
    uint32_t index = 0;
    const uint8_t* p_data = adv_data;
    
    while (index < adv_data_len) {
        uint8_t length = p_data[index];
        if (p_data[index + 1] == type){
            *out = &p_data[index + 2];
            *out_len = length - 1;
            return NRF_SUCCESS;
        }
        index += length + 1;
    }
    return NRF_ERROR_NOT_FOUND;
}

// @brief 解析完整名字
uint32_t htd_ble_adv_parse_complete_name(const uint8_t* adv_data, uint16_t adv_data_len, const uint8_t** out, uint16_t* out_len)
{
    return adv_parse_report_data(BLE_GAP_AD_TYPE_COMPLETE_LOCAL_NAME, adv_data, adv_data_len, out, out_len);
}

// @brief 查找蓝牙广播中的名字(包括短名字和长名字)
// @param adv_data 广播数据，advDataLen 广播数据长度
// @param name 解析的蓝牙设备名字
// @return 成功返回true，失败返回false
bool htd_ble_adv_find_name(const uint8_t* adv_data, uint16_t adv_data_len, char const *name)
{
    ret_code_t err_code;
    const uint8_t* out = NULL;
    uint16_t out_len = 0;

    // 查看完整名字
    err_code = adv_parse_report_data(BLE_GAP_AD_TYPE_COMPLETE_LOCAL_NAME, adv_data, adv_data_len, &out, &out_len);
    if (err_code != NRF_SUCCESS) {
        // 查看短名字
        err_code = adv_parse_report_data(BLE_GAP_AD_TYPE_SHORT_LOCAL_NAME, adv_data, adv_data_len, &out, &out_len);
        if (err_code != NRF_SUCCESS) {
            return false;
        }
    }
    if (memcmp(name, out, out_len) == 0) {
        return true;
    }
    return false;
}

// @brief 查找蓝牙广播中的完整名字
// @param adv_data 广播数据，advDataLen 广播数据长度
// @param name 解析的蓝牙设备名字
// @return 成功返回true，失败返回false
bool htd_ble_adv_find_complete_name(const uint8_t* adv_data, uint16_t adv_data_len, char const *complete_name)
{
    ret_code_t err_code;
    const uint8_t* out = NULL;
    uint16_t out_len = 0;

    // 查看完整名字
    err_code = adv_parse_report_data(BLE_GAP_AD_TYPE_COMPLETE_LOCAL_NAME, (uint8_t*)adv_data, adv_data_len, &out, &out_len);
    if (err_code != NRF_SUCCESS) {
        return false;
    }
    if (out && memcmp(complete_name, out, out_len) == 0) {
        return true;
    }
    return false;
}

// @brief 查找蓝牙广播中的短名字
// @param adv_data 广播数据，advDataLen 广播数据长度
// @param name 解析的蓝牙设备名字
// @return 成功返回true，失败返回false
bool htd_ble_adv_find_short_name(const uint8_t* adv_data, uint16_t adv_data_len, char const *p_short_name)
{
    const uint8_t* out = NULL;
    uint16_t out_len = 0;
    // 查看完整名字
    ret_code_t err_code = adv_parse_report_data(BLE_GAP_AD_TYPE_SHORT_LOCAL_NAME, (uint8_t*)adv_data, adv_data_len, &out, &out_len);
    if (err_code != NRF_SUCCESS) {
        return false;
    }
    if (memcmp(p_short_name, out, out_len) == 0) {
        return true;
    }
    return false;
}

// @brief 查找蓝牙 uuid
// @param adv_data 广播数据，advDataLen 广播数据长度
// @param uuid 蓝牙uuid，16bit长度
// @return 成功返回true，失败返回false
bool htd_ble_adv_find_uuid(const uint8_t* adv_data, uint16_t adv_data_len, uint16_t uuid)
{
    const uint8_t* out = NULL;
    uint16_t out_len = 0;
    ret_code_t err_code = adv_parse_report_data(BLE_GAP_AD_TYPE_16BIT_SERVICE_UUID_MORE_AVAILABLE, (uint8_t*)adv_data, adv_data_len, &out, &out_len);
    if (err_code != NRF_SUCCESS) {
        err_code = adv_parse_report_data(BLE_GAP_AD_TYPE_16BIT_SERVICE_UUID_COMPLETE, (uint8_t*)adv_data, adv_data_len, &out, &out_len);
        if (err_code != NRF_SUCCESS) {
            return false;
        }
    }
    
    // 验证UUID是否一致
    for (uint32_t i = 0; i < (out_len / 2); i++) {
        uint16_t extracted_uuid = out[i*2+1];
        extracted_uuid <<= 8;
        extracted_uuid += out[i*2];
        if (extracted_uuid == uuid) {
            return true;
        }
    }
    return false;
}


