// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
//#define DEBUG_LVL       4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "nand.spi"
#include "htd_device.h"
#include "drv_nandflash_chip.h"

#if (defined(HTD_NANDFLASH_DEV_USING_SPI))
//////////////////////////////////////////////////////////////////////
/* 支持单线（1-1-1）、双线（1-2-2）、四线（1-4-4）三种时序：
 *   读 cache：0x0B（1 线）/ 0xBB（双线 I/O）/ 0xEB（四线 I/O）
 *   写 cache：0x84（1 线）/ 0x32（四线输入页编程），双线没有对应的写命令
 * 线宽由 spi_nandflash_dev_t.bus_lines 决定；双线/四线要求芯片打开 QE 位，
 * 在 init 里探测完型号后设置。 */
static spim_handle_t *m_nandflash_bus = NULL;
static spi_nandflash_dev_t m_spi_nandflash_dev;

#define NAND_CMD_HEADER_MAX         (1 + 4 + 8)     /* 命令 + 4 字节地址 + 8 字节 dummy */

#define NAND_DEVICE_ID_MAX          8

// 默认数据线宽，由 Kconfig(HTD_NANDFLASH_BUS_LINES) 给出，驱动内部仍会校验
#ifndef HTD_NANDFLASH_BUS_LINES
    #define HTD_NANDFLASH_BUS_LINES     1
#endif

// QSPI 引脚组未配置时给默认值，避免直接引用报未定义
#ifndef HTD_NANDFLASH_PIN_QSPI_CS
    #define HTD_NANDFLASH_PIN_QSPI_CS       (-1)
#endif
#ifndef HTD_NANDFLASH_PIN_QSPI_SCK
    #define HTD_NANDFLASH_PIN_QSPI_SCK      (-1)
#endif
#ifndef HTD_NANDFLASH_PIN_QSPI_IO0
    #define HTD_NANDFLASH_PIN_QSPI_IO0      (-1)
#endif
#ifndef HTD_NANDFLASH_PIN_QSPI_IO1
    #define HTD_NANDFLASH_PIN_QSPI_IO1      (-1)
#endif
#ifndef HTD_NANDFLASH_PIN_QSPI_IO2
    #define HTD_NANDFLASH_PIN_QSPI_IO2      (-1)
#endif
#ifndef HTD_NANDFLASH_PIN_QSPI_IO3
    #define HTD_NANDFLASH_PIN_QSPI_IO3      (-1)
#endif


// @brief 一个块里的页数
static uint32_t spi_nandflash_pages_per_block(const nandspi_chip_info_t *p_info)
{
    return 1u << p_info->log2_ppb;
}

// @brief 总页数
static uint32_t spi_nandflash_pages_count(const nandspi_chip_info_t *p_info)
{
    return (uint32_t)((uint64_t)spi_nandflash_pages_per_block(p_info) * p_info->num_blocks);
}

/*
 * 厂商 init 只填 log2_page_size / log2_ppb / num_blocks 等"人类可读"的几何参数，
 * page_size / block_size / oob_size 在这里由它们推导，保证与上层的校验一致。
 */
static void spi_nandflash_chip_info_sync(spi_nandflash_dev_t *p_dev)
{
    nandspi_chip_info_t *p_info = &p_dev->chip_info;
    if (p_info->log2_page_size == 0) {
        p_info->log2_page_size = 11;                /* 默认 2KB 页 */
    }
    if (p_info->log2_ppb == 0) {
        p_info->log2_ppb = 6;                       /* 默认每块 64 页 */
    }
    p_info->page_size  = 1u << p_info->log2_page_size;
    p_info->block_size = p_info->page_size << p_info->log2_ppb;
    if (p_info->oob_size == 0) {
        p_info->oob_size = p_info->page_size / 32;  /* 2KB->64B，4KB->128B */
    }
    if (p_info->num_planes == 0) {
        p_info->num_planes = 1;
    }
    if (p_info->num_luns_per_target == 0) {
        p_info->num_luns_per_target = 1;
    }
}

// @brief 多个消息一次 xfer，整个事务内 CS 保持有效
static int32_t nand_bus_xfer(spim_msg_t *p_msg, uint32_t msg_count)
{
    if (m_nandflash_bus == NULL) {
        return NANDFLASH_ERR_INVALID_STATE;
    }
    int32_t ret = htd_spim_xfer(m_nandflash_bus, p_msg, msg_count);
    if (ret != (int32_t)msg_count) {
        print_error("spi xfer failed, ret=%d, msg_count=%lu", ret, msg_count);
        return NANDFLASH_ERR_FAILED;
    }
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 通用事务：命令(1) + 地址(0~4) + dummy(0~8) + 写数据 + 读数据
int32_t spi_nandflash_execute_transaction(spi_nandflash_dev_t *p_dev, const spi_nand_transaction_t *p_trans)
{
    (void)p_dev;
    if (p_trans == NULL || p_trans->address_bytes > 4 || p_trans->dummy_clocks > 32) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }
    if (m_nandflash_bus == NULL) {
        return NANDFLASH_ERR_INVALID_STATE;
    }

    uint8_t cmd_lines  = p_trans->cmd_lines  ? p_trans->cmd_lines  : 1;
    uint8_t addr_lines = p_trans->addr_lines ? p_trans->addr_lines : 1;
    uint8_t data_lines = p_trans->data_lines ? p_trans->data_lines : 1;

    /* 全单线走原来的字节流拼装；dummy 以字节为单位塞在头里 */
    if (cmd_lines == 1 && addr_lines == 1 && data_lines == 1) {
        if ((p_trans->dummy_clocks & 0x07) != 0) {
            return NANDFLASH_ERR_INVALID_PARAM;
        }
        uint8_t header[NAND_CMD_HEADER_MAX];
        uint16_t header_len = 0;
        header[header_len++] = p_trans->command;
        for (int32_t i = (int32_t)p_trans->address_bytes - 1; i >= 0; --i) {
            header[header_len++] = (uint8_t)(p_trans->address >> (8 * i));
        }
        for (uint8_t i = 0; i < (uint8_t)(p_trans->dummy_clocks >> 3); ++i) {
            header[header_len++] = 0x00;
        }

        spim_msg_t msg[3];
        uint32_t msg_count = 0;
        msg[msg_count].flags = SPIM_MSG_FLAG_TX | SPIM_MSG_FLAG_BLOCK;
        msg[msg_count].buff  = header;
        msg[msg_count].len   = header_len;
        msg_count++;
        if (p_trans->mosi_data && p_trans->mosi_len) {
            msg[msg_count].flags = SPIM_MSG_FLAG_TX | SPIM_MSG_FLAG_BLOCK;
            msg[msg_count].buff  = (uint8_t *)p_trans->mosi_data;
            msg[msg_count].len   = p_trans->mosi_len;
            msg_count++;
        }
        if (p_trans->miso_data && p_trans->miso_len) {
            msg[msg_count].flags = SPIM_MSG_FLAG_RX | SPIM_MSG_FLAG_BLOCK;
            msg[msg_count].buff  = p_trans->miso_data;
            msg[msg_count].len   = p_trans->miso_len;
            msg_count++;
        }
        return nand_bus_xfer(msg, msg_count);
    }

    /* 双线/四线：交给总线层的多线事务接口，dummy 按时钟数传 */
    if ((cmd_lines != 1 && cmd_lines != 2 && cmd_lines != 4) ||
        (addr_lines != 1 && addr_lines != 2 && addr_lines != 4) ||
        (data_lines != 1 && data_lines != 2 && data_lines != 4)) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }
    spim_lines_xfer_t xfer = {
        .command      = p_trans->command,
        .cmd_lines    = cmd_lines,
        .addr_bytes   = p_trans->address_bytes,
        .addr_lines   = addr_lines,
        .data_lines   = data_lines,
        .address      = p_trans->address,
        .dummy_clocks = p_trans->dummy_clocks,
        .tx           = p_trans->mosi_data,
        .tx_len       = p_trans->mosi_len,
        .rx           = p_trans->miso_data,
        .rx_len       = p_trans->miso_len,
    };
    int32_t ret = htd_spim_xfer_lines(m_nandflash_bus, &xfer);
    if (ret < 0) {
        print_error("spi lines xfer failed, cmd=0x%02x, lines=%u/%u/%u, ret=%d",
                    p_trans->command, cmd_lines, addr_lines, data_lines, ret);
        return NANDFLASH_ERR_FAILED;
    }
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 读取厂商 ID；成功返回读取到的字节数(1)
int32_t spi_nandflash_manufacturer_id_read(spi_nandflash_dev_t *p_dev, uint8_t *manufacturer_id)
{
    spi_nand_transaction_t trans = {
        .command       = CMD_READ_ID,
        .address_bytes = 0,
        .dummy_clocks  = 8,
        .miso_data     = manufacturer_id,
        .miso_len      = 1,
    };
    int32_t ret = spi_nandflash_execute_transaction(p_dev, &trans);
    return (ret == NANDFLASH_ERR_SUCCESS) ? 1 : ret;
}

// @brief 读取设备 ID（跳过前导的厂商 ID 字节）；成功返回读取到的字节数
int32_t spi_nandflash_device_id_read(spi_nandflash_dev_t *p_dev, uint8_t *device_id, uint32_t dev_id_len)
{
    uint8_t buf[NAND_DEVICE_ID_MAX + 1];
    if (device_id == NULL || dev_id_len == 0 || dev_id_len > NAND_DEVICE_ID_MAX) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }

    spi_nand_transaction_t trans = {
        .command       = CMD_READ_ID,
        .address_bytes = 0,
        .dummy_clocks  = 8,
        .miso_data     = buf,
        .miso_len      = (uint16_t)(dev_id_len + 1),    /* 第 1 字节是厂商 ID */
    };
    int32_t ret = spi_nandflash_execute_transaction(p_dev, &trans);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        return ret;
    }
    htd_memcpy(device_id, &buf[1], dev_id_len);
    return (int32_t)dev_id_len;
}

// @brief 读特性寄存器（0x0F + 1 字节寄存器地址 + 1 字节数据）
int32_t spi_nandflash_register_read(spi_nandflash_dev_t *p_dev, uint8_t reg, uint8_t *val)
{
    if (val == NULL) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }
    spi_nand_transaction_t trans = {
        .command       = CMD_READ_REGISTER,
        .address_bytes = 1,
        .address       = reg,
        .miso_data     = val,
        .miso_len      = 1,
    };
    return spi_nandflash_execute_transaction(p_dev, &trans);
}

// @brief 写特性寄存器（0x1F + 1 字节寄存器地址 + 1 字节数据）
int32_t spi_nandflash_register_write(spi_nandflash_dev_t *p_dev, uint8_t reg, uint8_t val)
{
    spi_nand_transaction_t trans = {
        .command       = CMD_SET_REGISTER,
        .address_bytes = 1,
        .address       = reg,
        .mosi_data     = &val,
        .mosi_len      = 1,
    };
    return spi_nandflash_execute_transaction(p_dev, &trans);
}

// @brief 写使能
int32_t spi_nandflash_cmd_write_enable(spi_nandflash_dev_t *p_dev)
{
    spi_nand_transaction_t trans = {
        .command       = CMD_WRITE_ENABLE,
        .address_bytes = 0,
    };
    return spi_nandflash_execute_transaction(p_dev, &trans);
}

/*
 * 页内列地址：主区偏移直接作为列地址；OOB 从 page_size 开始。
 * 硬件双平面器件把平面索引编码在列地址的 (log2_page_size + 1) 位上。
 */
uint16_t spi_nandflash_column_address_get(spi_nandflash_dev_t *p_dev, uint32_t block_id, uint32_t offset)
{
    nandspi_chip_info_t *p_info = &p_dev->chip_info;
    uint32_t column_addr = offset;
    if ((p_info->flags & NAND_FLAG_HAS_READ_PLANE_SELECT) ||
        (p_info->flags & NAND_FLAG_HAS_PROG_PLANE_SELECT)) {
        if (p_info->num_planes == 0) {
            print_error("invalid number of planes (0)");
            return (uint16_t)column_addr;
        }
        uint32_t plane = block_id % p_info->num_planes;
        column_addr += plane << (p_info->log2_page_size + 1);
    }
    return (uint16_t)column_addr;
}

// @brief 等待 BUSY 清零；返回成功时 status_out 为最后一次 C0h 值
int32_t spi_nandflash_wait_for_ready(spi_nandflash_dev_t *p_dev, uint32_t expected_operation_time_us, uint8_t *status_out)
{
    #define ROM_WAIT_THRESHOLD_US 1000
    /* 厂商表给出的是典型 tR/tPROG/tBERS 值；数据手册中的最大值通常是该值的数倍。
     * 将挂起上限设成典型值的 10 倍再加一个 tick，避免最大值与 tick 取整导致误超时。
     * 如果实际 BUSY 时间超过传入延迟的 10 倍，则该上限不再适用。 */
    #define NAND_WAIT_READY_TIMEOUT_MULT 10U

    uint8_t status = 0;
    uint32_t start_ms = htd_time_ms_get();
    uint64_t timeout_us = (uint64_t)expected_operation_time_us * NAND_WAIT_READY_TIMEOUT_MULT;
    uint32_t timeout_ms = (uint32_t)((timeout_us + 999U) / 1000U);
    if (timeout_ms == 0) {
        timeout_ms = 1;
    }

    while (true) {
        int32_t ret = spi_nandflash_register_read(p_dev, REG_STATUS, &status);
        if (ret != NANDFLASH_ERR_SUCCESS) {
            return ret;
        }
        if ((status & STAT_BUSY) == 0) {
            if (status_out) {
                *status_out = status;
            }
            return NANDFLASH_ERR_SUCCESS;
        }
        if (htd_time_ms_diff(htd_time_ms_get(), start_ms) >= timeout_ms) {
            print_error("nand busy timeout, status=0x%02x", status);
            return NANDFLASH_ERR_TIMEOUT;
        }
        if (expected_operation_time_us >= ROM_WAIT_THRESHOLD_US) {
            htd_delay_us(100);
        }
    }
}

// @brief 页读命令（0x13），把目标页搬进芯片内部 cache
int32_t spi_nandflash_cmd_page_read(spi_nandflash_dev_t *p_dev, uint32_t page)
{
    spi_nand_transaction_t trans = {
        .command       = CMD_PAGE_READ,
        .address_bytes = 3,
        .address       = page,
    };
    return spi_nandflash_execute_transaction(p_dev, &trans);
}

// @brief 从 cache 读数据：单线 0x0B / 双线 0xBB / 四线 0xEB，column 为页内列地址
int32_t spi_nandflash_cmd_read_fast(spi_nandflash_dev_t *p_dev, uint8_t *data, uint16_t column, uint16_t length)
{
    if (data == NULL || length == 0) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }

    spi_nand_transaction_t trans = {
        .command       = CMD_READ_FAST,
        .cmd_lines     = 1,
        .address_bytes = 2,
        .addr_lines    = 1,
        .data_lines    = 1,
        .address       = column,
        .dummy_clocks  = NAND_DUMMY_CLOCKS_1X,
        .miso_data     = data,
        .miso_len      = length,
    };

    if (p_dev->bus_lines == NANDFLASH_BUS_LINES_DUAL) {
        /* 双线 I/O 快读：命令 1 线，地址 2 线，4 个空时钟，数据 2 线 */
        trans.command      = CMD_READ_DIO;
        trans.addr_lines   = 2;
        trans.data_lines   = 2;
        trans.dummy_clocks = NAND_DUMMY_CLOCKS_DIO;
    } else if (p_dev->bus_lines == NANDFLASH_BUS_LINES_QUAD) {
        /* 四线 I/O 快读：命令 1 线，地址 4 线，空时钟按芯片手册，数据 4 线 */
        trans.command      = CMD_READ_QIO;
        trans.addr_lines   = 4;
        trans.data_lines   = 4;
        trans.dummy_clocks = p_dev->chip_info.qio_dummy_cycles ?
                             p_dev->chip_info.qio_dummy_cycles : NAND_DUMMY_CLOCKS_QIO;
    }
    return spi_nandflash_execute_transaction(p_dev, &trans);
}

// @brief 写 cache：单线/双线 0x84，四线 0x32（四线输入页编程），最小单位是一页
int32_t spi_nandflash_cmd_program_load(spi_nandflash_dev_t *p_dev, const uint8_t *data, uint16_t column, uint16_t length)
{
    if (data == NULL || length == 0) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }

    spi_nand_transaction_t trans = {
        .command       = CMD_PROGRAM_LOAD,
        .cmd_lines     = 1,
        .address_bytes = 2,
        .addr_lines    = 1,
        .data_lines    = 1,
        .address       = column,
        .dummy_clocks  = 0,
        .mosi_data     = data,
        .mosi_len      = length,
    };

    if (p_dev->bus_lines == NANDFLASH_BUS_LINES_QUAD) {
        /* 四线输入页编程：命令 1 线、地址 1 线、8 个空时钟、数据 4 线 */
        trans.command      = CMD_PROGRAM_LOAD_QUAD;
        trans.data_lines   = 4;
        trans.dummy_clocks = NAND_DUMMY_CLOCKS_LOAD_X4;
    }
    /* 双线没有对应的 cache 写命令，保持 0x84 单线写 */
    return spi_nandflash_execute_transaction(p_dev, &trans);
}

// @brief 把 cache 编程进指定页（0x10）
int32_t spi_nandflash_cmd_program_execute(spi_nandflash_dev_t *p_dev, uint32_t page)
{
    spi_nand_transaction_t trans = {
        .command       = CMD_PROGRAM_EXECUTE,
        .address_bytes = 3,
        .address       = page,
    };
    return spi_nandflash_execute_transaction(p_dev, &trans);
}

// @brief 擦除页面所属的块（0xD8），page 传块内第 0 页
int32_t spi_nandflash_cmd_erase(spi_nandflash_dev_t *p_dev, uint32_t page)
{
    spi_nand_transaction_t trans = {
        .command       = CMD_ERASE_BLOCK,
        .address_bytes = 3,
        .address       = page,
    };
    return spi_nandflash_execute_transaction(p_dev, &trans);
}

// @brief 编程并等待；P_FAIL 置位说明烧写失败
int32_t spi_nandflash_program_execute_and_wait(spi_nandflash_dev_t *p_dev, uint32_t page)
{
    uint8_t status = 0;
    int32_t ret = spi_nandflash_cmd_program_execute(p_dev, page);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        return ret;
    }
    ret = spi_nandflash_wait_for_ready(p_dev, p_dev->chip_info.program_page_delay_us, &status);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        return ret;
    }
    if ((status & STAT_PROGRAM_FAILED) != 0) {
        print_error("program failed, page=%lu, status=0x%02x", page, status);
        return NANDFLASH_ERR_FAILED;
    }
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 页读 + 等待
static int32_t spi_nandflash_page_read_and_wait(spi_nandflash_dev_t *p_dev, uint32_t page, uint8_t *status_out)
{
    int32_t ret = spi_nandflash_cmd_page_read(p_dev, page);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        return ret;
    }
    return spi_nandflash_wait_for_ready(p_dev, p_dev->chip_info.read_page_delay_us, status_out);
}




//////////////////////////////////////////////////////////////////////
// @brief 写入数据，nandflash 最小写入单元为一页
static int32_t drv_spi_nandflash_page_write(uint32_t page_id, const uint8_t *p_page_data)
{
    spi_nandflash_dev_t *p_dev = &m_spi_nandflash_dev;
    if (m_nandflash_bus == NULL) {
        return NANDFLASH_ERR_INVALID_STATE;
    }
    if (p_page_data == NULL) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }
    if (page_id >= spi_nandflash_pages_count(&p_dev->chip_info)) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }

    uint32_t block_id = page_id >> p_dev->chip_info.log2_ppb;
    uint16_t column = spi_nandflash_column_address_get(p_dev, block_id, 0);

    int32_t ret = spi_nandflash_cmd_write_enable(p_dev);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        return ret;
    }
    /* 只写主数据区（page_size 字节），OOB 的 ECC 由芯片内部 ECC 引擎生成 */
    ret = spi_nandflash_cmd_program_load(p_dev, p_page_data, column, (uint16_t)p_dev->chip_info.page_size);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        return ret;
    }
    return spi_nandflash_program_execute_and_wait(p_dev, page_id);
}

// @brief 页读取：整页读入 cache，校验 ECC 后再按 offset/len 搬出
static int32_t drv_spi_nandflash_page_read(uint32_t page_id, uint32_t offset, uint8_t *p_page_data, uint32_t page_data_len)
{
    spi_nandflash_dev_t *p_dev = &m_spi_nandflash_dev;
    if (m_nandflash_bus == NULL) {
        return NANDFLASH_ERR_INVALID_STATE;
    }

    const nandspi_chip_info_t *p_info = &p_dev->chip_info;
    if (page_id >= spi_nandflash_pages_count(p_info) || offset > p_info->page_size ||
        page_data_len > (p_info->page_size - offset) ||
        (page_data_len && p_page_data == NULL)) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }

    uint8_t status = 0;
    int32_t ret = spi_nandflash_page_read_and_wait(p_dev, page_id, &status);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        return ret;
    }

    /* nand_ecc_check_status(): 0 表示数据可用，NANDFLASH_ERR_FAILED 表示
     * 不可纠正/无效，其余为扩展寄存器读取错误。 */
    ret = nand_ecc_check_status(p_dev, status);
    if (ret == NANDFLASH_ERR_FAILED) {
        print_error("read ecc error, page=%lu, status=0x%02x", page_id, status);
        return NANDFLASH_ERR_ECC;
    }
    if (ret != NANDFLASH_ERR_SUCCESS) {
        return ret;
    }

    if (page_data_len == 0) {
        return NANDFLASH_ERR_SUCCESS;
    }
    uint32_t block_id = page_id >> p_info->log2_ppb;
    uint16_t column = spi_nandflash_column_address_get(p_dev, block_id, offset);
    return spi_nandflash_cmd_read_fast(p_dev, p_page_data, column, (uint16_t)page_data_len);
}

// @brief 页拷贝：SPI NAND 的 0x10 只能从 cache 编程，没有跨页 IDM 命令，
//        因此统一走"读源页(含 ECC 修复) -> 写目标页"的 RAM 路径。
//        NAND_FLAG_IDM_SAME_PARITY_REQUIRED 的奇偶块限制在这条路径下天然满足。
static int32_t drv_spi_nandflash_page_copy(uint32_t page_dst, uint32_t page_src)
{
    spi_nandflash_dev_t *p_dev = &m_spi_nandflash_dev;
    if (m_nandflash_bus == NULL) {
        return NANDFLASH_ERR_INVALID_STATE;
    }

    uint32_t page_size = p_dev->chip_info.page_size;
    uint8_t *p_data = (uint8_t *)htd_malloc(page_size);
    if (p_data == NULL) {
        return NANDFLASH_ERR_FAILED;
    }

    int32_t ret = drv_spi_nandflash_page_read(page_src, 0, p_data, page_size);
    if (ret == NANDFLASH_ERR_SUCCESS) {
        ret = drv_spi_nandflash_page_write(page_dst, p_data);
    }
    htd_free(p_data);
    return ret;
}

// @brief 判断是否为坏块；返回 1 坏块、0 好块、负值 IO 错误
static int32_t drv_spi_nandflash_block_is_bad(uint32_t block_id, bool *is_bad)
{
    // 标记布局：[坏块标记（字节 0-1）][页已使用标记（字节 2-3）]
    uint8_t markers[4] = { 0xFF, 0xFF, 0xFF, 0xFF };
    spi_nandflash_dev_t *p_dev = &m_spi_nandflash_dev;
    if (m_nandflash_bus == NULL) {
        return NANDFLASH_ERR_INVALID_STATE;
    }
    if (is_bad == NULL || block_id >= p_dev->chip_info.num_blocks) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }

    uint32_t first_block_page = block_id * spi_nandflash_pages_per_block(&p_dev->chip_info);
    int32_t ret = spi_nandflash_page_read_and_wait(p_dev, first_block_page, NULL);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        return ret;
    }

    // 读取 4 个字节，以同时获得坏块标记和页状态
    uint16_t column_addr = spi_nandflash_column_address_get(p_dev, block_id, p_dev->chip_info.page_size);
    ret = spi_nandflash_cmd_read_fast(p_dev, markers, column_addr, sizeof(markers));
    if (ret != NANDFLASH_ERR_SUCCESS) {
        return ret;
    }
    print_debug("is_bad, block_id=%lu, page=%lu, indicator=%02x,%02x", block_id, first_block_page, markers[0], markers[1]);

    bool first_byte_only = (p_dev->chip_info.flags & NAND_FLAG_BBM_FIRST_BYTE_ONLY) != 0;
    *is_bad = (markers[0] != 0xFF || (!first_byte_only && markers[1] != 0xFF));
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 擦除一个块
static int32_t drv_spi_nandflash_block_erase(uint32_t block_id)
{
    spi_nandflash_dev_t *p_dev = &m_spi_nandflash_dev;
    if (m_nandflash_bus == NULL) {
        return NANDFLASH_ERR_INVALID_STATE;
    }
    if (block_id >= p_dev->chip_info.num_blocks) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }

    uint32_t first_block_page = block_id * spi_nandflash_pages_per_block(&p_dev->chip_info);
    print_debug("erase_block, block_id=%lu, page=%lu", block_id, first_block_page);

    int32_t ret = spi_nandflash_cmd_write_enable(p_dev);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        return ret;
    }
    ret = spi_nandflash_cmd_erase(p_dev, first_block_page);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        return ret;
    }

    uint8_t status = 0;
    ret = spi_nandflash_wait_for_ready(p_dev, p_dev->chip_info.erase_block_delay_us, &status);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        return ret;
    }
    if ((status & STAT_ERASE_FAILED) != 0) {
        print_error("erase failed, block_id=%lu, status=0x%02x", block_id, status);
        return NANDFLASH_ERR_NOT_FINISHED;
    }
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 擦除好的块，坏块不用擦除
static int32_t nand_erase_good_block(spi_nandflash_dev_t *p_dev, uint32_t block_id)
{
    int32_t ret;
    bool is_bad = false;
    if (block_id >= p_dev->chip_info.num_blocks) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }
    ret = drv_spi_nandflash_block_is_bad(block_id, &is_bad);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        print_error("query bad block failed, block_id=%lu", block_id);
        return ret;
    }
    if (is_bad) {
        print_debug("skip erase of bad block_id=%lu", block_id);
        return NANDFLASH_ERR_SUCCESS;
    }
    return drv_spi_nandflash_block_erase(block_id);
}

// @brief 擦除整个芯片（跳过已存在的坏块，保留坏块标记）
static int32_t drv_spi_nandflash_erase_chip(void)
{
    int32_t ret = NANDFLASH_ERR_SUCCESS;
    spi_nandflash_dev_t *p_dev = &m_spi_nandflash_dev;
    if (m_nandflash_bus == NULL) {
        return NANDFLASH_ERR_INVALID_STATE;
    }

    for (uint32_t i = 0; i < p_dev->chip_info.num_blocks; i++) {
        int32_t err = nand_erase_good_block(p_dev, i);
        if (err == NANDFLASH_ERR_NOT_FINISHED) {
            /* 单块擦除失败只记录，继续擦后面的块 */
            ret = NANDFLASH_ERR_NOT_FINISHED;
        } else if (err != NANDFLASH_ERR_SUCCESS) {
            print_error("erase chip failed at block %lu, err=%d", i, err);
            return err;
        }
    }
    return ret;
}

// @brief 标记为坏块：直接把第 0 页 OOB 的前两个字节编程为 0x00，不擦除块
static int32_t drv_spi_nandflash_block_bad_mark(uint32_t block_id)
{
    if (m_nandflash_bus == NULL) {
        return NANDFLASH_ERR_INVALID_STATE;
    }
    spi_nandflash_dev_t *p_dev = &m_spi_nandflash_dev;
    if (block_id >= p_dev->chip_info.num_blocks) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }
    
    // 使能写
    int32_t ret = spi_nandflash_cmd_write_enable(p_dev);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        return ret;
    }
    
    // NAND 只能 1->0，坏块标记可以直接编程进 OOB，不需要先擦块
    uint32_t first_block_page = block_id * spi_nandflash_pages_per_block(&p_dev->chip_info);
    uint16_t column_addr = spi_nandflash_column_address_get(p_dev, block_id, p_dev->chip_info.page_size);
    const uint8_t bad_flag[2] = { 0x00, 0x00 };     // 坏块标记0-1，已使用标记2-3
    ret = spi_nandflash_cmd_program_load(p_dev, bad_flag, column_addr, sizeof(bad_flag));
    if (ret != NANDFLASH_ERR_SUCCESS) {
        print_error("mark bad load failed, block_id=%lu", block_id);
        return ret;
    }
    ret = spi_nandflash_program_execute_and_wait(p_dev, first_block_page);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        print_error("mark bad program failed, block_id=%lu", block_id);
        return ret;
    }
    print_debug("mark bad block_id=%lu", block_id);
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 判断是否为空闲页；返回 1 空闲、0 已写、负值 IO 错误
static int32_t drv_spi_nandflash_page_is_free(uint32_t page_id, bool *is_free)
{
    if (m_nandflash_bus == NULL) {
        return NANDFLASH_ERR_INVALID_STATE;
    }
    
    spi_nandflash_dev_t *p_dev = &m_spi_nandflash_dev;
    if (is_free == NULL || page_id >= spi_nandflash_pages_count(&p_dev->chip_info)) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }

    // 读取一页数据
    int32_t ret = spi_nandflash_page_read_and_wait(p_dev, page_id, NULL);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        return ret;
    }
    
    // 从缓冲中读数据
    uint8_t markers[4] = { 0xFF, 0xFF, 0xFF, 0xFF };    // 坏块标记0-1，已使用标记2-3
    uint32_t block_id = page_id >> p_dev->chip_info.log2_ppb;
    uint16_t column_addr = spi_nandflash_column_address_get(p_dev, block_id, p_dev->chip_info.page_size);
    ret = spi_nandflash_cmd_read_fast(p_dev, markers, column_addr, sizeof(markers));
    if (ret != NANDFLASH_ERR_SUCCESS) {
        return ret;
    }
    // 判断是否为空闲页
    print_debug("is free, page=%lu, used_marker=%02x,%02x", page_id, markers[2], markers[3]);
    *is_free = (markers[2] == 0xFF && markers[3] == 0xFF);
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 获取页 ECC 状态：可纠正/无错误返回成功，不可纠正返回 NANDFLASH_ERR_ECC
int32_t drv_spi_nandflash_page_ecc_status_get(uint32_t page_id)
{
    spi_nandflash_dev_t *p_dev = &m_spi_nandflash_dev;
    if (m_nandflash_bus == NULL) {
        return NANDFLASH_ERR_INVALID_STATE;
    }
    if (page_id >= spi_nandflash_pages_count(&p_dev->chip_info)) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }

    uint8_t status = 0;
    int32_t ret = spi_nandflash_page_read_and_wait(p_dev, page_id, &status);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        return ret;
    }

    /* ECC 判定结果记录在 chip_info.ecc_data.ecc_corrected_bits_status，
     * 返回码只用于区分"数据可用/不可用"。 */
    ret = nand_ecc_check_status(p_dev, status);
    if (ret == NANDFLASH_ERR_FAILED) {
        print_error("read ecc error, page=%lu, status=0x%02x", page_id, status);
        return NANDFLASH_ERR_ECC;
    }
    return ret;
}

// @brief 清除块保护（A0h 写 0），失败不致命
static int32_t unprotect_chip(spi_nandflash_dev_t *p_dev)
{
    uint8_t protect = 0;
    int32_t ret = spi_nandflash_register_read(p_dev, REG_PROTECT, &protect);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        return ret;
    }
    if (protect == 0x00) {
        return NANDFLASH_ERR_SUCCESS;
    }
    print_debug("clear block protect, old=0x%02x", protect);
    return spi_nandflash_register_write(p_dev, REG_PROTECT, 0x00);
}

// @brief 打开 QE 位（双线/四线必须）；芯片没有 QE 位时只告警，不阻断初始化
static int32_t quad_enable_set(spi_nandflash_dev_t *p_dev)
{
    const nandspi_chip_info_t *p_info = &p_dev->chip_info;
    if (p_dev->bus_lines == NANDFLASH_BUS_LINES_SINGLE) {
        return NANDFLASH_ERR_SUCCESS;
    }
    if (!p_info->has_quad_enable_bit) {
        print_warning("chip has no QE bit, dual/quad mode may not work.");
        return NANDFLASH_ERR_SUCCESS;
    }
    if (p_info->quad_enable_bit_pos > 7) {
        return NANDFLASH_ERR_INVALID_DATA;
    }

    uint8_t config = 0;
    int32_t ret = spi_nandflash_register_read(p_dev, REG_CONFIG, &config);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        return ret;
    }
    uint8_t mask = (uint8_t)(1u << p_info->quad_enable_bit_pos);
    if ((config & mask) != 0) {
        return NANDFLASH_ERR_SUCCESS;
    }

    ret = spi_nandflash_register_write(p_dev, REG_CONFIG, (uint8_t)(config | mask));
    if (ret != NANDFLASH_ERR_SUCCESS) {
        print_error("set QE bit failed, config=0x%02x", config);
        return ret;
    }
    print_debug("QE bit enabled, config=0x%02x -> 0x%02x", config, config | mask);
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 上电控制（Kconfig 未配置电源脚时该段不参与编译）
static void drv_spi_nandflash_power_on(void)
{
#if defined(HTD_NANDFLASH_POWER_PIN) && (HTD_NANDFLASH_POWER_PIN >= 0)
    #if defined(HTD_NANDFLASH_POWER_PIN_ACTIVE_HIGH)
        const uint8_t active_level = 1;
    #else
        const uint8_t active_level = 0;
    #endif
    
    htd_pin_output_pp_set((pin_num_t)HTD_NANDFLASH_POWER_PIN);
    htd_pin_write((pin_num_t)HTD_NANDFLASH_POWER_PIN, active_level);
    htd_delay_us(1000);     /* 等待芯片内部电源稳定 */
#endif
}

// @brief 初始化
static int32_t drv_spi_nandflash_init(void)
{
    if (m_nandflash_bus != NULL) {
        return NANDFLASH_ERR_INVALID_STATE;
    }
    
    // 上电
    drv_spi_nandflash_power_on();
    // 打开设备：单线用 SPI 引脚，双线/四线用 QSPI 引脚组
    spim_user_config_t param = {
        .pin_cs = (pin_num_t)HTD_NANDFLASH_PIN_SPI_CS, //PIN_NUM_INVALID,
        .pin_sck = (pin_num_t)HTD_NANDFLASH_PIN_SPI_SCK,
        .pin_mosi = (pin_num_t)HTD_NANDFLASH_PIN_SPI_MOSI,
        .pin_miso = (pin_num_t)HTD_NANDFLASH_PIN_SPI_MISO,
        .pin_io2 = PIN_NUM_INVALID,
        .pin_io3 = PIN_NUM_INVALID,
        .cs_active_level = 0,
        .is_1line = 0,
        .is_bit_order_msb = 1,
        .data_width = 8,
        .mode = SPIM_MODE_0,
        .freq_hz = 4*1000*1000,
        .xfer_finish = NULL,
        .max_lines = m_spi_nandflash_dev.bus_lines ? m_spi_nandflash_dev.bus_lines : NANDFLASH_BUS_LINES_SINGLE,
    };
    if (param.max_lines > NANDFLASH_BUS_LINES_SINGLE) {
        param.pin_cs   = (pin_num_t)HTD_NANDFLASH_PIN_QSPI_CS;
        param.pin_sck  = (pin_num_t)HTD_NANDFLASH_PIN_QSPI_SCK;
        param.pin_mosi = (pin_num_t)HTD_NANDFLASH_PIN_QSPI_IO0;
        param.pin_miso = (pin_num_t)HTD_NANDFLASH_PIN_QSPI_IO1;
        param.pin_io2  = (pin_num_t)HTD_NANDFLASH_PIN_QSPI_IO2;
        param.pin_io3  = (pin_num_t)HTD_NANDFLASH_PIN_QSPI_IO3;
    }
    spim_handle_t *p_handle = htd_spim_open(HTD_NANDFLASH_BUS_NAME, &param);
    if (p_handle == NULL) {
        print_error("nandflash open failed. %s", HTD_NANDFLASH_BUS_NAME);
        return NANDFLASH_ERR_FAILED;
    }
    print_debug("nandflash %s open finish.", HTD_NANDFLASH_BUS_NAME);
    // 先挂上总线，后面的探测才能收发
    m_nandflash_bus = p_handle;

    // 探测
    int32_t ret;
    uint8_t manufacturer_id = 0xFF;
    if (spi_nandflash_manufacturer_id_read(&m_spi_nandflash_dev, &manufacturer_id) != 1) {
        print_error("read manufacturer id failed.");
        ret = NANDFLASH_ERR_FAILED;
        goto fail;
    }
    print_debug("manufacturer id=0x%02x", manufacturer_id);

    switch (manufacturer_id) {
        case NANDFLASH_MI_ALLIANCE:         // 联盟存储
            ret = spi_nand_alliance_init(&m_spi_nandflash_dev);
            break;
        case NANDFLASH_MI_WINBOND:          // 华邦
            ret = spi_nand_winbond_init(&m_spi_nandflash_dev);
            break;
        case NANDFLASH_MI_GIGADEVICE:       // 兆易创新
            ret = spi_nand_gigadevice_init(&m_spi_nandflash_dev);
            break;
        case NANDFLASH_MI_MICRON:           // 美光
            ret = spi_nand_micron_init(&m_spi_nandflash_dev);
            break;
        case NANDFLASH_MI_ZETTA:            // 泽塔
            ret = spi_nand_zetta_init(&m_spi_nandflash_dev);
            break;
        case NANDFLASH_MI_ZBIT:             // 兆比特
            ret = spi_nand_zbit_init(&m_spi_nandflash_dev);
            break;
        case NANDFLASH_MI_XTX:              // 芯天下
            ret = spi_nand_xtx_init(&m_spi_nandflash_dev);
            break;
        case NANDFLASH_MI_FM:               // 复旦微
            ret = spi_nand_fm_init(&m_spi_nandflash_dev);
            break;
        case NANDFLASH_MI_MACRONIX:         // 旺宏
            ret = spi_nand_macronix_init(&m_spi_nandflash_dev);
            break;
        default:
            print_error("unsupported manufacturer id: 0x%02x", manufacturer_id);
            ret = NANDFLASH_ERR_NOT_FIND;
            break;
    }
    if (ret != NANDFLASH_ERR_SUCCESS) {
        goto fail;
    }

    m_spi_nandflash_dev.chip_info.manufacturer_id = manufacturer_id;
    spi_nandflash_chip_info_sync(&m_spi_nandflash_dev);

    // 清块保护；部分型号没有 A0h 保护位，失败只告警
    if (unprotect_chip(&m_spi_nandflash_dev) != NANDFLASH_ERR_SUCCESS) {
        print_warning("clear block protect failed, chip may stay read-only.");
    }

    // 双线/四线需要打开 QE 位，失败只告警（后续可能退回单线命令也读不到正确数据）
    if (quad_enable_set(&m_spi_nandflash_dev) != NANDFLASH_ERR_SUCCESS) {
        print_warning("enable QE bit failed, keep single line commands.");
    }

    print_debug("nandflash init ok. mid=0x%02x, did=0x%02x, lines=%u, page=%lu, block=%lu, blocks=%lu",
                manufacturer_id, m_spi_nandflash_dev.chip_info.device_id,
                m_spi_nandflash_dev.bus_lines,
                m_spi_nandflash_dev.chip_info.page_size,
                m_spi_nandflash_dev.chip_info.block_size,
                m_spi_nandflash_dev.chip_info.num_blocks);
    return NANDFLASH_ERR_SUCCESS;

fail:
    htd_spim_close(p_handle);
    m_nandflash_bus = NULL;
    return ret;
}

// @brief 去初始化
static int32_t drv_spi_nandflash_deinit(void)
{
    if (m_nandflash_bus == NULL) {
        return NANDFLASH_ERR_INVALID_STATE;
    }
    htd_spim_close(m_nandflash_bus);
    m_nandflash_bus = NULL;
    print_debug("nandflash deinit.");
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 信息展示
static void drv_spi_nandflash_dump(void)
{
    const nandspi_chip_info_t *p_info = &m_spi_nandflash_dev.chip_info;
    print_debug("\tnand.spi: mid=0x%02x, did=0x%02x", p_info->manufacturer_id, p_info->device_id);
    print_debug("\tpage_size=%lu, oob_size=%lu, block_size=%lu, num_blocks=%lu",
                p_info->page_size, p_info->oob_size, p_info->block_size, p_info->num_blocks);
    print_debug("\tlog2_page_size=%u, log2_ppb=%u, planes=%u, luns=%u",
                p_info->log2_page_size, p_info->log2_ppb, p_info->num_planes, p_info->num_luns_per_target);
    print_debug("\tdelay(us): read=%lu, program=%lu, erase=%lu",
                p_info->read_page_delay_us, p_info->program_page_delay_us, p_info->erase_block_delay_us);
    print_debug("\tcapacity=%lu KB, ecc_status=%d, ecc_refresh_threshold=%u",
                (uint32_t)(((uint64_t)p_info->block_size * p_info->num_blocks) / 1024),
                (int32_t)p_info->ecc_data.ecc_corrected_bits_status,
                p_info->ecc_data.ecc_data_refresh_threshold);
    print_debug("\tbus=%s, data_lines=%u, qio_dummy_cycles=%u",
                (m_nandflash_bus != NULL) ? "opened" : "closed",
                m_spi_nandflash_dev.bus_lines, p_info->qio_dummy_cycles);
}

// @brief 控制函数
static int32_t drv_spi_nandflash_ctrl(nandflash_cmd_t cmd, void *p_param, uint32_t param_len)
{
    // 设置数据线宽，必须在 init 之前
    if (cmd == NANDFLASH_CMD_SET_BUS_MODE) {
        if (!p_param || param_len < sizeof(uint8_t)) {
            return NANDFLASH_ERR_INVALID_PARAM;
        }
        uint8_t lines = *(uint8_t *)p_param;
        if (lines != NANDFLASH_BUS_LINES_SINGLE && lines != NANDFLASH_BUS_LINES_DUAL &&
            lines != NANDFLASH_BUS_LINES_QUAD) {
            return NANDFLASH_ERR_INVALID_PARAM;
        }
        if (m_nandflash_bus != NULL) {
            return NANDFLASH_ERR_INVALID_STATE;     /* 已经 init 过，需先 uninit */
        }
        m_spi_nandflash_dev.bus_lines = lines;
        return NANDFLASH_ERR_SUCCESS;
    }

    // 判断是否为空闲页
    if (cmd == NANDFLASH_CMD_PAGE_IS_FREE) {
        if (!p_param || param_len < sizeof(uint32_t)) {
            return NANDFLASH_ERR_INVALID_PARAM;
        }
        bool is_free = false;
        int32_t ret = drv_spi_nandflash_page_is_free(*(uint32_t *)p_param, &is_free);
        if (ret != NANDFLASH_ERR_SUCCESS) {
            return ret;
        }
        return (int32_t)is_free;
    }
    // 获取页ECC状态
    if (cmd == NANDFLASH_CMD_PAGE_ECC_STATUS) {
        if (!p_param || param_len < sizeof(uint32_t)) {
            return NANDFLASH_ERR_INVALID_PARAM;
        }
        return drv_spi_nandflash_page_ecc_status_get(*(uint32_t *)p_param);
    }

    // 擦除一块
    if (cmd == NANDFLASH_CMD_ERASE_BLOCK) {
        if (!p_param || param_len < sizeof(uint32_t)) {
            return NANDFLASH_ERR_INVALID_PARAM;
        }
        return drv_spi_nandflash_block_erase(*(uint32_t *)p_param);
    }
    // 擦除整个芯片
    if (cmd == NANDFLASH_CMD_ERASE_CHIP) {
        return drv_spi_nandflash_erase_chip();
    }

    // 判断是否为坏块
    if (cmd == NANDFLASH_CMD_BLOCK_IS_BAD) {
        if (!p_param || param_len < sizeof(uint32_t)) {
            return NANDFLASH_ERR_INVALID_PARAM;
        }
        bool is_bad = false;
        int32_t ret = drv_spi_nandflash_block_is_bad(*(uint32_t *)p_param, &is_bad);
        if (ret != NANDFLASH_ERR_SUCCESS) {
            return ret;
        }
        return (int32_t)is_bad;
    }
    // 标记为坏块
    if (cmd == NANDFLASH_CMD_BLOCK_BAD_MARK) {
        if (!p_param || param_len < sizeof(uint32_t)) {
            return NANDFLASH_ERR_INVALID_PARAM;
        }
        return drv_spi_nandflash_block_bad_mark(*(uint32_t *)p_param);
    }
    
    // 初始化
    if (cmd == NANDFLASH_CMD_INIT) {
        return drv_spi_nandflash_init();
    }

    // 去初始化
    if (cmd == NANDFLASH_CMD_UNINIT) {
        return drv_spi_nandflash_deinit();
    }

    // 打印信息
    if (cmd == NANDFLASH_CMD_INFO_SHOW) {
        drv_spi_nandflash_dump();
        return NANDFLASH_ERR_SUCCESS;
    }
    return NANDFLASH_ERR_INVALID_PARAM;
}

// @brief 注册到上层应用中
int32_t drv_spi_nandflash_register(void)
{
    htd_memset(&m_spi_nandflash_dev, 0, sizeof(spi_nandflash_dev_t));

    /* 这里的几何参数只是注册时的占位默认值，真正的芯片参数在 INIT 时由
     * 厂商 init 回填（spi_nandflash_chip_info_sync 再换算成字节数）。 */
    nandspi_chip_info_t *p_info = &m_spi_nandflash_dev.chip_info;
    p_info->manufacturer_id = 0xFF;
    p_info->device_id = 0xFFFF;
    p_info->log2_page_size = 11;                    /* 2KB 页 */
    p_info->log2_ppb = 6;                           /* 每块 64 页 */
    p_info->num_blocks = 2048;
    p_info->read_page_delay_us = 100;
    p_info->erase_block_delay_us = 3000;
    p_info->program_page_delay_us = 500;
    /* 数据线宽：Kconfig 给默认值，运行时可用 NANDFLASH_CMD_SET_BUS_MODE 覆盖 */
    m_spi_nandflash_dev.bus_lines = (uint8_t)HTD_NANDFLASH_BUS_LINES;
    spi_nandflash_chip_info_sync(&m_spi_nandflash_dev);

    m_spi_nandflash_dev.page_write_handle = drv_spi_nandflash_page_write;
    m_spi_nandflash_dev.page_read_handle = drv_spi_nandflash_page_read;
    m_spi_nandflash_dev.page_copy_handle = drv_spi_nandflash_page_copy;
    m_spi_nandflash_dev.ctrl_handle = drv_spi_nandflash_ctrl;
    print_debug("spi-nandflash register.");
    return spi_nandflash_dev_register(&m_spi_nandflash_dev);
}
DEVICE_INIT_FUNC_REGISTER(drv_spi_nandflash_register);
#endif /**/

