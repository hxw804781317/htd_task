// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL       4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "sdcard.sdio"
#include "htd_device.h"
#include "htd_dev_sdcard.h"


#if defined(HTD_SDCARD_USING_SDIO) && defined(HTD_USING_SDCARD)
//////////////////////////////////////////////////////////////////////
// @brief 打开
static sdcard_handle_t drv_sdcard_sdio_open(void)
{ 
    sdio_user_config_t sdio_user_config;
    sdio_user_config.pin_cmd = HTD_SDCARD_PIN_CMD;
    sdio_user_config.pin_sck = HTD_SDCARD_PIN_SCK;
    sdio_user_config.pin_d0 = HTD_SDCARD_PIN_D0;
    sdio_user_config.pin_d1 = HTD_SDCARD_PIN_D1;
    sdio_user_config.pin_d2 = HTD_SDCARD_PIN_D2;
    sdio_user_config.pin_d3 = HTD_SDCARD_PIN_D3;
    return (sdcard_handle_t)htd_dev_sdio_open(HTD_SDCARD_BUS_NAME, &sdio_user_config);
}

// @brief 关闭 
static int32_t drv_sdcard_sdio_close(sdcard_handle_t p_handle)
{
    return htd_dev_sdio_close((sdio_handle_t*)p_handle);
}

// @brief 读块数据
// @return 成功返回0，失败返回对应的错误码
static int32_t drv_sdcard_sdio_block_read(sdcard_handle_t p_handle, uint32_t block_idx, uint8_t* p_data, uint32_t block_count)
{
    return htd_dev_sdio_block_read((sdio_handle_t*)p_handle, block_idx, p_data, block_count);
}

// @brief 写块数据
// @return 成功返回0，失败返回对应的错误码
static int32_t drv_sdcard_sdio_block_write(sdcard_handle_t p_handle, uint32_t block_idx, const uint8_t* p_data, uint32_t block_count)
{
    return htd_dev_sdio_block_write((sdio_handle_t*)p_handle, block_idx, p_data, block_count);
}

// @brief 擦除
// @return 成功返回0，失败返回对应的错误码
static int32_t drv_sdcard_sdio_block_erase(sdcard_handle_t p_handle, uint32_t block_idx, uint32_t block_count)
{
    return htd_dev_sdio_block_erase((sdio_handle_t*)p_handle, block_idx, block_count);
}

// @brief 获取SD卡信息
static int32_t drv_sdcard_sdio_info_get(sdcard_handle_t p_handle, dev_sdcard_info_t* p_info)
{
    return htd_dev_sdio_info_get((sdio_handle_t*)p_handle, p_info);
}

// @brief 注册到上层应用中
static int32_t drv_sdcard_sdio_register(void)
{
    static const htd_dev_sdcard_t m_sdcard_sdio = {
        .p_name = "sdcard.sdio",
        .open_handle = drv_sdcard_sdio_open,
        .close_handle = drv_sdcard_sdio_close,
        .read_handle = drv_sdcard_sdio_block_read,
        .write_handle = drv_sdcard_sdio_block_write,
        .erase_handle = drv_sdcard_sdio_block_erase,
        .info_get_handle = drv_sdcard_sdio_info_get,
    };
    return htd_dev_sdcard_register(&m_sdcard_sdio);
}
DEVICE_INIT_FUNC_REGISTER(drv_sdcard_sdio_register);
#endif


