// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL       4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "ecc.decode"
#include "htd_device.h"
#include "htd_dev_nand_spi.h"
#include "nand_spi_ecc_decode.h"


static const nand_ecc_status_t s_ecc_2bit_default_map[4] = {
    [0] = NAND_ECC_OK,
    [1] = NAND_ECC_1_TO_3_BITS_CORRECTED,
    [2] = NAND_ECC_NOT_CORRECTED,
    [3] = NAND_ECC_4_TO_6_BITS_CORRECTED,
};

/* 原始 3 位 ECCS -> 驱动状态。保留组合（4、6、7）为无效值。 */
static const nand_ecc_status_t s_ecc_3bit_map[8] = {
    [0] = NAND_ECC_OK,
    [1] = NAND_ECC_1_TO_3_BITS_CORRECTED,
    [2] = NAND_ECC_NOT_CORRECTED,
    [3] = NAND_ECC_4_TO_6_BITS_CORRECTED,
    [4] = NAND_ECC_INVALID,
    [5] = NAND_ECC_7_8_BITS_CORRECTED,
    [6] = NAND_ECC_INVALID,
    [7] = NAND_ECC_INVALID,
};

/* 2 位 ECCS：01b 表示“已纠正但低于最大值”（无计数），11b 表示“恰好纠正到最大值”。
 * 由芯片的内部 ECC 强度选择。 */
static const nand_ecc_status_t s_ecc_2bit_max4_map[4] = {
    [0] = NAND_ECC_OK,
    [1] = NAND_ECC_1_TO_3_BITS_CORRECTED,
    [2] = NAND_ECC_NOT_CORRECTED,
    [3] = NAND_ECC_4_BITS_CORRECTED,
};

static const nand_ecc_status_t s_ecc_2bit_max8_map[4] = {
    [0] = NAND_ECC_OK,
    [1] = NAND_ECC_1_TO_7_BITS_CORRECTED,
    [2] = NAND_ECC_NOT_CORRECTED,
    [3] = NAND_ECC_8_BITS_CORRECTED,
};

/* 1 位（Hamming）ECC：01b 表示恰好纠正 1 位。10b 表示页内出现 2 位错误；
 * 11b 表示多页出现 2 位错误（仅连续读模式）。两者都不可纠正。 */
static const nand_ecc_status_t s_ecc_2bit_max1_map[4] = {
    [0] = NAND_ECC_OK,
    [1] = NAND_ECC_1_BIT_CORRECTED,
    [2] = NAND_ECC_NOT_CORRECTED,
    [3] = NAND_ECC_NOT_CORRECTED,
};

/* 4 位厂商错误计数字段 -> 状态：0-8 为精确计数，1111b 表示“>8”（不可纠正），
 * 1001b-1110b 未定义。 */
#define ECC_COUNT_OVER_MAX  0b1111u

static const nand_ecc_status_t s_ecc_count_map[9] = {
    [0] = NAND_ECC_OK,
    [1] = NAND_ECC_1_BIT_CORRECTED,
    [2] = NAND_ECC_2_BITS_CORRECTED,
    [3] = NAND_ECC_3_BITS_CORRECTED,
    [4] = NAND_ECC_4_BITS_CORRECTED,
    [5] = NAND_ECC_5_BITS_CORRECTED,
    [6] = NAND_ECC_6_BITS_CORRECTED,
    [7] = NAND_ECC_7_BITS_CORRECTED,
    [8] = NAND_ECC_8_BITS_CORRECTED,
};

nand_ecc_status_t nand_ecc_decode_2bit_default(uint8_t status_c0)
{
    return s_ecc_2bit_default_map[NAND_ECC_2BIT_FIELD(status_c0)];
}

nand_ecc_status_t nand_ecc_decode_3bit(uint8_t status_c0)
{
    return s_ecc_3bit_map[NAND_ECC_3BIT_FIELD(status_c0)];
}

nand_ecc_status_t nand_ecc_decode_2bit_max4(uint8_t status_c0)
{
    return s_ecc_2bit_max4_map[NAND_ECC_2BIT_FIELD(status_c0)];
}

nand_ecc_status_t nand_ecc_decode_2bit_max8(uint8_t status_c0)
{
    return s_ecc_2bit_max8_map[NAND_ECC_2BIT_FIELD(status_c0)];
}

nand_ecc_status_t nand_ecc_decode_2bit_max1(uint8_t status_c0)
{
    return s_ecc_2bit_max1_map[NAND_ECC_2BIT_FIELD(status_c0)];
}

const nand_ecc_decoder_t nand_ecc_decoder_2bit_default = { .decode = nand_ecc_decode_2bit_default };
const nand_ecc_decoder_t nand_ecc_decoder_3bit         = { .decode = nand_ecc_decode_3bit };
const nand_ecc_decoder_t nand_ecc_decoder_2bit_max1    = { .decode = nand_ecc_decode_2bit_max1 };
const nand_ecc_decoder_t nand_ecc_decoder_2bit_max4    = { .decode = nand_ecc_decode_2bit_max4 };
const nand_ecc_decoder_t nand_ecc_decoder_2bit_max8    = { .decode = nand_ecc_decode_2bit_max8 };


/**
 * @brief 将从厂商寄存器读取的精确纠正位数映射为状态。
 *
 * 0 -> NAND_ECC_OK，1-8 -> 精确计数，1111b（>8）-> NAND_ECC_NOT_CORRECTED，未定义
 * （1001b-1110b）-> NAND_ECC_INVALID。用于 Macronix ECCSR[3:0] 和 Winbond KV MBF
 * （寄存器 30h [7:4]）。
 *
 * @param count  已从厂商寄存器提取的 4 位错误计数。
 * @return 解码后的 ECC 状态。
 */
nand_ecc_status_t nand_ecc_status_from_count(uint8_t count)
{
    if (count < sizeof(s_ecc_count_map) / sizeof(s_ecc_count_map[0])) {
        return s_ecc_count_map[count];
    }
    if (count == ECC_COUNT_OVER_MAX) {
        return NAND_ECC_NOT_CORRECTED;
    }
    return NAND_ECC_INVALID;
}

/**
 * @brief 检查 2 位 ECCS 字段（C0h 位 [5:4]）是否报告了纠正（01b 或 11b）。
 *
 * 对于在单独寄存器中报告精确计数的芯片（Macronix ECCSR、Winbond KV MBF），此函数
 * 用作 nand_ecc_ext_reg_ops_t::needs_read：01b 和 11b 只差厂商定义的阈值。
 *
 * @param status_c0  原始 C0h 状态字节。
 * @return ECCS 为 01b 或 11b 时返回 true。
 */
bool nand_ecc_2bit_reports_correction(uint8_t status_c0)
{
    const uint8_t s = NAND_ECC_2BIT_FIELD(status_c0);
    return s != NAND_ECC_2BIT_NO_ERROR && s != NAND_ECC_2BIT_UNCORRECTABLE;
}

/**
 * @brief 解码刚读取页的 ECC 状态，并使用 dev->ecc_decoder 记录到
 *        dev->chip_info.ecc_data.ecc_corrected_bits_status。
 *
 * 如果解码器需要扩展寄存器，则读取该寄存器。dhara_glue.c 依赖
 * nand_read()/nand_copy() 返回 ESP_FAIL 来表示这种 ECC 判定结果。
 *
 * @param dev        设备句柄；dev->ecc_decoder 必须已设置。
 * @param status_c0  页加载后读取的原始 C0h 状态字节。
 * @return 数据可用时返回 ESP_OK；状态不可纠正或无效时返回 ESP_FAIL；扩展寄存器
 *         读取错误原样返回（此时记录的状态为 NAND_ECC_INVALID）。
 */
int32_t nand_ecc_check_status(spi_nandflash_dev_t *dev, uint8_t status_c0)
{
    const nand_ecc_decoder_t *decoder = dev->ecc_decoder;
    nand_ecc_status_t *out = &dev->chip_info.ecc_data.ecc_corrected_bits_status;
    ASSERT(decoder && decoder->decode);
    
    const nand_ecc_ext_reg_ops_t *ext_reg_ops = decoder->ext_reg_ops;
    nand_ecc_status_t status;
    if (ext_reg_ops && ext_reg_ops->needs_read(status_c0)) {
        uint8_t ext_reg_value;
        int32_t ret = ext_reg_ops->read(dev, &ext_reg_value);
        if (ret != NANDFLASH_ERR_SUCCESS) {
            /* 状态未知：不是 ECC 判定，因此不要报告 NOT_CORRECTED。 */
            *out = NAND_ECC_INVALID;
            return ret;
        }
        status = ext_reg_ops->decode(ext_reg_value);
    } else {
        status = decoder->decode(status_c0);
    }
    *out = status;
    /* NAND_ECC_MAX 不是状态；解码器返回它属于缺陷，因此按故障安全处理。 */
    if (status == NAND_ECC_NOT_CORRECTED || status == NAND_ECC_INVALID || status >= NAND_ECC_MAX) {
        return NANDFLASH_ERR_FAILED;
    }
    return NANDFLASH_ERR_SUCCESS;
}



