#define DEBUG_LVL       4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "ble.stack"
#include "htd_device.h"
#include "nrf_log.h"
#include "htd_ble_stack.h"


#if 1
///////////////////////////////////////////////////////////////////////
// @brief 请求物理通信层收发MTU
static void ble_peripheral_gap_phy_update(uint16_t conn_handle)
{
    ret_code_t err_code;
#if defined(BLE_USING_S140)
    ble_gap_phys_t phys = {
        .tx_phys = BLE_GAP_PHY_2MBPS | BLE_GAP_PHY_1MBPS | BLE_GAP_PHY_CODED,
        .rx_phys = BLE_GAP_PHY_2MBPS | BLE_GAP_PHY_1MBPS | BLE_GAP_PHY_CODED,
    };
#else
    ble_gap_phys_t phys = {
        .tx_phys = BLE_GAP_PHY_2MBPS | BLE_GAP_PHY_1MBPS,
        .rx_phys = BLE_GAP_PHY_2MBPS | BLE_GAP_PHY_1MBPS,
    };
#endif
    err_code = sd_ble_gap_phy_update(conn_handle, &phys);
    APP_ERROR_CHECK(err_code);
}

// @brief 协议栈事件处理句柄
// @param 输入参数 p_ble_evt 蓝牙协议栈事件类型
// @param p_context 暂时没有用到该参数
static void ble_stack_evt_handle(ble_evt_t const * p_ble_evt, void * p_context)
{
    ret_code_t err_code;
    switch (p_ble_evt->header.evt_id) {
        case BLE_GAP_EVT_SEC_PARAMS_REQUEST: {       // 配对
            err_code = sd_ble_gap_sec_params_reply(p_ble_evt->evt.gap_evt.conn_handle, BLE_GAP_SEC_STATUS_PAIRING_NOT_SUPP, NULL, NULL);
            APP_ERROR_CHECK(err_code);
            break;
        }
        case BLE_GAP_EVT_PHY_UPDATE: {
            ble_gap_evt_phy_update_t const * p_phy_evt = &p_ble_evt->evt.gap_evt.params.phy_update;
            if (p_phy_evt->status == BLE_HCI_STATUS_CODE_LMP_ERROR_TRANSACTION_COLLISION) {
                print_log("LL transaction collision during PHY update.");
                break;
            }
            print_log("tx_phy=0x%x, rx_phy=0x%x", p_phy_evt->tx_phy, p_phy_evt->rx_phy);
            break;
        }
        case BLE_GAP_EVT_PHY_UPDATE_REQUEST: {
            ble_peripheral_gap_phy_update(p_ble_evt->evt.gap_evt.conn_handle);
            break;
        }
        case BLE_GAP_EVT_TIMEOUT: {
            err_code = htd_ble_gap_disconnected(p_ble_evt->evt.gap_evt.conn_handle);
            APP_ERROR_CHECK(err_code);
            print_warning("disconnected: GAP timeout.");
            break;
        }
        case BLE_GATTC_EVT_TIMEOUT: {
            err_code = htd_ble_gap_disconnected(p_ble_evt->evt.gattc_evt.conn_handle);
            APP_ERROR_CHECK(err_code);
            print_warning("disconnected: GATTC timeout.");
            break;
        }
        case BLE_GATTS_EVT_TIMEOUT: {
            err_code = htd_ble_gap_disconnected(p_ble_evt->evt.gatts_evt.conn_handle);
            APP_ERROR_CHECK(err_code);
            print_warning("disconnected: GATTS timeout.");
            break;
        }
        case BLE_EVT_USER_MEM_REQUEST: {
            err_code = sd_ble_user_mem_reply(p_ble_evt->evt.gap_evt.conn_handle, NULL);
            APP_ERROR_CHECK(err_code);
            break;
        }
        case BLE_GAP_EVT_DATA_LENGTH_UPDATE: {
            uint16_t max_tx = p_ble_evt->evt.gap_evt.params.data_length_update.effective_params.max_tx_octets;
            uint16_t max_rx = p_ble_evt->evt.gap_evt.params.data_length_update.effective_params.max_rx_octets;
            print_debug("gap evt data length update: max_tx=%d, max_rx=%d", max_tx, max_rx);
            break;
        }
        case BLE_GATTS_EVT_RW_AUTHORIZE_REQUEST: {
            ble_gatts_evt_rw_authorize_request_t req;
            ble_gatts_rw_authorize_reply_params_t auth_reply;
            req = p_ble_evt->evt.gatts_evt.params.authorize_request;
            if (req.type != BLE_GATTS_AUTHORIZE_TYPE_INVALID) {
                if ((req.request.write.op == BLE_GATTS_OP_PREP_WRITE_REQ)     ||
                    (req.request.write.op == BLE_GATTS_OP_EXEC_WRITE_REQ_NOW) ||
                    (req.request.write.op == BLE_GATTS_OP_EXEC_WRITE_REQ_CANCEL)) {
                    if (req.type == BLE_GATTS_AUTHORIZE_TYPE_WRITE) {
                        auth_reply.type = BLE_GATTS_AUTHORIZE_TYPE_WRITE;
                    } else {
                        auth_reply.type = BLE_GATTS_AUTHORIZE_TYPE_READ;
                    }
                    auth_reply.params.write.gatt_status = APP_FEATURE_NOT_SUPPORTED;
                    err_code = sd_ble_gatts_rw_authorize_reply(p_ble_evt->evt.gatts_evt.conn_handle, &auth_reply);
                    APP_ERROR_CHECK(err_code);
                }
            }
            break; // BLE_GATTS_EVT_RW_AUTHORIZE_REQUEST
        } 
        default: {
            break;
        }
    }
}
NRF_SDH_BLE_OBSERVER(ble_stack_observer, 3, ble_stack_evt_handle, NULL);

// @brief 协议栈初始化
void htd_ble_stack_init(void)
{
    ret_code_t err_code;
    err_code = nrf_sdh_enable_request();
    APP_ERROR_CHECK(err_code);

    // Configure the BLE stack using the default settings.
    // Fetch the start address of the application RAM.
    uint32_t ram_start = 0;
    err_code = nrf_sdh_ble_default_cfg_set(APP_BLE_CONN_CFG_TAG, &ram_start);
    APP_ERROR_CHECK(err_code);

    // Enable BLE stack.
    err_code = nrf_sdh_ble_enable(&ram_start);
    APP_ERROR_CHECK(err_code);
    
    print_debug("ble stack init finish. ram_start=0x%08x", ram_start);
}
#endif


///////////////////////////////////////////////////////////////////////
// @brief 获取设备名字
// @param out 输出参数，设备名字
// @param out_len 输入out的内存大小，输出获取到的名字长度
// @return 成功返回0，失败返回对应的错误码
int32_t htd_ble_gap_device_name_get(uint8_t* out, uint16_t* out_len)
{
    return sd_ble_gap_device_name_get(out, out_len);
}

// @brief 设置蓝牙名字
int32_t htd_ble_gap_device_name_set(const uint8_t* name, uint16_t name_len)
{
    ret_code_t err_code;
    ble_gap_conn_sec_mode_t sec_mode;
    BLE_GAP_CONN_SEC_MODE_SET_OPEN(&sec_mode);
    err_code = sd_ble_gap_device_name_set(&sec_mode, name, name_len);
    APP_ERROR_CHECK(err_code);
    return err_code;
}

// @brief 断开连接
// @param conn_handle 连接句柄
// @return 返回对应的错误码
uint32_t htd_ble_gap_disconnected(uint16_t conn_handle)
{
    return sd_ble_gap_disconnect(conn_handle, BLE_HCI_CONN_INTERVAL_UNACCEPTABLE);
}

// @brief 获取总的连接数
uint32_t htd_ble_link_count_get(void)
{
    return ble_conn_state_peripheral_conn_count() + ble_conn_state_central_conn_count();
}

// @brief 获取从设备的连接数
uint32_t htd_ble_peripherals_link_count_get(void)
{
    return ble_conn_state_peripheral_conn_count();
}

// @brief 获取主设备的连接数
uint32_t htd_ble_centrals_link_count_get(void)
{
    return ble_conn_state_central_conn_count();
}

// @brief 设置发送功率
// @param role 参考 BLE_GAP_TX_POWER_ROLES
// @param handle 根据 role 设置，如果为连接，则为连接句柄，如果为广播，则为广播句柄
// @param tx_power 发送功率，-40dBm, -20dBm, -16dBm, -12dBm, -8dBm, -4dBm, 0dBm, +3dBm and +4dBm
int32_t htd_ble_gap_tx_power_set(uint8_t role, uint16_t handle, int8_t tx_power)
{
    return sd_ble_gap_tx_power_set(role, handle, tx_power);
}

// @brief 获取外观特征值
// @param appearance 输出外观特征值
// @return 成功返回0，失败返回对应的错误码 
int32_t htd_ble_gap_appearance_get(uint16_t* appearance)
{
    return sd_ble_gap_appearance_get(appearance);
}

// @brief 设置外观特征值
// @param appearance 输出外观特征值
// @return 成功返回0，失败返回对应的错误码 
int32_t htd_ble_gap_appearance_set(uint16_t appearance)
{
    return sd_ble_gap_appearance_set(appearance);
}

// @brief 获取设备地址
// @param addr，输出设备地址
// @return 成功返回0，失败返回对应的错误码 
uint32_t htd_ble_gap_device_addr_get(ble_gap_addr_t *addr)
{
    return sd_ble_gap_addr_get(addr);
}

// @brief 启动扫描
// @param param 扫描参数
// @return 返回对应的错误码
int32_t htd_ble_gap_scan_start(const ble_gap_scan_params_t* param, ble_data_t const *buff)
{
    return sd_ble_gap_scan_start(param, buff);
}

// @brief 停止扫描
// @return 返回对应的错误码
int32_t htd_ble_gap_scan_stop(void)
{
    return sd_ble_gap_scan_stop();
}

// @brief 初始化gap参数
void htd_ble_gap_param_init(void)
{
    uint8_t dev_name[20];
    memset(dev_name, 0, sizeof(dev_name));
    memcpy(dev_name, BLE_DEVICE_NAME, BLE_DEVICE_NAME_LEN);
    htd_ble_gap_device_name_set(dev_name, BLE_DEVICE_NAME_LEN);
    
    ble_gap_conn_params_t gap_conn_params;
    memset(&gap_conn_params, 0, sizeof(gap_conn_params));
    gap_conn_params.min_conn_interval = (uint16_t)MSEC_TO_UNITS(20, UNIT_1_25_MS);
    gap_conn_params.max_conn_interval = (uint16_t)MSEC_TO_UNITS(75, UNIT_1_25_MS);
    gap_conn_params.slave_latency = 0;
    gap_conn_params.conn_sup_timeout = (uint16_t)MSEC_TO_UNITS(4000, UNIT_10_MS);
    ret_code_t err_code = sd_ble_gap_ppcp_set(&gap_conn_params);
    APP_ERROR_CHECK(err_code);
}


#if 1
///////////////////////////////////////////////////////////////////////
NRF_BLE_GATT_DEF(m_gatt);

// @brief 添加 uuid
uint32_t htd_ble_uuid_vs_add(ble_uuid128_t const *p_vs_uuid, uint8_t *p_uuid_type)
{
    return sd_ble_uuid_vs_add(p_vs_uuid, p_uuid_type);
}

// @brief 添加 service
uint32_t htd_ble_gatts_service_add(uint8_t type, ble_uuid_t const *p_uuid, uint16_t *p_handle)
{
    return sd_ble_gatts_service_add(type, p_uuid, p_handle);
}

// @brief 添加特征值
uint32_t htd_ble_gatts_characteristic_add(uint16_t service_handle, ble_gatts_char_md_t const *p_char_md, ble_gatts_attr_t const *p_attr_char_value, ble_gatts_char_handles_t *p_handles)
{
    return sd_ble_gatts_characteristic_add(service_handle, p_char_md, p_attr_char_value, p_handles);
}

// @brief gatt 事件句柄
static void gatt_evt_handler(nrf_ble_gatt_t * p_gatt, nrf_ble_gatt_evt_t const * p_evt)
{
    if (p_evt->evt_id == NRF_BLE_GATT_EVT_ATT_MTU_UPDATED) {    // 更新 MTU 大小
        print_log("ble Update MTU: 0x%X(%d)", p_evt->params.att_mtu_effective, p_evt->params.att_mtu_effective);
    } else if (p_evt->evt_id == NRF_BLE_GATT_EVT_DATA_LENGTH_UPDATED) {
        print_log("ble Update Gatt data length: 0x%x(%d)", p_evt->params.data_length, p_evt->params.data_length);
    }
}

// @brief gatt 初始化(主从设备都必须初始化该项)
void htd_ble_gatt_init(void)
{
    uint32_t err_code = nrf_ble_gatt_init(&m_gatt, gatt_evt_handler);
    APP_ERROR_CHECK(err_code);
    
    // 设置最大的 MTU
    //err_code = nrf_ble_gatt_att_mtu_central_set(&m_gatt, NRF_SDH_BLE_GATT_MAX_MTU_SIZE);
    //APP_ERROR_CHECK(err_code);

    err_code = nrf_ble_gatt_att_mtu_periph_set(&m_gatt, NRF_SDH_BLE_GATT_MAX_MTU_SIZE);
    APP_ERROR_CHECK(err_code);
}
#endif


