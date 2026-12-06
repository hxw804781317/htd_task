// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL       4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "task.port"
#include "htd_task.h"
#include "htd_partition.h"
#include "htd_task_port.h"
#include "htd_device.h"






//////////////////////////////////////////////////////////////////////
// @brief 断言失败回调
__WEAK void htd_assert_failed(const char* file, uint32_t line)
{
    while (1) {
        print_error("assert: file=%s, line=%d", file, line);
        htd_sleep_ms(1000);
    }
}

// @brief 获取 flash 读取句柄
__WEAK partition_flash_read_handle_t partition_flash_read_handle_get(uint32_t addr)
{
    // 内部 flash
    if (htd_inflash_bank_is(addr, addr+1)) {
        return htd_inflash_read;
    }
#if defined(HTD_USING_NORFLASH)
    // norflash
    if (htd_dev_norflash_addr_is(addr)) {
        return htd_dev_norflash_read;
    }
#endif
    print_error("addr=0x%08x", addr);
    ASSERT(0);
    return NULL;
}

// @brief crc32
__WEAK uint32_t partition_crc32(uint8_t* p_data, uint32_t data_len, uint32_t crcval)
{
    return htd_sfw_crc32(p_data, data_len, crcval);
}



#if !defined(HTD_TASK_WIN32_SDL2)
// @brief 延迟us(弱实现: 裸机请用定时器/DWT 提供强符号覆盖, 否则这里不产生延时)
__WEAK void htd_delay_us(uint32_t us)
{

}


#if defined(HTD_TASK_NONOS)
//////////////////////////////////////////////////////////////////////
// @brief 获取系统时间，单位毫秒(weak 函数，需要外部实现)
__WEAK uint32_t htd_time_ms_get(void)
{
    print_error("weak function: htd_time_ms_get");
    ASSERT(0);
    return 0;
}
#endif
#endif /*!defined(HTD_TASK_WIN32_SDL2)*/


