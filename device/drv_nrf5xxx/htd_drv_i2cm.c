#define DEBUG_LVL           4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG           "drv.i2cm"
#include "htd_device.h"
#include "htd_dev_i2cm.h"
#include "htd_components.h"
#include "nrf_drv_twi.h"


#if defined(BSP_USING_I2CM0) || defined(BSP_USING_I2CM1)
//////////////////////////////////////////////////////////////////////
enum {
#ifdef BSP_USING_I2CM0
    I2CM0_INDEX,
#endif /* BSP_USING_I2CM0 */
#ifdef BSP_USING_I2CM1
    I2CM1_INDEX,
#endif /* BSP_USING_I2CM1 */
    I2CM_ENABLE_COUNT,
};

#if defined(BSP_USING_I2CM0)
    static const nrf_drv_twi_t m_twi0_master_instance = NRF_DRV_TWI_INSTANCE(0);
#endif /*defined(BSP_USING_I2C1)*/
#if defined(BSP_USING_I2CM1)
    static const nrf_drv_twi_t m_twi1_master_instance = NRF_DRV_TWI_INSTANCE(1);
#endif /*defined(BSP_USING_I2C1)*/

typedef struct i2cm_object_s i2cm_object_t;
struct i2cm_object_s {
    const nrf_drv_twi_t* i2cm_instance;
    i2cm_handle_t* who;
    uint8_t reference;
    uint8_t use_dma;
    
    htd_mutex_lock_t *lock;     // 
    htd_sem_t* sem;         // 异步同步信号
};
static i2cm_object_t m_i2cm_object[I2CM_ENABLE_COUNT];


// @brief 获取 i2c 频率
static nrf_drv_twi_frequency_t nrf_twi_freq_get(uint32_t freq_hz)
{
    if (freq_hz < 250*1000) {
        return NRF_DRV_TWI_FREQ_100K;
    } else if (freq_hz < 400*1000) {
        return NRF_DRV_TWI_FREQ_250K;
    } else {
        return NRF_DRV_TWI_FREQ_400K;
    }
}

// @brief 事件回调
static void nrf5x_i2cm_dma_int_handle(nrf_drv_twi_evt_t const * p_event, void * p_context)
{
    if (p_event->type == NRF_DRV_TWI_EVT_DONE) {
        i2cm_object_t* p_object = (i2cm_object_t*)p_context;
        htd_sem_give_fisr(p_object->sem);
        print_warning("I2CM Xfer Done.");
    } else if (p_event->type == NRF_DRV_TWI_EVT_ADDRESS_NACK) {
        print_warning("i2cm error. address no ack.");
    } else if (p_event->type == NRF_DRV_TWI_EVT_DATA_NACK) {
        print_warning("i2cm error. data no ack.");
    } else {
        ASSERT(0);
    }
}

// @brief 打开
static int32_t drv_i2cm_open(i2cm_handle_t *p_handle)
{
    ASSERT(p_handle != NULL);
    
    // 创建锁
    i2cm_object_t* p_object = (i2cm_object_t*)p_handle->p_dev->p_object;
    if (p_object->lock == NULL) {
        p_object->lock = htd_mutex_lock_create(p_handle->p_dev->p_name);
        ASSERT(p_object->lock);
    }

    htd_mutex_lock(p_object->lock);
    i2cm_handle_t* p_prev = p_object->who;
    const i2cm_user_config_t* p_user_config = p_handle->p_user_config;
    if (p_prev) {
        if (p_prev == p_handle) {
            print_error("i2c master is opened.");
            htd_mutex_unlock(p_object->lock);
            return -1;
        }
        p_object->reference++;
        ASSERT(p_prev->p_user_config->pin_sda == p_user_config->pin_sda);
        ASSERT(p_prev->p_user_config->pin_sck == p_user_config->pin_sck);
        htd_mutex_unlock(p_object->lock);
        return 0;
    }
    ASSERT(p_user_config->pin_sck != PIN_NUM_INVALID);
    ASSERT(p_user_config->pin_sda != PIN_NUM_INVALID);

    // 创建信号量
    if (p_object->sem == NULL) {
        p_object->sem = htd_sem_create(p_handle->p_dev->p_name, 0, 1);
        ASSERT(p_object->sem);
    }

    // 配置 I2C
    nrf_drv_twi_config_t twi_config = NRF_DRV_TWI_DEFAULT_CONFIG;
    twi_config.frequency = nrf_twi_freq_get(p_user_config->freq_hz);
    twi_config.scl = p_user_config->pin_sck;
    twi_config.sda = p_user_config->pin_sda;
    
    // 初始化 i2c
    nrf_drv_twi_evt_handler_t event_handler = NULL;
    if (p_object->use_dma) {
        event_handler = nrf5x_i2cm_dma_int_handle;
    }
    int32_t err_code = nrf_drv_twi_init(p_object->i2cm_instance, &twi_config, event_handler, (void*)p_object);
    APP_ERROR_CHECK(err_code);
    // 使能 i2c
    nrf_drv_twi_enable(p_object->i2cm_instance);
    p_object->reference++;
    p_object->who = p_handle;
    htd_mutex_unlock(p_object->lock);
    print_debug("i2c init finish.");
    return 0;
}

// @brief 关闭
static int32_t drv_i2cm_close(i2cm_handle_t* p_handle)
{
    i2cm_object_t* p_object = (i2cm_object_t*)p_handle->p_dev->p_object;
    htd_mutex_lock(p_object->lock);
    if (p_object->reference == 0) {
        htd_mutex_unlock(p_object->lock);
        return (-ERROR_CODE_INVALID_STATE);
    }
	
    if (p_object->reference <= 1) {
        nrf_drv_twi_disable(p_object->i2cm_instance);
        nrf_drv_twi_uninit(p_object->i2cm_instance);
        p_object->who = NULL;
        p_object->reference = 0;
        if (p_object->sem) {
            htd_sem_destroy(p_object->sem);
            p_object->sem = NULL;
        }
        // 引脚设置为高阻态
        htd_pin_hiz_set(p_handle->p_user_config->pin_sck);
        htd_pin_hiz_set(p_handle->p_user_config->pin_sda);
    } else {
        p_object->reference--;
    }
    htd_mutex_unlock(p_object->lock);
    return 0;
}

// @brief 写数据
static int32_t drv_i2cm_write(i2cm_object_t* p_object, i2cm_msg_t* p_msg, bool is_waite_finish)
{
    ASSERT(p_msg);
    ASSERT(p_msg->buff);
    ASSERT(p_msg->len > 0 && p_msg->len < 256);
    
    if (p_object->sem) {
        htd_sem_reset(p_object->sem);
    }
    
    // 发送
    int32_t err_code = nrf_drv_twi_tx(p_object->i2cm_instance, p_msg->slave_addr, p_msg->buff, p_msg->len, is_waite_finish);
    if (err_code != 0){
        print_error("i2c master write failed. err_code=%d, slave_addr=0x%x", err_code, p_msg->slave_addr);
        return -err_code;
    }

    // 等待接收完成
    if (p_object->sem) {
        if (false == htd_sem_take(p_object->sem, 10*1000)) {        // 等待上一个接收完毕
            print_error("waite read timeout.");
            return -ERROR_CODE_TIMEOUT;
        }
    }
    return p_msg->len;
}

// @brief 读数据
static int32_t drv_i2cm_read(i2cm_object_t* p_object, i2cm_msg_t* p_msg, bool is_waite_finish)
{
    ASSERT(p_msg);
    ASSERT(p_msg->buff);
    ASSERT(p_msg->len > 0 && p_msg->len < 256);

    if (p_object->sem) {
        htd_sem_reset(p_object->sem);
    }
    
    // 接收
    memset(p_msg->buff, 0xff, p_msg->len);
    int32_t err_code = nrf_drv_twi_rx(p_object->i2cm_instance, p_msg->slave_addr, p_msg->buff, p_msg->len);
    if (err_code != 0) {
        print_error("i2c master read failed. err_code=%d, slave_addr=0x%x", err_code, p_msg->slave_addr);
        return -err_code;
    }

    // 等待接收完成
    if (p_object->sem) {
        if (false == htd_sem_take(p_object->sem, 10*1000)) {        // 等待上一个接收完毕
            print_error("waite read timeout.");
            return -ERROR_CODE_TIMEOUT;
        }
    }
    return p_msg->len;
}

// @brief 收发控制, 返回发送的个数; 返回时数据收发已经结束
static int32_t drv_i2cm_xfer(i2cm_handle_t* p_handle, i2cm_msg_t* p_msg, uint32_t msg_count, uint32_t timeout_ms)
{
    bool is_waite_finish = true;
    uint32_t count = msg_count;

    i2cm_object_t* p_object = (i2cm_object_t*)p_handle->p_dev->p_object;
    htd_mutex_lock(p_object->lock);
    p_object->who = p_handle;
    while (msg_count--) {
        if (msg_count == 0) {
            is_waite_finish = false;
        }
        if (p_msg->flags & I2CM_MSG_FLAG_TX) {
            drv_i2cm_write(p_object, p_msg, is_waite_finish);
        } else {
            drv_i2cm_read(p_object, p_msg, is_waite_finish);
        }
        p_msg++;
    }
    htd_mutex_unlock(p_object->lock);
    return count;
}

// @brief 初始化
static int32_t drv_i2cm_init(void)
{
    for (uint32_t i=0; i<ARRAY_COUNT(m_i2cm_object); ++i) {
        memset(&m_i2cm_object[i], 0, sizeof(i2cm_object_t));

    #ifdef BSP_USING_I2CM0
        if (i == I2CM0_INDEX) {
            m_i2cm_object[i].i2cm_instance = &m_twi0_master_instance;
        #ifdef BSP_I2CM1_USING_DMA
            m_i2cm_object[i].use_dma = 1;
        #endif  /*BSP_I2CM1_USING_DMA*/
        }
    #endif /*BSP_USING_I2CM0*/
    #ifdef BSP_USING_I2CM1
        if (i == I2CM1_INDEX) {
            m_i2cm_object[i].i2cm_instance = &m_twi1_master_instance;
        #ifdef BSP_I2CM1_USING_DMA
            m_i2cm_object[i].use_dma = 1;
        #endif  /*BSP_I2CM1_USING_DMA*/
        }
    #endif /*BSP_USING_I2CM1*/
    }
    return 0;
}
DEVICE_INIT_FUNC_REGISTER(drv_i2cm_init);


#ifdef BSP_USING_I2CM0
    HTD_I2CM_DEV_REGISTER(i2cm0, drv_i2cm_open, drv_i2cm_close, drv_i2cm_xfer, &m_i2cm_object[I2CM0_INDEX]);
#endif /* BSP_USING_I2CM0 */
#ifdef BSP_USING_I2CM1
    HTD_I2CM_DEV_REGISTER(i2cm1, drv_i2cm_open, drv_i2cm_close, drv_i2cm_xfer, &m_i2cm_object[I2CM1_INDEX]);
#endif /* BSP_USING_I2CM1 */
#endif /* defined(BSP_USING_I2CM0) || defined(BSP_USING_I2CM1)*/

