// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL 4
#define DEBUG_TAG              "nand.fm"
#include "htd_device.h"
#include "drv_nandflash_chip.h"

#if (defined(HTD_NANDFLASH_DEV_USING_SPI))
// @brief 初始化复旦微芯片
int32_t spi_nandflash_chip_fm_init(spi_nandflash_dev_t *p_dev)
{
    uint8_t device_id = 0;
    if (sizeof(device_id) != spi_nandflash_device_id_read(p_dev, &device_id, sizeof(device_id))) {
        return NANDFLASH_ERR_FAILED;
    }
    
    switch (device_id) {
        case FM_DI_D5:                              // FM25S005BI3（3.3 V）- 8 位/528B ECC 强度
            p_dev->chip_info.num_blocks = 512;
            p_dev->chip_info.log2_ppb = 6;          // 每块 64 页
            p_dev->chip_info.log2_page_size = 11;   // 每页 2048 字节
            break;
        default:
            return NANDFLASH_ERR_NOT_FIND;
    }
    p_dev->chip_info.device_id = device_id;
    p_dev->chip_info.has_quad_enable_bit = 1;
    p_dev->chip_info.quad_enable_bit_pos = 0;
    p_dev->chip_info.ecc_data.ecc_status_reg_len_in_bits = 3;
    p_dev->ecc_decoder = &nand_ecc_decoder_3bit;
    p_dev->chip_info.erase_block_delay_us = 4000;
    p_dev->chip_info.program_page_delay_us = 400;
    p_dev->chip_info.read_page_delay_us = 105;
    return NANDFLASH_ERR_SUCCESS;
}
#endif /* HTD_NANDFLASH_DEV_USING_SPI */

