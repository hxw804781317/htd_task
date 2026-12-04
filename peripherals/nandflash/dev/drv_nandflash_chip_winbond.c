// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL 4
#define DEBUG_TAG              "nand.winbond"
#include "htd_device.h"
#include "drv_nandflash_chip.h"

#if (defined(HTD_NANDFLASH_DEV_USING_SPI))
/* KV 系列扩展内部 ECC 寄存器 30h，在读页后有效：
 *   MBF [7:4]  最大位翻转计数：该页各 ECC 扇区中最高的纠正位数。
 *              1111b 表示超过 8 位（未纠正）。驱动报告的就是该计数。
 *   MFS [2:0]  最大翻转扇区：出现该计数的扇区编号（0-3）。驱动不使用。
 *   位 3 为保留位。
 * 按数据手册的“Read Extended Internal ECC status register”说明，使用普通的
 * Read Status Register 命令（0Fh + 地址）读取。它不是标准 SPI NAND 特性寄存器地址，
 * 因此保持为厂商本地定义。 */
#define WB_REG_ECC_EXT  0x30
#define WB_REG30_MBF(reg)  (((reg) >> 4) & 0b1111u)

/* B0h 的 BUF 位。驱动需要 Buffer Read 模式（BUF=1），但部分型号上电时 BUF=0，
 * 而在 KV 系列中这还会关闭内部 ECC。 */
#define WB_CONFIG_BUF   (1 << 3)

static int32_t wb_enable_buffer_read(spi_nandflash_dev_t *p_dev)
{
    uint8_t config = 0;
    int32_t ret = spi_nandflash_register_read(p_dev, REG_CONFIG, &config);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        return ret;
    }
    if (config & WB_CONFIG_BUF) {
        return NANDFLASH_ERR_SUCCESS;
    }
    print_debug("BUF=0 at init (config 0x%02x), switching to Buffer Read mode", config);
    return spi_nandflash_register_write(p_dev, REG_CONFIG, config | WB_CONFIG_BUF);
}

static int32_t wb_kv_read_mbf(spi_nandflash_dev_t *p_dev, uint8_t *reg30)
{
    return spi_nandflash_register_read(p_dev, WB_REG_ECC_EXT, reg30);
}

static nand_ecc_status_t wb_kv_ecc_decode_mbf(uint8_t reg30)
{
    return nand_ecc_status_from_count(WB_REG30_MBF(reg30));
}

/* KV 系列：ECC-1:0（C0h 位 [5:4]）的 01b/11b 只差位翻转检测阈值；无论哪种情况，
 * 精确计数都要从 MBF 读取。00b/10b 的含义与所有 2 位表一致。 */
static const nand_ecc_ext_reg_ops_t s_wb_kv_ecc_ext_reg_ops = {
    .needs_read = nand_ecc_2bit_reports_correction,
    .read = wb_kv_read_mbf,
    .decode = wb_kv_ecc_decode_mbf,
};

static const nand_ecc_decoder_t s_wb_kv_ecc_decoder = {
    .decode = nand_ecc_decode_2bit_default,
    .ext_reg_ops = &s_wb_kv_ecc_ext_reg_ops,
};

/* 1 位 ECC 型号绝不会报告超过 1 位的纠正，因此任何纠正都应触发刷新。 */
#define WB_1BIT_ECC_REFRESH_THRESHOLD  1

int32_t spi_nandflash_chip_winbond_init(spi_nandflash_dev_t *p_dev)
{
    uint16_t device_id = 0;
    uint8_t id_buf[2] = { 0, 0 };
    /* 华邦的 16 位 device id 按大端存在芯片里，读出来要交换字节序 */
    if (sizeof(id_buf) != spi_nandflash_device_id_read(p_dev, id_buf, sizeof(id_buf))) {
        return NANDFLASH_ERR_FAILED;
    }
    device_id = (uint16_t)(((uint16_t)id_buf[0] << 8) | id_buf[1]);
    p_dev->chip_info.device_id = device_id;
    p_dev->chip_info.has_quad_enable_bit = 0;
    p_dev->chip_info.quad_enable_bit_pos = 0;
    p_dev->chip_info.read_page_delay_us = 10;
    p_dev->chip_info.erase_block_delay_us = 2500;
    p_dev->chip_info.program_page_delay_us = 320;
    switch (device_id) {
    case WINBOND_DI_AA20: // W25N512GVxxG/T/R（3.3 V）- 1 位/528B ECC 强度（Hamming）
    case WINBOND_DI_BA20: // W25N512GWxxR/T（1.8 V）- 1 位/528B ECC 强度（Hamming）
        p_dev->chip_info.num_blocks = 512;
        p_dev->ecc_decoder = &nand_ecc_decoder_2bit_max1;
        p_dev->chip_info.ecc_data.ecc_data_refresh_threshold = WB_1BIT_ECC_REFRESH_THRESHOLD;
        break;
    case WINBOND_DI_AA21: // W25N01GVxxxG/T/R（3.3 V）- 1 位/528B ECC 强度（Hamming）
    case WINBOND_DI_BA21: // W25N01GWxxxG/T（1.8 V）- 1 位/528B ECC 强度（Hamming）
    case WINBOND_DI_BC21: // W25N01JWxxxG/T（1.8 V）- 1 位/528B ECC 强度（Hamming）
        p_dev->chip_info.num_blocks = 1024;
        p_dev->ecc_decoder = &nand_ecc_decoder_2bit_max1;
        p_dev->chip_info.ecc_data.ecc_data_refresh_threshold = WB_1BIT_ECC_REFRESH_THRESHOLD;
        break;
    case WINBOND_DI_AA22: // W25N02KVxxIR/U（3.3 V）- 8 位/528B ECC 强度
        p_dev->chip_info.num_blocks = 2048;
        p_dev->ecc_decoder = &s_wb_kv_ecc_decoder;
        break;
    case WINBOND_DI_AA23: // W25N04KVxxIR/U（3.3 V）- 8 位/528B ECC 强度
        p_dev->chip_info.num_blocks = 4096;
        p_dev->ecc_decoder = &s_wb_kv_ecc_decoder;
        break;
    default:
        return NANDFLASH_ERR_NOT_FIND;
    }
    int32_t ret = wb_enable_buffer_read(p_dev);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        print_error("failed to enable Buffer Read mode, ret=%d", ret);
        return ret;
    }
    return NANDFLASH_ERR_SUCCESS;
}
#endif /* HTD_NANDFLASH_DEV_USING_SPI */
