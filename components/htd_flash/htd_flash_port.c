// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4
#define DEBUG_TAG              "flash.port"
#include "htd_flash_common.h"
#include "htd_dev_mtd.h"

//////////////////////////////////////////////////////////////////
// 这里是与驱动对接的唯一一层，也是唯一检查驱动返回值的地方。
// 驱动不能完成请求就是驱动坏了，就地停住；上层调用不再判断错误码。

// @brief 写入
static int32_t _flash_write(const flash_handle_t* p_fhandle, uint32_t addr, const uint8_t* p_buff, uint32_t buff_len)
{
    int32_t ret = htd_dev_mtd_write((htd_mtd_handle_t*)p_fhandle->p_user_data, addr, buff_len, p_buff);
    ASSERT(ret == (int32_t)buff_len);
    return ret;
}

// @brief 读取
static int32_t _flash_read(const flash_handle_t* p_fhandle, uint32_t addr, uint8_t* p_buff, uint32_t buff_len)
{
    int32_t ret = htd_dev_mtd_read((htd_mtd_handle_t*)p_fhandle->p_user_data, addr, buff_len, p_buff);
    ASSERT(ret == (int32_t)buff_len);
    return ret;
}

// @brief 擦除
static int32_t _flash_erase(const flash_handle_t* p_fhandle, uint32_t addr, uint32_t size)
{
    int32_t ret = htd_dev_mtd_erase((htd_mtd_handle_t*)p_fhandle->p_user_data, addr, size);
    ASSERT(ret == (int32_t)size);
    return ret;
}

// @brief 同步
static int32_t _flash_sync(const flash_handle_t* p_fhandle)
{
    int32_t ret = htd_dev_mtd_sync((htd_mtd_handle_t*)p_fhandle->p_user_data);
    ASSERT(ret == ERR_MTD_SUCCESS);
    return ret;
}

// @brief 初始化 flash_handle_t
int32_t htd_flash_handle_init(flash_handle_t* p_flash_handle, uint32_t start_addr, uint32_t len)
{
    const htd_mtd_handle_t* p_mtd = htd_dev_mtd_find(start_addr, len);
    if (p_mtd == NULL) {
        print_error("no mtd device covers addr=0x%08x, len=0x%08x", start_addr, len);
        return ERR_FLASH_NOT_FOUND;
    }
    
    // the handle only forwards to the mtd object, it never modifies it
    p_flash_handle->p_user_data = (void*)(uintptr_t)p_mtd;
    p_flash_handle->start = start_addr;
    p_flash_handle->end = start_addr + len;
    p_flash_handle->page_size = htd_dev_mtd_page_size_get(p_mtd, start_addr);
    p_flash_handle->erase_unit = htd_dev_mtd_erase_unit_get(p_mtd, start_addr);
    p_flash_handle->flash_read = _flash_read;
    p_flash_handle->flash_erase = _flash_erase;
    p_flash_handle->flash_write = _flash_write;
    p_flash_handle->flash_sync = _flash_sync;
    ASSERT(p_flash_handle->page_size);
    ASSERT(p_flash_handle->erase_unit);
    ASSERT(p_flash_handle->page_size <= p_flash_handle->erase_unit);
    return ERR_FLASH_SUCCESS;
}

