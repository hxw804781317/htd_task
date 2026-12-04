// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL 4
#define DEBUG_TAG              "dhara"
#include "dhara_port.h"
#include "map.h"
#include "htd_dev_nand_spi.h"


// @brief 把 NAND 驱动错误码转换成 Dhara 错误码
static void dhara_nand_error_set(int32_t ret, dhara_error_t *err, dhara_error_t default_err)
{
    if (!err) {
        return;
    }
    switch (ret) {
        case NANDFLASH_ERR_BAD_BLOCK:
            *err = DHARA_E_BAD_BLOCK;
            break;
        case NANDFLASH_ERR_ECC:
            *err = DHARA_E_ECC;
            break;
        default:
            *err = default_err;
            break;
    }
}

// @brief 检查是否为坏块
int dhara_nand_is_bad(const struct dhara_nand *n, dhara_block_t b)
{
    b += (dhara_block_t)n->start_block_id;
    return spi_nandflash_dev_block_is_bad(b) ? 1 : 0;
}

// @brief 标记为坏块
void dhara_nand_mark_bad(const struct dhara_nand *n, dhara_block_t b)
{
    b += (dhara_block_t)n->start_block_id;
    int32_t ret = spi_nandflash_dev_block_bad_mark(b);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        print_error("mark bad failed. block=%u, ret=%d", b, ret);
    }
}

// @brief 擦除一个块
int dhara_nand_erase(const struct dhara_nand *n, dhara_block_t b, dhara_error_t *err)
{
    b += (dhara_block_t)n->start_block_id;
    int32_t ret = spi_nandflash_dev_block_erase(b);
    if (NANDFLASH_ERR_SUCCESS != ret) {
        // Dhara 约定：擦除失败按坏块处理。
        dhara_nand_error_set(ret, err, DHARA_E_BAD_BLOCK);
        print_error("erase failed. block=%u, ret=%d", b, ret);
        return -1;
    }
    return 0;
}

// @brief 编程一个NAND页，包括ECC和校验和
int dhara_nand_prog(const struct dhara_nand *n, dhara_page_t p, const uint8_t *data, dhara_error_t *err)
{
    int32_t ret;
    p += (dhara_page_t)n->start_block_id << n->log2_ppb;
    ret = spi_nandflash_dev_page_write(p, data);
    if (NANDFLASH_ERR_SUCCESS != ret) {
        // 页编程失败按坏块处理；Dhara 只要求返回 -1。
        dhara_nand_error_set(ret, err, DHARA_E_BAD_BLOCK);
        print_error("write failed. page=%u, ret=%d", p, ret);
        return -1;
    }
    return 0;
}

// @brief 判断一个页面是否为空
int dhara_nand_is_free(const struct dhara_nand *n, dhara_page_t p)
{
    p += (dhara_page_t)n->start_block_id << n->log2_ppb;
    return spi_nandflash_dev_page_is_free(p) ? 1 : 0;
}

// @brief 读取（可能是部分）NAND页面，如有必要尝试ECC
// @return 成功返回0，失败返回-1，并设置对应的 Dhara 错误码
int dhara_nand_read(const struct dhara_nand *n, dhara_page_t p, size_t offset, size_t length, uint8_t *data, dhara_error_t *err)
{
    int32_t ret;
    p += (dhara_page_t)n->start_block_id << n->log2_ppb;
    ret = spi_nandflash_dev_page_read(p, (uint32_t)offset, data, (uint32_t)length);
    if (NANDFLASH_ERR_SUCCESS != ret) {
        dhara_nand_error_set(ret, err, DHARA_E_ECC);
        print_error("read failed. page=%u, offset=%u, len=%u, ret=%d", p, (uint32_t)offset, (uint32_t)length, ret);
        return -1;
    }
    return 0;
}

// @brief 利用可能的内部缓存将一页复制到另一页
int dhara_nand_copy(const struct dhara_nand *n, dhara_page_t src, dhara_page_t dst, dhara_error_t *err)
{
    dst += (dhara_page_t)n->start_block_id << n->log2_ppb;
    src += (dhara_page_t)n->start_block_id << n->log2_ppb;
    int32_t ret = spi_nandflash_dev_page_copy(dst, src);
    if (NANDFLASH_ERR_SUCCESS != ret) {
        dhara_nand_error_set(ret, err, DHARA_E_ECC);
        print_error("copy failed. src=%u, dst=%u, ret=%d", src, dst, ret);
        return -1;
    }
    return 0;
}
