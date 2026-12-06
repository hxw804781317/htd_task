// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL       1       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "sfw.spim"
#include "htd_device.h"
#include "htd_dev_spim.h"


#if (defined(BSP_USING_SFW_SPIM0) || defined(BSP_USING_SFW_SPIM1) || defined(BSP_USING_SFW_SPIM2) || defined(BSP_USING_SFW_SPIM3) || defined(BSP_USING_SFW_SPIM4))
//////////////////////////////////////////////////////////////////////
enum {
#ifdef BSP_USING_SFW_SPIM0
    SPIM0_SFW_INDEX,
#endif
#ifdef BSP_USING_SFW_SPIM1
    SPIM1_SFW_INDEX,
#endif
#ifdef BSP_USING_SFW_SPIM2
    SPIM2_SFW_INDEX,
#endif
#ifdef BSP_USING_SFW_SPIM3
    SPIM3_SFW_INDEX,
#endif
#ifdef BSP_USING_SFW_SPIM4
    SPIM4_SFW_INDEX,
#endif
    SPIM_SFW_COUNT,
};

typedef struct spi_master_s sfw_spim_t;
typedef uint8_t (*spim_tx_rx_t)(const sfw_spim_t*, uint8_t);
struct spi_master_s {
    uint8_t reference;
    uint32_t nop_count;
    spim_tx_rx_t handle;
    spim_handle_t* who;
    htd_mutex_lock_t *lock;
};
static sfw_spim_t m_spim_sfw_object[SPIM_SFW_COUNT];


// @brief 延迟
static void sfw_spim_delay(const sfw_spim_t* p_object)
{
    uint32_t n = p_object->nop_count;
    while (n--) {
        __ASM("nop");
    }
    //htd_delay_us(1);
}

// @brief SPI 模式0(Mode 0 CPOL=0, CPHA=0)
static uint8_t spim0_tx_rx_byte(const sfw_spim_t* p_object, uint8_t data)
{
    // 以MSB方式按位接收一个字节数据,上升沿一位数据被存入移位寄存器
    const spim_user_config_t* p_user_config = p_object->who->p_user_config;
    for (uint32_t i=0; i<8; i++) {
        sfw_spim_delay(p_object);
        if (data & 0x80) {
            htd_pin_write(p_user_config->pin_mosi, 1);
        } else {
            htd_pin_write(p_user_config->pin_mosi, 0);
        }
        sfw_spim_delay(p_object);
        
        htd_pin_write(p_user_config->pin_sck, 1);
        sfw_spim_delay(p_object);
        data <<= 1;
        if (htd_pin_read(p_user_config->pin_miso)) {
            data |= 0x01;
        }
        sfw_spim_delay(p_object);
        htd_pin_write(p_user_config->pin_sck, 0);
        sfw_spim_delay(p_object);
    }
    return data;
}

// @brief SPI 模式1(Mode 1 CPOL=0, CPHA=1)
static uint8_t spim1_tx_rx_byte(const sfw_spim_t* p_object, uint8_t data)
{
    // 以MSB方式按位接收一个字节数据,上升沿一位数据被存入移位寄存器
    const spim_user_config_t* p_user_config = p_object->who->p_user_config;
    for (uint32_t i=0; i<8; i++) {
        sfw_spim_delay(p_object);
        htd_pin_write(p_user_config->pin_sck, 1);
        if (data & 0x80) {
            htd_pin_write(p_user_config->pin_mosi, 1);
        } else {
            htd_pin_write(p_user_config->pin_mosi, 0);
        }
        sfw_spim_delay(p_object);
        
        htd_pin_write(p_user_config->pin_sck, 0);
        sfw_spim_delay(p_object);
        data <<= 1;
        if (htd_pin_read(p_user_config->pin_miso)) {
            data |= 0x01;
        }
    }
    return data;
}

// @brief SPI 模式2(Mode 2 CPOL=1, CPHA=0)
static uint8_t spim2_tx_rx_byte(const sfw_spim_t* p_object, uint8_t data)
{
    // 以MSB方式按位接收一个字节数据,上升沿一位数据被存入移位寄存器
    const spim_user_config_t* p_user_config = p_object->who->p_user_config;
    for(uint32_t i=0; i<8; i++) {
        sfw_spim_delay(p_object);
        if (data & 0x80) {
            htd_pin_write(p_user_config->pin_mosi, 1);
        } else {
            htd_pin_write(p_user_config->pin_mosi, 0);
        }
        sfw_spim_delay(p_object);
        
        htd_pin_write(p_user_config->pin_sck, 0);
        sfw_spim_delay(p_object);
        data <<= 1;
        if (htd_pin_read(p_user_config->pin_miso)) {
            data |= 0x01;
        }
        htd_pin_write(p_user_config->pin_sck, 1);
        sfw_spim_delay(p_object);
    }
    return data;
}

// @brief SPI 模式3(Mode 3 CPOL=1, CPHA=1)
static uint8_t spim3_tx_rx_byte(const sfw_spim_t* p_object, uint8_t data)
{
    // 以MSB方式按位接收一个字节数据,上升沿一位数据被存入移位寄存器
    const spim_user_config_t* p_user_config = p_object->who->p_user_config;
    for (uint32_t i=0; i<8; i++) {
        sfw_spim_delay(p_object);
        htd_pin_write(p_user_config->pin_sck, 0);
        sfw_spim_delay(p_object);
        if (data & 0x80) {
            htd_pin_write(p_user_config->pin_mosi, 1);
        } else {
            htd_pin_write(p_user_config->pin_mosi, 0);
        }
        sfw_spim_delay(p_object);
        
        htd_pin_write(p_user_config->pin_sck, 1);
        sfw_spim_delay(p_object);
        data <<= 1;
        if (htd_pin_read(p_user_config->pin_miso)) {
            data |= 0x01;
        }
    }
    return data;
}

// @brief 读写一个字节
uint8_t spim_tx_rx_byte(const sfw_spim_t* p_object, uint8_t data)
{
    const spim_user_config_t* p_user_config = p_object->who->p_user_config;
    for (uint32_t i=0; i<8; i++) {
        sfw_spim_delay(p_object);
        if (0x80 & data) {
            htd_pin_write(p_user_config->pin_mosi, 1);
        } else { 
            htd_pin_write(p_user_config->pin_mosi, 0);
        }
        sfw_spim_delay(p_object);
        htd_pin_write(p_user_config->pin_sck, 1);
        sfw_spim_delay(p_object);
        data <<= 1;
        if (htd_pin_read(p_user_config->pin_miso)) {
            data |= 1; 
        }
        sfw_spim_delay(p_object);
        htd_pin_write(p_user_config->pin_sck, 0);
        sfw_spim_delay(p_object);
    }
    return data;
}


//////////////////////////////////////////////////////////////////
// @brief 控制CS线
static void sfw_spim_cs_enable_set(spim_handle_t* p_handle, bool active)
{
    const spim_user_config_t* p_user_config = p_handle->p_user_config;
    if (p_user_config->pin_cs != PIN_NUM_INVALID) {
        if (active) {
            htd_pin_write(p_user_config->pin_cs, p_user_config->cs_active_level ? 1 : 0);
            print_debug("===>cs enable. pin_level=%d", p_user_config->cs_active_level ? 1 : 0);
        } else {
            htd_pin_write(p_user_config->pin_cs, p_user_config->cs_active_level ? 0 : 1);
            print_debug("===>cs disable. pin_level=%d", p_user_config->cs_active_level ? 0 : 1);
        }
    }
}

// @brief 默认配置
static void sfw_spim_param_init(spim_handle_t* p_handle, sfw_spim_t* p_object)
{
    const spim_user_config_t* p_user_config = p_handle->p_user_config;
    p_object->nop_count = htd_rcc_freq_hz_get() / p_user_config->freq_hz;
    p_object->nop_count /= 3;
    if (p_object->nop_count > 20) {
        p_object->nop_count -= 20;
    } else {
        p_object->nop_count = 0;
    }
    
    if (p_user_config->mode == SPIM_MODE_1) {
        p_object->handle = spim1_tx_rx_byte;
    } else if (p_user_config->mode == SPIM_MODE_2) {
        p_object->handle = spim2_tx_rx_byte;
    } else if (p_user_config->mode == SPIM_MODE_3) {
        p_object->handle = spim3_tx_rx_byte;
    } else {
        p_object->handle = spim0_tx_rx_byte;
    }
    p_object->who = p_handle;
    print_debug("spi config. mode=%d", p_user_config->mode);
}

// @brief 初始化flash 接口
static int32_t htd_sfw_spim_open(spim_handle_t* p_handle)
{
    ASSERT(p_handle);

    sfw_spim_t* p_object = (sfw_spim_t*)p_handle->p_dev->p_object;
    const spim_user_config_t* p_user_config = p_handle->p_user_config;
    ASSERT(p_user_config->is_bit_order_msb > 0);
    ASSERT(p_user_config->data_width == 8);
    ASSERT(p_user_config->is_1line == 0);

    if (p_object->lock == NULL) {
        p_object->lock = htd_mutex_lock_create(p_handle->p_dev->p_name);
        ASSERT(p_object->lock);
    }

    // 控制CS线
    htd_mutex_lock(p_object->lock);
    if (p_user_config->pin_cs != PIN_NUM_INVALID) {
        htd_pin_output_pp_set(p_user_config->pin_cs);
        htd_pin_write(p_user_config->pin_cs, p_user_config->cs_active_level ? 0 : 1);
    }
    
    if (p_object->who != NULL) {
        if (p_object->who == p_handle) {
            print_error("sfw spim(%s) is opened.", p_handle->p_dev->p_name);
            htd_mutex_unlock(p_object->lock);
            return -1;
        }
        p_object->reference++;
        ASSERT(p_object->who->p_user_config->pin_miso == p_user_config->pin_miso);
        ASSERT(p_object->who->p_user_config->pin_mosi == p_user_config->pin_mosi);
        ASSERT(p_object->who->p_user_config->pin_sck == p_user_config->pin_sck);
        htd_mutex_unlock(p_object->lock);
        return 0;
    } 
    
    print_debug("open sfw spi. sck=%d, mosi=%d, miso=%d", p_user_config->pin_sck, p_user_config->pin_mosi, p_user_config->pin_miso);
    // 引脚配置
    htd_pin_output_pp_set(p_user_config->pin_sck);
    htd_pin_output_pp_set(p_user_config->pin_mosi);
    htd_pin_input_set(p_user_config->pin_miso, HTD_PIN_PULLUP);
    htd_pin_write(p_user_config->pin_sck, 0);
    htd_pin_write(p_user_config->pin_mosi, 0);
    p_object->reference++;
    p_object->who = p_handle;
    sfw_spim_param_init(p_handle, p_object);
    htd_mutex_unlock(p_object->lock);
    return 0;
}

// @brief 去初始化
static int32_t htd_sfw_spim_close(spim_handle_t* p_handle)
{
    sfw_spim_t* p_object = (sfw_spim_t*)p_handle->p_dev->p_object;

    htd_mutex_lock(p_object->lock);
    const spim_user_config_t* p_user_config = p_object->who->p_user_config;
    if (p_object->reference == 1) {
        htd_pin_write(p_user_config->pin_sck, 0);
        htd_pin_write(p_user_config->pin_mosi, 0);
        // 拉低MISO引脚
        htd_pin_output_pp_set(p_user_config->pin_miso);
        htd_pin_write(p_user_config->pin_miso, 0);
        // CS 引脚关闭
        sfw_spim_cs_enable_set(p_handle, false);
        p_object->who = NULL;
        p_object->reference = 0;
        print_debug("close spi.");
    } else {
        p_object->reference--;
    }
    htd_mutex_unlock(p_object->lock);
    return 0;
}

// @brief 发送数据，必须为阻塞模式
static int32_t htd_sfw_spim_write(sfw_spim_t* p_object, const uint8_t* p_data, uint32_t data_len)
{
    print_hex("spim write", p_data, data_len);
    const uint8_t* p_start = p_data;
    if (p_data) {
        while (data_len--) {
            p_object->handle(p_object, *p_data++);
        }
    }
    return (int32_t)(p_data - p_start);
}

// @brief 接收数据，必须为阻塞模式
static int32_t htd_sfw_spim_read(sfw_spim_t* p_object, uint8_t* p_data, uint32_t data_size)
{
    const uint8_t* p_start = p_data;
    if (p_data){
        while (data_size--) {
            *p_data++ = p_object->handle(p_object, 0xff);
        }
    }
    //print_hex("spim read", p_start, p_data-p_start);
    return (int32_t)(p_data - p_start);
}

// @brief 取第 index 根数据线的引脚（0=IO0/MOSI, 1=IO1/MISO, 2=IO2, 3=IO3）
static pin_num_t sfw_spim_data_pin(const spim_user_config_t* p_user_config, uint8_t index)
{
    switch (index) {
    case 0:  return p_user_config->pin_mosi;
    case 1:  return p_user_config->pin_miso;
    case 2:  return p_user_config->pin_io2;
    default: return p_user_config->pin_io3;
    }
}

// @brief 设置数据线方向：output=true 输出，false 上拉输入
static void sfw_spim_data_dir_set(const spim_user_config_t* p_user_config, uint8_t lines, bool output)
{
    for (uint8_t i = 0; i < lines; i++) {
        pin_num_t pin = sfw_spim_data_pin(p_user_config, i);
        if (PIN_NUM_INVALID == pin) {
            continue;
        }
        if (output) {
            htd_pin_output_pp_set(pin);
        } else {
            htd_pin_input_set(pin, HTD_PIN_PULLUP);
        }
    }
}

// @brief 多线宽写：每个时钟在 lines 根线上各送 1 bit（先送高位）
static void sfw_spim_lines_write(sfw_spim_t* p_object, const uint8_t* p_data, uint32_t data_len, uint8_t lines)
{
    const spim_user_config_t* p_user_config = p_object->who->p_user_config;
    for (uint32_t n = 0; n < data_len; n++) {
        uint8_t value = p_data[n];
        for (int32_t bit = 7; bit >= 0; bit -= (int32_t)lines) {
            for (uint8_t k = 0; k < lines; k++) {
                pin_num_t pin = sfw_spim_data_pin(p_user_config, k);
                if (PIN_NUM_INVALID != pin) {
                    htd_pin_write(pin, (value >> (bit - (int32_t)k)) & 0x01);
                }
            }
            sfw_spim_delay(p_object);
            htd_pin_write(p_user_config->pin_sck, 1);
            sfw_spim_delay(p_object);
            htd_pin_write(p_user_config->pin_sck, 0);
            sfw_spim_delay(p_object);
        }
    }
}

// @brief 多线宽读：每个时钟从 lines 根线上各取 1 bit（高位在前）
static void sfw_spim_lines_read(sfw_spim_t* p_object, uint8_t* p_data, uint32_t data_len, uint8_t lines)
{
    const spim_user_config_t* p_user_config = p_object->who->p_user_config;
    for (uint32_t n = 0; n < data_len; n++) {
        uint8_t value = 0;
        for (int32_t bit = 7; bit >= 0; bit -= (int32_t)lines) {
            sfw_spim_delay(p_object);
            htd_pin_write(p_user_config->pin_sck, 1);
            sfw_spim_delay(p_object);
            for (uint8_t k = 0; k < lines; k++) {
                pin_num_t pin = sfw_spim_data_pin(p_user_config, k);
                if (PIN_NUM_INVALID != pin && htd_pin_read(pin)) {
                    value |= (uint8_t)(1u << (bit - (int32_t)k));
                }
            }
            htd_pin_write(p_user_config->pin_sck, 0);
            sfw_spim_delay(p_object);
        }
        p_data[n] = value;
    }
}

// @brief 空时钟（dummy）：只翻 SCK，不传数据
static void sfw_spim_lines_dummy(sfw_spim_t* p_object, uint32_t clocks)
{
    const spim_user_config_t* p_user_config = p_object->who->p_user_config;
    while (clocks--) {
        sfw_spim_delay(p_object);
        htd_pin_write(p_user_config->pin_sck, 1);
        sfw_spim_delay(p_object);
        htd_pin_write(p_user_config->pin_sck, 0);
        sfw_spim_delay(p_object);
    }
}

// @brief 多线宽事务：命令(1 线) + 地址(addr_lines) + dummy + 数据(data_lines)
static int32_t htd_sfw_spim_xfer_lines(spim_handle_t* p_handle, const spim_lines_xfer_t* p_xfer)
{
    if (p_xfer->cmd_lines != SPIM_LINE_SINGLE) {
        return -ERROR_CODE_NOT_SUPPORTED;
    }
    if (p_xfer->addr_lines != SPIM_LINE_SINGLE && p_xfer->addr_lines != SPIM_LINE_DUAL && p_xfer->addr_lines != SPIM_LINE_QUAD) {
        return -ERROR_CODE_NOT_SUPPORTED;
    }
    if (p_xfer->data_lines != SPIM_LINE_SINGLE && p_xfer->data_lines != SPIM_LINE_DUAL && p_xfer->data_lines != SPIM_LINE_QUAD) {
        return -ERROR_CODE_NOT_SUPPORTED;
    }

    sfw_spim_t* p_object = (sfw_spim_t*)p_handle->p_dev->p_object;
    const spim_user_config_t* p_user_config = p_handle->p_user_config;
    if (SPIM_LINE_QUAD == p_xfer->data_lines || SPIM_LINE_QUAD == p_xfer->addr_lines) {
        if (PIN_NUM_INVALID == p_user_config->pin_io2 || PIN_NUM_INVALID == p_user_config->pin_io3) {
            print_error("quad mode needs io2/io3 pins.");
            return -ERROR_CODE_NOT_SUPPORTED;
        }
    }

    uint8_t addr[4];
    htd_mutex_lock(p_object->lock);
    if (p_object->who != p_handle) {
        sfw_spim_param_init(p_handle, p_object);
    }
    sfw_spim_cs_enable_set(p_handle, true);

    // 命令阶段固定单线
    sfw_spim_data_dir_set(p_user_config, SPIM_LINE_SINGLE, true);
    p_object->handle(p_object, p_xfer->command);

    // 地址阶段
    if (p_xfer->addr_bytes > 0) {
        for (uint32_t i = 0; i < p_xfer->addr_bytes; i++) {
            addr[i] = (uint8_t)(p_xfer->address >> (8 * (p_xfer->addr_bytes - 1 - i)));
        }
        sfw_spim_data_dir_set(p_user_config, p_xfer->addr_lines, true);
        sfw_spim_lines_write(p_object, addr, p_xfer->addr_bytes, p_xfer->addr_lines);
    }

    // 数据阶段的方向要在 dummy 之前定好：读操作得先把数据线放开，写操作先配成输出
    if (p_xfer->tx && p_xfer->tx_len) {
        sfw_spim_data_dir_set(p_user_config, p_xfer->data_lines, true);
    } else if (p_xfer->rx && p_xfer->rx_len) {
        sfw_spim_data_dir_set(p_user_config, p_xfer->data_lines, false);
    }

    sfw_spim_lines_dummy(p_object, p_xfer->dummy_clocks);

    if (p_xfer->tx && p_xfer->tx_len) {
        sfw_spim_lines_write(p_object, p_xfer->tx, p_xfer->tx_len, p_xfer->data_lines);
    } else if (p_xfer->rx && p_xfer->rx_len) {
        sfw_spim_lines_read(p_object, p_xfer->rx, p_xfer->rx_len, p_xfer->data_lines);
    }

    sfw_spim_cs_enable_set(p_handle, false);
    htd_mutex_unlock(p_object->lock);
    return (int32_t)p_xfer->rx_len;
}

// @brief 收发控制, 返回发送的个数
static int32_t htd_sfw_spim_xfer(spim_handle_t* p_handle, spim_msg_t* p_msg, uint32_t msg_count)
{
    uint32_t count = msg_count;
    sfw_spim_t* p_object = (sfw_spim_t*)p_handle->p_dev->p_object;

    htd_mutex_lock(p_object->lock);
    if (p_object->who != p_handle) {
        sfw_spim_param_init(p_handle, p_object);
    }
    
    sfw_spim_cs_enable_set(p_handle, true);
    while (msg_count--) {
        if (p_msg->flags & SPIM_MSG_FLAG_TX) {
            htd_sfw_spim_write(p_object, p_msg->buff, p_msg->len);
        } else {
            htd_sfw_spim_read(p_object, p_msg->buff, p_msg->len);
        }
        if (p_handle->p_user_config->xfer_finish) {
            p_handle->p_user_config->xfer_finish(p_handle, p_msg->buff, p_msg->len);
        }
        p_msg++;
    }
    sfw_spim_cs_enable_set(p_handle, false);
    htd_mutex_unlock(p_object->lock);
    return count;
}

// @brief 控制句柄
int32_t htd_sfw_spim_ctrl(void* handle, uint32_t cmd, void* p_param, uint32_t param_len)
{
    spim_handle_t* p_handle = (spim_handle_t*)handle;
    if (cmd == HTD_SPIM_CMD_OPEN) {
        return htd_sfw_spim_open(p_handle);
    } else if (cmd == HTD_SPIM_CMD_CLOSE) {
        return htd_sfw_spim_close(p_handle);
    } else if (cmd == HTD_SPIM_CMD_XFER) {
        return htd_sfw_spim_xfer(p_handle, (spim_msg_t*)p_param, param_len);
    } else if (cmd == HTD_SPIM_CMD_XFER_LINES) {
        return htd_sfw_spim_xfer_lines(p_handle, (const spim_lines_xfer_t*)p_param);
    } else {
        return (-ERROR_CODE_NOT_FOUND);
    }
}

// @brief 初始化
int32_t htd_sfw_spim_init(void)
{
    for (uint32_t i=0; i<ARRAY_COUNT(m_spim_sfw_object); ++i) {
        htd_memset(&m_spim_sfw_object[i], 0, sizeof(sfw_spim_t));
    }
    return 0;
}
DEVICE_INIT_FUNC_REGISTER(htd_sfw_spim_init);


#if defined(BSP_USING_SFW_SPIM0)
    HTD_DEV_REGISTER(sfw_spim0, HTD_SPIM_DEV_IDENTIFY, htd_sfw_spim_ctrl, &m_spim_sfw_object[SPIM0_SFW_INDEX]);
#endif
#if defined(BSP_USING_SFW_SPIM1)
    HTD_DEV_REGISTER(sfw_spim1, HTD_SPIM_DEV_IDENTIFY, htd_sfw_spim_ctrl, &m_spim_sfw_object[SPIM1_SFW_INDEX]);
#endif
#if defined(BSP_USING_SFW_SPIM2)
    HTD_DEV_REGISTER(sfw_spim2, HTD_SPIM_DEV_IDENTIFY, htd_sfw_spim_ctrl, &m_spim_sfw_object[SPIM2_SFW_INDEX]);
#endif
#if defined(BSP_USING_SFW_SPIM3)
    HTD_DEV_REGISTER(sfw_spim3, HTD_SPIM_DEV_IDENTIFY, htd_sfw_spim_ctrl, &m_spim_sfw_object[SPIM3_SFW_INDEX]);
#endif
#if defined(BSP_USING_SFW_SPIM4)
    HTD_DEV_REGISTER(sfw_spim4, HTD_SPIM_DEV_IDENTIFY, htd_sfw_spim_ctrl, &m_spim_sfw_object[SPIM4_SFW_INDEX]);
#endif
#endif /*(defined(BSP_USING_SFW_SPIM0) || defined(BSP_USING_SFW_SPIM1) || defined(BSP_USING_SFW_SPIM2) || defined(BSP_USING_SFW_SPIM3) || defined(BSP_USING_SFW_SPIM4))*/


