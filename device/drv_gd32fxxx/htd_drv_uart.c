// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   1       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.uart"
#include "htd_drv_dma.h"
#include "htd_drv_clock.h"
#include "htd_drv_common.h"
#include "htd_device.h"

#if 1
#if defined(BSP_USING_UART0) || defined(BSP_USING_UART1) || defined(BSP_USING_UART2) || defined(BSP_USING_UART3) || defined(BSP_USING_UART4) || defined(BSP_USING_UART5) || defined(BSP_USING_UART6) || defined(BSP_USING_UART7) || defined(BSP_USING_UART8) || defined(BSP_USING_UART9) || defined(BSP_USING_UART10) 
//////////////////////////////////////////////////////////////////////
#ifdef USART0
    #define UART0       USART0
    #define UART0_IRQHandler    USART0_IRQHandler
#endif
#ifdef USART1
    #define UART1       USART1
    #define UART1_IRQHandler    USART1_IRQHandler
#endif
#ifdef USART2
    #define UART2       USART2
    #define UART2_IRQHandler    USART2_IRQHandler
#endif
#ifdef USART3
    #define UART3       USART3
    #define UART3_IRQHandler    USART3_IRQHandler
#endif
#ifdef USART4
    #define UART4       USART4
    #define UART4_IRQHandler    USART4_IRQHandler
#endif
#ifdef USART5
    #define UART5       USART5
    #define UART5_IRQHandler    USART5_IRQHandler
#endif
#ifdef USART6
    #define UART6       USART6
    #define UART6_IRQHandler    USART6_IRQHandler
#endif
#ifdef USART7
    #define UART7       USART7
    #define UART7_IRQHandler    USART7_IRQHandler
#endif
#ifdef USART8
    #define UART8       USART8
    #define UART8_IRQHandler    USART8_IRQHandler
#endif
#ifdef USART9
    #define UART9       USART9
    #define UART9_IRQHandler    USART9_IRQHandler
#endif
#ifndef UART0_TX_DMA_REQUEST
    #define UART0_TX_DMA_REQUEST    0
#endif
#ifndef UART0_RX_DMA_REQUEST
    #define UART0_RX_DMA_REQUEST    0
#endif
#ifndef UART1_TX_DMA_REQUEST
    #define UART1_TX_DMA_REQUEST    0
#endif
#ifndef UART1_RX_DMA_REQUEST
    #define UART1_RX_DMA_REQUEST    0
#endif
#ifndef UART2_TX_DMA_REQUEST
    #define UART2_TX_DMA_REQUEST    0
#endif
#ifndef UART2_RX_DMA_REQUEST
    #define UART2_RX_DMA_REQUEST    0
#endif
#ifndef UART3_TX_DMA_REQUEST
    #define UART3_TX_DMA_REQUEST    0
#endif
#ifndef UART3_RX_DMA_REQUEST
    #define UART3_RX_DMA_REQUEST    0
#endif
#ifndef UART4_TX_DMA_REQUEST
    #define UART4_TX_DMA_REQUEST    0
#endif
#ifndef UART4_RX_DMA_REQUEST
    #define UART4_RX_DMA_REQUEST    0
#endif
#ifndef UART5_TX_DMA_REQUEST
    #define UART5_TX_DMA_REQUEST    0
#endif
#ifndef UART5_RX_DMA_REQUEST
    #define UART5_RX_DMA_REQUEST    0
#endif
#ifndef UART6_TX_DMA_REQUEST
    #define UART6_TX_DMA_REQUEST    0
#endif
#ifndef UART6_RX_DMA_REQUEST
    #define UART6_RX_DMA_REQUEST    0
#endif
#ifndef UART7_TX_DMA_REQUEST
    #define UART7_TX_DMA_REQUEST    0
#endif
#ifndef UART7_RX_DMA_REQUEST
    #define UART7_RX_DMA_REQUEST    0
#endif
#ifndef UART8_TX_DMA_REQUEST
    #define UART8_TX_DMA_REQUEST    0
#endif
#ifndef UART8_RX_DMA_REQUEST
    #define UART8_RX_DMA_REQUEST    0
#endif
#ifndef UART9_TX_DMA_REQUEST
    #define UART9_TX_DMA_REQUEST    0
#endif
#ifndef UART9_RX_DMA_REQUEST
    #define UART9_RX_DMA_REQUEST    0
#endif


//////////////////////////////////////////////////////////////////////
#if (!defined(UART_RX_DMA_CACHE_SIZE))
    #define UART_RX_DMA_CACHE_SIZE      256
#endif
#if (!defined(UART_TX_DMA_CACHE_SIZE))
    #define UART_TX_DMA_CACHE_SIZE      64
#endif

enum {
    #if defined(BSP_USING_UART0) && defined(UART0)
        UART0_INDEX,
    #endif
    #if defined(BSP_USING_UART1) && defined(UART1)
        UART1_INDEX,
    #endif
    #if defined(BSP_USING_UART2) && defined(UART2)
        UART2_INDEX,
    #endif
    #if defined(BSP_USING_UART3) && defined(UART3)
        UART3_INDEX,
    #endif
    #if defined(BSP_USING_UART4) && defined(UART4)
        UART4_INDEX,
    #endif
    #if defined(BSP_USING_UART5) && defined(UART5)
        UART5_INDEX,
    #endif
    #if defined(BSP_USING_UART6) && defined(UART6)
        UART6_INDEX,
    #endif
    #if defined(BSP_USING_UART7) && defined(UART7)
        UART7_INDEX,
    #endif
    #if defined(BSP_USING_UART8) && defined(UART8)
        UART8_INDEX,
    #endif
    #if defined(BSP_USING_UART9) && defined(UART9)
        UART9_INDEX,
    #endif
    #if defined(BSP_USING_LPUART1) && defined(LPUART1)
        LPUART1_INDEX,
    #endif
        UART_ENABLE_COUNT,
};

typedef struct {
    uint32_t instance; 
    pin_num_t pin_tx;
    pin_num_t pin_rx;
    IRQn_Type irq_type;
    
    uint8_t dma_tx_request;
    uint8_t dma_rx_request; 
    void* dma_tx_handle;
    void* dma_rx_handle;
    
    int32_t (*pin_af_handle)(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts);
} gd32_uart_config_t;

typedef struct {
    gd32_dma_ch_t dma_ch;
    uint8_t* tx_cache;
    uint8_t* rx_cache;
    uint16_t tx_cache_size;
    uint16_t rx_cache_size;
    volatile uintptr_t dma_rx_rpos;
}gd32_uart_dma_info_t;

typedef struct {
    bool tx_start_flag;
    htd_fifo_t read_fifo;
    htd_fifo_t write_fifo;
    gd32_uart_dma_info_t *dma_tx_info;
    gd32_uart_dma_info_t *dma_rx_info;
} gd32_uart_info_t;

// 支持 DMA 和中断两种模式
typedef struct {
    htd_serial_handle_t *who;
    const gd32_uart_config_t* uart_config;
    gd32_uart_info_t* p_info;
}uart_object_t;
static uart_object_t m_uart_object[UART_ENABLE_COUNT] = {0};


// @brief 初始化 DMA
static void gd32_uart_dma_init(uart_object_t *p_object)
{
#if defined(BSP_USING_UART_DMA)
    gd32_uart_dma_info_t* p_dma;
    if (p_object->uart_config->dma_tx_handle != NULL) {
        p_dma = (gd32_uart_dma_info_t*)htd_drv_malloc(sizeof(gd32_uart_dma_info_t) + UART_TX_DMA_CACHE_SIZE);
        ASSERT(p_dma);
        htd_memset(p_dma, 0, sizeof(gd32_uart_dma_info_t));
        p_dma->tx_cache = (uint8_t*)(p_dma + 1);
        p_dma->tx_cache_size = UART_TX_DMA_CACHE_SIZE;
        htd_memset(p_dma->tx_cache, 0xff, UART_TX_DMA_CACHE_SIZE);
        // 注册DMA
        drv_dma_ch_register(false, &p_dma->dma_ch, p_object->uart_config->dma_tx_handle);
        // 使能时钟
        drv_clock_dma_enable(p_dma->dma_ch.instance, true);
        // 配置
        htd_serials_dma_init(&p_dma->dma_ch, true, (uint32_t)&USART_DATA(p_object->uart_config->instance), (uint32_t)p_dma->tx_cache, 0);
        dma_circulation_disable(p_dma->dma_ch.instance, p_dma->dma_ch.ch);
    #ifdef BSP_DMA_USE_REQUEST
        dma_channel_subperipheral_select(p_dma->dma_ch.instance, p_dma->dma_ch.ch, (dma_subperipheral_enum)p_object->uart_config->dma_tx_request);
    #endif
        // 禁用通道
        dma_channel_disable(p_dma->dma_ch.instance, p_dma->dma_ch.ch);
        // 使能发送
        usart_dma_transmit_config(p_object->uart_config->instance, USART_TRANSMIT_DMA_ENABLE);
        // 使能中断
        nvic_irq_enable(p_dma->dma_ch.irqn, 3, 0);
        dma_interrupt_enable(p_dma->dma_ch.instance, p_dma->dma_ch.ch, DMA_INT_FTF);
        p_object->p_info->dma_tx_info = p_dma;
        print_debug("dma tx init finish.");
    }
    
    if (p_object->uart_config->dma_rx_handle != NULL) {
        p_dma = (gd32_uart_dma_info_t*)htd_drv_malloc(sizeof(gd32_uart_dma_info_t) + UART_RX_DMA_CACHE_SIZE);
        ASSERT(p_dma);
        htd_memset(p_dma, 0, sizeof(gd32_uart_dma_info_t));
        p_dma->rx_cache = (uint8_t*)(p_dma + 1);
        p_dma->rx_cache_size = UART_RX_DMA_CACHE_SIZE;
        // 注册DMA
        drv_dma_ch_register(false, &p_dma->dma_ch, p_object->uart_config->dma_rx_handle);
        // 使能时钟
        drv_clock_dma_enable(p_dma->dma_ch.instance, true);
        // 配置 DMA 模式
        htd_serials_dma_init(&p_dma->dma_ch, false, (uint32_t)&USART_DATA(p_object->uart_config->instance), (uint32_t)p_dma->rx_cache, p_dma->rx_cache_size);
        dma_circulation_enable(p_dma->dma_ch.instance, p_dma->dma_ch.ch);
    #ifdef BSP_DMA_USE_REQUEST
        dma_channel_subperipheral_select(p_dma->dma_ch.instance, p_dma->dma_ch.ch, (dma_subperipheral_enum)p_object->uart_config->dma_rx_request);
    #endif
        // 使能接收
        usart_dma_receive_config(p_object->uart_config->instance, USART_RECEIVE_DMA_ENABLE);
        // 使能中断, 满和半满
        dma_interrupt_enable(p_dma->dma_ch.instance, p_dma->dma_ch.ch, DMA_INT_HTF|DMA_INT_FTF);
        nvic_irq_enable(p_dma->dma_ch.irqn, 3, 0);
        // 使能通道
        dma_channel_enable(p_dma->dma_ch.instance, p_dma->dma_ch.ch);
        p_object->p_info->dma_rx_info = p_dma;
        print_debug("dma rx init finish.");
    }
#endif /* BSP_USING_UART_DMA */
}

// @brief 去初始化DMA
static void gd32_uart_dma_uninit(uart_object_t *p_object)
{
#if defined(BSP_USING_UART_DMA)
    gd32_uart_dma_info_t* p_dma;
    gd32_uart_info_t* p_info = p_object->p_info;
    if (p_object->uart_config->dma_rx_handle != NULL) {
        p_dma = p_info->dma_rx_info;
        nvic_irq_disable(p_dma->dma_ch.irqn);  
        dma_deinit(p_dma->dma_ch.instance, p_dma->dma_ch.ch);
        drv_clock_dma_enable(p_dma->dma_ch.instance, false);
        // 注销dma通道
        drv_dma_ch_unregister(p_object->uart_config->dma_rx_handle);
    }
    if (p_object->uart_config->dma_tx_handle != NULL) {
        p_dma = p_info->dma_tx_info;
        nvic_irq_disable(p_dma->dma_ch.irqn);
        dma_deinit(p_dma->dma_ch.instance, p_dma->dma_ch.ch);
        drv_clock_dma_enable(p_dma->dma_ch.instance, false);
        // 注销dma通道
        drv_dma_ch_unregister(p_object->uart_config->dma_tx_handle);
    }
    
    if (p_info->dma_tx_info) {
        htd_drv_free(p_info->dma_tx_info);
        p_info->dma_tx_info = NULL;
    }
    if (p_info->dma_rx_info) {
        htd_drv_free(p_info->dma_rx_info);
        p_info->dma_rx_info = NULL;
    }
#endif /* BSP_USING_UART_DMA */
}

// @brief 获取数据位长度
static uint32_t gd32_uart_databits_get(htd_data_bits_t data_bits, htd_parity_t parity)
{
    uint32_t word_length = USART_WL_8BIT;
    switch (data_bits) {
        case HTD_DATA_BITS_8: {
            if (parity == HTD_PARI_ODD || parity == HTD_PARI_EVEN) {
                word_length = USART_WL_9BIT;
            } else {
                word_length = USART_WL_8BIT;
            }
            break;
        }
        case HTD_DATA_BITS_9: {
            word_length = USART_WL_9BIT;
            break;
        }
        default: {
            word_length = USART_WL_8BIT;
            break;
        }
    }
    return word_length;
}

// @brief 获取校验位
static uint32_t gd32_uart_parity_get(htd_parity_t parity)
{
    // 校验位
    switch (parity) {
        case HTD_PARI_ODD: {
            return USART_PM_ODD;
        }
        case HTD_PARI_EVEN: {
            return USART_PM_EVEN;
        }
        default: {
            break;
        }
    }
    return USART_PM_NONE;
}


//////////////////////////////////////////////////////////////////////
// @brief 打开串口
static int32_t uart_open_handle(htd_serial_handle_t* p_handle)
{
    // 只能打开一次
    uart_object_t *p_object = (uart_object_t*)p_handle->p_dev->p_object;
    if (p_object->who != NULL) {
        print_error("%s is opened.", p_handle->p_dev->p_name);
        return -1;
    }
    
    const htd_serial_param_t* p_user_config = p_handle->p_user_config;
    p_object->who = p_handle;
    ASSERT(p_user_config->wfifo_buffer_len && IS_POWER_OF_TWO(p_user_config->wfifo_buffer_len));
    ASSERT(p_user_config->rfifo_buffer_len && IS_POWER_OF_TWO(p_user_config->rfifo_buffer_len));
    ASSERT(p_user_config->pin_rx == p_object->uart_config->pin_rx);
    ASSERT(p_user_config->pin_tx == p_object->uart_config->pin_tx);
    ASSERT(p_object->uart_config);
    ASSERT(p_object->uart_config->pin_af_handle);

    // 使能串口时钟
    drv_clock_uart_enable(p_object->uart_config->instance, true);
    // 引脚配置为复用uart模式
    p_object->uart_config->pin_af_handle(p_user_config->pin_tx, p_user_config->pin_rx, PIN_NUM_INVALID, PIN_NUM_INVALID);

    // 配置参数
    uint32_t instance = p_object->uart_config->instance;
    usart_deinit(instance);
    usart_baudrate_set(instance, p_user_config->baudrate);
    // 数据位数
    usart_word_length_set(instance, gd32_uart_databits_get(p_user_config->data_bits, p_user_config->parity));
    if (p_user_config->stop_bits == HTD_STOP_BITS_1) {
        usart_stop_bit_set(instance, USART_STB_1BIT);
    } else {
        usart_stop_bit_set(instance, USART_STB_2BIT);
    }
    // 校验位
    usart_parity_config(instance, gd32_uart_parity_get(p_user_config->parity));
    usart_hardware_flow_rts_config(instance, USART_RTS_DISABLE);
    usart_hardware_flow_cts_config(instance, USART_CTS_DISABLE);
    usart_receive_config(instance, USART_RECEIVE_ENABLE);
    usart_transmit_config(instance, USART_TRANSMIT_ENABLE);
    usart_enable(instance);

    uint8_t* p_ptr;
    gd32_uart_info_t* p_info = (gd32_uart_info_t*)htd_drv_malloc(sizeof(gd32_uart_info_t) + p_user_config->wfifo_buffer_len + p_user_config->rfifo_buffer_len);
    ASSERT(p_info);
    htd_memset(p_info, 0, sizeof(gd32_uart_info_t));
    p_ptr = (uint8_t*)(p_info + 1);
    htd_fifo_init(&p_info->write_fifo, "uart-tx", p_ptr, p_user_config->wfifo_buffer_len);
    p_ptr += p_user_config->wfifo_buffer_len;
    htd_fifo_init(&p_info->read_fifo, "uart-rx", p_ptr, p_user_config->rfifo_buffer_len);
    p_object->p_info = p_info;
    
    // 初始化 DMA
    gd32_uart_dma_init(p_object);
    // 使能 UART 中断
    nvic_irq_enable(p_object->uart_config->irq_type, 3, 0);
    // 没有启动DMA接收，需要调用中断接收
    if (p_object->uart_config->dma_rx_handle == NULL) { 
        // 使能接受中断
        usart_interrupt_enable(instance, USART_INT_RBNE);
        // USART_INT_TBE: 发送缓冲为空，可以发送下一个字节，用于连续发送
        // USART_INT_TC: 发送完成
        //usart_interrupt_enable(instance, USART_INT_TBE);
    } else {
        usart_interrupt_enable(instance, USART_INT_IDLE);
    }
    return 0;
}

// @brief 关闭串口
static int32_t uart_close_handle(htd_serial_handle_t* p_handle)
{
    uart_object_t *p_object = (uart_object_t*)p_handle->p_dev->p_object;
    if (p_object->who == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }

    gd32_uart_dma_uninit(p_object);
    // 关闭串口
    usart_disable(p_object->uart_config->instance);
    // 禁用串口时钟
    drv_clock_uart_enable(p_object->uart_config->instance, false);
    if (p_object->p_info) {
        htd_drv_free(p_object->p_info);
        p_object->p_info = NULL;
    }
    p_object->who = NULL;
    print_warning("uart close success.");
    return 0;
}

// @brief 开始发送
static int32_t gd32_uart_write_start(uart_object_t *p_object)
{
    int32_t data_len = 0;
    if (p_object->uart_config->dma_tx_handle == NULL) {
        if (!p_object->p_info->tx_start_flag) {
            usart_interrupt_enable(p_object->uart_config->instance, USART_INT_TBE);
            p_object->p_info->tx_start_flag = true;
        }
    } else {
	#if defined(BSP_USING_UART_DMA)
        gd32_uart_dma_info_t* p_dma = p_object->p_info->dma_tx_info;
        if (!p_object->p_info->tx_start_flag) {
            data_len = htd_fifo_read(&p_object->p_info->write_fifo, p_dma->tx_cache, p_dma->tx_cache_size);
            if (data_len) {
                p_object->p_info->tx_start_flag = true;
                dma_channel_disable(p_dma->dma_ch.instance, p_dma->dma_ch.ch);
                htd_serials_dma_memory_address_config(&p_dma->dma_ch, (uint32_t)p_dma->tx_cache, data_len);
                dma_channel_enable(p_dma->dma_ch.instance, p_dma->dma_ch.ch);
                print_debug("uart tx dma. data_len=%d", data_len);
            } 
        } 
	#endif
    }
    return data_len;
}

// @brief 写入数据; 先写入缓冲区，缓冲区满了，触发发送
static int32_t uart_write_handle(htd_serial_handle_t* p_handle, const uint8_t* p_data, uint32_t data_len)
{
    // 写阻塞时连续这么久一个字节都没写进 FIFO，就判定外设已停止搬运(最慢波特率下一个字节也远快于此)
    #define UART_WRITE_STALL_MS     200
    ASSERT(p_handle);
    
    uint32_t write_len;
    const uint8_t* p_start = p_data;
    uart_object_t *p_object = (uart_object_t*)p_handle->p_dev->p_object;
    gd32_uart_info_t* p_info = p_object->p_info;
    uint32_t progress_ms = htd_time_ms_get();
    
    // 打开发送
    while (data_len) {
        write_len = htd_fifo_write(&p_info->write_fifo, p_data, data_len);
        if (write_len == 0) {
            // FIFO 满: 让出 CPU 等 DMA/中断把数据搬走，不要在这里空转
            if (htd_time_ms_diff(htd_time_ms_get(), progress_ms) >= UART_WRITE_STALL_MS) {
                print_error("uart write stalled. left=%d", data_len);
                break;
            }
            gd32_uart_write_start(p_object);
            htd_sleep_ms(1);
            continue;
        }
        progress_ms = htd_time_ms_get();
        p_data += write_len;
        data_len -= write_len;
    }
    gd32_uart_write_start(p_object);
    return p_data - p_start;
}

// @brief 读取数据; 直接从缓冲区读取数据
static int32_t uart_read_handle(htd_serial_handle_t* p_handle, uint8_t* p_data, uint32_t data_size, uint32_t timeout_ms)
{
    ASSERT(p_handle);
    
    uint32_t read_len;
    uint8_t* p_start = p_data;
    uint32_t start_ms = htd_time_ms_get();
    uart_object_t *p_object = (uart_object_t*)p_handle->p_dev->p_object;
    gd32_uart_info_t* p_info = p_object->p_info;
    while (data_size) {
        read_len = htd_fifo_read(&p_info->read_fifo, p_data, data_size);
        if (read_len == 0) {
            if (htd_time_ms_diff(htd_time_ms_get(), start_ms) >= timeout_ms) {
                break;
            }
            htd_delay_us(10);
            continue;
        }
        p_data += read_len;
        data_size -= read_len;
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


//////////////////////////////////////////////////////////////////////
// @brief 接收中断函数(中断模式特有)
static void uart_int_rx_handle(uart_object_t *p_object)
{
    uint8_t byte = (uint8_t)usart_data_receive(p_object->uart_config->instance);
    if (0 == htd_fifo_put(&p_object->p_info->read_fifo, byte)) {
        print_error("rx fifo full...");
        ASSERT(0);
    }
    // 通告上层应用
    if (p_object->who->p_user_config->evt_notify_func) {
        p_object->who->p_user_config->evt_notify_func(p_object->who, HTD_SERIAL_EVT_RX, NULL, 0, true);
    }
    //print_warning("rx int");
}

// @brief 发送空闲中断回调(中断模式特有)
static void uart_int_tx_empty_handle(uart_object_t* p_object)
{
    uint8_t byte;
    uint32_t instance = p_object->uart_config->instance;
    uint32_t data_len = htd_fifo_get(&p_object->p_info->write_fifo, &byte);
    if (data_len) {
        usart_data_transmit(instance, byte);
    } else {
        usart_interrupt_disable(instance, USART_INT_TBE);
        p_object->p_info->tx_start_flag = false;
    }
    //print_warning("tx emptry");
}

// @brief dma接收数据
static void uart_dma_rx_int_handle(uart_object_t *p_object)
{
#if defined(BSP_USING_UART_DMA)
    gd32_uart_dma_info_t* p_dma = p_object->p_info->dma_rx_info;
    uint32_t recv_size = p_dma->rx_cache_size - dma_transfer_number_get(p_dma->dma_ch.instance, p_dma->dma_ch.ch);
    uint8_t* p_addr = &p_dma->rx_cache[recv_size];
    if (p_addr > p_dma->rx_cache + p_dma->rx_cache_size) {
        return;
    }
    if (p_addr == p_dma->rx_cache + p_dma->rx_cache_size) {
        p_addr = p_dma->rx_cache;
    }
    
    // 计算接收长度，并将数据读到缓冲中
    uint32_t recv_len, write_len;
    uint8_t* p_start = p_dma->rx_cache + p_dma->dma_rx_rpos;
    print_debug("recv_size=%u, p_addr=%p, p_start=%p", recv_size, p_addr, p_start);
    if (p_addr == p_start) {
        return;
    } else if (p_addr > p_start) {
        recv_len = p_addr - p_start;
        write_len = htd_fifo_write(&p_object->p_info->read_fifo, p_start, recv_len);
        ASSERT(write_len == recv_len);
    } else {
        recv_len = p_dma->rx_cache + p_dma->rx_cache_size - p_start;
        write_len = htd_fifo_write(&p_object->p_info->read_fifo, p_start, recv_len);
        recv_len = p_addr - p_dma->rx_cache;
        write_len += htd_fifo_write(&p_object->p_info->read_fifo, p_dma->rx_cache, recv_len);
        // 计算总共接收到的数据长度
        recv_len = p_addr + p_dma->rx_cache_size - p_start;
        ASSERT(write_len == recv_len);
    }
    p_dma->dma_rx_rpos += recv_len;
    if (p_dma->dma_rx_rpos >= p_dma->rx_cache_size) {
        p_dma->dma_rx_rpos -= p_dma->rx_cache_size;
    }

    if (p_object->who->p_user_config->evt_notify_func) {
        p_object->who->p_user_config->evt_notify_func(p_object->who, HTD_SERIAL_EVT_RX, NULL, 0, true);
    }
#endif /* BSP_USING_UART_DMA */
}


// @brief DMA RX 中断
void gd32_uart_rx_dma_int_handle(uart_object_t *p_object)
{
#if defined(BSP_USING_UART_DMA)
    gd32_uart_dma_info_t* p_dma = p_object->p_info->dma_rx_info;
    if (p_dma == NULL) {
        return;
    }
    if (dma_interrupt_flag_get(p_dma->dma_ch.instance, p_dma->dma_ch.ch, DMA_INT_FLAG_HTF)) {
        // 接收一半中断
        dma_interrupt_flag_clear(p_dma->dma_ch.instance, p_dma->dma_ch.ch, DMA_INT_FLAG_HTF); 
        uart_dma_rx_int_handle(p_object);
    } else if (dma_interrupt_flag_get(p_dma->dma_ch.instance, p_dma->dma_ch.ch, DMA_INT_FLAG_FTF)) {
        // 接收满中断
        dma_interrupt_flag_clear(p_dma->dma_ch.instance, p_dma->dma_ch.ch, DMA_INT_FLAG_FTF);
        uart_dma_rx_int_handle(p_object);
    }
#endif /* BSP_USING_UART_DMA */
}

// @brief DMA TX 中断
void gd32_uart_tx_dma_int_handle(uart_object_t *p_object)
{
#if defined(BSP_USING_UART_DMA)
    uint32_t data_len = 0;
    gd32_uart_dma_info_t* p_dma = p_object->p_info->dma_tx_info;
    if (dma_interrupt_flag_get(p_dma->dma_ch.instance, p_dma->dma_ch.ch, DMA_INT_FLAG_FTF)) {
        dma_interrupt_flag_clear(p_dma->dma_ch.instance, p_dma->dma_ch.ch, DMA_INT_FLAG_FTF);

        // 传输完成，接着传输数据, 使用 DMA 发送
        data_len = htd_fifo_read(&p_object->p_info->write_fifo, p_dma->tx_cache, p_dma->tx_cache_size);
        if (data_len) {
            dma_channel_disable(p_dma->dma_ch.instance, p_dma->dma_ch.ch);
            htd_serials_dma_memory_address_config(&p_dma->dma_ch, (uint32_t)p_dma->tx_cache, data_len);
            dma_channel_enable(p_dma->dma_ch.instance, p_dma->dma_ch.ch);
            print_debug("uart tx dma. data_len=%d", data_len);
        } else {
            p_object->p_info->tx_start_flag = false;
            dma_channel_disable(p_dma->dma_ch.instance, p_dma->dma_ch.ch);
        }
    }
#endif /* BSP_USING_UART_DMA */
}

// @brief 中断句柄
static void gd32_uart_int_handle(uart_object_t *p_object)
{
    // 中断接收数据
    uint32_t instance = p_object->uart_config->instance;
    if (RESET != usart_interrupt_flag_get(instance, USART_INT_FLAG_RBNE)) {
        // RBNE 中断无需清除中断标记位，硬件自动管理
        //usart_interrupt_flag_clear(instance, USART_INT_FLAG_RBNE);
        uart_int_rx_handle(p_object);
        //usart_interrupt_disable(instance, USART_INT_RBNE);
    }
    // 发送完成
    if (RESET != usart_interrupt_flag_get(instance, USART_INT_FLAG_TBE)) {
        // TBE 中断无需清除中断标记位，数据发送完毕需要关闭TBE中断
        // usart_interrupt_flag_clear(instance, USART_INT_FLAG_TBE);
        if (p_object->uart_config->dma_tx_handle == NULL) {
            uart_int_tx_empty_handle(p_object);
        }
    }
    // 空闲中断
    if (RESET != usart_interrupt_flag_get(instance, USART_INT_FLAG_IDLE)) {
        uint32_t tmp = USART_STAT(instance);
        tmp = USART_DATA(instance);
        (void)tmp;
        
        if (p_object->uart_config->dma_rx_handle) {
            uart_dma_rx_int_handle(p_object);
        }
    }
    // 溢出错误
    if (RESET != usart_interrupt_flag_get(instance, USART_INT_FLAG_ERR_ORERR)) {
        // 清除溢出标志，这通常需要先读 SR，再读 DR
        usart_interrupt_flag_clear(instance, USART_INT_FLAG_ERR_ORERR);
        print_error("%s error. overrun");
    }
    // 噪声
    if (RESET != usart_interrupt_flag_get(instance, USART_INT_FLAG_ERR_NERR)) {
        usart_interrupt_flag_clear(instance, USART_INT_FLAG_ERR_NERR);
        print_error("%s error. noise");
    }
    // 帧错误，接收到错误的停止位导致
    if (RESET != usart_interrupt_flag_get(instance, USART_INT_FLAG_ERR_FERR)) {
        usart_interrupt_flag_clear(instance, USART_INT_FLAG_ERR_FERR);
        print_error("%s error. frame");
    }
}


//////////////////////////////////////////////////////////////////////
#if defined(BSP_USING_UART0) && defined(UART0)
    void UART0_IRQHandler(void){gd32_uart_int_handle(&m_uart_object[UART0_INDEX]);}
    #if defined(BSP_UART0_RX_USING_DMA) && defined(UART0_RX_DMA_INSTANCE)
        void UART0_RX_DMA_IRQHandler(void){gd32_uart_rx_dma_int_handle(&m_uart_object[UART0_INDEX]);}
    #endif 
    #if defined(BSP_UART0_TX_USING_DMA) && defined(UART0_TX_DMA_INSTANCE)
        void UART0_TX_DMA_IRQHandler(void){gd32_uart_tx_dma_int_handle(&m_uart_object[UART0_INDEX]);}
    #endif 
    static const gd32_uart_config_t m_uart0_config = {
        .instance = UART0,
        .pin_tx =  PIN_NUM_GET(A, 9),       // remap: PB6
        .pin_rx = PIN_NUM_GET(A, 10),       // remap: PB7
        .irq_type = USART0_IRQn,
    #if defined(BSP_UART0_TX_USING_DMA) && defined(UART0_TX_DMA_INSTANCE)
        .dma_tx_request = UART0_TX_DMA_REQUEST,
        .dma_tx_handle = (void*)UART0_TX_DMA_INSTANCE,
    #else
        .dma_tx_handle = NULL,
    #endif
    #if defined(BSP_UART0_RX_USING_DMA) && defined(UART0_RX_DMA_INSTANCE)
        .dma_rx_request = UART0_RX_DMA_REQUEST,
        .dma_rx_handle = (void*)UART0_RX_DMA_INSTANCE,
    #else
        .dma_rx_handle = NULL,
    #endif
        .pin_af_handle = drv_pin_af_uart0,
    };
    HTD_DEV_REGISTER(uart0, HTD_SERIAL_DEV_IDENTIFY, uart_ctrl_handle, &m_uart_object[UART0_INDEX]);
#endif /* BSP_USING_UART0 */
#if defined(BSP_USING_UART1) && defined(UART1)
    void UART1_IRQHandler(void){gd32_uart_int_handle(&m_uart_object[UART1_INDEX]);}
    #if defined(BSP_UART1_RX_USING_DMA)
        void UART1_RX_DMA_IRQHandler(void){gd32_uart_rx_dma_int_handle(&m_uart_object[UART1_INDEX]);}
    #endif 
    #if defined(BSP_UART1_TX_USING_DMA)
        void UART1_TX_DMA_IRQHandler(void){gd32_uart_tx_dma_int_handle(&m_uart_object[UART1_INDEX]);}
    #endif 
    static const gd32_uart_config_t m_uart1_config = {  
        .instance = UART1,
        .pin_tx =  PIN_NUM_GET(A, 2),       // remap: PD5
        .pin_rx = PIN_NUM_GET(A, 3),        // remap: PD6
        .irq_type = USART1_IRQn,
    #if defined(BSP_UART1_TX_USING_DMA) && defined(UART1_TX_DMA_INSTANCE)
        .dma_tx_request = UART1_TX_DMA_REQUEST,
        .dma_tx_handle = (void*)UART1_TX_DMA_INSTANCE,
    #else
        .dma_tx_handle = NULL,
    #endif
    #if defined(BSP_UART1_RX_USING_DMA) && defined(UART1_RX_DMA_INSTANCE)
        .dma_rx_request = UART1_RX_DMA_REQUEST,
        .dma_rx_handle = (void*)UART1_RX_DMA_INSTANCE,
    #else
        .dma_rx_handle = NULL,
    #endif
        .pin_af_handle = drv_pin_af_uart1,
    };
    HTD_DEV_REGISTER(uart1, HTD_SERIAL_DEV_IDENTIFY, uart_ctrl_handle, &m_uart_object[UART1_INDEX]);
#endif /* BSP_USING_UART1 */
#if defined(BSP_USING_UART2) && defined(UART2)
    void UART2_IRQHandler(void){gd32_uart_int_handle(&m_uart_object[UART2_INDEX]);}
    #if defined(BSP_UART2_RX_USING_DMA)
        void UART2_RX_DMA_IRQHandler(void){gd32_uart_rx_dma_int_handle(&m_uart_object[UART2_INDEX]);}
    #endif /*defined(BSP_UART2_RX_USING_DMA)*/
    #if defined(BSP_UART2_TX_USING_DMA)
        void UART2_TX_DMA_IRQHandler(void){gd32_uart_tx_dma_int_handle(&m_uart_object[UART2_INDEX]);}
    #endif /*defined(BSP_UART2_TX_USING_DMA)*/
    static const gd32_uart_config_t m_uart2_config = {
        .instance = UART2,
        .pin_tx =  PIN_NUM_GET(B, 10),      // remap: PC10
        .pin_rx = PIN_NUM_GET(B, 11),       // remap: PC11
        .irq_type = USART2_IRQn,
    #if defined(BSP_UART2_TX_USING_DMA) && defined(UART2_TX_DMA_INSTANCE)
        .dma_tx_request = UART2_TX_DMA_REQUEST,
        .dma_tx_handle = (void*)UART2_TX_DMA_INSTANCE,
    #else
        .dma_tx_handle = NULL,
    #endif
    #if defined(BSP_UART2_RX_USING_DMA) && defined(UART2_RX_DMA_INSTANCE)
        .dma_rx_request = UART2_RX_DMA_REQUEST,
        .dma_rx_handle = (void*)UART2_RX_DMA_INSTANCE,
    #else
        .dma_rx_handle = NULL,
    #endif
        .pin_af_handle = drv_pin_af_uart2,
    };
    HTD_DEV_REGISTER(uart2, HTD_SERIAL_DEV_IDENTIFY, uart_ctrl_handle, &m_uart_object[UART2_INDEX]);
#endif /* BSP_USING_UART2 */
#if defined(BSP_USING_UART3) && defined(UART3)
    void UART3_IRQHandler(void){gd32_uart_int_handle(&m_uart_object[UART3_INDEX]);}
    #if defined(BSP_UART3_RX_USING_DMA)
        void UART3_RX_DMA_IRQHandler(void){gd32_uart_rx_dma_int_handle(&m_uart_object[UART3_INDEX]);}
    #endif /*defined(BSP_UART3_RX_USING_DMA)*/
    #if defined(BSP_UART3_TX_USING_DMA)
        void UART3_TX_DMA_IRQHandler(void){gd32_uart_tx_dma_int_handle(&m_uart_object[UART3_INDEX]);}
    #endif /*defined(BSP_UART3_TX_USING_DMA)*/
    static const gd32_uart_config_t m_uart3_config = {
        .instance = UART3,
        .pin_tx =  PIN_NUM_GET(C, 10),
        .pin_rx = PIN_NUM_GET(C, 11),
        .irq_type = UART3_IRQn,
    #if defined(BSP_UART3_TX_USING_DMA) && defined(UART3_TX_DMA_INSTANCE)
        .dma_tx_request = UART3_TX_DMA_REQUEST,
        .dma_tx_handle = (void*)UART3_TX_DMA_INSTANCE,
    #else
        .dma_tx_handle = NULL,
    #endif
    #if defined(BSP_UART3_RX_USING_DMA) && defined(UART3_RX_DMA_INSTANCE)
        .dma_rx_request = UART3_RX_DMA_REQUEST,
        .dma_rx_handle = (void*)UART3_RX_DMA_INSTANCE,
    #else
        .dma_rx_handle = NULL,
    #endif
        .pin_af_handle = drv_pin_af_uart3,
    };
    HTD_DEV_REGISTER(uart3, HTD_SERIAL_DEV_IDENTIFY, uart_ctrl_handle, &m_uart_object[UART3_INDEX]);
#endif /* BSP_USING_UART3 */
#if defined(BSP_USING_UART4) && defined(UART4)
    void UART4_IRQHandler(void){gd32_uart_int_handle(&m_uart_object[UART4_INDEX]);}
    #if defined(BSP_UART4_RX_USING_DMA)
        void UART4_RX_DMA_IRQHandler(void){gd32_uart_rx_dma_int_handle(&m_uart_object[UART4_INDEX]);}
    #endif /*defined(BSP_UART4_RX_USING_DMA)*/
    #if defined(BSP_UART4_TX_USING_DMA)
        void UART4_TX_DMA_IRQHandler(void){gd32_uart_tx_dma_int_handle(&m_uart_object[UART4_INDEX]);}
    #endif /*defined(BSP_UART4_TX_USING_DMA)*/
    static const gd32_uart_config_t m_uart4_config = {
        .instance = UART4,
        .pin_tx =  PIN_NUM_GET(C, 12),
        .pin_rx = PIN_NUM_GET(D, 2),
        .irq_type = UART4_IRQn,
    #if defined(BSP_UART4_TX_USING_DMA) && defined(UART4_TX_DMA_INSTANCE)
        .dma_tx_request = UART4_TX_DMA_REQUEST,
        .dma_tx_handle = (void*)UART4_TX_DMA_INSTANCE,
    #else
        .dma_tx_handle = NULL,
    #endif
    #if defined(BSP_UART4_RX_USING_DMA) && defined(UART4_RX_DMA_INSTANCE)
        .dma_rx_request = UART4_RX_DMA_REQUEST,
        .dma_rx_handle = (void*)UART4_RX_DMA_INSTANCE,
    #else
        .dma_rx_handle = NULL,
    #endif
        .pin_af_handle = drv_pin_af_uart4,
    };
    HTD_DEV_REGISTER(uart4, HTD_SERIAL_DEV_IDENTIFY, uart_ctrl_handle, &m_uart_object[UART4_INDEX]);
#endif /* BSP_USING_UART4 */
#if defined(BSP_USING_UART5) && defined(UART5)
    void USART5_IRQHandler(void){gd32_uart_int_handle(&m_uart_object[UART5_INDEX]);}
    #if defined(BSP_UART5_RX_USING_DMA)
        void UART5_RX_DMA_IRQHandler(void){gd32_uart_rx_dma_int_handle(&m_uart_object[UART5_INDEX]);}
    #endif /*defined(BSP_UART5_RX_USING_DMA)*/
    #if defined(BSP_UART5_TX_USING_DMA)
        void UART5_TX_DMA_IRQHandler(void){gd32_uart_tx_dma_int_handle(&m_uart_object[UART5_INDEX]);}
    #endif /*defined(BSP_UART5_TX_USING_DMA)*/
    static const gd32_uart_config_t m_uart5_config = {
        .instance = UART5,
        .pin_tx =  PIN_NUM_GET(B, 13),
        .pin_rx = PIN_NUM_GET(B, 12),
        .irq_type = USART5_IRQn,
    #if defined(BSP_UART5_TX_USING_DMA) && defined(UART5_TX_DMA_INSTANCE)
        .dma_tx_request = UART5_TX_DMA_REQUEST,
        .dma_tx_handle = (void*)UART5_TX_DMA_INSTANCE,
    #else
        .dma_tx_handle = NULL,
    #endif
    #if defined(BSP_UART5_RX_USING_DMA) && defined(UART5_RX_DMA_INSTANCE)
        .dma_rx_request = UART5_RX_DMA_REQUEST,
        .dma_rx_handle = (void*)UART5_RX_DMA_INSTANCE,
    #else
        .dma_rx_handle = NULL,
    #endif
        .pin_af_handle = drv_pin_af_uart5,
    };
    HTD_DEV_REGISTER(uart5, HTD_SERIAL_DEV_IDENTIFY, uart_ctrl_handle, &m_uart_object[UART5_INDEX]);
#endif /* BSP_USING_UART5 */
#if defined(BSP_USING_UART6) && defined(UART6)
    void UART6_IRQHandler(void){gd32_uart_int_handle(&m_uart_object[UART6_INDEX]);}
    #if defined(BSP_UART6_RX_USING_DMA)
        void UART6_RX_DMA_IRQHandler(void){gd32_uart_rx_dma_int_handle(&m_uart_object[UART6_INDEX]);}
    #endif /*defined(BSP_UART6_RX_USING_DMA)*/
    #if defined(BSP_UART6_TX_USING_DMA)
        void UART6_TX_DMA_IRQHandler(void){gd32_uart_tx_dma_int_handle(&m_uart_object[UART6_INDEX]);}
    #endif /*defined(BSP_UART6_TX_USING_DMA)*/
    static const gd32_uart_config_t m_uart6_config = {
        .instance = UART6,
        .pin_tx =  PIN_NUM_GET(E, 8),
        .pin_rx = PIN_NUM_GET(E, 7),
        .irq_type = UART6_IRQn,
    #if defined(BSP_UART6_TX_USING_DMA) && defined(UART6_TX_DMA_INSTANCE)
        .dma_tx_request = UART6_TX_DMA_REQUEST,
        .dma_tx_handle = (void*)UART6_TX_DMA_INSTANCE,
    #else
        .dma_tx_handle = NULL,
    #endif
    #if defined(BSP_UART6_RX_USING_DMA) && defined(UART6_RX_DMA_INSTANCE)
        .dma_rx_request = UART6_RX_DMA_REQUEST,
        .dma_rx_handle = (void*)UART6_RX_DMA_INSTANCE,
    #else
        .dma_rx_handle = NULL,
    #endif
        .pin_af_handle = drv_pin_af_uart6,
    };
    HTD_DEV_REGISTER(uart6, HTD_SERIAL_DEV_IDENTIFY, uart_ctrl_handle, &m_uart_object[UART6_INDEX]);
#endif /* BSP_USING_UART6 */
#if defined(BSP_USING_UART7) && defined(UART7)
    void UART7_IRQHandler(void){gd32_uart_int_handle(&m_uart_object[UART7_INDEX]);}
    #if defined(BSP_UART7_RX_USING_DMA)
        void UART7_RX_DMA_IRQHandler(void){gd32_uart_rx_dma_int_handle(&m_uart_object[UART7_INDEX]);}
    #endif /*defined(BSP_UART7_RX_USING_DMA)*/
    #if defined(BSP_UART7_TX_USING_DMA)
        void UART7_TX_DMA_IRQHandler(void){gd32_uart_tx_dma_int_handle(&m_uart_object[UART7_INDEX]);}
    #endif /*defined(BSP_UART7_TX_USING_DMA)*/
    static const gd32_uart_config_t m_uart7_config = {
        .instance = UART7,
        .pin_tx =  PIN_NUM_GET(E, 1),
        .pin_rx = PIN_NUM_GET(E, 0),
        .irq_type = UART7_IRQn,
    #if defined(BSP_UART7_TX_USING_DMA) && defined(UART7_TX_DMA_INSTANCE)
        .dma_tx_request = UART7_TX_DMA_REQUEST,
        .dma_tx_handle = (void*)UART7_TX_DMA_INSTANCE,
    #else
        .dma_tx_handle = NULL,
    #endif
    #if defined(BSP_UART7_RX_USING_DMA) && defined(UART7_RX_DMA_INSTANCE)
        .dma_rx_request = UART7_RX_DMA_REQUEST,
        .dma_rx_handle = (void*)UART7_RX_DMA_INSTANCE,
    #else
        .dma_rx_handle = NULL,
    #endif
        .pin_af_handle = drv_pin_af_uart7,
    };
    HTD_DEV_REGISTER(uart7, HTD_SERIAL_DEV_IDENTIFY, uart_ctrl_handle, &m_uart_object[UART7_INDEX]);
#endif /* BSP_USING_UART7 */
#if defined(BSP_USING_UART8) && defined(UART8)
    void UART8_IRQHandler(void){gd32_uart_int_handle(&m_uart_object[UART8_INDEX]);}
    #if defined(BSP_UART8_RX_USING_DMA)
        void UART8_RX_DMA_IRQHandler(void){gd32_uart_rx_dma_int_handle(&m_uart_object[UART8_INDEX]);}
    #endif /*defined(BSP_UART8_RX_USING_DMA)*/
    #if defined(BSP_UART8_TX_USING_DMA)
        void UART8_TX_DMA_IRQHandler(void){gd32_uart_tx_dma_int_handle(&m_uart_object[UART8_INDEX]);}
    #endif /*defined(BSP_UART8_TX_USING_DMA)*/
    static const gd32_uart_config_t m_uart8_config = {
        .instance = UART8,
        .pin_tx =  PIN_NUM_GET(E, 1),
        .pin_rx = PIN_NUM_GET(E, 0),
        .irq_type = UART8_IRQn,
    #if defined(BSP_UART8_TX_USING_DMA) && defined(UART8_TX_DMA_INSTANCE)
        .dma_tx_request = UART8_TX_DMA_REQUEST,
        .dma_tx_handle = (void*)UART8_TX_DMA_INSTANCE,
    #else
        .dma_tx_handle = NULL,
    #endif
    #if defined(BSP_UART8_RX_USING_DMA) && defined(UART8_RX_DMA_INSTANCE)
        .dma_rx_request = UART8_RX_DMA_REQUEST,
        .dma_rx_handle = (void*)UART8_RX_DMA_INSTANCE,
    #else
        .dma_rx_handle = NULL,
    #endif
        .pin_af_handle = drv_pin_af_uart8,
    };
    HTD_DEV_REGISTER(uart8, HTD_SERIAL_DEV_IDENTIFY, uart_ctrl_handle, &m_uart_object[UART8_INDEX]);
#endif /* BSP_USING_UART8 */
#if defined(BSP_USING_UART9) && defined(UART9)
    void UART9_IRQHandler(void){gd32_uart_int_handle(&m_uart_object[UART9_INDEX]);}
    #if defined(BSP_UART9_RX_USING_DMA)
        void UART9_RX_DMA_IRQHandler(void){gd32_uart_rx_dma_int_handle(&m_uart_object[UART9_INDEX]);}
    #endif /*defined(BSP_UART9_RX_USING_DMA)*/
    #if defined(BSP_UART9_TX_USING_DMA)
        void UART9_TX_DMA_IRQHandler(void){gd32_uart_tx_dma_int_handle(&m_uart_object[UART9_INDEX]);}
    #endif /*defined(BSP_UART9_TX_USING_DMA)*/
    static const gd32_uart_config_t m_uart9_config = {
        .instance = UART9,
        .pin_tx =  PIN_NUM_GET(),
        .pin_rx = PIN_NUM_GET(),
        .irq_type = UART9_IRQn,
    #if defined(BSP_UART9_TX_USING_DMA) && defined(UART9_TX_DMA_INSTANCE)
        .dma_tx_request = UART9_TX_DMA_REQUEST,
        .dma_tx_handle = (void*)UART9_TX_DMA_INSTANCE,
    #else
        .dma_tx_handle = NULL,
    #endif
    #if defined(BSP_UART9_RX_USING_DMA)  && defined(UART9_RX_DMA_INSTANCE)
        .dma_rx_request = UART9_RX_DMA_REQUEST,
        .dma_rx_handle = (void*)UART9_RX_DMA_INSTANCE,
    #else
        .dma_rx_handle = NULL,
    #endif
        .pin_af_handle = drv_pin_af_uart9,
    };
    HTD_DEV_REGISTER(uart9, HTD_SERIAL_DEV_IDENTIFY, uart_ctrl_handle, &m_uart_object[UART9_INDEX]);
#endif /* BSP_USING_UART9 */


// @brief 初始化
static int32_t drv_uart_init(void)
{
    for (uint32_t i=0; i<ARRAY_COUNT(m_uart_object); ++i) {
        htd_memset(&m_uart_object[i], 0, sizeof(m_uart_object));

    #if defined(BSP_USING_UART0) && defined(UART0)
        if (i == UART0_INDEX) {
            m_uart_object[i].uart_config = &m_uart0_config;
        }
    #endif /*defined(BSP_USING_UART0) && defined(USART0)*/
    #if defined(BSP_USING_UART1) && defined(UART1)
        if (i == UART1_INDEX) {
            m_uart_object[i].uart_config = &m_uart1_config;
        }
    #endif /*defined(BSP_USING_UART1) && defined(USART1)*/
    #if defined(BSP_USING_UART2) && defined(UART2)
        if (i == UART2_INDEX) {
            m_uart_object[i].uart_config = &m_uart2_config;
        }
    #endif /*defined(BSP_USING_UART2) && defined(USART2)*/
    #if defined(BSP_USING_UART3) && defined(UART3)
        if (i == UART3_INDEX) {
            m_uart_object[i].uart_config = &m_uart3_config;
        }
    #endif /*defined(BSP_USING_UART3) && defined(USART3)*/
    #if defined(BSP_USING_UART4) && defined(UART4)
        if (i == UART4_INDEX) {
            m_uart_object[i].uart_config = &m_uart4_config;
        }
    #endif /*defined(BSP_USING_UART4) && defined(UART4)*/
    #if defined(BSP_USING_UART5) && defined(UART5)
        if (i == UART5_INDEX) {
            m_uart_object[i].uart_config = &m_uart5_config;
        }
    #endif /*defined(BSP_USING_UART5) && defined(UART5)*/
    #if defined(BSP_USING_UART6) && defined(UART6)
        if (i == UART6_INDEX) {
            m_uart_object[i].uart_config = &m_uart6_config;
        }
    #endif /*defined(BSP_USING_UART6) && defined(USART6)*/
    #if defined(BSP_USING_UART7) && defined(UART7)
        if (i == UART7_INDEX) {
            m_uart_object[i].uart_config = &m_uart7_config;
        }
    #endif /*defined(BSP_USING_UART7) && defined(UART7)*/
    #if defined(BSP_USING_UART8) && defined(UART8)
        if (i == UART8_INDEX) {
            m_uart_object[i].uart_config = &m_uart8_config;
        }
    #endif /*defined(BSP_USING_UART8) && defined(UART8)*/
    #if defined(BSP_USING_UART9) && defined(UART9)
        if (i == UART9_INDEX) {
            m_uart_object[i].uart_config = &m_uart9_config;
        }
    #endif /*defined(BSP_USING_UART9) && defined(UART9)*/
    }
    print_debug("drv uart init.");
    return 0;
}
DEVICE_INIT_FUNC_REGISTER(drv_uart_init);
#endif /**/
#endif /**/

