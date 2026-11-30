#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.common"
#include "htd_device.h"
#include "htd_drv_common.h"
#include "nrf_delay.h"



//////////////////////////////////////////////////////////////////////
// @brief 延迟us
void htd_delay_us(uint32_t us)
{
    nrf_delay_us(us);
}

// @brief 延迟毫秒
void htd_delay_ms(uint32_t ms)
{
    nrf_delay_ms(ms);
}

// @brief 申请内存
void* htd_drv_malloc(uint32_t size)
{
    return htd_malloc(size);
}

// @brief 释放内存
void htd_drv_free(void* p_ptr)
{
    htd_free(p_ptr);
}

//////////////////////////////////////////////////////////////////////
// @brief 获取时钟频率(单位HZ)
uint32_t htd_rcc_freq_hz_get(void)
{
    return SystemCoreClock;
}

// @brief 获取芯片id
uint32_t htd_mcu_id_get(uint8_t* p_id, uint32_t id_len)
{
    uint32_t val;
    uint32_t copy_len;
    uint8_t* p_start = p_id;
    if (id_len) {
        val = NRF_FICR->DEVICEID[1];
        copy_len = sizeof(uint32_t);
        if (id_len < copy_len) {
            copy_len = id_len;
        }
        memcpy(p_id, &val, copy_len);
        p_id += copy_len;
        id_len -= copy_len;
    }
    if (id_len) {
        val = NRF_FICR->DEVICEID[0];
        copy_len = sizeof(uint32_t);
        if (id_len < copy_len) {
            copy_len = id_len;
        }
        memcpy(p_id, &val, copy_len);
        p_id += copy_len;
        id_len -= copy_len;
    }
    return p_id - p_start;
}

// @brief 获取 heap 大小
static size_t nrf5x_heap_size_get(void)
{
    size_t ram_size;
#ifdef NRF51
    ram_size = NRF_FICR->SIZERAMBLOCKS;
    ram_size = ram_size * NRF_FICR->NUMRAMBLOCK;
#else
    ram_size = NRF_FICR->INFO.RAM * 1024;
#endif
    // 内存起始地址
    uintptr_t ram_start = HTD_RAM_START;
    // 协议栈使用内存大小
    size_t stack_use_size = ram_start & 0x00ffffff;
    // 返回剩下的内存大小
    ram_size -= stack_use_size;

    return HTD_RAM_START + ram_size - HTD_HEAP_BEGIN;
}

// @brief 获取内存堆信息，返回总共多少个内存堆
// @param idx 第几块内存，partition_count 获取多少块内存信息
uint32_t htd_heap_partition_get(htd_ram_partition_t* p_info, uint32_t partition_count, uint32_t idx)
{
    htd_ram_partition_t* p_start = p_info;
    if (idx == 0) {
        if (partition_count) {
            p_info->addr = HTD_HEAP_BEGIN;
            p_info->size = nrf5x_heap_size_get();
            partition_count--;
            p_info++;
        }
    } else {
        idx--;
    }
    return p_info - p_start;
}

static void check_reset_reason(void)
{
    uint32_t reason = NRF_POWER->RESETREAS;  //nrf_power_resetreas_get();
    if (reason == 0){
        print_debug("reset reason：unknown");
        return;
    }
    print_debug("reset reason value: 0x%08X", reason);
    if (reason & POWER_RESETREAS_RESETPIN_Msk) {
        print_debug("->reset reason: reset_pin/J-Link");
    }
    if (reason & POWER_RESETREAS_DOG_Msk) {
        print_debug("->reset reason: watchdog");
    }
    if (reason & POWER_RESETREAS_SREQ_Msk) {
        print_debug("->reset reason: (NVIC_SystemReset)");
    }
    if (reason & POWER_RESETREAS_OFF_Msk) {
        print_debug("->reset reason: Power-ON");
    }
    if (reason & POWER_RESETREAS_DIF_Msk) {
        print_debug("->reset reason: Debug Interface Reset");
    }
    // 注意：读取后通常建议手动清除该寄存器，以便记录下一次复位原因
    // 但有些 Bootloader 会依赖这个值，清除需谨慎
    // NRF_POWER->RESETREAS = reason; // 写 1 清除
}

// @brief 显示设备信息
void htd_dev_info_show(void)
{
    check_reset_reason();
    //print_debug("CPU usage: %u", htd_pm_cpu_usage());

    // 芯片出厂内部信息
    htd_delay_ms(100);
    print_debug("---------FICR INFO---------");
    print_debug("device type: 0x%08x, device_id: 0x%08x%08x", NRF_FICR->DEVICEADDRTYPE, NRF_FICR->DEVICEID[0], NRF_FICR->DEVICEID[1]);
    //print_debug("codesize=0x%08x, codepagesize=0x%08x", NRF_FICR->CODESIZE, NRF_FICR->CODEPAGESIZE);
    print_warning("ram_size=0x%08x, flash_size=0x%08x", NRF_FICR->INFO.RAM, NRF_FICR->INFO.FLASH);
    htd_delay_ms(50);
    // 芯片系列，芯片版本, 封装类型
    const char* ver = (const char*)&NRF_FICR->INFO.VARIANT;
    print_debug("mcu: %x_%c%c%c%c, package=0x%08x", NRF_FICR->INFO.PART, ver[3], ver[2], ver[1], ver[0], NRF_FICR->INFO.PACKAGE);
    // 128位 加密根密钥
    print_hex("encryption root", (const uint8_t*)NRF_FICR->ER, sizeof(NRF_FICR->ER));
    // 128位 身份根密钥
    print_hex("identity root", (const uint8_t*)NRF_FICR->IR, sizeof(NRF_FICR->IR));
    // 内部温度校准值
    print_hex("TEMP", (const uint8_t*)&NRF_FICR->TEMP, sizeof(FICR_TEMP_Type));
    // NFC
    print_hex("NFC", (const uint8_t*)&NRF_FICR->NFC, sizeof(FICR_NFC_Type));
    htd_delay_ms(50);
    
    // 存储用户设备出厂时写入的信息
    print_debug("---------UICR INFO---------");
    print_hex("NRF_FW", (const uint8_t*)NRF_UICR->NRFFW, sizeof(NRF_UICR->NRFFW));
    print_hex("NRF_HW", (const uint8_t*)NRF_UICR->NRFHW, sizeof(NRF_UICR->NRFHW));
    print_hex("CUSTOMER", (const uint8_t*)NRF_UICR->CUSTOMER, sizeof(NRF_UICR->CUSTOMER));
    print_debug("APPROTECT=0x%08x", NRF_UICR->APPROTECT);
    print_debug("NFCPINS=%d", NRF_UICR->NFCPINS);
}


