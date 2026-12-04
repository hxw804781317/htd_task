// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL       4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "nand.dhara"
#include "htd_device.h"
#include "htd_dev_nand_spi.h"
#include "htd_dev_nand_spi_dhara.h"


///////////////////////////////////////////////////////////////
#include "dhara_port.h"
#include "map.h"

typedef struct {
    struct dhara_map dhara_map;
    struct dhara_nand dhara_dev;
    uint8_t gc_ratio;
    uint32_t page_count;
    //uint32_t page_size;
    uint8_t* dhara_page_buff;
} dhara_nandflash_handle_t;

// @brief 把 dhara 错误码转换成驱动错误码
static int32_t dhara_nandflash_error_map(dhara_error_t err_code)
{
    switch (err_code) {
        case DHARA_E_BAD_BLOCK: 
            return NANDFLASH_ERR_BAD_BLOCK;
        case DHARA_E_ECC:       
            return NANDFLASH_ERR_ECC;
        case DHARA_E_NONE:      
            return NANDFLASH_ERR_SUCCESS;
        default:                
            return NANDFLASH_ERR_FAILED;
    }
}

// @brief 检查扇区范围是否有效
static bool dhara_nandflash_range_is_valid(const dhara_nandflash_handle_t* p_handle, uint32_t page_id, uint32_t count)
{
    if (count == 0) {
        return true;
    }
    if (page_id >= p_handle->page_count) {
        return false;
    }
    return count <= (p_handle->page_count - page_id);
}

// @brief 释放初始化失败或去初始化时的句柄
static void dhara_nandflash_handle_free(dhara_nandflash_handle_t* p_handle)
{
    if (p_handle) {
        htd_free(p_handle);
    }
}

// @brief 打开 nandflash 
// @param start_block_id 物理id
// @return 成功返回操作句柄，失败返回空
nandflash_handle_t* htd_dev_nandflash_open(uint8_t gc_ratio, uint32_t start_block_id, uint32_t block_count)
{
    if (gc_ratio == 0) {
        gc_ratio = 1;
    }

    int32_t ret = spi_nandflash_dev_init();
    if (ret != NANDFLASH_ERR_SUCCESS) {
        return NULL;
    }

    const nandspi_chip_info_t* p_info = spi_nandflash_dev_chip_info_get();
    if (!p_info) {
        spi_nandflash_dev_uninit();
        return NULL;
    }
    
    // 判断输入的块数是否符合要求
    if (block_count == 0 || start_block_id >= p_info->num_blocks || block_count > (p_info->num_blocks - start_block_id)) {
        print_error("nand block range out of device. start=%u, count=%u, total=%u",
                    start_block_id, block_count, p_info->num_blocks);
        spi_nandflash_dev_uninit();
        return NULL;
    }
    
    dhara_nandflash_handle_t* p_handle = htd_malloc(sizeof(dhara_nandflash_handle_t) + p_info->page_size);
    if (!p_handle) {
        spi_nandflash_dev_uninit();
        return NULL;
    }
    htd_memset(p_handle, 0, sizeof(dhara_nandflash_handle_t) + p_info->page_size);

    // 先把 Dhara 依赖的几何参数填好，再初始化 journal/map。
    p_handle->dhara_dev.p_dev = p_handle;
    p_handle->dhara_dev.log2_page_size = p_info->log2_page_size;
    p_handle->dhara_dev.log2_ppb = p_info->log2_ppb;
    p_handle->dhara_dev.start_block_id = start_block_id;
    p_handle->dhara_dev.num_blocks = block_count;
    p_handle->dhara_page_buff = (uint8_t*)(p_handle + 1);
    htd_memset(p_handle->dhara_page_buff, 0xFF, p_info->page_size);
    dhara_map_init(&p_handle->dhara_map, &p_handle->dhara_dev, p_handle->dhara_page_buff, gc_ratio);
    
    dhara_error_t err_code = DHARA_E_NONE;
    spi_nandflash_dev_lock();
    int32_t resume_ret = dhara_map_resume(&p_handle->dhara_map, &err_code);
    spi_nandflash_dev_unlock();
    if (0 != resume_ret) {
        // 空片首次使用时 DHARA 找不到 checkpoint，这是正常路径；
        // 此时把 journal 显式清空，后续写入会建立新的 checkpoint。
        if (err_code == DHARA_E_NOT_FOUND || err_code == DHARA_E_TOO_BAD || err_code == DHARA_E_RECOVER) {
            print_warning("dhara no checkpoint, treat as blank nand. err=%s", dhara_strerror(err_code));
            dhara_map_clear(&p_handle->dhara_map);
        } else {
            print_error("dhara resume failed. %s", dhara_strerror(err_code));
            dhara_nandflash_handle_free(p_handle);
            spi_nandflash_dev_uninit();
            return NULL;
        }
    }
    
    p_handle->gc_ratio = gc_ratio;
    p_handle->page_count = dhara_map_capacity(&p_handle->dhara_map);
    if (p_handle->page_count == 0) {
        print_error("dhara capacity is 0, block_count=%u", p_info->num_blocks);
        dhara_nandflash_handle_free(p_handle);
        spi_nandflash_dev_uninit();
        return NULL;
    }
    htd_print("page_count=%u, err_code=%d\n", p_handle->page_count, err_code);
    return p_handle;
}

// @brief 关闭
int32_t htd_dev_nandflash_close(nandflash_handle_t* p_nandhandle)
{
    ASSERT(p_nandhandle);
    dhara_nandflash_handle_t* p_handle = (dhara_nandflash_handle_t*)p_nandhandle;

    // 尽量把 journal 落盘；即使失败也要释放句柄并关闭底层设备。
    dhara_error_t err_code = DHARA_E_NONE;
    spi_nandflash_dev_lock();
    int32_t sync_ret = dhara_map_sync(&p_handle->dhara_map, &err_code);
    spi_nandflash_dev_unlock();
    if (sync_ret != 0) {
        print_error("dhara sync before uninit failed. %s", dhara_strerror(err_code));
    }

    dhara_nandflash_handle_free(p_handle);
    int32_t uninit_ret = spi_nandflash_dev_uninit();
    if (sync_ret != 0) {
        return dhara_nandflash_error_map(err_code);
    }
    return uninit_ret;
}

// @brief 读数据
int32_t htd_dev_nandflash_page_read(nandflash_handle_t* p_nandhandle, uint32_t page_id, uint8_t* p_data, uint32_t page_count)
{
    ASSERT(p_nandhandle);
    if (page_count == 0) {
        return NANDFLASH_ERR_SUCCESS;
    }

    dhara_nandflash_handle_t* p_handle = (dhara_nandflash_handle_t*)p_nandhandle;
    if (p_data == NULL || !dhara_nandflash_range_is_valid(p_handle, page_id, page_count)) {
        print_error("dhara read invalid param. page_id=%u, count=%u", page_id, page_count);
        return NANDFLASH_ERR_INVALID_PARAM;
    }

    spi_nandflash_dev_lock();
    dhara_error_t err_code = DHARA_E_NONE;
    uint32_t page_size = 1 << p_handle->dhara_dev.log2_page_size;
    while (page_count--) {
        print_debug("dhara read. page_id=%d, page_size=%d", page_id, page_size);
        if (0 != dhara_map_read(&p_handle->dhara_map, page_id, p_data, &err_code)) {
            print_error("dhara read failed. %s", dhara_strerror(err_code));
            spi_nandflash_dev_unlock();
            return dhara_nandflash_error_map(err_code);
        }
        p_data += page_size;
        page_id++;
    }
    spi_nandflash_dev_unlock();
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 写数据
int32_t htd_dev_nandflash_page_write(nandflash_handle_t* p_nandhandle, uint32_t page_id, const uint8_t* p_data, uint32_t page_count)
{
    ASSERT(p_nandhandle);
    if (page_count == 0) {
        return NANDFLASH_ERR_SUCCESS;
    }
    
    dhara_nandflash_handle_t* p_handle = (dhara_nandflash_handle_t*)p_nandhandle;
    if (p_data == NULL || !dhara_nandflash_range_is_valid(p_handle, page_id, page_count)) {
        print_error("dhara write invalid param. page_id=%u, count=%u", page_id, page_count);
        return NANDFLASH_ERR_INVALID_PARAM;
    }

    spi_nandflash_dev_lock();
    dhara_error_t err_code = DHARA_E_NONE;
    uint32_t page_size = 1 << p_handle->dhara_dev.log2_page_size;
    while (page_count--) {
        print_debug("dhara write. page_id=%d, page_size=%d", page_id, page_size);
        if (0 != dhara_map_write(&p_handle->dhara_map, page_id, p_data, &err_code)) {
            print_error("dhara write failed. %s", dhara_strerror(err_code));
            spi_nandflash_dev_unlock();
            return dhara_nandflash_error_map(err_code);
        }
        p_data += page_size;
        page_id++;
    }
    spi_nandflash_dev_unlock();
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 同步
int32_t htd_dev_nandflash_sync(nandflash_handle_t* p_nandhandle)
{
    ASSERT(p_nandhandle);
    dhara_nandflash_handle_t* p_handle = (dhara_nandflash_handle_t*)p_nandhandle;
    spi_nandflash_dev_lock();
    dhara_error_t err_code = DHARA_E_NONE;
    if (0 != dhara_map_sync(&p_handle->dhara_map, &err_code)) {
        print_error("dhara sync failed. %s", dhara_strerror(err_code));
        spi_nandflash_dev_unlock();
        return dhara_nandflash_error_map(err_code);
    }
    spi_nandflash_dev_unlock();
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 删除一个逻辑扇区
int32_t htd_dev_nandflash_trim(nandflash_handle_t* p_nandhandle, uint32_t page_id)
{
    ASSERT(p_nandhandle);
    dhara_nandflash_handle_t* p_handle = (dhara_nandflash_handle_t*)p_nandhandle;
    if (page_id >= p_handle->page_count) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }

    dhara_error_t err_code = DHARA_E_NONE;
    spi_nandflash_dev_lock();
    if (0 != dhara_map_trim(&p_handle->dhara_map, page_id, &err_code)) {
        print_error("dhara trim failed. %s", dhara_strerror(err_code));
        spi_nandflash_dev_unlock();
        return dhara_nandflash_error_map(err_code);
    }
    spi_nandflash_dev_unlock();
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 碎片整理
int32_t htd_dev_nandflash_gc(nandflash_handle_t* p_nandhandle)
{
    ASSERT(p_nandhandle);
    dhara_nandflash_handle_t* p_handle = (dhara_nandflash_handle_t*)p_nandhandle;
    dhara_error_t err_code = DHARA_E_NONE;
    spi_nandflash_dev_lock();
    if (0 != dhara_map_gc(&p_handle->dhara_map, &err_code)){
        spi_nandflash_dev_unlock();
        return dhara_nandflash_error_map(err_code);
    }
    spi_nandflash_dev_unlock();
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 获取 Dhara 可用的逻辑容量
int32_t htd_dev_nandflash_capacity_get(nandflash_handle_t* p_nandhandle, uint64_t* bytes)
{
    ASSERT(p_nandhandle);
    if (bytes) {
        dhara_nandflash_handle_t* p_handle = (dhara_nandflash_handle_t*)p_nandhandle;
        uint32_t page_size = (1 << p_handle->dhara_dev.log2_page_size);
        *bytes = p_handle->page_count * page_size;
    }
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 获取 Dhara 可用的逻辑页数量
uint32_t htd_dev_nandflash_page_count_get(nandflash_handle_t* p_nandhandle)
{
    ASSERT(p_nandhandle);
    dhara_nandflash_handle_t* p_handle = (dhara_nandflash_handle_t*)p_nandhandle;
    return p_handle->page_count;
}




// 不包含DHARA的接口操作，nandflash裸操作接口
//////////////////////////////////////////////////////////////////////
// @brief 初始化
int32_t htd_nandflash_init(void)
{
    return spi_nandflash_dev_init();
}

// @brief 去初始化
int32_t htd_nandflash_uninit(void)
{
    return spi_nandflash_dev_uninit();
}

// @brief 标记坏块
int32_t htd_nandflash_phy_block_bad_mark(uint32_t block_id)
{
    spi_nandflash_dev_lock();
    int32_t ret = spi_nandflash_dev_block_bad_mark(block_id);
    spi_nandflash_dev_unlock();
    return ret;
}

// @brief 判断是否为坏块
int32_t htd_nandflash_phy_block_is_bad(uint32_t block_id)
{
    spi_nandflash_dev_lock();
    int32_t ret = spi_nandflash_dev_block_is_bad(block_id);
    spi_nandflash_dev_unlock();
    return ret;
}

// @brief 擦除块
int32_t htd_nandflash_phy_block_erase(uint32_t block_id)
{
    spi_nandflash_dev_lock();
    int32_t ret = spi_nandflash_dev_block_erase(block_id);
    spi_nandflash_dev_unlock();
    return ret;
}

// @brief 擦除整个芯片
int32_t htd_nandflash_chip_erase(void)
{
    spi_nandflash_dev_lock();
    int32_t ret = spi_nandflash_dev_chip_erase();
    spi_nandflash_dev_unlock();
    return ret;
}

// @brief 判断页是否空闲
bool htd_nandflash_phy_page_is_free(uint32_t page_id)
{
    spi_nandflash_dev_lock();
    int32_t ret = spi_nandflash_dev_page_is_free(page_id);
    spi_nandflash_dev_unlock();
    return ret;
}

// @brief 读数据
// @param page_id 物理页id
int32_t htd_nandflash_phy_page_read(uint32_t page_id, uint32_t offset, uint8_t *p_data, uint32_t data_len)
{
    spi_nandflash_dev_lock();
    int32_t ret = spi_nandflash_dev_page_read(page_id, offset, p_data, data_len);
    spi_nandflash_dev_unlock();
    return ret;
}

// @brief 写数据
// @param page_id 物理页id
int32_t htd_nandflash_phy_page_write(uint32_t page_id, const uint8_t* p_data)
{
    spi_nandflash_dev_lock();
    int32_t ret = spi_nandflash_dev_page_write(page_id, p_data);
    spi_nandflash_dev_unlock();
    return ret;
}

// @brief 页拷贝
int32_t htd_nandflash_phy_page_copy(uint32_t page_dst, uint32_t page_src)
{
    spi_nandflash_dev_lock();
    int32_t ret = spi_nandflash_dev_page_copy(page_dst, page_src);
    spi_nandflash_dev_unlock();
    return ret;
}

// @brief 获取整个nandflash的物理块数量
uint32_t htd_nandflash_phy_block_count_get(void)
{
    const nandspi_chip_info_t *p_info = spi_nandflash_dev_chip_info_get();
    return p_info->num_blocks;
}

// @brief 获取nandflash页数据区大小（不含 OOB）
uint32_t htd_nandflash_phy_page_size_get(void)
{
    const nandspi_chip_info_t *p_info = spi_nandflash_dev_chip_info_get();
    return p_info->page_size;
}

// @brief 获取每页 OOB 大小
uint32_t htd_nandflash_phy_oob_size_get(void)
{
    const nandspi_chip_info_t *p_info = spi_nandflash_dev_chip_info_get();
    return p_info ? p_info->oob_size : 0;
}

// @brief 获取块大小（仅主数据区）
uint32_t htd_nandflash_phy_block_size_get(void)
{
    const nandspi_chip_info_t *p_info = spi_nandflash_dev_chip_info_get();
    return p_info ? p_info->block_size : 0;
}


