// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _DRV_NANDFLASH_ECC_DECODE_H_
#define _DRV_NANDFLASH_ECC_DECODE_H_

#include <stdbool.h>
#include <stdint.h>
#include "htd_dev_nand_spi.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 当状态不包含纠正位数时，nand_ecc_max_bits_corrected() 的返回值。 */
#define NAND_ECC_BITS_UNKNOWN UINT8_MAX

/** @brief 提取 C0h 和 GigaDevice F0h 使用的 2 位 ECC 状态字段（位 [5:4]）。 */
#define NAND_ECC_2BIT_FIELD(reg)        (((reg) >> 4) & 0b11u)

/** @brief 提取 C0h 使用的 3 位 ECC 状态字段（位 [6:4]）。 */
#define NAND_ECC_3BIT_FIELD(reg)        (((reg) >> 4) & 0b111u)

/** @brief 所有厂商含义相同的 2 位 ECC 状态值。01b 和 11b 的含义不同。 */
#define NAND_ECC_2BIT_NO_ERROR          0b00
#define NAND_ECC_2BIT_UNCORRECTABLE     0b10

/**
 * @brief 某状态类别对应的最坏情况纠正位数（范围上限）。
 *
 * 数据刷新会将此值与可调阈值比较。使用最大值（而非最小值）时，如果阈值落在
 * 某个范围内部，可能会提前刷新；使用最小值则可能漏掉必要的刷新。
 *
 * @return 纠正位数（NAND_ECC_OK 为 0），或在不适用纠正计数时返回
 *         NAND_ECC_BITS_UNKNOWN（未纠正、无效或不是状态）。
 */
static inline uint8_t nand_ecc_max_bits_corrected(nand_ecc_status_t status)
{
    switch (status) {
    case NAND_ECC_1_TO_3_BITS_CORRECTED:
        return 3;
    case NAND_ECC_4_TO_6_BITS_CORRECTED:
        return 6;
    case NAND_ECC_7_8_BITS_CORRECTED:
        return 8;
    case NAND_ECC_1_TO_4_BITS_CORRECTED:
        return 4;
    case NAND_ECC_1_TO_7_BITS_CORRECTED:
        return 7;
    case NAND_ECC_1_BIT_CORRECTED:
        return 1;
    case NAND_ECC_2_BITS_CORRECTED:
        return 2;
    case NAND_ECC_3_BITS_CORRECTED:
        return 3;
    case NAND_ECC_4_BITS_CORRECTED:
        return 4;
    case NAND_ECC_5_BITS_CORRECTED:
        return 5;
    case NAND_ECC_6_BITS_CORRECTED:
        return 6;
    case NAND_ECC_7_BITS_CORRECTED:
        return 7;
    case NAND_ECC_8_BITS_CORRECTED:
        return 8;
    case NAND_ECC_5_TO_8_BITS_CORRECTED:
        return 8;
    case NAND_ECC_OK:
        return 0;
    case NAND_ECC_NOT_CORRECTED:
    case NAND_ECC_UNKNOWN:
    case NAND_ECC_INVALID:
    case NAND_ECC_MAX:
        return NAND_ECC_BITS_UNKNOWN;
    }
    /* 上面没有 default：这样 -Wswitch 会标记任何遗漏的 nand_ecc_status_t 值。 */
    return NAND_ECC_BITS_UNKNOWN;
}

/**
 * @brief 检查上次读取的纠正位数是否需要进行数据刷新。
 *
 * 不带位数信息的状态（未纠正、无效、未知）永远不会超过阈值。
 *
 * @param ecc  包含上次状态和刷新阈值的 ECC 数据。
 * @return 如果纠正位数达到或超过阈值，返回 true。
 */
static inline bool nand_ecc_exceeds_data_refresh_threshold(const nand_ecc_data_t *ecc)
{
    uint8_t bits = nand_ecc_max_bits_corrected(ecc->ecc_corrected_bits_status);
    return bits != NAND_ECC_BITS_UNKNOWN && bits >= ecc->ecc_data_refresh_threshold;
}

/**
 * @brief 对某些厂商 ECC 扩展寄存器的操作，用于细化部分 C0h 值，例如得到精确的
 *        纠正位数。
 *
 * 只有 read 会访问 SPI 总线；needs_read 和 decode 是纯函数，主机测试可直接调用。
 */
typedef struct nand_ecc_ext_reg_ops_s {
    /** 如果该 C0h 值必须通过扩展寄存器细化，则为 true。 */
    bool (*needs_read)(uint8_t status_c0);
    /** 读取扩展寄存器字节。 */
    int32_t (*read)(spi_nandflash_dev_t *dev, uint8_t *reg_value);
    /** 将扩展寄存器字节映射为状态。仅使用 read 返回的值调用。 */
    nand_ecc_status_t (*decode)(uint8_t reg_value);
} nand_ecc_ext_reg_ops_t;

/**
 * @brief 每个芯片的 ECC 状态解码器，安装到 spi_nandflash_dev_t::ecc_decoder。
 *
 * 读页之后，驱动读取 C0h。如果设置了 ext_reg_ops 且
 * ext_reg_ops->needs_read(C0h) 为 true，则读取扩展寄存器并调用
 * ext_reg_ops->decode()；否则调用 decode(C0h)。
 */
typedef struct nand_ecc_decoder_s {
    /** 将 C0h 映射为状态。永不为 NULL；当 ext_reg_ops->needs_read(C0h) 为 true 时不调用。 */
    nand_ecc_status_t (*decode)(uint8_t status_c0);
    /** 对于仅从 C0h 解码的芯片为 NULL。 */
    const nand_ecc_ext_reg_ops_t *ext_reg_ops;
} nand_ecc_decoder_t;

/*
 * 仅通过 C0h 报告 ECC 状态的芯片所使用的纯解码器。每个函数接收原始 C0h 字节。
 *
 * 命名：
 *   Nbit     仅解码 C0h 中的 N 位 ECCS 字段，采用任何厂商都可复用的布局。
 *   maxN     芯片内部 ECC 每个 ECC 步骤最多纠正 N 位。
 *   default  未安装解码器的芯片所使用的、与纠正强度无关的兜底解码器。
 * 针对厂商专用 C0h 布局或厂商专用寄存器的解码器，放在对应厂商的文件中
 * （例如 nand_gigadevice_ecc_decode.c、nand_xtx_ecc_decode.c），不放在这里。
 */

/** @brief 2 位 ECCS（C0h [5:4]）：00 正常，01 纠正 1-3 位，10 未纠正，11 纠正 4-6 位。默认解码器。 */
nand_ecc_status_t nand_ecc_decode_2bit_default(uint8_t status_c0);

/** @brief 3 位 ECCS（C0h [6:4]）。保留模式 100b、110b、111b 映射为 NAND_ECC_INVALID。 */
nand_ecc_status_t nand_ecc_decode_3bit(uint8_t status_c0);

/** @brief 2 位 ECCS，4 位纠正强度：01b 表示纠正 1-3 位（无计数），11b 表示恰好 4 位。 */
nand_ecc_status_t nand_ecc_decode_2bit_max4(uint8_t status_c0);

/** @brief 2 位 ECCS，8 位纠正强度：01b 表示纠正 1-7 位（无计数），11b 表示恰好 8 位。 */
nand_ecc_status_t nand_ecc_decode_2bit_max8(uint8_t status_c0);

/**
 * @brief 2 位 ECCS，1 位（Hamming）纠正强度：01b 表示恰好 1 位。10b 和 11b 都表示
 *        NAND_ECC_NOT_CORRECTED（Winbond W25N512G、W25N01GV/GW/JW：11b 表示连续
 *        读模式下出现 2 位错误）。
 */
nand_ecc_status_t nand_ecc_decode_2bit_max1(uint8_t status_c0);

/* 上述纯解码器对应的解码器描述符（无需额外读取寄存器）。 */
extern const nand_ecc_decoder_t nand_ecc_decoder_2bit_default;
extern const nand_ecc_decoder_t nand_ecc_decoder_3bit;
extern const nand_ecc_decoder_t nand_ecc_decoder_2bit_max1;
extern const nand_ecc_decoder_t nand_ecc_decoder_2bit_max4;
extern const nand_ecc_decoder_t nand_ecc_decoder_2bit_max8;

/**
 * @brief 检查 2 位 ECCS 字段（C0h 位 [5:4]）是否报告了纠正（01b 或 11b）。
 *
 * 对于在单独寄存器中报告精确计数的芯片（Macronix ECCSR、Winbond KV MBF），此函数
 * 用作 nand_ecc_ext_reg_ops_t::needs_read：01b 和 11b 只差厂商定义的阈值。
 *
 * @param status_c0  原始 C0h 状态字节。
 * @return ECCS 为 01b 或 11b 时返回 true。
 */
bool nand_ecc_2bit_reports_correction(uint8_t status_c0);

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
nand_ecc_status_t nand_ecc_status_from_count(uint8_t count);

/**
 * @brief 解码刚读取页的 ECC 状态，并使用 dev->ecc_decoder 记录到
 *        dev->chip.ecc_data.ecc_corrected_bits_status。
 *
 * 如果解码器需要扩展寄存器，则读取该寄存器。dhara_glue.c 依赖
 * nand_read()/nand_copy() 返回 ESP_FAIL 来表示这种 ECC 判定结果。
 *
 * @param dev        设备句柄；dev->ecc_decoder 必须已设置。
 * @param status_c0  页加载后读取的原始 C0h 状态字节。
 * @return 数据可用时返回 ESP_OK；状态不可纠正或无效时返回 ESP_FAIL；扩展寄存器
 *         读取错误原样返回（此时记录的状态为 NAND_ECC_INVALID）。
 */
int32_t nand_ecc_check_status(spi_nandflash_dev_t *dev, uint8_t status_c0);


#ifdef __cplusplus
}
#endif
#endif /*_DRV_NANDFLASH_ECC_DECODE_H_*/

