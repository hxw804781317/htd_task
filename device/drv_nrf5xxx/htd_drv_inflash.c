#define DEBUG_LVL           4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG           "drv.inflash"
#include "htd_device.h"
#include "htd_drv_common.h"
#include "nrf_atomic.h"
#include "nrf_nvmc.h"


static nrf_atomic_flag_t m_flash_busy_flag;

// @brief 获取基础地址
uint32_t htd_inflash_base_addr_get(void)
{
    return 0;
}

// @brief 获取容量, 返回单位：byte
uint32_t htd_inflash_capacity_get(void)
{
    return NRF_FICR->INFO.FLASH * 1024;
}

// @brief 获取flash信息，返回总共多少个
// @param idx 第几块flash，partition_count 获取多少块内存信息
uint32_t htd_inflash_partition_get(htd_flash_partition_t* p_info, uint32_t partition_count, uint32_t idx)
{
    uint32_t saddr = htd_inflash_base_addr_get();
    uint32_t size = htd_inflash_capacity_get();
    htd_flash_partition_t* p_start = p_info;

    if (idx == 0) {
        if (partition_count) {
            p_info->addr = saddr;
            p_info->size = size;
            p_info->erase_unit = NRF_FICR->CODEPAGESIZE;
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
    ASSERT((addr & 0x03) == 0);
    ASSERT((buff_len & 0x03) == 0);
    htd_memcpy(p_buff, (uint32_t*)addr, buff_len);
    return buff_len;
}

// @brief 写入片内flash数据
// @return 返回写入的数据长度
int32_t htd_inflash_write(uint32_t addr, const uint8_t *p_buff, uint32_t buff_len)
{
    ASSERT((addr & 0x03) == 0);
    ASSERT((buff_len & 0x03) == 0);
    
    if (nrf_atomic_flag_set_fetch(&m_flash_busy_flag)){
        return ERR_INFLASH_BUSY;
    }
    nrf_nvmc_write_words(addr, (const uint32_t*)p_buff, (buff_len / sizeof(uint32_t)));
    (void)nrf_atomic_flag_clear(&m_flash_busy_flag);
    return (int32_t)buff_len;
}

// @brief 擦除片内flash
int32_t htd_inflash_erase(uint32_t addr, uint32_t size)
{
    uint32_t erase_len = size;
    uint32_t page_size = NRF_FICR->CODEPAGESIZE;
    uint32_t page_mask = page_size - 1;
    
    ASSERT((addr & page_mask) == 0);
    if (nrf_atomic_flag_set_fetch(&m_flash_busy_flag)){
        return ERR_INFLASH_BUSY;
    }

    uint32_t end = addr + size;
    while (addr + page_mask < end) {
        nrf_nvmc_page_erase(addr);
        addr += page_size;
    }

    (void)nrf_atomic_flag_clear(&m_flash_busy_flag);
    return (int32_t)erase_len;
}

// @brief 初始化
int32_t htd_inflash_init(void)
{
    nrf_atomic_flag_clear(&m_flash_busy_flag);
    return ERR_INFLASH_SUCCESS;
}
DEVICE_INIT_FUNC_REGISTER(htd_inflash_init);


