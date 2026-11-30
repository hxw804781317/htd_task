#ifndef _HTD_BLE_STACK_H_
#define _HTD_BLE_STACK_H_

#include "nordic_common.h"
#include "sdk_macros.h"
#include "sdk_config.h"

#include "app_util_platform.h"
#include "nrf_ble_gatt.h"
#include "nrf_sdh.h"
#include "nrf_sdh_soc.h"
#include "nrf_sdh_ble.h"
#include "ble.h"
#include "ble_conn_params.h"
#include "ble_conn_state.h"
#include "ble_gap.h"
#include "ble_gatt.h"
#include "ble_hci.h"
#include "ble_srv_common.h"

#include "htd_ble_svc_echo.h"
#include "htd_ble_central.h"
#include "htd_ble_scan.h"
#include "htd_ble_adv.h"
#include "htd_ble_conn_param.h"

#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/



//////////////////////////////////////////////////////////////////
#define APP_BLE_CONN_CFG_TAG            1
/**< Reply when unsupported features are requested. */
#define APP_FEATURE_NOT_SUPPORTED       (BLE_GATT_STATUS_ATTERR_APP_BEGIN + 2)




//////////////////////////////////////////////////////////////////
// @brief 协议栈初始化
void htd_ble_stack_init(void);






//////////////////////////////////////////////////////////////////
// @brief 获取设备名字
// @param out 输出参数，设备名字
// @param out_len 输入out的内存大小，输出获取到的名字长度
// @return 成功返回0，失败返回对应的错误码
int32_t htd_ble_gap_device_name_get(uint8_t* out, uint16_t* out_len);
// @brief 设置蓝牙名字
int32_t htd_ble_gap_device_name_set(const uint8_t* name, uint16_t name_len);
// @brief 断开连接
// @param conn_handle 连接句柄
// @return 返回对应的错误码
uint32_t htd_ble_gap_disconnected(uint16_t conn_handle);
// @brief 获取总的连接数
uint32_t htd_ble_link_count_get(void);
// @brief 获取从设备的连接数
uint32_t htd_ble_peripherals_link_count_get(void);
// @brief 获取主设备的连接数
uint32_t htd_ble_centrals_link_count_get(void);
// @brief 设置发送功率
// @param role 参考 BLE_GAP_TX_POWER_ROLES
// @param handle 根据 role 设置，如果为连接，则为连接句柄，如果为广播，则为广播句柄
// @param tx_power 发送功率，-40dBm, -20dBm, -16dBm, -12dBm, -8dBm, -4dBm, 0dBm, +3dBm and +4dBm
int32_t htd_ble_gap_tx_power_set(uint8_t role, uint16_t handle, int8_t tx_power);
// @brief 获取外观特征值
// @param appearance 输出外观特征值
// @return 成功返回0，失败返回对应的错误码 
int32_t htd_ble_gap_appearance_get(uint16_t* appearance);
// @brief 设置外观特征值
// @param appearance 输出外观特征值
// @return 成功返回0，失败返回对应的错误码 
int32_t htd_ble_gap_appearance_set(uint16_t appearance);
// @brief 获取设备地址
// @param addr，输出设备地址
// @return 成功返回0，失败返回对应的错误码 
uint32_t htd_ble_gap_device_addr_get(ble_gap_addr_t *addr);
// @brief 启动扫描
// @param param 扫描参数
// @return 返回对应的错误码
int32_t htd_ble_gap_scan_start(const ble_gap_scan_params_t* param, ble_data_t const *buff);
// @brief 停止扫描
// @return 返回对应的错误码
int32_t htd_ble_gap_scan_stop(void);
// @brief 初始化gap参数
void htd_ble_gap_param_init(void);




//////////////////////////////////////////////////////////////////
// @brief 添加 uuid
uint32_t htd_ble_uuid_vs_add(ble_uuid128_t const *p_vs_uuid, uint8_t *p_uuid_type);
// @brief 添加 service
uint32_t htd_ble_gatts_service_add(uint8_t type, ble_uuid_t const *p_uuid, uint16_t *p_handle);
// @brief 添加特征值
uint32_t htd_ble_gatts_characteristic_add(uint16_t service_handle, ble_gatts_char_md_t const *p_char_md, ble_gatts_attr_t const *p_attr_char_value, ble_gatts_char_handles_t *p_handles);
// @brief gatt 初始化(主从设备都必须初始化该项)
void htd_ble_gatt_init(void);


#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_HTD_BLE_STACK_H_*/

