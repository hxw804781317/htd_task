// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL 4
#define DEBUG_TAG              "nand.zetta"
#include "htd_device.h"
#include "drv_nandflash_chip.h"

#if (defined(HTD_NANDFLASH_DEV_USING_SPI))
// @brief 初始化泽塔芯片
int32_t spi_nandflash_chip_zetta_init(spi_nandflash_dev_t *p_dev)
{
    uint8_t device_id = 0;
    if (sizeof(device_id) != spi_nandflash_device_id_read(p_dev, &device_id, sizeof(device_id))) {
        return NANDFLASH_ERR_FAILED;
    }
   
    switch (device_id) {
        case ZETTA_DI_71: // ZD35Q1GC - 8 位/528B ECC 强度
            p_dev->chip_info.num_blocks = 1024;
            p_dev->chip_info.read_page_delay_us = 250;
            break;
        default:
            return NANDFLASH_ERR_NOT_FIND;
    }
    p_dev->chip_info.device_id = device_id;
    p_dev->chip_info.has_quad_enable_bit = 1;
    p_dev->chip_info.quad_enable_bit_pos = 0;
    p_dev->chip_info.erase_block_delay_us = 2000;
    p_dev->chip_info.program_page_delay_us = 400;
    p_dev->ecc_decoder = &nand_ecc_decoder_2bit_max8;
    return NANDFLASH_ERR_SUCCESS;
}
#endif /* HTD_NANDFLASH_DEV_USING_SPI */

