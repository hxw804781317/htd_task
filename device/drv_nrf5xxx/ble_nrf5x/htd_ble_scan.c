#include "htd_device.h"
#include "htd_ble_stack.h"
#include "htd_ble_scan.h"


//////////////////////////////////////////////////////////
#if 0
#define ASSERT(expr)
#define print_log(fmt, ...)
#else
#undef  ASSERT
#define ASSERT(expr)        if (!(expr)){assert_callback((uint16_t)__LINE__, (uint8_t *)__FILE__);}
#undef  print_log
#define print_log(fmt, ...)       Print(ANSI_MAGENTA"[scan:%d]"fmt"\r\n", __LINE__, ##__VA_ARGS__)
#endif


///////////////////////////////////////////////////
static uint8_t m_scan_buffer_data[BLE_GAP_SCAN_BUFFER_EXTENDED_MIN]; /**< buffer where advertising reports will be stored by the SoftDevice. */
/**@brief Pointer to the buffer where advertising reports will be stored by the SoftDevice. */
static ble_data_t m_scan_buffer = {
    m_scan_buffer_data,
    sizeof(m_scan_buffer_data)
};
static uint8_t scancount;




///////////////////////////////////////////////////
// @brief 继续扫描
uint32_t ble_scan_continue(void)
{
    //scanning = TRUE;
    return htd_ble_gap_scan_start(NULL, &m_scan_buffer);
}

// @brief 扫描广播包回调
// @return 继续扫描返回true，否则返回false
__WEAK bool ble_scan_on_gap_report_data_evt_callback(const ble_gap_evt_adv_report_t* adv)
{
    return false;
}
// @brief 处理接收到的广播数据
void ble_scan_on_gap_report_data_evt(ble_gap_evt_t const * p_gap_evt)
{
    if (ble_scan_on_gap_report_data_evt_callback(&p_gap_evt->params.adv_report)) {
        ble_scan_continue();
    }
}

// @brief 扫描超时回调
// @return 继续扫描返回true，否则返回false
__WEAK bool ble_scan_on_gap_timeout_evt_callback(void)
{
    return false;
}
// @brief 扫描超时
void ble_scan_on_gap_timeout_evt(const ble_gap_evt_timeout_t* timeout)
{
    if (timeout->src == BLE_GAP_TIMEOUT_SRC_SCAN) {
        print_log("scan timeout.");
        if (ble_scan_on_gap_timeout_evt_callback()) {
            if (scancount > 0) {
                ble_scan_start(scancount);
            }
        }
    }
}

// @brief 扫描请求回复
void ble_scan_on_gap_req_report_evt(const ble_gap_evt_scan_req_report_t* req_report)
{
    // 主设备对从设备进行扫描，从设备回复，抛该事件
}

// @brief 协议栈回调扫描事件
void ble_scan_on_stack_evt(ble_evt_t const * p_ble_evt)
{
    if (p_ble_evt == NULL) {
        return;
    }
    switch (p_ble_evt->header.evt_id) {
        case BLE_GAP_EVT_ADV_REPORT: {
            ble_scan_on_gap_report_data_evt(&p_ble_evt->evt.gap_evt);
            break;
        } 
        case BLE_GAP_EVT_TIMEOUT: {
            ble_scan_on_gap_timeout_evt(&p_ble_evt->evt.gap_evt.params.timeout);
            break;
        }
        case BLE_GAP_EVT_SCAN_REQ_REPORT: {
            ble_scan_on_gap_req_report_evt(&p_ble_evt->evt.gap_evt.params.scan_req_report);
            break;
        }
        default: {
            return;
        }
    }
}

// @brief 扫描初始化
void ble_scan_init(void)
{
    return;
}

// @brief 启动扫描
uint32_t ble_scan_start(uint8_t scanCount)
{
    ret_code_t err_code;

    // 先暂停扫描
    (void)hal_ble_gap_scan_stop();

    // 延迟一下
    htd_delay_ms(5);

    // 启动扫描
    err_code = hal_ble_gap_scan_start(&m_scan_params, &m_scan_buffer);
    if (err_code == NRF_SUCCESS)
    {
        if (scanCount > 0)
        {
            scancount = scanCount - 1;
        }
    }
    else
    {
        print_error("ble scan error: %d", err_code);
    }
    return err_code;
}

// @brief 停止扫描
void ble_scan_stop(void)
{
    if (NRF_SUCCESS != htd_ble_gap_scan_stop()) {
        // 在信号不好的情况下，扫描到设备并连接，这时候暂停扫描很容易报错；
        print_error("ble stop scan failed.");
    }
}



