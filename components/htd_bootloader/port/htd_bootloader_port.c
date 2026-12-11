// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL       4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "boot.port"
#include "htd_bootloader_port.h"
#include "htd_bootloader_config.h"      // ERR_BOOTLOADER_xxx 错误码
#include "htd_device.h"
#include "uECC.h"


//////////////////////////////////////////////////////////////////////
// @brief 生成随机值
//        只有 ECDSA 签名需要随机数, 签名只在 PC 侧(生成固件/测试台)用,
//        设备端不编这段, 也就不会把 htd_rng 驱动拖进 bootloader 镜像。
#if defined(_WIN32)
static int bootloader_rng_generate(uint8_t *dest, unsigned size)
{
    return htd_rng_data_get(dest, size);
}
#endif

// @brief 校验值
uint8_t bootloader_checksum_get(const uint8_t* p_buff, uint16_t buff_len)
{
    uint8_t result;
    htd_crc8_ctx_t crc8_ctx = m_crc8_ctx_def;
    htd_crc8_init(&crc8_ctx);
    result = (uint8_t)htd_crc8_update(&crc8_ctx, p_buff, buff_len);
    htd_crc8_final(&crc8_ctx);
    return result;
}

// @brief 计算 CRC 校验和
uint16_t htd_ymodem_crc16(const uint8_t* p_data, uint32_t data_len)
{
    htd_crc16_ctx_t crc16_ctx = m_crc16_ctx_xmodem_def;
    htd_crc16_init(&crc16_ctx);
    htd_crc16_update(&crc16_ctx, p_data, data_len);
    return htd_crc16_final(&crc16_ctx);
}

// @brief 初始化 sha256;
void* bootloader_sha256_create(void)
{
    htd_sha256_ctx_t* p_ctx = htd_malloc(sizeof(htd_sha256_ctx_t));
    ASSERT(p_ctx);
    htd_sha256_init(p_ctx);
    return p_ctx;
}
// @brief 更新 sha256
void bootloader_sha256_update(void *p_ctx, const uint8_t* p_data, uint32_t data_len)
{
    htd_sha256_update((htd_sha256_ctx_t*)p_ctx, p_data, data_len);
}
// @brief 获取 sha256 结果，同时销毁 p_ctx
void bootloader_sha256_final(void *p_ctx, uint8_t output[32])
{
    htd_sha256_final((htd_sha256_ctx_t*)p_ctx, output);
    htd_free(p_ctx);
}

// @brief 通过私钥 p_skey 对 p_data 数值进行 ECDSA 签名
//        同上: 签名只在 PC 侧用, 设备端固件不做签名(签名由打包工具在 PC 上完成)。
#if defined(_WIN32)
bool bootloader_secp256r1_sign(const uint8_t* p_skey, uint8_t const * p_data, uint32_t data_len, uint8_t* p_out_signa)
{
    uECC_Curve curve = uECC_secp256r1();
    uECC_set_rng(bootloader_rng_generate);
    return (uECC_sign(p_skey, p_data, data_len, p_out_signa, curve) == 1) ? true : false;
}
#endif

// @brief 通过公钥 p_pkey 校验 ECDSA 签名
//        验签是纯计算, 不需要随机数, 所以这里不设 rng。
bool bootloader_secp256r1_verify(uint8_t const *p_pkey, uint8_t const * p_data, uint32_t data_len, uint8_t const *p_signa)
{
    uECC_Curve curve = uECC_secp256r1();
    return (uECC_verify(p_pkey, p_data, data_len, p_signa, curve) == 1) ? true : false;
}

// @brief 获取系统时间
uint32_t bootloader_start_ms_get(void)
{
    return htd_time_ms_get();
}


//////////////////////////////////////////////////////////////////////
// @brief 打开
const bootloader_flash_handle_t* bootloader_flash_handle_get(uint32_t addr)
{
    const htd_mtd_handle_t* p_mtd = htd_dev_mtd_find(addr, 1);
    ASSERT(p_mtd);
    return p_mtd;
}

// @brief 从 flash 中读取数据, 返回读取到的数据长度
int32_t bootloader_flash_read(const bootloader_flash_handle_t* p_flash, uint32_t addr, uint8_t* p_data, uint32_t data_len)
{
    ASSERT(p_flash);
    ASSERT(p_data && data_len > 0);
    int32_t ret = p_flash->read_handle(addr, p_data, data_len);
    ASSERT(((uint32_t)ret) == data_len);
    return ret;
}

// @brief 写数据到flash中，返回写入的数据长度
int32_t bootloader_flash_write(const bootloader_flash_handle_t* p_flash, uint32_t addr, const uint8_t* p_data, uint32_t data_len)
{
    ASSERT(p_flash);
    ASSERT(p_data && data_len > 0);
    int32_t ret = p_flash->write_handle(addr, p_data, data_len);
    ASSERT(((uint32_t)ret) == data_len);
    return ret;
}

// @brief 擦除一页数据, 成功返回0，失败返回对应的错误码
int32_t bootloader_flash_erase(const bootloader_flash_handle_t* p_flash, uint32_t addr, uint32_t size)
{
    uint32_t erase_unit = bootloader_flash_erase_unit_get(p_flash, addr);
    ASSERT(erase_unit);
    // 这个不可以去掉
    if (IS_ERASE_ADDR(addr, erase_unit) == false) {
        return ERR_BOOTLOADER_INVALID_ADDR;
    }
    
    size = ALIGN_UP(size, erase_unit);
    int32_t ret = p_flash->erase_handle(addr, size);
    ASSERT(ret >= 0);
    return (ret < 0) ? ret : 0;
}

// @brief 获取擦除单位
uint32_t bootloader_flash_erase_unit_get(const bootloader_flash_handle_t* p_flash, uint32_t addr)
{
    ASSERT(p_flash);
    return htd_dev_mtd_erase_unit_get((const htd_mtd_handle_t*)p_flash, addr);
}


// @brief 获取配置分区地址
bool bootloader_config_addr_info_get(uint32_t* start_addr, uint32_t *end_addr)
{
#if defined(HTD_BOOTLOADER_USE_PARTITION)
    htd_partition_item_t partition;
    int32_t ret = htd_partition_get(&partition, "bootloader_data", HTD_PARTITION_TYPE_DATA, PARTITION_SUBTYPE_DATA_FLASH_VAR);
    ASSERT(ret == PARTITION_ERR_SUCCESS);
    if (start_addr) {
        *start_addr = partition.address;
    }
    if (end_addr) {
        *end_addr = partition.address + partition.size;
    }
    return true;
#else
    return false;
#endif
}

// @brief 获取程序地址
bool bootloader_bankA_addr_get(uint32_t* start_addr, uint32_t *size)
{
#if defined(HTD_BOOTLOADER_USE_PARTITION)
    htd_partition_item_t partition;
    int32_t ret = htd_partition_get(&partition, "app", HTD_PARTITION_TYPE_CODE, PARTITION_SUBTYPE_CODE_APP);
    ASSERT(ret == PARTITION_ERR_SUCCESS);
    if (start_addr) {
        *start_addr = partition.address;
    }
    if (size) {
        *size = partition.size;
    }
    return true;
#else
    return false;
#endif
}

// @brief 获取程序升级区地址
bool bootloader_bankB_addr_get(uint32_t* start_addr, uint32_t *size)
{
#if defined(HTD_BOOTLOADER_USE_PARTITION)
    htd_partition_item_t partition;
    int32_t ret = htd_partition_get(&partition, "app_ota", HTD_PARTITION_TYPE_CODE, PARTITION_SUBTYPE_CODE_APP_OTA);
    ASSERT(ret == PARTITION_ERR_SUCCESS);
    if (start_addr) {
        *start_addr = partition.address;
    }
    if (size) {
        *size = partition.size;
    }
    return true;
#else
    return false;
#endif
}



//////////////////////////////////////////////////////////////////////
#if defined(HTD_BOOTLOADER_SUPPORT_SERIAL)
// @brief 打开串口
bootloader_serial_t bootloader_serial_open(void)
{
    // 波特率探测，探测不到返回NULL
    print_warning("open serial. name=%s(%d)", HTD_BOOTLOADER_SERIAL_NAME, HTD_BOOTLOADER_SERIAL_BAUDRATE);
    static const htd_serial_param_t param = HTD_SERIAL_CONFIG_DEF(HTD_BOOTLOADER_SERIAL_TX_PINNUM, HTD_BOOTLOADER_SERIAL_RX_PINNUM, HTD_BOOTLOADER_SERIAL_BAUDRATE, NULL);
    return htd_serial_open(HTD_BOOTLOADER_SERIAL_NAME, &param);
}

// @brief 读取串口数据
int32_t bootloader_serial_read(bootloader_serial_t p_handle, uint8_t* p_data, uint32_t data_len, uint32_t timeout_ms)
{
    return htd_serial_read((htd_serial_handle_t*)p_handle, p_data, data_len, timeout_ms);
}

// @brief 发送串口数据
int32_t bootloader_serial_write(bootloader_serial_t p_handle, const uint8_t* p_data, uint32_t data_len)
{
    return htd_serial_write((htd_serial_handle_t*)p_handle, p_data, data_len);
}

// @brief 关闭串口
void bootloader_serial_close(bootloader_serial_t p_handle)
{
    htd_serial_close(p_handle);
}
#endif

