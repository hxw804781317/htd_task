#define DEBUG_LVL       4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "ble.conn_param"
#include "htd_device.h"
#include "htd_ble_stack.h"
#include "htd_ble_svc_echo.h"
#include "app_timer.h"


//////////////////////////////////////////////////////////////////////
// 多久没有数据交互配置为低速
#define TRANSFER_NONE_TIMEOUT_MS        10000
// 最大MTU值
#define BLE_MAX_MTU                     243             //517, 247

// 连接参数管理
typedef struct {
    int8_t rssi;                    // 信号强度
    uint8_t role;                   // BLE_GAP_ROLE_PERIPH, BLE_GAP_ROLE_CENTRE
    conn_handle_t conn_handle;      // 连接 id
    uint16_t mtu;                   // mtu值
    uint32_t last_transfer_ms;      // 最后一次交互时间
    volatile uint32_t update_ms;    // 更新时间点
    conn_params_t params;           // 连接参数
} ble_conn_params_manage_t;
static ble_conn_params_manage_t m_conn_params[NRF_SDH_BLE_TOTAL_LINK_COUNT];

// ios 连接间隔参数
//const static conn_params_t ios_fast_model_conn_params = {MSEC_TO_UNITS(20, 1250), MSEC_TO_UNITS(20, 1250), 0, MSEC_TO_UNITS(5000, 10000)};
// 非ios连接间隔参数
//const static conn_params_t def_fast_model_conn_params = {MSEC_TO_UNITS(7.5, 1250), MSEC_TO_UNITS(15, 1250), 0, MSEC_TO_UNITS(5000, 10000)}; 
const static conn_params_t def_fast_model_conn_params = {MSEC_TO_UNITS(20, 1250), MSEC_TO_UNITS(50, 1250), 0, MSEC_TO_UNITS(5000, 10000)};
const static conn_params_t def_medi_model_conn_params = {MSEC_TO_UNITS(50, 1250), MSEC_TO_UNITS(80, 1250), 0, MSEC_TO_UNITS(5000, 10000)};
const static conn_params_t def_slow_model_conn_params = {MSEC_TO_UNITS(100, 1250), MSEC_TO_UNITS(125, 1250), 2, MSEC_TO_UNITS(5000, 10000)};
// ios: inter_max * (latency + 1) <= 2seconds
//      inter_min >= 20ms
//      inter_min + 20ms <= inter_max
//      latency <= 4
//      timeout <= 6seconds


// @brief 更新连接参数
static bool ble_conn_params_update(conn_handle_t conn_handle, uint16_t interval_min, uint16_t interval_max, uint16_t latency, uint16_t timeout)
{
    ble_gap_conn_params_t conn_params;
    conn_params.max_conn_interval = interval_max;
    conn_params.min_conn_interval = interval_min;
    conn_params.slave_latency = latency;
    conn_params.conn_sup_timeout = timeout;
    uint32_t err_code = sd_ble_gap_conn_param_update(conn_handle, &conn_params);
    print_warning("set connect param. conn_handle=%d(%d, %d, %d, %d), err_code=%d, time_ms=%u", 
                    conn_handle, interval_min, interval_max, latency, timeout, err_code, htd_time_ms_get());
    return (err_code == NRF_SUCCESS);
}

// @brief 连接参数转速度模式
static ble_speed_t conn_params_to_speed_model(const conn_params_t *p_param)
{
    ASSERT(p_param);
    if (p_param->interval_min >= 64) {          // 64*1.25=80; 大于80ms认为是低速了
        return BLE_SPEED_SLOW;
    } else if (p_param->interval_min >= 24) {   // 24*1.25=30; 大于30ms小于80ms认为是中速
        return BLE_SPEED_MEDIUM;
    } else {
        return BLE_SPEED_FAST;
    }
}

// @brief 根据速度模式获取连接参数
static const conn_params_t *conn_params_get(ble_speed_t speed) 
{
    // 需要根据手机类型进行配置
    if (speed == BLE_SPEED_FAST) {
        return &def_fast_model_conn_params;
    }
    if (speed == BLE_SPEED_MEDIUM) {
        return &def_medi_model_conn_params;
    }
    return &def_slow_model_conn_params;
}

// @brief 连接间隔监督句柄
static void conn_params_supervise_timer_handle(void* arg)
{
    uint32_t i;
    const conn_params_t *p_param;
    uint32_t now_ms = htd_time_ms_get();
    for (i=0; i<ARRAY_COUNT(m_conn_params); ++i) {
        if (m_conn_params[i].conn_handle == CONN_HANDLE_INVALID) {
            continue;
        }
        if (conn_params_to_speed_model(&m_conn_params[i].params) == BLE_SPEED_SLOW) {
            continue;
        }
        // 超过10秒, 设置为低速
        if (htd_time_ms_diff(now_ms, m_conn_params[i].last_transfer_ms) >= TRANSFER_NONE_TIMEOUT_MS) {
            p_param = conn_params_get(BLE_SPEED_SLOW);
            if (ble_conn_params_update(m_conn_params[i].conn_handle, p_param->interval_min, p_param->interval_max, p_param->latency, p_param->timeout)) {
                memcpy(&m_conn_params[i].params, p_param, sizeof(conn_params_t));
            }
            m_conn_params[i].update_ms = now_ms;
        }
        break;
    }
    if (i >= ARRAY_COUNT(m_conn_params)) {
        print_warning("conn param supervise exit.");
        return;
    }
    htd_task_load_timer_function(false, 5000, conn_params_supervise_timer_handle, NULL);
}

// @brief 获取连接序号
static uint32_t conn_index_get(conn_handle_t conn_handle)
{
    uint32_t idx = 0xffffffff;
    for (int i=0; i<ARRAY_COUNT(m_conn_params); ++i) {
        if (m_conn_params[i].conn_handle == conn_handle) {
            idx = i;
            break;
        }
        if (m_conn_params[i].conn_handle == CONN_HANDLE_INVALID) {
            idx = i;
        }
    }
    return idx;
}

// @brief 设置设备类型
static void ble_conn_params_role_set(conn_handle_t conn_handle, uint8_t role)
{
    uint32_t idx = conn_index_get(conn_handle);
    if (idx < ARRAY_COUNT(m_conn_params)) {
        m_conn_params[idx].conn_handle = conn_handle;
        m_conn_params[idx].role = role;
    }
}

// @brief 连接间隔更新
static void ble_conn_params_update_callback(conn_handle_t conn_handle, uint16_t interval_min, uint16_t interval_max, uint16_t latency, uint16_t timeout)
{
    uint32_t idx = conn_index_get(conn_handle);
    if (idx < ARRAY_COUNT(m_conn_params)) {
        m_conn_params[idx].conn_handle = conn_handle;
        m_conn_params[idx].last_transfer_ms = htd_time_ms_get();
        //m_conn_params[idx].update_ms = m_conn_params[idx].last_transfer_ms;
        m_conn_params[idx].params.interval_max = interval_max;
        m_conn_params[idx].params.interval_min = interval_min;
        m_conn_params[idx].params.latency = latency;
        m_conn_params[idx].params.timeout = timeout;
        if (m_conn_params[idx].role == BLE_GAP_ROLE_PERIPH) {
            // 默认设置为高速
            if (conn_params_to_speed_model(&m_conn_params[idx].params) != BLE_SPEED_FAST) {
                htd_ble_conn_params_set(conn_handle, BLE_SPEED_FAST);
            }
        }
    }
}

// @brief 更新连接 MTU
static void ble_conn_params_mtu_update_callback(conn_handle_t conn_handle, uint16_t mtu)
{
    uint32_t idx = conn_index_get(conn_handle);
    if (idx < ARRAY_COUNT(m_conn_params)) {
        m_conn_params[idx].conn_handle = conn_handle;
        m_conn_params[idx].mtu = mtu;
        print_warning("mtu update: conn_handle=%d, mtu=%d", conn_handle, mtu);
    }
}

// @brief 更新 RSSI
static void ble_conn_params_rssi_update_callback(conn_handle_t conn_handle, int8_t rssi)
{
    uint32_t idx = conn_index_get(conn_handle);
    if (idx < ARRAY_COUNT(m_conn_params)) {
        m_conn_params[idx].conn_handle = conn_handle;
        m_conn_params[idx].rssi = rssi;
        print_warning("rssi update: conn_handle=%d, mtu=%d", conn_handle, rssi);
    }
}

// @brief 断开回调
static void ble_conn_param_disconnect_callback(conn_handle_t conn_handle)
{
    uint8_t i;
    for (i=0; i<ARRAY_COUNT(m_conn_params); ++i) {
        if (m_conn_params[i].conn_handle == conn_handle) {
            m_conn_params[i].conn_handle = CONN_HANDLE_INVALID;
            m_conn_params[i].mtu = 23;
            print_warning("disconnect. role=%d(1:master,2:slave)", m_conn_params[i].role);
            break;
        }
    }
}

// @brief 协议栈事件处理句柄
// @param 输入参数 p_ble_evt 蓝牙协议栈事件类型
// @param p_context 暂时没有用到该参数
static void ble_stack_conn_params_evt_handle(ble_evt_t const * p_ble_evt, void * p_context)
{
    const ble_gap_evt_t* gap = &p_ble_evt->evt.gap_evt;
    uint8_t role = ble_conn_state_role(gap->conn_handle);
    switch (p_ble_evt->header.evt_id) {
        case BLE_GAP_EVT_CONNECTED: {
            ble_gap_conn_params_t const * conn_params = &gap->params.connected.conn_params;
            ble_conn_params_role_set(gap->conn_handle, role);
            ble_conn_params_update_callback(gap->conn_handle, 
                                            conn_params->max_conn_interval, conn_params->min_conn_interval, 
                                            conn_params->slave_latency, conn_params->conn_sup_timeout);
            const uint8_t *addr = gap->params.connected.peer_addr.addr;
            print_warning("Peer device(%x-%x-%x-%x-%x-%x) connected", addr[5], addr[4], addr[3], addr[2], addr[1], addr[0]);
            break;
        }
        case BLE_GAP_EVT_DISCONNECTED: {
            const ble_gap_evt_disconnected_t *ind = &gap->params.disconnected;
            print_warning("disconnected(0x%02x), conn_idx=%d, time_ms=%u", ind->reason, gap->conn_handle, htd_time_ms_get());
            ble_conn_param_disconnect_callback(gap->conn_handle);
            break;
        }
        case BLE_GAP_EVT_CONN_PARAM_UPDATE: {
            ble_gap_conn_params_t const * conn_params = &gap->params.conn_param_update.conn_params;
            print_log("connect interval update: min=%d, max=%d, latency=%d, timeout=%d", 
                conn_params->min_conn_interval, conn_params->max_conn_interval, conn_params->slave_latency, conn_params->conn_sup_timeout);
            ble_conn_params_update_callback(gap->conn_handle, 
                                            conn_params->max_conn_interval, conn_params->min_conn_interval, 
                                            conn_params->slave_latency, conn_params->conn_sup_timeout);
            break;
        }
        case BLE_GAP_EVT_CONN_PARAM_UPDATE_REQUEST: {
            ble_gap_conn_params_t const * conn_params = &gap->params.conn_param_update_request.conn_params;
            uint32_t err_code = sd_ble_gap_conn_param_update(gap->conn_handle, conn_params);
            APP_ERROR_CHECK(err_code);
            ble_conn_params_update_callback(gap->conn_handle, 
                                            conn_params->max_conn_interval, conn_params->min_conn_interval, 
                                            conn_params->slave_latency, conn_params->conn_sup_timeout);
            break;
        }
        case BLE_GAP_EVT_RSSI_CHANGED: {
            ble_gap_evt_rssi_changed_t const* ind = &gap->params.rssi_changed;
            ble_conn_params_rssi_update_callback(gap->conn_handle, ind->rssi);
            break;
        }
        case BLE_GATTS_EVT_EXCHANGE_MTU_REQUEST: {
            ble_gatts_evt_exchange_mtu_request_t const *ind = &p_ble_evt->evt.gatts_evt.params.exchange_mtu_request;
            ble_conn_params_mtu_update_callback(gap->conn_handle, ind->client_rx_mtu);
            break;
        }
        case BLE_GATTC_EVT_EXCHANGE_MTU_RSP: {
            ble_gattc_evt_exchange_mtu_rsp_t const *ind = &p_ble_evt->evt.gattc_evt.params.exchange_mtu_rsp;
            ble_conn_params_mtu_update_callback(gap->conn_handle, ind->server_rx_mtu);
            break;
        }
        default: {
            return;
        }
    }
}
NRF_SDH_BLE_OBSERVER(ble_conn_observer, 3, ble_stack_conn_params_evt_handle, NULL);

// @brief 更新连接参数初始化
int32_t htd_ble_conn_param_init(void)
{
    for (uint32_t i=0; i<ARRAY_COUNT(m_conn_params); ++i) {
        memset(&m_conn_params[i], 0xff, sizeof(ble_conn_params_manage_t));
        m_conn_params[i].conn_handle = CONN_HANDLE_INVALID;
        m_conn_params[i].mtu = 23;
        m_conn_params[i].rssi = 0;
        m_conn_params[i].role = 0;
    }
    return 0;
}

// @brief 蓝牙是否连接
bool htd_ble_is_connected(void)
{
    for (uint32_t i=0; i<ARRAY_COUNT(m_conn_params); ++i) {
        if (m_conn_params[i].conn_handle != CONN_HANDLE_INVALID) {
            return true;
        }
    }
    return false;
}

// @brief 判断是否有手机连接
bool htd_ble_is_connected_phone(void)
{
    for (uint32_t i=0; i<ARRAY_COUNT(m_conn_params); ++i) {
        if (m_conn_params[i].conn_handle != CONN_HANDLE_INVALID && m_conn_params[i].role == BLE_GAP_ROLE_PERIPH) {
            return true;
        }
    }
    return false;
}

// @brief 断开蓝牙连接
// @param waite_all_disconnect 为true时，会等待所有连接都断开才返回，否则只是执行断开命令
void htd_ble_all_disconnected(bool waite_all_disconnect)
{
    uint32_t start_ms;
    for (uint32_t i=0; i<ARRAY_COUNT(m_conn_params); ++i) {
        if (m_conn_params[i].conn_handle != CONN_HANDLE_INVALID) {
            htd_ble_gap_disconnected(m_conn_params[i].conn_handle);
            start_ms = htd_time_ms_get();
            while (waite_all_disconnect) {
                if (m_conn_params[i].conn_handle == CONN_HANDLE_INVALID || htd_time_ms_diff(htd_time_ms_get(), start_ms) > 1000) {
                    break;
                }
            }
            print_warning("watch ble disconnected. conn_handle=%d", m_conn_params[i].conn_handle);
        }
    }
}

// @brief 设置交互时间
void htd_ble_conn_transfer_time_update(conn_handle_t conn_handle)
{
    for (int i=0; i<ARRAY_COUNT(m_conn_params); ++i) {
        if (m_conn_params[i].conn_handle == conn_handle) {
            m_conn_params[i].last_transfer_ms = htd_time_ms_get();
            return;
        }
    }
}

// @brief 获取MTU
uint16_t htd_ble_conn_params_mtu_get(conn_handle_t conn_handle)
{
    for (int i=0; i<ARRAY_COUNT(m_conn_params); ++i) {
        if (m_conn_params[i].conn_handle == conn_handle) {
            if (m_conn_params[i].role == BLE_GAP_ROLE_CENTRAL) {
                if (m_conn_params[i].mtu > 544) {
                    return 512+16; //544;
                }
                return m_conn_params[i].mtu - 3;
            }
            if (m_conn_params[i].mtu > BLE_MAX_MTU) {
                return BLE_MAX_MTU;
            }
            return m_conn_params[i].mtu - 3;
        }
    }
    return 20;
}

// @brief 获取当前连接间隔
uint16_t htd_ble_conn_params_interval_ms_get(conn_handle_t conn_handle)
{
    for (int i=0; i<ARRAY_COUNT(m_conn_params); ++i) {
        if (m_conn_params[i].conn_handle == conn_handle) {
            return m_conn_params[i].params.interval_min;
        }
    }
    return 30;
}

// @brief 获取当前连接参数
bool htd_ble_conn_params_get(conn_handle_t conn_handle, conn_params_t* p_param)
{
    for (int i=0; i<ARRAY_COUNT(m_conn_params); ++i) {
        if (m_conn_params[i].conn_handle == conn_handle) {
            if (p_param) {
                memcpy(p_param, &m_conn_params[i].params, sizeof(conn_params_t));
            }
            return true;
        }
    }
    return false;
}

// @brief 获取连接设备mac地址
int32_t htd_ble_conn_mac_addr_get(conn_handle_t conn_handle, uint8_t* mac_addr)
{
    return 0;
}

// @brief 设置连接参数
static void ble_conn_params_set_handle(void* arg)
{
    ASSERT(arg);
    uint32_t val = (uint32_t)arg;
    conn_handle_t conn_handle = (val>> 16) & CONN_HANDLE_INVALID;
    ble_speed_t speed = (ble_speed_t)(val & 0xff);

    uint32_t i;
    uint32_t now_ms = htd_time_ms_get();
    for (i=0; i<ARRAY_COUNT(m_conn_params); ++i) {
        if (m_conn_params[i].conn_handle != conn_handle) {
            continue;
        }
        if (conn_params_to_speed_model(&m_conn_params[i].params) == speed) {
            return;
        }
        // 5秒内刚设置过，不再设置
        if (htd_time_ms_diff(now_ms, m_conn_params[i].update_ms) > 5000) {
            // 设置连接参数
            const conn_params_t *p_param = conn_params_get(speed);
            print_warning("set connect param(%d). %d, %d, %d, %d", speed, p_param->interval_min, p_param->interval_max, p_param->latency, p_param->timeout);
            if (ble_conn_params_update(conn_handle, p_param->interval_min, p_param->interval_max, p_param->latency, p_param->timeout)) {
                memcpy(&m_conn_params[i].params, p_param, sizeof(conn_params_t));
            }
            m_conn_params[i].update_ms = now_ms;
        }
        // 开启自动调整
        htd_task_load_timer_function(false, 5000, conn_params_supervise_timer_handle, NULL);
        return;
    }
}

// @brief 设置连接参数
void htd_ble_conn_params_set(conn_handle_t conn_handle, ble_speed_t speed)
{
    // 当前速度一致不用配置
    conn_params_t conn_param;
    if (! htd_ble_conn_params_get(conn_handle, &conn_param)) {
        return ;
    } 
    ble_speed_t speed_prev = conn_params_to_speed_model(&conn_param);
    if (speed_prev == speed) {
        return;
    }
    
    uint32_t param = (conn_handle << 16) | ((uint8_t)speed);
    htd_task_load_function(ble_conn_params_set_handle, (void*)param);
    print_warning("htd_ble_conn_params_set: conn_handle=%d, speed=%d->%d", conn_handle, speed_prev, speed);
}


