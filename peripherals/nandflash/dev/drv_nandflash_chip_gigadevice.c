// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL 4
#define DEBUG_TAG              "nand.gd"
#include "htd_device.h"
#include "drv_nandflash_chip.h"

#if (defined(HTD_NANDFLASH_DEV_USING_SPI))
/* 4 位/528B 内部 ECC 强度系列的 C0h ECCS。11b 为保留值。01b 不会进入此表
 * （而是读取 F0h）；在不读取 F0h 时，01b 的含义为纠正 1-4 位。 */
static const nand_ecc_status_t s_gd_eccs_max4_map[4] = {
    [0] = NAND_ECC_OK,
    [1] = NAND_ECC_1_TO_4_BITS_CORRECTED,
    [2] = NAND_ECC_NOT_CORRECTED,
    [3] = NAND_ECC_INVALID,
};

/* F0h ECCSE，仅在 C0h ECCS == 01b 时有效。
 * 8 位/528B 内部 ECC 强度系列：将 1-4 位合并为一个上限，
 * 精确解析 5/6/7 位；ECCS=11b 单独表示恰好 8 位。 */
static const nand_ecc_status_t s_gd_eccse_max8_map[4] = {
    [0] = NAND_ECC_1_TO_4_BITS_CORRECTED,
    [1] = NAND_ECC_5_BITS_CORRECTED,
    [2] = NAND_ECC_6_BITS_CORRECTED,
    [3] = NAND_ECC_7_BITS_CORRECTED,
};

/* 4 位/528B 内部 ECC 强度系列：ECCSE 可精确解析 1/2/3/4 位。 */
static const nand_ecc_status_t s_gd_eccse_max4_map[4] = {
    [0] = NAND_ECC_1_BIT_CORRECTED,
    [1] = NAND_ECC_2_BITS_CORRECTED,
    [2] = NAND_ECC_3_BITS_CORRECTED,
    [3] = NAND_ECC_4_BITS_CORRECTED,
};

bool nand_gd_ecc_needs_status_ext(uint8_t status_c0)
{
    /* C0h ECCS 01b：计数位于 F0h ECCSE（同样是位 [5:4]）。 */
    return NAND_ECC_2BIT_FIELD(status_c0) == 0b01;
}

nand_ecc_status_t nand_gd_ecc_decode_max4(uint8_t status_c0)
{
    return s_gd_eccs_max4_map[NAND_ECC_2BIT_FIELD(status_c0)];
}

/* F0h ECCSE 复用了位 [5:4]，与 C0h ECCS 的位置相同——这是数据手册的规定，
 * 并非复制粘贴 C0h 读取代码。 */
nand_ecc_status_t nand_gd_ecc_decode_eccse_max8(uint8_t status_f0)
{
    return s_gd_eccse_max8_map[NAND_ECC_2BIT_FIELD(status_f0)];
}

nand_ecc_status_t nand_gd_ecc_decode_eccse_max4(uint8_t status_f0)
{
    return s_gd_eccse_max4_map[NAND_ECC_2BIT_FIELD(status_f0)];
}


/* 这里只保留 F0h 寄存器读取，因为它依赖 SPI 层。位解码逻辑位于
 * nand_gigadevice_ecc_decode.c，该文件不依赖 SPI。 */
static int32_t gd_read_status_ext(spi_nandflash_dev_t *p_dev, uint8_t *ext)
{
    /* GigaDevice ECCSE 位于特性寄存器 F0h 的位 [5:4]；仅当 C0h ECCS 为 01b 时才有意义。
     * F0h 不是标准 SPI NAND 特性寄存器地址，因此保持为厂商本地定义。 */
    return spi_nandflash_register_read(p_dev, 0xF0, ext);
}

static const nand_ecc_ext_reg_ops_t s_gd_ecc_ext_reg_ops_max8 = {
    .needs_read = nand_gd_ecc_needs_status_ext,
    .read = gd_read_status_ext,
    .decode = nand_gd_ecc_decode_eccse_max8,
};

static const nand_ecc_ext_reg_ops_t s_gd_ecc_ext_reg_ops_max4 = {
    .needs_read = nand_gd_ecc_needs_status_ext,
    .read = gd_read_status_ext,
    .decode = nand_gd_ecc_decode_eccse_max4,
};

/* 在该系列中，C0h 的 11b 表示恰好 8 位，与通用 8 位强度表一致。 */
static const nand_ecc_decoder_t s_gd_ecc_decoder_max8 = {
    .decode = nand_ecc_decode_2bit_max8,
    .ext_reg_ops = &s_gd_ecc_ext_reg_ops_max8,
};

static const nand_ecc_decoder_t s_gd_ecc_decoder_max4 = {
    .decode = nand_gd_ecc_decode_max4,
    .ext_reg_ops = &s_gd_ecc_ext_reg_ops_max4,
};


// @brief 初始化兆易创新芯片
int32_t spi_nandflash_chip_gigadevice_init(spi_nandflash_dev_t *p_dev)
{
    uint8_t device_id = 0;
    if (sizeof(device_id) != spi_nandflash_device_id_read(p_dev, &device_id, sizeof(device_id))) {
        return NANDFLASH_ERR_FAILED;
    }
    
    switch (device_id) {
        case GIGADEVICE_DI_51: // GD5F1GQ5UExxG - 4 位/528B ECC 强度
        case GIGADEVICE_DI_41: // GD5F1GQ5RExxG - 4 位/528B
        case GIGADEVICE_DI_31: // GD5F1GQ5UExxH - 4 位/528B
        case GIGADEVICE_DI_21: // GD5F1GQ5RExxH - 4 位/528B
            // 单平面，Internal Data Move 没有奇偶性限制
            p_dev->chip_info.num_blocks = 1024;
            p_dev->ecc_decoder = &s_gd_ecc_decoder_max4;
            break;
        case GIGADEVICE_DI_81: // GD5F1GM7RExxG - 8 位/528B ECC 强度
        case GIGADEVICE_DI_91: // GD5F1GM7UExxG - 8 位/528B
            // 单平面，Internal Data Move 没有奇偶性限制
            p_dev->chip_info.num_blocks = 1024;
            p_dev->ecc_decoder = &s_gd_ecc_decoder_max8;
            break;
        case GIGADEVICE_DI_32: // GD5F2GQ5UExxH - 4 位/528B ECC 强度
        case GIGADEVICE_DI_22: // GD5F2GQ5xExxH - 4 位/528B
            p_dev->chip_info.num_blocks = 2048;
            p_dev->ecc_decoder = &s_gd_ecc_decoder_max4;
            break;
        case GIGADEVICE_DI_52: // GD5F2GQ5UExxG - 4 位/528B ECC 强度
        case GIGADEVICE_DI_42: // GD5F2GQ5RExxG - 4 位/528B
            // 单平面；IDM 要求源块和目标块的奇偶性一致
            p_dev->chip_info.num_blocks = 2048;
            p_dev->chip_info.flags = NAND_FLAG_IDM_SAME_PARITY_REQUIRED;
            p_dev->ecc_decoder = &s_gd_ecc_decoder_max4;
            break;
        case GIGADEVICE_DI_92: // GD5F2GM7UExxG - 8 位/528B ECC 强度
        case GIGADEVICE_DI_82: // GD5F2GM7RExxG - 8 位/528B
            // 单平面；IDM 要求源块和目标块的奇偶性一致
            p_dev->chip_info.num_blocks = 2048;
            p_dev->chip_info.flags = NAND_FLAG_IDM_SAME_PARITY_REQUIRED;
            p_dev->ecc_decoder = &s_gd_ecc_decoder_max8;
            break;
        case GIGADEVICE_DI_35: // TODO：未识别的料号
        case GIGADEVICE_DI_25: // TODO：未识别的料号
            // 公开数据手册检索中未找到。在确认实际型号之前，不要为这些 ID 启用 ECCSE
            // 解码器；dev->ecc_decoder 保持 nand_impl.c 中的默认值（2 位）。
            p_dev->chip_info.num_blocks = 4096;
            break;
        case GIGADEVICE_DI_55: // GD5F4GQ6UExxG - 4 位/528B ECC 强度
        case GIGADEVICE_DI_45: // GD5F4GQ6RExxG - 4 位/528B
            // 单平面；IDM 要求源块和目标块的奇偶性一致
            // （IDM 的 2Gb 分区限制暂未处理）
            p_dev->chip_info.num_blocks = 4096;
            p_dev->chip_info.flags = NAND_FLAG_IDM_SAME_PARITY_REQUIRED;
            p_dev->ecc_decoder = &s_gd_ecc_decoder_max4;
            break;
        case GIGADEVICE_DI_95: // GD5F4GM8UExxG - 8 位/528B ECC 强度
        case GIGADEVICE_DI_85: // GD5F4GM8RExxG - 8 位/528B
            // 单平面；IDM 要求源块和目标块的奇偶性一致
            // （IDM 的 2Gb 分区限制暂未处理）
            p_dev->chip_info.num_blocks = 4096;
            p_dev->chip_info.flags = NAND_FLAG_IDM_SAME_PARITY_REQUIRED;
            p_dev->ecc_decoder = &s_gd_ecc_decoder_max8;
            break;
        case GIGADEVICE_DI_94: // GD5F4GM7UExxG - 8 位/528B ECC 强度
            // 单平面；IDM 要求源块和目标块的奇偶性一致
            p_dev->chip_info.log2_page_size = 12;  // 每页 4096 字节
            p_dev->chip_info.num_blocks = 2048;
            p_dev->chip_info.flags = NAND_FLAG_IDM_SAME_PARITY_REQUIRED;
            p_dev->ecc_decoder = &s_gd_ecc_decoder_max8;
            break;
        case GIGADEVICE_DI_99: // GD5F8GM8UExxG - 8 位/528B ECC 强度
            // 两个 LUN，每个 2048 块（CASN 页）；IDM 要求同一 LUN 内奇偶性一致
            p_dev->chip_info.log2_page_size = 12; // 每页 4096 字节
            p_dev->chip_info.num_blocks = 4096;
            p_dev->chip_info.num_luns_per_target = 2;
            p_dev->chip_info.flags = NAND_FLAG_IDM_SAME_PARITY_REQUIRED;
            p_dev->ecc_decoder = &s_gd_ecc_decoder_max8;
            break;
        default:
            return NANDFLASH_ERR_NOT_FIND;
    }
    
    p_dev->chip_info.device_id = device_id;
    p_dev->chip_info.has_quad_enable_bit = 1;
    p_dev->chip_info.quad_enable_bit_pos = 0;
    p_dev->chip_info.read_page_delay_us = 25;
    p_dev->chip_info.erase_block_delay_us = 3200;
    p_dev->chip_info.program_page_delay_us = 380;
    return NANDFLASH_ERR_SUCCESS;
}
#endif /* HTD_NANDFLASH_DEV_USING_SPI */

