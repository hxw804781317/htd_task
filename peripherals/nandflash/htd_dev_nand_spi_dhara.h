// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_DEV_NAND_SPI_DHARA_H_
#define _HTD_DEV_NAND_SPI_DHARA_H_

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/



// 包含dhara接口，内部已经做好磨损均衡，坏块管理
//////////////////////////////////////////////////////////////////////
typedef void nandflash_handle_t;


// @brief 打开 nandflash 
// @param start_block_id 物理id
// @return 成功返回操作句柄，失败返回空
nandflash_handle_t* htd_dev_nandflash_open(uint8_t gc_ratio, uint32_t start_block_id, uint32_t block_count);
// @brief 关闭
int32_t htd_dev_nandflash_close(nandflash_handle_t* p_nandhandle);
// @brief 读数据
// @param page_id 逻辑页id
int32_t htd_dev_nandflash_page_read(nandflash_handle_t* p_nandhandle, uint32_t page_id, uint8_t* p_data, uint32_t page_count);
// @brief 写数据
int32_t htd_dev_nandflash_page_write(nandflash_handle_t* p_nandhandle, uint32_t page_id, const uint8_t* p_data, uint32_t page_count);
// @brief 同步
int32_t htd_dev_nandflash_sync(nandflash_handle_t* p_nandhandle);
// @brief 删除一个逻辑扇区
int32_t htd_dev_nandflash_trim(nandflash_handle_t* p_nandhandle, uint32_t page_id);
// @brief 碎片整理
int32_t htd_dev_nandflash_gc(nandflash_handle_t* p_nandhandle);
// @brief 获取 Dhara 可用的逻辑容量, 单位字节
int32_t htd_dev_nandflash_capacity_get(nandflash_handle_t* p_nandhandle, uint64_t* bytes);
// @brief 获取 Dhara 可用的逻辑页数量
uint32_t htd_dev_nandflash_page_count_get(nandflash_handle_t* p_nandhandle);




// 不包含DHARA的接口操作，nandflash裸操作接口
//////////////////////////////////////////////////////////////////////
// @brief 初始化
int32_t htd_nandflash_init(void);
// @brief 去初始化
int32_t htd_nandflash_uninit(void);
// @brief 标记坏块
int32_t htd_nandflash_phy_block_bad_mark(uint32_t block_id);
// @brief 判断是否为坏块
int32_t htd_nandflash_phy_block_is_bad(uint32_t block_id);
// @brief 擦除块
int32_t htd_nandflash_phy_block_erase(uint32_t block_id);
// @brief 擦除整个芯片
int32_t htd_nandflash_chip_erase(void);
// @brief 判断页是否空闲
bool htd_nandflash_phy_page_is_free(uint32_t page_id);
// @brief 读数据
// @param page_id 物理页id
int32_t htd_nandflash_phy_page_read(uint32_t page_id, uint32_t offset, uint8_t *p_data, uint32_t data_len);
// @brief 写数据
// @param page_id 物理页id
int32_t htd_nandflash_phy_page_write(uint32_t page_id, const uint8_t* p_data);
// @brief 页拷贝
int32_t htd_nandflash_phy_page_copy(uint32_t page_dst, uint32_t page_src);
// @brief 读取 oob

// @brief 获取整个 nandflash 的物理块数量
uint32_t htd_nandflash_phy_block_count_get(void);
// @brief 获取 nandflash 页数据区大小（不含 OOB）
uint32_t htd_nandflash_phy_page_size_get(void);
// @brief 获取每页 OOB 大小
uint32_t htd_nandflash_phy_oob_size_get(void);
// @brief 获取块大小（仅主数据区）
uint32_t htd_nandflash_phy_block_size_get(void);





#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_HTD_DEV_NAND_SPI_DHARA_H_*/

