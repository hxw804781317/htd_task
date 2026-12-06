// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "partition"
#include "htd_task.h"
#include "htd_partition.h"

static partition_flash_read_handle_t m_partition_flash_read_handle = NULL;
static uint32_t m_partition_item_count = 0;

// @brief 读 flash（句柄约定：返回 0 成功、负值失败）
static int32_t partition_flash_read(partition_flash_read_handle_t read_handle, uint32_t addr, uint8_t* p_data, uint32_t data_len)
{
    if (read_handle == NULL || read_handle(addr, p_data, data_len) != data_len) {
        print_error("flash read failed. addr=0x%08x len=%u", (unsigned int)addr, (unsigned int)data_len);
        return PARTITION_ERR_FAILED;
    }
    return PARTITION_ERR_SUCCESS;
}

// @brief 初始化
int32_t htd_partition_init(void)
{
    ASSERT(sizeof(htd_partition_item_t) == 32);
    m_partition_flash_read_handle = NULL;
    m_partition_item_count = 0;

    uint32_t addr = HTD_PARTITION_ADDR;
    partition_flash_read_handle_t read_handle = partition_flash_read_handle_get(addr);
    if (read_handle == NULL) {
        return PARTITION_ERR_NOT_FOUND;
    }

    // 校验数据
    htd_partition_head_t head;
    htd_memset(&head, 0xff, sizeof(htd_partition_head_t));
    if (partition_flash_read(read_handle, addr, (uint8_t *)&head, sizeof(htd_partition_head_t)) != PARTITION_ERR_SUCCESS) {
        return PARTITION_ERR_FAILED;
    }
    if (head.magic != HTD_PARTITION_HEAD_MAGIC || head.partition_cnt > HTD_PARTITION_ITEM_COUNT_MAX || head.partition_cnt == 0) {
        print_error("head format check failed.");
        return PARTITION_ERR_FAILED;
    }
    
    // 校验头部数据crc
    uint32_t data_len = OFFSETOF(htd_partition_head_t, head_crc32);
    uint32_t crcval = partition_crc32((uint8_t *)&head, data_len, 0xffffffff);
    if (crcval != head.head_crc32) {
        print_error("head data check failed.");
        return PARTITION_ERR_INVALID;
    }
    addr += sizeof(htd_partition_head_t);
    
    // 读取 partition 条目内容
    uint8_t data[64];
    uint32_t read_len = head.partition_cnt * sizeof(htd_partition_item_t);
    data_len = sizeof(data);
    crcval = 0xffffffff;
    while (read_len) {
        if (data_len > read_len) {
            data_len = read_len;
        }
        htd_memset(data, 0xff, data_len);
        if (partition_flash_read(read_handle, addr, data, data_len) != PARTITION_ERR_SUCCESS) {
            return PARTITION_ERR_FAILED;
        }
        crcval = partition_crc32(data, data_len, crcval);
        addr += data_len;
        read_len -= data_len;
    }
    if (crcval != head.partition_crc32) {
        print_error("partition item check failed.");
        return PARTITION_ERR_INVALID;
    }

    m_partition_flash_read_handle = read_handle;
    m_partition_item_count = head.partition_cnt;
    return PARTITION_ERR_SUCCESS;
}

// @brief 查找块(所有块，名字+type+subtype必须唯一)
int32_t htd_partition_get(htd_partition_item_t* p_item, const char* p_name, partition_type_t type, partition_subtype_t subtype)
{
    ASSERT(p_item);
    ASSERT(p_name);

    // 名字长度必须能放进条目的 name 字段（含结束符），否则不可能有匹配项
    uint32_t name_len = (uint32_t)htd_strlen(p_name);
    if (name_len >= sizeof(p_item->name)) {
        return PARTITION_ERR_NOT_FOUND;
    }
    name_len += 1;

    partition_flash_read_handle_t read_handle = m_partition_flash_read_handle;
    if (read_handle == NULL || m_partition_item_count == 0) {
        return PARTITION_ERR_NOT_FOUND;
    }

    // 读取条目进行匹配
    uint32_t addr = HTD_PARTITION_ADDR + sizeof(htd_partition_head_t);
    htd_partition_item_t item;
    uint32_t read_len = m_partition_item_count;
    while (read_len--) {
        htd_memset(&item, 0xff, sizeof(htd_partition_item_t));
        if (partition_flash_read(read_handle, addr, (uint8_t *)&item, sizeof(htd_partition_item_t)) != PARTITION_ERR_SUCCESS) {
            return PARTITION_ERR_FAILED;
        }
        addr += sizeof(htd_partition_item_t);
        if (item.magic != HTD_PARTITION_ITEM_MAGIC || type != item.type || subtype != item.subtype) {
            continue;
        }
        if (htd_memcmp(p_name, item.name, name_len) != 0) {
            continue;
        }
        htd_memcpy(p_item, &item, sizeof(htd_partition_item_t));
        return PARTITION_ERR_SUCCESS;
    }
    return PARTITION_ERR_NOT_FOUND;
}

// @brief 按指定序号获取，返回 PARTITION_ERR_NOT_FOUND 就停下来
int32_t htd_partition_query(uint32_t idx, htd_partition_item_t* p_item)
{
    ASSERT(p_item);
    
    partition_flash_read_handle_t read_handle = m_partition_flash_read_handle;
    if (read_handle == NULL || m_partition_item_count == 0 || idx >= m_partition_item_count) {
        return PARTITION_ERR_NOT_FOUND;
    }

    uint32_t addr = HTD_PARTITION_ADDR + sizeof(htd_partition_head_t);
    addr += idx * sizeof(htd_partition_item_t);
    htd_memset(p_item, 0xff, sizeof(htd_partition_item_t));
    if (partition_flash_read(read_handle, addr, (uint8_t *)p_item, sizeof(htd_partition_item_t)) != PARTITION_ERR_SUCCESS) {
        return PARTITION_ERR_FAILED;
    }
    if (p_item->magic != HTD_PARTITION_ITEM_MAGIC) {
        return PARTITION_ERR_NOT_FOUND;
    }
    return PARTITION_ERR_SUCCESS;
}

// @brief 打印整个区块信息
void htd_partition_show(void)
{
    uint32_t i;
    htd_partition_item_t item;
    partition_flash_read_handle_t read_handle = m_partition_flash_read_handle;
    if (read_handle == NULL || m_partition_item_count == 0) {
        return ;
    }

    // 表头与 bin 生成工具的输出保持一致
    // #   name             type   sub    address    size       erase  gc     ofs
    htd_print("%-3s %-16s %-6s %-6s %-10s %-10s %-6s %-6s %-4s\r\n",
              "#", "name", "type", "sub", "address", "size", "erase", "gc", "ofs");
    
    for (i=0; i<HTD_PARTITION_ITEM_COUNT_MAX; i++) {
        if (PARTITION_ERR_NOT_FOUND == htd_partition_query(i, &item)) {
            break;
        }
        htd_print("%-3u %-16s 0x%02X   0x%02X   0x%08X 0x%08X 0x%04X 0x%02X 0x%03X\r\n",
                  (unsigned int)i,
                  item.name,
                  (unsigned int)item.type,
                  (unsigned int)item.subtype,
                  (unsigned int)item.address,
                  (unsigned int)item.size,
                  (unsigned int)item.erase_size,
                  (unsigned int)item.gc_radio,
                  (unsigned int)(sizeof(htd_partition_head_t) + i * sizeof(htd_partition_item_t)));
    }
}


