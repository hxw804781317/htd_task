// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_FLASH_LOG_H_
#define _HTD_FLASH_LOG_H_

#include "htd_flash_common.h"

#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/


// ring buffer 结构，不断写入会覆盖最先写入的
typedef struct {
    uint32_t rpos;
    uint32_t wpos;
    uint32_t pidx;              // 最后的页序列号
    flash_handle_t flash;
    void* lock;
} flashlog_t;


// @brief 创建
flashlog_t* htd_flashlog_create(uint32_t start_addr, uint32_t len);
// @brief 销毁
int32_t htd_flashlog_destroy(flashlog_t* p_flog);
// @brief 写入数据
int32_t htd_flashlog_write(flashlog_t* p_flog, const uint8_t* p_buff, uint32_t buff_len);
// @brief 读取数据, 成功返回读取到的数据长度，失败返回错误码(小于0)
int32_t htd_flashlog_read(flashlog_t* p_flog, uint32_t offset, uint8_t* p_buff, uint32_t buff_len);
// @brief 清除所有数据
void htd_flashlog_clear(flashlog_t* p_flog);
// @brief 获取有效长度
uint32_t htd_flashlog_data_len(flashlog_t* p_flog);
// @brief 打印接口
int32_t htd_flashlog_line_print(flashlog_t* p_flog, const char *fmt, ...);



#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_HTD_FLASH_LOG_H_*/

