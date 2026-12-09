// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_DEV_MTD_H_
#define _HTD_DEV_MTD_H_

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "htd_task.h"

#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/



//////////////////////////////////////////////////////////////////////
// 错误码
#define ERR_MTD_SUCCESS                     0
#define ERR_MTD_NOT_FOUND                   (-0x8901)
#define ERR_MTD_FAILED                      (-0x8902)
#define ERR_MTD_INVALID_PARAM               (-0x8903)


// Out-of-band access descriptor, same role as mtd_oob_ops.
typedef struct {
    uint32_t offset;                        // offset inside the device address window
    uint32_t len;                           // payload length in bytes
    uint8_t* p_data;                        // payload buffer
} htd_mtd_oob_t;

// Removable media descriptor, filled by HTD_MTD_CMD_CARD_INFO.
typedef struct {
    uint32_t block_size;
    uint32_t block_count;
    uint32_t card_type;
    uint32_t card_version;
} htd_mtd_card_info_t;

// 控制命令
#define HTD_MTD_CMD_NONE                    0
#define HTD_MTD_CMD_OOB_READ                1   // @htd_mtd_oob_t
#define HTD_MTD_CMD_OOB_WRITE               2   // @htd_mtd_oob_t
#define HTD_MTD_CMD_BLOCK_IS_BAD            3   // @uint32_t block index, returns bool
#define HTD_MTD_CMD_BLOCK_MARK_BAD          4   // @uint32_t block index
#define HTD_MTD_CMD_CHIP_ERASE              5
#define HTD_MTD_CMD_POWER_DOWN              6
#define HTD_MTD_CMD_WAKE_UP                 7
#define HTD_MTD_CMD_SYNC                    8
#define HTD_MTD_CMD_SHOW_INFO               9
#define HTD_MTD_CMD_CARD_INFO               10   // @htd_mtd_card_info_t
#define HTD_MTD_CMD_BASE_ADDR               11
#define HTD_MTD_CMD_CAPACITY                12
#define HTD_MTD_CMD_ERASE_UNIT              13
#define HTD_MTD_CMD_PAGE_SIZE               14
typedef uint32_t htd_mtd_cmd_t;







//////////////////////////////////////////////////////////////////////
// MTD 对象
typedef struct htd_mtd_handle_s htd_mtd_handle_t;
struct htd_mtd_handle_s {
    uint32_t magic;
    const char* p_name;
    int32_t (*write_handle)(uint32_t addr, const uint8_t* p_buff, uint32_t buff_len);
    int32_t (*read_handle)(uint32_t addr, uint8_t* p_buff, uint32_t buff_len); 
    int32_t (*erase_handle)(uint32_t addr, uint32_t size);
    int32_t (*control_handle)(htd_mtd_cmd_t cmd, void* p_arg, uint32_t arg_len);
};
#define HTD_MTD_HANDLE_MAGIC               0x99ad66ac
#define HTD_MTD_HANDLE_SECTION_NAME        htd_mtd
#define HTD_MTD_HANDLE_REGISTER(name, _read_handle, _write_handle, _erase_handle, _ctrl_handle)   \
    HTD_SECTION_ITEM_REGISTER(HTD_MTD_HANDLE_SECTION_NAME, static const htd_mtd_handle_t CONCAT_2(m_mtd_, name)) = {\
        .magic = HTD_MTD_HANDLE_MAGIC,      \
        .p_name = STR(name),                \
        .write_handle = _write_handle,      \
        .read_handle = _read_handle,        \
        .erase_handle = _erase_handle,      \
        .control_handle = _ctrl_handle,     \
    };


// @brief 查找存储设备
const htd_mtd_handle_t* htd_dev_mtd_find(uint32_t addr, uint32_t len);
// @brief 读取存储设备数据
int32_t htd_dev_mtd_read(const htd_mtd_handle_t* p_mtd, uint32_t addr, uint32_t len, void* p_buff);
// @brief 往存储设备写入数据
int32_t htd_dev_mtd_write(const htd_mtd_handle_t* p_mtd, uint32_t addr, uint32_t len, const void* p_buff);
// @brief 擦除存储设备
int32_t htd_dev_mtd_erase(const htd_mtd_handle_t* p_mtd, uint32_t addr, uint32_t len);
// @brief 同步存储设备
int32_t htd_dev_mtd_sync(const htd_mtd_handle_t* p_mtd);
// @brief 往存储设备发送控制指令
int32_t htd_dev_mtd_control(const htd_mtd_handle_t* p_mtd, htd_mtd_cmd_t cmd, void* p_arg, uint32_t arg_len);


// @brief 根据地址获取擦除单位
uint32_t htd_dev_mtd_erase_unit_get(const htd_mtd_handle_t* p_mtd, uint32_t addr);
// @brief 根据地址获取页大小
uint32_t htd_dev_mtd_page_size_get(const htd_mtd_handle_t* p_mtd, uint32_t addr);
// @brief 获取设备容量
uint32_t htd_dev_mtd_capacity_get(const htd_mtd_handle_t* p_mtd);
// @brief 获取起始地址
uint32_t htd_dev_mtd_base_addr_get(const htd_mtd_handle_t* p_mtd);
// @brief 判断地址是否符合
bool htd_dev_mtd_addr_is(const htd_mtd_handle_t* p_mtd, uint32_t start_addr, uint32_t end_addr);




// @brief 通过地址读取存储设备数据
int32_t htd_mtd_map_read(uint32_t addr, void* p_buff, uint32_t len);
// @brief 通过地址读取存储设备数据
int32_t htd_mtd_map_write(uint32_t addr, const void* p_buff, uint32_t len);
// @brief 通过地址读取存储设备数据
int32_t htd_mtd_map_erase(uint32_t addr, uint32_t len);






#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_HTD_DEV_MTD_H_*/
