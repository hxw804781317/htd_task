// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4
#define DEBUG_TAG              "flash.common"
#include "htd_flash_common.h"



//////////////////////////////////////////////////////////////////
static void* m_flash_lock = NULL;


// @brief 判断 [addr, addr + len) 是否完整落在句柄窗口内
static bool htd_flash_window_is(const flash_handle_t* p_flash, uint32_t addr, uint32_t len)
{
    if (addr < p_flash->start) {
        return false;
    }
    if (addr >= p_flash->end) {
        return false;
    }
    return (len <= (p_flash->end - addr));
}

// @brief 写入flash 数据
// @return 成功返回实际写入的数据长度, 失败返回负错误码
static int32_t htd_flash_write_without_erase(const flash_handle_t* p_flash, uint32_t addr, const void* p_src, uint32_t len)
{
    uint32_t offset = 0;
    uint32_t page_remained;
    uint32_t w_len;
    int32_t ret;
    int32_t total = 0;
    
    // 地址和长度是否按照4字节对齐
    if ((addr & 3) || (len & 3)) {
        print_warning("ftl write failed. addr=%08x, len=%d, p_src=%p", addr, len, p_src);
        return ERR_FLASH_INVALID_ARG;
    }
    
    page_remained = p_flash->page_size - (addr & (p_flash->page_size - 1));
    if (len <= page_remained) {
        return p_flash->flash_write(p_flash, addr, (const uint8_t*)p_src, len);
    }

    ret = p_flash->flash_write(p_flash, addr+offset, (const uint8_t*)p_src+offset, page_remained);
    if (ret < 0) {
        return ret;
    }
    total += ret;
    offset += page_remained;
    len -= page_remained;

    w_len = p_flash->page_size;
    while (len) {
        if (len < p_flash->page_size) {
            w_len = len;
        }
        ret = p_flash->flash_write(p_flash, addr+offset, (const uint8_t*)p_src+offset, w_len);
        if (ret < 0) {
            return ret;
        }
        total += ret;
        offset += w_len;
        len -= w_len;
    }
    return total;
}

// @brief 通过数据擦除 flash，擦除 [addr, addr + data_len) 覆盖的所有擦除单位
bool flash_erase_by_data(const flash_handle_t* p_flash, uint32_t addr, uint16_t data_len)
{
    uint32_t first;
    uint32_t last;
    uint32_t cur;
    
    ASSERT(p_flash);
    if (data_len == 0) {
        return false;
    }
    // 首尾都对齐到擦除单位，起始页必须一起擦掉，否则后续写入没有空白页可用
    first = ERASE_ADDR(addr, p_flash->erase_unit);
    last  = ERASE_ADDR(addr + data_len - 1, p_flash->erase_unit);
    if ((first < p_flash->start) || ((last + p_flash->erase_unit) > p_flash->end)) {
        return false;
    }
    for (cur = first; cur <= last; cur += p_flash->erase_unit) {
        if (p_flash->flash_erase(p_flash, cur, p_flash->erase_unit) < 0) {
            return false;
        }
    }
    return true;
}

// @brief 擦除内部 flash 数据 
// @return 成功返回擦除的数据长度, 失败返回负错误码
int32_t htd_flash_erase(const flash_handle_t* p_flash, uint32_t page_addr)
{
    int32_t ret;
    ASSERT(p_flash);

    print_warning("erase: addr=%08x, erase_unit=%d", page_addr, p_flash->erase_unit);
    htd_flash_lock(m_flash_lock); 
    ret = p_flash->flash_erase(p_flash, page_addr, p_flash->erase_unit);
    htd_flash_unlock(m_flash_lock);
    return ret;
}

// @brief 读取 flash 数据，支持跨页读取
// @return 成功返回实际读取的数据长度, 失败返回负错误码
int32_t htd_flash_read(const flash_handle_t* p_flash, uint32_t addr, void* p_dst, uint32_t len)
{
    uint32_t offset = 0;
    uint32_t page_remained;
    uint32_t rlen;
    int32_t ret;
    int32_t total = 0;

    ASSERT(p_flash);

    // 地址和长度是否按照4字节对齐
    if ((addr & 3) || (len & 3) || (NULL == p_dst)) {
        print_warning("ftl read failed. addr=%08x, len=%08x, p_dst=%p", addr, len, p_dst);
        return ERR_FLASH_INVALID_ARG;
    }
    if (!htd_flash_window_is(p_flash, addr, len)) {
        print_warning("ftl read out of window. addr=%08x, len=%08x", addr, len);
        return ERR_FLASH_INVALID_ARG;
    }
    
    page_remained = p_flash->page_size - (addr & (p_flash->page_size - 1));
    htd_flash_lock(m_flash_lock);
    if (len <= page_remained) {
        ret = p_flash->flash_read(p_flash, addr, p_dst, len);
        htd_flash_unlock(m_flash_lock);
        return ret;
    }

    ret = p_flash->flash_read(p_flash, addr+offset, ((uint8_t*)p_dst)+offset, page_remained);
    if (ret < 0) {
        htd_flash_unlock(m_flash_lock);
        return ret;
    }
    total += ret;
    offset += page_remained;
    len -= page_remained;

    rlen = p_flash->page_size;
    while (len > 0) {
        if (len < rlen) {
            rlen = len;
        }
        ret = p_flash->flash_read(p_flash, addr+offset, ((uint8_t*)p_dst)+offset, rlen);
        if (ret < 0) {
            htd_flash_unlock(m_flash_lock);
            return ret;
        }
        total += ret;
        offset += rlen;
        len -= rlen;
    }
    htd_flash_unlock(m_flash_lock);
    return total;
}

// @brief 写入 flash 数据，支持跨页写入，并支持跨页擦写
int32_t htd_flash_write(const flash_handle_t* p_flash, uint32_t addr, const void* p_data, uint32_t data_len)
{
    int32_t ret;

    ASSERT(p_flash);
    
    if (!htd_flash_window_is(p_flash, addr, data_len)) {
        print_warning("ftl write out of window. addr=%08x, len=%08x", addr, data_len);
        return ERR_FLASH_INVALID_ARG;
    }

    htd_flash_lock(m_flash_lock);
    ret = htd_flash_write_without_erase(p_flash, addr, p_data, data_len);
    htd_flash_unlock(m_flash_lock);
    return ret;
}

// @brief 同步数据
void htd_flash_sync(const flash_handle_t* p_flash)
{
    ASSERT(p_flash);
    if (p_flash->flash_sync) {
        htd_flash_lock(m_flash_lock);
        p_flash->flash_sync(p_flash);
        htd_flash_unlock(m_flash_lock);
    }
}

// @brief 在指定范围内擦除
// @return 成功返回擦除的数据总长度, 失败返回负错误码
int32_t htd_flash_range_erase(const flash_handle_t* p_flash, uint32_t page_addr, uint32_t page_count)
{
    int32_t ret;
    int32_t total = 0;
    ASSERT(p_flash);
    ASSERT(page_addr < p_flash->end);
    ASSERT(page_count > 0);

    print_warning("erase: addr=%08x, page_count=%d", page_addr, page_count);
    htd_flash_lock(m_flash_lock);
    while (page_count--) {
        ret = p_flash->flash_erase(p_flash, page_addr, p_flash->erase_unit);
        if (ret < 0) {
            htd_flash_unlock(m_flash_lock);
            return ret;
        }
        total += ret;
        page_addr += p_flash->erase_unit;
        if (page_addr >= p_flash->end) {
            page_addr = p_flash->start;
        }
    }
    htd_flash_unlock(m_flash_lock);
    return total;
}

// @brief 在配置的范围内读取数据
void htd_flash_range_read(const flash_handle_t* p_flash, uint32_t addr, void* p_data, uint16_t data_len)
{
    uint32_t front;
    ASSERT(p_flash);
    ASSERT(p_data);
    ASSERT(addr < p_flash->end);
    
    if (addr + data_len > p_flash->end) {
        front = p_flash->end - addr;
        htd_flash_read(p_flash, addr, p_data, front);
        p_data = (void*)((uint8_t*)p_data + front);
        data_len -= front;
        htd_flash_read(p_flash, p_flash->start, p_data, data_len);
    } else {
        htd_flash_read(p_flash, addr, p_data, data_len);
    }
}

// @brief 在配置的范围内写入数据
void htd_flash_range_write(const flash_handle_t* p_flash, uint32_t addr, const void* p_data, uint32_t data_len)
{
    uint32_t front;
    ASSERT(p_flash);
    ASSERT(addr < p_flash->end);
    if (addr + data_len > p_flash->end) {
        front = p_flash->end - addr;
        htd_flash_write(p_flash, addr, p_data, front);
        p_data = (void*)((const uint8_t*)p_data + front);
        data_len -= front;
        htd_flash_write(p_flash, p_flash->start, p_data, data_len);
    } else {
        htd_flash_write(p_flash, addr, p_data, data_len);
    }
}

// @brief flash 初始化
void htd_flash_init(void)
{
    if (m_flash_lock == NULL) {
        m_flash_lock = htd_flash_lock_create("flash");
        ASSERT(m_flash_lock);
    }
}

// @brief 获取上一页地址
uint32_t htd_flash_prev_page_addr_get(const flash_handle_t* p_flash, uint32_t addr)
{
    addr = ERASE_ADDR(addr, p_flash->erase_unit);
    if (addr <= p_flash->start) {
        addr = p_flash->end;
    }
    return addr - p_flash->erase_unit;
}

// @brief 获取下一页地址
uint32_t htd_flash_next_page_addr_get(const flash_handle_t* p_flash, uint32_t addr)
{
    addr = ERASE_ADDR(addr, p_flash->erase_unit) + p_flash->erase_unit;
    if (addr >= p_flash->end) {
        addr = p_flash->start;
    }
    return addr;
}

// @brief 获取两点的距离
uint32_t htd_flash_addr_distance(const flash_handle_t* p_flash, uint32_t pos1, uint32_t pos2)
{
    if (pos1 <= pos2) {
        return pos2 - pos1;
    } else {
        return (p_flash->end - pos1) + (pos2 - p_flash->start);
    }
}

// @brief 判断地址是否在某个范围内
bool htd_flash_addr_in_range(const flash_handle_t* p_flash, uint32_t start, uint32_t end, uint32_t addr)
{
    if (start < end) {
        return (addr >= start && addr < end);
    }
    return ((addr >= start && addr < p_flash->end) || (addr >= p_flash->start && addr < end));
}

// @brief 获取下一个地址
uint32_t htd_flash_next_addr_get(const flash_handle_t* p_flash, uint32_t addr, uint32_t distance)
{
    addr += distance;
    if (addr >= p_flash->end) {
        return addr - p_flash->end + p_flash->start;
    }
    return addr;
}

// @brief 判断内存每个字节是否都是 val
bool htd_flash_mem_allof(const uint8_t *dst, uint8_t val, uint16_t n)
{
    while (n--) {
        if (*dst++ != val) {
            return false;
        }
    }
    return true;
}


