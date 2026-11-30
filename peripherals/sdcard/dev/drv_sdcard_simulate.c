// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL       4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "sdcard.win32"
#include "htd_device.h"
#include "htd_dev_sdcard.h"

#if defined(HTD_SDCARD_USING_SIMULATE) && defined(HTD_USING_SDCARD) && defined(HTD_VFS_ENABLE) && defined(_WIN32)
#include "htd_vfs_process.h"
//////////////////////////////////////////////////////////////////////
// 模拟一张 16MB 的 SD 卡。
// SD 卡按块读写，不要求先擦除，不存在 NOR 的 1->0 限制。
#define SDCARD_FILE_PATH                    "/sd.bin"
#define SDCARD_MAP_CAPACITY                 (16u * 1024u * 1024u)
#define SDCARD_ERASE_UNIT                   4096
#define SDCARD_BLOCK_SIZE                   512u
#define SDCARD_BLOCK_COUNT                  (SDCARD_MAP_CAPACITY / SDCARD_BLOCK_SIZE)

// 与真实卡返回值保持一致的简化信息
#define SDCARD_SIM_CARD_TYPE                1u      // SD
#define SDCARD_SIM_CARD_VERSION             2u      // 2.0
#define SDCARD_SIM_CARD_CLASS               10u     // Class 10



//////////////////////////////////////////////////////////////////////
static int32_t m_sdcard_fd = -1;
static dev_sdcard_info_t m_sdcard_info;

// @brief 打开文件
static int32_t sdcard_file_open(void)
{
    if (m_sdcard_fd < 0) {
        m_sdcard_fd = open(SDCARD_FILE_PATH, O_RDWR|O_CREAT, 0777);
        if (m_sdcard_fd < 0) {
            print_error("open file failed. filepath=%s, fd=%d", SDCARD_FILE_PATH, m_sdcard_fd);
            return -ERROR_CODE_FAILED;
        }
    }
    return m_sdcard_fd;
}

// @brief 关闭文件
static int32_t sdcard_file_close(void)
{
    if (m_sdcard_fd >= 0) {
        close(m_sdcard_fd);
        m_sdcard_fd = -1;
    }
    return 0;
}

// @brief 读取文件指定位置，读到短数据视为失败
static int32_t sdcard_file_read(int32_t fd, uint32_t offset, uint8_t* p_data, uint32_t data_len)
{
    int32_t ret = lseek(fd, (int32_t)offset, SEEK_SET);
    if (ret != (int32_t)offset) {
        print_error("seek failed. offset=%u, ret=%d", offset, ret);
        return -ERROR_CODE_FAILED;
    }

    uint32_t done = 0;
    while (done < data_len) {
        ret = read(fd, &p_data[done], data_len - done);
        if (ret <= 0) {
            print_error("read failed. offset=%u, done=%u, ret=%d", offset, done, ret);
            return -ERROR_CODE_FAILED;
        }
        done += (uint32_t)ret;
    }
    return 0;
}

// @brief 写入文件指定位置，允许覆盖任意旧内容
static int32_t sdcard_file_write(int32_t fd, uint32_t offset, const uint8_t* p_data, uint32_t data_len)
{
    int32_t ret = lseek(fd, (int32_t)offset, SEEK_SET);
    if (ret != (int32_t)offset) {
        print_error("seek failed. offset=%u, ret=%d", offset, ret);
        return -ERROR_CODE_FAILED;
    }

    while (data_len) {
        ret = write(fd, p_data, data_len);
        if (ret <= 0) {
            print_error("write failed. offset=%u, ret=%d", offset, ret);
            return -ERROR_CODE_FAILED;
        }
        data_len -= (uint32_t)ret;
        p_data += (uint32_t)ret;
    }
    return 0;
}

// @brief 清除一页数据
static int32_t sdcard_page_clear(int32_t fd, uint32_t offset, uint32_t page_len)
{
    uint8_t buff[128];
    uint32_t buff_len = sizeof(buff);
    htd_memset(buff, 0xff, sizeof(buff));

    int32_t ret;
    uint32_t len = page_len;
    while (len) {
        if (buff_len > len) {
            buff_len = len;
        }
        ret = sdcard_file_write(fd, offset, buff, buff_len);
        if (ret != 0) {
            return ret;
        }
        len -= buff_len;
        offset += buff_len;
    }
    return page_len;
}

// @brief 打开模拟卡：文件不存在或尺寸不对时重新创建为空白卡
static int32_t sdcard_simulator_ensure(void)
{
    int32_t fd = sdcard_file_open();
    if (fd < 0) {
        return fd;
    }
    int32_t size = lseek(fd, 0, SEEK_END);
    if (size == (int32_t)SDCARD_MAP_CAPACITY) {
        sdcard_file_close();
        return 0;
    }
    sdcard_file_close();

    // 删除文件, 并重新创建
    unlink(SDCARD_FILE_PATH);
    fd = sdcard_file_open();
    if (fd < 0) {
        return fd;
    }
    
    print_warning("sdcard image size mismatch. size=%d, expect=%u, recreate.", size, SDCARD_MAP_CAPACITY);
    uint32_t offset = 0;
    while (offset < SDCARD_MAP_CAPACITY) {
        uint32_t len = SDCARD_MAP_CAPACITY - offset;
        if (len > SDCARD_ERASE_UNIT) {
            len = SDCARD_ERASE_UNIT;
        }
        int32_t ret = sdcard_page_clear(fd, offset, len);
        if (ret < 0) {
            sdcard_file_close();
            return ret;
        }
        offset += len;
    }
    sdcard_file_close();
    return 0;
}

// @brief 打开
static sdcard_handle_t drv_sdcard_simulate_open(void)
{
    int32_t ret = sdcard_simulator_ensure();
    if (ret != 0) {
        return NULL;
    }
    htd_memset(&m_sdcard_info, 0, sizeof(m_sdcard_info));
    m_sdcard_info.card_type = SDCARD_SIM_CARD_TYPE;
    m_sdcard_info.card_version = SDCARD_SIM_CARD_VERSION;
    m_sdcard_info.card_class = SDCARD_SIM_CARD_CLASS;
    m_sdcard_info.rel_card_addr = 0;
    m_sdcard_info.block_count = SDCARD_BLOCK_COUNT;
    m_sdcard_info.block_size = SDCARD_BLOCK_SIZE;
    return (sdcard_handle_t)1;
}

// @brief 关闭 
static int32_t drv_sdcard_simulate_close(sdcard_handle_t p_handle)
{
    (void)p_handle;
    return 0;
}

// @brief 检查块范围
static int32_t sdcard_block_range_check(uint32_t block_idx, uint32_t block_count)
{
    if (block_count == 0) {
        return 0;
    }
    if ((block_idx >= SDCARD_BLOCK_COUNT) ||
        (block_count > SDCARD_BLOCK_COUNT) ||
        (block_idx > (SDCARD_BLOCK_COUNT - block_count))) {
        print_error("block range invalid. idx=%u, count=%u, max=%u", block_idx, block_count, SDCARD_BLOCK_COUNT);
        return -ERROR_CODE_INVALID_ADDR;
    }
    return 0;
}

// @brief 读块数据
// @return 成功返回0，失败返回对应的错误码
static int32_t drv_sdcard_simulate_block_read(sdcard_handle_t p_handle, uint32_t block_idx, uint8_t* p_data, uint32_t block_count)
{
    (void)p_handle;
    if (p_data == NULL) {
        return -ERROR_CODE_INVALID_PARAM;
    }
    int32_t ret = sdcard_block_range_check(block_idx, block_count);
    if (ret != 0 || block_count == 0) {
        return ret;
    }

    int32_t fd = sdcard_file_open();
    if (fd < 0) {
        return fd;
    }
    uint32_t offset = block_idx * SDCARD_BLOCK_SIZE;
    uint32_t len = block_count * SDCARD_BLOCK_SIZE;
    ret = sdcard_file_read(fd, offset, p_data, len);
    sdcard_file_close();
    return ret;
}

// @brief 写块数据
// @return 成功返回0，失败返回对应的错误码
static int32_t drv_sdcard_simulate_block_write(sdcard_handle_t p_handle, uint32_t block_idx, const uint8_t* p_data, uint32_t block_count)
{
    (void)p_handle;
    if (p_data == NULL) {
        return -ERROR_CODE_INVALID_PARAM;
    }
    int32_t ret = sdcard_block_range_check(block_idx, block_count);
    if (ret != 0 || block_count == 0) {
        return ret;
    }
    
    int32_t fd = sdcard_file_open();
    if (fd < 0) {
        return fd;
    }
    uint32_t offset = block_idx * SDCARD_BLOCK_SIZE;
    uint32_t len = block_count * SDCARD_BLOCK_SIZE;
    ret = sdcard_file_write(fd, offset, p_data, len);
    sdcard_file_close();
    return ret;
}

// @brief 擦除，模拟卡用 0xFF 覆盖指定块
// @return 成功返回0，失败返回对应的错误码
static int32_t drv_sdcard_simulate_block_erase(sdcard_handle_t p_handle, uint32_t block_idx, uint32_t block_count)
{
    (void)p_handle;
    int32_t ret = sdcard_block_range_check(block_idx, block_count);
    if (ret != 0 || block_count == 0) {
        return ret;
    }

    int32_t fd = sdcard_file_open();
    if (fd < 0) {
        return fd;
    }

    uint32_t chunk = SDCARD_ERASE_UNIT;
    uint32_t offset = block_idx * SDCARD_BLOCK_SIZE;
    uint32_t len = block_count * SDCARD_BLOCK_SIZE;
    while (len) {
        if (chunk > len) {
            chunk = len;
        }
        ret = sdcard_page_clear(fd, offset, chunk);
        if (ret < 0) {
            break;
        }
        offset += chunk;
        len -= chunk;
    }
    sdcard_file_close();
    return (ret < 0) ? ret : 0;
}

// @brief 获取SD卡信息
static int32_t drv_sdcard_simulate_info_get(sdcard_handle_t p_handle, dev_sdcard_info_t* p_info)
{
    (void)p_handle;
    if (p_info == NULL) {
        return -ERROR_CODE_INVALID_PARAM;
    }
    htd_memcpy(p_info, &m_sdcard_info, sizeof(dev_sdcard_info_t));
    return 0;
}

// @brief 注册到上层应用中
static int32_t drv_sdcard_simulate_register(void)
{
    static const htd_dev_sdcard_t m_sdcard_simulate = {
        .p_name = "sdcard.simulate",
        .open_handle = drv_sdcard_simulate_open,
        .close_handle = drv_sdcard_simulate_close,
        .read_handle = drv_sdcard_simulate_block_read,
        .write_handle = drv_sdcard_simulate_block_write,
        .erase_handle = drv_sdcard_simulate_block_erase,
        .info_get_handle = drv_sdcard_simulate_info_get,
    };
    return htd_dev_sdcard_register(&m_sdcard_simulate);
}
DEVICE_INIT_FUNC_REGISTER(drv_sdcard_simulate_register);
#endif

