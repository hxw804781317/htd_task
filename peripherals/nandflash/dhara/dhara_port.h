/* Dhara - NAND flash management layer
 * Copyright (C) 2013 Daniel Beer <dlbeer@gmail.com>
 *
 * Permission to use, copy, modify, and/or distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */
#ifndef _DHARA_PORT_H_
#define _DHARA_PORT_H_

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "error.h"

#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/


/* Each page in a NAND device is indexed, starting at 0. It's required
 * that there be a power-of-two number of pages in a eraseblock, so you can
 * view a page number is being a concatenation (in binary) of a block
 * number and the number of a page within a block.
 */
typedef uint32_t dhara_page_t;

/* Blocks are also indexed, starting at 0. */
typedef uint32_t dhara_block_t;


typedef struct dhara_nand {
    /* 上层私有的设备上下文，由 nand_spi_dhara_port.c 使用。 */
    void* p_dev;

    /* Dhara 算法所需的几何参数。 */
    uint8_t log2_page_size;
    uint8_t log2_ppb;
    unsigned int num_blocks;
    /* 分区起始块号；整片使用时为 0。 */
    unsigned int start_block_id;
} dhara_nand_dev_t;



// @brief 检查是否为坏块
int dhara_nand_is_bad(const dhara_nand_dev_t *n, dhara_block_t b);

// @brief 标记为坏块
void dhara_nand_mark_bad(const dhara_nand_dev_t *n, dhara_block_t b);

// @brief 擦除一个块
int dhara_nand_erase(const dhara_nand_dev_t *n, dhara_block_t b, dhara_error_t *err);

// @brief 编程一个NAND页，包括ECC和校验和
int dhara_nand_prog(const dhara_nand_dev_t *n, dhara_page_t p, const uint8_t *data, dhara_error_t *err);

// @brief 判断一个页面是否为空
int dhara_nand_is_free(const dhara_nand_dev_t *n, dhara_page_t p);

// @brief 读取（可能是部分）NAND页面，如有必要尝试ECC
// @return 成功返回0，失败返回-1，如果ECC校验失败，设置错误码为 E_ECC
int dhara_nand_read(const dhara_nand_dev_t *n, dhara_page_t p,
                    size_t offset, size_t length, uint8_t *data, dhara_error_t *err);

// @brief 利用可能的内部缓存将一页复制到另一页
int dhara_nand_copy(const dhara_nand_dev_t *n, dhara_page_t src, dhara_page_t dst, dhara_error_t *err);



#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_DHARA_PORT_H_*/

