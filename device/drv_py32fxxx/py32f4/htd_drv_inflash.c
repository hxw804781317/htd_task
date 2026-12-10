// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
//#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.inflash"
#include "htd_drv_common.h"
#include "htd_device.h"


// @brief 等待 Flash 操作完成
static bool drv_inflash_wait_for_ready(void)
{
    // 等待操作完成
    uint32_t start_ms = htd_time_ms_get();
    while (LL_FLASH_IsActiveFlag_BUSY(FLASH)) {
        if (htd_time_ms_diff(htd_time_ms_get(), start_ms) >= 3000) {
            print_error("Error: Flash busy timeout.");
            return false;
        }
    }
    return true;
}

// @brief 等待 EOP
static bool drv_inflash_wait_for_eop(void)
{
    uint32_t start_ms = htd_time_ms_get();
    while (!LL_FLASH_IsActiveFlag_EOP(FLASH)) {
        if (htd_time_ms_diff(htd_time_ms_get(), start_ms) >= 3000) {
            print_error("ERROR: EOP timeout");
            return false;
        }
    }
    LL_FLASH_ClearFlag_EOP(FLASH);
    return true;
}

// @brief 清除所有状态标志
static void drv_inflash_clear_all_flags(void)
{
    LL_FLASH_ClearFlag_EOP(FLASH);
    LL_FLASH_ClearFlag_WRPERR(FLASH);
    LL_FLASH_ClearFlag_OPTVERR(FLASH);
}

// @brief 获取基础地址
uint32_t htd_inflash_base_addr_get(void)
{
    return FLASH_BASE;
}

// @brief 获取容量, 返回单位：byte
uint32_t htd_inflash_capacity_get(void)
{
    return LL_GetFlashSize();
}

// @brief 获取擦除单位大小
uint32_t htd_inflash_erase_unit_get(uint32_t addr)
{
    return FLASH_SECTOR_SIZE;
}

// @brief 获取flash信息，返回总共多少个
// @param idx 第几块flash，partition_count 获取多少块内存信息
uint32_t htd_inflash_partition_get(htd_flash_partition_t* p_info, uint32_t partition_count, uint32_t idx)
{
    uint32_t saddr = htd_inflash_base_addr_get();
    htd_flash_partition_t* p_start = p_info;
    // 只有一块，每页2Kb
    if (idx == 0) {
        if (partition_count) {
            p_info->addr = saddr;
            p_info->size = htd_inflash_capacity_get();
            p_info->erase_unit = FLASH_SECTOR_SIZE;
            partition_count--;
            p_info++;
        } 
    }
    return p_info - p_start;
}

// @brief 读取片内flash数据
// @return 返回读取到的数据长度
int32_t htd_inflash_read(uint32_t addr, uint8_t *p_buff, uint32_t buff_len)
{
    uint32_t end_addr = htd_inflash_base_addr_get() + htd_inflash_capacity_get();
    if ((addr + buff_len) > end_addr) {
        print_error("read outrange flash size! addr is 0x%08x(0x%08x)", (addr + buff_len), end_addr);
        return ERR_INFLASH_INVALID_PARAM;
    }
    htd_memcpy(p_buff, (void*)addr, buff_len);
    return buff_len;
}

// @brief 最小编程单位一页(FLASH_PAGE_SIZE)
// @return 成功返回写入的数据长度
static int32_t drv_inflash_program(uint32_t addr, const uint8_t* p_data, uint32_t data_len)
{
    // 本页最长写入数据长度
    uint32_t remain_len;
    uint32_t pos = addr & (FLASH_PAGE_SIZE-1);
    remain_len = FLASH_PAGE_SIZE - pos;
    if (data_len > remain_len) {
        data_len = remain_len;
    }
    
    uint8_t data[FLASH_PAGE_SIZE];
    if (data_len != FLASH_PAGE_SIZE) {
        // 拷贝本页数据
        addr = ALIGN_DOWN(addr, FLASH_PAGE_SIZE);
        htd_memcpy(data, (void*)addr, FLASH_PAGE_SIZE);
    } 
    htd_memcpy(&data[pos], p_data, data_len);
    LL_FLASH_PageProgram(FLASH, addr, (uint32_t*)data);
    
    if (!drv_inflash_wait_for_ready()) {
        ASSERT(0);
        return ERR_INFLASH_TIMEOUT;
    }
    if (LL_FLASH_IsActiveFlag_WRPERR(FLASH)) {
        LL_FLASH_ClearFlag_WRPERR(FLASH);
        ASSERT(0);
        return ERR_INFLASH_INVALID_STATE;
    }
    if (!drv_inflash_wait_for_eop()) {
        ASSERT(0);
        return ERR_INFLASH_FAILED;
    }
    return (int32_t)data_len;
}

// @brief 写入片内flash数据
// @return 成功返回写入的数据长度, 失败返回负错误码
int32_t htd_inflash_write(uint32_t addr, const uint8_t *p_buff, uint32_t buff_len)
{
    ASSERT(addr + buff_len <= htd_inflash_base_addr_get() + htd_inflash_capacity_get());

    const uint8_t *p_start = p_buff;
    uint32_t write_len;

    LL_FLASH_Unlock(FLASH);
    // 清除标记位
    drv_inflash_clear_all_flags();
    // 等待空闲
    drv_inflash_wait_for_ready();
    // 使能 EOP 中断
    LL_FLASH_EnableIT_EOP(FLASH);
    // 使能写入
    LL_FLASH_EnablePageProgram(FLASH);
    
    // 按页写入数据
    while (buff_len) {
        print_debug("addr=0x%08x, buff_len=%d, %p", addr, buff_len, p_buff);
        write_len = (uint32_t)drv_inflash_program(addr, p_buff, buff_len);
        p_buff += write_len;
        buff_len -= write_len;
        addr += write_len;
    }
    
    LL_FLASH_DisableIT_EOP(FLASH);              // 禁用 EOP 中断使能
    LL_FLASH_DisablePageProgram(FLASH);
    LL_FLASH_Lock(FLASH);
    return p_buff - p_start;
}

// @brief 擦除片内flash
int32_t htd_inflash_erase(uint32_t addr, uint32_t size)
{
    uint32_t erase_len = size;
    const uint32_t erase_unit = FLASH_SECTOR_SIZE;
    uint32_t end_addr = htd_inflash_base_addr_get() + htd_inflash_capacity_get();
    addr &= ~(erase_unit - 1);
    if ((addr + size) > end_addr) {
        print_error("ERROR: erase outrange flash size! addr is (0x%p)", (void *)(addr + size));
        return ERR_INFLASH_INVALID_PARAM;
    }

    int32_t ret = ERR_INFLASH_SUCCESS;
    // 解锁flash
    LL_FLASH_Unlock(FLASH);
    drv_inflash_clear_all_flags();
    // 使能 EOP 中断
    LL_FLASH_EnableIT_EOP(FLASH);
    // 使能扇区擦除
    LL_FLASH_EnableSectorErase(FLASH);
    // 擦除
    while (size) {
        // 触发擦除
        print_debug("earse inflash: 0x%08x, size=0x%08x, is_erase=%d", addr, size, LL_FLASH_IsEnabledSectorErase(FLASH));
        LL_FLASH_SetEraseAddress(FLASH, addr);
        
        // 等待操作完成
        if (!drv_inflash_wait_for_ready()) {;
            ret = ERR_INFLASH_TIMEOUT;
            break;
        }
        // 检查错误标志 WRP
        if (LL_FLASH_IsActiveFlag_WRPERR(FLASH)) {
            print_error("ERROR: Write protection error at addr 0x%p", (void *)addr);
            LL_FLASH_ClearFlag_WRPERR(FLASH);
            ret = ERR_INFLASH_INVALID_STATE;
            break;
        }
        // 检查错误标志 OPTV
        if (LL_FLASH_IsActiveFlag_OPTVERR(FLASH)) {
            print_error("ERROR: Option byte error");
            LL_FLASH_ClearFlag_OPTVERR(FLASH);
            ret = ERR_INFLASH_FAILED;
            break;
        }

        addr += erase_unit;
        if (size < erase_unit) {
            size = 0;
        } else {
            size -= erase_unit;
        }
        
        // 等待 EOP
        if (!drv_inflash_wait_for_eop()) {
            ret = ERR_INFLASH_FAILED;
            break;
        }
    }
    
    // 禁用 EOP 中断使能
    LL_FLASH_DisableIT_EOP(FLASH);
    // 禁用扇区擦除
    LL_FLASH_DisableSectorErase(FLASH);
    // 锁定flash
    LL_FLASH_Lock(FLASH);
    print_debug("inflash operate finish. ret=%d", ret);
    return (ret < 0) ? ret : (int32_t)erase_len;
}



