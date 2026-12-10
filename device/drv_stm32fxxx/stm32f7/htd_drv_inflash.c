// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.inflash"
#include "htd_device.h"
#include "htd_drv_common.h"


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
    return LL_GetFlashSize() * 1024;
}

// @brief 获取flash信息，返回总共多少个内存堆
// @param idx 第几块flash，partition_count 获取多少块内存信息
uint32_t htd_inflash_partition_get(htd_flash_partition_t* p_info, uint32_t partition_count, uint32_t idx)
{
    uint32_t saddr = htd_inflash_base_addr_get();
    uint32_t size = htd_inflash_capacity_get();
    htd_flash_partition_t* p_start = p_info;
    uint32_t block_size, erase_unit;

#if defined (FLASH_OPTCR_nDBANK)        // 双 bank 模式
    for (int i=0; i<2; ++i) {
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
        }
        size = size > block_size ? (size - block_size) : 0;
        saddr += block_size;
        if (partition_count == 0 || size == 0) {
            return p_info - p_start;
        }
        if (idx > 0) {
            idx--;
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
            } else {
                idx--;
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

        // 第三块, 3个128Kb
        erase_unit = 128*1024;
        block_size = 3*erase_unit;
        if (idx == 0) {
            if (partition_count) {
                p_info->addr = saddr;
                p_info->size = (block_size > size) ? size : block_size;
                p_info->erase_unit = erase_unit;
                partition_count--;
                p_info++;
            } else {
                idx--;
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
    }
#else
    // 第一块, 4个32Kb
    erase_unit = 32*1024;
    block_size = 4*erase_unit;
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
    
    // 第二块，一个128Kb
    erase_unit = 128*1024;
    block_size = 1*erase_unit;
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
    
    // 第三块，3个256KB
    erase_unit = 256*1024;
    block_size = 3*erase_unit;
    if (idx == 0) {
        if (partition_count) {
            p_info->addr = saddr;
            p_info->size = (block_size > size) ? size : block_size;
            p_info->erase_unit = erase_unit;
            partition_count--;
            p_info++;
        } 
    }
#endif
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
// @return 成功返回写入的数据长度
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
    if (HAL_OK != HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, addr, *(uint32_t *)data)) {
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
    const uint8_t *p_start = p_buff;
    uint32_t write_len;

    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR | FLASH_FLAG_PGAERR | FLASH_FLAG_PGPERR);

    // 写入数据
    while (buff_len) {
        print_debug("addr=0x%08x, buff_len=%d, %p", addr, buff_len, p_buff);
        write_len = drv_inflash_program(addr, p_buff, buff_len);
        p_buff += write_len;
        buff_len -= write_len;
        addr += write_len;
    }
    HAL_FLASH_Lock();
    return p_buff - p_start;
}

// @brief 获取扇区序号
static int32_t flash_sector_idx_get(uint32_t addr)
{
    int32_t idx = 0;
    htd_flash_partition_t partition[6];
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
        return -(ERROR_CODE_INVALID_PARAM);
    }

    uint32_t sector_first = flash_sector_idx_get(addr);
    uint32_t sector_end = flash_sector_idx_get(addr + size - 1);

    int32_t ret = 0;
    uint32_t PAGEError = 0;
    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR | FLASH_FLAG_PGAERR | FLASH_FLAG_PGPERR);
    FLASH_EraseInitTypeDef EraseInitStruct;
    EraseInitStruct.TypeErase = FLASH_TYPEERASE_SECTORS;
    EraseInitStruct.Sector = sector_first;
    EraseInitStruct.NbSectors = sector_end - sector_first + 1;
    EraseInitStruct.VoltageRange = FLASH_VOLTAGE_RANGE_3;           // 根据芯片实际工作电压选择
    if (HAL_FLASHEx_Erase(&EraseInitStruct, &PAGEError) != HAL_OK) {
        ret = -(ERROR_CODE_FAILED);
    }
    HAL_FLASH_Lock();
    print_debug("erase done: addr (0x%p), size %d", (void *)addr, size);
    return (ret < 0) ? ret : (int32_t)erase_len;
}

// @brief 获取擦除单位大小
uint32_t htd_inflash_erase_unit_get(uint32_t addr)
{
    htd_flash_partition_t partition[6];
    uint32_t partition_cnt = htd_inflash_partition_get(partition, ARRAY_COUNT(partition), 0);
    for (uint32_t i=0; i<partition_cnt; ++i) {
        if (partition[i].addr <= addr && partition[i].addr + partition[i].size > addr) {
            return partition[i].erase_unit;
        }
    }
    return 0;
}

