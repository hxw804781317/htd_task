// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
// GD32 的 SDIO 外设寄存器与 STM32 系列兼容，但 GD32 固件库只提供寄存器级操作，
// 没有 HAL_SD_* 那样的卡片协议层，所以这里自己实现必要的那部分：
// CMD0/CMD8/ACMD41/CMD2/CMD3/CMD9/CMD7/CMD16 初始化，CMD17/18/24/25 读写，
// CMD32/33/38 擦除，CMD13 查卡状态。数据搬运走 SDIO FIFO 轮询，不用 DMA。
#define DEBUG_LVL   1           // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.sdio"
#include "htd_device.h"
#include "htd_drv_common.h"
#include "htd_drv_gpio.h"
#include "htd_dev_sdio.h"

#if defined(BSP_USING_SDIO1) && defined(SDIO)
//////////////////////////////////////////////////////////////////////
#define SDIO_OBJECT_COUNT               1
#define SDIO1_INDEX                     0

// 轮询重试次数：不依赖 tick，纯计数，足够覆盖一次单块传输
#define SDIO_RETRY_COUNT                0x00200000U
#define SDIO_INIT_RETRY_COUNT           0x00002000U

// 卡类型
#define GD32_SDCARD_TYPE_SDSC           1
#define GD32_SDCARD_TYPE_SDHC           2       // SDHC / SDXC

// 初始化时钟 400kHz 的分频值（SDIO 内核时钟 48MHz：(48/0.4)-2 = 118）
#define SDIO_INIT_CLOCK_DIV             118
// 工作时钟：(48/2) = 24MHz，不超过 25MHz
#define SDIO_WORK_CLOCK_DIV             0

// 卡状态（CMD13 响应里的 CURRENT_STATE）
#define SD_CARD_STATE_TRANSFER          4
#define SD_CARD_STATE_PROGRAMMING       7

typedef struct {
    uint32_t instance;
} gd32_sdio_config_t;

typedef struct {
    uint32_t card_type;
    uint32_t card_version;
    uint32_t card_class;
    uint32_t rel_card_addr;
    uint32_t block_count;
    uint32_t block_size;
    bool     is_sdhc;               // 高容量卡用块地址，标准卡用字节地址
} gd32_sdio_info_t;

typedef struct {
    const gd32_sdio_config_t* p_config;
    gd32_sdio_info_t* p_info;
    void* p_who;
} gd32_sdio_object_t;

static gd32_sdio_object_t m_sdio_objects[SDIO_OBJECT_COUNT];

//////////////////////////////////////////////////////////////////////
// @brief 等某个状态标志置位，超时或出错返回负值
static int32_t gd32_sdio_wait_flag(uint32_t flag, uint32_t retry)
{
    while (retry--) {
        uint32_t stat = SDIO_STAT;
        if (stat & (SDIO_STAT_CCRCERR | SDIO_STAT_CMDTMOUT | SDIO_STAT_DTCRCERR | SDIO_STAT_DTTMOUT)) {
            return (-ERROR_CODE_FAILED);
        }
        if (stat & flag) {
            return ERROR_CODE_SUCCESS;
        }
    }
    return (-ERROR_CODE_TIMEOUT);
}

// @brief 发一条命令
// @param resp  SDIO_RESPONSETYPE_NO / SHORT / LONG
static int32_t gd32_sdio_cmd_send(uint32_t cmd_idx, uint32_t arg, uint32_t resp)
{
    sdio_flag_clear(SDIO_FLAG_CCRCERR | SDIO_FLAG_CMDTMOUT | SDIO_FLAG_CMDRECV | SDIO_FLAG_CMDSEND);
    sdio_command_response_config(cmd_idx, arg, resp);
    sdio_wait_type_set(SDIO_WAITTYPE_NO);
    sdio_csm_enable();

    if (resp == SDIO_RESPONSETYPE_NO) {
        return gd32_sdio_wait_flag(SDIO_FLAG_CMDSEND, SDIO_RETRY_COUNT);
    }
    return gd32_sdio_wait_flag(SDIO_FLAG_CMDRECV, SDIO_RETRY_COUNT);
}

// @brief 取响应（短响应取 RESPONSE0）
static uint32_t gd32_sdio_resp_get(uint32_t resp_idx)
{
    return sdio_response_get(resp_idx);
}

// @brief 读卡状态里的 CURRENT_STATE
static int32_t gd32_sdio_card_state_get(uint32_t rca, uint32_t* p_state)
{
    if (gd32_sdio_cmd_send(13, rca << 16, SDIO_RESPONSETYPE_SHORT) != ERROR_CODE_SUCCESS) {
        return (-ERROR_CODE_FAILED);
    }
    *p_state = (gd32_sdio_resp_get(SDIO_RESPONSE0) >> 9) & 0x0F;
    return ERROR_CODE_SUCCESS;
}

// @brief 等卡回到传输态（写、擦除之后用）
static int32_t gd32_sdio_wait_card_ready(uint32_t rca)
{
    uint32_t retry = SDIO_INIT_RETRY_COUNT;
    while (retry--) {
        uint32_t state = 0;
        if (gd32_sdio_card_state_get(rca, &state) != ERROR_CODE_SUCCESS) {
            continue;
        }
        if (state == SD_CARD_STATE_TRANSFER) {
            return ERROR_CODE_SUCCESS;
        }
    }
    return (-ERROR_CODE_TIMEOUT);
}

// @brief 上电时钟 + CMD0 软复位
static int32_t gd32_sdio_reset(void)
{
    // 给卡 74 个以上时钟：这里写空数据刷 FIFO 近似
    for (uint32_t i=0; i<10; ++i) {
        if (gd32_sdio_wait_flag(SDIO_FLAG_TFH | SDIO_FLAG_TFE, 0x1000) != ERROR_CODE_SUCCESS) {
            break;
        }
        sdio_data_write(0xFFFFFFFFU);
    }
    sdio_flag_clear(0x00FFFFFFU);
    return gd32_sdio_cmd_send(0, 0, SDIO_RESPONSETYPE_NO);
}

// @brief 从 CSD 里取容量、块大小、卡版本、命令类
static void gd32_sdio_csd_parse(const uint32_t* csd, gd32_sdio_info_t* p_info)
{
    uint32_t structure = (csd[0] >> 30) & 0x03;
    p_info->card_class = (csd[2] >> 20) & 0x0FFF;         // CCC

    if (structure == 0) {
        // CSD 1.0：容量按 (C_SIZE+1) << (READ_BL_LEN-9) 计算，单位是块
        uint32_t read_bl_len = (csd[1] >> 16) & 0x0F;
        uint32_t c_size = ((csd[1] & 0x3FF) << 2) | ((csd[2] >> 30) & 0x03);
        p_info->card_version = 1;
        p_info->block_size = 1UL << read_bl_len;
        if (read_bl_len >= 9) {
            p_info->block_count = (c_size + 1) << (read_bl_len - 9);
        } else {
            p_info->block_count = (c_size + 1) * p_info->block_size / 512;
        }
    } else {
        // CSD 2.0/3.0：C_SIZE 单位是 512KB，容量固定 512 字节一块
        uint32_t c_size = (csd[1] >> 8) & 0x003FFFFF;
        p_info->card_version = (structure == 1) ? 2 : 3;
        p_info->block_size = 512;
        p_info->block_count = (c_size + 1) * 1024;
    }
    if (p_info->block_size == 0) {
        p_info->block_size = 512;
    }
}

// @brief 卡片初始化
static int32_t gd32_sdio_card_init(gd32_sdio_info_t* p_info)
{
    uint32_t resp[4];
    uint32_t retry;

    // 400kHz 慢速时钟下走初始化流程
    sdio_clock_config(SDIO_SDIOCLKEDGE_RISING, SDIO_CLOCKBYPASS_DISABLE,
                      SDIO_CLOCKPWRSAVE_DISABLE, SDIO_INIT_CLOCK_DIV);

    // CMD0：软复位
    if (gd32_sdio_reset() != ERROR_CODE_SUCCESS) {
        print_error("cmd0 failed.");
        return (-ERROR_CODE_TIMEOUT);
    }

    // CMD8：探电压，返回 0x1AA 说明是 2.0 以上的卡
    bool is_v2 = false;
    if (gd32_sdio_cmd_send(8, 0x1AA, SDIO_RESPONSETYPE_SHORT) == ERROR_CODE_SUCCESS) {
        if ((gd32_sdio_resp_get(SDIO_RESPONSE0) & 0xFFF) == 0x1AA) {
            is_v2 = true;
        }
    }

    // ACMD41：等卡上电完成，OCR 里只开 3.2V~3.4V
    uint32_t ocr_arg = is_v2 ? 0x40FF8000U : 0x00FF8000U;     // 0x40000000 是 HCS
    uint32_t ocr = 0;
    for (retry=0; retry<SDIO_INIT_RETRY_COUNT; ++retry) {
        if (gd32_sdio_cmd_send(55, 0, SDIO_RESPONSETYPE_SHORT) != ERROR_CODE_SUCCESS) {
            continue;
        }
        if (gd32_sdio_cmd_send(41, ocr_arg, SDIO_RESPONSETYPE_SHORT) != ERROR_CODE_SUCCESS) {
            continue;
        }
        ocr = gd32_sdio_resp_get(SDIO_RESPONSE0);
        if (ocr & 0x80000000U) {        // 卡上电完成
            break;
        }
    }
    if ((ocr & 0x80000000U) == 0) {
        print_error("acmd41 timeout, card not ready.");
        return (-ERROR_CODE_TIMEOUT);
    }
    p_info->card_type = (ocr & 0x40000000U) ? GD32_SDCARD_TYPE_SDHC : GD32_SDCARD_TYPE_SDSC;
    p_info->is_sdhc = (p_info->card_type == GD32_SDCARD_TYPE_SDHC);

    // CMD2：取 CID
    if (gd32_sdio_cmd_send(2, 0, SDIO_RESPONSETYPE_LONG) != ERROR_CODE_SUCCESS) {
        print_error("cmd2 failed.");
        return (-ERROR_CODE_FAILED);
    }

    // CMD3：取相对地址
    if (gd32_sdio_cmd_send(3, 0, SDIO_RESPONSETYPE_SHORT) != ERROR_CODE_SUCCESS) {
        print_error("cmd3 failed.");
        return (-ERROR_CODE_FAILED);
    }
    p_info->rel_card_addr = gd32_sdio_resp_get(SDIO_RESPONSE0) >> 16;

    // CMD9：取 CSD
    if (gd32_sdio_cmd_send(9, p_info->rel_card_addr << 16, SDIO_RESPONSETYPE_LONG) != ERROR_CODE_SUCCESS) {
        print_error("cmd9 failed.");
        return (-ERROR_CODE_FAILED);
    }
    resp[0] = gd32_sdio_resp_get(SDIO_RESPONSE0);
    resp[1] = gd32_sdio_resp_get(SDIO_RESPONSE1);
    resp[2] = gd32_sdio_resp_get(SDIO_RESPONSE2);
    resp[3] = gd32_sdio_resp_get(SDIO_RESPONSE3);
    gd32_sdio_csd_parse(resp, p_info);

    // CMD7：选中卡
    if (gd32_sdio_cmd_send(7, p_info->rel_card_addr << 16, SDIO_RESPONSETYPE_SHORT) != ERROR_CODE_SUCCESS) {
        print_error("cmd7 failed.");
        return (-ERROR_CODE_FAILED);
    }

    // CMD16：块长固定 512
    if (gd32_sdio_cmd_send(16, 512, SDIO_RESPONSETYPE_SHORT) != ERROR_CODE_SUCCESS) {
        print_error("cmd16 failed.");
        return (-ERROR_CODE_FAILED);
    }
    p_info->block_size = 512;
    return ERROR_CODE_SUCCESS;
}

// @brief 单块读：CMD17
static int32_t gd32_sdio_block_read_one(uint32_t addr, uint8_t* p_data)
{
    sdio_data_config(0x00FFFFFFU, 512, SDIO_DATABLOCKSIZE_512BYTES);

    if (gd32_sdio_cmd_send(17, addr, SDIO_RESPONSETYPE_SHORT) != ERROR_CODE_SUCCESS) {
        return (-ERROR_CODE_FAILED);
    }
    sdio_data_transfer_config(SDIO_TRANSMODE_BLOCK, SDIO_TRANSDIRECTION_TOSDIO);
    sdio_dsm_enable();

    uint32_t* p_word = (uint32_t*)p_data;
    for (uint32_t i=0; i<128; ++i) {
        if (gd32_sdio_wait_flag(SDIO_FLAG_RXDTVAL, SDIO_RETRY_COUNT) != ERROR_CODE_SUCCESS) {
            sdio_dsm_disable();
            return (-ERROR_CODE_TIMEOUT);
        }
        p_word[i] = sdio_data_read();
    }

    int32_t ret = gd32_sdio_wait_flag(SDIO_FLAG_DTEND, SDIO_RETRY_COUNT);
    sdio_flag_clear(SDIO_FLAG_DTEND | SDIO_FLAG_DTBLKEND);
    sdio_dsm_disable();
    return ret;
}

// @brief 单块写：CMD24
static int32_t gd32_sdio_block_write_one(uint32_t addr, const uint8_t* p_data)
{
    sdio_data_config(0x00FFFFFFU, 512, SDIO_DATABLOCKSIZE_512BYTES);

    if (gd32_sdio_cmd_send(24, addr, SDIO_RESPONSETYPE_SHORT) != ERROR_CODE_SUCCESS) {
        return (-ERROR_CODE_FAILED);
    }
    sdio_data_transfer_config(SDIO_TRANSMODE_BLOCK, SDIO_TRANSDIRECTION_TOCARD);
    sdio_dsm_enable();

    const uint32_t* p_word = (const uint32_t*)p_data;
    for (uint32_t i=0; i<128; ++i) {
        if (gd32_sdio_wait_flag(SDIO_FLAG_TFH | SDIO_FLAG_TFE, SDIO_RETRY_COUNT) != ERROR_CODE_SUCCESS) {
            sdio_dsm_disable();
            return (-ERROR_CODE_TIMEOUT);
        }
        sdio_data_write(p_word[i]);
    }

    int32_t ret = gd32_sdio_wait_flag(SDIO_FLAG_DTEND, SDIO_RETRY_COUNT);
    sdio_flag_clear(SDIO_FLAG_DTEND | SDIO_FLAG_DTBLKEND);
    sdio_dsm_disable();
    return ret;
}

// @brief 打开
static int32_t drv_sdio_open(sdio_handle_t* p_handle)
{
    gd32_sdio_object_t* p_object = (gd32_sdio_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_config == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    if (p_object->p_who) {
        print_error("sdio has opened.");
        return (-ERROR_CODE_BUSY);
    }

    // 时钟与引脚
    gd32_sdio_clock_enable(true);
    drv_pin_af_sdio(p_handle->pin_cmd, p_handle->pin_sck, p_handle->pin_d0,
                    p_handle->pin_d1, p_handle->pin_d2, p_handle->pin_d3);

    // 外设复位并上电
    sdio_deinit();
    sdio_power_state_set(SDIO_POWER_OFF);
    sdio_power_state_set(SDIO_POWER_ON);
    sdio_hardware_clock_enable();
    sdio_bus_mode_set(SDIO_BUSMODE_1BIT);

    p_object->p_info = (gd32_sdio_info_t*)htd_drv_malloc(sizeof(gd32_sdio_info_t));
    ASSERT(p_object->p_info);
    htd_memset(p_object->p_info, 0, sizeof(gd32_sdio_info_t));

    if (gd32_sdio_card_init(p_object->p_info) != ERROR_CODE_SUCCESS) {
        print_error("sd card init failed.");
        htd_drv_free(p_object->p_info);
        p_object->p_info = NULL;
        gd32_sdio_clock_enable(false);
        return (-ERROR_CODE_FAILED);
    }

    // 4 线：D1..D3 都给了引脚才切
    bool is_4pin = (p_handle->pin_d1 != PIN_NUM_INVALID) && (p_handle->pin_d2 != PIN_NUM_INVALID) &&
                   (p_handle->pin_d3 != PIN_NUM_INVALID);
    if (is_4pin) {
        if ((gd32_sdio_cmd_send(55, p_object->p_info->rel_card_addr << 16, SDIO_RESPONSETYPE_SHORT) != ERROR_CODE_SUCCESS) ||
            (gd32_sdio_cmd_send(6, 2, SDIO_RESPONSETYPE_SHORT) != ERROR_CODE_SUCCESS)) {
            print_error("acmd6 failed, keep 1bit bus.");
        } else {
            sdio_bus_mode_set(SDIO_BUSMODE_4BIT);
        }
    }

    // 切到工作时钟
    sdio_clock_config(SDIO_SDIOCLKEDGE_RISING, SDIO_CLOCKBYPASS_DISABLE,
                      SDIO_CLOCKPWRSAVE_DISABLE, SDIO_WORK_CLOCK_DIV);
    sdio_clock_enable();

    p_object->p_who = p_handle;
    print_debug("sdio open success. card_type=%u, blocks=%u, bus=%u", p_object->p_info->card_type,
                p_object->p_info->block_count, is_4pin ? 4 : 1);
    return ERROR_CODE_SUCCESS;
}

// @brief 关闭
static int32_t drv_sdio_close(sdio_handle_t* p_handle)
{
    gd32_sdio_object_t* p_object = (gd32_sdio_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }

    sdio_clock_disable();
    sdio_dsm_disable();
    sdio_csm_disable();
    sdio_power_state_set(SDIO_POWER_OFF);
    sdio_flag_clear(0x00FFFFFFU);
    gd32_sdio_clock_enable(false);

    htd_drv_free(p_object->p_info);
    p_object->p_info = NULL;
    p_object->p_who = NULL;
    return ERROR_CODE_SUCCESS;
}

// @brief 块地址换算：高容量卡直接用块号，标准卡用字节地址
static uint32_t gd32_sdio_addr_get(gd32_sdio_info_t* p_info, uint32_t block_idx)
{
    return p_info->is_sdhc ? block_idx : (block_idx * p_info->block_size);
}

// @brief 读多块
static int32_t drv_sdio_read(sdio_handle_t* p_handle, uint32_t block_idx, uint8_t* p_data, uint32_t block_count)
{
    gd32_sdio_object_t* p_object = (gd32_sdio_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL || p_data == NULL || block_count == 0) {
        return (-ERROR_CODE_INVALID_PARAM);
    }
    gd32_sdio_info_t* p_info = p_object->p_info;
    uint32_t addr = gd32_sdio_addr_get(p_info, block_idx);

    if (block_count == 1) {
        int32_t ret = gd32_sdio_block_read_one(addr, p_data);
        if (ret != ERROR_CODE_SUCCESS) {
            print_error("read block %u failed.", block_idx);
        }
        return ret;
    }

    // 多块：CMD18 + 连续搬运 + CMD12 收尾
    sdio_data_config(0x00FFFFFFU, block_count * 512, SDIO_DATABLOCKSIZE_512BYTES);
    if (gd32_sdio_cmd_send(18, addr, SDIO_RESPONSETYPE_SHORT) != ERROR_CODE_SUCCESS) {
        return (-ERROR_CODE_FAILED);
    }
    sdio_data_transfer_config(SDIO_TRANSMODE_BLOCK, SDIO_TRANSDIRECTION_TOSDIO);
    sdio_dsm_enable();

    uint32_t* p_word = (uint32_t*)p_data;
    uint32_t total = block_count * 128;
    for (uint32_t i=0; i<total; ++i) {
        if (gd32_sdio_wait_flag(SDIO_FLAG_RXDTVAL, SDIO_RETRY_COUNT) != ERROR_CODE_SUCCESS) {
            sdio_dsm_disable();
            (void)gd32_sdio_cmd_send(12, 0, SDIO_RESPONSETYPE_SHORT);
            return (-ERROR_CODE_TIMEOUT);
        }
        p_word[i] = sdio_data_read();
    }

    int32_t ret = gd32_sdio_wait_flag(SDIO_FLAG_DTEND, SDIO_RETRY_COUNT);
    sdio_flag_clear(SDIO_FLAG_DTEND | SDIO_FLAG_DTBLKEND);
    sdio_dsm_disable();
    // CMD12 结束多块传输
    (void)gd32_sdio_cmd_send(12, 0, SDIO_RESPONSETYPE_SHORT);
    (void)gd32_sdio_wait_card_ready(p_info->rel_card_addr);
    if (ret != ERROR_CODE_SUCCESS) {
        print_error("read %u blocks @ %u failed.", block_count, block_idx);
    }
    return ret;
}

// @brief 写多块
static int32_t drv_sdio_write(sdio_handle_t* p_handle, uint32_t block_idx, const uint8_t* p_data, uint32_t block_count)
{
    gd32_sdio_object_t* p_object = (gd32_sdio_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL || p_data == NULL || block_count == 0) {
        return (-ERROR_CODE_INVALID_PARAM);
    }
    gd32_sdio_info_t* p_info = p_object->p_info;
    uint32_t addr = gd32_sdio_addr_get(p_info, block_idx);

    if (block_count == 1) {
        int32_t ret = gd32_sdio_block_write_one(addr, p_data);
        if (ret == ERROR_CODE_SUCCESS) {
            ret = gd32_sdio_wait_card_ready(p_info->rel_card_addr);
        }
        if (ret != ERROR_CODE_SUCCESS) {
            print_error("write block %u failed.", block_idx);
        }
        return ret;
    }

    // 多块：CMD25 + 连续写入 + CMD12 收尾
    sdio_data_config(0x00FFFFFFU, block_count * 512, SDIO_DATABLOCKSIZE_512BYTES);
    if (gd32_sdio_cmd_send(25, addr, SDIO_RESPONSETYPE_SHORT) != ERROR_CODE_SUCCESS) {
        return (-ERROR_CODE_FAILED);
    }
    sdio_data_transfer_config(SDIO_TRANSMODE_BLOCK, SDIO_TRANSDIRECTION_TOCARD);
    sdio_dsm_enable();

    const uint32_t* p_word = (const uint32_t*)p_data;
    uint32_t total = block_count * 128;
    for (uint32_t i=0; i<total; ++i) {
        if (gd32_sdio_wait_flag(SDIO_FLAG_TFH | SDIO_FLAG_TFE, SDIO_RETRY_COUNT) != ERROR_CODE_SUCCESS) {
            sdio_dsm_disable();
            (void)gd32_sdio_cmd_send(12, 0, SDIO_RESPONSETYPE_SHORT);
            return (-ERROR_CODE_TIMEOUT);
        }
        sdio_data_write(p_word[i]);
    }

    int32_t ret = gd32_sdio_wait_flag(SDIO_FLAG_DTEND, SDIO_RETRY_COUNT);
    sdio_flag_clear(SDIO_FLAG_DTEND | SDIO_FLAG_DTBLKEND);
    sdio_dsm_disable();
    (void)gd32_sdio_cmd_send(12, 0, SDIO_RESPONSETYPE_SHORT);
    if (ret == ERROR_CODE_SUCCESS) {
        ret = gd32_sdio_wait_card_ready(p_info->rel_card_addr);
    }
    if (ret != ERROR_CODE_SUCCESS) {
        print_error("write %u blocks @ %u failed.", block_count, block_idx);
    }
    return ret;
}

// @brief 擦除
static int32_t drv_sdio_erase(sdio_handle_t* p_handle, htd_sdio_erase_param_t* p_param)
{
    gd32_sdio_object_t* p_object = (gd32_sdio_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL || p_param == NULL || p_param->block_count == 0) {
        return (-ERROR_CODE_INVALID_PARAM);
    }
    gd32_sdio_info_t* p_info = p_object->p_info;
    uint32_t addr_start = gd32_sdio_addr_get(p_info, p_param->block_idx);
    uint32_t addr_end = gd32_sdio_addr_get(p_info, p_param->block_idx + p_param->block_count - 1);

    if (gd32_sdio_cmd_send(32, addr_start, SDIO_RESPONSETYPE_SHORT) != ERROR_CODE_SUCCESS) {
        print_error("cmd32 failed.");
        return (-ERROR_CODE_FAILED);
    }
    if (gd32_sdio_cmd_send(33, addr_end, SDIO_RESPONSETYPE_SHORT) != ERROR_CODE_SUCCESS) {
        print_error("cmd33 failed.");
        return (-ERROR_CODE_FAILED);
    }
    if (gd32_sdio_cmd_send(38, 0, SDIO_RESPONSETYPE_SHORT) != ERROR_CODE_SUCCESS) {
        print_error("cmd38 failed.");
        return (-ERROR_CODE_FAILED);
    }
    return gd32_sdio_wait_card_ready(p_info->rel_card_addr);
}

// @brief 获取信息
static int32_t drv_sdio_info_get(sdio_handle_t* p_handle, dev_sdcard_info_t* p_info)
{
    gd32_sdio_object_t* p_object = (gd32_sdio_object_t*)p_handle->p_dev->p_object;
    if (p_object == NULL || p_object->p_info == NULL || p_info == NULL) {
        return (-ERROR_CODE_INVALID_STATE);
    }
    p_info->card_type = p_object->p_info->card_type;
    p_info->card_version = p_object->p_info->card_version;
    p_info->card_class = p_object->p_info->card_class;
    p_info->rel_card_addr = p_object->p_info->rel_card_addr;
    p_info->block_count = p_object->p_info->block_count;
    p_info->block_size = p_object->p_info->block_size;
    return ERROR_CODE_SUCCESS;
}

// @brief 控制句柄
static int32_t drv_sdio_ctrl(void* handle, uint32_t cmd, void* p_param, uint32_t param_len)
{
    sdio_handle_t* p_handle = (sdio_handle_t*)handle;
    if (cmd == HTD_SDIO_CMD_OPEN) {
        return drv_sdio_open(p_handle);
    } else if (cmd == HTD_SDIO_CMD_CLOSE) {
        return drv_sdio_close(p_handle);
    } else if (cmd == HTD_SDIO_CMD_READ) {
        htd_sdio_xfer_t* p_xfer = (htd_sdio_xfer_t*)p_param;
        return drv_sdio_read(p_handle, p_xfer->block_idx, p_xfer->p_data, p_xfer->block_count);
    } else if (cmd == HTD_SDIO_CMD_WRITE) {
        htd_sdio_xfer_t* p_xfer = (htd_sdio_xfer_t*)p_param;
        return drv_sdio_write(p_handle, p_xfer->block_idx, p_xfer->p_data, p_xfer->block_count);
    } else if (cmd == HTD_SDIO_CMD_ERASE) {
        return drv_sdio_erase(p_handle, (htd_sdio_erase_param_t*)p_param);
    } else if (cmd == HTD_SDIO_CMD_INFO_GET) {
        return drv_sdio_info_get(p_handle, (dev_sdcard_info_t*)p_param);
    }
    return (-ERROR_CODE_NOT_SUPPORTED);
}

//////////////////////////////////////////////////////////////////////
static const gd32_sdio_config_t m_sdio1_config = {
    .instance = SDIO,
};
HTD_DEV_REGISTER(sdio1, HTD_SDIO_DEV_IDENTIFY, drv_sdio_ctrl, &m_sdio_objects[SDIO1_INDEX]);

// @brief 初始化
static int32_t drv_sdio_init(void)
{
    htd_memset(m_sdio_objects, 0, sizeof(m_sdio_objects));
    m_sdio_objects[SDIO1_INDEX].p_config = &m_sdio1_config;
    return ERROR_CODE_SUCCESS;
}
DEVICE_INIT_FUNC_REGISTER(drv_sdio_init);

#else
// 没有 SDIO 外设（或没打开 BSP_USING_SDIO1）时不编译任何内容
#endif /* BSP_USING_SDIO1 */
