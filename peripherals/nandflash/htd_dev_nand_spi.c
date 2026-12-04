// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL       4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "nand"
#include "htd_device.h"
#include "htd_dev_nand_spi.h"


static const spi_nandflash_dev_t *m_nandflash = NULL;
static htd_sem_lock_t *m_nandflash_lock = NULL;
static uint32_t m_init_reference = 0;


// @brief 注册(只能调用一次)
int32_t spi_nandflash_dev_register(const spi_nandflash_dev_t* p_nandflash)
{
    ASSERT(p_nandflash);
    ASSERT(p_nandflash->page_read_handle);
    ASSERT(p_nandflash->page_write_handle);
    ASSERT(p_nandflash->page_copy_handle);
    ASSERT(p_nandflash->ctrl_handle);
    if (m_nandflash != NULL) {
        return NANDFLASH_ERR_FAILED;
    }

    const nandspi_chip_info_t *p_info = &p_nandflash->chip_info;
    if (p_info->page_size == 0 || p_info->num_blocks == 0 || 
        p_info->log2_page_size >= 32 || p_info->log2_ppb >= 32) {
        return NANDFLASH_ERR_INVALID_DATA;
    }
    if (((uint32_t)1u << p_info->log2_page_size) != p_info->page_size) {
        return NANDFLASH_ERR_INVALID_DATA;
    }
    if (((uint32_t)1u << p_info->log2_ppb) == 0) {
        return NANDFLASH_ERR_INVALID_DATA;
    }
    uint64_t block_size = (uint64_t)p_info->page_size * ((uint64_t)1u << p_info->log2_ppb);
    if (block_size != p_info->block_size) {
        return NANDFLASH_ERR_INVALID_DATA;
    }

    m_nandflash = p_nandflash;
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 初始化，这个必须能多次调用
int32_t spi_nandflash_dev_init(void)
{
    ASSERT(m_nandflash);
    if (m_nandflash_lock == NULL) {
        m_nandflash_lock = htd_sem_lock_create("nand-spi");
        if (m_nandflash_lock == NULL) {
            return NANDFLASH_ERR_FAILED;
        }
    }

    int32_t ret = m_nandflash->ctrl_handle(NANDFLASH_CMD_INIT, NULL, 0);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        if (m_init_reference == 0) {
            htd_sem_lock_destroy(m_nandflash_lock);
            m_nandflash_lock = NULL;
        }
        return ret;
    }
    m_init_reference++;
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 设置总线数据线宽(1/2/4)，必须在 init 之前调用
int32_t spi_nandflash_dev_bus_mode_set(uint8_t lines)
{
    ASSERT(m_nandflash);
    if (lines != NANDFLASH_BUS_LINES_SINGLE && lines != NANDFLASH_BUS_LINES_DUAL &&
        lines != NANDFLASH_BUS_LINES_QUAD) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }
    return m_nandflash->ctrl_handle(NANDFLASH_CMD_SET_BUS_MODE, &lines, sizeof(lines));
}

// @brief 获取当前数据线宽
uint8_t spi_nandflash_dev_bus_mode_get(void)
{
    ASSERT(m_nandflash);
    return m_nandflash->bus_lines ? m_nandflash->bus_lines : NANDFLASH_BUS_LINES_SINGLE;
}

// @brief 去初始化
int32_t spi_nandflash_dev_uninit(void)
{
    ASSERT(m_nandflash);

    if (m_init_reference == 0) {
        return NANDFLASH_ERR_SUCCESS;
    }
    m_init_reference--;
    if (m_init_reference > 0) {
        return NANDFLASH_ERR_SUCCESS;
    }

    int32_t ret = m_nandflash->ctrl_handle(NANDFLASH_CMD_UNINIT, NULL, 0);
    if (m_nandflash_lock) {
        htd_sem_lock_destroy(m_nandflash_lock);
        m_nandflash_lock = NULL;
    }
    return ret;
}

// @brief 获取芯片信息
const nandspi_chip_info_t* spi_nandflash_dev_chip_info_get(void)
{
    ASSERT(m_nandflash);
    return &m_nandflash->chip_info;
}

// @brief 获取容量（仅主数据区，不含 OOB）
uint32_t spi_nandflash_dev_capacity_get(void)
{
    const nandspi_chip_info_t* p_info = spi_nandflash_dev_chip_info_get();
    if (!p_info) {
        return 0;
    }
    uint64_t capacity = (uint64_t)p_info->block_size * p_info->num_blocks;
    return capacity > UINT32_MAX ? UINT32_MAX : (uint32_t)capacity;
}
 
// @brief 按页读数据(page_id 为页序号)
int32_t spi_nandflash_dev_page_read(uint32_t page_id, uint32_t offset, uint8_t *p_data, uint32_t data_len)
{
    ASSERT(m_nandflash);
    ASSERT(p_data);
    ASSERT(data_len);

    uint32_t page_count = (1ul<<m_nandflash->chip_info.log2_ppb) * m_nandflash->chip_info.num_blocks;
    if (page_id >= page_count) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }
    if (offset > m_nandflash->chip_info.page_size ||
        data_len > (m_nandflash->chip_info.page_size - offset)) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }
    return m_nandflash->page_read_handle(page_id, offset, p_data, data_len);
}

// @brief 按页写数据
int32_t spi_nandflash_dev_page_write(uint32_t page_id, const uint8_t* p_data)
{
    ASSERT(m_nandflash);
    ASSERT(p_data);

    uint32_t page_count = (1ul<<m_nandflash->chip_info.log2_ppb) * m_nandflash->chip_info.num_blocks;
    if (page_id >= page_count) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }
    return m_nandflash->page_write_handle(page_id, p_data);
}

// @brief 页拷贝
int32_t spi_nandflash_dev_page_copy(uint32_t page_dst, uint32_t page_src)
{
    ASSERT(m_nandflash);

    uint32_t page_count = (1ul<<m_nandflash->chip_info.log2_ppb) * m_nandflash->chip_info.num_blocks;
    if (page_dst >= page_count || page_src >= page_count) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }
    return m_nandflash->page_copy_handle(page_dst, page_src);
}

// @brief 判断块是否空闲
bool spi_nandflash_dev_page_is_free(uint32_t page_id)
{
    ASSERT(m_nandflash);

    uint32_t page_count = (1ul<<m_nandflash->chip_info.log2_ppb) * m_nandflash->chip_info.num_blocks;
    if (page_id >= page_count) {
        return false;
    }
    return m_nandflash->ctrl_handle(NANDFLASH_CMD_PAGE_IS_FREE, &page_id, sizeof(uint32_t)) > 0;
}

// @brief 擦除一块数据
int32_t spi_nandflash_dev_block_erase(uint32_t block_id)
{
    ASSERT(m_nandflash);
    if (block_id >= m_nandflash->chip_info.num_blocks) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }
    return m_nandflash->ctrl_handle(NANDFLASH_CMD_ERASE_BLOCK, &block_id, sizeof(uint32_t));
}

// @brief 擦除整个芯片
int32_t spi_nandflash_dev_chip_erase(void)
{
    ASSERT(m_nandflash);
    return m_nandflash->ctrl_handle(NANDFLASH_CMD_ERASE_CHIP, NULL, 0);
}

// @brief 判断是否为坏块
bool spi_nandflash_dev_block_is_bad(uint32_t block_id)
{
    ASSERT(m_nandflash);
    if (block_id >= m_nandflash->chip_info.num_blocks) {
        return false;
    }
    return m_nandflash->ctrl_handle(NANDFLASH_CMD_BLOCK_IS_BAD, &block_id, sizeof(uint32_t)) > 0;
}

// @brief 标记为坏块
int32_t spi_nandflash_dev_block_bad_mark(uint32_t block_id)
{
    ASSERT(m_nandflash);
    if (block_id >= m_nandflash->chip_info.num_blocks) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }
    return m_nandflash->ctrl_handle(NANDFLASH_CMD_BLOCK_BAD_MARK, &block_id, sizeof(uint32_t));
}

// @brief 加锁
void spi_nandflash_dev_lock(void)
{
    if (m_nandflash_lock) {
        htd_sem_lock(m_nandflash_lock);
    }
}

// @brief 解锁
void spi_nandflash_dev_unlock(void)
{
    if (m_nandflash_lock) {
        htd_sem_unlock(m_nandflash_lock);
    }
}

// @brief 展示已经挂载的nandflash信息
void spi_nandflash_dev_info_show(void)
{
    ASSERT(m_nandflash);

    const nandspi_chip_info_t* p_info = spi_nandflash_dev_chip_info_get();
    print_debug("\tmap_addr: 0x%08x, mid=0x%02x, dev_id=0x%04x", 
        NANDFLASH_MAP_START_ADDR, p_info->manufacturer_id, p_info->device_id);
    print_debug("\tpage_size=%u(byte), block_size=%u(byte), num_blocks=%u, num_planes=%u", 
        p_info->page_size, p_info->block_size, p_info->num_blocks, p_info->num_planes);
    print_debug("\tlog2_page_size=%u, log2_ppb=%u", p_info->log2_page_size, p_info->log2_ppb);
    m_nandflash->ctrl_handle(NANDFLASH_CMD_INFO_SHOW, NULL, 0);
}

