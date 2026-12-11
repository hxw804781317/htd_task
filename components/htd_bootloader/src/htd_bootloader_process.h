// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_BOOTLOADER_PROCESS_H_
#define _HTD_BOOTLOADER_PROCESS_H_

#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include "htd_bootloader_port.h"
#include "htd_bootloader_config.h"
#include "htd_bootloader_ymodem.h"
#include "htd_bootloader_download.h"

#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/


// boot 头部信息, 84字节
typedef struct {
    uint32_t magic;                 // 魔数，固件和boot必须一致
    uint8_t verify_code[64];        // 使用私钥对sha256的值做签名，使用公钥验证
    uint32_t crc32;                 // 固件 crc32, 范围与签名的覆盖范围一致(见 HTD_BOOTLOADER_VERIFY_SKIP)

    uint32_t fw_size;               // 固件大小，单位字节，包含所有头部数据
    uint16_t fw_hdr_size;           // 固件头部大小，sizeof(bootloader_firmware_header_t)
    bootloader_update_type_t update_type; // 升级方式, 固件类型
    uint8_t reserve0;
    
    uint8_t ver_major;              // 主版本号
    uint8_t ver_minor;              // 次版本号
    uint8_t ver_revision;           // 修订版本
    uint8_t ver_reserve;            // 保留版本号
}bootloader_header_t;
#define HTD_BOOTLOADER_MAGIC              0xae667182
#define HTD_BOOTLOADER_VERIFY_CODE_OFFSET ((uint32_t)((const uint8_t*)&((bootloader_header_t*)0)->verify_code - (const uint8_t*)0))
#define HTD_BOOTLOADER_CRC32_OFFSET       ((uint32_t)((const uint8_t*)&((bootloader_header_t*)0)->crc32 - (const uint8_t*)0))
// 签名和 crc32 的覆盖起点: 从 fw_size 字段开始到固件结尾。
// 它前面的头部字段(含 verify_code 和 crc32 自己)都不参与, 所以先算校验值再写头部不会自相矛盾
#define HTD_BOOTLOADER_VERIFY_SKIP        ((uint32_t)((const uint8_t*)&((bootloader_header_t*)0)->fw_size - (const uint8_t*)0))


// 固件头部信息, 该结构体大小必须为512字节
typedef struct {
    bootloader_header_t head;
    uint32_t fw_run_addr;           // 固件运行地址, 在内存中启动时需要用到
    
    // 固件端保持 512 字节对齐
    uint8_t reserve1[512-sizeof(bootloader_header_t)-4];
}bootloader_firmware_header_t;


// 环境信息
typedef struct {
    uint32_t init_flag;
    uint32_t bankA_addr;            // 固件A区的地址
    uint32_t bankA_size;
    uint32_t bankB_addr;            // 固件B区的地址
    uint32_t bankB_size;
} bootloader_env_t;

// 
typedef struct {
    uint32_t version;

    uint16_t fwB_offset;            // 固件B偏移
    uint16_t image_hdr_len;         // 固件头部大小
    uint32_t fwA_size;              // 固件A的大小, 没有包含头部
    
    uint32_t fwB_download_addr;     // 固件B下载的地址
    uint32_t fwB_size;              // 固件B的大小, 没有包含头部

    bootloader_env_t* p_env;
    const bootloader_flash_handle_t* p_flash_fwA;      // 固件A区操作句柄
    const bootloader_flash_handle_t* p_flash_fwB;      // 固件B区操作句柄
    uint32_t addrA_src, addrB_src;
    uint32_t addrA_dst, addrB_dst;
    uint8_t swap_data[HTD_BOOTLOADER_OVERWRITE_UNIT];
}bootloader_object_t;



// @brief 获取环境信息
bootloader_env_t* htd_bootloader_env_info_get(void);
// @brief 获取全量升级下载地址
uint32_t htd_bootloader_full_download_addr_get(void);
// @brief 获取压缩升级下载地址
uint32_t htd_bootloader_lz_download_addr_get(uint32_t filesize);
// @brief boot 主流程
bool htd_bootloader_process(uint32_t* program_addr);



#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_HTD_BOOTLOADER_PROCESS_H_*/

