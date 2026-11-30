#ifndef _HTD_BLE_CENTRAL_H_
#define _HTD_BLE_CENTRAL_H_

#include "ble_gap.h"



//////////////////////////////////////////////////////////////////////
// @brief 主设备连接回调
void ble_central_on_gap_connect_evt_callback(uint16_t handle);
// @brief 主设备断开连接回调
void ble_central_on_gap_disconnect_evt_callback(uint16_t handle);
// @brief 主设备连接超时回调事件
void ble_central_on_gap_connect_timeout_evt_callback(void);
// @brief 主设备使能通告回调
void ble_central_on_gatt_set_notify_enable_callback(uint16_t handle);
// @brief 主设备连接验证失败回调
void ble_central_on_dev_connect_verify_failed_callback(uint16_t handle);




//////////////////////////////////////////////////////////////////////
// @brief 初始化
void htd_ble_central_init(void);
// @brief 处理协议栈事件
void ble_central_on_stack_evt(ble_evt_t const * p_ble_evt);
// @brief 连接某个设备
// @param addr 设备地址
uint32_t ble_central_connect(const ble_gap_addr_t* addr);
// @brief 发送数据给手臂端
uint32_t ble_central_send(uint16_t connHandle, const uint8_t* data, uint16_t dataLen);
// @brief 断开从设备的连接
uint32_t ble_central_disconnect(void);
// @brief 设置通过验证命令
void ble_central_connect_set_verify(uint16_t handle);
// @brief 判断是否通过验证
bool ble_central_connect_is_verify(void);


// @brief 设置为高速模式
void ble_central_set_conn_param_high_speed_mode(void);
// @brief 设置为低速模式
void ble_central_set_conn_param_low_speed_mode(void);


// @brief 获取主设备的连接句柄
uint16_t ble_central_get_conn_handle(void);
// @brief 判断是否服务发现
uint8_t ble_central_is_discovery_finish(void);
// @brief 判断连接是否存在
uint8_t ble_central_is_connect_device(void);






#endif /*_HTD_BLE_CENTRAL_H_*/

