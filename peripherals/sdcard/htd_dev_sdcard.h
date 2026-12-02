// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_DEV_SDCARD_H_
#define _HTD_DEV_SDCARD_H_

#include <stdint.h>
#include <stdbool.h>
#include "htd_dev_sdio.h"

#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/



//////////////////////////////////////////////////////////////////////
#define SDCARD_CMD_CMD_NONE           0
#define SDCARD_CMD_CMD_SIZE_GET       2   // @uint32_t
#define SDCARD_CMD_CMD_WAKE_UP        4   // 
#define SDCARD_CMD_CMD_CLOSE          5
#define SDCARD_CMD_CMD_SHOW_INFO      6   // 
typedef uint32_t sdcard_cmd_t;

typedef dev_sdcard_info_t htd_sdcard_info_t;

typedef void* sdcard_handle_t;
typedef struct {
    const char* p_name;
    // 打开，返回 SD 卡操作句柄；失败返回 NULL
    sdcard_handle_t (*open_handle)(void);
    // 关闭
    int32_t (*close_handle)(sdcard_handle_t p_handle);
    // 写句柄
    int32_t (*write_handle)(sdcard_handle_t p_handle, uint32_t block_idx, const uint8_t* p_data, uint32_t block_count);
    // 读句柄
    int32_t (*read_handle)(sdcard_handle_t p_handle, uint32_t block_idx, uint8_t* p_data, uint32_t block_count);
    // 擦除句柄
    int32_t (*erase_handle)(sdcard_handle_t p_handle, uint32_t block_idx, uint32_t block_count);
    // 获取卡信息
    int32_t (*info_get_handle)(sdcard_handle_t p_handle, dev_sdcard_info_t* p_info);
} htd_dev_sdcard_t;


// @brief 注册设备
int32_t htd_dev_sdcard_register(const htd_dev_sdcard_t* p_dev);
// @brief 初始化
int32_t htd_dev_sdcard_init(void);
// @brief 判断是否已经插入
bool htd_dev_sdcard_is_plug_in(void);


// @brief 打开
sdcard_handle_t htd_dev_sdcard_open(void);
// @brief 关闭 
int32_t htd_dev_sdcard_close(sdcard_handle_t p_handle);
// @brief 读块数据
// @return 成功返回0，失败返回对应的错误码
int32_t htd_dev_sdcard_block_read(sdcard_handle_t p_handle, uint32_t block_idx, uint8_t* p_data, uint32_t block_count);
// @brief 写块数据
// @return 成功返回0，失败返回对应的错误码
int32_t htd_dev_sdcard_block_write(sdcard_handle_t p_handle, uint32_t block_idx, const uint8_t* p_data, uint32_t block_count);
// @brief 擦除
// @return 成功返回0，失败返回对应的错误码
int32_t htd_dev_sdcard_block_erase(sdcard_handle_t p_handle, uint32_t block_idx, uint32_t block_count);
// @brief 获取SD卡信息
int32_t htd_dev_sdcard_info_get(sdcard_handle_t p_handle, dev_sdcard_info_t* p_info);


#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_HTD_DEV_SDCARD_H_*/
