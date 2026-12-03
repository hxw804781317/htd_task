// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_PARTITION_PORT_H_
#define _HTD_PARTITION_PORT_H_

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdarg.h>

// 
#include "htd_task.h"

#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/


//////////////////////////////////////////////////////////////////////
#ifndef HTD_PARTITION_ADDR
    #define HTD_PARTITION_ADDR          0x8008000
#endif
#ifndef ASSERT
    #define ASSERT(a)                   ASSERT(a)
#endif
#ifndef htd_memset
    #define htd_memset(ptr, v, n)       memset(ptr, v, n)
#endif
#ifndef htd_memcpy
    #define htd_memcpy(dst, src, n)     memcpy(dst, src, n)
#endif
#ifndef htd_memcmp
    #define htd_memcmp(v1, v2, n)       memcmp(v1, v2, n)
#endif
#ifndef htd_strlen
    #define htd_strlen(str)             strlen(str)
#endif
#ifndef ARRAY_COUNT
    #define ARRAY_COUNT(X)              (sizeof(X) / sizeof(X[0]))
#endif
#ifndef OFFSETOF
    #if defined(__SES_ARM) && defined(__GNUC__)
        #define OFFSETOF(T, x)          __builtin_offsetof(T, x)
    #else
        #define OFFSETOF(T, x)          ((size_t)&((T*)0)->x)
    #endif
#endif



//////////////////////////////////////////////////////////////////////
typedef int32_t (*partition_flash_read_handle_t)(uint32_t addr, uint8_t* p_data, uint32_t data_len);
// @brief 获取 flash 读取句柄
partition_flash_read_handle_t partition_flash_read_handle_get(uint32_t addr);
// @brief 初始化 sha256;
uint32_t partition_crc32(uint8_t* p_data, uint32_t data_len, uint32_t crcval);





#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_HTD_PARTITION_PORT_H_*/

