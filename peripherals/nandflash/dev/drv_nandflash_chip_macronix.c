// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL 4
#define DEBUG_TAG              "nand.macronix"
#include "htd_device.h"
#include "drv_nandflash_chip.h"

#if (defined(HTD_NANDFLASH_DEV_USING_SPI))
// @brief 
static int32_t mx_read_eccsr(spi_nandflash_dev_t *p_dev, uint8_t *eccsr)
{
    /* 读取 ECC 状态：7Ch，一个空字节，然后返回 ECCSR 字节。它不是 Get Feature 寄存器，
     * 因此保持为厂商本地定义。空字节以 1 字节地址形式发出，与
     * spi_nandflash_register_read() 的形式相同，因此可在全双工和半双工模式下工作。 */
    spi_nand_transaction_t t = {
        .command = 0x7C,
        .address_bytes = 1,
        .address = 0,
        .miso_len = 1,
        .miso_data = eccsr,
        .flags = SPI_TRANS_USE_RXDATA,
    };
    return spi_nandflash_execute_transaction(p_dev, &t);
}

static nand_ecc_status_t mx_ecc_decode_eccsr(uint8_t eccsr)
{
    /* ECCSR 位 [3:0]：当前页的错误计数。位 [7:4] 在连续读模式下跨页累加，
    * 驱动不使用连续读模式。 */
    eccsr &= 0b1111u;
    return nand_ecc_status_from_count(eccsr);
}

/* ECC_S（C0h 位 [5:4]）的 01b/11b 只差位翻转阈值；无论哪种情况，精确计数都要从
 * ECCSR 读取。00b/10b 的含义与所有 2 位表一致。 */
static const nand_ecc_ext_reg_ops_t s_mx_ecc_ext_reg_ops = {
    .needs_read = nand_ecc_2bit_reports_correction,
    .read = mx_read_eccsr,
    .decode = mx_ecc_decode_eccsr,
};

static const nand_ecc_decoder_t s_mx_ecc_decoder = {
    .decode = nand_ecc_decode_2bit_default,
    .ext_reg_ops = &s_mx_ecc_ext_reg_ops,
};

// @brief 初始化旺宏芯片
int32_t spi_nandflash_chip_macronix_init(spi_nandflash_dev_t *p_dev)
{
    uint8_t device_id = 0;
    if (sizeof(device_id) != spi_nandflash_device_id_read(p_dev, &device_id, sizeof(device_id))) {
        return NANDFLASH_ERR_FAILED;
    }
    
    switch (device_id) {
        case MACRONIX_DI_26: // MX35LF2GE4AD（2Gb）- 8 位/544B ECC 强度
            p_dev->chip_info.num_blocks = 2048;
            p_dev->chip_info.log2_page_size = 11;  // 2048 字节
            p_dev->chip_info.log2_ppb = 6;         // 每块 64 页
            p_dev->chip_info.read_page_delay_us = 10;
            p_dev->chip_info.erase_block_delay_us = 6000;
            p_dev->chip_info.program_page_delay_us = 400;
            break;
        case MACRONIX_DI_37: // MX35LF4GE4AD（4Gb）- 8 位/544B ECC 强度
            p_dev->chip_info.num_blocks = 2048;
            p_dev->chip_info.log2_page_size = 12;  // 4096 字节
            p_dev->chip_info.log2_ppb = 6;         // 每块 64 页
            p_dev->chip_info.read_page_delay_us = 12;
            p_dev->chip_info.erase_block_delay_us = 6000;
            p_dev->chip_info.program_page_delay_us = 440;
            break;
        default:
            return NANDFLASH_ERR_NOT_FIND;
    }
    p_dev->chip_info.device_id = device_id;
    p_dev->chip_info.has_quad_enable_bit = 1;
    p_dev->chip_info.quad_enable_bit_pos = 0;
    p_dev->ecc_decoder = &s_mx_ecc_decoder;
    return NANDFLASH_ERR_SUCCESS;
}
#endif /* HTD_NANDFLASH_DEV_USING_SPI */

