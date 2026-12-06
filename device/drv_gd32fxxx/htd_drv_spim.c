// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.spim"
#include "htd_drv_dma.h"
#include "htd_drv_clock.h"
#include "htd_drv_common.h"
#include "htd_device.h"


#if (defined(BSP_USING_SPIM0) || defined(BSP_USING_SPIM1) || defined(BSP_USING_SPIM2) || \
     defined(BSP_USING_SPIM3) || defined(BSP_USING_SPIM4) || defined(BSP_USING_SPIM5) || defined(BSP_USING_SPIM6))
//////////////////////////////////////////////////////////////////////
#ifndef SPIM0_TX_DMA_REQUEST
    #define SPIM0_TX_DMA_REQUEST    0
#endif
#ifndef SPIM0_RX_DMA_REQUEST
    #define SPIM0_RX_DMA_REQUEST    0
#endif
#ifndef SPIM1_TX_DMA_REQUEST
    #define SPIM1_TX_DMA_REQUEST    0
#endif
#ifndef SPIM1_RX_DMA_REQUEST
    #define SPIM1_RX_DMA_REQUEST    0
#endif
#ifndef SPIM2_TX_DMA_REQUEST
    #define SPIM2_TX_DMA_REQUEST    0
#endif
#ifndef SPIM2_RX_DMA_REQUEST
    #define SPIM2_RX_DMA_REQUEST    0
#endif
#ifndef SPIM3_TX_DMA_REQUEST
    #define SPIM3_TX_DMA_REQUEST    0
#endif
#ifndef SPIM3_RX_DMA_REQUEST
    #define SPIM3_RX_DMA_REQUEST    0
#endif
#ifndef SPIM4_TX_DMA_REQUEST
    #define SPIM4_TX_DMA_REQUEST    0
#endif
#ifndef SPIM4_RX_DMA_REQUEST
    #define SPIM4_RX_DMA_REQUEST    0
#endif
#ifndef SPIM5_TX_DMA_REQUEST
    #define SPIM5_TX_DMA_REQUEST    0
#endif
#ifndef SPIM5_RX_DMA_REQUEST
    #define SPIM5_RX_DMA_REQUEST    0
#endif
#ifndef SPIM6_TX_DMA_REQUEST
    #define SPIM6_TX_DMA_REQUEST    0
#endif
#ifndef SPIM6_RX_DMA_REQUEST
    #define SPIM6_RX_DMA_REQUEST    0
#endif




//////////////////////////////////////////////////////////////////////
#define SPIM_DMA_MIN_DATA_LEN        32
#define SPIM_DMA_MAX_DATA_LEN        ALIGN_DOWN(65535, sizeof(void*))
enum {
    #if defined(BSP_USING_SPIM0) && defined(SPI0)
        SPIM0_INDEX,
    #endif
    #if defined(BSP_USING_SPIM1) && defined(SPI1)
        SPIM1_INDEX,
    #endif
    #if defined(BSP_USING_SPIM2) && defined(SPI2)
        SPIM2_INDEX,
    #endif
    #if defined(BSP_USING_SPIM3) && defined(SPI3)
        SPIM3_INDEX,
    #endif
    #if defined(BSP_USING_SPIM4) && defined(SPI4)
        SPIM4_INDEX,
    #endif
    #if defined(BSP_USING_SPIM5) && defined(SPI5)
        SPIM5_INDEX,
    #endif
    #if defined(BSP_USING_SPIM6) && defined(SPI6)
        SPIM6_INDEX,
    #endif 
        SPIM_ENABLE_COUNT,
};

typedef struct {
    uint32_t instance;
    pin_num_t pin_sck;
    pin_num_t pin_mosi;
    pin_num_t pin_miso;
    IRQn_Type irq_type;

    uint8_t dma_tx_request;
    uint8_t dma_rx_request; 
    void* dma_tx_handle;
    void* dma_rx_handle;
    
    int32_t (*pin_af_handle)(pin_num_t pin_sck, pin_num_t pin_mosi, pin_num_t pin_miso);
}gd32_spim_config_t;

typedef struct {
    gd32_dma_ch_t dma_ch;
}gd32_spim_dma_info_t;

typedef struct {
    uint8_t reference;
    uint8_t is_xfer_last;
    uint8_t dummy;
    
    htd_sem_t *dma_sem;                         // 异步同步信号
    gd32_spim_dma_info_t* dma_tx_info;
    gd32_spim_dma_info_t* dma_rx_info;
}gd32_spim_info_t;

typedef struct {
    spim_handle_t* who;
    const gd32_spim_config_t* spim_config;
    gd32_spim_info_t* p_info;
    htd_mutex_lock_t *lock;
}spim_object_t;
typedef int32_t (*dma_xfer_handle_t)(spim_object_t* p_object, uint8_t* p_data, uint32_t data_len);
static spim_object_t m_spim_object[SPIM_ENABLE_COUNT];

// @brief 控制 CS 线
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
        if (spim_bus_is_busy(p_object) == false) {
            break;
        }
        htd_sleep_ms(1);
        if (htd_time_ms_diff(htd_time_ms_get(), start_ms) >= timeout_ms) {
            print_error("waite bus idle timeout. timeout_ms=%u", timeout_ms);
            ASSERT(0);
            return false;
        }
    }
    //print_debug("wait finish. %u", htd_time_ms_diff(htd_time_ms_get(), start_ms));
    return true;
}

// @brief 初始化 DMA
static void gd32_spim_dma_init(spim_object_t *p_object)
{
    gd32_spim_dma_info_t* p_dma;
    gd32_spim_info_t* p_info = p_object->p_info;
    bool use_dma_sem = false;
    
    if (p_object->spim_config->dma_tx_handle != NULL) {
        use_dma_sem = true;
        p_dma = (gd32_spim_dma_info_t*)htd_drv_malloc(sizeof(gd32_spim_dma_info_t));
        ASSERT(p_dma);
        memset(p_dma, 0, sizeof(gd32_spim_dma_info_t));
        // 注册DMA
        drv_dma_ch_register(false, &p_dma->dma_ch, p_object->spim_config->dma_tx_handle);
        // 使能时钟
        drv_clock_dma_enable(p_dma->dma_ch.instance, true);
        // 配置 DMA 模式
        htd_serials_dma_init(&p_dma->dma_ch, true, (uint32_t)&SPI_DATA(p_object->spim_config->instance), 0, 0);
        dma_circulation_disable(p_dma->dma_ch.instance, p_dma->dma_ch.ch);
    #ifdef BSP_DMA_USE_REQUEST
        dma_channel_subperipheral_select(p_dma->dma_ch.instance, p_dma->dma_ch.ch, (dma_subperipheral_enum)p_object->spim_config->dma_tx_request);
    #endif
        // 禁用通道
        dma_channel_disable(p_dma->dma_ch.instance, p_dma->dma_ch.ch);
        // 使能中断
        nvic_irq_enable(p_dma->dma_ch.irqn, 3, 0);
        dma_interrupt_enable(p_dma->dma_ch.instance, p_dma->dma_ch.ch, DMA_INT_FTF);
        // 使能SPI dma
        spi_dma_enable(p_object->spim_config->instance, SPI_DMA_TRANSMIT);
        p_info->dma_tx_info = p_dma;
        print_debug("dma tx init finish. instance=0x%08x, ch=%d", p_dma->dma_ch.instance, p_dma->dma_ch.ch);
    }
    
    if (p_object->spim_config->dma_rx_handle != NULL) {
        use_dma_sem = true;
        p_dma = (gd32_spim_dma_info_t*)htd_drv_malloc(sizeof(gd32_spim_dma_info_t));
        ASSERT(p_dma);
        memset(p_dma, 0, sizeof(gd32_spim_dma_info_t));
        // 注册DMA
        drv_dma_ch_register(false, &p_dma->dma_ch, p_object->spim_config->dma_rx_handle);
        // 使能时钟
        drv_clock_dma_enable(p_dma->dma_ch.instance, true);
        // 配置 DMA 模式
        htd_serials_dma_init(&p_dma->dma_ch, false, (uint32_t)&SPI_DATA(p_object->spim_config->instance), 0, 0);
        dma_circulation_disable(p_dma->dma_ch.instance, p_dma->dma_ch.ch);
    #ifdef BSP_DMA_USE_REQUEST
        dma_channel_subperipheral_select(p_dma->dma_ch.instance, p_dma->dma_ch.ch, (dma_subperipheral_enum)p_object->spim_config->dma_rx_request);
    #endif
        // 使能通道
        dma_channel_disable(p_dma->dma_ch.instance, p_dma->dma_ch.ch);
        // 使能中断
        dma_interrupt_enable(p_dma->dma_ch.instance, p_dma->dma_ch.ch, DMA_INT_FTF);
        nvic_irq_enable(p_dma->dma_ch.irqn, 3, 0);
        // 使能SPI dma
        spi_dma_enable(p_object->spim_config->instance, SPI_DMA_RECEIVE);
        p_info->dma_rx_info = p_dma;
        print_debug("dma rx init finish. instance=0x%08x, ch=%d", p_dma->dma_ch.instance, p_dma->dma_ch.ch);
    }
    
    // 创建信号量
    if (use_dma_sem) {
        p_info->dma_sem  = htd_sem_create(p_object->who->p_dev->p_name, 0, 1);
        ASSERT(p_info->dma_sem);
    }
}

// @brief 去初始化dma
static int32_t gd32_spim_dma_uninit(spim_object_t *p_object)
{
    gd32_spim_dma_info_t* p_dma;
    gd32_spim_info_t* p_info = p_object->p_info;
    if (p_object->spim_config->dma_rx_handle != NULL) {
        p_dma = p_info->dma_rx_info;
        nvic_irq_disable(p_dma->dma_ch.irqn);
        // 禁用 SPI DMA_RX
        spi_dma_disable(p_object->spim_config->instance, SPI_DMA_RECEIVE);
        // 去初始化DMA
        dma_deinit(p_dma->dma_ch.instance, p_dma->dma_ch.ch);
        // 禁用 DMA 时钟
        drv_clock_dma_enable(p_dma->dma_ch.instance, false);
        // 注销dma通道
        drv_dma_ch_unregister(p_object->spim_config->dma_rx_handle);
    }
    if (p_object->spim_config->dma_tx_handle != NULL) {
        p_dma = p_info->dma_tx_info;
        nvic_irq_disable(p_dma->dma_ch.irqn);
        // 禁用 SPI DMA_TX
        spi_dma_disable(p_object->spim_config->instance, SPI_DMA_TRANSMIT);
        // 去初始化DMA
        dma_deinit(p_dma->dma_ch.instance, p_dma->dma_ch.ch);
        // 禁用 DMA 时钟
        drv_clock_dma_enable(p_dma->dma_ch.instance, false);
        // 注销dma通道
        drv_dma_ch_unregister(p_object->spim_config->dma_tx_handle);
    }
    if (p_info->dma_tx_info) {
        htd_drv_free(p_info->dma_tx_info);
        p_info->dma_tx_info = NULL;
    }
    if (p_info->dma_rx_info) {
        htd_drv_free(p_info->dma_rx_info);
        p_info->dma_rx_info = NULL;
    }
    if (p_info->dma_sem) {
        htd_sem_destroy(p_info->dma_sem);
        p_info->dma_sem = NULL;
    }
    return 0;
}

// @brief 获取SPI分频系数
static uint32_t gd32_spim_prescaler_get(spim_object_t *p_object, uint32_t freq_hz)
{
    uint32_t spi_freq = 0UL;

#if defined(SOC_SERIES_GD32F4)
    if (p_object->spim_config->instance == SPI0 || p_object->spim_config->instance == SPI3 || 
        p_object->spim_config->instance == SPI4 || p_object->spim_config->instance == SPI5) {
        spi_freq = rcu_clock_freq_get(CK_APB2);
    } 
#elif defined(SOC_SERIES_GD32F1) || defined(SOC_SERIES_GD32F2) || defined(SOC_SERIES_GD32F3)
    if (p_object->spim_config->instance == SPI0) {
        spi_freq = rcu_clock_freq_get(CK_APB2);
    } 
#else
    #error "Please select APB2."
#endif

    if (spi_freq == 0) {
        spi_freq = rcu_clock_freq_get(CK_APB1);
    }
    if (freq_hz >= spi_freq / 2) {
        return SPI_PSC_2;
    } 
    if (freq_hz >= spi_freq / 4) {
        return SPI_PSC_4;
    } 
    if (freq_hz >= spi_freq / 8) {
        return SPI_PSC_8;
    } 
    if (freq_hz >= spi_freq / 16) {
        return SPI_PSC_16;
    } 
    if (freq_hz >= spi_freq / 32) {
        return SPI_PSC_32;
    } 
    if (freq_hz >= spi_freq / 64) {
        return SPI_PSC_64;
    } 
    if (freq_hz >= spi_freq / 128) {
        return SPI_PSC_128;
    } 
    return SPI_PSC_256;
}

// @brief 发送数据(阻塞)
static int32_t gd32_spim_write_block(spim_object_t* p_object, uint8_t* p_data, uint32_t data_len)
{
    uint8_t byte;
    uint8_t* p_start = p_data;
    uint32_t instance = p_object->spim_config->instance;
    while (data_len--) {
        byte = *p_data++;
        while (RESET == spi_i2s_flag_get(instance, SPI_FLAG_TBE));
        spi_i2s_data_transmit(instance, byte);
        while (RESET == spi_i2s_flag_get(instance, SPI_FLAG_RBNE));
        spi_i2s_data_receive(instance);
    }
    return p_data - p_start;
}

// @brief 接收数据(阻塞)
static int32_t gd32_spim_read_block(spim_object_t* p_object, uint8_t* p_data, uint32_t data_len)
{
    uint32_t instance = p_object->spim_config->instance;
    uint8_t* p_start = p_data;
    while (data_len--) {
        spi_i2s_data_transmit(instance, 0xFF);  // 发送无效字节
        while (RESET == spi_i2s_flag_get(instance, SPI_FLAG_RBNE));
        *p_data++ = spi_i2s_data_receive(instance);
    }
    return p_data - p_start;
}

// @brief 清空接收缓冲区
static void gd32_spim_rx_flush(spim_object_t* p_object)
{
    uint8_t dummy;
    while (1) {
        dummy = spi_i2s_data_receive(p_object->spim_config->instance);
        if (RESET == spi_i2s_flag_get(p_object->spim_config->instance, SPI_FLAG_RBNE)) {
            break;
        }
    }
    (void)dummy;
}

// @brief DMA发送数据(非阻塞)
static int32_t gd32_spim_write_dma(spim_object_t* p_object, uint8_t* p_data, uint32_t data_len)
{
    ASSERT((((uintptr_t)p_data) & (sizeof(void*)-1)) == 0);
    ASSERT(data_len <= SPIM_DMA_MAX_DATA_LEN);

    gd32_spim_dma_info_t* p_dma_tx = p_object->p_info->dma_tx_info;
    dma_channel_disable(p_dma_tx->dma_ch.instance, p_dma_tx->dma_ch.ch);
    htd_serials_dma_memory_address_generation_config(&p_dma_tx->dma_ch, true);
    htd_serials_dma_memory_address_config(&p_dma_tx->dma_ch, (uint32_t)p_data, data_len);
    dma_flag_clear(p_dma_tx->dma_ch.instance, p_dma_tx->dma_ch.ch, DMA_INT_FTF);
    dma_interrupt_enable(p_dma_tx->dma_ch.instance, p_dma_tx->dma_ch.ch, DMA_INT_FTF);

#if 0
    // 配置 DMA_RX 接收数据
    gd32_spim_dma_info_t* p_dma_rx = p_object->p_info->dma_rx_info;
    dma_channel_disable(p_dma_rx->dma_ch.instance, p_dma_rx->dma_ch.ch);
    htd_serials_dma_memory_address_generation_config(&p_dma_rx->dma_ch, false);
    htd_serials_dma_memory_address_config(&p_dma_rx->dma_ch, (uint32_t)&p_object->p_info->dummy, data_len);
    dma_interrupt_disable(p_dma_rx->dma_ch.instance, p_dma_rx->dma_ch.ch, DMA_INT_FTF); // RX中断关闭
#endif

    // 同时使能两个dma通道
    dma_channel_enable(p_dma_tx->dma_ch.instance, p_dma_tx->dma_ch.ch);
    //dma_channel_enable(p_dma_rx->dma_ch.instance, p_dma_rx->dma_ch.ch);
    return 0;
}

// @brief DMA接收数据(非阻塞)
static int32_t gd32_spim_read_dma(spim_object_t* p_object, uint8_t* p_data, uint32_t data_len)
{
    ASSERT((((uintptr_t)p_data) & (sizeof(void*)-1)) == 0);
    ASSERT(data_len);

    // 配置 DMA_TX 产生时钟
    gd32_spim_dma_info_t* p_dma_tx = p_object->p_info->dma_tx_info;
    dma_channel_disable(p_dma_tx->dma_ch.instance, p_dma_tx->dma_ch.ch);
    htd_serials_dma_memory_address_generation_config(&p_dma_tx->dma_ch, false);
    p_object->p_info->dummy = 0xff;
    htd_serials_dma_memory_address_config(&p_dma_tx->dma_ch, (uint32_t)&p_object->p_info->dummy, data_len);
    dma_interrupt_disable(p_dma_tx->dma_ch.instance, p_dma_tx->dma_ch.ch, DMA_INT_FTF); // TX中断关闭

    // 配置 DMA_RX 接收数据
    gd32_spim_dma_info_t* p_dma_rx = p_object->p_info->dma_rx_info;
    dma_channel_disable(p_dma_rx->dma_ch.instance, p_dma_rx->dma_ch.ch);
    htd_serials_dma_memory_address_generation_config(&p_dma_rx->dma_ch, true);
    htd_serials_dma_memory_address_config(&p_dma_rx->dma_ch, (uint32_t)p_data, data_len);
    dma_flag_clear(p_dma_rx->dma_ch.instance, p_dma_rx->dma_ch.ch, DMA_INT_FTF);
    dma_interrupt_enable(p_dma_rx->dma_ch.instance, p_dma_rx->dma_ch.ch, DMA_INT_FTF); // RX中断打开

    // 同时使能两个dma通道
    dma_channel_enable(p_dma_tx->dma_ch.instance, p_dma_tx->dma_ch.ch);
    dma_channel_enable(p_dma_rx->dma_ch.instance, p_dma_rx->dma_ch.ch);
    return 0;
}

// @brief dma 收发句柄; xfer_handle(gd32_spim_write_dma, gd32_spim_read_dma)
static void gd32_spim_dma_int_handle(spim_object_t* p_object, dma_xfer_handle_t xfer_handle)
{
    spim_handle_t* p_handle = p_object->who;
    gd32_spim_info_t* p_info = p_object->p_info;
    if (p_handle->data_pos >= p_handle->data_len) {
        // 释放总线
        if (p_info->is_xfer_last) {
            // 等待数据都发送完毕
            while (SET == spi_i2s_flag_get(p_object->spim_config->instance, SPI_FLAG_TRANS));
            spim_cs_enable_set(p_handle, false);
            p_info->is_xfer_last = false;
            // 通告应用层
            if (p_handle->p_user_config->xfer_finish) {
                p_handle->p_user_config->xfer_finish(p_handle, p_handle->p_data, p_handle->data_len);
            }
            p_handle->data_len = 0;
            //print_warning("xfer finish.");
        } 
        // 释放结束信号
        htd_sem_give_fisr(p_info->dma_sem);
    } else {
        // 自动收发未完成的数据
        uint32_t len = p_handle->data_len - p_handle->data_pos;
        if (len > SPIM_DMA_MAX_DATA_LEN) {
            len = SPIM_DMA_MAX_DATA_LEN;
        }
        xfer_handle(p_object, &p_handle->p_data[p_handle->data_pos], len);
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
        ASSERT(p_object->p_info);
        if (p_prev == p_handle) {
            print_error("spi slave device is opened.");
            htd_mutex_unlock(p_object->lock);
            return -1;
        }
        p_object->p_info->reference++;
        ASSERT(p_prev->p_user_config->pin_miso == p_user_config->pin_miso);
        ASSERT(p_prev->p_user_config->pin_mosi == p_user_config->pin_mosi);
        ASSERT(p_prev->p_user_config->pin_sck == p_user_config->pin_sck);
        htd_mutex_unlock(p_object->lock);
        return 0;
    }
    ASSERT(p_user_config->pin_miso == p_object->spim_config->pin_miso);
    ASSERT(p_user_config->pin_mosi == p_object->spim_config->pin_mosi);
    ASSERT(p_user_config->pin_sck == p_object->spim_config->pin_sck);

    // 使能时钟
    drv_clock_spi_enable(p_object->spim_config->instance, true);
    p_object->spim_config->pin_af_handle(p_user_config->pin_sck, p_user_config->pin_mosi, p_user_config->pin_miso);

    // CS 引脚必须由外部控制
    spi_parameter_struct spi_init_struct;
    spi_struct_para_init(&spi_init_struct);
    spi_i2s_deinit(p_object->spim_config->instance);
    spi_init_struct.nss = SPI_NSS_SOFT;
    spi_init_struct.trans_mode = SPI_TRANSMODE_FULLDUPLEX;
    // 主/从
    spi_init_struct.device_mode = SPI_MASTER;
    // 数据宽度
    spi_init_struct.frame_size = p_user_config->data_width == 16 ? SPI_FRAMESIZE_16BIT : SPI_FRAMESIZE_8BIT;
    // 模式
    if (p_user_config->mode == SPIM_MODE_0) {         // CPOL=0, CPHA=0
        spi_init_struct.clock_polarity_phase = SPI_CK_PL_LOW_PH_1EDGE;
    } else if (p_user_config->mode == SPIM_MODE_1) {  // CPOL=0, CPHA=1
        spi_init_struct.clock_polarity_phase = SPI_CK_PL_LOW_PH_2EDGE;
    } else if (p_user_config->mode == SPIM_MODE_2) {  // CPOL=1, CPHA=0
        spi_init_struct.clock_polarity_phase = SPI_CK_PL_HIGH_PH_1EDGE;
    } else {                                          // CPOL=1, CPHA=1
        spi_init_struct.clock_polarity_phase = SPI_CK_PL_HIGH_PH_2EDGE;
    }
    // MSB/LSB
    spi_init_struct.endian  = p_user_config->is_bit_order_msb ? SPI_ENDIAN_MSB : SPI_ENDIAN_LSB;
    // 频率
    spi_init_struct.prescale = gd32_spim_prescaler_get(p_object, p_user_config->freq_hz);
    // 配置CRC功能, 默认关闭
#if 0
    spi_crc_polynomial_set(p_object->spim_config->instance, 7);
    spi_crc_on(p_object->spim_config->instance);
#else
    spi_crc_off(p_object->spim_config->instance);
#endif
    // 初始化
    spi_init(p_object->spim_config->instance, &spi_init_struct);
    // 使能 SPI
    spi_enable(p_object->spim_config->instance);
    print_debug("prescaler=%d", spi_init_struct.prescale);
    
    p_object->p_info = (gd32_spim_info_t*)htd_drv_malloc(sizeof(gd32_spim_info_t));
    ASSERT(p_object->p_info);
    memset(p_object->p_info, 0, sizeof(gd32_spim_info_t));
    
    // 初始化DMA
    p_object->who = p_handle;
    gd32_spim_dma_init(p_object);
    if (p_object->spim_config->dma_rx_handle || p_object->spim_config->dma_tx_handle) {
        nvic_irq_enable(p_object->spim_config->irq_type, 3, 0);
    }
    p_object->p_info->reference = 1;
    p_object->p_info->is_xfer_last = false;
    htd_mutex_unlock(p_object->lock);
    return 0;
}

// @brief 关闭
static int32_t drv_spim_close(spim_handle_t *p_handle)
{
    int32_t ret = ERROR_CODE_SUCCESS;
    spim_object_t* p_object = (spim_object_t*)p_handle->p_dev->p_object;
    htd_mutex_lock(p_object->lock);
    gd32_spim_info_t* p_info = p_object->p_info;
    if (p_info == NULL) {
        htd_mutex_unlock(p_object->lock);
        return (-ERROR_CODE_INVALID_STATE);
    }
    if (p_info->reference <= 1) {
        gd32_spim_dma_uninit(p_object);
        spi_i2s_deinit(p_object->spim_config->instance);
        spi_disable(p_object->spim_config->instance);
        // 禁用时钟
        drv_clock_spi_enable(p_object->spim_config->instance, false);
        p_object->who = NULL;
        p_info->reference = 0;
        p_info->is_xfer_last = false;
        htd_drv_free(p_info);
        p_object->p_info = NULL;
    } else {
        p_info->reference--;
        ret = -ERROR_CODE_COMPLETED;
    }
    htd_mutex_unlock(p_object->lock);
    return ret;
}

// @brief 写数据
static int32_t drv_spim_write(spim_handle_t* p_handle, const uint8_t* p_wbuff, size_t wbuff_len, bool is_waite_finish)
{
    ASSERT(p_wbuff);
    ASSERT(wbuff_len > 0);

    spim_object_t* p_object = (spim_object_t*)p_handle->p_dev->p_object;
    if (p_object->spim_config->dma_tx_handle == NULL || wbuff_len < SPIM_DMA_MIN_DATA_LEN) {
        // 阻塞发送
        gd32_spim_write_block(p_object, (uint8_t*)p_wbuff, wbuff_len);
        return wbuff_len;
    }
    
    // DMA 发送
    uint32_t max_wlen = SPIM_DMA_MAX_DATA_LEN;
    htd_sem_reset(p_object->p_info->dma_sem);
    p_handle->p_data = (uint8_t*)p_wbuff;
    p_handle->data_len = wbuff_len;
    p_handle->data_pos = 0;
    if (max_wlen > wbuff_len) {
        max_wlen = wbuff_len;
    }
    // 发送数据
    p_handle->data_pos += max_wlen;
    gd32_spim_write_dma(p_object, p_handle->p_data, max_wlen);
    if (is_waite_finish) {
        // 等待发送完毕
        if (false == htd_sem_take(p_object->p_info->dma_sem, 10*1000)) {
            gd32_spim_rx_flush(p_object);
            print_error("waite write timeout.");
            return -ERROR_CODE_TIMEOUT;
        }
    }
    gd32_spim_rx_flush(p_object);
    return p_handle->data_pos;
}

// @brief 读数据
static int32_t drv_spim_read(spim_handle_t* p_handle, uint8_t* p_rbuff, size_t rbuff_len, bool is_waite_finish)
{
    ASSERT(p_rbuff);
    ASSERT(rbuff_len > 0);
    
    spim_object_t* p_object = (spim_object_t*)p_handle->p_dev->p_object;
    memset(p_rbuff, 0xff, rbuff_len);
    if (p_object->spim_config->dma_rx_handle == NULL || rbuff_len < SPIM_DMA_MIN_DATA_LEN) {
        // 阻塞接收
        gd32_spim_read_block(p_object, p_rbuff, rbuff_len);
        return rbuff_len;
    }

    // DMA 接收
    uint32_t max_rlen = SPIM_DMA_MAX_DATA_LEN;
    htd_sem_reset(p_object->p_info->dma_sem);
    p_handle->p_data = p_rbuff;
    p_handle->data_len = rbuff_len;
    p_handle->data_pos = 0;
    if (max_rlen > rbuff_len) {
        max_rlen = rbuff_len;
    }
    p_handle->data_pos += max_rlen;
    gd32_spim_read_dma(p_object, p_handle->p_data, max_rlen);
    if (is_waite_finish) {
        // 等待接收完成
        if (false == htd_sem_take(p_object->p_info->dma_sem, 10*1000)) {        // 等待上一个接收完毕
            print_error("waite read timeout.");
            return -ERROR_CODE_TIMEOUT;
        }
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
    if (p_object->spim_config->dma_tx_handle || p_object->spim_config->dma_rx_handle) {
        spim_wait_for_bus_idle(p_object, 5*1000);
    }
    p_object->who = p_handle;
    p_handle->data_len = 0;
    
    spim_cs_enable_set(p_handle, true);
    p_object->p_info->is_xfer_last = false;
    while (msg_count--) {
        if (msg_count == 0) {
            is_waite_finish = (p_msg->flags & SPIM_MSG_FLAG_BLOCK) ? true : false;
            p_object->p_info->is_xfer_last = true;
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

// @brief SPIM 中断
static void gd32_spim_int_handle(spim_object_t* p_object)
{
    uint32_t instance = p_object->spim_config->instance;
    if (SET == spi_i2s_interrupt_flag_get(instance, SPI_I2S_INT_FLAG_RXORERR)) {
        print_error("%s: RX overrun.", p_object->who->p_dev->p_name);
    }
    if (SET == spi_i2s_interrupt_flag_get(instance, SPI_INT_FLAG_CONFERR)) {
        print_error("%s: config error.", p_object->who->p_dev->p_name);
    }
    if (SET == spi_i2s_interrupt_flag_get(instance, SPI_INT_FLAG_CRCERR)) {
        print_error("%s: CRC error.", p_object->who->p_dev->p_name);
    }
    if (SET == spi_i2s_interrupt_flag_get(instance, I2S_INT_FLAG_TXURERR)) {
        print_error("%s: underrun error ", p_object->who->p_dev->p_name);
    }
    print_debug("--int---");
}

// @brief DMA RX 中断
void gd32_spim_rx_dma_int_handle(spim_object_t *p_object)
{
    gd32_spim_dma_info_t* p_dma = p_object->p_info->dma_rx_info;
    if (dma_interrupt_flag_get(p_dma->dma_ch.instance, p_dma->dma_ch.ch, DMA_INT_FLAG_FTF)) {
        print_debug("rx dma int.");
        dma_interrupt_flag_clear(p_dma->dma_ch.instance, p_dma->dma_ch.ch, DMA_INT_FLAG_FTF);
        dma_channel_disable(p_dma->dma_ch.instance, p_dma->dma_ch.ch);
        gd32_spim_dma_int_handle(p_object, gd32_spim_read_dma);
    }
}

// @brief DMA TX 中断
void gd32_spim_tx_dma_int_handle(spim_object_t *p_object)
{
    gd32_spim_dma_info_t* p_dma = p_object->p_info->dma_tx_info;
    if (dma_interrupt_flag_get(p_dma->dma_ch.instance, p_dma->dma_ch.ch, DMA_INT_FLAG_FTF)) {
        dma_interrupt_flag_clear(p_dma->dma_ch.instance, p_dma->dma_ch.ch, DMA_INT_FLAG_FTF);
        dma_channel_disable(p_dma->dma_ch.instance, p_dma->dma_ch.ch);
        gd32_spim_dma_int_handle(p_object, gd32_spim_write_dma);
        //print_debug("tx dma int.");
    }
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



//////////////////////////////////////////////////////////////////////
#if defined(BSP_USING_SPIM0) && defined(SPI0)
    void SPI0_IRQHandler(void){gd32_spim_int_handle(&m_spim_object[SPIM0_INDEX]);}
    #if defined(BSP_SPIM0_RX_USING_DMA)
        void SPIM0_RX_DMA_IRQHandler(void){gd32_spim_rx_dma_int_handle(&m_spim_object[SPIM0_INDEX]);}
    #endif
    #if defined(BSP_SPIM0_TX_USING_DMA)
        void SPIM0_TX_DMA_IRQHandler(void){gd32_spim_tx_dma_int_handle(&m_spim_object[SPIM0_INDEX]);}
    #endif 
    const static gd32_spim_config_t m_spim0_config = {
        .instance = SPI0,
        .pin_sck = PIN_NUM_GET(A, 5),           // remap: PB3
        .pin_miso = PIN_NUM_GET(A, 6),          // remap: PB4
        .pin_mosi = PIN_NUM_GET(A, 7),          // remap: PB5
        .irq_type = SPI0_IRQn,
    #if defined(BSP_SPIM0_TX_USING_DMA) && defined(SPIM0_TX_DMA_INSTANCE)
        .dma_tx_request = SPIM0_TX_DMA_REQUEST,
        .dma_tx_handle = (void*)SPIM0_TX_DMA_INSTANCE,
    #else
        .dma_tx_handle = NULL,
    #endif 
    #if defined(BSP_SPIM0_RX_USING_DMA) && defined(SPIM0_RX_DMA_INSTANCE)
        .dma_rx_request = SPIM0_RX_DMA_REQUEST,
        .dma_rx_handle = (void*)SPIM0_RX_DMA_INSTANCE,
    #else
        .dma_rx_handle = NULL,
    #endif
        .pin_af_handle = drv_pin_af_spi0,
    };
    HTD_DEV_REGISTER(spim0, HTD_SPIM_DEV_IDENTIFY, drv_spim_ctrl, &m_spim_object[SPIM0_INDEX]);
#endif
#if defined(BSP_USING_SPIM1) && defined(SPI1)
    void SPI1_IRQHandler(void){gd32_spim_int_handle(&m_spim_object[SPIM1_INDEX]);}
    #if defined(BSP_SPIM1_RX_USING_DMA)
        void SPIM1_RX_DMA_IRQHandler(void){gd32_spim_rx_dma_int_handle(&m_spim_object[SPIM1_INDEX]);}
    #endif
    #if defined(BSP_SPIM1_TX_USING_DMA)
        void SPIM1_TX_DMA_IRQHandler(void){gd32_spim_tx_dma_int_handle(&m_spim_object[SPIM1_INDEX]);}
    #endif 
    const static gd32_spim_config_t m_spim1_config = {
        .instance = SPI1,
        .pin_sck = PIN_NUM_GET(B, 13),
        .pin_miso = PIN_NUM_GET(B, 14),
        .pin_mosi = PIN_NUM_GET(B, 15), 
        .irq_type = SPI1_IRQn,
    #if defined(BSP_SPIM1_TX_USING_DMA) && defined(SPIM1_TX_DMA_INSTANCE)
        .dma_tx_request = SPIM1_TX_DMA_REQUEST,
        .dma_tx_handle = (void*)SPIM1_TX_DMA_INSTANCE,
    #else
        .dma_tx_handle = NULL,
    #endif 
    #if defined(BSP_SPIM1_RX_USING_DMA) && defined(SPIM1_RX_DMA_INSTANCE)
        .dma_rx_request = SPIM1_RX_DMA_REQUEST,
        .dma_rx_handle = (void*)SPIM1_RX_DMA_INSTANCE,
    #else
        .dma_rx_handle = NULL,
    #endif /*defined(BSP_SPIM1_RX_USING_DMA)*/
        .pin_af_handle = drv_pin_af_spi1,
    };
    HTD_DEV_REGISTER(spim1, HTD_SPIM_DEV_IDENTIFY, drv_spim_ctrl, &m_spim_object[SPIM1_INDEX]);
#endif
#if defined(BSP_USING_SPIM2) && defined(SPI2)
    void SPI2_IRQHandler(void){gd32_spim_int_handle(&m_spim_object[SPIM2_INDEX]);}
    #if defined(BSP_SPIM2_RX_USING_DMA)
        void SPIM2_RX_DMA_IRQHandler(void){gd32_spim_rx_dma_int_handle(&m_spim_object[SPIM2_INDEX]);}
    #endif
    #if defined(BSP_SPIM2_TX_USING_DMA)
        void SPIM2_TX_DMA_IRQHandler(void){gd32_spim_tx_dma_int_handle(&m_spim_object[SPIM2_INDEX]);}
    #endif 
    const static gd32_spim_config_t m_spim2_config = {
        .instance = SPI2,
        .pin_sck = PIN_NUM_GET(C, 11),          //remap: PB3
        .pin_miso = PIN_NUM_GET(C, 12),         //remap: PB4
        .pin_mosi = PIN_NUM_GET(C, 13),         //remap: PB5
        .irq_type = SPI2_IRQn,
    #if defined(BSP_SPIM2_TX_USING_DMA) && defined(SPIM2_TX_DMA_INSTANCE)
        .dma_tx_request = SPIM2_TX_DMA_REQUEST,
        .dma_tx_handle = (void*)SPIM2_TX_DMA_INSTANCE,
    #else
        .dma_tx_handle = NULL,
    #endif 
    #if defined(BSP_SPIM2_RX_USING_DMA) && defined(SPIM2_RX_DMA_INSTANCE)
        .dma_rx_request = SPIM2_RX_DMA_REQUEST,
        .dma_rx_handle = (void*)SPIM2_RX_DMA_INSTANCE,
    #else
        .dma_rx_handle = NULL,
    #endif /*defined(BSP_SPIM2_RX_USING_DMA)*/
        .pin_af_handle = drv_pin_af_spi2,
    };
    HTD_DEV_REGISTER(spim2, HTD_SPIM_DEV_IDENTIFY, drv_spim_ctrl, &m_spim_object[SPIM2_INDEX]);
#endif

#if defined(BSP_USING_SPIM3) && defined(SPI3)
    void SPI3_IRQHandler(void){gd32_spim_int_handle(&m_spim_object[SPIM3_INDEX]);}
    #if defined(BSP_SPIM3_RX_USING_DMA)
        void SPIM3_RX_DMA_IRQHandler(void){gd32_spim_rx_dma_int_handle(&m_spim_object[SPIM3_INDEX]);}
    #endif
    #if defined(BSP_SPIM3_TX_USING_DMA)
        void SPIM3_TX_DMA_IRQHandler(void){gd32_spim_tx_dma_int_handle(&m_spim_object[SPIM3_INDEX]);}
    #endif 
    const static gd32_spim_config_t m_spim3_config = {
        .instance = SPI3,
        .pin_sck = PIN_NUM_GET(A, 1),
        .pin_miso = PIN_NUM_GET(E, 12),
        .pin_mosi = PIN_NUM_GET(E, 13), 
        .irq_type = SPI3_IRQn,
    #if defined(BSP_SPIM3_TX_USING_DMA) && defined(SPIM3_TX_DMA_INSTANCE)
        .dma_tx_request = SPIM3_TX_DMA_REQUEST,
        .dma_tx_handle = (void*)SPIM3_TX_DMA_INSTANCE,
    #else
        .dma_tx_handle = NULL,
    #endif 
    #if defined(BSP_SPIM3_RX_USING_DMA) && defined(SPIM3_RX_DMA_INSTANCE)
        .dma_rx_request = SPIM3_RX_DMA_REQUEST,
        .dma_rx_handle = (void*)SPIM3_RX_DMA_INSTANCE,
    #else
        .dma_rx_handle = NULL,
    #endif /*defined(BSP_SPIM3_RX_USING_DMA)*/
        .pin_af_handle = drv_pin_af_spi3,
    };
    HTD_DEV_REGISTER(spim3, HTD_SPIM_DEV_IDENTIFY, drv_spim_ctrl, &m_spim_object[SPIM3_INDEX]);
#endif
#if defined(BSP_USING_SPIM4) && defined(SPI4)
    void SPI4_IRQHandler(void){gd32_spim_int_handle(&m_spim_object[SPIM4_INDEX]);}
    #if defined(BSP_SPIM4_RX_USING_DMA)
        void SPIM4_RX_DMA_IRQHandler(void){gd32_spim_rx_dma_int_handle(&m_spim_object[SPIM4_INDEX]);}
    #endif
    #if defined(BSP_SPIM4_TX_USING_DMA)
        void SPIM4_TX_DMA_IRQHandler(void){gd32_spim_tx_dma_int_handle(&m_spim_object[SPIM4_INDEX]);}
    #endif 
    const static gd32_spim_config_t m_spim4_config = {
        .instance = SPI4,
        .pin_sck = PIN_NUM_GET(E, 2),
        .pin_miso = PIN_NUM_GET(E, 5),
        .pin_mosi = PIN_NUM_GET(E, 6), 
        .irq_type = SPI4_IRQn,
    #if defined(BSP_SPIM4_TX_USING_DMA) && defined(SPIM4_TX_DMA_INSTANCE)
        .dma_tx_request = SPIM4_TX_DMA_REQUEST,
        .dma_tx_handle = (void*)SPIM4_TX_DMA_INSTANCE,
    #else
        .dma_tx_handle = NULL,
    #endif 
    #if defined(BSP_SPIM4_RX_USING_DMA) && defined(SPIM4_RX_DMA_INSTANCE)
        .dma_rx_request = SPIM4_RX_DMA_REQUEST,
        .dma_rx_handle = (void*)SPIM4_RX_DMA_INSTANCE,
    #else
        .dma_rx_handle = NULL,
    #endif /*defined(BSP_SPIM4_RX_USING_DMA)*/
        .pin_af_handle = drv_pin_af_spi4,
    };
    HTD_DEV_REGISTER(spim4, HTD_SPIM_DEV_IDENTIFY, drv_spim_ctrl, &m_spim_object[SPIM4_INDEX]);
#endif
#if defined(BSP_USING_SPIM5) && defined(SPI5)
    void SPI5_IRQHandler(void){gd32_spim_int_handle(&m_spim_object[SPIM5_INDEX]);}
    #if defined(BSP_SPIM5_RX_USING_DMA)
        void SPIM5_RX_DMA_IRQHandler(void){gd32_spim_rx_dma_int_handle(&m_spim_object[SPIM5_INDEX]);}
    #endif
    #if defined(BSP_SPIM5_TX_USING_DMA)
        void SPIM5_TX_DMA_IRQHandler(void){gd32_spim_tx_dma_int_handle(&m_spim_object[SPIM5_INDEX]);}
    #endif 
    const static gd32_spim_config_t m_spim5_config = {
        .instance = SPI5,
        .pin_sck = PIN_NUM_GET(G, 13),
        .pin_miso = PIN_NUM_GET(G, 12),
        .pin_mosi = PIN_NUM_GET(G, 14), 
        .irq_type = SPI5_IRQn,
    #if defined(BSP_SPIM5_TX_USING_DMA) && defined(SPIM5_TX_DMA_INSTANCE)
        .dma_tx_request = SPIM5_TX_DMA_REQUEST,
        .dma_tx_handle = (void*)SPIM5_TX_DMA_INSTANCE,
    #else
        .dma_tx_handle = NULL,
    #endif 
    #if defined(BSP_SPIM5_RX_USING_DMA) && defined(SPIM5_RX_DMA_INSTANCE)
        .dma_rx_request = SPIM5_RX_DMA_REQUEST,
        .dma_rx_handle = (void*)SPIM5_RX_DMA_INSTANCE,
    #else
        .dma_rx_handle = NULL,
    #endif /*defined(BSP_SPIM5_RX_USING_DMA)*/
        .pin_af_handle = drv_pin_af_spi5,
    };
    HTD_DEV_REGISTER(spim5, HTD_SPIM_DEV_IDENTIFY, drv_spim_ctrl, &m_spim_object[SPIM5_INDEX]);
#endif
#if defined(BSP_USING_SPIM6) && defined(SPI6)
    void SPI6_IRQHandler(void){gd32_spim_int_handle(&m_spim_object[SPIM6_INDEX]);}
    #if defined(BSP_SPIM6_RX_USING_DMA)
        void SPIM6_RX_DMA_IRQHandler(void){gd32_spim_rx_dma_int_handle(&m_spim_object[SPIM6_INDEX]);}
    #endif
    #if defined(BSP_SPIM6_TX_USING_DMA)
        void SPIM6_TX_DMA_IRQHandler(void){gd32_spim_tx_dma_int_handle(&m_spim_object[SPIM6_INDEX]);}
    #endif 
    const static gd32_spim_config_t m_spim6_config = {
        .instance = SPI6,
        .pin_sck = PIN_NUM_GET(G, 13),
        .pin_miso = PIN_NUM_GET(G, 12),
        .pin_mosi = PIN_NUM_GET(G, 14), 
        .irq_type = SPI6_IRQn,
    #if defined(BSP_SPIM6_TX_USING_DMA) && defined(SPIM6_TX_DMA_INSTANCE)
        .dma_tx_request = SPIM6_TX_DMA_REQUEST,
        .dma_tx_handle = (void*)SPIM6_TX_DMA_INSTANCE,
    #else
        .dma_tx_handle = NULL,
    #endif 
    #if defined(BSP_SPIM6_RX_USING_DMA) && defined(SPIM6_RX_DMA_INSTANCE)
        .dma_rx_request = SPIM6_RX_DMA_REQUEST,
        .dma_rx_handle = (void*)SPIM6_RX_DMA_INSTANCE,
    #else
        .dma_rx_handle = NULL,
    #endif /*defined(BSP_SPIM6_RX_USING_DMA)*/
        .pin_af_handle = drv_pin_af_spi6,
    };
    HTD_DEV_REGISTER(spim6, HTD_SPIM_DEV_IDENTIFY, drv_spim_ctrl, &m_spim_object[SPIM6_INDEX]);
#endif

// @brief 初始化
static int32_t drv_spim_init(void)
{
    for (uint32_t i=0; i<ARRAY_COUNT(m_spim_object); ++i) {
        memset(&m_spim_object[i], 0, sizeof(spim_object_t));

    #if defined(BSP_USING_SPIM0) && defined(SPI0)
        if (i == SPIM0_INDEX) {
            m_spim_object[i].spim_config = &m_spim0_config;
        }
    #endif /*defined(BSP_USING_SPIM0) && defined(SPIM0)*/
    #if defined(BSP_USING_SPIM1) && defined(SPI1)
        if (i == SPIM1_INDEX) {
            m_spim_object[i].spim_config = &m_spim1_config;
        }
    #endif /*defined(BSP_USING_SPIM1) && defined(SPIM1)*/
    #if defined(BSP_USING_SPIM2) && defined(SPI2)
        if (i == SPIM2_INDEX) {
            m_spim_object[i].spim_config = &m_spim2_config;
        }
    #endif /*defined(BSP_USING_SPIM2) && defined(SPIM2)*/
    #if defined(BSP_USING_SPIM3) && defined(SPI3)
        if (i == SPIM3_INDEX) {
            m_spim_object[i].spim_config = &m_spim3_config;
        }
    #endif  /*defined(BSP_USING_SPIM3) && defined(SPIM3)*/
    #if defined(BSP_USING_SPIM4) && defined(SPI4)
        if (i == SPIM4_INDEX) {
            m_spim_object[i].spim_config = &m_spim4_config;
        }
    #endif  /*defined(BSP_USING_SPIM4) && defined(SPIM4)*/
    #if defined(BSP_USING_SPIM5) && defined(SPI5)
        if (i == SPIM5_INDEX) {
            m_spim_object[i].spim_config = &m_spim5_config;
        }
    #endif  /*defined(BSP_USING_SPIM5) && defined(SPIM5)*/
    #if defined(BSP_USING_SPIM6) && defined(SPI6)
        if (i == SPIM6_INDEX) {
            m_spim_object[i].spim_config = &m_spim6_config;
        }
    #endif  /*defined(BSP_USING_SPIM6) && defined(SPIM6)*/
    }
    print_debug("drv spim init.");
    return 0;
}
DEVICE_INIT_FUNC_REGISTER(drv_spim_init);
#endif /*(defined(BSP_USING_SPIM1) || defined(BSP_USING_SPIM2) || defined(BSP_USING_SPIM3))*/


