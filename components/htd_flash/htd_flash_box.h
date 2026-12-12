// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_FLASH_BOX_H_
#define _HTD_FLASH_BOX_H_

#include "htd_flash_common.h"

#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/

//////////////////////////////////////////////////////////////////////
#define FLASHBOX_DATA_MAX_LEN        60

// 每个块的信息
typedef struct {
    uint32_t serials;           // 该块序列号
    uint16_t addr;              // 地址
    uint16_t tag;               // 标签
    uint16_t eidx;
} flashbox_block_t;

typedef struct {
    void* lock;
    flash_handle_t flash;
    uint32_t block_len;
    uint32_t last_serials;      // 最大值0xfffffff8
    flashbox_block_t* p_block;
    
    uint32_t data_count;        // 总共多少条数据
    uint8_t block_count;
    uint8_t fixed_size_flag:1;  // 片区大小是否固定标志
    uint8_t data_len:7;         // 每条数据的用户数据长度
    uint8_t slot_len;           // 每条记录占用的槽长 = data_len + 4(提交字)
    uint16_t user_data_len;     // 用户数据长度
} htd_flashbox_t;


//////////////////////////////////////////////////////////////////////
// @brief 时间戳转标签
__STATIC_INLINE uint32_t timestamps2tag(uint32_t timestamps)
{
    return timestamps / (24 * 3600);
}
// @brief 时间戳转序号
__STATIC_INLINE uint32_t timestamps2index(uint32_t timestamps)
{
    // 这里是一分钟一条
    return (timestamps % (24 * 3600)) / 60;
}
// @brief 时间戳递增
__STATIC_INLINE uint32_t timestamps_increase(uint32_t timestamps) 
{
    return (timestamps + 60);
}
// @brief 时间戳递减
__STATIC_INLINE uint32_t timestamps_decrease(uint32_t timestamps) 
{
    return (timestamps - 60);
}



//////////////////////////////////////////////////////////////////////
typedef struct {
    uint32_t start_addr;                // 分配的flash起始地址
    uint32_t flash_size;                // 分配的flash大小
    
    uint32_t block_len;                 // 每块多少字节，当fixed_size_flag为true时，该参数才有用
    uint32_t data_len;                  // 每条数据多少字节，一块可以存储多条数据
    uint16_t user_data_len;             // 用于预存数据长度，每块头部有一块可以用于存储用于预存的数据，可以为0
    uint8_t fixed_size_flag;            // 每块的大小是否是固定的？
    uint8_t block_count;                // 总共多少块
} flashbox_config_t;


// @brief 创建
// @note tag 可用范围 0x0000..0xffef, 0xfff0..0xffff 为保留段(空槽/撕裂头), 传进去会 ASSERT
htd_flashbox_t* htd_flashbox_create(const flashbox_config_t* p_config);
// @brief 销毁
int32_t htd_flashbox_destroy(htd_flashbox_t* p_ftlb);
// @brief 指定序号添加数据
int32_t htd_flashbox_add(htd_flashbox_t* p_ftlb, uint16_t tag, uint16_t index, const void* p_data);
// @brief 按序添加数据
int32_t htd_flashbox_append(htd_flashbox_t* p_ftlb, uint16_t tag, const void* p_data);
// @brief 新增一个块
int32_t htd_flashbox_block_add(htd_flashbox_t* p_ftlb, uint16_t tag);
// @brief 添加多个日志
bool htd_flashbox_append_lots(htd_flashbox_t* p_ftlb, uint16_t tag, const void* p_data, uint16_t unit_len, uint8_t count);
// @brief 将一个块截短
int32_t htd_flashbox_block_trunc(htd_flashbox_t* p_ftlb, uint16_t tag, uint32_t index);


// @brief 指定序号读取数据
int32_t htd_flashbox_get(htd_flashbox_t* p_ftlb, uint16_t tag, uint16_t index, void* p_data);
// @brief 获取片区最大序列号
uint16_t htd_flashbox_max_serials_get(htd_flashbox_t* p_ftlb, uint16_t tag);
// @brief 轮训获取标签
uint16_t htd_flashbox_tag_get(const htd_flashbox_t* p_ftlb, uint16_t tag, bool is_forward);
// @brief 获取最后的标签
uint16_t htd_flashbox_last_tag_get(const htd_flashbox_t* p_ftlb);
// @brief 获取最后一个数值
int32_t htd_flashbox_last_get(htd_flashbox_t* p_ftlb, uint16_t tag, void* p_data);


// @brief 是否存在某个片区
bool htd_flashbox_block_check(htd_flashbox_t* p_ftlb, uint16_t tag);
// @brief 获取某个片区已经写入的记录条数(序号从 0 开始, 结束序号即条数)
bool htd_flashbox_block_serials_get(htd_flashbox_t* p_ftlb, uint16_t tag, uint16_t* p_eidx);
// @brief 擦除整块数据
int32_t htd_flashbox_clear(htd_flashbox_t* p_ftlb);
// @brief 擦除一片数据
void htd_flashbox_block_clear(htd_flashbox_t* p_ftlb, uint16_t tag);


// @brief 是否存在某个片区的某类数据
bool flash_box_block_data_check(htd_flashbox_t* p_ftlb, uint16_t tag, uint32_t data_bit_flag);
// @brief 擦除某一块的某类数据
void flash_box_block_data_clear(htd_flashbox_t* p_ftlb, uint16_t tag, uint32_t data_bit_flag);


// @brief 获取用户数据
int32_t htd_flashbox_user_data_read(htd_flashbox_t* p_ftlb, uint16_t tag, uint32_t offset, void* p_data, uint16_t data_size);
// @brief 写入用户数据
int32_t htd_flashbox_user_data_write(htd_flashbox_t* p_ftlb, uint16_t tag, uint32_t offset, const void* p_data, uint16_t data_len);


// @brief 连续读取多个数据
// @param pos 偏移几个字节, len 获取几个字节
int32_t htd_flashbox_get_lots_continuity(htd_flashbox_t* p_ftlb, uint16_t tag, uint32_t index, uint8_t* p_data, uint8_t pos, uint8_t len, uint32_t* p_count, bool* p_is_end);
// @brief 读取多个数据(可以间隔的读)
// @param ftlb_info 高 8 位是间隔, 中间 8 位是偏移, 低 8 位是长度
int32_t htd_flashbox_get_lots(htd_flashbox_t* p_ftlb, uint16_t tag, uint16_t index, uint8_t* p_data, uint32_t ftlb_info, uint32_t* p_count, bool* p_is_end);
// @brief 增加一整片的数据(逐条写入)
int32_t htd_flashbox_add_block_data(htd_flashbox_t* p_ftlb, uint16_t tag, const void* p_data, int32_t data_len, uint8_t pos, uint8_t len);
// @brief 快速增加一整片的数据(p_data 已经整理好, 一条记录紧挨一条)
int32_t htd_flashbox_fast_add_block_data(htd_flashbox_t* p_ftlb, uint16_t tag, const void* p_data, int32_t data_len);
// @brief 计算一个块有多大
// @node data_size 需按 (data_len + 4) 计算, 每条记录多 4 字节提交字
uint32_t htd_flashbox_block_size_get(uint32_t data_size, uint32_t user_size, uint32_t erase_unit);
// @brief 打印所有片区信息
void htd_flashbox_block_info_print(htd_flashbox_t* p_ftlb);



#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_HTD_FLASH_BOX_H_*/

