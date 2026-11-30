#ifndef _HTD_BLE_SCAN_H_
#define _HTD_BLE_SCAN_H_

#include "ble_gap.h"

#ifdef __cplusplus
extern "C" {
#endif


///////////////////////////////////////////////////
// 扫描间隔时间，0x00a0 * 0.625ms = 100ms
#define SCAN_INTERVAL                   0x00A0
// 扫描时长，0x0050 * 0.625ms = 100ms
#define SCAN_WINDOW                     0x00A0
// 扫描超时时长，单位10ms，当为0时，会无限扫描
#define SCAN_TIMEOUT                    400




/**@brief Parameters used when scanning. */
static ble_gap_scan_params_t const m_scan_params = {
    .extended      = 1,
    .report_incomplete_evts = 0,
    .active        = 1,
    .interval      = SCAN_INTERVAL,
    .window        = SCAN_WINDOW,
    .timeout       = SCAN_TIMEOUT,
    .scan_phys     = BLE_GAP_PHY_1MBPS,
    .filter_policy = BLE_GAP_SCAN_FP_ACCEPT_ALL,
    .channel_mask  = 0,
};



///////////////////////////////////////////////////
// @brief 扫描广播包回调
// @return 继续扫描返回true，否则返回false
bool ble_scan_on_gap_report_data_evt_callback(const ble_gap_evt_adv_report_t* adv);
// @brief 扫描超时回调
// @return 继续扫描返回true，否则返回false
bool ble_scan_on_gap_timeout_evt_callback(void);





///////////////////////////////////////////////////
// @brief 扫描初始化
void ble_scan_init(void);
// @brief 处理协议栈事件
void ble_scan_on_stack_evt(ble_evt_t const * p_ble_evt);
// @brief 继续扫描
uint32_t ble_scan_continue(void);
// @brief 启动扫描
uint32_t ble_scan_start(uint8_t scanCount);
// @brief 停止扫描
void ble_scan_stop(void);




#ifdef __cplusplus
}
#endif
#endif /*_HTD_BLE_SCAN_H_*/

