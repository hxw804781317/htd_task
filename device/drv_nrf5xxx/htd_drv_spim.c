#define DEBUG_LVL       1       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "drv.spim"
#include "htd_device.h"
#include "htd_dev_spim.h"
#include "nrf_drv_spi.h"


#if (defined(BSP_USING_SPIM1) || defined(BSP_USING_SPIM2) || defined(BSP_USING_SPIM0))
//////////////////////////////////////////////////////////////////////
enum {
    #ifdef BSP_USING_SPIM0
        SPIM0_INDEX,
    #endif
    #ifdef BSP_USING_SPIM1
        SPIM1_INDEX,
    #endif
    #ifdef BSP_USING_SPIM2
        SPIM2_INDEX,
    #endif
        SPIM_ENABLE_COUNT,
};

#if defined(BSP_USING_SPIM0) && BSP_USING_SPIM0
    static const nrfx_spim_t m_spi0_instance = NRFX_SPIM_INSTANCE(0);   // NRF_SPIM0
#endif /*defined(BSP_USING_SPIM0) && BSP_USING_SPIM0*/
#if defined(BSP_USING_SPIM1) && BSP_USING_SPIM1
    static const nrfx_spim_t m_spi1_instance = NRFX_SPIM_INSTANCE(1);   // NRF_SPIM1
#endif /*defined(BSP_USING_SPIM1) && BSP_USING_SPIM1*/
#if defined(BSP_USING_SPIM2) && BSP_USING_SPIM2
    static const nrfx_spim_t m_spi2_instance = NRFX_SPIM_INSTANCE(2);   // NRF_SPIM2
#endif /*defined(BSP_USING_SPIM2) && BSP_USING_SPIM2*/

typedef struct spim_object_s spim_object_t;
struct spim_object_s {
    const nrfx_spim_t *p_intance; 
    spim_handle_t* who;
    uint8_t reference;
    uint8_t use_dma:1;
    uint8_t is_xfer_last:1;             // 标记是否最后一帧数据，是中断DMA里面要主动释放CS总线
    uint16_t tx_rx_max_len;
    int32_t (*dma_xfer_handle)(spim_object_t* p_object, uint8_t* p_data, uint32_t data_len);
    htd_mutex_lock_t *lock;
    htd_sem_t* sem;
};
static spim_object_t m_spim_object[SPIM_ENABLE_COUNT];


// @brief 控制CS线
static void spim_cs_enable_set(spim_handle_t* p_handle, bool active)
{
    const spim_user_config_t* p_user_config = p_handle->p_user_config;
    if (p_user_config->pin_cs != PIN_NUM_INVALID) {
        if (active) {
            //print_debug("===>cs enable. cs=%d", p_user_config->cs_active_level ? 1 : 0);
            htd_pin_write(p_user_config->pin_cs, p_user_config->cs_active_level ? 1 : 0);
        } else {
            htd_pin_write(p_user_config->pin_cs, p_user_config->cs_active_level ? 0 : 1);
            //print_debug("===>cs disable. cs=%d", p_user_config->cs_active_level ? 0 : 1);
        }
    }
}

// @brief 判断总线是否忙
static bool spim_bus_is_busy(spim_object_t* p_object)
{
    return p_object->who->data_len ? true : false;
}

// @brief 等待总线空闲
static bool spim_wait_for_bus_idle(spim_object_t* p_object, uint32_t timeout_ms)
{
    uint32_t start_ms = htd_time_ms_get();
    // 等待总线是否已经空闲；有可能是其他的 handle 占用
    for (;;) {
        if (p_object->who == NULL || spim_bus_is_busy(p_object) == false) {
            break;
        }
        htd_sleep_ms(1);
        if (htd_time_ms_diff(htd_time_ms_get(), start_ms) >= timeout_ms) {
            print_error("waite bus idle timeout. timeout_ms=%u, start_ms=%u now_ms=%u", timeout_ms, start_ms, htd_time_ms_get());
            ASSERT(0);
            return false;
        }
    }
    //print_debug("wait finish. %u(ms)", htd_time_ms_diff(htd_time_ms_get(), start_ms));
    return true;
}

// @brief 获取SPI 模式
static uint32_t nrf5x_spim_mode_get(spim_mode_t mode)
{
    if (mode == SPIM_MODE_0) {              // CPOL=0, CPHA=0
        print_debug("mode 0");
        return (uint32_t)NRF_SPIM_MODE_0; 
    } else if (mode == SPIM_MODE_1) {       // CPOL=0, CPHA=1
        return (uint32_t)NRF_SPIM_MODE_1;
    } else if (mode == SPIM_MODE_2) {       // CPOL=1, CPHA=0
        return (uint32_t)NRF_SPIM_MODE_2;
    } else {                                // CPOL=1, CPHA=1
        return (uint32_t)NRF_SPIM_MODE_3;
    }
}

// @brief 获取 SPI 频率
static uint32_t nrf5x_spim_freq_get(uint32_t freq_hz)
{
    if (freq_hz < 250*1000) {
        return (uint32_t)NRF_SPIM_FREQ_125K;
    } else if (freq_hz < 500*1000) {
        return (uint32_t)NRF_SPIM_FREQ_250K;
    } else if (freq_hz < 1000*1000) {
        return (uint32_t)NRF_SPIM_FREQ_500K;
    } else if (freq_hz < 2000*1000) {
        return (uint32_t)NRF_SPIM_FREQ_1M;
    } else if (freq_hz < 4000*1000) {
        return (uint32_t)NRF_SPIM_FREQ_2M;
    } else if (freq_hz < 8000*1000) {
        return (uint32_t)NRF_SPIM_FREQ_4M;
    } else if (freq_hz < 16000*1000) {
        return (uint32_t)NRF_SPIM_FREQ_8M;
    } 

    uint32_t max_freq = (uint32_t)NRF_SPIM_FREQ_8M;
#if defined(SPIM_FREQUENCY_FREQUENCY_M16) || defined(__NRFX_DOXYGEN__)
    if (freq_hz < 32000*1000) {
        return (uint32_t)NRF_SPIM_FREQ_16M;
    } 
    max_freq = (uint32_t)NRF_SPIM_FREQ_16M
#endif
#if defined(SPIM_FREQUENCY_FREQUENCY_M32) || defined(__NRFX_DOXYGEN__)
    if (freq_hz >= 32000*1000) {
        return (uint32_t)NRF_SPIM_FREQ_32M;
    }
    max_freq = (uint32_t)NRF_SPIM_FREQ_32M
#endif
    return max_freq;
}

// @brief 发送数据
static int32_t nrf5x_spim_write(spim_object_t* p_object, uint8_t* p_data, uint32_t data_len)
{
    nrfx_spim_xfer_desc_t spim_desc;
    memset(&spim_desc, 0, sizeof(nrfx_spim_xfer_desc_t));
    spim_desc.p_tx_buffer = p_data;
    spim_desc.tx_length = data_len;
    int32_t ret = nrfx_spim_xfer(p_object->p_intance, &spim_desc, 0);
    APP_ERROR_CHECK(ret);
    return ret;
}

// @brief 接收数据
static int32_t nrf5x_spim_read(spim_object_t* p_object, uint8_t* p_data, uint32_t data_len)
{
    nrfx_spim_xfer_desc_t spim_desc;
    memset(&spim_desc, 0, sizeof(nrfx_spim_xfer_desc_t));
    spim_desc.p_rx_buffer = p_data;
    spim_desc.rx_length = data_len;
    int32_t ret = nrfx_spim_xfer(p_object->p_intance, &spim_desc, 0);
    APP_ERROR_CHECK(ret);
    return ret;
}

// @brief 处理 SPI 事件
static void nrf5x_spim_dma_int_handle(nrfx_spim_evt_t const * p_event, void * p_context)
{
    if (p_event->type != NRF_DRV_SPI_EVENT_DONE) {
        return;
    } 

    // 传输完成！
    spim_object_t* p_object = (spim_object_t*)p_context;
    spim_handle_t* p_handle = p_object->who;
    //print_warning("SPIM Xfer Done. data_pos=%u, data_len=%u", p_handle->data_pos, p_handle->data_len);
    
    if (p_handle->data_pos >= p_handle->data_len) {
        // 释放总线
        if (p_object->is_xfer_last) {
            spim_cs_enable_set(p_handle, false);
            p_object->is_xfer_last = false;
            // 通告应用层
            if (p_handle->p_user_config->xfer_finish) {
                p_handle->p_user_config->xfer_finish(p_handle, p_handle->p_data, p_handle->data_len);
            }
            p_handle->data_len = 0;
        } 
        // 释放结束信号
        htd_sem_give_fisr(p_object->sem);
    } else {
        // 自动收发未完成的数据
        uint32_t len = p_handle->data_len - p_handle->data_pos;
        if (len > p_object->tx_rx_max_len) {
            len = p_object->tx_rx_max_len;
        }
        p_object->dma_xfer_handle(p_object, &p_handle->p_data[p_handle->data_pos], len);
        p_handle->data_pos += len;
    }
}

// @brief 打开
static int32_t drv_spim_open(spim_handle_t *p_handle)
{
    ASSERT(p_handle != NULL);
    
    // 创建锁
    spim_object_t* p_object = (spim_object_t*)p_handle->p_dev->p_object;
    if (p_object->lock == NULL) {
        p_object->lock = htd_mutex_lock_create(p_handle->p_dev->p_name);
        ASSERT(p_object->lock);
    }

    htd_mutex_lock(p_object->lock);
    // 控制CS线
    const spim_user_config_t* p_user_config = p_handle->p_user_config;
    if (p_user_config->pin_cs != PIN_NUM_INVALID) {
        htd_pin_output_pp_set(p_user_config->pin_cs);
        htd_pin_write(p_user_config->pin_cs, p_user_config->cs_active_level ? 0 : 1);
    }
    
    spim_handle_t* p_prev = p_object->who;
    if (p_prev) {
        if (p_prev == p_handle || p_user_config->mode == p_prev->p_user_config->mode) {
            print_error("spi device is opened.");
            htd_mutex_unlock(p_object->lock);
            return -1;
        }
        p_object->reference++;
        ASSERT(p_prev->p_user_config->pin_miso == p_user_config->pin_miso);
        ASSERT(p_prev->p_user_config->pin_mosi == p_user_config->pin_mosi);
        ASSERT(p_prev->p_user_config->pin_sck == p_user_config->pin_sck);
        htd_mutex_unlock(p_object->lock);
        return 0;
    }
    
    nrfx_spim_config_t spi_config = NRFX_SPIM_DEFAULT_CONFIG;
    spi_config.ss_pin = NRF_DRV_SPI_PIN_NOT_USED;
    spi_config.sck_pin = p_user_config->pin_sck;
    spi_config.mosi_pin = p_user_config->pin_mosi;
    spi_config.miso_pin = p_user_config->pin_miso;
    spi_config.irq_priority = NRFX_SPIM_DEFAULT_CONFIG_IRQ_PRIORITY;
    spi_config.bit_order = p_user_config->is_bit_order_msb ? NRF_SPIM_BIT_ORDER_MSB_FIRST : NRF_SPIM_BIT_ORDER_LSB_FIRST;
    spi_config.mode = (nrf_spim_mode_t)nrf5x_spim_mode_get(p_user_config->mode);                // 模式
    spi_config.frequency = (nrf_spim_frequency_t)nrf5x_spim_freq_get(p_user_config->freq_hz);   // 频率
    
    // 这里第三个参入传入回调函数，则为非阻塞模式，否则则为阻塞模式
    nrfx_spim_evt_handler_t spi_evt_handler = NULL;
    if (p_object->use_dma) {
        spi_evt_handler = nrf5x_spim_dma_int_handle;
        p_object->sem = htd_sem_create(p_handle->p_dev->p_name, 0, 1);
        ASSERT(p_object->sem);
    }
    // 初始化
    int32_t err_code = nrfx_spim_init(p_object->p_intance, &spi_config, spi_evt_handler, p_object);
    APP_ERROR_CHECK(err_code);
    p_object->reference++;
    p_object->is_xfer_last = false;
    p_object->who = p_handle;
    htd_mutex_unlock(p_object->lock);
    print_debug("%s open success.", p_handle->p_dev->p_name);
    // 延迟等待生效
    htd_delay_us(100);
    return 0;
}

// @brief 关闭
static int32_t drv_spim_close(spim_handle_t *p_handle)
{
    spim_object_t* p_object = (spim_object_t*)p_handle->p_dev->p_object;
    htd_mutex_lock(p_object->lock);
    if (p_object->reference == 0) {
        htd_mutex_unlock(p_object->lock);
        return (-ERROR_CODE_INVALID_STATE);
    }
    if (p_object->reference == 1) {
        nrfx_spim_uninit(p_object->p_intance);
        p_object->who = NULL;
        p_object->reference = 0;
        p_object->is_xfer_last = false;
        if (p_object->sem) {
            htd_sem_destroy(p_object->sem);
            p_object->sem = NULL;
        }
    } else {
        p_object->reference--;
    }
    htd_mutex_unlock(p_object->lock);
    return 0;
}

// @brief 写数据
static int32_t drv_spim_write(spim_handle_t* p_handle, const uint8_t* p_wbuff, size_t wbuff_len, bool is_waite_finish)
{
    ASSERT(p_wbuff);
    ASSERT(wbuff_len > 0);

    spim_object_t* p_object = (spim_object_t*)p_handle->p_dev->p_object;
    uint32_t max_wlen = p_object->tx_rx_max_len;
    p_handle->p_data = (uint8_t*)p_wbuff;
    p_handle->data_len = wbuff_len;
    p_handle->data_pos = 0;
    p_object->dma_xfer_handle = nrf5x_spim_write;
    if (p_object->sem) {
        // 异步发送
        htd_sem_reset(p_object->sem);
        if (max_wlen > wbuff_len) {
            max_wlen = wbuff_len;
        }
        // 非阻塞发送数据, 剩下的在中断自动发送
        p_handle->data_pos += max_wlen;
        nrf5x_spim_write(p_object, (uint8_t*)p_handle->p_data, max_wlen);
        if (is_waite_finish) {
            // 等待发送完毕
            if (false == htd_sem_take(p_object->sem, 10*1000)) {
                print_error("waite write timeout.");
                return -ERROR_CODE_TIMEOUT;
            }
        }
        print_debug("tx finish: data_pos=%d, data_len=%d", p_handle->data_pos, p_handle->data_len);
        return p_handle->data_pos;
    }
    
    // 同步发送
    while (wbuff_len) {
        if (max_wlen > wbuff_len) {
            max_wlen = wbuff_len;
        }
        // 阻塞发送
        nrf5x_spim_write(p_object, (uint8_t*)&p_handle->p_data[p_handle->data_pos], max_wlen);
        wbuff_len -= max_wlen;
        p_handle->data_pos += max_wlen;
    }
    return p_handle->data_pos;
}

// @brief 读数据, 外部会等到空闲时才调用这个接口
static int32_t drv_spim_read(spim_handle_t* p_handle, uint8_t* p_rbuff, size_t rbuff_len, bool is_waite_finish)
{
    ASSERT(p_rbuff);
    ASSERT(rbuff_len > 0);
    
    spim_object_t* p_object = (spim_object_t*)p_handle->p_dev->p_object;
    uint32_t max_rlen = p_object->tx_rx_max_len;
    memset(p_rbuff, 0xff, rbuff_len);
    p_handle->p_data = p_rbuff;
    p_handle->data_len = rbuff_len;
    p_handle->data_pos = 0;
    p_object->dma_xfer_handle = nrf5x_spim_read;
    if (p_object->sem) {
        // 异步接收
        htd_sem_reset(p_object->sem);
        if (max_rlen > rbuff_len) {
            max_rlen = rbuff_len;
        }
        // 非阻塞接收，剩下的在中断自动接收
        p_handle->data_pos += max_rlen;
        nrf5x_spim_read(p_object, p_handle->p_data, max_rlen);
        if (is_waite_finish) {          
            // 等待接收完成
            if (false == htd_sem_take(p_object->sem, 10*1000)) {
                print_error("waite read timeout.");
                return -ERROR_CODE_TIMEOUT;
            }
        }
        print_debug("rx finish: data_pos=%d, data_len=%d", p_handle->data_pos, p_handle->data_len);
        return p_handle->data_pos;
    }
    
    // 同步接收
    while (rbuff_len) {
        if (max_rlen > rbuff_len) {
            max_rlen = rbuff_len;
        }
        // 阻塞接收
        nrf5x_spim_read(p_object, &p_handle->p_data[p_handle->data_pos], max_rlen);
        rbuff_len -= max_rlen;
        p_handle->data_pos += max_rlen;
    }
    return p_handle->data_pos;
}

// @brief 收发控制, 返回发送的个数
static int32_t drv_spim_xfer(spim_handle_t* p_handle, spim_msg_t* p_msg, uint32_t msg_count)
{
    bool is_waite_finish = true;
    uint32_t count = msg_count;

    spim_object_t* p_object = (spim_object_t*)p_handle->p_dev->p_object;
    htd_mutex_lock(p_object->lock);
    if (p_object->use_dma) {
        spim_wait_for_bus_idle(p_object, 5*1000);
    }
    p_object->who = p_handle;
    
    spim_cs_enable_set(p_handle, true);
    p_object->is_xfer_last = false;
    while (msg_count--) {
        if (msg_count == 0) {
            is_waite_finish = (p_msg->flags & SPIM_MSG_FLAG_BLOCK) ? true : false;
            p_object->is_xfer_last = true;
        }
        if (p_msg->flags & SPIM_MSG_FLAG_TX) {
            drv_spim_write(p_handle, p_msg->buff, p_msg->len, is_waite_finish);
        } else {
            drv_spim_read(p_handle, p_msg->buff, p_msg->len, is_waite_finish);
        }
        p_msg++;
    }
    if (spim_bus_is_busy(p_object) == false) {
        spim_cs_enable_set(p_handle, false);
    } 
    htd_mutex_unlock(p_object->lock);
    return count;
}

// @brief 控制句柄
int32_t drv_spim_ctrl(void* handle, uint32_t cmd, void* p_param, uint32_t param_len)
{
    spim_handle_t* p_handle = (spim_handle_t*)handle;
    if (cmd == HTD_SPIM_CMD_OPEN) {
        return drv_spim_open(p_handle);
    } else if (cmd == HTD_SPIM_CMD_CLOSE) {
        return drv_spim_close(p_handle);
    } else if (cmd == HTD_SPIM_CMD_XFER) {
        return drv_spim_xfer(p_handle, (spim_msg_t*)p_param, param_len);
    } else {
        return (-ERROR_CODE_NOT_FOUND);
    }
}

// @brief 初始化
static int32_t drv_spim_init(void)
{
    for (uint32_t i=0; i<ARRAY_COUNT(m_spim_object); ++i) {
        memset(&m_spim_object[i], 0, sizeof(spim_object_t));

    #ifdef BSP_USING_SPIM0
        if (i == SPIM0_INDEX) {
            m_spim_object[i].p_intance = &m_spi0_instance;
            m_spim_object[i].tx_rx_max_len = ALIGN_DOWN((1 << SPIM0_EASYDMA_MAXCNT_SIZE) - 1, 4);
        #ifdef BSP_SPIM0_USING_DMA
            m_spim_object[i].use_dma = 1;
        #endif  /*BSP_SPIM0_USING_DMA*/
        }
    #endif 
    #ifdef BSP_USING_SPIM1
        if (i == SPIM1_INDEX) {
            m_spim_object[i].p_intance = &m_spi1_instance;
            m_spim_object[i].tx_rx_max_len = ALIGN_DOWN((1 << SPIM1_EASYDMA_MAXCNT_SIZE) - 1, 4);
        #ifdef BSP_SPIM1_USING_DMA
            m_spim_object[i].use_dma = 1;
        #endif  /*BSP_SPIM1_USING_DMA*/
        }
    #endif
    #ifdef BSP_USING_SPIM2
        if (i == SPIM2_INDEX) {
            m_spim_object[i].p_intance = &m_spi2_instance;
            m_spim_object[i].tx_rx_max_len = ALIGN_DOWN((1 << SPIM2_EASYDMA_MAXCNT_SIZE) - 1, 4);
        #ifdef BSP_SPIM2_USING_DMA
            m_spim_object[i].use_dma = 1;
        #endif  /*BSP_SPIM2_USING_DMA*/
        }
    #endif
    }
    return 0;
}
DEVICE_INIT_FUNC_REGISTER(drv_spim_init);

#if defined(BSP_USING_SPIM0)
    HTD_DEV_REGISTER(spim0, HTD_SPIM_DEV_IDENTIFY, drv_spim_ctrl, &m_spim_object[SPIM0_INDEX]);
#endif
#if defined(BSP_USING_SPIM1) 
    HTD_DEV_REGISTER(spim1, HTD_SPIM_DEV_IDENTIFY, drv_spim_ctrl,       &m_spim_object[SPIM1_INDEX]);
#endif
#if defined(BSP_USING_SPIM2)
    HTD_DEV_REGISTER(spim2, HTD_SPIM_DEV_IDENTIFY, drv_spim_ctrl, &m_spim_object[SPIM2_INDEX]);
#endif
#endif /*(defined(BSP_USING_SPIM1) || defined(BSP_USING_SPIM2) || defined(BSP_USING_SPIM0))*/


