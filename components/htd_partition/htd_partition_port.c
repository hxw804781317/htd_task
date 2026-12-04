// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "partition.port"
#include "htd_partition_port.h"
#include "htd_device.h"


// @brief 获取 flash 读取句柄
partition_flash_read_handle_t partition_flash_read_handle_get(uint32_t addr)
{
    // 内部 flash
    if (htd_inflash_bank_is(addr, addr+1)) {
        return htd_inflash_read;
    }
    // norflash
    if (htd_dev_norflash_addr_is(addr)) {
        return htd_dev_norflash_read;
    }
    print_error("addr=0x%08x", addr);
    ASSERT(0);
    return NULL;
}

// @brief crc32
uint32_t partition_crc32(uint8_t* p_data, uint32_t data_len, uint32_t crcval)
{
    return htd_sfw_crc32(p_data, data_len, crcval);
}

