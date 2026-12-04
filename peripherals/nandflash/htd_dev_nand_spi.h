// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_DEV_NAND_SPI_H_
#define _HTD_DEV_NAND_SPI_H_

#include <stdint.h>
#include <stdbool.h>
#include "htd_task.h"

#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/



//////////////////////////////////////////////////////////////////////
// 映射地址
#ifndef NANDFLASH_MAP_START_ADDR
    #ifdef HTD_NANDFLASH_START_ADDR
        #define NANDFLASH_MAP_START_ADDR     HTD_NANDFLASH_START_ADDR
    #else
        #define NANDFLASH_MAP_START_ADDR     0x64000000
    #endif
#endif

// 错误码
#define NANDFLASH_ERR_SUCCESS               0
#define NANDFLASH_ERR_BAD_BLOCK             -0x8101
#define NANDFLASH_ERR_ECC                   -0x8102
#define NANDFLASH_ERR_INVALID_PARAM         -0x8103
#define NANDFLASH_ERR_INVALID_DATA          -0x8104
#define NANDFLASH_ERR_FAILED                -0x8105
#define NANDFLASH_ERR_NOT_FIND              -0x8106
#define NANDFLASH_ERR_INVALID_STATE         -0x8107
#define NANDFLASH_ERR_TIMEOUT               -0x8108
#define NANDFLASH_ERR_NOT_FINISHED          -0x8109

// 命令
#define NANDFLASH_CMD_NONE                  0           
#define NANDFLASH_CMD_ERASE_BLOCK           1           // 擦除一块
#define NANDFLASH_CMD_ERASE_CHIP            2           // 擦除整个芯片
#define NANDFLASH_CMD_BLOCK_IS_BAD          3           // 判断是否坏块
#define NANDFLASH_CMD_BLOCK_BAD_MARK        4           // 坏块标记
#define NANDFLASH_CMD_PAGE_IS_FREE          5           // 是否为空闲页
#define NANDFLASH_CMD_PAGE_ECC_STATUS       6           // 页ECC状态
#define NANDFLASH_CMD_INIT                  7           // 初始化
#define NANDFLASH_CMD_UNINIT                8           // 去初始化
#define NANDFLASH_CMD_INFO_SHOW             9
#define NANDFLASH_CMD_SET_BUS_MODE          10          // 设置数据线宽(1/2/4)，只能在 init 之前调用
typedef uint32_t nandflash_cmd_t;

// 数据线宽
#define NANDFLASH_BUS_LINES_SINGLE          1           // 1-1-1：0x0B 读、0x84 写
#define NANDFLASH_BUS_LINES_DUAL            2           // 1-2-2：0xBB 读、写仍走 0x84
#define NANDFLASH_BUS_LINES_QUAD            4           // 1-4-4：0xEB 读、0x32 写




//////////////////////////////////////////////////////////////////////
/**
 * @brief NAND Flash ECC 状态枚举
 *
 * 这些值是独立的 ID，不是硬件 ECC 状态寄存器的原始位模式。所有原始状态到
 * 枚举状态的映射都通过每个芯片的显式查找表完成，因此只能按名称比较。
 * 已有的命名值（NAND_ECC_OK 到 NAND_ECC_7_8_BITS_CORRECTED）为兼容性保留
 * 原始编号。NAND_ECC_MAX 仅作为上界哨兵值，新增状态时可能增大；不要把它的
 * 数值当作稳定的 ABI。按约定，NAND_ECC_INVALID 和 NAND_ECC_UNKNOWN 保持在
 * 枚举末尾，因此在它们之前追加新的真实状态也会改变它们的数值。
 */
typedef enum {
    NAND_ECC_OK = 0,                       /*!< 未检测到 ECC 错误 */
    NAND_ECC_1_TO_3_BITS_CORRECTED = 1,    /*!< 已纠正 1-3 位 */
    NAND_ECC_BITS_CORRECTED = NAND_ECC_1_TO_3_BITS_CORRECTED,
    NAND_ECC_NOT_CORRECTED = 2,            /*!< ECC 错误无法纠正 */
    NAND_ECC_4_TO_6_BITS_CORRECTED = 3,    /*!< 已纠正 4-6 位 */
    NAND_ECC_MAX_BITS_CORRECTED = NAND_ECC_4_TO_6_BITS_CORRECTED,
    NAND_ECC_7_8_BITS_CORRECTED = 5,       /*!< 已纠正 7-8 位 */
    NAND_ECC_1_TO_4_BITS_CORRECTED,        /*!< 已纠正 1-4 位 */
    NAND_ECC_1_TO_7_BITS_CORRECTED,        /*!< 已纠正 1-7 位 */
    NAND_ECC_5_TO_8_BITS_CORRECTED,        /*!< 已纠正 5-8 位 */
    NAND_ECC_1_BIT_CORRECTED,              /*!< 恰好纠正 1 位 */
    NAND_ECC_2_BITS_CORRECTED,             /*!< 恰好纠正 2 位 */
    NAND_ECC_3_BITS_CORRECTED,             /*!< 恰好纠正 3 位 */
    NAND_ECC_4_BITS_CORRECTED,             /*!< 恰好纠正 4 位 */
    NAND_ECC_5_BITS_CORRECTED,             /*!< 恰好纠正 5 位 */
    NAND_ECC_6_BITS_CORRECTED,             /*!< 恰好纠正 6 位 */
    NAND_ECC_7_BITS_CORRECTED,             /*!< 恰好纠正 7 位 */
    NAND_ECC_8_BITS_CORRECTED,             /*!< 恰好纠正 8 位 */
    NAND_ECC_INVALID,                      /*!< 状态无法确定：芯片报告了保留模式，或解码失败。按未纠正处理。 */
    NAND_ECC_UNKNOWN,                      /*!< 当前解码器未解码 STATUS ECC. SPI 成功并不代表 ECC 无错误 */
    NAND_ECC_MAX                           /*!< 最后一个顺序状态之后的值；不是状态 */
} nand_ecc_status_t;

/** @brief NAND Flash ECC 配置与状态 */
typedef struct {
    uint8_t ecc_status_reg_len_in_bits;     /*!< 已弃用：仅作信息用途，驱动不使用。 ECC 状态由每个芯片的解码器解码。 */
    uint8_t ecc_data_refresh_threshold;     /*!< 触发数据刷新的 ECC 错误阈值 */
    nand_ecc_status_t ecc_corrected_bits_status; /*!< 当前 ECC 纠正状态 */
} nand_ecc_data_t;

/** @brief NAND Flash 芯片几何参数与特性 */
typedef struct {
    uint8_t manufacturer_id;                /*!< 厂商 ID */
    uint16_t device_id;                     /*!< 设备 ID */
    uint8_t log2_page_size;                 /*!< 页大小的以 2 为底对数（例如 2048 字节为 11） */
    uint8_t log2_ppb;                       /*!< 每块页数的以 2 为底对数（例如 64 页为 6） */
    uint32_t block_size;                    /*!< 块大小（字节，仅主数据区） */
    uint32_t page_size;                     /*!< 页大小（字节，仅主数据区） */
    uint32_t oob_size;                      /*!< 每页 OOB/Spare 大小（字节） */
    uint32_t num_blocks;                    /*!< 总块数 */
    
    uint32_t read_page_delay_us;            /*!< 读页延迟（微秒） */
    uint32_t erase_block_delay_us;          /*!< 擦块延迟（微秒） */
    uint32_t program_page_delay_us;         /*!< 编程页延迟（微秒） */
    
    uint32_t flags;                         /*!< 芯片特定标志 */
    nand_ecc_data_t ecc_data;               /*!< ECC 配置与状态 */
    uint8_t has_quad_enable_bit;            /*!< 芯片支持 QIO/QOUT 模式时为 1 */
    uint8_t quad_enable_bit_pos;            /*!< 四线使能位的位置 */
    uint8_t num_planes;                     /*!< Flash 中的平面数量 */
    uint8_t num_luns_per_target;            /*!< 每个 target 的 LUN 数量，块在各 LUN 间均匀分配；默认 1 */
    uint8_t qio_dummy_cycles;               /*!< 四线快读（EBh）的 dummy 周期数；单线模式下不使用 */
} nandspi_chip_info_t;

/* ECC 状态解码器由 nand_spi_ecc_decode.h 定义；这里只保存指针，避免头文件循环包含。 */
struct nand_ecc_decoder_s;

typedef struct {
    // 芯片信息
    nandspi_chip_info_t chip_info;

    // 总线数据线宽：1=单线、2=双线、4=四线；默认取自 HTD_NANDFLASH_BUS_LINES
    uint8_t bus_lines;

    uint8_t *dhara_page_buffer;
    uint8_t *read_page_buffer;
    void* p_user_data;
    
    // 写一页数据
    int32_t (*page_write_handle)(uint32_t page_id, const uint8_t* p_data);
    // 读一页数据
    int32_t (*page_read_handle)(uint32_t page_id, uint32_t offset, uint8_t *p_data, uint32_t data_len);
    // 拷贝一页
    int32_t (*page_copy_handle)(uint32_t page_dst, uint32_t page_src);
    // 控制句柄
    int32_t (*ctrl_handle)(nandflash_cmd_t cmd, void* p_param, uint32_t param_len);
    // ECC 状态解码器（可选，真实 SPI NAND 芯片驱动使用）
    const struct nand_ecc_decoder_s *ecc_decoder;
} spi_nandflash_dev_t;


// @brief 注册(只能调用一次)
int32_t spi_nandflash_dev_register(const spi_nandflash_dev_t* p_nandflash);
// @brief 初始化
int32_t spi_nandflash_dev_init(void);
// @brief 设置总线数据线宽(1/2/4)，必须在 init 之前调用；切到双线/四线后需重新 init
int32_t spi_nandflash_dev_bus_mode_set(uint8_t lines);
// @brief 获取当前数据线宽
uint8_t spi_nandflash_dev_bus_mode_get(void);
// @brief 去初始化
int32_t spi_nandflash_dev_uninit(void);
// @brief 获取芯片信息
const nandspi_chip_info_t* spi_nandflash_dev_chip_info_get(void);
// @brief 获取容量
uint32_t spi_nandflash_dev_capacity_get(void);
// @brief 按页读数据(page_id 为页序号)
int32_t spi_nandflash_dev_page_read(uint32_t page_id, uint32_t offset, uint8_t *p_data, uint32_t data_len);
// @brief 按页写数据
int32_t spi_nandflash_dev_page_write(uint32_t page_id, const uint8_t* p_data);
// @brief 页拷贝
int32_t spi_nandflash_dev_page_copy(uint32_t page_dst, uint32_t page_src);
// @brief 判断块是否空闲
bool spi_nandflash_dev_page_is_free(uint32_t page_id);
// @brief 擦除一块数据
int32_t spi_nandflash_dev_block_erase(uint32_t block_id);
// @brief 擦除整个芯片
int32_t spi_nandflash_dev_chip_erase(void);
// @brief 判断是否为坏块
bool spi_nandflash_dev_block_is_bad(uint32_t block_id);
// @brief 标记为坏块
int32_t spi_nandflash_dev_block_bad_mark(uint32_t block_id);
// @brief 加锁
void spi_nandflash_dev_lock(void);
// @brief 解锁
void spi_nandflash_dev_unlock(void);
// @brief 展示已经挂载的nandflash信息
void spi_nandflash_dev_info_show(void);


#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_HTD_DEV_NAND_SPI_H_*/

