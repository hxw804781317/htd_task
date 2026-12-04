// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL 4
#define DEBUG_TAG              "nand.xtx"
#include "htd_device.h"
#include "drv_nandflash_chip.h"

#if (defined(HTD_NANDFLASH_DEV_USING_SPI))
/* XTX ECCS3:0，当 ECCS1:0（位 [5:4]）为 01b 时，由 ECCS3:2（位 [7:6]）索引。 */
#define XTX_ECCS_HI(reg)  (((reg) >> 6) & 0b11u)
#define XTX_ECCS_CORRECTED    0b01    /* 已纠正，<=7 位；ECCS3:2 给出计数 */
#define XTX_ECCS_8_CORRECTED  0b11

static const nand_ecc_status_t s_xtx_ecc_corrected_map[4] = {
    [0] = NAND_ECC_1_TO_4_BITS_CORRECTED,
    [1] = NAND_ECC_5_BITS_CORRECTED,
    [2] = NAND_ECC_6_BITS_CORRECTED,
    [3] = NAND_ECC_7_BITS_CORRECTED,
};

nand_ecc_status_t nand_xtx_ecc_decode(uint8_t status_c0)
{
    switch (NAND_ECC_2BIT_FIELD(status_c0)) {
    case NAND_ECC_2BIT_NO_ERROR:
        return NAND_ECC_OK;
    case XTX_ECCS_CORRECTED:
        return s_xtx_ecc_corrected_map[XTX_ECCS_HI(status_c0)];
    case NAND_ECC_2BIT_UNCORRECTABLE:
        return NAND_ECC_NOT_CORRECTED;
    case XTX_ECCS_8_CORRECTED:
        return NAND_ECC_8_BITS_CORRECTED;
    }
    return NAND_ECC_INVALID;    /* 不可达：NAND_ECC_2BIT_FIELD() 只有 2 位宽 */
}


static const nand_ecc_decoder_t s_xtx_ecc_decoder = { .decode = nand_xtx_ecc_decode };

int32_t spi_nandflash_chip_xtx_init(spi_nandflash_dev_t *p_dev)
{
    uint8_t device_id = 0;
    if (sizeof(device_id) != spi_nandflash_device_id_read(p_dev, &device_id, sizeof(device_id))) {
        return NANDFLASH_ERR_FAILED;
    }
    
    switch (device_id) {
        case XTX_DI_37: // XT26G08D - 8 位/528B ECC 强度（ECC 始终开启）
            p_dev->chip_info.num_blocks = 4096;
            p_dev->chip_info.log2_ppb = 6;        // 每块 64 页
            p_dev->chip_info.log2_page_size = 12; // 每页 4096 字节
            break;
        default:
            return NANDFLASH_ERR_NOT_FIND;
    }
    p_dev->chip_info.device_id = device_id;
    p_dev->chip_info.has_quad_enable_bit = 1;
    p_dev->chip_info.quad_enable_bit_pos = 0;
    p_dev->chip_info.erase_block_delay_us = 3500;
    p_dev->chip_info.program_page_delay_us = 650;
    p_dev->chip_info.read_page_delay_us = 50;
    p_dev->ecc_decoder = &s_xtx_ecc_decoder;
    return NANDFLASH_ERR_SUCCESS;
}
#endif /* HTD_NANDFLASH_DEV_USING_SPI */

