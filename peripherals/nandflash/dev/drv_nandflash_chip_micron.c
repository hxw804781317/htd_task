// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL 4
#define DEBUG_TAG              "nand.micron"
#include "htd_device.h"
#include "drv_nandflash_chip.h"

#if (defined(HTD_NANDFLASH_DEV_USING_SPI))
// @brief 
int32_t spi_nandflash_chip_micron_init(spi_nandflash_dev_t *p_dev)
{
    uint8_t device_id = 0;
    if (sizeof(device_id) != spi_nandflash_device_id_read(p_dev, &device_id, sizeof(device_id))) {
        return NANDFLASH_ERR_FAILED;
    }
    
    switch (device_id) {
        case MICRON_DI_34: // MT29F4G01ABAFDWB、MT29F4G01ABAFD12（3.3 V）- 8 位/扇区 ECC 强度
            p_dev->chip_info.read_page_delay_us = 115;
            p_dev->chip_info.program_page_delay_us = 240;
            p_dev->chip_info.num_blocks = 2048;
            p_dev->chip_info.log2_ppb = 6;        // 每块 64 页
            p_dev->chip_info.log2_page_size = 12; // 每页 4096 字节
            break;
        case MICRON_DI_14: // MT29F1G01ABAFDSF、MT29F1G01ABAFD12、MT29F1G01ABAFDWB（3.3 V）- 8 位/扇区 ECC 强度
        case MICRON_DI_15: // M78A 1Gb 1.8 V，0x14 的变体 - 8 位/扇区 ECC 强度
            p_dev->chip_info.read_page_delay_us = 46;
            p_dev->chip_info.program_page_delay_us = 220;
            p_dev->chip_info.num_blocks = 1024;
            p_dev->chip_info.log2_ppb = 6;          // 每块 64 页
            p_dev->chip_info.log2_page_size = 11;   // 每页 2048 字节
            break;
        case MICRON_DI_24: // MT29F2G01ABAGDSF、MT29F2G01ABAGD12、MT29F2G01ABAGDWB - 8 位/扇区 ECC 强度
            p_dev->chip_info.read_page_delay_us = 55;
            p_dev->chip_info.program_page_delay_us = 220;
            p_dev->chip_info.num_blocks = 2048;
            p_dev->chip_info.log2_ppb = 6;        // 每块 64 页
            p_dev->chip_info.log2_page_size = 11; // 每页 2048 字节
            p_dev->chip_info.flags = NAND_FLAG_HAS_PROG_PLANE_SELECT | NAND_FLAG_HAS_READ_PLANE_SELECT;
            p_dev->chip_info.num_planes = 2;
            break;
        default:
            return NANDFLASH_ERR_NOT_FIND;
    }
    p_dev->chip_info.device_id = device_id;
    p_dev->chip_info.has_quad_enable_bit = 0;
    p_dev->chip_info.quad_enable_bit_pos = 0;
    p_dev->chip_info.ecc_data.ecc_status_reg_len_in_bits = 3;
    p_dev->ecc_decoder = &nand_ecc_decoder_3bit;
    p_dev->chip_info.erase_block_delay_us = 2000;
    return NANDFLASH_ERR_SUCCESS;
}
#endif /* HTD_NANDFLASH_DEV_USING_SPI */

