// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _DRV_NANDFLASH_SPI_H_
#define _DRV_NANDFLASH_SPI_H_

#include <stdint.h>
#include <stdbool.h>
#include "htd_dev_nand_spi.h"
#include "nand_spi_defined.h"

#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/


//////////////////////////////////////////////////////////////////////
/*
 * SPI NAND 底层原语（单线 SPI 模式）。
 *
 * 本文件只做"命令 + 地址 + 数据"的时序拼装，不含任何芯片策略；厂商相关的
 * ECC 解码、几何参数在 drv_nandflash_chip_*.c 中完成。
 *
 * 约定：所有返回 int32_t 的函数，成功返回 NANDFLASH_ERR_SUCCESS(0)；
 *       读取类函数成功时返回读取到的字节数（便于和 sizeof(device_id) 比较）。
 */

// 事务标志（沿用 ESP-IDF 语义，当前实现在栈上拼缓冲，标志仅作兼容保留）
#define SPI_TRANS_USE_TXDATA        (1u << 0)
#define SPI_TRANS_USE_RXDATA        (1u << 1)

/* 一次 SPI NAND 事务：命令 + 可选地址 + 可选 dummy + 可选数据 */
typedef struct {
    uint8_t         command;        /*!< 命令码 */
    uint8_t         address_bytes;  /*!< 地址字节数 0~4，按大端发送 */
    uint32_t        address;        /*!< 地址值（列地址或页地址） */
    uint8_t         dummy_bytes;    /*!< 地址之后、数据之前的空字节数，快速读为 1 */
    const uint8_t  *mosi_data;      /*!< 写数据（可为 NULL） */
    uint16_t        mosi_len;       /*!< 写数据长度 */
    uint8_t        *miso_data;      /*!< 读数据（可为 NULL） */
    uint16_t        miso_len;       /*!< 读数据长度 */
    uint32_t        flags;          /*!< SPI_TRANS_USE_* 标志 */
} spi_nand_transaction_t;





//////////////////////////////////////////////////////////////////////
// 通用事务
int32_t spi_nandflash_execute_transaction(spi_nandflash_dev_t *p_dev, const spi_nand_transaction_t *p_trans);

// 厂商 ID / 设备 ID
int32_t spi_nandflash_manufacturer_id_read(spi_nandflash_dev_t *p_dev, uint8_t *manufacturer_id);
int32_t spi_nandflash_device_id_read(spi_nandflash_dev_t *p_dev, uint8_t *device_id, uint32_t dev_id_len);

// 特性寄存器（0x0F / 0x1F）
int32_t spi_nandflash_register_read(spi_nandflash_dev_t *p_dev, uint8_t reg, uint8_t *val);
int32_t spi_nandflash_register_write(spi_nandflash_dev_t *p_dev, uint8_t reg, uint8_t val);

// 写使能（0x06），每次擦/写之前必须调用
int32_t spi_nandflash_cmd_write_enable(spi_nandflash_dev_t *p_dev);
// 页读（0x13）：把目标页读入芯片内部 cache
int32_t spi_nandflash_cmd_page_read(spi_nandflash_dev_t *p_dev, uint32_t page);
// 从 cache 读数据（0x0B）：column 为页内列地址，可跨主区/OOB
int32_t spi_nandflash_cmd_read_fast(spi_nandflash_dev_t *p_dev, uint8_t *data, uint16_t column, uint16_t length);
// 写 cache（0x84）：仅写 cache，不掉电保存
int32_t spi_nandflash_cmd_program_load(spi_nandflash_dev_t *p_dev, const uint8_t *data, uint16_t column, uint16_t length);
// 把 cache 编程进指定页（0x10），不含等待
int32_t spi_nandflash_cmd_program_execute(spi_nandflash_dev_t *p_dev, uint32_t page);
// 擦除包含该页的块（0xD8），不含等待
int32_t spi_nandflash_cmd_erase(spi_nandflash_dev_t *p_dev, uint32_t page);

// 等待 BUSY 清零；status_out 非空时回传最后一次读到的 C0h 状态
int32_t spi_nandflash_wait_for_ready(spi_nandflash_dev_t *p_dev, uint32_t expected_operation_time_us, uint8_t *status_out);
// 编程 cache 并等待完成，检查 P_FAIL
int32_t spi_nandflash_program_execute_and_wait(spi_nandflash_dev_t *p_dev, uint32_t page);

// 页内列地址换算（含双平面 plane 选择位）
uint16_t spi_nandflash_column_address_get(spi_nandflash_dev_t *p_dev, uint32_t block_id, uint32_t offset);


#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_DRV_NANDFLASH_SPI_H_*/