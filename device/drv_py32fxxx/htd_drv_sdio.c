// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.sdio"
#include "htd_drv_dma.h"
#include "htd_drv_clock.h"
#include "htd_drv_common.h"
#include "htd_device.h"


//////////////////////////////////////////////////////////////////////
#if defined(SDIO)
    #ifndef SDIO1
        #define SDIO1           SDIO
    #endif
#endif



#if defined(BSP_USING_SDIO1) || defined(BSP_USING_SDIO2)
//////////////////////////////////////////////////////////////////////
#define SDIO_BUSY_FLAG          0xffAA55AA
enum {
#if defined(BSP_USING_SDIO1) && defined(SDIO1)
    SDIO1_INDEX,
#endif
#if defined(BSP_USING_SDIO2) && defined(SDIO2)
    SDIO2_INDEX,
#endif
    SDIO_ENABLE_COUNT,
};

typedef struct {
    SDIO_TypeDef *instance;
    IRQn_Type irq_type;
    uint32_t dma_tx_request;
    uint32_t dma_rx_request; 
    void* dma_tx_handle;
    void* dma_rx_handle;
}py32_sdio_config_t;

typedef struct {
    DMA_HandleTypeDef dma_handle;
    py32_dma_ch_t dma_ch;
}py32_sdio_dma_info_t;

typedef struct {
    uint32_t is_busy;
    htd_sem_t *dma_sem;                         // 异步同步信号
    py32_sdio_dma_info_t* dma_tx_info;
    py32_sdio_dma_info_t* dma_rx_info;
}py32_sdio_info_t;

typedef struct {
    SD_HandleTypeDef handle;                    // 这个变量必须放在最前面
    sdio_handle_t* who;
    const py32_sdio_config_t* sdio_config;
    py32_sdio_info_t* p_info;
}sdio_object_t;
static sdio_object_t m_sdio_object[SDIO_ENABLE_COUNT];


// @brief 等待超时
static bool drv_sdio_waite_for_idle(sdio_object_t* p_object, uint32_t timeout_ms)
{
    uint32_t start_ms = htd_time_ms_get();
    while (p_object->p_info->is_busy) {
        if (htd_time_ms_diff(htd_time_ms_get(), start_ms) >= timeout_ms) {
            return false;
        }
        htd_delay_us(10);
    }
    return true;
}

// @brief 判断sdio是否为4个引脚
static bool drv_sdio_bus_is_4pin(pin_num_t pin_d0, pin_num_t pin_d1, pin_num_t pin_d2, pin_num_t pin_d3)
{
    if (pin_d0 == PIN_NUM_INVALID) {
        return false;
    }
    if (pin_d1 == PIN_NUM_INVALID) {
        return false;
    }
    if (pin_d2 == PIN_NUM_INVALID) {
        return false;
    }
    if (pin_d3 == PIN_NUM_INVALID) {
        return false;
    }
    return true;
}

// @brief 初始化 DMA
static void py32_sdio_dma_init(sdio_object_t *p_object)
{
    py32_sdio_dma_info_t* p_dma_info;
    py32_sdio_info_t* p_info = p_object->p_info;
    bool use_dma_sem = false;
    
    __HAL_RCC_SYSCFG_CLK_ENABLE();
    if (p_object->sdio_config->dma_rx_handle != NULL) {
        use_dma_sem = true;
        p_dma_info = (py32_sdio_dma_info_t*)htd_drv_malloc(sizeof(py32_sdio_dma_info_t));
        ASSERT(p_dma_info);
        htd_memset(p_dma_info, 0, sizeof(py32_sdio_dma_info_t));
        // 注册DMA
        drv_dma_ch_register(true, &p_dma_info->dma_ch, p_object->sdio_config->dma_rx_handle);
        // 使能时钟
        drv_clock_dma_enable(p_dma_info->dma_ch.instance, true);
        // 配置
        p_dma_info->dma_handle.Instance = p_dma_info->dma_ch.instance;
        p_dma_info->dma_handle.Init.Direction = DMA_PERIPH_TO_MEMORY;
        p_dma_info->dma_handle.Init.PeriphInc = DMA_PINC_DISABLE;
        p_dma_info->dma_handle.Init.MemInc = DMA_MINC_ENABLE;
        p_dma_info->dma_handle.Init.PeriphDataAlignment = DMA_PDATAALIGN_WORD;
        p_dma_info->dma_handle.Init.MemDataAlignment = DMA_MDATAALIGN_WORD;
        p_dma_info->dma_handle.Init.Mode = DMA_NORMAL;
        p_dma_info->dma_handle.Init.Priority = DMA_PRIORITY_HIGH;
        if (HAL_OK != HAL_DMA_Init(&p_dma_info->dma_handle)) {
            ASSERT(0);
        }
        // 关联
        p_object->handle.hdmarx = &p_dma_info->dma_handle;
        p_dma_info->dma_handle.Parent = &p_object->handle;
    #ifdef DMA_CHANNEL_MAP_END
        HAL_DMA_ChannelMap(&p_dma_info->dma_handle, p_object->sdio_config->dma_rx_request);
    #endif
        // 使能中断
        HAL_NVIC_SetPriority(p_dma_info->dma_ch.irqn, 3, 0);
        HAL_NVIC_EnableIRQ(p_dma_info->dma_ch.irqn);
        p_info->dma_rx_info = p_dma_info;
        print_debug("dma rx init finish");
    }
    
    if (p_object->sdio_config->dma_tx_handle != NULL) {
        use_dma_sem = true;
        p_dma_info = (py32_sdio_dma_info_t*)htd_drv_malloc(sizeof(py32_sdio_dma_info_t));
        ASSERT(p_dma_info);
        htd_memset(p_dma_info, 0, sizeof(py32_sdio_dma_info_t));
        // 注册DMA
        drv_dma_ch_register(true, &p_dma_info->dma_ch, p_object->sdio_config->dma_tx_handle);
        // 使能时钟
        drv_clock_dma_enable(p_dma_info->dma_ch.instance, true);
        // 配置
        p_dma_info->dma_handle.Instance = p_dma_info->dma_ch.instance;
        p_dma_info->dma_handle.Init.Direction = DMA_MEMORY_TO_PERIPH;
        p_dma_info->dma_handle.Init.PeriphInc = DMA_PINC_DISABLE;
        p_dma_info->dma_handle.Init.MemInc = DMA_MINC_ENABLE;
        p_dma_info->dma_handle.Init.PeriphDataAlignment = DMA_PDATAALIGN_WORD;
        p_dma_info->dma_handle.Init.MemDataAlignment = DMA_MDATAALIGN_WORD;
        p_dma_info->dma_handle.Init.Mode = DMA_NORMAL;
        p_dma_info->dma_handle.Init.Priority = DMA_PRIORITY_HIGH;
        if (HAL_OK != HAL_DMA_Init(&p_dma_info->dma_handle)) {
            ASSERT(0);
        }
        // 关联
        p_object->handle.hdmatx = &p_dma_info->dma_handle;
        p_dma_info->dma_handle.Parent = &p_object->handle;
    #ifdef DMA_CHANNEL_MAP_END
        HAL_DMA_ChannelMap(&p_dma_info->dma_handle, p_object->sdio_config->dma_tx_request);
    #endif
        // 使能中断
        HAL_NVIC_SetPriority(p_dma_info->dma_ch.irqn, 3, 0);
        HAL_NVIC_EnableIRQ(p_dma_info->dma_ch.irqn);
        p_info->dma_tx_info = p_dma_info;
        print_debug("dma tx init finish");
    }
    
    // 创建信号量
    if (use_dma_sem) {
        p_info->dma_sem  = htd_sem_create(p_object->who->p_dev->p_name, 0, 1);
        ASSERT(p_info->dma_sem);
    }
}

// @brief 去初始化dma
static int32_t py32_sdio_dma_uninit(sdio_object_t *p_object)
{
    py32_sdio_dma_info_t* p_dma_info;
    py32_sdio_info_t* p_info = p_object->p_info;
    if (p_object->sdio_config->dma_rx_handle != NULL) {
        p_dma_info = p_info->dma_rx_info;
        HAL_NVIC_DisableIRQ(p_dma_info->dma_ch.irqn);
        HAL_NVIC_ClearPendingIRQ(p_dma_info->dma_ch.irqn);
        // 去初始化
        if (HAL_DMA_DeInit(&p_dma_info->dma_handle) != HAL_OK) {
            ASSERT(0);
        }
        drv_clock_dma_enable(p_dma_info->dma_ch.instance, false);
        // 注销dma通道
        drv_dma_ch_unregister(p_object->sdio_config->dma_rx_handle);
    }
    if (p_object->sdio_config->dma_tx_handle != NULL) {
        p_dma_info = p_info->dma_tx_info;
        HAL_NVIC_DisableIRQ(p_dma_info->dma_ch.irqn);
        HAL_NVIC_ClearPendingIRQ(p_dma_info->dma_ch.irqn);
        // 去初始化
        if (HAL_DMA_DeInit(&p_dma_info->dma_handle) != HAL_OK) {
            ASSERT(0);
        }
        drv_clock_dma_enable(p_dma_info->dma_ch.instance, false);
        // 注销dma通道
        drv_dma_ch_unregister(p_object->sdio_config->dma_tx_handle);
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

// @brief 打开
static int32_t drv_sdio_open(sdio_handle_t *p_handle)
{
    ASSERT(p_handle != NULL);
    
    // 创建锁
    sdio_object_t* p_object = (sdio_object_t*)p_handle->p_dev->p_object;
    if (p_object->who) {
        print_error("SD is opened.");
        return -ERROR_CODE_BUSY;
    }
    p_object->who = p_handle;
 
    // 使能时钟
    drv_clock_sdio_enable(p_object->sdio_config->instance, true);
    // 配置引脚
    drv_pin_af_sdio(p_handle->pin_cmd, p_handle->pin_sck, p_handle->pin_d0, p_handle->pin_d1, p_handle->pin_d2, p_handle->pin_d3);
    // 初始化 SDIO
    SD_HandleTypeDef *sd_handle = &p_object->handle;
    htd_memset(sd_handle, 0, sizeof(SD_HandleTypeDef));
    sd_handle->Instance = p_object->sdio_config->instance;
    sd_handle->Init.ClockSel = SDIO_CLOCK_OFFSET_180C;
    sd_handle->Init.ClockDiv = 0x02;
    sd_handle->Init.ClockPowerSave  = SDIO_CLOCK_POWER_SAVE_DISABLE;
    sd_handle->Init.BusWide = SDIO_BUS_WIDE_1B;
    sd_handle->Init.PreSampling = SDIO_PRE_SAMPLING_ENABLE;
    sd_handle->Init.PreSamplingClockSel = SDIO_PRE_SAMPLING_CLOCK_OFFSET_270C;
    if (HAL_SD_Init(sd_handle) != HAL_SD_ERROR_NONE) {
        drv_clock_sdio_enable(p_object->sdio_config->instance, false);
        p_object->who = NULL;
        print_error("sdio init failed.");
        return -ERROR_CODE_FAILED;
    }
    print_debug("sdio init success.");
    //htd_delay_ms(10);

    // 配置总线数量
    if (drv_sdio_bus_is_4pin(p_handle->pin_d0, p_handle->pin_d1, p_handle->pin_d2, p_handle->pin_d3)) {
        if (HAL_SD_ConfigWideBusOperation(sd_handle, SDIO_BUS_WIDE_4B) != HAL_OK) {
            print_error("set sdio 4bus failed.");
            ASSERT(0);
            return -ERROR_CODE_FAILED;
        }
    }

    p_object->p_info = (py32_sdio_info_t*)htd_drv_malloc(sizeof(py32_sdio_info_t));
    ASSERT(p_object->p_info);
    htd_memset(p_object->p_info, 0, sizeof(py32_sdio_info_t));
    
    // 初始化DMA
    py32_sdio_dma_init(p_object);

    // 使能中断
    __HAL_SD_ENABLE_GLOBAL_IT(&p_object->handle);
    HAL_NVIC_SetPriority(p_object->sdio_config->irq_type, 3, 0);
    HAL_NVIC_EnableIRQ(p_object->sdio_config->irq_type);
    return ERROR_CODE_SUCCESS;
}

// @brief 关闭
static int32_t drv_sdio_close(sdio_handle_t *p_handle)
{
    sdio_object_t* p_object = (sdio_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }

    drv_sdio_waite_for_idle(p_object, 3000);
    py32_sdio_dma_uninit(p_object);
    HAL_SD_DeInit(&p_object->handle);
    __HAL_SD_DISABLE_GLOBAL_IT(&p_object->handle);
    __HAL_SD_CLEAR_FLAG(&p_object->handle, SDIO_STATIC_FLAGS);
    HAL_NVIC_DisableIRQ(p_object->sdio_config->irq_type);
    HAL_NVIC_ClearPendingIRQ(p_object->sdio_config->irq_type);
    // 禁用时钟
    drv_clock_sdio_enable(p_object->sdio_config->instance, false);
    p_object->who = NULL;
    htd_drv_free(p_object->p_info);
    p_object->p_info = NULL;
    return ERROR_CODE_SUCCESS;
}

// @brief 读数据
static int32_t drv_sdio_read(sdio_handle_t* p_handle, uint32_t block_idx, uint8_t* p_rbuff, uint32_t block_count)
{
    ASSERT(p_rbuff);
    ASSERT(block_count > 0);
    
    sdio_object_t* p_object = (sdio_object_t*)p_handle->p_dev->p_object;
    if (!drv_sdio_waite_for_idle(p_object, 3000)) {
        return -ERROR_CODE_TIMEOUT;
    }
    p_object->p_info->is_busy = SDIO_BUSY_FLAG;

    int32_t ret;
    if (p_object->sdio_config->dma_rx_handle == NULL) {
        ret = HAL_SD_ReadBlocks(&p_object->handle, p_rbuff, block_idx, block_count, 3000);
        if (HAL_OK != ret) {
            p_object->p_info->is_busy = 0;
            print_error("read blocks failed. ret=%d, block_count=%u, block_idx=0x%08x", ret, block_count, block_idx);
            return -(ERROR_CODE_FAILED);
        }
        while((HAL_SD_GetState(&p_object->handle) != HAL_SD_STATE_READY) || (HAL_SD_GetCardState(&p_object->handle) != HAL_SD_CARD_TRANSFER));
        p_object->p_info->is_busy = 0;
        return ERROR_CODE_SUCCESS;
    }
    
    // DMA 接收
    uint8_t* p_data = p_rbuff;
    htd_sem_reset(p_object->p_info->dma_sem);
    ret = HAL_SD_ReadBlocks_DMA(&p_object->handle, p_data, block_idx, block_count);
    if (ret != HAL_OK) {
        p_object->p_info->is_busy = 0;
        print_error("read blocks dma failed. ret=%d, block_count=%u, block_idx=0x%08x", ret, block_count, block_idx);
        return -(ERROR_CODE_FAILED);
    }
    //print_debug("read dma finish");
    
    // 等待接收完成
    if (false == htd_sem_take(p_object->p_info->dma_sem, 3000)) {
        p_object->p_info->is_busy = 0;
        print_error("waite read timeout.");
        return -ERROR_CODE_TIMEOUT;
    }
    while((HAL_SD_GetState(&p_object->handle) != HAL_SD_STATE_READY) || (HAL_SD_GetCardState(&p_object->handle) != HAL_SD_CARD_TRANSFER));
    
    p_object->p_info->is_busy = 0;
    return ERROR_CODE_SUCCESS;
}

// @brief 写数据
static int32_t drv_sdio_write(sdio_handle_t* p_handle, uint32_t block_idx, const uint8_t* p_wbuff, uint32_t block_count)
{
    ASSERT(p_wbuff);
    ASSERT(block_count > 0);
    
    sdio_object_t* p_object = (sdio_object_t*)p_handle->p_dev->p_object;
    if (!drv_sdio_waite_for_idle(p_object, 3000)) {
        return -ERROR_CODE_TIMEOUT;
    }
    p_object->p_info->is_busy = SDIO_BUSY_FLAG;

    int32_t ret;
    if (p_object->sdio_config->dma_tx_handle == NULL) {
        ret = HAL_SD_WriteBlocks(&p_object->handle, (uint8_t*)p_wbuff, block_idx, block_count, 3000);
        if (HAL_OK != ret) {
            p_object->p_info->is_busy = 0;
            print_error("write blocks failed. ret=%d, block_count=%u, block_idx=0x%08x", ret, block_count, block_idx);
            return -(ERROR_CODE_FAILED);
        }
        while((HAL_SD_GetState(&p_object->handle) != HAL_SD_STATE_READY) || (HAL_SD_GetCardState(&p_object->handle) != HAL_SD_CARD_TRANSFER));
        p_object->p_info->is_busy = 0;
        return ERROR_CODE_SUCCESS;
    }
    
    // DMA 发送
    uint8_t* p_data = (uint8_t*)p_wbuff;
    htd_sem_reset(p_object->p_info->dma_sem);
    ret = HAL_SD_WriteBlocks_DMA(&p_object->handle, p_data, block_idx, block_count);
    if (ret != HAL_OK) {
        p_object->p_info->is_busy = 0;
        print_error("write blocks dma failed. ret=%d, block_count=%u, block_idx=0x%08x, %p", ret, block_count, block_idx, p_data);
        return -(ERROR_CODE_FAILED);
    }
    //print_debug("write dma finish");
    
    // 等待接收完成
    if (false == htd_sem_take(p_object->p_info->dma_sem, 3000)) {
        p_object->p_info->is_busy = 0;
        print_error("waite write timeout.");
        return -ERROR_CODE_TIMEOUT;
    }
    while((HAL_SD_GetState(&p_object->handle) != HAL_SD_STATE_READY) || (HAL_SD_GetCardState(&p_object->handle) != HAL_SD_CARD_TRANSFER));
    p_object->p_info->is_busy = 0;
    return ERROR_CODE_SUCCESS;
}

// @brief 擦除数据
static int32_t drv_sdio_erase(sdio_handle_t* p_handle, htd_sdio_erase_param_t* p_param)
{
    uint32_t block_idx_end;
    sdio_object_t* p_object = (sdio_object_t*)p_handle->p_dev->p_object;
    if (!drv_sdio_waite_for_idle(p_object, 3000)) {
        return -ERROR_CODE_TIMEOUT;
    }

    HAL_SD_CardInfoTypeDef card_info;
    HAL_SD_GetCardInfo(&p_object->handle, &card_info);
    p_object->p_info->is_busy = SDIO_BUSY_FLAG;
    block_idx_end = p_param->block_idx + p_param->block_count - 1;
    HAL_SD_Erase(&p_object->handle, p_param->block_idx, block_idx_end);
    while((HAL_SD_GetState(&p_object->handle) != HAL_SD_STATE_READY) || (HAL_SD_GetCardState(&p_object->handle) != HAL_SD_CARD_TRANSFER));
    p_object->p_info->is_busy = 0;
    return ERROR_CODE_SUCCESS;
}

// @brief 获取信息
static int32_t drv_sdio_info_get(sdio_handle_t* p_handle, dev_sdcard_info_t* p_info)
{
    sdio_object_t* p_object = (sdio_object_t*)p_handle->p_dev->p_object;
    HAL_SD_CardInfoTypeDef card_info;
    HAL_SD_GetCardInfo(&p_object->handle, &card_info);
    p_info->card_type = card_info.CardType;
    p_info->card_version = card_info.CardVersion;
    p_info->card_class = card_info.Class;
    p_info->rel_card_addr = card_info.RelCardAdd;
    p_info->block_count = card_info.LogBlockNbr;
    p_info->block_size = card_info.LogBlockSize;
    return ERROR_CODE_SUCCESS;
}

// @brief 控制句柄
static int32_t drv_sdio_ctrl(void* handle, uint32_t cmd, void* p_param, uint32_t param_len)
{
    sdio_handle_t* p_handle = (sdio_handle_t*)handle;
    if (cmd == HTD_SDIO_CMD_OPEN) {
        return drv_sdio_open(p_handle);
    } else if (cmd == HTD_SDIO_CMD_CLOSE) {
        return drv_sdio_close(p_handle);
    } else if (cmd == HTD_SDIO_CMD_READ) {
        htd_sdio_xfer_t* p_xfer = (htd_sdio_xfer_t*)p_param;
        return drv_sdio_read(p_handle, p_xfer->block_idx, p_xfer->p_data, p_xfer->block_count);
    } else if (cmd == HTD_SDIO_CMD_WRITE) {
        htd_sdio_xfer_t* p_xfer = (htd_sdio_xfer_t*)p_param;
        return drv_sdio_write(p_handle, p_xfer->block_idx, p_xfer->p_data, p_xfer->block_count);
    } else if (cmd == HTD_SDIO_CMD_ERASE) {
        return drv_sdio_erase(p_handle, (htd_sdio_erase_param_t*)p_param);
    } else if (cmd == HTD_SDIO_CMD_INFO_GET) {
        return drv_sdio_info_get(p_handle, (dev_sdcard_info_t*)p_param);
    } else {
        return (-ERROR_CODE_NOT_SUPPORTED);
    }
}

// @brief 发送完成回调
void HAL_SD_TxCpltCallback(SD_HandleTypeDef *hsd)
{
    sdio_object_t* p_object = (sdio_object_t*)hsd;
    if (p_object->p_info->is_busy) {
        htd_sem_give_fisr(p_object->p_info->dma_sem);
    }
}

// @brief 接收完成回调
void HAL_SD_RxCpltCallback(SD_HandleTypeDef *hsd) 
{
    sdio_object_t* p_object = (sdio_object_t*)hsd;
    if (p_object->p_info->is_busy) {
        htd_sem_give_fisr(p_object->p_info->dma_sem);
    }
}

// @brief 错误回调
void HAL_SD_ErrorCallback(SD_HandleTypeDef *hsd)
{
    print_error("error. err_code=%u", HAL_SD_GetError(hsd));
}

// @brief 
void HAL_SD_AbortCallback(SD_HandleTypeDef *hsd)
{
    print_error("abort");
    HAL_SD_Abort(hsd);
}



//////////////////////////////////////////////////////////////////////
#if defined(BSP_USING_SDIO1) && defined(SDIO1)
    void SDIO_IRQHandler(void){HAL_SD_IRQHandler(&m_sdio_object[SDIO1_INDEX].handle);}
    #if defined(BSP_SDIO1_USING_DMA)
        void SDIO_RX_DMA_IRQHandler(void){HAL_DMA_IRQHandler(&m_sdio_object[SDIO1_INDEX].p_info->dma_rx_info->dma_handle);}
        void SDIO_TX_DMA_IRQHandler(void){HAL_DMA_IRQHandler(&m_sdio_object[SDIO1_INDEX].p_info->dma_tx_info->dma_handle);}
    #endif 
    const static py32_sdio_config_t m_sdio1_config = {
        .instance = SDIO1,
        .irq_type = SDIO_IRQn,
    #if defined(BSP_SDIO1_USING_DMA)
        .dma_tx_request = DMA_CHANNEL_MAP_SDIO,
        .dma_tx_handle = SDIO_TX_DMA_IRQHandler,
    #else
        .dma_tx_handle = NULL,
    #endif 
    #if defined(BSP_SDIO1_USING_DMA)
        .dma_rx_request = DMA_CHANNEL_MAP_SDIO,
        .dma_rx_handle = SDIO_RX_DMA_IRQHandler,
    #else
        .dma_rx_handle = NULL,
    #endif 
    };
    HTD_DEV_REGISTER(sdio1, HTD_SDIO_DEV_IDENTIFY, drv_sdio_ctrl, &m_sdio_object[SDIO1_INDEX]);
#endif

// @brief 初始化
static int32_t drv_sdio_init(void)
{
    for (uint32_t i=0; i<ARRAY_COUNT(m_sdio_object); ++i) {
        htd_memset(&m_sdio_object[i], 0, sizeof(sdio_object_t));
    #if defined(BSP_USING_SDIO1) && defined(SDIO1)
        if (i == SDIO1_INDEX) {
            m_sdio_object[i].sdio_config = &m_sdio1_config;
        }
    #endif 
    }
    return 0;
}
DEVICE_INIT_FUNC_REGISTER(drv_sdio_init);
#endif 


