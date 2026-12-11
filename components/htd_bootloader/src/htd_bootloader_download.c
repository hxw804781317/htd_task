// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL       4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "boot.dl"
#include "htd_bootloader_download.h"
#include "htd_bootloader_decompress.h"


#if defined(HTD_BOOTLOADER_SUPPORT_SERIAL) && defined(HTD_BOOTLOADER_SUPPORT_SERIAL_YMODEM)
static ymodem_ctx_t* m_ymodem_ctx = NULL;
static bootloader_serial_t m_ymodem_serial_handle = NULL;
const static bootloader_flash_handle_t* m_ymodem_flash = NULL;
static uint32_t m_ymodem_start_ms;
static uint32_t m_download_addr;
static uint32_t m_download_addr_end;
static uint32_t m_download_erase_addr = 0;
static bool m_download_failed;          // 本轮传输是否已出错(越界等), 出错不再记"下载完成"


// @brief 发送数据
static int32_t ymodem_serial_read(uint8_t* p_data, int32_t data_len, uint32_t timeout_ms)
{
    ASSERT(m_ymodem_serial_handle);
    return bootloader_serial_read(m_ymodem_serial_handle, p_data, data_len, timeout_ms);
}

// @brief 接收数据
static int32_t ymodem_serial_write(const uint8_t* p_data, int32_t data_len)
{
    ASSERT(m_ymodem_serial_handle);
    return bootloader_serial_write(m_ymodem_serial_handle, p_data, data_len);
}

// @brief 按擦除单位擦除待写区间
static void download_erase(uint32_t addr, uint32_t len)
{
    uint32_t end = addr + len;
    if (m_download_erase_addr >= end) {
        // 这一包落在已擦除范围内, 不用再擦
        return;
    }
    
    uint32_t erase_unit = bootloader_flash_erase_unit_get(m_ymodem_flash, m_download_erase_addr);
    ASSERT(erase_unit);
    ASSERT(IS_ERASE_ADDR(m_download_erase_addr, erase_unit));
    while (m_download_erase_addr < end) {
        bootloader_flash_erase(m_ymodem_flash, m_download_erase_addr, erase_unit);
        m_download_erase_addr += erase_unit;
    }
}

// @brief 事件通告
static int32_t ymodem_evt_notify(ymodem_evt_t evt, const uint8_t* p_param, uint32_t param_len)
{
    if (evt == YMODEM_EVT_START) {
        uint32_t filesize = 0;
        bootloader_env_t* p_env = htd_bootloader_env_info_get();
        const char* p_filename = htd_ymodem_fileinfo_get(p_param, param_len, &filesize);
        if (p_filename == NULL) {
            return ERR_BOOTLOADER_INVALID_PARAM;
        }
        // 新一轮开始, 清掉上一轮的失败标记
        m_download_failed = false;
        print_debug("filename=%s, filesize=%u", p_filename, filesize);
        const char* p_postfix = strchr(p_filename, '.');
        if (p_postfix == NULL) {
            print_error("no postfix. %s", p_filename);
            return ERR_BOOTLOADER_INVALID_PARAM;
        }
        
    #if defined(HTD_BOOTLOADER_IN_BOOTLOADER)
        if (htd_strcmp(p_postfix, ".bin") == 0) {
            if (filesize > p_env->bankA_size) {
                return ERR_BOOTLOADER_INVALID_PARAM;
            }
            print_warning("bankA_addr=0x%08x, bankA_size=0x%08x", p_env->bankA_addr, p_env->bankA_size);
            // 写到A区
            m_download_addr = p_env->bankA_addr;
            m_download_addr_end = m_download_addr + p_env->bankA_size;
            m_download_erase_addr = m_download_addr;    // 擦除进度从区起点开始
            m_ymodem_flash = bootloader_flash_handle_get(m_download_addr);
            m_ymodem_ctx->update_type = BOOTLOADER_UPDATE_TYPE_NONE;
            return 0;
        } 
    #endif 
        // 普通升级
        if (htd_strcmp(p_postfix, ".ota") == 0) {
            if (filesize > p_env->bankB_size) {
                return ERR_BOOTLOADER_INVALID_PARAM;
            }
            // 写到B区
            m_download_addr = htd_bootloader_full_download_addr_get();
            m_download_addr_end = p_env->bankB_addr + p_env->bankB_size;
            m_download_erase_addr = m_download_addr;    // 擦除进度从下载起点开始
            print_warning("ota. m_download_addr=0x%08x", m_download_addr);
            m_ymodem_flash = bootloader_flash_handle_get(m_download_addr);
            m_ymodem_ctx->update_type = BOOTLOADER_UPDATE_TYPE_FULL;
            return 0;
        }
        // 压缩升级，flz
        if (htd_strcmp(p_postfix, ".flz") == 0) {
            if (filesize > p_env->bankB_size) {
                return ERR_BOOTLOADER_INVALID_PARAM;
            }
            m_download_addr = htd_bootloader_lz_download_addr_get(filesize);
            m_download_addr_end = p_env->bankB_addr + p_env->bankB_size;
            m_download_erase_addr = m_download_addr;    // 擦除进度从压缩包存放点开始
            print_warning("ota flz. m_download_addr=0x%08x", m_download_addr);
            m_ymodem_flash = bootloader_flash_handle_get(m_download_addr);
            m_ymodem_ctx->update_type = BOOTLOADER_UPDATE_TYPE_COMPRESS_FASTLZ;
            return 0;
        }
        // 压缩升级，qlz
        if (htd_strcmp(p_postfix, ".qlz") == 0) {
            if (filesize > p_env->bankB_size) {
                return ERR_BOOTLOADER_INVALID_PARAM;
            }
            m_download_addr = htd_bootloader_lz_download_addr_get(filesize);
            m_download_addr_end = p_env->bankB_addr + p_env->bankB_size;
            m_download_erase_addr = m_download_addr;    // 擦除进度从压缩包存放点开始
            print_warning("ota qlz. m_download_addr=0x%08x", m_download_addr);
            m_ymodem_flash = bootloader_flash_handle_get(m_download_addr);
            m_ymodem_ctx->update_type = BOOTLOADER_UPDATE_TYPE_COMPRESS_QUICKLZ;
            return ERR_BOOTLOADER_SUCCESS;
        }
        return ERR_BOOTLOADER_INVALID_PARAM;
    } 

    if (evt == YMODEM_EVT_RECV_DATA) {
        ASSERT(m_ymodem_flash);
        if (param_len > (m_download_addr_end - m_download_addr)) {
            // 避免溢出写入, 并标记本轮失败(不再记下载完成)
            print_error("over end. addr=0x%08x, len=%u, end=0x%08x", m_download_addr, param_len, m_download_addr_end);
            m_download_failed = true;
            return ERR_BOOTLOADER_FAILED;
        }
        
        // 只补擦还没擦过的擦除单位, 不按包长擦(见 download_erase 注释)
        download_erase(m_download_addr, param_len);
        bootloader_flash_write(m_ymodem_flash, m_download_addr, p_param, param_len);
        m_download_addr += param_len;
        
    } else if (evt == YMODEM_EVT_FINISH) {
        m_ymodem_flash = NULL;
    }
    return ERR_BOOTLOADER_SUCCESS;
}

// @brief 下载固件流程, while 循环不断调用, 返回值见 BOOTLOADER_DOWNLOAD_xxx
uint32_t htd_bootloader_download_process(void)
{
    if (m_ymodem_ctx == NULL) {
        m_ymodem_serial_handle = bootloader_serial_open();
        ASSERT(m_ymodem_serial_handle);
        m_ymodem_ctx = htd_ymodem_create(ymodem_evt_notify, ymodem_serial_read, ymodem_serial_write);
        ASSERT(m_ymodem_ctx);
        m_ymodem_start_ms = bootloader_start_ms_get();
    }

    uint32_t ret = BOOTLOADER_DOWNLOAD_FINISH;
    if (htd_ymodem_process(m_ymodem_ctx, 100)) {
        if (htd_ymodem_is_linked(m_ymodem_ctx)) {
            m_ymodem_start_ms = bootloader_start_ms_get();
            return BOOTLOADER_DOWNLOAD_BUSY;
        } 
        if (((bootloader_start_ms_get() - m_ymodem_start_ms) & 0xffffffff) < 60*1000) {
            return BOOTLOADER_DOWNLOAD_BUSY;
        }
        ret = BOOTLOADER_DOWNLOAD_TIMEOUT;
    } else {
        // 本轮传输出错(越界等)就不再记"下载完成", 免得下一次 boot 白跑一遍交换+验签
        if (m_download_failed) {
            print_error("download failed, drop this round.");
        } else if (m_ymodem_ctx->update_type != BOOTLOADER_UPDATE_TYPE_NONE) {
            bootloader_state_update_in_application(m_ymodem_ctx->update_type, BOOTLOADER_STATE_DOWNLOAD_FINISH);
        }
    }
    
    htd_ymodem_destroy(m_ymodem_ctx);
    m_ymodem_ctx = NULL;
    bootloader_serial_close(m_ymodem_serial_handle);
    m_ymodem_serial_handle = NULL;
    return ret;
}
#endif /*defined(HTD_BOOTLOADER_SUPPORT_SERIAL) && defined(HTD_BOOTLOADER_SUPPORT_SERIAL_YMODEM)*/


