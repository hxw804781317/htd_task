#define DEBUG_LVL       1       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "drv.uart"
#include "htd_device.h"
#include "nrf_uart.h"
#include "app_uart.h"



#if defined(BSP_USING_UART0) || defined(BSP_USING_UARTE0) 
//////////////////////////////////////////////////////////////////////
enum {
    #ifdef BSP_USING_UART0          // UART0
        UART0_INDEX = 0,
    #endif
    #ifdef BSP_USING_UARTE0          // UARTE0
        UARTE0_INDEX = 0,
    #endif
    #ifdef BSP_USING_LPUART1
        LPUART1_INDEX,
    #endif
    UART_ENABLE_COUNT,
};
// UART0 和 UARTE0 只能二选一
#if defined(BSP_USING_UART0) && defined(BSP_USING_UARTE0)
    #error "Please select one uart device."
#endif



//////////////////////////////////////////////////////////////////////
// 定义设备对象
typedef struct {
    htd_serial_handle_t *who;
    app_uart_event_handler_t event_handler;
    uint8_t *p_buffer;
}uart_object_t;
static uart_object_t m_uart_object[UART_ENABLE_COUNT] = {0};


#ifdef BSP_USING_UART0          // UART0
// @brief 事件回调
static void uart0_event_handle(app_uart_evt_t * p_event)
{
    if (p_event->evt_type == APP_UART_DATA_READY) {
        htd_serial_handle_t * p_handle = m_uart_object[UART0_INDEX].who;
        if (p_handle && p_handle->p_user_config->evt_notify_func) {
            p_handle->p_user_config->evt_notify_func(p_handle, HTD_SERIAL_EVT_RX, NULL, 0, true);
        }
        
    } else if (p_event->evt_type == APP_UART_TX_EMPTY) {
        // 发送完成
        print_warning("uart0 tx finish.");
        
    } else {
        print_warning("uart0 evt: %d", p_event->evt_type);
    }
}
#endif /*BSP_USING_UART0*/
#ifdef BSP_USING_UARTE0
// @brief 事件回调
static void uarte0_event_handle(app_uart_evt_t * p_event)
{
    if (p_event->evt_type == APP_UART_DATA_READY) {
        htd_serial_handle_t * p_handle = m_uart_object[UARTE0_INDEX].who;
        if (p_handle && p_handle->p_user_config->evt_notify_func) {
            p_handle->p_user_config->evt_notify_func(p_handle, HTD_SERIAL_EVT_RX, NULL, 0, true);
        }
    } else if (p_event->evt_type == APP_UART_TX_EMPTY) {
        // 发送完成
        print_warning("uarte0 tx finish.");
        
    } else {
        print_warning("uarte0 evt: %d", p_event->evt_type);
    }
}
#endif /*BSP_USING_UARTE0*/

// @brief 获取 uart 波特率
static uint32_t nrf_uart_baudrate_get(uint32_t baudrate)
{
    uint32_t max_baudrate;
    if (baudrate < 4800) {
        return UART_BAUDRATE_BAUDRATE_Baud2400;
    } else if (baudrate < 9600) {
        return UART_BAUDRATE_BAUDRATE_Baud4800;
    } else if (baudrate < 19200) {
        return UART_BAUDRATE_BAUDRATE_Baud9600;
    } else if (baudrate < 38400) {
        return UART_BAUDRATE_BAUDRATE_Baud19200;
    } else if (baudrate < 57600) {
        return UART_BAUDRATE_BAUDRATE_Baud38400;
    } else if (baudrate < 115200) {
        return UART_BAUDRATE_BAUDRATE_Baud57600;
    } else if (baudrate < 230400) {
        return UART_BAUDRATE_BAUDRATE_Baud115200;
    } else if (baudrate < 460800) {
        return UART_BAUDRATE_BAUDRATE_Baud230400;
    } else if (baudrate < 921600) {
        return UART_BAUDRATE_BAUDRATE_Baud460800;
    } else {
        max_baudrate = UART_BAUDRATE_BAUDRATE_Baud921600;
    } 
#if defined(SOC_NRF5340)
    if (baudrate >= 1000000) {
        max_baudrate = UART_BAUDRATE_BAUDRATE_Baud1M;
    }
#endif /*defined(SOC_NRF5340)*/
    return max_baudrate;
}

// @brief 打开串口
static int32_t uart_open_handle(htd_serial_handle_t* p_handle)
{
    // 只能打开一次
    uart_object_t *p_object = (uart_object_t*)p_handle->p_dev->p_object;
    if (p_object->who != NULL) {
        print_error("%s is opened.", p_handle->p_dev->p_name);
        return -1;
    }

    // 配置串口
    const htd_serial_param_t* p_user_config = p_handle->p_user_config;
    p_object->who = p_handle;
    ASSERT(p_user_config->pin_rx != PIN_NUM_INVALID);
    ASSERT(p_user_config->pin_tx != PIN_NUM_INVALID);
    ASSERT(p_user_config->wfifo_buffer_len && IS_POWER_OF_TWO(p_user_config->wfifo_buffer_len));
    ASSERT(p_user_config->rfifo_buffer_len && IS_POWER_OF_TWO(p_user_config->rfifo_buffer_len));
    
    uint32_t err_code;
    app_uart_comm_params_t comm_params = {
        .rx_pin_no = p_user_config->pin_rx,
        .tx_pin_no = p_user_config->pin_tx,
        .rts_pin_no = NRF_UART_PSEL_DISCONNECTED,
        .cts_pin_no = NRF_UART_PSEL_DISCONNECTED,
        .flow_control = APP_UART_FLOW_CONTROL_DISABLED,
        .use_parity = false,
        .baud_rate = UART_BAUDRATE_BAUDRATE_Baud115200
    };
    comm_params.baud_rate = nrf_uart_baudrate_get(p_user_config->baudrate);

    // 初始化接收队列
    p_object->p_buffer = htd_malloc(p_user_config->rfifo_buffer_len + p_user_config->wfifo_buffer_len);
    ASSERT(p_object->p_buffer);
    app_uart_buffers_t buffers;
    buffers.rx_buf = p_object->p_buffer;
    buffers.rx_buf_size = p_user_config->rfifo_buffer_len;
    buffers.tx_buf = p_object->p_buffer + p_user_config->rfifo_buffer_len;
    buffers.tx_buf_size = p_user_config->wfifo_buffer_len;
    err_code = app_uart_init(&comm_params, &buffers, p_object->event_handler, APP_IRQ_PRIORITY_MID);
    APP_ERROR_CHECK(err_code);
    return err_code;
}

// @brief 关闭串口
static int32_t uart_close_handle(htd_serial_handle_t* p_handle)
{
    uart_object_t *p_object = (uart_object_t*)p_handle->p_dev->p_object;
    if (p_object->who == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }

    app_uart_close();
    if (p_object->p_buffer) {
        htd_free(p_object->p_buffer);
        p_object->p_buffer = NULL;
    }
    p_object->who = NULL;
    print_warning("uart close success.");
    return 0;
}

// @brief 写入数据
static int32_t uart_write_handle(htd_serial_handle_t* p_handle, const uint8_t* p_data, uint32_t data_len)
{
    ASSERT(p_handle);
    uint32_t err_code;
    uint32_t i;
    for (i=0; i<data_len; i++) {
        do {
            err_code = app_uart_put(p_data[i]);
            if ((err_code != NRF_SUCCESS) && (err_code != NRF_ERROR_BUSY)) {
                return err_code;
            }
        } while (err_code == NRF_ERROR_BUSY);
    }
    return i;
}

// @brief 读取数据
static int32_t uart_read_handle(htd_serial_handle_t* p_handle, uint8_t* p_data, uint32_t data_size, uint32_t timeout_ms)
{
    ASSERT(p_handle);
    uint8_t *p_start = p_data;
    uint32_t start_ms = htd_time_ms_get();
    while (data_size--) {
        if (NRF_SUCCESS == app_uart_get(p_data)) {
            p_data++;
        } else {
            if (htd_time_ms_diff(htd_time_ms_get(), start_ms) >= timeout_ms) {
                break;
            }
            htd_sleep_ms(5);
        }
    }
    return p_data - p_start;
}

// @brief 控制接口
static int32_t uart_ctrl_handle(void* handle, uint32_t cmd, void* p_param, uint32_t param_len)
{
    htd_serial_handle_t* p_handle = (htd_serial_handle_t*)handle;
    if (cmd == HTD_SERIAL_CMD_OPEN) {
        return uart_open_handle(p_handle);
    } else if (cmd == HTD_SERIAL_CMD_CLOSE) {
        return uart_close_handle(p_handle);
    } else if (cmd == HTD_SERIAL_CMD_READ) {
        htd_serial_xfer_t* p_xfer = (htd_serial_xfer_t*)p_param;
        return uart_read_handle(p_handle, p_xfer->p_data, p_xfer->data_len, p_xfer->timeout_ms);
    } else if (cmd == HTD_SERIAL_CMD_WRITE) {
        htd_serial_xfer_t* p_xfer = (htd_serial_xfer_t*)p_param;
        return uart_write_handle(p_handle, p_xfer->p_data, p_xfer->data_len);
    }
    return (-ERROR_CODE_NOT_SUPPORTED);
}

// @brief 初始化
static int32_t drv_uart_init(void)
{
    for (uint32_t i=0; i<ARRAY_COUNT(m_uart_object); ++i) {
        memset(&m_uart_object[i], 0, sizeof(uart_object_t));
    #ifdef BSP_USING_UART0
        if (i == UART0_INDEX) {
            m_uart_object[i].event_handler = uart0_event_handle;
        }
    #endif /*BSP_USING_UART0*/
    #ifdef BSP_USING_UARTE0
        if (i == UARTE0_INDEX) {
            m_uart_object[i].event_handler = uarte0_event_handle;
        }
    #endif /*BSP_USING_UARTE0*/
    }
    return 0;
}
DEVICE_INIT_FUNC_REGISTER(drv_uart_init);


#if defined(BSP_USING_UART0)
    HTD_DEV_REGISTER(uart0, HTD_SERIAL_DEV_IDENTIFY, uart_ctrl_handle, &m_uart_object[UART0_INDEX]);
#endif /* BSP_USING_UART0 */
#if defined(BSP_USING_UARTE0)
    HTD_DEV_REGISTER(uarte0, HTD_SERIAL_DEV_IDENTIFY, uart_ctrl_handle, &m_uart_object[UARTE0_INDEX]);
#endif /* BSP_USING_UARTE0 */
#endif /**/

