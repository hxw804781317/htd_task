// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL       1       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "dev.mtd"
#include "htd_device.h"
#include "htd_dev_mtd.h"


HTD_SECTION_DEF(HTD_MTD_HANDLE_SECTION_NAME, htd_mtd_handle_t);


// @brief 查找存储设备
const htd_mtd_handle_t* htd_dev_mtd_find(uint32_t addr, uint32_t len)
{
    const htd_mtd_handle_t* p_mtd;
    const uint32_t* start = (const uint32_t*)HTD_SECTION_START_ADDR(HTD_MTD_HANDLE_SECTION_NAME);
    const uint32_t* end = (const uint32_t*)HTD_SECTION_END_ADDR(HTD_MTD_HANDLE_SECTION_NAME);
    const uint32_t* p_item = htd_section_first_item_get(start, end);
    uint32_t end_addr;

    if (len == 0) {
        len = 1;
    }
    if (addr > (0xFFFFFFFFu - len)) {
        return NULL;
    }
    end_addr = addr + len;

    while ((p_item != NULL) && (p_item < end)) {
        p_mtd = (const htd_mtd_handle_t*)p_item;
        if (p_mtd->magic == HTD_MTD_HANDLE_MAGIC) {
            if (htd_dev_mtd_addr_is(p_mtd, addr, end_addr)) {
                return p_mtd;
            }
        }
        p_item = htd_section_next_item_get(p_item, end, sizeof(htd_mtd_handle_t));
    }
    return NULL;
}

// @brief 读取存储设备数据
int32_t htd_dev_mtd_read(const htd_mtd_handle_t* p_mtd, uint32_t addr, uint32_t buff_len, void* p_buff)
{
    int32_t ret;

    ASSERT(p_mtd);
    ASSERT(p_mtd->read_handle);
    ASSERT(p_buff);
    ASSERT(buff_len > 0);
    ret = p_mtd->read_handle(addr, (uint8_t*)p_buff, buff_len);
    // drivers return the transferred length on success, normalise it to ERR_MTD_SUCCESS
    return (ret < 0) ? ret : ERR_MTD_SUCCESS;
}

// @brief 往存储设备写入数据
int32_t htd_dev_mtd_write(const htd_mtd_handle_t* p_mtd, uint32_t addr, uint32_t buff_len, const void* p_buff)
{
    int32_t ret;

    ASSERT(p_mtd);
    ASSERT(p_mtd->write_handle);
    ASSERT(p_buff);
    ASSERT(buff_len > 0);
    ret = p_mtd->write_handle(addr, (const uint8_t*)p_buff, buff_len);
    return (ret < 0) ? ret : ERR_MTD_SUCCESS;
}

// @brief 擦除存储设备
int32_t htd_dev_mtd_erase(const htd_mtd_handle_t* p_mtd, uint32_t addr, uint32_t len)
{
    int32_t ret;

    ASSERT(p_mtd != NULL);
    ASSERT(p_mtd->erase_handle);
    ASSERT(len > 0);
    ret = p_mtd->erase_handle(addr, len);
    return (ret < 0) ? ret : ERR_MTD_SUCCESS;
}

// @brief 往存储设备发送控制指令
int32_t htd_dev_mtd_control(const htd_mtd_handle_t* p_mtd, htd_mtd_cmd_t cmd, void* p_arg, uint32_t arg_len)
{
    ASSERT(p_mtd != NULL);
    ASSERT(p_mtd->control_handle);
    return p_mtd->control_handle(cmd, p_arg, arg_len);
}

// @brief 同步存储设备
int32_t htd_dev_mtd_sync(const htd_mtd_handle_t* p_mtd)
{
    ASSERT(p_mtd);
    ASSERT(p_mtd->control_handle);
    return p_mtd->control_handle(HTD_MTD_CMD_SYNC, NULL, 0);
}

// @brief 根据地址获取擦除单位
uint32_t htd_dev_mtd_erase_unit_get(const htd_mtd_handle_t* p_mtd, uint32_t addr)
{
    uint32_t arg = addr;
    if (htd_dev_mtd_control(p_mtd, HTD_MTD_CMD_ERASE_UNIT, &arg, sizeof(arg)) != ERR_MTD_SUCCESS) {
        return 0;
    }
    return arg;
}

// @brief 获取页大小
uint32_t htd_dev_mtd_page_size_get(const htd_mtd_handle_t* p_mtd, uint32_t addr)
{
    uint32_t arg = addr;
    if (htd_dev_mtd_control(p_mtd, HTD_MTD_CMD_PAGE_SIZE, &arg, sizeof(arg)) != ERR_MTD_SUCCESS) {
        return 0;
    }
    return arg;
}

// @brief 获取设备容量
uint32_t htd_dev_mtd_capacity_get(const htd_mtd_handle_t* p_mtd)
{
    uint32_t capacity = 0;
    if (htd_dev_mtd_control(p_mtd, HTD_MTD_CMD_CAPACITY, &capacity, sizeof(capacity)) != ERR_MTD_SUCCESS) {
        return 0;
    }
    return capacity;
}

// @brief 获取起始地址
uint32_t htd_dev_mtd_base_addr_get(const htd_mtd_handle_t* p_mtd)
{
    uint32_t base_addr = 0;
    if (htd_dev_mtd_control(p_mtd, HTD_MTD_CMD_BASE_ADDR, &base_addr, sizeof(base_addr)) != ERR_MTD_SUCCESS) {
        return 0;
    }
    return base_addr;
}

// @brief 判断地址是否符合
bool htd_dev_mtd_addr_is(const htd_mtd_handle_t* p_mtd, uint32_t start_addr, uint32_t end_addr)
{
    uint32_t base_addr;
    uint32_t capacity;

    ASSERT(p_mtd);
    base_addr = htd_dev_mtd_base_addr_get(p_mtd);
    capacity  = htd_dev_mtd_capacity_get(p_mtd);
    if (capacity == 0) {
        return false;
    }
    if (end_addr < start_addr) {
        return false;
    }
    if (end_addr == start_addr) {
        end_addr = start_addr + 1;
    }
    // the whole range must stay inside the device window
    return (start_addr >= base_addr) && (end_addr <= (base_addr + capacity));
}

// @brief 通过地址读取存储设备数据
int32_t htd_mtd_map_read(uint32_t addr, void* p_buff, uint32_t buff_len)
{
    const htd_mtd_handle_t* p_mtd = htd_dev_mtd_find(addr, buff_len);
    ASSERT(p_mtd);
    return htd_dev_mtd_read(p_mtd, addr, buff_len, p_buff);
}

// @brief 通过地址读取存储设备数据
int32_t htd_mtd_map_write(uint32_t addr, const void* p_buff, uint32_t buff_len)
{
    const htd_mtd_handle_t* p_mtd = htd_dev_mtd_find(addr, buff_len);
    ASSERT(p_mtd);
    return htd_dev_mtd_write(p_mtd, addr, buff_len, p_buff);
}

// @brief 通过地址读取存储设备数据
int32_t htd_mtd_map_erase(uint32_t addr, uint32_t buff_len)
{
    const htd_mtd_handle_t* p_mtd = htd_dev_mtd_find(addr, buff_len);
    ASSERT(p_mtd);
    return htd_dev_mtd_erase(p_mtd, addr, buff_len);
}




//////////////////////////////////////////////////////////////////////
// inflash and mtd share the same 32-bit length contract; the wrapper keeps the
// registration point independent of the driver signature
static int32_t mtd_inflash_read(uint32_t addr, uint8_t* p_buff, uint32_t buff_len)
{
    return htd_inflash_read(addr, p_buff, buff_len);
}

static int32_t mtd_inflash_write(uint32_t addr, const uint8_t* p_buff, uint32_t buff_len)
{
    return htd_inflash_write(addr, p_buff, buff_len);
}

static int32_t mtd_inflash_erase(uint32_t addr, uint32_t size)
{
    return htd_inflash_erase(addr, size);
}

// 将 inflash 注册到 mtd 中
static int32_t mtd_inflash_ctrl(htd_mtd_cmd_t cmd, void* p_arg, uint32_t arg_len)
{
    if (cmd == HTD_MTD_CMD_BASE_ADDR) {
        ASSERT(arg_len == sizeof(uint32_t));
        UINT32_VAL(p_arg) = htd_inflash_base_addr_get();
    } else if (cmd == HTD_MTD_CMD_CAPACITY) {
        ASSERT(arg_len == sizeof(uint32_t));
        UINT32_VAL(p_arg) = htd_inflash_capacity_get();
    } else if (cmd == HTD_MTD_CMD_ERASE_UNIT) {
        ASSERT(arg_len == sizeof(uint32_t));
        UINT32_VAL(p_arg) = htd_inflash_erase_unit_get(UINT32_VAL(p_arg));
    } else if (cmd == HTD_MTD_CMD_PAGE_SIZE) {
        // internal flash, page size equals erase unit
        ASSERT(arg_len == sizeof(uint32_t));
        UINT32_VAL(p_arg) = htd_inflash_erase_unit_get(UINT32_VAL(p_arg));
    }else if (cmd == HTD_MTD_CMD_SYNC) {
        return ERR_MTD_SUCCESS;
    } else {
        return ERR_MTD_INVALID_PARAM;
    }
    return ERR_MTD_SUCCESS;
}
HTD_MTD_HANDLE_REGISTER(inflash, mtd_inflash_read, mtd_inflash_write, mtd_inflash_erase, mtd_inflash_ctrl);



//////////////////////////////////////////////////////////////////////
#if defined(HTD_USING_NORFLASH)
// 将 norflash 注册到 mtd 中
static int32_t mtd_norflash_ctrl(htd_mtd_cmd_t cmd, void* p_arg, uint32_t arg_len)
{
    if (cmd == HTD_MTD_CMD_BASE_ADDR) {
        ASSERT(arg_len == sizeof(uint32_t));
        UINT32_VAL(p_arg) = htd_dev_norflash_map_saddr_get();
    } else if (cmd == HTD_MTD_CMD_CAPACITY) {
        ASSERT(arg_len == sizeof(uint32_t));
        UINT32_VAL(p_arg) = htd_dev_norflash_capacity_get();
    } else if (cmd == HTD_MTD_CMD_ERASE_UNIT) {
        ASSERT(arg_len == sizeof(uint32_t));
        UINT32_VAL(p_arg) = htd_dev_norflash_erase_unit_get();
    } else if (cmd == HTD_MTD_CMD_PAGE_SIZE) {
        ASSERT(arg_len == sizeof(uint32_t));
        UINT32_VAL(p_arg) = htd_dev_norflash_page_size_get();
    } else if (cmd == HTD_MTD_CMD_SYNC) {
        return ERR_MTD_SUCCESS;
    } else {
        return ERR_MTD_INVALID_PARAM;
    }
    return ERR_MTD_SUCCESS;
}
HTD_MTD_HANDLE_REGISTER(norflash, htd_dev_norflash_read, htd_dev_norflash_write, htd_dev_norflash_erase, mtd_norflash_ctrl);
#endif
