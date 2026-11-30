#define DEBUG_LVL       4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "ble.svc_echo"
#include "htd_device.h"
#include "htd_ble_stack.h"
#include "htd_ble_svc_echo.h"


#if 1
///////////////////////////////////////////////////////////////////////
// 定义蓝牙服务结构体
typedef struct {
    uint16_t svc_handle;
    uint16_t conn_handle;

    uint8_t notify_enable:1;
    uint8_t is_verify:1;
    uint8_t verify_count:6;
    uint8_t mtu;

    uint16_t rx_handle;
    uint16_t tx_notify_handle;
    uint16_t cccd_handle;
}ble_svc_echo_t;
static ble_svc_echo_t m_svc_echo;

// @brief 给一个服务添加特征值
static uint32_t ble_svc_char_add(uint16_t svc_handle, ble_gatts_char_handles_t *char_handle, ble_uuid_t uuid, ble_gatt_char_props_t props, uint16_t max_len)
{
    ble_gatts_attr_t cha_attr;
    ble_gatts_char_md_t cha_mode;
    ble_gatts_attr_md_t attr_mode;
    ble_gatts_attr_md_t cccd_mode;

    memset(&cccd_mode, 0, sizeof(cccd_mode));
    BLE_GAP_CONN_SEC_MODE_SET_OPEN(&cccd_mode.read_perm);
    BLE_GAP_CONN_SEC_MODE_SET_OPEN(&cccd_mode.write_perm);
    cccd_mode.vloc = BLE_GATTS_VLOC_STACK;
        
    memset(&cha_mode, 0, sizeof(cha_mode));
    cha_mode.p_sccd_md = NULL;
    cha_mode.p_char_user_desc = NULL;
    cha_mode.p_char_pf = NULL;
    cha_mode.p_user_desc_md = NULL;
    cha_mode.char_props = props;
    if (props.notify)
        cha_mode.p_cccd_md = &cccd_mode;

    memset(&attr_mode, 0, sizeof(attr_mode));
    BLE_GAP_CONN_SEC_MODE_SET_OPEN(&attr_mode.read_perm);
    BLE_GAP_CONN_SEC_MODE_SET_OPEN(&attr_mode.write_perm);
    attr_mode.vloc = BLE_GATTS_VLOC_STACK;
    attr_mode.rd_auth = 0;
    attr_mode.wr_auth = 0;
    attr_mode.vlen = (max_len == BLE_MAX_CHAR_LEN) ? 1 : 0;
    
    memset(&cha_attr, 0, sizeof(cha_attr));
    cha_attr.p_uuid = &uuid;
    cha_attr.p_attr_md = &attr_mode;
    cha_attr.init_len = sizeof(uint8_t);
    cha_attr.init_offs = 0;
    cha_attr.max_len = max_len;
    //cha_attr.p_value = val;
    return htd_ble_gatts_characteristic_add(svc_handle, &cha_mode, &cha_attr, char_handle);
}

// @brief 处理协议栈事件
void ble_svc_echo_on_stack_evt(ble_evt_t const * p_ble_evt, void * p_context)
{
    uint16_t role = ble_conn_state_role(p_ble_evt->evt.gap_evt.conn_handle);
    if (role != BLE_GAP_ROLE_PERIPH) {
        return;
    }

    const ble_gap_evt_t* gap = &p_ble_evt->evt.gap_evt;
    switch (p_ble_evt->header.evt_id) {
        case BLE_GAP_EVT_CONNECTED: {
            m_svc_echo.conn_handle = gap->conn_handle;
            print_warning("ble connected. conn_handle=%d", gap->conn_handle);
            break;
        }
        case BLE_GAP_EVT_DISCONNECTED: {
            if (gap->conn_handle == m_svc_echo.conn_handle) {
                m_svc_echo.conn_handle = BLE_CONN_HANDLE_INVALID;
                print_warning("ble disconnected. conn_handle=%d", gap->conn_handle);
            }
            break;
        }
        case BLE_GATTS_EVT_WRITE: {
            const ble_gatts_evt_write_t *gatts = &p_ble_evt->evt.gatts_evt.params.write;
            if (gatts->handle == m_svc_echo.rx_handle) {
                print_hex("ble recv", gatts->data, gatts->len);
                htd_ble_svc_echo_notify(gatts->data, gatts->len);
                //htd_ble_conn_transfer_time_update(m_svc_echo.conn_handle);
            } else if (gatts->handle == m_svc_echo.cccd_handle) {
                if (gatts->len != 2) {
                    return;
                } 
                if (ble_srv_is_notification_enabled(gatts->data)) {
                    // TODO: 使能 notify
                    m_svc_echo.notify_enable = true;
                    print_log("tx1 notify enable");
                } else {
                    // TODO: 关闭 notify
                    m_svc_echo.notify_enable = false;
                    print_log("tx1 notify disable");
                }
                //htd_ble_conn_transfer_time_update(m_svc_echo.conn_handle);
            }
            break;
        }
        default: {
            return;
        }
    }
}
NRF_SDH_BLE_OBSERVER(svc_echo_observer, 2, ble_svc_echo_on_stack_evt, NULL);

// @brief 获取连接的句柄
uint16_t htd_ble_svc_echo_conn_handle_get(void)
{
    return m_svc_echo.conn_handle;
}

// @brief 判断从设备是否连接
uint8_t htd_ble_svc_echo_is_connecting(void)
{
    return ((m_svc_echo.conn_handle == BLE_CONN_HANDLE_INVALID) ? false : true);
}

// @brief 获取mtu值
uint16_t htd_ble_svc_echo_mtu_get(void)
{
    return m_svc_echo.mtu;
}

// @brief 断开重设备连接
uint32_t htd_ble_svc_echo_disconnect(void)
{
    if (m_svc_echo.conn_handle != BLE_CONN_HANDLE_INVALID) {
        m_svc_echo.notify_enable = false;
        return htd_ble_gap_disconnected(m_svc_echo.conn_handle);
    }
    return NRF_ERROR_INVALID_STATE;
}

// @brief 发送函数
// @param conn_handle 连接句柄，tx 发送句柄
// @param p_buff 发送的数据；buffLen 发送的数据长度
// @return 返回发送结果
uint32_t htd_ble_svc_echo_notify(const uint8_t *p_buff, uint16_t buff_len)
{
    ble_gatts_hvx_params_t hvx_params;
    uint32_t errcode;
    uint16_t send_len = buff_len;
    uint8_t type = BLE_GATT_HVX_NOTIFICATION;  // BLE_GATT_HVX_INDICATION

    ASSERT(p_buff);
    ASSERT(buff_len > 0);
    ASSERT(buff_len < BLE_MAX_DATA_LEN);

    if (m_svc_echo.conn_handle == BLE_CONN_HANDLE_INVALID || m_svc_echo.tx_notify_handle == BLE_CONN_HANDLE_INVALID) {
        return BLE_ERROR_INVALID_CONN_HANDLE;
    }
    if (!m_svc_echo.notify_enable) {
        return NRF_ERROR_INVALID_STATE;
        //type = BLE_GATT_HVX_INVALID;   // BLE_GATT_HVX_INDICATION
    }
    
    do {
        memset(&hvx_params, 0, sizeof(hvx_params));
        hvx_params.handle = m_svc_echo.tx_notify_handle;
        hvx_params.p_data = p_buff;
        hvx_params.p_len  = &send_len;
        hvx_params.type   = type;
        errcode = sd_ble_gatts_hvx(m_svc_echo.conn_handle, &hvx_params);
        //sd_ble_gatts_value_set(uint16_t conn_handle, uint16_t handle, ble_gatts_value_t *p_value)
    } while (errcode == NRF_ERROR_BUSY || buff_len != send_len);
    //htd_ble_conn_transfer_time_update(m_svc_echo.conn_handle);
    return errcode;
}

// @brief gatt 初始化
// @return 成功返回0，失败返回非0
int32_t htd_ble_svc_echo_init(void)
{
    uint32_t err_code;
    memset(&m_svc_echo, 0xFF, sizeof(ble_svc_echo_t));

    ble_uuid_t ble_uuid;
    ble_uuid.type = BLE_UUID_TYPE_BLE;
    const ble_uuid128_t uuid = {{0x9E, 0xCA, 0xDC, 0x24, 0x0E, 0xE5, 0xA9, 0xE0, 0x93, 0xF3, 0xA3, 0xB5, 0xf0, 0xff, 0x40, 0x6E}};
    err_code = htd_ble_uuid_vs_add(&uuid, &ble_uuid.type);
    VERIFY_SUCCESS(err_code);
    ble_uuid.uuid = 0xfff0;
    err_code = htd_ble_gatts_service_add(BLE_GATTS_SRVC_TYPE_PRIMARY, &ble_uuid, &m_svc_echo.svc_handle);
    VERIFY_SUCCESS(err_code);
    print_debug("err_code=%d, ble_uuid.type=%d, svc_handle=%d", err_code, ble_uuid.type, m_svc_echo.svc_handle);
    
    // 添加 RX 通道
    ble_gatts_char_handles_t ch;
    ble_gatt_char_props_t props;
    memset(&props, 0, sizeof(ble_gatt_char_props_t));
    props.write = 1;
    props.write_wo_resp = 1;
    ble_uuid.uuid = 0xfff1;
    err_code = ble_svc_char_add(m_svc_echo.svc_handle, &ch, ble_uuid, props, BLE_MAX_CHAR_LEN);
    VERIFY_SUCCESS(err_code);
    m_svc_echo.rx_handle = ch.value_handle;
    
    // 添加 TX 通道
    memset(&props, 0, sizeof(ble_gatt_char_props_t));
    props.notify = 1;
    //props.read = 1;
    ble_uuid.uuid = 0xfff2;
    err_code = ble_svc_char_add(m_svc_echo.svc_handle, &ch, ble_uuid, props, BLE_MAX_CHAR_LEN);
    VERIFY_SUCCESS(err_code);
    m_svc_echo.tx_notify_handle = ch.value_handle;
    m_svc_echo.cccd_handle = ch.cccd_handle;
    print_debug("err_code=%d, tx_notify_handle=%d, cccd_handle=%d", err_code, m_svc_echo.tx_notify_handle, m_svc_echo.cccd_handle);

    
    return NRF_SUCCESS;
}
#endif


