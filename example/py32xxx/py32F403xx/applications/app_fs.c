#define DEBUG_LVL           4
#define DEBUG_TAG           "fs"
#include "app_fs.h"
#include "htd_device.h"
#include "htd_components.h"



//////////////////////////////////////////////////////////////////////
// @brief 挂载 sdcard 文件系统
static int32_t fatfs_sdcard_mount(void)
{
    if (!htd_dev_sdcard_is_plug_in()) {
        return ERROR_CODE_NOT_SUPPORTED;
    }

    // 创建
    elm_fatfs_dev_t *p_fatfs_dev = vfs_fatfs_sdcard_create(0, 0, 0xffffffff);
    ASSERT(p_fatfs_dev);

    // 挂载
    int32_t ret = htd_vfs_mount(HTD_VFS_TYPE_ELM_FATFS, "/sd0", p_fatfs_dev, true);
    if (ret != 0) {
        print_error("mount sd fatfs failed. ret=%d", ret);
        vfs_fatfs_sdcard_destroy(p_fatfs_dev);
        return ret;
    } 
    print_debug("mount sd fatfs success.");
    return ret;
}

// @brief 卸载
static void fatfs_sdcard_unmount(void)
{
    int32_t ret = htd_vfs_unmount("/sd0");
    print_debug("sdcard unmount. ret=%d", ret);
}

// @brief SD 卡插拔通告
void fatfs_sdcard_plug_notify(void* p_param, uint32_t param_len)
{
    uint8_t *plug_in = (uint8_t*)p_param;
    print_warning("sdcard plug in: %d", plug_in[0]);
    if (plug_in[0]) {
        fatfs_sdcard_mount();
    } else {
        fatfs_sdcard_unmount();
    }
}
HTD_EVT_BROADCAST_HANDLE_REGISTER(HTD_DEV_EVT_SDCARD_PLUG, fatfs_sdcard_plug_notify);



//////////////////////////////////////////////////////////////////////
// @brief 挂载little-fs
static int32_t littlefs_norflash_mount(void)
{
    lfs_dev_t lfs_dev;
    lfs_dev.write_handle = htd_dev_norflash_write;
    lfs_dev.read_handle = htd_dev_norflash_read;
    lfs_dev.erase_handle = htd_dev_norflash_erase;
    lfs_dev.block_size = htd_dev_norflash_erase_unit_get();
    lfs_dev.block_count = htd_dev_norflash_capacity_get() / lfs_dev.block_size;
    lfs_dev.phy_addr = htd_dev_norflash_map_saddr_get();
    
    int32_t ret = htd_vfs_mount(HTD_VFS_TYPE_LITTLE_FS, "/", &lfs_dev, 1);
    if (ret != 0) {
        print_error("mount lfs failed. ret=%d", ret);
    } else {
        print_debug("mount lfs success.");
    }
    return ERROR_CODE_SUCCESS;
}

// @brief 卸载 little-fs
void littlefs_norflash_unmount(void)
{
    int32_t ret = htd_vfs_unmount("/");
    print_debug("littlefs unmount. ret=%d", ret);
}

// @brief 挂载文件系统
int32_t app_fs_init(void)
{
    htd_vfs_init();

    // 挂载norflash文件系统
    littlefs_norflash_mount();

    // 挂载sd文件系统
    fatfs_sdcard_mount();
    return 0;
}



