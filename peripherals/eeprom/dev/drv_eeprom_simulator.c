// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL               4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG               "eeprom.simulator"
#include "htd_dev_eeprom.h"


#if defined(HTD_EEPROM_USING_SIMULATE) && defined(HTD_VFS_ENABLE) && defined(_WIN32)
#include "htd_vfs_process.h"
//////////////////////////////////////////////////////////////////////
#define EEPROM_SELFTIMED_WRITE_CYCLE    5
#define EEPROM_NAME                     "simulator"
#define EEPROM_CAPACITY                 (8*1024/8)
#define EEPROM_PAGE_SIZE                16

/* 默认在当前工作目录生成模拟文件；测试工程可通过宏覆盖。 */
#ifndef HTD_EEPROM_SIM_FILE
    #define HTD_EEPROM_SIM_FILE         "/eeprom_sim.bin"
#endif
static int m_eeprom_fd = -1;
static uint32_t  m_eeprom_last_write_ms = 0;


// @brief 等待 EEPROM 内部写周期结束
static void eeprom_simulator_wait_write_cycle(void)
{
    uint32_t elapsed_ms = htd_time_ms_diff(htd_time_ms_get(), m_eeprom_last_write_ms);
    if (elapsed_ms < EEPROM_SELFTIMED_WRITE_CYCLE) {
        htd_sleep_ms(EEPROM_SELFTIMED_WRITE_CYCLE - elapsed_ms);
    }
}

// @brief 从文件指定地址写入，处理短写
static int32_t eeprom_simulator_file_write_all(uint32_t addr, const uint8_t* p_buff, uint32_t len)
{
    if (lseek(m_eeprom_fd, (long)addr, SEEK_SET) < 0) {
        return (-ERROR_CODE_FAILED);
    }
    while (len) {
        uint32_t chunk = (len > 0x40000000u) ? 0x40000000u : len;
        int written = write(m_eeprom_fd, p_buff, chunk);
        if (written <= 0) {
            return (-ERROR_CODE_FAILED);
        }
        p_buff += written;
        len -= (uint32_t)written;
    }
    return 0;
}

// @brief 从文件指定地址读取，处理短读
static int32_t eeprom_simulator_file_read_all(uint32_t addr, uint8_t* p_buff, uint32_t len)
{
    if (lseek(m_eeprom_fd, (long)addr, SEEK_SET) < 0) {
        return (-ERROR_CODE_FAILED);
    }
    while (len) {
        uint32_t chunk = (len > 0x40000000u) ? 0x40000000u : len;
        int read_len = read(m_eeprom_fd, p_buff, chunk);
        if (read_len <= 0) {
            return (-ERROR_CODE_FAILED);
        }
        p_buff += read_len;
        len -= (uint32_t)read_len;
    }
    return 0;
}

// @brief 打开/创建模拟文件
static int32_t eeprom_simulator_file_open(void)
{
    if (m_eeprom_fd < 0) {
        m_eeprom_fd = open(HTD_EEPROM_SIM_FILE, O_RDWR|O_CREAT, 0777);
        if (m_eeprom_fd < 0) {
            print_error("open file failed. filepath=%s, fd=%d", HTD_EEPROM_SIM_FILE, m_eeprom_fd);
            ASSERT(0);
        }
    }
    
    /* 允许首次写入立即执行，不需要额外等待一个写周期。 */
    m_eeprom_last_write_ms = htd_time_ms_get() - (EEPROM_SELFTIMED_WRITE_CYCLE + 1);
    return m_eeprom_fd;
}

// @brief 关闭模拟文件
static int32_t eeprom_simulator_file_close(void)
{
    if (m_eeprom_fd > 0) {
        close(m_eeprom_fd);
        m_eeprom_fd = -1;
    }
    return 0;
}

// @brief 初始化
static int32_t eeprom_simulator_open_handle(void)
{
    int32_t fd = eeprom_simulator_file_open();
    ASSERT(fd >= 0);
    // 已经创建好了，不用再创建
    int32_t ret = lseek(fd, 0, SEEK_END);
    if (ret == EEPROM_CAPACITY) {
        eeprom_simulator_file_close();
        return 0;
    }
    
    // 重新创建
    if (ret != 0) {
        eeprom_simulator_file_close();
        unlink(HTD_EEPROM_SIM_FILE);
        fd = eeprom_simulator_file_open();
        ASSERT(fd > 0);
    }
    
    // 创建虚拟norflash, 全部写入0xff
    uint8_t buff[256];
    uint32_t size = EEPROM_CAPACITY;
    uint32_t data_len = sizeof(buff);
    htd_memset(buff, 0xff, data_len);
    while (size) {
        if (data_len > size) {
            data_len = size;
        }
        ret = write(fd, buff, data_len);
        ASSERT(ret == data_len);
        size -= data_len;
    }
    eeprom_simulator_file_close();
    print_debug("eeprom simulator open. file=%s, capacity=%u, page_size=%u", HTD_EEPROM_SIM_FILE, EEPROM_CAPACITY, EEPROM_PAGE_SIZE);
    return 0;
}

// @brief 写数据
int32_t eeprom_simulator_write_handle(uint32_t addr, const uint8_t* p_buff, uint32_t buff_len)
{
    ASSERT(m_eeprom_fd >= 0);
    ASSERT(buff_len);
    ASSERT(p_buff);

    /* 64 位判断，避免 addr + buff_len 在 32 位下溢出后绕过范围检查。 */
    if (addr > EEPROM_CAPACITY || ((uint64_t)addr + buff_len) > EEPROM_CAPACITY) {
        print_error("write out of range. addr=%u, len=%u, capacity=%u", addr, buff_len, EEPROM_CAPACITY);
        return (-ERROR_CODE_INVALID_LENGTH);
    }
    
    const uint8_t* p_start = p_buff;
    uint32_t remain = buff_len;
    uint32_t max_wlen = EEPROM_PAGE_SIZE - (addr & (EEPROM_PAGE_SIZE - 1));
    if (remain <= max_wlen) {
        max_wlen = remain;
    }

    while (remain) {
        /* 模拟 EEPROM 每页写入后的自定时写周期*/
        eeprom_simulator_wait_write_cycle();
        if (0 != eeprom_simulator_file_write_all(addr, p_buff, max_wlen)) {
            print_error("write file failed. addr=%u, len=%u", addr, max_wlen);
            return (-ERROR_CODE_FAILED);
        }
        addr += max_wlen;
        p_buff += max_wlen;
        remain -= max_wlen;
        m_eeprom_last_write_ms = htd_time_ms_get();

        if (remain < EEPROM_PAGE_SIZE) {
            max_wlen = remain;
        } else {
            max_wlen = EEPROM_PAGE_SIZE;
        }
    }
    return (int32_t)(p_buff - p_start);
}

// @brief 读数据
int32_t eeprom_simulator_read_handle(uint32_t addr, uint8_t* p_buff, uint32_t buff_len)
{
    ASSERT(m_eeprom_fd >= 0);
    ASSERT(buff_len);
    ASSERT(p_buff);
    if (addr > EEPROM_CAPACITY || ((uint64_t)addr + buff_len) > EEPROM_CAPACITY) {
        print_error("read out of range. addr=%u, len=%u, capacity=%u", addr, buff_len, EEPROM_CAPACITY);
        return (-ERROR_CODE_INVALID_LENGTH);
    }
    if (0 != eeprom_simulator_file_read_all(addr, p_buff, buff_len)) {
        print_error("read file failed. addr=%u, len=%u", addr, buff_len);
        return (-ERROR_CODE_FAILED);
    }
    return (int32_t)buff_len;
}

// @brief 控制句柄
static int32_t eeprom_simulator_ctrl_handle(htd_eeprom_cmd_t cmd, void* p_param, uint32_t param_len)
{
    if (cmd == EEPROM_CMD_CLOSE) {
        return eeprom_simulator_file_close();
    } else if (cmd == EEPROM_CMD_SHOW_INFO) {
        print_debug("name=%s, file=%s, capacity=%u, page_size=%u", EEPROM_NAME, HTD_EEPROM_SIM_FILE, EEPROM_CAPACITY, EEPROM_PAGE_SIZE);
    } else if (cmd == EEPROM_CMD_SIZE_GET) {
        if (p_param) {
            UINT32_VAL(p_param) = EEPROM_CAPACITY;
        }
        return EEPROM_CAPACITY;
    } else {
        return (-ERROR_CODE_INVALID_PARAM);
    }
    return 0;
}

// @brief 注册到上层应用中
static int32_t eeprom_simulator_register(void)
{
    const static htd_eeprom_dev_t m_eeprom_dev = {
        .p_name = EEPROM_NAME,
        .open_handle = eeprom_simulator_open_handle,
        .write_handle = eeprom_simulator_write_handle,
        .read_handle = eeprom_simulator_read_handle,
        .ctrl_handle = eeprom_simulator_ctrl_handle,
    };
    print_debug("eeprom simulator register.");
    return htd_dev_eeprom_register(&m_eeprom_dev);
}
DEVICE_INIT_FUNC_REGISTER(eeprom_simulator_register);
#endif /*defined(HTD_VFS_ENABLE) && defined(_WIN32)*/

