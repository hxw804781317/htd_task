#include "htd_device.h"
#include "htd_ble_stack.h"
#include "htd_ble_central.h"
#include "htd_ble_discovery.h"



////////////////////////////////////////////////////////////////////////////////
// 用于通讯服务，子端结构体
typedef struct {
    uint16_t conn_handle;       // 存储连接句柄
    uint16_t cccd_handle;       // 存储子端的配置句柄
    uint16_t rx_handle;         // 存储接收子端数据的句柄
    uint16_t tx_handle;         // 存储发送子端的数据句柄

    uint8_t is_verify;
    uint8_t verify_count;
}peripheral_handle_t;
static peripheral_handle_t m_peripheral;
static ble_gap_conn_params_t m_connection_param;



uint8_t ble_central_update_connect_param(uint8_t LowPowerFlag);



void BLE_ConnectEnterSlowlySpeedHandle(void* arg)
{
    ble_central_update_connect_param(true);
}

// @brief 更新连接间隔
uint8_t ble_central_update_connect_param(uint8_t LowPowerFlag)
{
    uint32_t err_code;
    ble_gap_conn_params_t params;

    if (m_peripheral.conn_handle == BLE_CONN_HANDLE_INVALID) {
        print_log("The connect handle is invalid.");
        return FALSE;
    }

    if (LowPowerFlag) {
        // 慢速
        if (m_connection_param.min_conn_interval == LOW_POWER_MIN_CONNECTION_INTERVAL && 
            m_connection_param.max_conn_interval == LOW_POWER_MAX_CONNECTION_INTERVAL) {
            return FALSE;
        }
        params.conn_sup_timeout = LOW_POWER_SUPERVISION_TIMEOUT;
        params.slave_latency = LOW_POWER_SLAVE_LATENCY;
        params.min_conn_interval = LOW_POWER_MIN_CONNECTION_INTERVAL;
        params.max_conn_interval = LOW_POWER_MAX_CONNECTION_INTERVAL;
    } else {
        // 快速
        if (m_connection_param.min_conn_interval == MIN_CONNECTION_INTERVAL && 
            m_connection_param.max_conn_interval == MAX_CONNECTION_INTERVAL)
        {
            // 10s之后自动进入低速状态
            hal_timer_event_start(EVENT_STATUS_START, 10*1000, BLE_ConnectEnterSlowlySpeedHandle, NULL);
            return FALSE;
        }
        params.conn_sup_timeout = SUPERVISION_TIMEOUT;
        params.slave_latency = SLAVE_LATENCY;
        params.min_conn_interval = MIN_CONNECTION_INTERVAL;
        params.max_conn_interval = MAX_CONNECTION_INTERVAL;
    }
    
    err_code = sd_ble_gap_conn_param_update(m_peripheral.conn_handle, &params);
    if (err_code == NRF_SUCCESS) {
        m_connection_param.conn_sup_timeout = params.conn_sup_timeout;
        m_connection_param.slave_latency = params.slave_latency;
        m_connection_param.min_conn_interval = params.min_conn_interval;
        m_connection_param.max_conn_interval = params.max_conn_interval;
    }
    
    print_warning("conn param update(%d): min:%d, max:%d", 
        err_code, params.min_conn_interval, params.max_conn_interval);
    if (FALSE == LowPowerFlag){
        // 10s 之后进入低功耗
        hal_timer_event_start(EVENT_STATUS_START, 10*1000, BLE_ConnectEnterSlowlySpeedHandle, NULL);
    }
    return TRUE;
}

// @brief 设置为高速模式
void ble_central_set_conn_param_high_speed_mode(void)
{
    uint32_t err_code;
    ble_gap_conn_params_t conn_param;
    conn_param.conn_sup_timeout = SUPERVISION_TIMEOUT;
    conn_param.slave_latency = SLAVE_LATENCY;
    conn_param.min_conn_interval = (uint16_t)MSEC_TO_UNITS(20, UNIT_1_25_MS);
    conn_param.max_conn_interval = (uint16_t)MSEC_TO_UNITS(100, UNIT_1_25_MS);
    err_code = sd_ble_gap_conn_param_update(m_peripheral.conn_handle, &conn_param);
    if (err_code != NRF_SUCCESS) {
        print_error("set connect param to high speed mode failed. err_code=%d", err_code);
    }
}

// @brief 设置为低速模式
void ble_central_set_conn_param_low_speed_mode(void)
{
    uint32_t err_code;
    ble_gap_conn_params_t conn_param;
    conn_param.conn_sup_timeout = (uint16_t)MSEC_TO_UNITS(20000, UNIT_10_MS);
    conn_param.slave_latency = 2;
    conn_param.min_conn_interval = (uint16_t)MSEC_TO_UNITS(200, UNIT_1_25_MS);
    conn_param.max_conn_interval = (uint16_t)MSEC_TO_UNITS(250, UNIT_1_25_MS);
    err_code = sd_ble_gap_conn_param_update(m_peripheral.conn_handle, &conn_param);
    if (err_code != NRF_SUCCESS) {
        print_error("set connect param to high speed mode failed. err_code=%d", err_code);
    }
}




////////////////////////////////////////////////////////////////////////////////
// @brief 主设备向从设备发送数据
// @param buff 发送的数据，buffLen 发送的数据长度
static uint32_t ble_central_send_buff(const uint8_t* buff, uint16_t buffLen)
{
    uint32_t nRet;
    uint32_t count = 0;

    if (m_peripheral.tx_handle == BLE_GATT_HANDLE_INVALID || m_peripheral.conn_handle == BLE_CONN_HANDLE_INVALID) {
        return NRF_ERROR_INVALID_STATE;
    }

    ble_gattc_write_params_t const write_params = {
        .write_op = BLE_GATT_OP_WRITE_CMD,
        .flags    = BLE_GATT_EXEC_WRITE_FLAG_PREPARED_WRITE,
        .handle   = m_peripheral.tx_handle,
        .offset   = 0,
        .len      = buffLen,
        .p_value  = buff,
    };

    do  {
        nRet = sd_ble_gattc_write(m_peripheral.conn_handle, &write_params);
        if (nRet == NRF_ERROR_BUSY) {
            htd_delay_ms(1);
            count++;
        }
    }while (nRet == NRF_ERROR_BUSY && count < 6);
    return nRet;
}

// @brief 发送数据给手臂端
uint32_t ble_central_send(uint16_t conn_handle, const uint8_t* data, uint16_t data_len)
{
    // 参数判断
    if (NULL == data || data_len == 0 || data_len > BLE_MAX_DATA_LEN) {
        print_error("send to m_peripheral error, data_len=%d", data_len);
        return NRF_ERROR_INVALID_PARAM;
    }
    
    // 发送句柄错误
    //if (conn_handle != m_peripheral.conn_handle) {
    //    print_error("send to m_peripheral error. connHandle=%d->%d", m_peripheral.conn_handle, conn_handle);
    //    return FALSE;
    //}
    
    // 直接发送数据
    return ble_central_send_buff(data, data_len);
}

// @brief 连接某个设备
// @param addr 设备地址
uint32_t ble_central_connect(const ble_gap_addr_t* addr)
{
    ret_code_t err_code;
    ble_gap_conn_params_t connect_param;
    connect_param.min_conn_interval = MIN_CONNECTION_INTERVAL;
    connect_param.max_conn_interval = MAX_CONNECTION_INTERVAL;
    connect_param.slave_latency     = SLAVE_LATENCY;
    connect_param.conn_sup_timeout  = SUPERVISION_TIMEOUT;
    err_code = sd_ble_gap_connect(addr, &m_scan_params, &connect_param, APP_BLE_CONN_CFG_TAG);
    if (err_code != NRF_SUCCESS) {
        print_error("Connection Request Failed, reason %d", err_code);
        return err_code;
    }
    print_log("Connect device success. %02x:%02x:%02x:%02x", addr->addr[2], addr->addr[3], addr->addr[4], addr->addr[5]);
    return err_code;
}

// @brief 断开连接
uint32_t ble_central_disconnect(void)
{
    if (m_peripheral.conn_handle != BLE_CONN_HANDLE_INVALID) {
        return htd_ble_gap_disconnected(m_peripheral.conn_handle);
    }
    return NRF_ERROR_INVALID_STATE;
}

// @brief 获取主设备的连接句柄
uint16_t ble_central_get_conn_handle(void)
{
    return m_peripheral.conn_handle;
}




////////////////////////////////////////////////////////////////////////////////
// @brief 判断是否服务发现
uint8_t ble_central_is_discovery_finish(void)
{
    if (m_peripheral.cccd_handle == BLE_GATT_HANDLE_INVALID)
        return FALSE;
    if (m_peripheral.tx_handle == BLE_GATT_HANDLE_INVALID)
        return FALSE;
    if (m_peripheral.rx_handle == BLE_GATT_HANDLE_INVALID)
        return FALSE;
    return TRUE;
}

// @brief 判断连接是否存在
uint8_t ble_central_is_connect_device(void)
{
    return ((m_peripheral.conn_handle == BLE_CONN_HANDLE_INVALID) ? FALSE : TRUE);
}


////////////////////////////////////////////////////////////////////////////////
// @brief 主设备连接验证失败回调
__WEAK void ble_central_on_dev_connect_verify_failed_callback(uint16_t handle)
{
}

// @brief 验证句柄
void ble_central_connect_verify_handle(void* arg)
{
    // 多久没有通过登录验证，断开连接
    if (m_peripheral.is_verify) {
        return;
    }
    
    if (m_peripheral.verify_count++ > 5) {
        // TODO: 如果此时连接正常，却没有验证登录，同时没有服务发现，是否重启
        if (ble_central_is_connect_device()) {
            if (! ble_central_is_discovery_finish()) {
                // 重启之前保存必要的数据
                print_debug("verify failed.");
                ble_central_on_dev_connect_verify_failed_callback(m_peripheral.conn_handle);
            }
            // 断开连接
            ble_central_disconnect();
        }
        return;
    }
    hal_timer_event_start(EVENT_STATUS_START, 1000, ble_central_connect_verify_handle, NULL);
}

// @brief 设置通过验证命令
void ble_central_connect_set_verify(uint16_t handle)
{
    if (m_peripheral.conn_handle == handle) {
        m_peripheral.is_verify = true;
    }
}

// @brief 判断是否通过验证
bool ble_central_connect_is_verify(void)
{
    return m_peripheral.is_verify;
}


// @brief 主设备连接回调
__WEAK void ble_central_on_gap_connect_evt_callback(uint16_t handle)
{
}
// @brief 处理连接事件
void ble_central_on_gap_connect_evt(const ble_gap_evt_t* gap)
{
    print_log("ble central connect.");
    m_peripheral.conn_handle = gap->conn_handle;
    m_peripheral.tx_handle = BLE_GATT_HANDLE_INVALID;
    m_peripheral.rx_handle = BLE_GATT_HANDLE_INVALID;
    m_peripheral.cccd_handle = BLE_GATT_HANDLE_INVALID;
    m_peripheral.is_verify = false;
    m_peripheral.verify_count = 0;
    hal_timer_event_start(EVENT_STATUS_START, 1000, ble_central_connect_verify_handle, NULL);

    ble_discovery_start(gap->conn_handle);
    ble_central_on_gap_connect_evt_callback(gap->conn_handle);
    
    //print_log("ble disconnected.");
    //htd_ble_gap_disconnected(gap->conn_handle);
}

// @brief 主设备断开连接回调
__WEAK void ble_central_on_gap_disconnect_evt_callback(uint16_t handle)
{
}
// @brief 处理断开事件
void ble_central_on_gap_disconnect_evt(const ble_gap_evt_t* gap)
{
    if (NULL == gap) {
        return;
    }
    if (m_peripheral.conn_handle == gap->conn_handle) {
        m_peripheral.conn_handle = BLE_CONN_HANDLE_INVALID;
        ble_central_on_gap_disconnect_evt_callback(gap->conn_handle);
    }
    print_log("Central disconnet reason: %d", gap->params.disconnected.reason);
}

// @brief 主设备连接超时回调事件
__WEAK void ble_central_on_gap_connect_timeout_evt_callback(void)
{

}
// @brief 超时
void ble_central_on_gap_timeout_evt(const ble_gap_evt_timeout_t* timeout)
{
    if (timeout->src == BLE_GAP_TIMEOUT_SRC_CONN) {
        print_log("Connect timeout.");
        ble_central_on_gap_connect_timeout_evt_callback();
    }
}

// @breif 接收数据
void ble_central_on_gatt_hvx_evt(const ble_evt_t* p_evt)
{
    const ble_gattc_evt_t* gattc = &p_evt->evt.gattc_evt;
    if (gattc->conn_handle != m_peripheral.conn_handle) {
        return;
    }
    
    if (gattc->params.hvx.handle == m_peripheral.rx_handle) {
        // 接收到数据
        //print_debug("Recv peer device data: ");
        //print_hex(hvx->data, hvx->len);
        ble_recv_packet_callback(BLE_GAP_ROLE_CENTRAL, gattc->conn_handle, gattc->params.hvx.data, gattc->params.hvx.len);
    }
}

// @brief 主设备使能通告回调
__WEAK void ble_central_on_gatt_set_notify_enable_callback(uint16_t handle)
{
}
// @breif 写回复
void ble_central_on_gatt_write_rsp_evt(const ble_gattc_evt_t* gattc)
{
    ASSERT(gattc);
    if (gattc->conn_handle != m_peripheral.conn_handle) {
        return;
    }
    if (gattc->params.write_rsp.handle == m_peripheral.cccd_handle) {
        // 连接参数更新为快速模式
        ble_central_set_conn_param_high_speed_mode();
        ble_central_on_gatt_set_notify_enable_callback(m_peripheral.conn_handle);
    }
}

// @brief 使能写句柄
static uint32_t cccd_configure(uint16_t connHandle, uint16_t cccdHandle, bool enable)
{
    uint8_t buf[BLE_CCCD_VALUE_LEN];
    buf[0] = enable ? BLE_GATT_HVX_NOTIFICATION : 0;
    buf[1] = 0;
    ble_gattc_write_params_t const write_params = {
        .write_op = BLE_GATT_OP_WRITE_REQ,
        .flags = BLE_GATT_EXEC_WRITE_FLAG_PREPARED_WRITE,
        .handle = cccdHandle,
        .offset = 0,
        .len = BLE_CCCD_VALUE_LEN,
        .p_value = buf
    };
    return sd_ble_gattc_write(connHandle, &write_params);
}

// @brief 服务发现句柄
void ble_service_discovery_handle(ble_db_discovery_evt_t * p_evt)
{
    if (NULL == p_evt || p_evt->evt_type != BLE_DB_DISCOVERY_COMPLETE) {
        return; 
    }

    uint16_t rx = BLE_GATT_HANDLE_INVALID;
    uint16_t tx = BLE_GATT_HANDLE_INVALID;
    uint16_t cccd = BLE_GATT_HANDLE_INVALID;
    if (p_evt->params.discovered_db.srv_uuid.uuid == BLE_SBT_SERVICE_UUID) {
        for (uint32_t i=0; i<p_evt->params.discovered_db.char_count; i++) {
            // 提取相关特征值
            const ble_gatt_db_char_t * p_char = &(p_evt->params.discovered_db.charateristics[i]);
            if (p_char->characteristic.uuid.uuid == BLE_SBT_TX1_CHAR_UUID) {
                rx = p_char->characteristic.handle_value;
                cccd = p_char->cccd_handle;
            } else if (p_char->characteristic.uuid.uuid == BLE_SBT_RX1_CHAR_UUID) {
                tx = p_char->characteristic.handle_value;
            }
        }
    }
    
    // 服务发现完成，启动使能接收功能
    if (tx != BLE_GATT_HANDLE_INVALID && rx != BLE_GATT_HANDLE_INVALID && cccd != BLE_GATT_HANDLE_INVALID) {
        ret_code_t err_code = cccd_configure(p_evt->conn_handle, cccd, true);
        APP_ERROR_CHECK(err_code); 
        // 更新参数
        if (m_peripheral.conn_handle != BLE_CONN_HANDLE_INVALID) {
            m_peripheral.cccd_handle = cccd;
            m_peripheral.rx_handle = rx;
            m_peripheral.tx_handle = tx;
            print_log("central discover finish. cccd=%d, rx=%d, tx=%d", m_peripheral.cccd_handle, m_peripheral.rx_handle, m_peripheral.tx_handle);
        }
    } else {
        // 无法完整发现设备，断开与设备的连接
        print_warning("Can't discovery service handle.");
        htd_ble_gap_disconnected(p_evt->conn_handle);
    }
}

// @brief 主设备处理协议栈事件
static void ble_central_on_stack_evt(ble_evt_t const * p_ble_evt)
{
    uint16_t role = ble_conn_state_role(p_ble_evt->evt.gap_evt.conn_handle);
    if (role == BLE_GAP_ROLE_PERIPH) {
        return;
    }
    
    switch (p_ble_evt->header.evt_id) {
        case BLE_GAP_EVT_CONNECTED: {
            ble_central_on_gap_connect_evt(&p_ble_evt->evt.gap_evt);
            break;
        }
        case BLE_GAP_EVT_DISCONNECTED: {
            ble_central_on_gap_disconnect_evt(&p_ble_evt->evt.gap_evt);
            break;
        }
        case BLE_GAP_EVT_TIMEOUT: {
            ble_central_on_gap_timeout_evt(&p_ble_evt->evt.gap_evt.params.timeout);
            break;
        }
        case BLE_GATTC_EVT_HVX: {
            ble_central_on_gatt_hvx_evt(p_ble_evt);
            break;
        }
        case BLE_GATTC_EVT_WRITE_RSP: {
            ble_central_on_gatt_write_rsp_evt(&p_ble_evt->evt.gattc_evt);
            break;
        }
        case BLE_GAP_EVT_CONN_PARAM_UPDATE: {            // 更新连接参数
            //ble_gap_conn_params_t* p_conn_params;
            //p_conn_params = &p_ble_evt->evt.gap_evt.params.conn_param_update.conn_params;
            break;
        }
        case BLE_GATTC_EVT_READ_RSP: {
            break;
        }
        case BLE_GATTC_EVT_WRITE_CMD_TX_COMPLETE: {
            break;
        }
        default: {
            return;
        }
    }
}

// @brief 初始化
void htd_ble_central_init(void)
{
    m_peripheral.conn_handle = BLE_CONN_HANDLE_INVALID;
    m_peripheral.tx_handle = BLE_GATT_HANDLE_INVALID;
    m_peripheral.rx_handle = BLE_GATT_HANDLE_INVALID;
    m_peripheral.cccd_handle = BLE_GATT_HANDLE_INVALID;
    NRF_SDH_BLE_OBSERVER(m_ble_central, APP_BLE_OBSERVER_PRIO, ble_central_on_stack_evt, NULL);

     // 初始化发现服务
    htd_ble_discovery_init(ble_service_discovery_handle);
     
    // 添加服务发现
    htd_ble_discovery_add(BLE_SBT_SERVICE_UUID, BLE_UUID_TYPE_BLE);
}



