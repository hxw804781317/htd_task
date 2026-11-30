// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL       4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "sdcard.spi"
#include "htd_device.h"
#include "htd_dev_sdcard.h"


#if defined(HTD_SDCARD_USING_SPI) && defined(HTD_USING_SDCARD)
//////////////////////////////////////////////////////////////////////
// SD 卡 SPI 模式命令
#define SDCARD_SPI_CMD0                 0
#define SDCARD_SPI_CMD8                 8
#define SDCARD_SPI_CMD9                 9
#define SDCARD_SPI_CMD13                13
#define SDCARD_SPI_CMD16                16
#define SDCARD_SPI_CMD17                17
#define SDCARD_SPI_CMD24                24
#define SDCARD_SPI_CMD32                32
#define SDCARD_SPI_CMD33                33
#define SDCARD_SPI_CMD38                38
#define SDCARD_SPI_CMD55                55
#define SDCARD_SPI_CMD58                58
#define SDCARD_SPI_ACMD41               41

#define SDCARD_SPI_BLOCK_SIZE           512u
#define SDCARD_SPI_TOKEN_START          0xFE
#define SDCARD_SPI_TOKEN_START_BLOCK    0xFC
#define SDCARD_SPI_R1_IDLE              0x01
#define SDCARD_SPI_R1_ILLEGAL           0x04
#define SDCARD_SPI_OCR_CCS              0x40000000u
#define SDCARD_SPI_OCR_VOLTAGE          0x00300000u
#define SDCARD_SPI_TIMEOUT_MS           1000u

static bool m_sdcard_spi_ready = false;
static bool m_sdcard_spi_high_capacity = false;
static dev_sdcard_info_t m_sdcard_info;

// @brief SD 命令 CRC7
static uint8_t sdcard_spi_crc7(const uint8_t* p_data, uint32_t len)
{
    uint8_t crc = 0;
    for (uint32_t i = 0; i < len; i++) {
        uint8_t data = p_data[i];
        for (uint8_t bit = 0; bit < 8; bit++) {
            if (((data & 0x80) ? 1 : 0) ^ ((crc & 0x80) ? 1 : 0)) {
                crc = (uint8_t)((crc << 1) ^ 0x09);
            } else {
                crc = (uint8_t)(crc << 1);
            }
            data = (uint8_t)(data << 1);
        }
    }
    return (uint8_t)(crc & 0x7F);
}

// @brief 组 6 字节命令帧
static void sdcard_spi_cmd_frame(uint8_t* p_frame, uint8_t cmd, uint32_t arg)
{
    p_frame[0] = (uint8_t)(0x40 | (cmd & 0x3F));
    p_frame[1] = (uint8_t)(arg >> 24);
    p_frame[2] = (uint8_t)(arg >> 16);
    p_frame[3] = (uint8_t)(arg >> 8);
    p_frame[4] = (uint8_t)(arg);
    uint8_t crc = sdcard_spi_crc7(p_frame, 5);
    p_frame[5] = (uint8_t)((crc << 1) | 0x01);
}

// @brief 在响应字节流里找第一个非 0xFF 字节
static int32_t sdcard_spi_find_response(const uint8_t* p_data, uint32_t len, uint32_t start)
{
    for (uint32_t i = start; i < len; i++) {
        if (p_data[i] != 0xFF) {
            return (int32_t)i;
        }
    }
    return -1;
}

// @brief 发一条命令并读取 R1（必要时读取 R3/R7 的附加字节）
// @return R1；0xFF 表示没有响应
static uint8_t sdcard_spi_cmd(spim_handle_t* p_spim, uint8_t cmd, uint32_t arg, uint8_t* p_extra, uint8_t extra_len)
{
    uint8_t frame[6];
    uint8_t rx[16];
    sdcard_spi_cmd_frame(frame, cmd, arg);
    htd_memset(rx, 0xFF, sizeof(rx));

    spim_msg_t msg[2];
    msg[0].flags = SPIM_MSG_FLAG_TX | SPIM_MSG_FLAG_BLOCK;
    msg[0].len = sizeof(frame);
    msg[0].buff = frame;
    msg[1].flags = SPIM_MSG_FLAG_RX | SPIM_MSG_FLAG_BLOCK;
    msg[1].len = sizeof(rx);
    msg[1].buff = rx;

    if (htd_spim_xfer(p_spim, msg, 2) != 2) {
        return 0xFF;
    }

    int32_t pos = sdcard_spi_find_response(rx, sizeof(rx), 0);
    if (pos < 0) {
        return 0xFF;
    }

    if (p_extra && extra_len) {
        for (uint8_t i = 0; i < extra_len; i++) {
            uint32_t idx = (uint32_t)pos + 1 + i;
            p_extra[i] = (idx < sizeof(rx)) ? rx[idx] : 0xFF;
        }
    }
    return rx[pos];
}

// @brief 读取数据块/寄存器：命令 + 响应 + 0xFE 起始令牌 + 数据
static int32_t sdcard_spi_read_data(spim_handle_t* p_spim, uint8_t cmd, uint32_t arg, uint8_t* p_data, uint32_t data_len)
{
    if (data_len > SDCARD_SPI_BLOCK_SIZE) {
        return -ERROR_CODE_INVALID_LENGTH;
    }

    uint8_t frame[6];
    uint8_t rx[32 + SDCARD_SPI_BLOCK_SIZE];
    sdcard_spi_cmd_frame(frame, cmd, arg);
    htd_memset(rx, 0xFF, sizeof(rx));

    spim_msg_t msg[2];
    msg[0].flags = SPIM_MSG_FLAG_TX | SPIM_MSG_FLAG_BLOCK;
    msg[0].len = sizeof(frame);
    msg[0].buff = frame;
    msg[1].flags = SPIM_MSG_FLAG_RX | SPIM_MSG_FLAG_BLOCK;
    msg[1].len = sizeof(rx);
    msg[1].buff = rx;

    if (htd_spim_xfer(p_spim, msg, 2) != 2) {
        return -ERROR_CODE_FAILED;
    }

    int32_t pos = sdcard_spi_find_response(rx, sizeof(rx), 0);
    if (pos < 0) {
        print_error("cmd%d no response", cmd);
        return -ERROR_CODE_TIMEOUT;
    }
    if (rx[pos] != 0) {
        print_error("cmd%d r1=0x%02x", cmd, rx[pos]);
        return -ERROR_CODE_ACK_ERROR;
    }

    uint32_t token = (uint32_t)pos + 1;
    for (; token < sizeof(rx); token++) {
        if (rx[token] == SDCARD_SPI_TOKEN_START) {
            break;
        }
    }
    if (token >= sizeof(rx)) {
        print_error("cmd%d data token timeout", cmd);
        return -ERROR_CODE_TIMEOUT;
    }
    if ((token + 1 + data_len) > sizeof(rx)) {
        print_error("cmd%d data overflow. token=%u, len=%u", cmd, token, data_len);
        return -ERROR_CODE_INVALID_LENGTH;
    }

    htd_memcpy(p_data, &rx[token + 1], data_len);
    return 0;
}

// @brief 等待卡进入 ready 状态（CMD13）
static int32_t sdcard_spi_wait_ready(spim_handle_t* p_spim, uint32_t timeout_ms)
{
    uint32_t start_ms = htd_time_ms_get();
    uint8_t extra[1];

    for (;;) {
        uint8_t r1 = sdcard_spi_cmd(p_spim, SDCARD_SPI_CMD13, 0, extra, 1);
        if (r1 == 0) {
            return 0;
        }
        if (htd_time_ms_diff(htd_time_ms_get(), start_ms) >= timeout_ms) {
            print_error("wait ready timeout. last_r1=0x%02x", r1);
            return -ERROR_CODE_TIMEOUT;
        }
        htd_sleep_ms(1);
    }
}

// @brief 写一个 512 字节块
static int32_t sdcard_spi_write_block(spim_handle_t* p_spim, uint32_t block_idx, const uint8_t* p_data)
{
    uint32_t arg = m_sdcard_spi_high_capacity ? block_idx : (block_idx * SDCARD_SPI_BLOCK_SIZE);

    uint8_t frame[6];
    uint8_t rx[16];
    uint8_t data_rx[8];
    uint8_t packet[1 + SDCARD_SPI_BLOCK_SIZE + 2];
    sdcard_spi_cmd_frame(frame, SDCARD_SPI_CMD24, arg);
    htd_memset(rx, 0xFF, sizeof(rx));
    htd_memset(data_rx, 0xFF, sizeof(data_rx));

    packet[0] = SDCARD_SPI_TOKEN_START;
    htd_memcpy(&packet[1], p_data, SDCARD_SPI_BLOCK_SIZE);
    // 初始化阶段没有打开 CRC，发送固定 0xFFFF 即可
    packet[1 + SDCARD_SPI_BLOCK_SIZE] = 0xFF;
    packet[2 + SDCARD_SPI_BLOCK_SIZE] = 0xFF;

    spim_msg_t msg[4];
    msg[0].flags = SPIM_MSG_FLAG_TX | SPIM_MSG_FLAG_BLOCK;
    msg[0].len = sizeof(frame);
    msg[0].buff = frame;
    msg[1].flags = SPIM_MSG_FLAG_RX | SPIM_MSG_FLAG_BLOCK;
    msg[1].len = sizeof(rx);
    msg[1].buff = rx;
    msg[2].flags = SPIM_MSG_FLAG_TX | SPIM_MSG_FLAG_BLOCK;
    msg[2].len = sizeof(packet);
    msg[2].buff = packet;
    msg[3].flags = SPIM_MSG_FLAG_RX | SPIM_MSG_FLAG_BLOCK;
    msg[3].len = sizeof(data_rx);
    msg[3].buff = data_rx;

    if (htd_spim_xfer(p_spim, msg, 4) != 4) {
        return -ERROR_CODE_FAILED;
    }

    int32_t pos = sdcard_spi_find_response(rx, sizeof(rx), 0);
    if (pos < 0) {
        print_error("cmd24 no response");
        return -ERROR_CODE_TIMEOUT;
    }
    if (rx[pos] != 0) {
        print_error("cmd24 r1=0x%02x", rx[pos]);
        return -ERROR_CODE_ACK_ERROR;
    }

    // 数据响应 token 的低 5 位为 0x05 表示数据被接收
    pos = sdcard_spi_find_response(data_rx, sizeof(data_rx), 0);
    if ((pos < 0) || ((data_rx[pos] & 0x1F) != 0x05)) {
        print_error("cmd24 data response invalid. pos=%d, resp=0x%02x", pos, (pos >= 0) ? data_rx[pos] : 0xFF);
        return -ERROR_CODE_ACK_ERROR;
    }

    // 写数据后卡会拉低 DO 表示忙，用 CMD13 轮询而不是一直占着 CS
    return sdcard_spi_wait_ready(p_spim, 500);
}

// @brief 从 CSD 解析容量
static int32_t sdcard_spi_csd_parse(const uint8_t* p_csd)
{
    uint8_t csd_structure = (uint8_t)(p_csd[0] >> 6);
    if (csd_structure == 0) {
        // CSD v1.0：C_SIZE 在 73:62，容量 = (C_SIZE+1)*2^(READ_BL_LEN+2)
        uint8_t read_bl_len = (uint8_t)(p_csd[5] & 0x0F);
        if (read_bl_len > 12) {
            return -ERROR_CODE_INVALID_DATA;
        }
        uint32_t c_size = ((uint32_t)(p_csd[6] & 0x03) << 10) |
                          ((uint32_t)p_csd[7] << 2) |
                          ((uint32_t)(p_csd[8] & 0xC0) >> 6);
        uint32_t capacity = (uint32_t)(c_size + 1) << (read_bl_len + 2);
        m_sdcard_info.block_count = capacity / SDCARD_SPI_BLOCK_SIZE;
        m_sdcard_info.card_version = 1;
        m_sdcard_info.card_type = 1;
    } else if (csd_structure == 1) {
        // CSD v2.0：C_SIZE 在 69:48，容量 = (C_SIZE+1)*512KB
        uint32_t c_size = ((uint32_t)(p_csd[7] & 0x3F) << 16) |
                          ((uint32_t)p_csd[8] << 8) |
                          ((uint32_t)p_csd[9]);
        m_sdcard_info.block_count = (uint32_t)(c_size + 1) * 1024;
        m_sdcard_info.card_version = 2;
        m_sdcard_info.card_type = 2;
    } else {
        return -ERROR_CODE_NOT_SUPPORTED;
    }

    m_sdcard_info.block_size = SDCARD_SPI_BLOCK_SIZE;
    m_sdcard_info.card_class = 0;
    m_sdcard_info.rel_card_addr = 0;

    if (m_sdcard_info.block_count == 0) {
        return -ERROR_CODE_INVALID_DATA;
    }
    return 0;
}

// @brief SPI 模式初始化
static int32_t sdcard_spi_init(spim_handle_t* p_spim)
{
    uint8_t dummy[10];
    uint8_t extra[4];
    uint8_t r1 = 0xFF;

    // 上电后至少 74 个时钟，DI 保持高电平
    htd_memset(dummy, 0xFF, sizeof(dummy));
    htd_spim_transfer(p_spim, dummy, sizeof(dummy), NULL, 0);
    htd_sleep_ms(1);

    // CMD0 进入 SPI 模式；部分卡需要多试几次
    for (uint32_t i = 0; i < 10; i++) {
        r1 = sdcard_spi_cmd(p_spim, SDCARD_SPI_CMD0, 0, NULL, 0);
        if (r1 == SDCARD_SPI_R1_IDLE) {
            break;
        }
        htd_sleep_ms(1);
    }
    if (r1 != SDCARD_SPI_R1_IDLE) {
        print_error("cmd0 failed. r1=0x%02x", r1);
        return -ERROR_CODE_TIMEOUT;
    }

    // CMD8 判断是否是 2.0 卡；老卡返回 illegal command
    bool is_v2 = false;
    htd_memset(extra, 0, sizeof(extra));
    r1 = sdcard_spi_cmd(p_spim, SDCARD_SPI_CMD8, 0x000001AA, extra, sizeof(extra));
    if (r1 == SDCARD_SPI_R1_IDLE) {
        if ((extra[2] == 0x01) && (extra[3] == 0xAA)) {
            is_v2 = true;
        } else {
            print_error("cmd8 echo invalid. %02x %02x %02x %02x", extra[0], extra[1], extra[2], extra[3]);
            return -ERROR_CODE_INVALID_DATA;
        }
    } else if ((r1 & SDCARD_SPI_R1_ILLEGAL) == 0) {
        print_error("cmd8 failed. r1=0x%02x", r1);
        return -ERROR_CODE_FAILED;
    }

    // ACMD41 等待初始化完成；SDHC/SDXC 需要带 HCS
    uint32_t acmd41_arg = is_v2 ? SDCARD_SPI_OCR_CCS : 0;
    uint32_t start_ms = htd_time_ms_get();
    for (;;) {
        r1 = sdcard_spi_cmd(p_spim, SDCARD_SPI_CMD55, 0, NULL, 0);
        if (r1 == 0xFF) {
            print_error("cmd55 no response");
            return -ERROR_CODE_TIMEOUT;
        }
        r1 = sdcard_spi_cmd(p_spim, SDCARD_SPI_ACMD41, acmd41_arg, NULL, 0);
        if (r1 == 0) {
            break;
        }
        if (htd_time_ms_diff(htd_time_ms_get(), start_ms) >= SDCARD_SPI_TIMEOUT_MS) {
            print_error("acmd41 timeout. last_r1=0x%02x", r1);
            return -ERROR_CODE_TIMEOUT;
        }
        htd_sleep_ms(1);
    }

    // CMD58 读取 OCR，判断寻址方式
    uint32_t ocr = 0;
    htd_memset(extra, 0, sizeof(extra));
    r1 = sdcard_spi_cmd(p_spim, SDCARD_SPI_CMD58, 0, extra, sizeof(extra));
    if (r1 != 0) {
        print_error("cmd58 failed. r1=0x%02x", r1);
        return -ERROR_CODE_ACK_ERROR;
    }
    ocr = ((uint32_t)extra[0] << 24) | ((uint32_t)extra[1] << 16) |
          ((uint32_t)extra[2] << 8) | (uint32_t)extra[3];
    m_sdcard_spi_high_capacity = (is_v2 && ((ocr & SDCARD_SPI_OCR_CCS) != 0));

    // SDSC 设块长度为 512；SDHC 固定 512，命令会被忽略
    r1 = sdcard_spi_cmd(p_spim, SDCARD_SPI_CMD16, SDCARD_SPI_BLOCK_SIZE, NULL, 0);
    if ((r1 != 0) && !m_sdcard_spi_high_capacity) {
        print_error("cmd16 failed. r1=0x%02x", r1);
        return -ERROR_CODE_ACK_ERROR;
    }

    // CMD9 读 CSD 获取真实容量
    uint8_t csd[16];
    int32_t ret = sdcard_spi_read_data(p_spim, SDCARD_SPI_CMD9, 0, csd, sizeof(csd));
    if (ret != 0) {
        print_error("read csd failed. ret=%d", ret);
        return ret;
    }
    ret = sdcard_spi_csd_parse(csd);
    if (ret != 0) {
        print_error("parse csd failed. ret=%d", ret);
        return ret;
    }

    m_sdcard_spi_ready = true;
    return 0;
}

//////////////////////////////////////////////////////////////////////
// @brief 打开
static sdcard_handle_t drv_sdcard_spi_open(void)
{
    const static spim_user_config_t m_spim_user_config = {
        .pin_cs = (pin_num_t)HTD_SDCARD_PIN_SPI_CS, //PIN_NUM_INVALID,
        .pin_sck = (pin_num_t)HTD_SDCARD_PIN_SPI_SCK,
        .pin_mosi = (pin_num_t)HTD_SDCARD_PIN_SPI_MOSI,
        .pin_miso = (pin_num_t)HTD_SDCARD_PIN_SPI_MISO,
        .cs_active_level = 0,
        .is_1line = 0,
        .is_bit_order_msb = 1,
        .data_width = 8,
        .mode = SPIM_MODE_0,
        .freq_hz = 4*1000*1000,
        .xfer_finish = NULL,
    };

    spim_handle_t* p_spim = htd_spim_open(HTD_SDCARD_BUS_NAME, &m_spim_user_config);
    if (p_spim == NULL) {
        print_error("open spi bus failed. bus=%s", HTD_SDCARD_BUS_NAME);
        return NULL;
    }

    if (sdcard_spi_init(p_spim) != 0) {
        htd_spim_close(p_spim);
        return NULL;
    }
    return (sdcard_handle_t)p_spim;
}

// @brief 关闭 
static int32_t drv_sdcard_spi_close(sdcard_handle_t p_handle)
{
    m_sdcard_spi_ready = false;
    if (p_handle == NULL) {
        return -ERROR_CODE_INVALID_PARAM;
    }
    return htd_spim_close((spim_handle_t*)p_handle);
}

// @brief 读块数据
// @return 成功返回0，失败返回对应的错误码
static int32_t drv_sdcard_spi_block_read(sdcard_handle_t p_handle, uint32_t block_idx, uint8_t* p_data, uint32_t block_count)
{
    if (!m_sdcard_spi_ready || p_handle == NULL) {
        return -ERROR_CODE_INVALID_STATE;
    }
    if (p_data == NULL) {
        return -ERROR_CODE_INVALID_PARAM;
    }
    if ((block_count == 0) ||
        (block_idx >= m_sdcard_info.block_count) ||
        (block_count > m_sdcard_info.block_count) ||
        (block_idx > (m_sdcard_info.block_count - block_count))) {
        return -ERROR_CODE_INVALID_ADDR;
    }

    spim_handle_t* p_spim = (spim_handle_t*)p_handle;
    for (uint32_t i = 0; i < block_count; i++) {
        uint32_t arg = m_sdcard_spi_high_capacity ? (block_idx + i) : ((block_idx + i) * SDCARD_SPI_BLOCK_SIZE);
        int32_t ret = sdcard_spi_read_data(p_spim, SDCARD_SPI_CMD17, arg, &p_data[i * SDCARD_SPI_BLOCK_SIZE], SDCARD_SPI_BLOCK_SIZE);
        if (ret != 0) {
            print_error("read block failed. idx=%u, ret=%d", block_idx + i, ret);
            return ret;
        }
    }
    return 0;
}

// @brief 写块数据
// @return 成功返回0，失败返回对应的错误码
static int32_t drv_sdcard_spi_block_write(sdcard_handle_t p_handle, uint32_t block_idx, const uint8_t* p_data, uint32_t block_count)
{
    if (!m_sdcard_spi_ready || p_handle == NULL) {
        return -ERROR_CODE_INVALID_STATE;
    }
    if (p_data == NULL) {
        return -ERROR_CODE_INVALID_PARAM;
    }
    if ((block_count == 0) ||
        (block_idx >= m_sdcard_info.block_count) ||
        (block_count > m_sdcard_info.block_count) ||
        (block_idx > (m_sdcard_info.block_count - block_count))) {
        return -ERROR_CODE_INVALID_ADDR;
    }

    spim_handle_t* p_spim = (spim_handle_t*)p_handle;
    for (uint32_t i = 0; i < block_count; i++) {
        int32_t ret = sdcard_spi_write_block(p_spim, block_idx + i, &p_data[i * SDCARD_SPI_BLOCK_SIZE]);
        if (ret != 0) {
            print_error("write block failed. idx=%u, ret=%d", block_idx + i, ret);
            return ret;
        }
    }
    return 0;
}

// @brief 擦除
// @return 成功返回0，失败返回对应的错误码
static int32_t drv_sdcard_spi_block_erase(sdcard_handle_t p_handle, uint32_t block_idx, uint32_t block_count)
{
    if (!m_sdcard_spi_ready || p_handle == NULL) {
        return -ERROR_CODE_INVALID_STATE;
    }
    if ((block_count == 0) ||
        (block_idx >= m_sdcard_info.block_count) ||
        (block_count > m_sdcard_info.block_count) ||
        (block_idx > (m_sdcard_info.block_count - block_count))) {
        return -ERROR_CODE_INVALID_ADDR;
    }

    spim_handle_t* p_spim = (spim_handle_t*)p_handle;
    uint32_t start_block = block_idx;
    uint32_t end_block = block_idx + block_count - 1;
    uint32_t start_addr = m_sdcard_spi_high_capacity ? start_block : (start_block * SDCARD_SPI_BLOCK_SIZE);
    uint32_t end_addr = m_sdcard_spi_high_capacity ? end_block : (end_block * SDCARD_SPI_BLOCK_SIZE);

    uint8_t r1 = sdcard_spi_cmd(p_spim, SDCARD_SPI_CMD32, start_addr, NULL, 0);
    if (r1 != 0) {
        print_error("cmd32 failed. r1=0x%02x", r1);
        return -ERROR_CODE_ACK_ERROR;
    }
    r1 = sdcard_spi_cmd(p_spim, SDCARD_SPI_CMD33, end_addr, NULL, 0);
    if (r1 != 0) {
        print_error("cmd33 failed. r1=0x%02x", r1);
        return -ERROR_CODE_ACK_ERROR;
    }
    r1 = sdcard_spi_cmd(p_spim, SDCARD_SPI_CMD38, 0, NULL, 0);
    if (r1 != 0) {
        print_error("cmd38 failed. r1=0x%02x", r1);
        return -ERROR_CODE_ACK_ERROR;
    }
    return sdcard_spi_wait_ready(p_spim, 1000);
}

// @brief 获取SD卡信息
static int32_t drv_sdcard_spi_info_get(sdcard_handle_t p_handle, dev_sdcard_info_t* p_info)
{
    if (!m_sdcard_spi_ready || p_handle == NULL) {
        return -ERROR_CODE_INVALID_STATE;
    }
    if (p_info == NULL) {
        return -ERROR_CODE_INVALID_PARAM;
    }
    htd_memcpy(p_info, &m_sdcard_info, sizeof(dev_sdcard_info_t));
    return 0;
}

// @brief 注册到上层应用中
static int32_t drv_sdcard_spi_register(void)
{
    static const htd_dev_sdcard_t m_sdcard_spi = {
        .p_name = "sdcard.spi",
        .open_handle = drv_sdcard_spi_open,
        .close_handle = drv_sdcard_spi_close,
        .read_handle = drv_sdcard_spi_block_read,
        .write_handle = drv_sdcard_spi_block_write,
        .erase_handle = drv_sdcard_spi_block_erase,
        .info_get_handle = drv_sdcard_spi_info_get,
    };
    return htd_dev_sdcard_register(&m_sdcard_spi);
}
DEVICE_INIT_FUNC_REGISTER(drv_sdcard_spi_register);
#endif
