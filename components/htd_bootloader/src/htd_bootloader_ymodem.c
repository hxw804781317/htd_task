// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL       4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "ymodem"
#include <stddef.h>
#include <stdbool.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include "htd_bootloader_ymodem.h"
#include "htd_device.h"

#if defined(HTD_BOOTLOADER_SUPPORT_SERIAL_YMODEM)
/* SOH/STX + seq + payload + crc */
#define YMODEM_SOH_PKG_LEN      (128+(1+2+2))
#define YMODEM_STX_PKG_LEN      (1024+(1+2+2))


// @brief 读取命令
static ymodem_cmd_t ymodem_cmd_read(ymodem_ctx_t *p_ctx, uint32_t timeout_ms)
{
    uint8_t cmd = YMODEM_CMD_NONE;
    if (p_ctx->serial_read_handle(&cmd, sizeof(uint8_t), timeout_ms) == 1) {
        return cmd;
    }
    return YMODEM_CMD_NONE;
}

// @brief 读取数据
static uint32_t ymodem_data_read(ymodem_ctx_t *p_ctx, uint8_t* p_data, uint32_t data_len)
{
    int32_t ret;
    uint32_t total_len = 0;
    while (1) {
        ret = p_ctx->serial_read_handle(p_data+total_len, data_len-total_len, 1000);
        if (ret <= 0) {
            break;
        }
        total_len += ret;
        if (total_len >= data_len) {
            return total_len;
        }
    } 
    return total_len;
}

// @brief 发送一个字节
static uint32_t ymodem_write_byte(ymodem_ctx_t *p_ctx, uint8_t cmd)
{
    return p_ctx->serial_write_handle(&cmd, sizeof(uint8_t));
}

// @brief 清空接收缓冲区
static void ymodem_rx_flush(ymodem_ctx_t *p_ctx)
{
    uint8_t data[16];
    uint32_t data_len;
    while (1) {
        data_len = p_ctx->serial_read_handle(data, sizeof(data), 0);
        if (data_len == 0) {
            break;
        }
    }
}

// @brief 发送握手包
static int32_t ymodem_handshake(ymodem_ctx_t* p_ctx, uint32_t timeout_ms)
{
    // 发送握手
    uint32_t data_sz;
    ymodem_write_byte(p_ctx, YMODEM_CMD_C);
    ymodem_cmd_t cmd = ymodem_cmd_read(p_ctx, timeout_ms);
    if (cmd == YMODEM_CMD_SOH) {
        data_sz = YMODEM_SOH_PKG_LEN - 1;
    } else if (cmd == YMODEM_CMD_STX) {
        data_sz = YMODEM_STX_PKG_LEN - 1;
    } else {
        return ERR_YMODEM_TIMEOUT;
    }

    // 读取数据
    uint32_t recv_len = ymodem_data_read(p_ctx, p_ctx->recv_data, data_sz);
    if (recv_len != data_sz) {
        print_error("data size error.");
        return ERR_YMODEM_DATA_SIZE;
    }
    // 首包：数据检查, 包头和包头反码
    if (p_ctx->recv_data[0] != 0 || p_ctx->recv_data[1] != 0xFF) {
        print_error("seq error. %02x,%02x", p_ctx->recv_data[0], p_ctx->recv_data[1]);
        return ERR_YMODEM_SEQ;
    }
    uint16_t recv_crc = (uint16_t)(p_ctx->recv_data[data_sz-2] << 8) | p_ctx->recv_data[data_sz-1];
    if (recv_crc != htd_ymodem_crc16(&p_ctx->recv_data[2], data_sz-4)) {
        print_error("handshake crc error. 0x%04x, data_sz=%d", recv_crc, data_sz);
        return ERR_YMODEM_CRC;
    }

    // 通知应用
    if (p_ctx->evt_notify_handle) {
        print_debug("seq: 0x%02x", p_ctx->recv_data[0]);
        if (p_ctx->evt_notify_handle(YMODEM_EVT_START, &p_ctx->recv_data[2], data_sz-4) != 0) {
            return ERR_YMODEM_CANCEL;
        }
    }
    ymodem_write_byte(p_ctx, YMODEM_CMD_ACK);
    
    // 发送请求文件指令, 首包之后的第一个数据包序号为 1
    p_ctx->state = YMODEM_STATE_LINK;
    p_ctx->expect_seq = 1;
    p_ctx->retry_cnt = 0;
    p_ctx->timeout_cnt = 0;
    ymodem_write_byte(p_ctx, YMODEM_CMD_C);
    return ERR_YMODEM_OK;
}

// @brief 请求数据内容
static int32_t ymodem_request_data(ymodem_ctx_t *p_ctx, uint32_t data_sz, ymodem_cmd_t *cmd)
{
    // seq(2Byte) + data + crc(2Byte)
    const uint32_t recv_size = 2 + data_sz + 2;
    uint32_t recv_len = ymodem_data_read(p_ctx, p_ctx->recv_data, recv_size);
    if (recv_len != recv_size) {
        print_error("data size error.");
        return ERR_YMODEM_DATA_SIZE;
    }

    // 包头和包头反码
    if ((uint8_t)(p_ctx->recv_data[0] + p_ctx->recv_data[1]) != 0xFF) {
        print_error("seq error. %02x,%02x", p_ctx->recv_data[0], p_ctx->recv_data[1]);
        return ERR_YMODEM_SEQ;
    }
	
    uint8_t seq = p_ctx->recv_data[0];
    if (p_ctx->state == YMODEM_STATE_LINK) {
        if (seq == 0x00) {
            // 首包的重复包, 直接应答不再投递
            return ERR_YMODEM_DUPLICATE;
        }
        p_ctx->state = YMODEM_STATE_TRANSLATE;
    }

    // 序号必须是期望值: 收到上一包说明上位机没收到 ACK, 丢弃并重新应答即可,
    // 收到别的序号说明丢包, 交给上层回 NAK 请求重传
    if (seq != p_ctx->expect_seq) {
        if (seq == (uint8_t)(p_ctx->expect_seq - 1)) {
            print_warning("dup pkg. %02x exp %02x", seq, p_ctx->expect_seq);
            return ERR_YMODEM_DUPLICATE;
        } else {
            print_error("seq err. %02x exp %02x", seq, p_ctx->expect_seq);
            return ERR_YMODEM_SEQ;
        }
    }

    uint16_t recv_crc = (uint16_t)(p_ctx->recv_data[recv_size-2] << 8) | p_ctx->recv_data[recv_size-1];
    if (recv_crc != htd_ymodem_crc16(&p_ctx->recv_data[2], data_sz)) {
        print_error("crc err. 0x%02x", seq);
        return ERR_YMODEM_CRC;
    }
    // 通告接收到数据
    if (p_ctx->evt_notify_handle) {
        print_debug("seq: 0x%02x", seq);
        if (0 == p_ctx->evt_notify_handle(YMODEM_EVT_RECV_DATA, &p_ctx->recv_data[2], data_sz)) {
            *cmd = YMODEM_CMD_ACK;
        } else {
            *cmd = YMODEM_CMD_CAN;
        }
    } else {
        *cmd = YMODEM_CMD_ACK;
    }
    // 只有真正投递出去的包才推进接收窗口
    p_ctx->expect_seq = seq + 1;
    p_ctx->retry_cnt = 0;
    p_ctx->timeout_cnt = 0;
    return ERR_YMODEM_OK;
}

// @brief 传输数据
static int32_t ymodem_cmd_translate(ymodem_ctx_t *p_ctx, uint32_t timeout_ms)
{
    uint32_t data_sz;
    ymodem_cmd_t cmd = ymodem_cmd_read(p_ctx, timeout_ms);
    if (cmd == YMODEM_CMD_EOT) {            // 传输结束
        p_ctx->state = YMODEM_STATE_FINISHING;
        return ERR_YMODEM_OK;
    } else if (cmd == YMODEM_CMD_SOH) {     // 
        data_sz = 128;
    } else if (cmd == YMODEM_CMD_STX) {     // 
        data_sz = 1024;
    } else if (cmd == YMODEM_CMD_NONE) {    // 还没有收到包起始符, 交给上层决定超时
        return ERR_YMODEM_TIMEOUT;
    } else {
        print_error("cmd err. 0x%02x", cmd);
        return ERR_YMODEM_CMD;           // 
    }
    
    int32_t err = ymodem_request_data(p_ctx, data_sz, &cmd);
    if (err != ERR_YMODEM_OK) {
        if (err == ERR_YMODEM_DUPLICATE) {
            // 重传包已在 request_data 里丢弃, 这里补一个 ACK 让上位机继续发下一包, 序号窗口不推进
            ymodem_write_byte(p_ctx, YMODEM_CMD_ACK);
            return ERR_YMODEM_OK;
        }	    
        return err;
    }
    if (cmd == YMODEM_CMD_CAN) {
        data_sz = 5;
        while (data_sz--) {
            ymodem_write_byte(p_ctx, YMODEM_CMD_CAN);
        }
        print_warning("cancel.");
        p_ctx->state = YMODEM_STATE_NONE;
        return ERR_YMODEM_CANCEL;
    }
    
    ymodem_write_byte(p_ctx, YMODEM_CMD_ACK);
    return err;
}

// @brief 处理结束指令
static int32_t ymodem_cmd_finishing(ymodem_ctx_t *p_ctx, uint32_t timeout_ms)
{
    // 发送 NAK 指令，通告上位机结束
    ymodem_write_byte(p_ctx, YMODEM_CMD_NAK);
    ymodem_cmd_t cmd = ymodem_cmd_read(p_ctx, timeout_ms);
    if (cmd != YMODEM_CMD_EOT) {
        print_error("cmd error. cmd=0x%02x", cmd);
        return ERR_YMODEM_CMD;
    }
    ymodem_write_byte(p_ctx, YMODEM_CMD_ACK);

    // 查询是否还有文件继续传送
    uint32_t data_sz;
    ymodem_write_byte(p_ctx, YMODEM_CMD_C);
    cmd = ymodem_cmd_read(p_ctx, timeout_ms);
    if (cmd != YMODEM_CMD_SOH) {
        print_error("cmd error. cmd=0x%02x", cmd);
        return ERR_YMODEM_CMD;
    }
    
    data_sz = YMODEM_SOH_PKG_LEN - 1;
    uint32_t recv_len = ymodem_data_read(p_ctx, p_ctx->recv_data, data_sz);
    if (recv_len != data_sz) {
        print_error("data size error. %d->%d", data_sz, recv_len);
        return ERR_YMODEM_DATA_SIZE;
    }
    // 检查数据
    if (p_ctx->recv_data[0] != 0 || p_ctx->recv_data[1] != 0xFF) {
        print_error("seq error. 0x%02x, 0x%02x", p_ctx->recv_data[0], p_ctx->recv_data[1]);
        return ERR_YMODEM_SEQ;
    }
    uint16_t recv_crc = (uint16_t)(p_ctx->recv_data[data_sz-2] << 8) | p_ctx->recv_data[data_sz-1];
    if (recv_crc != htd_ymodem_crc16(&p_ctx->recv_data[2], data_sz-4)) {
        print_error("crc error.");
        return ERR_YMODEM_CRC;
    }
    // 传送下一个文件, 此时为起始帧
    if (p_ctx->recv_data[2] != 0) {
        if (p_ctx->evt_notify_handle) {
            print_debug("seq: 0x%02x", p_ctx->recv_data[0]);
            if (p_ctx->evt_notify_handle(YMODEM_EVT_START, &p_ctx->recv_data[2], data_sz-4) != 0) {
                return ERR_YMODEM_CANCEL;
            }
        } 
        p_ctx->state = YMODEM_STATE_TRANSLATE;
        p_ctx->expect_seq = 1;
        p_ctx->retry_cnt = 0;
        p_ctx->timeout_cnt = 0;
        return ERR_YMODEM_OK;
    }
    
    p_ctx->state = YMODEM_STATE_NONE; 
    // 发送 ACK，回话结束
    ymodem_write_byte(p_ctx, YMODEM_CMD_ACK);
    return ERR_YMODEM_OK;
}

// @brief 创建一个 Ymodem
ymodem_ctx_t* htd_ymodem_create(ymodem_evt_notify_t notify_handle, ymodem_serial_read_func_t serial_read, ymodem_serial_write_func_t serial_write)
{
    ymodem_ctx_t* p_ctx = htd_malloc(sizeof(ymodem_ctx_t));
    ASSERT(p_ctx);
    
    htd_memset(p_ctx, 0, sizeof(ymodem_ctx_t));
    p_ctx->evt_notify_handle = notify_handle;
    p_ctx->serial_read_handle = serial_read;
    p_ctx->serial_write_handle = serial_write;
    return p_ctx;
}

// @brief 不断轮训, 返回false代表已经结束，返回true则需要不断调用
bool htd_ymodem_process(ymodem_ctx_t* p_ctx, uint32_t timeout_ms)
{
    int32_t err_code;
    if (p_ctx->state == YMODEM_STATE_NONE) {
        err_code = ymodem_handshake(p_ctx, timeout_ms);
        if (err_code == ERR_YMODEM_TIMEOUT || err_code == ERR_YMODEM_OK) {
            return true;
        }
        ymodem_rx_flush(p_ctx);
        return false;
        
    } else if (p_ctx->state == YMODEM_STATE_LINK || p_ctx->state == YMODEM_STATE_TRANSLATE) {
        err_code = ymodem_cmd_translate(p_ctx, timeout_ms);
        if (err_code == ERR_YMODEM_OK) {
            return true;
        }
        if (err_code == ERR_YMODEM_CANCEL) {
            ymodem_rx_flush(p_ctx);
            return false;
        }
        if (err_code == ERR_YMODEM_TIMEOUT) {
            // 每隔空闲轮数补一次 NAK 提示上位机重传, 空闲本身不算失败,
            // 整体超时由下载流程(调用方)负责
            if (++p_ctx->timeout_cnt >= YMODEM_IDLE_NAK_TICKS) {
                p_ctx->timeout_cnt = 0;
                ymodem_write_byte(p_ctx, YMODEM_CMD_NAK);
            }
            return true;
        }
        // 校验错/序号错/长度错: 原来出错即放弃; 改为回 NAK 请求重传当前包, 累计超过重试上限才中止整次传输
        if (++p_ctx->retry_cnt > YMODEM_PKG_RETRY_MAX) {
            print_error("retry exceeded. %d", err_code);
            p_ctx->state = YMODEM_STATE_NONE;
            ymodem_rx_flush(p_ctx);
            return false;
        }
        print_warning("retry pkg. %d", err_code);
        ymodem_rx_flush(p_ctx);
        ymodem_write_byte(p_ctx, YMODEM_CMD_NAK);
        return true;
        
    } else if (p_ctx->state == YMODEM_STATE_FINISHING) {
        if (ERR_YMODEM_OK != ymodem_cmd_finishing(p_ctx, timeout_ms)) {
            print_error("finishing failed.");
            p_ctx->state = YMODEM_STATE_NONE;
            ymodem_rx_flush(p_ctx);
            return false;
        }
        if (p_ctx->state == YMODEM_STATE_NONE) {
            return false;
        }
        
    } else {
        p_ctx->state = YMODEM_STATE_NONE;
    }
    return true;
}

// @brief 判断 ymodem 是否已经握手
bool htd_ymodem_is_linked(ymodem_ctx_t* p_ctx)
{
    return (p_ctx->state != YMODEM_STATE_NONE);
}

// @brief 获取文件名字和文件长度
const char* htd_ymodem_fileinfo_get(const uint8_t* p_param, uint32_t param_len, uint32_t* filesize)
{
    ASSERT(p_param);
    ASSERT(param_len > 0);

    const char* p_filename = (const char*)p_param;
    uint32_t name_len = htd_strlen(p_filename);
    if (name_len >= param_len) {
        print_error("file name not terminated. param_len=%u", param_len);
        return NULL;
    }
    p_param += name_len + 1;
    
    uint32_t size = 0;
    while (p_param[0]) {
        if (p_param[0] < '0' || p_param[0] > '9') {
            break;
        }
        // 保证 size 不溢出
        if (size > ((0xffffffffUL - (uint32_t)(p_param[0] - '0')) / 10)) {
            print_error("size overflow.");
            return NULL;
        }
        size *= 10;
        size += p_param[0] - '0';
        p_param++;
    }
    if (filesize) {
        *filesize = size;
    }
    return p_filename;
}

// @brief 销毁
int32_t htd_ymodem_destroy(ymodem_ctx_t* p_ctx)
{
    if (p_ctx) {
        htd_free(p_ctx);
    }
    return 0;
}

#endif /*defined(HTD_BOOTLOADER_SUPPORT_SERIAL_YMODEM)*/

