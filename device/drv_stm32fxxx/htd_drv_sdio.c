// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   1       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.sdio"
#include "htd_device.h"
#include "htd_drv_common.h"
#include "htd_drv_gpio.h"

// STM32 里 SD 控制器有两种命名：F1/F2/F4 叫 SDIO，F7 叫 SDMMC1
#if defined(SDIO)
    #define STM32_SDIO_INSTANCE         SDIO
    #define STM32_SDIO_IRQN_KEEP        SDIO_IRQn
    #define STM32_SDIO_CLK_ENABLE()     __HAL_RCC_SDIO_CLK_ENABLE()
    #define STM32_SDIO_CLK_DISABLE()    __HAL_RCC_SDIO_CLK_DISABLE()
#elif defined(SDMMC1)
    #define STM32_SDIO_INSTANCE         SDMMC1
    #define STM32_SDIO_IRQN_KEEP        SDMMC1_IRQn
    #define STM32_SDIO_CLK_ENABLE()     __HAL_RCC_SDMMC1_CLK_ENABLE()
    #define STM32_SDIO_CLK_DISABLE()    __HAL_RCC_SDMMC1_CLK_DISABLE()
#endif

#undef STM32_SDIO_INSTANCE

#if defined(SOC_SERIES_STM32F7)
// F7 的 SDMMC 是 v2 控制器：SD_InitTypeDef 与 SDIO_* 常量在当前 SDK 的 hal_sd.h 里没有提供，
// 寄存器布局也与 SDIO v1 不同。这里注册一个明确返回 NOT_SUPPORTED 的设备，
// 避免上层把"设备存在"误当成"可以读写"；需要 F7 支持时请补 SDMMC 专用实现。
static int32_t drv_sdio_ctrl_f7(void* handle, uint32_t cmd, void* p_param, uint32_t param_len)
{
    (void)handle;
    (void)p_param;
    (void)param_len;
    print_error("SDMMC on F7 is not supported yet. cmd=%d", cmd);
    return (-ERROR_CODE_NOT_SUPPORTED);
}
HTD_DEV_REGISTER(sdio1, HTD_SDIO_DEV_IDENTIFY, drv_sdio_ctrl_f7, NULL);

static int32_t drv_sdio_init(void)
{
    return ERROR_CODE_SUCCESS;
}
DEVICE_INIT_FUNC_REGISTER(drv_sdio_init);

#else /* SOC_SERIES_STM32F7 */

#if defined(BSP_USING_SDIO1) && defined(STM32_SDIO_INSTANCE)
//////////////////////////////////////////////////////////////////////
#define SDIO_OBJECT_COUNT               1
#define SDIO_BUSY_FLAG                  0xffAA55AA

typedef struct {
    SD_HandleTypeDef* instance;
} stm32_sdio_config_t;

typedef struct {
    SD_HandleTypeDef handle;            // 必须放在最前面
    sdio_handle_t* who;
    const stm32_sdio_config_t* p_config;
    uint32_t is_busy;
} stm32_sdio_object_t;
static stm32_sdio_object_t m_sdio_object[SDIO_OBJECT_COUNT];


//////////////////////////////////////////////////////////////////////
// @brief 判断是不是 4 线
static bool drv_sdio_bus_is_4pin(pin_num_t pin_d0, pin_num_t pin_d1, pin_num_t pin_d2, pin_num_t pin_d3)
{
    if (pin_d0 == PIN_NUM_INVALID || pin_d1 == PIN_NUM_INVALID ||
        pin_d2 == PIN_NUM_INVALID || pin_d3 == PIN_NUM_INVALID) {
        return false;
    }
    return true;
}

// @brief 等待卡回到传输态
static int32_t drv_sdio_wait_ready(stm32_sdio_object_t* p_object, uint32_t timeout_ms)
{
    uint32_t start_ms = htd_time_ms_get();
    while ((HAL_SD_GetState(&p_object->handle) != HAL_SD_STATE_READY) ||
           (HAL_SD_GetCardState(&p_object->handle) != HAL_SD_CARD_TRANSFER)) {
        if (htd_time_ms_diff(htd_time_ms_get(), start_ms) >= timeout_ms) {
            print_error("sdio wait ready timeout.");
            return (-ERROR_CODE_TIMEOUT);
        }
        htd_delay_us(10);
    }
    return ERROR_CODE_SUCCESS;
}

// @brief 打开
static int32_t drv_sdio_open(sdio_handle_t *p_handle)
{
    ASSERT(p_handle != NULL);

    stm32_sdio_object_t* p_object = (stm32_sdio_object_t*)p_handle->p_dev->p_object;
    if (p_object->who) {
        print_error("SD is opened.");
        return (-ERROR_CODE_BUSY);
    }

    // 使能时钟 + 引脚复用
    STM32_SDIO_CLK_ENABLE();
    drv_pin_af_sdio(p_handle->pin_cmd, p_handle->pin_sck, p_handle->pin_d0,
                    p_handle->pin_d1, p_handle->pin_d2, p_handle->pin_d3);

    SD_HandleTypeDef* hsd = &p_object->handle;
    htd_memset(hsd, 0, sizeof(SD_HandleTypeDef));
    hsd->Instance = p_object->p_config->instance;
    hsd->Init.ClockEdge = SDIO_CLOCK_EDGE_RISING;
    hsd->Init.ClockBypass = SDIO_CLOCK_BYPASS_DISABLE;
    hsd->Init.ClockPowerSave = SDIO_CLOCK_POWER_SAVE_DISABLE;
    hsd->Init.BusWide = SDIO_BUS_WIDE_1B;
    hsd->Init.HardwareFlowControl = SDIO_HARDWARE_FLOW_CONTROL_DISABLE;
    hsd->Init.ClockDiv = 2;             // SDIOCLK/(2+2) = 12MHz，先保守一点
    if (HAL_SD_Init(hsd) != HAL_SD_ERROR_NONE) {
        STM32_SDIO_CLK_DISABLE();
        print_error("sdio init failed.");
        return (-ERROR_CODE_FAILED);
    }

    // 4 线模式
    if (drv_sdio_bus_is_4pin(p_handle->pin_d0, p_handle->pin_d1, p_handle->pin_d2, p_handle->pin_d3)) {
        if (HAL_SD_ConfigWideBusOperation(hsd, SDIO_BUS_WIDE_4B) != HAL_OK) {
            print_error("set sdio 4bus failed.");
            HAL_SD_DeInit(hsd);
            STM32_SDIO_CLK_DISABLE();
            return (-ERROR_CODE_FAILED);
        }
    }

    p_object->is_busy = 0;
    p_object->who = p_handle;
    print_debug("sdio open success.");
    return ERROR_CODE_SUCCESS;
}

// @brief 关闭
static int32_t drv_sdio_close(sdio_handle_t *p_handle)
{
    stm32_sdio_object_t* p_object = (stm32_sdio_object_t*)p_handle->p_dev->p_object;
    if (p_object->who != p_handle) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    HAL_SD_DeInit(&p_object->handle);
    STM32_SDIO_CLK_DISABLE();
    p_object->who = NULL;
    p_object->is_busy = 0;
    return ERROR_CODE_SUCCESS;
}

// @brief 读数据
static int32_t drv_sdio_read(sdio_handle_t* p_handle, uint32_t block_idx, uint8_t* p_rbuff, uint32_t block_count)
{
    ASSERT(p_rbuff);
    ASSERT(block_count > 0);

    stm32_sdio_object_t* p_object = (stm32_sdio_object_t*)p_handle->p_dev->p_object;
    if (p_object->is_busy) {
        return (-ERROR_CODE_BUSY);
    }
    p_object->is_busy = SDIO_BUSY_FLAG;

    int32_t ret = ERROR_CODE_SUCCESS;
    if (HAL_SD_ReadBlocks(&p_object->handle, p_rbuff, block_idx, block_count, 3000) != HAL_OK) {
        print_error("read blocks failed. count=%u, block=0x%08x", block_count, block_idx);
        ret = (-ERROR_CODE_FAILED);
    } else if (drv_sdio_wait_ready(p_object, 3000) != ERROR_CODE_SUCCESS) {
        ret = (-ERROR_CODE_TIMEOUT);
    }
    p_object->is_busy = 0;
    return ret;
}

// @brief 写数据
static int32_t drv_sdio_write(sdio_handle_t* p_handle, uint32_t block_idx, const uint8_t* p_wbuff, uint32_t block_count)
{
    ASSERT(p_wbuff);
    ASSERT(block_count > 0);

    stm32_sdio_object_t* p_object = (stm32_sdio_object_t*)p_handle->p_dev->p_object;
    if (p_object->is_busy) {
        return (-ERROR_CODE_BUSY);
    }
    p_object->is_busy = SDIO_BUSY_FLAG;

    int32_t ret = ERROR_CODE_SUCCESS;
    if (HAL_SD_WriteBlocks(&p_object->handle, (uint8_t*)p_wbuff, block_idx, block_count, 3000) != HAL_OK) {
        print_error("write blocks failed. count=%u, block=0x%08x", block_count, block_idx);
        ret = (-ERROR_CODE_FAILED);
    } else if (drv_sdio_wait_ready(p_object, 3000) != ERROR_CODE_SUCCESS) {
        ret = (-ERROR_CODE_TIMEOUT);
    }
    p_object->is_busy = 0;
    return ret;
}

// @brief 擦除
static int32_t drv_sdio_erase(sdio_handle_t* p_handle, htd_sdio_erase_param_t* p_param)
{
    stm32_sdio_object_t* p_object = (stm32_sdio_object_t*)p_handle->p_dev->p_object;
    if (p_param->block_count == 0) {
        return (-ERROR_CODE_INVALID_PARAM);
    }
    if (p_object->is_busy) {
        return (-ERROR_CODE_BUSY);
    }
    p_object->is_busy = SDIO_BUSY_FLAG;

    uint32_t block_idx_end = p_param->block_idx + p_param->block_count - 1;
    int32_t ret = ERROR_CODE_SUCCESS;
    if (HAL_SD_Erase(&p_object->handle, p_param->block_idx, block_idx_end) != HAL_OK) {
        print_error("erase failed. %u..%u", p_param->block_idx, block_idx_end);
        ret = (-ERROR_CODE_FAILED);
    } else if (drv_sdio_wait_ready(p_object, 5000) != ERROR_CODE_SUCCESS) {
        ret = (-ERROR_CODE_TIMEOUT);
    }
    p_object->is_busy = 0;
    return ret;
}

// @brief 获取卡信息
static int32_t drv_sdio_info_get(sdio_handle_t* p_handle, dev_sdcard_info_t* p_info)
{
    stm32_sdio_object_t* p_object = (stm32_sdio_object_t*)p_handle->p_dev->p_object;
    HAL_SD_CardInfoTypeDef card_info;
    htd_memset(&card_info, 0, sizeof(card_info));
    if (HAL_SD_GetCardInfo(&p_object->handle, &card_info) != HAL_OK) {
        return (-ERROR_CODE_FAILED);
    }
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
    }
    if (cmd == HTD_SDIO_CMD_CLOSE) {
        return drv_sdio_close(p_handle);
    }
    if (cmd == HTD_SDIO_CMD_READ) {
        htd_sdio_xfer_t* p_xfer = (htd_sdio_xfer_t*)p_param;
        return drv_sdio_read(p_handle, p_xfer->block_idx, p_xfer->p_data, p_xfer->block_count);
    }
    if (cmd == HTD_SDIO_CMD_WRITE) {
        htd_sdio_xfer_t* p_xfer = (htd_sdio_xfer_t*)p_param;
        return drv_sdio_write(p_handle, p_xfer->block_idx, p_xfer->p_data, p_xfer->block_count);
    }
    if (cmd == HTD_SDIO_CMD_ERASE) {
        return drv_sdio_erase(p_handle, (htd_sdio_erase_param_t*)p_param);
    }
    if (cmd == HTD_SDIO_CMD_INFO_GET) {
        return drv_sdio_info_get(p_handle, (dev_sdcard_info_t*)p_param);
    }
    return (-ERROR_CODE_NOT_SUPPORTED);
}

//////////////////////////////////////////////////////////////////////
static const stm32_sdio_config_t m_sdio1_config = {
    .instance = STM32_SDIO_INSTANCE,
};
HTD_DEV_REGISTER(sdio1, HTD_SDIO_DEV_IDENTIFY, drv_sdio_ctrl, &m_sdio_object[0]);

// @brief 初始化
static int32_t drv_sdio_init(void)
{
    htd_memset(m_sdio_object, 0, sizeof(m_sdio_object));
    m_sdio_object[0].p_config = &m_sdio1_config;
    return ERROR_CODE_SUCCESS;
}
DEVICE_INIT_FUNC_REGISTER(drv_sdio_init);

#endif /* BSP_USING_SDIO1 */

#endif /* SOC_SERIES_STM32F7 */
