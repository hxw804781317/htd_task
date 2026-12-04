// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _DRV_NANDFLASH_CHIP_H_
#define _DRV_NANDFLASH_CHIP_H_

#include <stdint.h>
#include "nand_spi_ecc_decode.h"
#include "drv_nandflash_spi.h"

#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/

#define INVALID_PAGE 0xFFFF

// 真正的硬件双平面设备（例如 Micron MT29F2G）：平面索引编码在列地址中。
// 参见 spi_nandflash_column_address_get()。
#define NAND_FLAG_HAS_PROG_PLANE_SELECT         __BIT(0)
#define NAND_FLAG_HAS_READ_PLANE_SELECT         __BIT(1)
// 单平面设备，但其 Internal Data Move 要求奇偶块编号一致（例如部分 GigaDevice
// 型号）。当奇偶性不同时，页拷贝走 RAM 路径。
#define NAND_FLAG_IDM_SAME_PARITY_REQUIRED      __BIT(2)
// 出厂坏块标记只占用第 0 页 OOB 的第 0 字节。
#define NAND_FLAG_BBM_FIRST_BYTE_ONLY           __BIT(3)


/**
 * @brief 初始化兆易创新 nandflash
 */
int32_t spi_nandflash_chip_gigadevice_init(spi_nandflash_dev_t *dev);
/**
 * @brief 初始化 Alliance Memory NAND flash
 */
int32_t spi_nandflash_chip_alliance_init(spi_nandflash_dev_t *dev);
/**
 * @brief 初始化 Winbond NAND flash
 */
int32_t spi_nandflash_chip_winbond_init(spi_nandflash_dev_t *dev);
/**
 * @brief 初始化 Micron NAND flash
 */
int32_t spi_nandflash_chip_micron_init(spi_nandflash_dev_t *dev);
/**
 * @brief 初始化 Zetta NAND flash
 */
int32_t spi_nandflash_chip_zetta_init(spi_nandflash_dev_t *dev);
/**
 * @brief 初始化 Zbit NAND flash
 */
int32_t spi_nandflash_chip_zbit_init(spi_nandflash_dev_t *dev);
/**
 * @brief 初始化 XTX NAND flash
 */
int32_t spi_nandflash_chip_xtx_init(spi_nandflash_dev_t *dev);
/**
 * @brief 初始化 Fudan Microelectronics NAND flash
 */
int32_t spi_nandflash_chip_fm_init(spi_nandflash_dev_t *dev);
/**
 * @brief 初始化 Macronix NAND flash
 */
int32_t spi_nandflash_chip_macronix_init(spi_nandflash_dev_t *dev);

#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_DRV_NANDFLASH_CHIP_H_*/

