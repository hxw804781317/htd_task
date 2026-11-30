#ifndef _HTD_BLE_CONN_PARAM_H_
#define _HTD_BLE_CONN_PARAM_H_

#include <stdint.h>
#include <stdbool.h>
#include "nrf.h"
#include "ble.h"
#include "sdk_config.h"

#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/


//////////////////////////////////////////////////////////////////////
typedef uint16_t conn_handle_t;
#define CONN_HANDLE_INVALID             BLE_CONN_HANDLE_INVALID

// 连接间隔参数
typedef struct {
    uint16_t interval_min;          // 单位1.25ms
    uint16_t interval_max;
    uint16_t latency;
    uint16_t timeout;
} conn_params_t;

typedef enum {
    BLE_SPEED_INIT = 0,
    BLE_SPEED_FAST,
    BLE_SPEED_MEDIUM,
    BLE_SPEED_SLOW,
} ble_speed_t;


// @brief 更新连接参数初始化
int32_t htd_ble_conn_param_init(void);
// @brief 蓝牙是否连接
bool htd_ble_is_connected(void);
// @brief 判断是否有手机连接
bool htd_ble_is_connected_phone(void);
// @brief 断开蓝牙连接
// @param waite_all_disconnect 为true时，会等待所有连接都断开才返回，否则只是执行断开命令
void htd_ble_all_disconnected(bool waite_all_disconnect);
// @brief 设置交互时间
void htd_ble_conn_transfer_time_update(conn_handle_t conn_handle);
// @brief 获取MTU
uint16_t htd_ble_conn_params_mtu_get(conn_handle_t conn_handle);
// @brief 获取当前连接间隔
uint16_t htd_ble_conn_params_interval_ms_get(conn_handle_t conn_handle);
// @brief 获取当前连接参数
bool htd_ble_conn_params_get(conn_handle_t conn_handle, conn_params_t* p_param);
// @brief 获取连接设备mac地址
int32_t htd_ble_conn_mac_addr_get(conn_handle_t conn_handle, uint8_t* mac_addr);
// @brief 设置连接参数
void htd_ble_conn_params_set(conn_handle_t conn_handle, ble_speed_t speed);




#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/
#endif /*_HTD_BLE_CONN_PARAM_H_*/

