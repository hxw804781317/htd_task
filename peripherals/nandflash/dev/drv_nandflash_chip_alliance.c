// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL 4
#define DEBUG_TAG              "nand.alliance"
#include "htd_device.h"
#include "drv_nandflash_chip.h"

#if (defined(HTD_NANDFLASH_DEV_USING_SPI))
// @brief 初始化 联盟存储 芯片
int32_t spi_nandflash_chip_alliance_init(spi_nandflash_dev_t *p_dev)
{
    uint8_t device_id = 0;
    if (sizeof(device_id) != spi_nandflash_device_id_read(p_dev, &device_id, sizeof(device_id))) {
        return NANDFLASH_ERR_FAILED;
    }
  
    switch (device_id) {
        case ALLIANCE_DI_25: // AS5F31G04SND-08LIN（3.3 V）- 4 位/528B ECC 强度
            p_dev->chip_info.num_blocks = 1024;
            p_dev->chip_info.read_page_delay_us = 60;
            p_dev->ecc_decoder = &nand_ecc_decoder_2bit_max4;
            break;
        case ALLIANCE_DI_2E: // AS5F32G04SND-08LIN（3.3 V）- 8 位/544B ECC 强度
        case ALLIANCE_DI_8E: // AS5F12G04SND-10LIN（1.8 V）- 8 位/544B ECC 强度
            p_dev->chip_info.num_blocks = 2048;
            p_dev->chip_info.read_page_delay_us = 60;
            p_dev->ecc_decoder = &nand_ecc_decoder_2bit_max8;
            break;
        case ALLIANCE_DI_2F: // AS5F34G04SND-08LIN（3.3 V）- 8 位/544B ECC 强度
        case ALLIANCE_DI_8F: // AS5F14G04SND-10LIN（1.8 V）- 8 位/544B ECC 强度
            p_dev->chip_info.num_blocks = 4096;
            p_dev->chip_info.read_page_delay_us = 60;
            p_dev->ecc_decoder = &nand_ecc_decoder_2bit_max8;
            break;
        case ALLIANCE_DI_2D: // AS5F38G04SND-08LIN（3.3 V）- 8 位/544B ECC 强度
        case ALLIANCE_DI_8D: // AS5F18G04SND-10LIN（1.8 V）- 8 位/544B ECC 强度
            p_dev->chip_info.log2_page_size = 12; // 4K 页
            p_dev->chip_info.num_blocks = 4096;
            p_dev->chip_info.read_page_delay_us = 130; // 读速度稍慢
            p_dev->ecc_decoder = &nand_ecc_decoder_2bit_max8;
            break;
        default:
            return NANDFLASH_ERR_NOT_FIND;
    }

    p_dev->chip_info.device_id = device_id;
    p_dev->chip_info.has_quad_enable_bit = 1;
    p_dev->chip_info.quad_enable_bit_pos = 0;
    p_dev->chip_info.erase_block_delay_us = 3000;
    p_dev->chip_info.program_page_delay_us = 630;
    return NANDFLASH_ERR_SUCCESS;
}
#endif /* HTD_NANDFLASH_DEV_USING_SPI */

