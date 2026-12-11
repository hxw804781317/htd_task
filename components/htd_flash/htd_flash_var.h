// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_FLASH_VAR_H_
#define _HTD_FLASH_VAR_H_

#include "htd_flash_common.h"

#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/


//////////////////////////////////////////////////////////////////////
// 最大的变量大小
#ifndef FLASHVAR_MAX_SIZE
    #define FLASHVAR_MAX_SIZE       256   // TODO: 需要根据需求调整
#endif


// 参数 flash 信息
typedef struct {
    uint32_t index;                     // 最后写入的序列号(回绕上限见 FLASHVAR_INDEX_MAX)
    uint16_t var_len;                   // 最后参数大小
    uint32_t var_addr;                  // 最后写入的地址
    uint32_t var_waddr;                 // 下次可写地址
    flash_handle_t flash;
    void* lock;
}flashvar_t;


// @brief 创建
flashvar_t* htd_flashvar_create(uint32_t start_addr, uint32_t len);
// @brief 销毁
int32_t htd_flashvar_destroy(flashvar_t* p_var);

// @brief 读取变量值, 成功返回读取到的数据长度，失败返回对应的错误码(负值)
int32_t htd_flashvar_get(flashvar_t* p_var, void* p_buff, uint16_t buff_size);
// @brief 更新变量值, 成功返回写入的数据长度，失败返回对应的错误码(负值)
int32_t htd_flashvar_set(flashvar_t* p_var, const void* p_buff, uint16_t buff_len);


#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_HTD_FLASH_VAR_H_*/

