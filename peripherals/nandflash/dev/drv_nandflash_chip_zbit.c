// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL 4
#define DEBUG_TAG              "nand.zbit"
#include "htd_device.h"
#include "drv_nandflash_chip.h"

#if (defined(HTD_NANDFLASH_DEV_USING_SPI))
/* ECCS（C0h [5:4]）：00 正常，01 纠正 1-4 位，10 未纠正，11 纠正 5-8 位 */
static const nand_ecc_status_t s_zbit_ecc_map[4] = {
    [0] = NAND_ECC_OK,
    [1] = NAND_ECC_1_TO_4_BITS_CORRECTED,
    [2] = NAND_ECC_NOT_CORRECTED,
    [3] = NAND_ECC_5_TO_8_BITS_CORRECTED,
};

static nand_ecc_status_t zbit_ecc_decode(uint8_t status_c0)
{
    return s_zbit_ecc_map[NAND_ECC_2BIT_FIELD(status_c0)];
}

static const nand_ecc_decoder_t s_zbit_ecc_decoder = { .decode = zbit_ecc_decode };

int32_t spi_nandflash_chip_zbit_init(spi_nandflash_dev_t *p_dev)
{
    uint8_t device_id = 0;
    if (sizeof(device_id) != spi_nandflash_device_id_read(p_dev, &device_id, sizeof(device_id))) {
        return NANDFLASH_ERR_FAILED;
    }

    p_dev->chip_info.device_id = device_id;
    p_dev->chip_info.log2_page_size = 11; // 每页 2048 字节
    p_dev->chip_info.log2_ppb = 6;        // 每块 64 页
    p_dev->chip_info.num_blocks = 1024;
    p_dev->chip_info.has_quad_enable_bit = 1;
    p_dev->chip_info.quad_enable_bit_pos = 0;
    p_dev->chip_info.qio_dummy_cycles = 2;    // 数据手册 V2.0，图 5-13（EBh）
    p_dev->chip_info.flags = NAND_FLAG_BBM_FIRST_BYTE_ONLY;

    // 表 7-3 给出的 tRD 是在关闭内部 ECC 时测得的。轮询 OIP 直到操作完成。
    p_dev->chip_info.read_page_delay_us = 250;
    p_dev->chip_info.program_page_delay_us = 400;
    p_dev->chip_info.erase_block_delay_us = 3000;
    p_dev->ecc_decoder = &s_zbit_ecc_decoder;
    // 仅当 ECCS 报告纠正 5-8 位时刷新。
    p_dev->chip_info.ecc_data.ecc_data_refresh_threshold = 5;
    return NANDFLASH_ERR_SUCCESS;
}
#endif /* HTD_NANDFLASH_DEV_USING_SPI */


