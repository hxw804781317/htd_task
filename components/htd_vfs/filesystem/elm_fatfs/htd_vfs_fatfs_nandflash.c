// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
//#define DEBUG_LVL   4
#define DEBUG_TAG              "fatfs.nand"
#include <htd_vfs_process.h>


#if defined(HTD_VFS_USING_ELM_FATFS) && defined(HTD_VFS_USING_NANDFLASH_DEV) && defined(HTD_USING_NANDFLASH)
#include <ff.h>
#include <diskio.h>
#include "htd_dev_nand_spi.h"
#include "htd_dev_nand_spi_dhara.h"

// FatFs 后端直接使用 DHARA 封装层：坏块管理、磨损均衡、逻辑页映射都在
// htd_dev_nandflash_* 内部完成，这里只做"扇区号 -> 逻辑页号"的直通。
typedef struct {
    elm_fatfs_dev_t dev;
    nandflash_handle_t* p_nandhandle;
} nandflash_dev_t;

// @brief 检查扇区范围是否有效
bool fatfs_nandflash_range_is_valid(const elm_fatfs_dev_t* p_dev, uint32_t sector, uint32_t count)
{
    if (count == 0) {
        return true;
    }
    if (p_dev->sector_count == 0 || sector >= p_dev->sector_count) {
        return false;
    }
    return count <= (p_dev->sector_count - sector);
}

// @brief 读数据
// @param sector 逻辑扇区号，与 DHARA 逻辑页号一一对应
static int32_t fatfs_nandflash_read(const elm_fatfs_dev_t* p_dev, uint8_t* buff, uint32_t sector, uint32_t count)
{
    ASSERT(buff);
    ASSERT(fatfs_nandflash_range_is_valid(p_dev, sector, count));

    const nandflash_dev_t* p_nand = (const nandflash_dev_t*)p_dev;
    int32_t ret = htd_dev_nandflash_page_read(p_nand->p_nandhandle, sector, buff, count);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        print_error("nand read failed. sector=%u, count=%u, ret=%d", sector, count, ret);
        return RES_ERROR;
    }
    return RES_OK;
}

// @brief 写数据
// @param sector 逻辑扇区号，与 DHARA 逻辑页号一一对应
static int32_t fatfs_nandflash_write(const elm_fatfs_dev_t* p_dev, const uint8_t* buff, uint32_t sector, uint32_t count)
{
    ASSERT(buff);
    ASSERT(fatfs_nandflash_range_is_valid(p_dev, sector, count));

    const nandflash_dev_t* p_nand = (const nandflash_dev_t*)p_dev;
    int32_t ret = htd_dev_nandflash_page_write(p_nand->p_nandhandle, sector, buff, count);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        print_error("nand write failed. sector=%u, count=%u, ret=%d", sector, count, ret);
        return RES_ERROR;
    }
    return RES_OK;
}

// @brief 同步
static int32_t fatfs_nandflash_sync(const elm_fatfs_dev_t* p_dev)
{
    const nandflash_dev_t* p_nand = (const nandflash_dev_t*)p_dev;
    int32_t ret = htd_dev_nandflash_sync(p_nand->p_nandhandle);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        print_error("nand sync failed. ret=%d", ret);
        return RES_ERROR;
    }
    return RES_OK;
}

// @brief 销毁文件系统设备
static void fatfs_nandflash_destroy(const elm_fatfs_dev_t* p_fatfs_dev)
{
    if (p_fatfs_dev) {
        nandflash_dev_t* p_nand = (nandflash_dev_t*)p_fatfs_dev;
        if (p_nand->p_nandhandle) {
            // close 内部会先 sync journal，再释放句柄并关闭底层设备
            htd_dev_nandflash_close(p_nand->p_nandhandle);
            p_nand->p_nandhandle = NULL;
        }
        htd_free(p_nand);
    }
}

// @brief 创建 nandflash_dhara 文件系统设备
// @param start_block_id 起始物理块号，block_count 块数量，gc_ratio dhara 垃圾回收参数
elm_fatfs_dev_t* vfs_fatfs_nandflash_dhara_create(uint8_t disk_idx, uint32_t start_block_id, uint32_t block_count, uint8_t gc_ratio)
{
    if (disk_idx >= FF_VOLUMES || block_count == 0) {
        print_error("error. disk_idx=%u, block_count=%d", disk_idx, block_count);
        return NULL;
    }
    
    // gc_ratio 表示"每多少块拿出一块做 GC"，必须小于总块数
    if (gc_ratio >= block_count) {
        print_error("invalid dhara gc_ratio=%u, block_count=%u", gc_ratio, block_count);
        return NULL;
    }

    nandflash_handle_t* p_nandhandle = htd_dev_nandflash_open(gc_ratio, start_block_id, block_count);
    if (p_nandhandle == NULL) {
        print_error("nand open failed. start=%u, count=%u, gc=%u", start_block_id, block_count, gc_ratio);
        return NULL;
    }

    uint32_t page_size = htd_nandflash_phy_page_size_get();
    uint32_t page_count = htd_dev_nandflash_page_count_get(p_nandhandle);
    uint32_t block_size = htd_nandflash_phy_block_size_get();

    // FatFs 的扇区大小必须是 2 的幂，且落在 FF_MIN_SS..FF_MAX_SS
    if (page_size < FF_MIN_SS || page_size > FF_MAX_SS || (page_size & (page_size - 1)) != 0) {
        print_error("invalid nand page_size=%u", page_size);
        htd_dev_nandflash_close(p_nandhandle);
        return NULL;
    }
    if (page_count == 0) {
        print_error("nand logical page count is 0. block_count=%u", block_count);
        htd_dev_nandflash_close(p_nandhandle);
        return NULL;
    }

    nandflash_dev_t* p_dev = htd_malloc(sizeof(nandflash_dev_t));
    if (!p_dev) {
        htd_dev_nandflash_close(p_nandhandle);
        return NULL;
    }
    htd_memset(p_dev, 0, sizeof(nandflash_dev_t));

    // 一个物理块包含多少页，对应 FatFs 的 GET_BLOCK_SIZE
    uint32_t pages_per_block = (block_size > page_size) ? (block_size / page_size) : 1;
    if (pages_per_block > 0x3FF) {
        pages_per_block = 0x3FF;
    }

    p_dev->p_nandhandle = p_nandhandle;
    p_dev->dev.disk_idx = disk_idx;
    p_dev->dev.erase_sector_count = pages_per_block;
    p_dev->dev.sector_size = page_size;
    p_dev->dev.sector_count = page_count;
    p_dev->dev.write_handle = fatfs_nandflash_write;
    p_dev->dev.read_handle = fatfs_nandflash_read;
    p_dev->dev.sync_handle = fatfs_nandflash_sync;
    p_dev->dev.destroy_handle = fatfs_nandflash_destroy;
    p_dev->dev.user_data_size = sizeof(nandflash_dev_t);
    p_dev->dev.p_user_data = p_dev;
    p_dev->dev.phy_addr = 0;

    print_log("nand fatfs dev. disk=%u, sector_size=%u, sector_count=%u, erase_sectors=%u",
              p_dev->dev.disk_idx, p_dev->dev.sector_size, p_dev->dev.sector_count, p_dev->dev.erase_sector_count);
    return &p_dev->dev;
}

// @brief 销毁文件系统设备
int32_t vfs_fatfs_nandflash_dhara_destroy(elm_fatfs_dev_t* p_fatfs_dev)
{
    if (p_fatfs_dev && p_fatfs_dev->destroy_handle) {
        p_fatfs_dev->destroy_handle(p_fatfs_dev);
    }
    return RES_OK;
}
#endif /*defined(HTD_VFS_USING_ELM_FATFS) && defined(HTD_VFS_USING_NANDFLASH_DEV) && defined(HTD_USING_NANDFLASH)*/

