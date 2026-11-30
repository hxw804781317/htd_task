#ifndef _HTD_BLE_ADV_H_
#define _HTD_BLE_ADV_H_



#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/


///////////////////////////////////////////////////////////////////////////////////////////
// 广播时间间隔，单位0.625 ms；256 * 0.625 = 160ms
#define APP_ADV_FAST_INTERVAL           256
// 单位0.625 ms；800 * 0.625 = 500ms
#define APP_ADV_SLOW_INTERVAL           (800*4)
// 广播超时时间
#define APP_ADV_TIMEOUT_IN_SECONDS      0

// 蓝牙名字
#define BLE_DEVICE_NAME                 "nrf5xx_adv"
// 蓝牙名字长度
#define BLE_DEVICE_NAME_LEN             (sizeof(BLE_DEVICE_NAME) - 1)



// @breif 初始化广播
void htd_ble_adv_init(uint8_t fast);
// @brief 启动广播
// @param on 开启还是关闭
void htd_ble_adv_start(uint8_t on);
// @brief 判断广播是否在运行
uint8_t htd_ble_adv_is_start(void);
// @brief 延迟开/关广播
void htd_ble_adv_delay_ms_start(uint32_t ms, uint8_t on);
// @brief 查找蓝牙广播中的名字(包括段名字和长名字)
// @param adv_data 广播数据，advDataLen 广播数据长度
// @param name 解析的蓝牙设备名字
// @return 成功返回true，失败返回false
bool htd_ble_adv_find_name(const uint8_t* adv_data, uint16_t adv_data_len, char const *name);
// @brief 查找蓝牙广播中的完整名字
// @param adv_data 广播数据，advDataLen 广播数据长度
// @param name 解析的蓝牙设备名字
// @return 成功返回true，失败返回false
bool htd_ble_adv_find_complete_name(const uint8_t* adv_data, uint16_t adv_data_len, char const *complete_name);
// @brief 查找蓝牙广播中的短名字
// @param adv_data 广播数据，advDataLen 广播数据长度
// @param name 解析的蓝牙设备名字
// @return 成功返回true，失败返回false
bool htd_ble_adv_find_short_name(const uint8_t* adv_data, uint16_t adv_data_len, char const *short_name);
// @brief 查找蓝牙 uuid
// @param adv_data 广播数据，advDataLen 广播数据长度
// @param uuid 蓝牙uuid，16bit长度
// @return 成功返回true，失败返回false
bool htd_ble_adv_find_uuid(const uint8_t* adv_data, uint16_t adv_data_len, uint16_t uuid);
// @brief 解析完整名字
uint32_t htd_ble_adv_parse_complete_name(const uint8_t* adv_data, uint16_t adv_data_len, const uint8_t** out, uint16_t* out_len);


#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_HTD_BLE_ADV_H_*/

