// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.inflash"
#include "htd_drv_common.h"
#include "htd_device.h"


#define WRITE_ALIGN_MASK        (sizeof(void*) - 1)
#define WRITE_ALIGN_LEN         (WRITE_ALIGN_MASK + 1)


// @brief 获取基础地址
uint32_t htd_inflash_base_addr_get(void)
{
    return FLASH_BASE;
}

// @brief 获取容量, 返回单位：byte
uint32_t htd_inflash_capacity_get(void)
{
    return FLASH_SIZE;
}

// @brief 获取flash信息，返回总共多少个内存堆
// @param idx 第几块flash，partition_count 获取多少块内存信息
uint32_t htd_inflash_partition_get(htd_flash_partition_t* p_info, uint32_t partition_count, uint32_t idx)
{
    uint32_t saddr = htd_inflash_base_addr_get();
    htd_flash_partition_t* p_start = p_info;

#if defined(SOC_GD32F425) || defined(SOC_GD32F427) || defined(SOC_GD32F470)
    // 只有一块，每页4Kb
    if (idx == 0) {
        if (partition_count) {
            p_info->addr = saddr;
            p_info->size = htd_inflash_capacity_get();
            p_info->erase_unit = 4*1024;
            partition_count--;
            p_info++;
        } 
    }
    return p_info - p_start;
#else
    uint32_t size = htd_inflash_capacity_get();
    uint32_t block_size, erase_unit;
    uint32_t bank = 1;

    if (size >= 2*1024*1024) {
        bank = 2;
    }
    for (uint32_t i=0; i<bank; ++i) {
        // 第一块, 4个16Kb
        erase_unit = 16*1024;
        block_size = 4*erase_unit;
        if (idx == 0) {
            if (partition_count) {
                p_info->addr = saddr;
                p_info->size = (block_size > size) ? size : block_size;
                p_info->erase_unit = erase_unit;
                partition_count--;
                p_info++;
            } 
        } else {
            idx--;
        }
        size = size > block_size ? (size - block_size) : 0;
        saddr += block_size;
        if (partition_count == 0 || size == 0) {
            return p_info - p_start;
        }
        
        // 第二块, 1个64Kb
        erase_unit = 64*1024;
        block_size = 1*erase_unit;
        if (idx == 0) {
            if (partition_count) {
                p_info->addr = saddr;
                p_info->size = (block_size > size) ? size : block_size;
                p_info->erase_unit = erase_unit;
                partition_count--;
                p_info++;
            } 
        } else {
            idx--;
        }
        size = size > block_size ? (size - block_size) : 0;
        saddr += block_size;
        if (partition_count == 0 || size == 0) {
            return p_info - p_start;
        }
        
        // 第三块, 7个128Kb
        erase_unit = 128*1024;
        block_size = 7*erase_unit;
        if (idx == 0) {
            if (partition_count) {
                p_info->addr = saddr;
                p_info->size = (block_size > size) ? size : block_size;
                p_info->erase_unit = erase_unit;
                partition_count--;
                p_info++;
            } 
        } else {
            idx--;
        }
        size = size > block_size ? (size - block_size) : 0;
        saddr += block_size;
        if (partition_count == 0 || size == 0) {
            return p_info - p_start;
        }
    }

    // 剩下的全是256KB一个扇区
    erase_unit = 256*1024;
    if (idx == 0) {
        if (partition_count) {
            p_info->addr = saddr;
            p_info->size = size;
            p_info->erase_unit = erase_unit;
            partition_count--;
            p_info++;
        } 
    }
    return p_info - p_start;
#endif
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

// @brief 获取扇区序号
int32_t flash_sector_idx_get(uint32_t addr)
{
    int32_t idx = 0;
    htd_flash_partition_t partition[8];
    uint32_t partition_cnt = htd_inflash_partition_get(partition, ARRAY_COUNT(partition), 0);

    uint32_t saddr, n;
    for (uint32_t i=0; i<partition_cnt; ++i) {
        saddr = partition[i].addr;
        n = partition[i].size / partition[i].erase_unit;
        while (n--) {
            if (addr >= saddr && addr < saddr + partition[i].erase_unit) {
                return idx;
            }
            idx++;
            saddr += partition[i].erase_unit;
        }
    }
    print_error("flash_sector_idx_get error. addr=0x%08x", addr);
    ASSERT(0);
    return 0;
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

    fmc_unlock();
#if defined(SOC_GD32F425) || defined(SOC_GD32F427) || defined(SOC_GD32F470)
    uint32_t erase_unit = 4*1024;
    addr &= ~(erase_unit - 1);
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
    }
#else
    const uint32_t sector_number_table[] = {
         CTL_SECTOR_NUMBER_0,  CTL_SECTOR_NUMBER_1,  CTL_SECTOR_NUMBER_2,  CTL_SECTOR_NUMBER_3,
         CTL_SECTOR_NUMBER_4,  CTL_SECTOR_NUMBER_5,  CTL_SECTOR_NUMBER_6,  CTL_SECTOR_NUMBER_7,
         CTL_SECTOR_NUMBER_8,  CTL_SECTOR_NUMBER_9, CTL_SECTOR_NUMBER_10, CTL_SECTOR_NUMBER_11,
        CTL_SECTOR_NUMBER_12, CTL_SECTOR_NUMBER_13, CTL_SECTOR_NUMBER_14, CTL_SECTOR_NUMBER_15,
        CTL_SECTOR_NUMBER_16, CTL_SECTOR_NUMBER_17, CTL_SECTOR_NUMBER_18, CTL_SECTOR_NUMBER_19,
        CTL_SECTOR_NUMBER_20, CTL_SECTOR_NUMBER_21, CTL_SECTOR_NUMBER_22, CTL_SECTOR_NUMBER_23,
        CTL_SECTOR_NUMBER_24, CTL_SECTOR_NUMBER_25, CTL_SECTOR_NUMBER_26, CTL_SECTOR_NUMBER_27};
    uint32_t sector_first = flash_sector_idx_get(addr);
    uint32_t sector_end = flash_sector_idx_get(addr + size - 1);
    
    while (sector_first <= sector_end) {
        if (sector_first >= ARRAY_COUNT(sector_number_table)) {
            break;
        }
        if (FMC_READY != fmc_sector_erase(sector_number_table[sector_first])) {
            // stop on the first failed sector and report it to the caller
            print_error("inflash sector erase failed. sector=%d", (int)sector_first);
            fmc_lock();
            return ERR_INFLASH_FAILED;
        }
        sector_first++;
    }
#endif
    fmc_lock();
    print_debug("erase done: addr (0x%p), size %d", (void *)addr, erase_len);
    return (int32_t)erase_len;
}

// @brief 获取擦除单位大小
uint32_t htd_inflash_erase_unit_get(uint32_t addr)
{
#if defined(SOC_GD32F425) || defined(SOC_GD32F427) || defined(SOC_GD32F470)
    return (4*1024);
#else
    htd_flash_partition_t partition[8];
    uint32_t partition_cnt = htd_inflash_partition_get(partition, ARRAY_COUNT(partition), 0);
    for (uint32_t i=0; i<partition_cnt; ++i) {
        if (partition[i].addr <= addr && partition[i].addr + partition[i].size > addr) {
            return partition[i].erase_unit;
        }
    }
    return 0;
#endif
}


