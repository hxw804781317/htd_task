// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   1       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.i2cm"
#include "htd_drv_common.h"
#include "htd_device.h"
#include "htd_drv_dma.h"
#include "htd_drv_clock.h"
#include "htd_dev_i2cm.h"


#if defined(BSP_USING_I2CM0) || defined(BSP_USING_I2CM1) || defined(BSP_USING_I2CM2) || defined(BSP_USING_I2CM3) 
//////////////////////////////////////////////////////////////////////
#define I2C_FRAME_FIRST                0x01U          // 第一帧(复位i2c总线)
#define I2C_FRAME_NEXT                 0x02U          // 中间帧
#define I2C_FRAME_LAST                 0x04U          // 最后帧(发送stop, 释放总线)
typedef uint8_t i2c_frame_mode_t;

enum {
#if defined(BSP_USING_I2CM0) && defined(I2C0)
    I2CM0_INDEX,
#endif /* BSP_USING_I2CM1 */
#if defined(BSP_USING_I2CM1) && defined(I2C1)
    I2CM1_INDEX,
#endif /* BSP_USING_I2CM1 */
#if defined(BSP_USING_I2CM2) && defined(I2C2)
    I2CM2_INDEX,
#endif /* BSP_USING_I2CM2 */
#if defined(BSP_USING_I2CM3) && defined(I2C3)
    I2CM3_INDEX,
#endif /* BSP_USING_I2CM3 */
    I2CM_ENABLE_COUNT,
};

typedef struct {
    uint32_t instance;
    IRQn_Type evirq_type;
    IRQn_Type erirq_type;
    pin_num_t pin_sck;
    pin_num_t pin_sda;
    int32_t (*pin_af_handle)(pin_num_t pin_scl, pin_num_t pin_sda);
}gd32_i2c_config_t;

typedef struct {
    uint8_t *p_data;
    uint16_t data_len;
    uint16_t data_offset;
    uint16_t slave_addr;
    uint8_t is_rx;
    uint8_t reference;
    i2c_frame_mode_t mode;
    htd_sem_t* sem;             // 异步同步信号
} gd32_i2cm_info_t;

typedef struct {
    const gd32_i2c_config_t* p_config;
    i2cm_handle_t* who;
    gd32_i2cm_info_t* p_info;
    htd_mutex_lock_t *lock;
}i2cm_object_t;
static i2cm_object_t m_i2cm_object[I2CM_ENABLE_COUNT] = {0};


// @brief 配置i2c
static void gd32_i2c_bus_config(i2cm_object_t* p_object, uint32_t freq_hz)
{
    uint32_t instance = p_object->p_config->instance;
    // 使能时钟
    drv_clock_i2c_enable(instance, true);
    // 模式设置
    i2c_smbus_type_config(instance, I2C_SMBUS_HOST);
    // 配置频率
    i2c_clock_config(instance, freq_hz, I2C_DTCY_2);
    // 配置设备地址
    i2c_mode_addr_config(instance, I2C_I2CMODE_ENABLE, I2C_ADDFORMAT_7BITS, 0xA0);
    // 使能 i2c
    i2c_enable(instance);
    // 使能ACK
    i2c_ack_config(instance, I2C_ACK_ENABLE);
}

// @brief 总线复位
void gd32_i2c_bus_reset(i2cm_object_t* p_object, const i2cm_user_config_t* p_user_config)
{
    uint32_t instance = p_object->p_config->instance;
    i2c_deinit(instance);
    // 将引脚配置为推挽拉低
    htd_pin_write(p_user_config->pin_sck, 0);
    htd_pin_write(p_user_config->pin_sda, 0);
    htd_pin_output_pp_set(p_user_config->pin_sck);
    htd_pin_output_pp_set(p_user_config->pin_sda);
    // 等待几个时钟片后拉高
    __NOP(); __NOP(); __NOP(); __NOP(); __NOP();
    htd_pin_write(p_user_config->pin_sck, 1);
    __NOP(); __NOP(); __NOP(); __NOP(); __NOP();
    htd_pin_write(p_user_config->pin_sda, 1);
    // 再将引脚配置为复用开漏
    p_object->p_config->pin_af_handle(p_user_config->pin_sck, p_user_config->pin_sda);
    // 重新配置i2c
    gd32_i2c_bus_config(p_object, p_user_config->freq_hz);
}

// @brief i2c 开始
static void gd32_i2c_start(i2cm_object_t* p_object)
{
    uint32_t start_ms = htd_time_ms_get();
    uint32_t instance = p_object->p_config->instance;
    if (!(p_object->p_info->mode & I2C_FRAME_FIRST)) {
        while (I2C_CTL0(instance) & I2C_CTL0_STOP) {
            if (htd_time_ms_diff(htd_time_ms_get(), start_ms) >= 3000) {
                print_error("waite stop timeout.");
                return;
            }
        }
    }
    while (i2c_flag_get(instance, I2C_FLAG_I2CBSY)) {
        if (htd_time_ms_diff(htd_time_ms_get(), start_ms) >= 3000) {
            // 一般情况下，SCL线连接有问题
            print_error("waite busy timeout.");
            return;
        }
    }

    i2c_interrupt_enable(instance, I2C_INT_BUF);
    if (p_object->p_info->mode & I2C_FRAME_FIRST) {
        i2c_interrupt_enable(instance, I2C_INT_ERR);
        i2c_interrupt_enable(instance, I2C_INT_EV);
        i2c_start_on_bus(instance);
    } else {
        // 等待stop信号结束
        i2c_start_on_bus(instance);
    }
}

// @brief 打开
static int32_t drv_i2cm_open(i2cm_handle_t *p_handle)
{
    // 创建锁
    i2cm_object_t* p_object = (i2cm_object_t*)p_handle->p_dev->p_object;
    if (p_object->lock == NULL) {
        p_object->lock = htd_mutex_lock_create(p_handle->p_dev->p_name);
        ASSERT(p_object->lock);
    }
    
    // 判断是否已经打开
    htd_mutex_lock(p_object->lock);
    i2cm_handle_t* p_prev = p_object->who;
    const i2cm_user_config_t* p_user_config = p_handle->p_user_config;
    if (p_prev) {
        if (p_prev == p_handle) {
            print_error("i2c master is opened.");
            htd_mutex_unlock(p_object->lock);
            return -1;
        }
        p_object->p_info->reference++;
        ASSERT(p_prev->p_user_config->pin_sda == p_user_config->pin_sda);
        ASSERT(p_prev->p_user_config->pin_sck == p_user_config->pin_sck);
        htd_mutex_unlock(p_object->lock);
        return 0;
    }
    
    ASSERT(p_object->p_config);
    ASSERT(p_object->p_info == NULL);
    ASSERT(p_user_config->pin_sck == p_object->p_config->pin_sck);
    ASSERT(p_user_config->pin_sda == p_object->p_config->pin_sda);
    p_object->p_config->pin_af_handle(p_user_config->pin_sck, p_user_config->pin_sda);

    p_object->p_info = (gd32_i2cm_info_t*)htd_malloc(sizeof(gd32_i2cm_info_t));
    ASSERT(p_object->p_info);
    memset(p_object->p_info, 0, sizeof(gd32_i2cm_info_t));
    p_object->p_info->sem = htd_sem_create(p_handle->p_dev->p_name, 0, 1);
    ASSERT(p_object->p_info->sem);
    
    // 配置 i2c
    //i2c_deinit(p_object->p_config->instance);
    //gd32_i2c_bus_config(p_object, p_user_config->freq_hz);
    gd32_i2c_bus_reset(p_object, p_user_config);
    
    // 使能事件中断
    nvic_priority_group_set(NVIC_PRIGROUP_PRE1_SUB3);
    nvic_irq_enable(p_object->p_config->evirq_type, 3, 5);
    // 使能错误中断
    nvic_irq_enable(p_object->p_config->erirq_type, 3, 5);
    p_object->p_info->reference = 1;
    p_object->who = p_handle;
    htd_mutex_unlock(p_object->lock);
    print_debug("i2c init finish.");
    return 0;
}

// @brief 关闭
static int32_t drv_i2cm_close(i2cm_handle_t* p_handle)
{
    int32_t ret = ERROR_CODE_SUCCESS;
    i2cm_object_t* p_object = (i2cm_object_t*)p_handle->p_dev->p_object;
    htd_mutex_lock(p_object->lock);
    if (p_object->p_info == NULL || p_object->p_info->reference == 0) {
        htd_mutex_unlock(p_object->lock);
        return (-ERROR_CODE_INVALID_STATE);
    }
    if (p_object->p_info->reference <= 1) {
        // 关闭中断
        nvic_irq_disable(p_object->p_config->evirq_type);
        nvic_irq_disable(p_object->p_config->erirq_type);
        i2c_deinit(p_object->p_config->instance);
        drv_clock_i2c_enable(p_object->p_config->instance, false);
        p_object->who = NULL;
        p_object->p_info->reference = 0;
        if (p_object->p_info->sem) {
            htd_sem_destroy(p_object->p_info->sem);
            p_object->p_info->sem = NULL;
        }
        if (p_object->p_info) {
            htd_free(p_object->p_info);
            p_object->p_info = NULL;
        }
    } else {
        ret = -ERROR_CODE_COMPLETED;
    }
    htd_mutex_unlock(p_object->lock);
    return ret;
}

// @brief 写数据
static int32_t drv_i2cm_write(i2cm_object_t* p_object, i2cm_msg_t* p_msg, i2c_frame_mode_t mode)
{
    ASSERT(p_msg);
    ASSERT(p_msg->buff);
    ASSERT(p_msg->len > 0 && p_msg->len < 256);

    gd32_i2cm_info_t* p_info = p_object->p_info;
    if (p_info->sem) {
        htd_sem_reset(p_info->sem);
    }
    
    // 发送数据
    p_info->is_rx = false;
    p_info->mode = mode;
    p_info->slave_addr = p_msg->slave_addr << 1;
    p_info->p_data = p_msg->buff;
    p_info->data_len = p_msg->len;
    p_info->data_offset = 0;
    gd32_i2c_start(p_object);
    
    // 等待接收完成
    if (p_info->sem) {
        if (false == htd_sem_take(p_info->sem, 5*1000)) {        // 等待上一个接收完毕
            i2c_stop_on_bus(p_object->p_config->instance);
            print_error("waite write timeout.");
            return -ERROR_CODE_TIMEOUT;
        }
    }
    return p_msg->len;
}

// @brief 读数据
static int32_t drv_i2cm_read(i2cm_object_t* p_object, i2cm_msg_t* p_msg, i2c_frame_mode_t mode)
{
    ASSERT(p_msg);
    ASSERT(p_msg->buff);
    ASSERT(p_msg->len > 0);

    gd32_i2cm_info_t* p_info = p_object->p_info;
    if (p_info->sem) {
        htd_sem_reset(p_info->sem);
    }

    // 接收数据
    memset(p_msg->buff, 0xff, p_msg->len);
    p_info->is_rx = true;
    p_info->mode = mode;
    p_info->slave_addr = (p_msg->slave_addr << 1) | 0x01;
    p_info->p_data = p_msg->buff;
    p_info->data_len = p_msg->len;
    p_info->data_offset = 0;
    gd32_i2c_start(p_object);
    
    // 等待接收完成
    if (p_info->sem) {
        if (false == htd_sem_take(p_info->sem, 10*1000)) {        // 等待上一个接收完毕
            i2c_stop_on_bus(p_object->p_config->instance);
            print_error("waite read timeout.");
            return -ERROR_CODE_TIMEOUT;
        }
    }
    return p_msg->len;
}

// @brief 收发控制, 返回发送的个数; 返回时数据收发已经结束
static int32_t drv_i2cm_xfer(i2cm_handle_t* p_handle, i2cm_msg_t* p_msg, uint32_t msg_count, uint32_t timeout_ms)
{
    bool is_first, is_last;
    i2c_frame_mode_t mode;
    i2cm_msg_t* start = p_msg;

    i2cm_object_t* p_object = (i2cm_object_t*)p_handle->p_dev->p_object;
    htd_mutex_lock(p_object->lock);
    p_object->who = p_handle;
    while (msg_count--) {
        is_last = msg_count == 0;
        is_first = p_msg == start;
        if (is_first && is_last) {
            mode = I2C_FRAME_FIRST|I2C_FRAME_LAST;
        } else if (is_first) {
            mode = I2C_FRAME_FIRST;
        } else if (is_last) {
            mode = I2C_FRAME_LAST; 
        } else {
            mode = I2C_FRAME_NEXT;
        }
        if (p_msg->flags & I2CM_MSG_FLAG_TX) {
            drv_i2cm_write(p_object, p_msg, mode);
        } else {
            drv_i2cm_read(p_object, p_msg, mode);
        }
        p_msg++;
    }
    htd_mutex_unlock(p_object->lock);
    return p_msg-start;
}

// @brief i2c 事件中断
static void gd32_i2c_ev_irq_handler(i2cm_object_t* p_object)
{
    uint32_t instance = p_object->p_config->instance;
    gd32_i2cm_info_t* p_info = p_object->p_info;

    // Start 条件已发送
    if (i2c_interrupt_flag_get(instance, I2C_INT_FLAG_SBSEND)) {        // 开始条件已经发送
        // 发送从设备地址
        i2c_master_addressing(instance, p_info->slave_addr, p_info->is_rx ? I2C_RECEIVER : I2C_TRANSMITTER);
        //i2c_interrupt_flag_clear(instance, I2C_INT_FLAG_SBSEND);
        //print_debug("--11--: slave_addr=0x%02x", p_info->slave_addr);
        return;
    } 
    
    // 从机地址已应答
    if (i2c_interrupt_flag_get(instance, I2C_INT_FLAG_ADDSEND)) {
        //print_debug("--22--: addr send");
        if (p_info->is_rx) {
            // 如果只读取一个字节，先关闭ack
            if (1 == p_info->data_len) {
                i2c_ack_config(instance, I2C_ACK_DISABLE);
            } 
        } 
        i2c_interrupt_flag_clear(instance, I2C_INT_FLAG_ADDSEND);
        return;
    } 
    
    // 发送寄存器空(TBE)
    if (i2c_interrupt_flag_get(instance, I2C_INT_FLAG_TBE)) {
        // 发送数据
        if (p_info->data_offset < p_info->data_len) {
            i2c_data_transmit(instance, p_info->p_data[p_info->data_offset]);
            p_info->data_offset++;
        } else {
            i2c_interrupt_disable(instance, I2C_INT_BUF);
            // FIXME: 实测这里不发送stop信号，会一直触发 BTC 中断，
            //        根据i2c协议标准，如果后续还有操作，不用发送stop信号
            i2c_stop_on_bus(instance);
            // 最后一帧
            if (p_info->mode & I2C_FRAME_LAST) {
                i2c_interrupt_disable(instance, I2C_INT_ERR);
                i2c_interrupt_disable(instance, I2C_INT_EV);
            }
            htd_sem_give_fisr(p_info->sem);
            //print_debug("write finish");
        }
        return;
    } 
    
    // 接收寄存器非空(RBNE)
    if (i2c_interrupt_flag_get(instance, I2C_INT_FLAG_RBNE)) {
        //print_debug("evt irq: rbne");
        // 最后一个字节未接收
        if (p_info->data_len >= 2 && (p_info->data_offset + 2 == p_info->data_len)) {
            i2c_ack_config(instance, I2C_ACK_DISABLE);
        } 
        // 读取数据
        if (p_info->data_offset < p_info->data_len) {
            p_info->p_data[p_info->data_offset++] = i2c_data_receive(instance);
            if (p_info->data_offset >= p_info->data_len) {
                i2c_ack_config(instance, I2C_ACK_ENABLE);
                i2c_interrupt_disable(instance, I2C_INT_BUF);
                
                i2c_stop_on_bus(instance);
                if (p_info->mode & I2C_FRAME_LAST) {
                    i2c_interrupt_disable(instance, I2C_INT_ERR);
                    i2c_interrupt_disable(instance, I2C_INT_EV);
                }
                htd_sem_give_fisr(p_object->p_info->sem);
            }
        }
        return;
    }

    // 字节发送完成(BTC)
    if (i2c_interrupt_flag_get(instance, I2C_INT_FLAG_BTC)) {
        print_debug("--BTC--");
        return;
    } 

    if (i2c_interrupt_flag_get(instance, I2C_INT_FLAG_STPDET)) {
        print_debug("--5--");
        return;
    } 
    if (i2c_interrupt_flag_get(instance, I2C_INT_FLAG_BERR)) {
        print_debug("--6--");
        return;
    } 
    if (i2c_interrupt_flag_get(instance, I2C_INT_FLAG_AERR)) {
        print_debug("--7--");
        return;
    } 
    if (i2c_interrupt_flag_get(instance, I2C_INT_FLAG_OUERR)) {
        print_debug("--8--");
        return;
    } 
    if (i2c_interrupt_flag_get(instance, I2C_INT_FLAG_PECERR)) {
        print_debug("--9--");
        return;
    } 
    if (i2c_interrupt_flag_get(instance, I2C_INT_FLAG_LOSTARB)) {
        print_debug("--10--");
        return;
    } 
    //print_debug("evt irq. 0x%04x", I2C_CTL0(instance) & 0xFFFF);
}

// @brief i2c 错误中断
static void gd32_i2c_er_irq_handler(i2cm_object_t* p_object)
{
    uint32_t instance = p_object->p_config->instance;

    print_error("er irq");
    
    // 应答失败，没有 ACK 回复; 从设备地址不对
    if (i2c_interrupt_flag_get(instance, I2C_INT_FLAG_AERR)) {
        i2c_interrupt_flag_clear(instance, I2C_INT_FLAG_AERR);
        print_error("error: no ack");
    }
    // 仲裁丢失(SDA线接错了)
    if (i2c_interrupt_flag_get(instance, I2C_INT_FLAG_LOSTARB)) {
        i2c_interrupt_flag_clear(instance, I2C_INT_FLAG_LOSTARB);
        print_error("error: arbitration lost");
    }
    // 总线错误
    if (i2c_interrupt_flag_get(instance, I2C_INT_FLAG_BERR)) {
        i2c_interrupt_flag_clear(instance, I2C_INT_FLAG_BERR);
        print_error("error: bus error");
    }
    
    // SM错误
    if (i2c_interrupt_flag_get(instance, I2C_INT_FLAG_SMBALT)) {
        i2c_interrupt_flag_clear(instance, I2C_INT_FLAG_SMBALT);
        print_error("error: SMBus Alert");
    }
    // 总线超时
    if (i2c_interrupt_flag_get(instance, I2C_INT_FLAG_SMBTO)) {
        i2c_interrupt_flag_clear(instance, I2C_INT_FLAG_SMBTO);
        print_error("error: bus timeout");
    }
    // Over-run or under-run
    if (i2c_interrupt_flag_get(instance, I2C_INT_FLAG_OUERR)) {
        i2c_interrupt_flag_clear(instance, I2C_INT_FLAG_OUERR);
        print_error("error: over-run");
    }
    
    
    /* CRC value doesn't match */
    if (i2c_interrupt_flag_get(instance, I2C_INT_FLAG_PECERR)) {
        i2c_interrupt_flag_clear(instance, I2C_INT_FLAG_PECERR);
        print_error("error: crc doesn't match");
    }
    /* disable the error interrupt */
    i2c_interrupt_disable(instance, I2C_INT_ERR);
    i2c_interrupt_disable(instance, I2C_INT_BUF);
    i2c_interrupt_disable(instance, I2C_INT_EV);
}


//////////////////////////////////////////////////////////////////////
#if defined(BSP_USING_I2CM0) && defined(I2C0)
    const static gd32_i2c_config_t m_i2c0_config = {
        .instance = I2C0,
        .evirq_type = I2C0_EV_IRQn,
        .erirq_type = I2C0_ER_IRQn,
        .pin_sck = PIN_NUM_GET(B, 6),       // remap PB8
        .pin_sda = PIN_NUM_GET(B, 7),       // remap PB9
        .pin_af_handle = drv_pin_af_i2c0,
    };
    void I2C0_EV_IRQHandler(void){gd32_i2c_ev_irq_handler(&m_i2cm_object[I2CM0_INDEX]);}
    void I2C0_ER_IRQHandler(void){gd32_i2c_er_irq_handler(&m_i2cm_object[I2CM0_INDEX]);}
    HTD_I2CM_DEV_REGISTER(i2cm0, drv_i2cm_open, drv_i2cm_close, drv_i2cm_xfer, &m_i2cm_object[I2CM0_INDEX]);
#endif /* BSP_USING_I2CM0 */
#if defined(BSP_USING_I2CM1) && defined(I2C1)
    const static gd32_i2c_config_t m_i2c1_config = {
        .instance = I2C1,
        .evirq_type = I2C1_EV_IRQn,  
        .erirq_type = I2C1_ER_IRQn,
        .pin_sck = PIN_NUM_GET(B, 10),      // 没有重映射功能
        .pin_sda = PIN_NUM_GET(B, 11),
        .pin_af_handle = drv_pin_af_i2c1,
    };
    void I2C1_EV_IRQHandler(void){gd32_i2c_ev_irq_handler(&m_i2cm_object[I2CM1_INDEX]);}
    void I2C1_ER_IRQHandler(void){gd32_i2c_er_irq_handler(&m_i2cm_object[I2CM1_INDEX]);}
    HTD_I2CM_DEV_REGISTER(i2cm1, drv_i2cm_open, drv_i2cm_close, drv_i2cm_xfer, &m_i2cm_object[I2CM1_INDEX]);
#endif /* BSP_USING_I2CM1 */
#if defined(BSP_USING_I2CM2) && defined(I2C2)
    const static gd32_i2c_config_t m_i2c2_config = {
        .instance = I2C2,
        .evirq_type = I2C2_EV_IRQn,
        .erirq_type = I2C2_ER_IRQn,
        .pin_sck = PIN_NUM_GET(C, 9),       // remap: PA8; PH7
        .pin_sda = PIN_NUM_GET(A, 8),       // remap: PC9; PH8
        .pin_af_handle = drv_pin_af_i2c2,
    };
    void I2C2_EV_IRQHandler(void){gd32_i2c_ev_irq_handler(&m_i2cm_object[I2CM2_INDEX]);}
    void I2C2_ER_IRQHandler(void){gd32_i2c_er_irq_handler(&m_i2cm_object[I2CM2_INDEX]);}
    HTD_I2CM_DEV_REGISTER(i2cm2, drv_i2cm_open, drv_i2cm_close, drv_i2cm_xfer, &m_i2cm_object[I2CM2_INDEX]);
#endif /* BSP_USING_I2CM2 */
#if defined(BSP_USING_I2CM3) && defined(I2C3)
    const static gd32_i2c_config_t m_i2c3_config = {
        .instance = I2C3,
        .evirq_type = I2C3_EV_IRQn,
        .erirq_type = I2C3_ER_IRQn,
        .pin_sck = PIN_NUM_GET(A, 8),
        .pin_sda = PIN_NUM_GET(B, 4),
        .pin_af_handle = drv_pin_af_i2c3,
    };
    void I2C3_EV_IRQHandler(void){gd32_i2c_ev_irq_handler(&m_i2cm_object[I2CM3_INDEX]);}
    void I2C3_ER_IRQHandler(void){gd32_i2c_er_irq_handler(&m_i2cm_object[I2CM3_INDEX]);}
    HTD_I2CM_DEV_REGISTER(i2cm3, drv_i2cm_open, drv_i2cm_close, drv_i2cm_xfer, &m_i2cm_object[I2CM3_INDEX]);
#endif /* BSP_USING_I2CM3 */

// @brief 初始化
static int32_t drv_i2cm_init(void)
{
    for (uint32_t i=0; i<ARRAY_COUNT(m_i2cm_object); ++i) {
        memset(&m_i2cm_object[i], 0, sizeof(i2cm_object_t));
        
    #if defined(BSP_USING_I2CM0) && defined(I2C0)
        if (i == I2CM0_INDEX) {
            m_i2cm_object[i].p_config = &m_i2c0_config;
        }
    #endif
    #if defined(BSP_USING_I2CM1) && defined(I2C1)
        if (i == I2CM1_INDEX) {
            m_i2cm_object[i].p_config = &m_i2c1_config;
        }
    #endif
    #if defined(BSP_USING_I2CM2) && defined(I2C2)
        if (i == I2CM2_INDEX) {
            m_i2cm_object[i].p_config = &m_i2c2_config;
        }
    #endif
    #if defined(BSP_USING_I2CM3) && defined(I2C3)
        if (i == I2CM3_INDEX) {
            m_i2cm_object[i].p_config = &m_i2c3_config;
        }
    #endif
    }
    return 0;
}
DEVICE_INIT_FUNC_REGISTER(drv_i2cm_init);
#endif /*defined(BSP_USING_I2CM0) || defined(BSP_USING_I2CM1) || defined(BSP_USING_I2CM2) || defined(BSP_USING_I2CM3) */


