// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.inflash"
#include "htd_drv_common.h"
#include "htd_device.h"


#define WRITE_ALIGN_MASK        (sizeof(void*) - 1)
#define WRITE_ALIGN_LEN         (WRITE_ALIGN_MASK + 1)


static void fmc_flags_clear(void)
{
    /* clear all pending flags */
    fmc_flag_clear(FMC_FLAG_BANK0_END);
    fmc_flag_clear(FMC_FLAG_BANK0_WPERR);
    fmc_flag_clear(FMC_FLAG_BANK0_PGERR);
}

// @brief 获取基础地址
uint32_t htd_inflash_base_addr_get(void)
{
    return FLASH_BASE;
}

// @brief 获取容量, 返回单位：byte
uint32_t htd_inflash_capacity_get(void)
{
    return FMC_SIZE * 1024;
}

// @brief 获取flash信息，返回总共多少个内存堆
// @param idx 第几块flash，partition_count 获取多少块内存信息
uint32_t htd_inflash_partition_get(htd_flash_partition_t* p_info, uint32_t partition_count, uint32_t idx)
{
    uint32_t saddr = htd_inflash_base_addr_get();
    uint32_t size = htd_inflash_capacity_get();
    htd_flash_partition_t* p_start = p_info;
    uint32_t block_size, erase_unit;

    // 第一块, 512Kb，擦除单位2kb
    erase_unit = 2*1024;
    block_size = FMC_BANK0_SIZE * 1024;
    if (idx == 0) {
        if (partition_count) {
            p_info->addr = saddr;
            p_info->size = (block_size > size) ? size : block_size;
            p_info->erase_unit = erase_unit;
            partition_count--;
            p_info++;
        } 
    }
    size = size > block_size ? (size - block_size) : 0;
    saddr += block_size;
    if (partition_count == 0 || size == 0) {
        return p_info - p_start;
    }
    if (idx > 0) {
        idx--;
    }

    // 第二块，擦除单位4kb
    erase_unit = 4*1024;
    block_size = htd_inflash_capacity_get() - FMC_BANK0_SIZE * 1024;
    if (idx == 0) {
        if (partition_count) {
            p_info->addr = saddr;
            p_info->size = (block_size > size) ? size : block_size;
            p_info->erase_unit = erase_unit;
            partition_count--;
            p_info++;
        } 
    }
    size = size > block_size ? (size - block_size) : 0;
    saddr += block_size;
    if (partition_count == 0 || size == 0) {
        return p_info - p_start;
    }
    if (idx > 0) {
        idx--;
    }
    return p_info - p_start;
}

// @brief 读取片内flash数据
// @return 返回读取到的数据长度
int32_t htd_inflash_read(uint32_t addr, uint8_t *p_buff, uint32_t buff_len)
{
    uint32_t end_addr = htd_inflash_base_addr_get() + htd_inflash_capacity_get();
    if ((addr + buff_len) > end_addr) {
        print_error("read outrange flash size! addr is (0x%p)", (void*)(addr + buff_len));
        return ERR_INFLASH_INVALID_PARAM;
    }
    htd_memcpy(p_buff, (void*)addr, buff_len);
    return buff_len;
}

// @brief 最小编程单位4字节
// @return 成功返回写入的数据长度, 失败返回负错误码
static uint32_t drv_inflash_program(uint32_t addr, const uint8_t* p_data, uint32_t data_len)
{
    uint32_t remain_len;
    uint32_t pos = addr & WRITE_ALIGN_MASK;
    remain_len = WRITE_ALIGN_LEN - pos;
    if (data_len > remain_len) {
        data_len = remain_len;
    }
    
    uint8_t data[WRITE_ALIGN_LEN];
    if (data_len != WRITE_ALIGN_LEN) {
        // 拷贝本页数据
        addr = ALIGN_DOWN(addr, WRITE_ALIGN_LEN);
        htd_memcpy(data, (void*)addr, WRITE_ALIGN_LEN);
    } 
    htd_memcpy(&data[pos], p_data, data_len);
    // fmc_state_enum: FMC_READY means the program completed
    if (FMC_READY != fmc_word_program(addr, *(uint32_t *)data)) {
        ASSERT(0);
        return ERR_INFLASH_FAILED;
    }
    return data_len;
}


// @brief 写入片内flash数据
// @return 成功返回写入的数据长度, 失败返回负错误码
int32_t htd_inflash_write(uint32_t addr, const uint8_t *p_buff, uint32_t buff_len)
{
    uint32_t end_addr = htd_inflash_base_addr_get() + htd_inflash_capacity_get();
    ASSERT(addr + buff_len <= end_addr);

    uint32_t total_len = buff_len;
    uint32_t write_len;
    
    fmc_unlock();
    fmc_flags_clear();
    // 写入数据
    while (buff_len) {
        print_debug("addr=0x%08x, buff_len=%d, %p", addr, buff_len, p_buff);
        write_len = drv_inflash_program(addr, p_buff, buff_len);
        p_buff += write_len;
        buff_len -= write_len;
        addr += write_len;
    }
    fmc_lock();
    return total_len;
}

// @brief 擦除片内flash
int32_t htd_inflash_erase(uint32_t addr, uint32_t size)
{
    uint32_t erase_len = size;
    uint32_t end_addr = htd_inflash_base_addr_get() + htd_inflash_capacity_get();
    if ((addr + size) > end_addr) {
        print_error("ERROR: erase outrange flash size! addr is (0x%p)", (void *)(addr + size));
        return ERR_INFLASH_INVALID_PARAM;
    }

    uint32_t erase_unit = htd_inflash_erase_unit_get(addr);
    addr &= ~(erase_unit - 1);
    
    fmc_unlock();
    while (size) {
        if (FMC_READY != fmc_page_erase(addr)) {
            // stop on the first failed sector and report it to the caller
            print_error("inflash erase failed. addr=0x%08x", addr);
            fmc_lock();
            return ERR_INFLASH_FAILED;
        }
        addr += erase_unit;
        if (size > erase_unit) {
            size -= erase_unit;
        } else {
            break;
        }
        erase_unit = htd_inflash_erase_unit_get(addr);
    }
    fmc_lock();
    print_debug("erase done: addr (0x%p), size %d", (void *)addr, erase_len);
    return (int32_t)erase_len;
}

// @brief 获取擦除单位大小
uint32_t htd_inflash_erase_unit_get(uint32_t addr)
{
    if (addr < (htd_inflash_base_addr_get() + FMC_BANK0_SIZE * 1024)) {
        return 2*1024;
    }
    return 4*1024;
}

