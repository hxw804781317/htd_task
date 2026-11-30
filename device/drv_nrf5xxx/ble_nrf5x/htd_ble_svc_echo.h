#ifndef _HTD_BLE_SVC_ECHO_H_
#define _HTD_BLE_SVC_ECHO_H_

#include <stdint.h>
#include <stdbool.h>
#include "nrf.h"
#include "ble.h"
#include "sdk_config.h"

#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/


///////////////////////////////////////////////////////////////////////
// 配置安全参数
#define SEC_PARAM_BOND               1                           /**< Perform bonding. */
#define SEC_PARAM_MITM               0                           /**< Man In The Middle protection not required. */
#define SEC_PARAM_LESC               0                           /**< LE Secure Connections not enabled. */
#define SEC_PARAM_KEYPRESS           0                           /**< Keypress notifications not enabled. */
#define SEC_PARAM_IO_CAPABILITIES    BLE_GAP_IO_CAPS_NONE        /**< No I/O capabilities. */
#define SEC_PARAM_OOB                0                           /**< Out Of Band data not available. */
#define SEC_PARAM_MIN_KEY_SIZE       7                           /**< Minimum encryption key size in octets. */
#define SEC_PARAM_MAX_KEY_SIZE       16                          /**< Maximum encryption key size in octets. */


// 配置接收和发送的最大长度
#define OPCODE_LENGTH               1
#define HANDLE_LENGTH               2
#if defined(NRF_SDH_BLE_GATT_MAX_MTU_SIZE) && (NRF_SDH_BLE_GATT_MAX_MTU_SIZE != 0)
    #define BLE_MAX_DATA_LEN        (NRF_SDH_BLE_GATT_MAX_MTU_SIZE - OPCODE_LENGTH - HANDLE_LENGTH)
#else
    #error NRF_SDH_BLE_GATT_MAX_MTU_SIZE is not defined.
#endif
#define BLE_MAX_CHAR_LEN            BLE_MAX_DATA_LEN




///////////////////////////////////////////////////////////////////////
// @brief 获取连接的句柄
uint16_t htd_ble_svc_echo_conn_handle_get(void);
// @brief 判断从设备是否连接
uint8_t htd_ble_svc_echo_is_connecting(void);
// @brief 获取mtu值
uint16_t htd_ble_svc_echo_mtu_get(void);
// @brief 断开重设备连接
uint32_t htd_ble_svc_echo_disconnect(void);
// @brief 发送函数
// @param conn_handle 连接句柄，tx 发送句柄
// @param p_buff 发送的数据；buffLen 发送的数据长度
// @return 返回发送结果
uint32_t htd_ble_svc_echo_notify(const uint8_t *p_buff, uint16_t buff_len);
// @brief gatt 初始化
// @return 成功返回0，失败返回非0
int32_t htd_ble_svc_echo_init(void);



#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_HTD_BLE_SVC_ECHO_H_*/

