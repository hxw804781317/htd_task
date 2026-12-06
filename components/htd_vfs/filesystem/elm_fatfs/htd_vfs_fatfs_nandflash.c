// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
//#define DEBUG_LVL   4
#define DEBUG_TAG              "fatfs.nand"
#include <htd_vfs_process.h>


#if defined(HTD_VFS_USING_ELM_FATFS) && defined(HTD_VFS_USING_NANDFLASH_DEV) && defined(HTD_USING_NANDFLASH)
#include <ff.h>
#include <diskio.h>
#include "htd_dev_nand_spi.h"
#include "dhara_port.h"
#include "map.h"

typedef struct {
    elm_fatfs_dev_t dev;
    struct dhara_map dhara_map;
    struct dhara_nand dhara_nand;
    uint8_t page_buffer[];
} nandflash_dhara_dev_t;

// @brief 计算 floor(log2(n))；n 必须大于 0
static uint8_t nandflash_log2_u32(uint32_t n)
{
    uint8_t log = 0;
    while (n > 1) {
        n >>= 1;
        log++;
    }
    return log;
}

// @brief 检查扇区范围是否有效
static bool fatfs_nandflash_dhara_range_is_valid(const elm_fatfs_dev_t* p_dev, uint32_t sector, uint32_t count)
{
    if (count == 0) {
        return true;
    }
    if (sector >= p_dev->sector_count) {
        return false;
    }
    return count <= (p_dev->sector_count - sector);
}

// @brief 读数据
static int32_t fatfs_nandflash_dhara_read(const elm_fatfs_dev_t* p_dev, uint8_t *buff, uint32_t sector, uint32_t count)
{
    if (buff == NULL || !fatfs_nandflash_dhara_range_is_valid(p_dev, sector, count)) {
        print_error("dhara read invalid param. sector=%u, count=%u", sector, count);
        return RES_PARERR;
    }
    dhara_error_t err_code = DHARA_E_NONE;
    while (count--) {
        print_debug("dhara read. sector=%d, sector_size=%d", sector, p_dev->sector_size);
        if (0 != dhara_map_read((struct dhara_map*)p_dev->p_user_data, sector, buff, &err_code)) {
            print_error("dhara read failed. %s", dhara_strerror(err_code));
            return -1;
        }
        buff += p_dev->sector_size;
        sector++;
    }
    return 0;
}

// @brief 写数据
static int32_t fatfs_nandflash_dhara_write(const elm_fatfs_dev_t* p_dev, const uint8_t *buff, uint32_t sector, uint32_t count)
{
    if (buff == NULL || !fatfs_nandflash_dhara_range_is_valid(p_dev, sector, count)) {
        print_error("dhara write invalid param. sector=%u, count=%u", sector, count);
        return RES_PARERR;
    }
    dhara_error_t err_code = DHARA_E_NONE;
    while (count--) {
        print_debug("dhara write. sector=%d, sector_size=%d", sector, p_dev->sector_size);
        if (0 != dhara_map_write((struct dhara_map*)p_dev->p_user_data, sector, buff, &err_code)) {
            print_error("dhara write failed. %s", dhara_strerror(err_code));
            return -1;
        }
        buff += p_dev->sector_size;
        sector++;
    }
    return 0;
}

// @brief 同步
static int32_t fatfs_nandflash_dhara_sync(const elm_fatfs_dev_t* p_dev)
{
    dhara_error_t err_code = DHARA_E_NONE;
    if (0 != dhara_map_sync((struct dhara_map*)p_dev->p_user_data, &err_code)) {
        print_error("dhara sync failed. %s", dhara_strerror(err_code));
        return -1;
    }
    return 0;
}

// @brief 销毁 nandflash_dhara 文件系统设备
static void fatfs_nandflash_dhara_destroy(const elm_fatfs_dev_t* p_fatfs_dev)
{
    if (p_fatfs_dev) {
        nandflash_dhara_dev_t* p_dev = (nandflash_dhara_dev_t*)p_fatfs_dev;
        dhara_error_t err_code = DHARA_E_NONE;
        dhara_map_sync(&p_dev->dhara_map, &err_code);
        htd_free(p_dev);
    }
}

// @brief 创建 nandflash_dhara 文件系统设备
// @param start_block_id 起始块id，block_count 块数量， gc_ratio dhara垃圾回收参数
elm_fatfs_dev_t* vfs_fatfs_nandflash_dhara_create(uint8_t disk_idx, uint32_t start_block_id, uint32_t block_count, uint8_t gc_ratio)
{
    if (disk_idx >= FF_VOLUMES) {
        print_error("invalid disk_idx=%u", disk_idx);
        return NULL;
    }

    // 分区 map 仍然使用底层 nandspi 接口；如果没有初始化过，这里补一次。
    if (spi_nandflash_dev_init() != NANDFLASH_ERR_SUCCESS) {
        print_error("nandspi init failed");
        return NULL;
    }

    const nandspi_chip_info_t* p_info = spi_nandflash_dev_chip_info_get();
    if (!p_info) {
        print_error("nandspi chip info is null");
        return NULL;
    }

    uint32_t page_size = p_info->page_size;
    if (page_size < FF_MIN_SS || page_size > FF_MAX_SS || (page_size & (page_size - 1)) != 0) {
        print_error("invalid nand page_size=%u", page_size);
        return NULL;
    }
    uint32_t pages_per_block = (uint32_t)1u << p_info->log2_ppb;
    if (pages_per_block == 0 || (pages_per_block & (pages_per_block - 1)) != 0) {
        print_error("invalid nand pages_per_block=%u", pages_per_block);
        return NULL;
    }
    uint32_t total_blocks = p_info->num_blocks;
    if (block_count == 0 || start_block_id >= total_blocks || block_count > (total_blocks - start_block_id)) {
        print_error("nand block range out of device. start=%u, count=%u, total=%u",
                    start_block_id, block_count, total_blocks);
        return NULL;
    }
    if (gc_ratio >= block_count) {
        print_error("invalid dhara gc_ratio=%u, block_count=%u", gc_ratio, block_count);
        return NULL;
    }

    nandflash_dhara_dev_t* p_dev = htd_malloc(sizeof(nandflash_dhara_dev_t) + page_size);
    if (!p_dev) {
        return NULL;
    }
    htd_memset(p_dev, 0, sizeof(nandflash_dhara_dev_t) + page_size);

    p_dev->dev.disk_idx = disk_idx;
    p_dev->dev.sector_size = page_size;
    p_dev->dev.erase_sector_count = (pages_per_block > 0x3FFu) ? 0x3FFu : pages_per_block;
    p_dev->dev.write_handle = fatfs_nandflash_dhara_write;
    p_dev->dev.read_handle = fatfs_nandflash_dhara_read;
    p_dev->dev.destroy_handle = fatfs_nandflash_dhara_destroy;
    p_dev->dev.sync_handle = fatfs_nandflash_dhara_sync;
    p_dev->dev.user_data_size = sizeof(struct dhara_map) + sizeof(struct dhara_nand) + page_size;
    p_dev->dev.p_user_data = &p_dev->dhara_map;

    p_dev->dhara_nand.start_block_id = start_block_id;
    p_dev->dhara_nand.num_blocks = block_count;
    p_dev->dhara_nand.log2_page_size = nandflash_log2_u32(page_size);
    p_dev->dhara_nand.log2_ppb = nandflash_log2_u32(pages_per_block);
    htd_memset(p_dev->page_buffer, 0xFF, page_size);

    dhara_map_init(&p_dev->dhara_map, &p_dev->dhara_nand, p_dev->page_buffer, gc_ratio);

    dhara_error_t err_code = DHARA_E_NONE;
    if (0 != dhara_map_resume(&p_dev->dhara_map, &err_code)) {
        // 空片首次使用找不到 checkpoint 是正常路径。
        if (err_code == DHARA_E_TOO_BAD || err_code == DHARA_E_NOT_FOUND || err_code == DHARA_E_RECOVER) {
            print_warning("dhara no checkpoint, treat as blank nand. err=%s", dhara_strerror(err_code));
            dhara_map_clear(&p_dev->dhara_map);
        } else {
            print_error("dhara resume failed. %s", dhara_strerror(err_code));
            htd_free(p_dev);
            return NULL;
        }
    }

    p_dev->dev.sector_count = dhara_map_capacity(&p_dev->dhara_map);
    if (p_dev->dev.sector_count == 0) {
        print_error("dhara capacity is 0, block_count=%u", block_count);
        htd_free(p_dev);
        return NULL;
    }
    htd_print("sector_count=%u, err_code=%d\n", p_dev->dev.sector_count, err_code);
    return &p_dev->dev;
}

// @brief 销毁文件系统设备
int32_t vfs_fatfs_nandflash_dhara_destroy(elm_fatfs_dev_t* p_fatfs_dev)
{
    if (p_fatfs_dev) {
        p_fatfs_dev->destroy_handle(p_fatfs_dev);
    }
    return RES_OK;
}





#endif /*defined(HTD_VFS_USING_ELM_FATFS) && defined(HTD_VFS_USING_NANDFLASH_DEV) && defined(HTD_USING_NANDFLASH)*/

