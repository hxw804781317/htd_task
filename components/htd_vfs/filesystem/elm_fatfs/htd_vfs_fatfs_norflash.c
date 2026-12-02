// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4
#define DEBUG_TAG              "fatfs.nor"
#include <htd_vfs_process.h>

// 不推荐这种搭配方式，只读文件系统或者要求在windows桌面兼容场景时使用
#if defined(HTD_VFS_USING_NORFLASH_DEV) && defined(HTD_VFS_USING_ELM_FATFS) && defined(HTD_USING_NORFLASH)
#include <ff.h>
#include <diskio.h>

// @brief 检查扇区范围是否有效
static bool fatfs_norflash_range_is_valid(const elm_fatfs_dev_t* p_dev, uint32_t sector, uint32_t count)
{
    if (count == 0) {
        return true;
    }
    if (sector >= p_dev->sector_count) {
        return false;
    }
    return count <= (p_dev->sector_count - sector);
}

// @brief 读扇区数据
// @param sector 第几个扇区，count 多少个扇区
static int32_t fatfs_norflash_read(const elm_fatfs_dev_t* p_dev, uint8_t *buff, uint32_t sector, uint32_t count)
{
    if (buff == NULL || !fatfs_norflash_range_is_valid(p_dev, sector, count)) {
        print_error("disk read invalid param. sector=%u, count=%u", sector, count);
        return RES_PARERR;
    }
    if (count == 0) {
        return 0;
    }

    uint32_t addr = p_dev->phy_addr + sector * p_dev->sector_size;
    int32_t buff_len = p_dev->sector_size * count;
    int32_t ret = vfs_norflash_read(addr, buff, buff_len);      // norflash 驱动接口
    if (buff_len != ret) {
        print_error("disk read failed. ret=%d, buff_len=%d", ret, buff_len);
        return RES_ERROR;
    }
    return 0;
}

// @brief 写扇区数据
static int32_t fatfs_norflash_write(const elm_fatfs_dev_t* p_dev, const uint8_t *buff, uint32_t sector, uint32_t count)
{
    if (buff == NULL || !fatfs_norflash_range_is_valid(p_dev, sector, count)) {
        print_error("disk write invalid param. sector=%u, count=%u", sector, count);
        return RES_PARERR;
    }
    if (count == 0) {
        return 0;
    }

    uint32_t addr = p_dev->phy_addr + sector * p_dev->sector_size;
    int32_t buff_len = p_dev->sector_size * count;

    // 一次写入可能跨多个擦除单位，必须把本次写入覆盖的所有扇区都擦除，
    int32_t ret = vfs_norflash_erase(addr, p_dev->sector_size * count);
    if (ret < 0) {
        print_error("disk erase failed. ret=%d, addr=0x%08x, len=%d", ret, addr, buff_len);
        return RES_ERROR;
    }

    ret = vfs_norflash_write(addr, buff, buff_len);     // norflash 驱动接口
    if (buff_len != ret) {
        print_error("disk write failed. ret=%d, buff_len=%d", ret, buff_len);
        return RES_ERROR;
    }
    return 0;
}

// @brief 同步
static int32_t fatfs_norflash_sync(const elm_fatfs_dev_t* p_dev)
{
    (void)p_dev;
    return 0;
}

// @brief 销毁 norflash 文件系统设备
static void fatfs_norflash_destroy(const elm_fatfs_dev_t* p_fatfs_dev)
{
    if (p_fatfs_dev) {
        htd_free(p_fatfs_dev);
    }
}

// @brief 创建 norflash 文件系统设备
// @param start_addr 相对地址，size 大小
elm_fatfs_dev_t* vfs_fatfs_norflash_create(uint8_t disk_idx, uint32_t start_addr, uint32_t size)
{
    if (disk_idx >= FF_VOLUMES) {
        print_error("invalid disk_idx=%u", disk_idx);
        return NULL;
    }

    uint32_t sector_size = vfs_norflash_erase_unit_get();
    if (sector_size == 0 || sector_size > 0xFFFF || (sector_size & (sector_size - 1)) != 0) {
        print_error("invalid norflash sector_size=%u", sector_size);
        return NULL;
    }

    uint32_t capacity = vfs_norflash_capacity_get ();
    if (size == 0 || (start_addr & (sector_size - 1)) != 0 || (size & (sector_size - 1)) != 0) {
        print_error("invalid norflash range. start_addr=0x%08x, size=%u, sector_size=%u",
                    start_addr, size, sector_size);
        return NULL;
    }
    if (start_addr >= capacity || size > (capacity - start_addr)) {
        print_error("norflash range out of device. start_addr=0x%08x, size=%u, capacity=%u",
                    start_addr, size, capacity);
        return NULL;
    }

    elm_fatfs_dev_t* p_fatfs_dev = (elm_fatfs_dev_t*)htd_malloc(sizeof(elm_fatfs_dev_t));
    if (p_fatfs_dev == NULL) {
        print_error("alloc elm_fatfs_dev_t failed.");
        return NULL;
    }
    htd_memset(p_fatfs_dev, 0, sizeof(elm_fatfs_dev_t));
    p_fatfs_dev->disk_idx = disk_idx;
    p_fatfs_dev->sector_size = sector_size;
    p_fatfs_dev->sector_count = size / sector_size;
    p_fatfs_dev->erase_sector_count = 1;
    p_fatfs_dev->phy_addr = vfs_norflash_phy_saddr_get() + start_addr;
    p_fatfs_dev->write_handle = fatfs_norflash_write;
    p_fatfs_dev->read_handle = fatfs_norflash_read;
    p_fatfs_dev->destroy_handle = fatfs_norflash_destroy;
    p_fatfs_dev->sync_handle = fatfs_norflash_sync;
    return p_fatfs_dev;
}

// @brief 销毁文件系统设备
int32_t vfs_fatfs_norflash_destroy(elm_fatfs_dev_t* p_fatfs_dev)
{
    if (p_fatfs_dev) {
        p_fatfs_dev->destroy_handle(p_fatfs_dev);
    }
    return RES_OK;
}
#endif /*defined(VFS_USING_NORFLASH_DEV) && defined(VFS_USING_ELM_FATFS)*/

