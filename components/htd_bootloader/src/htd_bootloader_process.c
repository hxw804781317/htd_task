// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL       4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "boot"
#include "htd_bootloader_process.h"
#include "htd_bootloader_overwrite_swap.h"
#include "htd_bootloader_decompress.h"


//////////////////////////////////////////////////////////////////////
#if !defined(HTD_BOOTLOADER_MINI)
static const uint8_t m_bootloader_public_key[] = HTD_BOOTLOADER_SECP256R1_PUBLIC_KEY;
#endif
static bootloader_env_t m_bootloader_env_info = {
    .init_flag = 0,
    .bankA_addr = HTD_BOOTLOADER_BANKA_ADDR,
    .bankA_size = HTD_BOOTLOADER_BANKA_SIZE,
    .bankB_addr = HTD_BOOTLOADER_BANKB_ADDR,
    .bankB_size = HTD_BOOTLOADER_BANKB_SIZE,
};

// @brief 初始化环境
static void htd_bootloader_env_init(void)
{
    if (m_bootloader_env_info.init_flag == 0) {
        uint32_t start_addr, size;
        if (bootloader_bankA_addr_get(&start_addr, &size)) {
            m_bootloader_env_info.bankA_addr = start_addr;
            m_bootloader_env_info.bankA_size = size;
        }
        if (bootloader_bankB_addr_get(&start_addr, &size)) {
            m_bootloader_env_info.bankB_addr = start_addr;
            m_bootloader_env_info.bankB_size = size;
        }
        m_bootloader_env_info.init_flag = 0x3344A55A;
    }
}

// @brief 获取环境信息
bootloader_env_t* htd_bootloader_env_info_get(void)
{
    htd_bootloader_env_init();
    return &m_bootloader_env_info;
}


//////////////////////////////////////////////////////////////////////
// @brief 销毁 boot 对象
static void bootloader_object_destroy(bootloader_object_t* p_object)
{
    if (p_object) {
        htd_free(p_object);
    }
}

// @brief 地址检测
bool bootloader_bank_addr_check(const bootloader_flash_handle_t* p_flash, uint32_t addr, uint32_t size)
{
    uint32_t erase_unit = bootloader_flash_erase_unit_get(p_flash, addr);
    if (!IS_POWER_OF_TWO(erase_unit)) {
        return false;
    }
    if (!IS_ERASE_ADDR(addr, erase_unit)) {
        return false;
    }
    return true;
}

#if !defined(HTD_BOOTLOADER_MINI)
// @brief 检测擦除单位是否一致
static bool bootloader_assert_erase_unit_is_consistent(const bootloader_flash_handle_t* p_flash, uint32_t addr, uint32_t size)
{
    uint32_t erase_unit = bootloader_flash_erase_unit_get(p_flash, addr);
    do {
        addr += erase_unit;
        size -= erase_unit;
        if (size <= erase_unit) {
            break;
        }
        if (erase_unit != bootloader_flash_erase_unit_get(p_flash, addr)) {
            return false;
        }
    } while (1);
    return true;
}
#endif /*!defined(HTD_BOOTLOADER_MINI)*/

// @brief 计算交换单位
uint32_t bootloader_swap_unit_get(void)
{
    bootloader_env_t* p_env = htd_bootloader_env_info_get();
    const bootloader_flash_handle_t* p_flash = bootloader_flash_handle_get(p_env->bankB_addr);
    uint32_t erase_unit2 = bootloader_flash_erase_unit_get(p_flash, p_env->bankB_addr);

    uint32_t offset = 0;
    uint32_t erase_unit;
    uint32_t erase_unit_max = 0;
    uint32_t erase_unit_min = 0xffffffff;
    p_flash = bootloader_flash_handle_get(p_env->bankA_addr);
    while (offset < p_env->bankA_size) {
        erase_unit = bootloader_flash_erase_unit_get(p_flash, p_env->bankA_addr + offset);
        if (erase_unit > erase_unit_max) {
            erase_unit_max = erase_unit;
        }
        if (erase_unit < erase_unit_min) {
            erase_unit_min = erase_unit;
        }
        offset += erase_unit;
        if ((erase_unit % erase_unit2) != 0) {
            // 主分区每个擦除单位都必须能被备份区的擦除单位整除
            print_error("erase_unit=0x%08x, erase_unit2=0x%08x", erase_unit, erase_unit2);
            ASSERT(0);
        } 
    }
    return erase_unit_max;
}

// @brief 初始化boot对象
static bootloader_object_t* bootloader_object_create(void)
{
    bootloader_object_t *p_object = htd_malloc(sizeof(bootloader_object_t));
    ASSERT(p_object);
    htd_memset(p_object, 0, sizeof(bootloader_object_t));

    // 初始化配置信息
    if (!bootloader_config_init()) {
        print_error("boot config init failed.");
        htd_free(p_object);
        ASSERT(0);
        return NULL;
    }

    bootloader_env_t* p_env = htd_bootloader_env_info_get();
    p_object->fwB_download_addr = 0xffffffff;
    p_object->p_flash_fwA = bootloader_flash_handle_get(p_env->bankA_addr);
    p_object->p_flash_fwB = bootloader_flash_handle_get(p_env->bankB_addr);
    p_object->p_env = p_env;

    ASSERT(bootloader_bank_addr_check(p_object->p_flash_fwA, p_env->bankA_addr, p_env->bankA_size));
    ASSERT(bootloader_bank_addr_check(p_object->p_flash_fwB, p_env->bankB_addr, p_env->bankB_size));
#if defined(HTD_BOOTLOADER_OVERWRITE_SWAP)
    // 备份区的擦除地址必须一致
    ASSERT(bootloader_assert_erase_unit_is_consistent(p_object->p_flash_fwB, p_env->bankB_addr, p_env->bankB_size));
    p_object->fwB_offset = bootloader_swap_unit_get();
#endif

    // 提取信息
    bootloader_header_t image_hdr;
    htd_memset(&image_hdr, 0xff, sizeof(bootloader_header_t));
    int32_t ret = bootloader_flash_read(p_object->p_flash_fwA, p_env->bankA_addr, (uint8_t*)&image_hdr, sizeof(bootloader_header_t));
    if (ret == sizeof(bootloader_header_t) && image_hdr.magic == HTD_BOOTLOADER_MAGIC) {
        p_object->version = (image_hdr.ver_major<<24)|(image_hdr.ver_minor<<16)|(image_hdr.ver_revision<<8)|image_hdr.ver_reserve;
        p_object->fwA_size = image_hdr.fw_size;
        p_object->image_hdr_len = image_hdr.fw_hdr_size;
    }
    print_debug("slotA addr=0x%08x, slotB addr=0x%08x", p_env->bankA_addr, p_env->bankB_addr);
    print_debug("fw_size=0x%08x", image_hdr.fw_size);
    return p_object;
}

#if !defined(HTD_BOOTLOADER_MINI)
// @brief 固件验证
static bool bootloader_image_fw_verify(bootloader_object_t* p_object, bootloader_header_t* p_hdr, const bootloader_flash_handle_t* p_flash, uint32_t image_addr, uint32_t image_size)
{
    uint32_t verify_skip = HTD_BOOTLOADER_VERIFY_SKIP;
    if (p_hdr->fw_size < sizeof(bootloader_header_t) || p_hdr->fw_size > image_size) {
        print_error("fw_size out of range. fw_size=%u, image_size=%u", p_hdr->fw_size, image_size);
        return false;
    }
    // 计算哈希值
    uint32_t payload_addr = image_addr + verify_skip;
    uint32_t payload_len = p_hdr->fw_size - verify_skip;
    print_debug("image_addr=0x%08x, payload=0x%08x, payload_len=0x%08x, fw_size=%u", image_addr, payload_addr, payload_len, p_hdr->fw_size);

    uint32_t read_len;
    uint32_t data_len = sizeof(p_object->swap_data);
    void *p_sha256_ctx = bootloader_sha256_create();
    while (payload_len) {
        if (payload_len < data_len) {
            data_len = payload_len;
        }
        read_len = bootloader_flash_read(p_flash, payload_addr, p_object->swap_data, data_len);
        ASSERT(read_len == data_len);
        bootloader_sha256_update(p_sha256_ctx, p_object->swap_data, read_len);
        payload_len -= data_len;
        payload_addr += data_len;
    }
    bootloader_sha256_final(p_sha256_ctx, p_object->swap_data);
    // ecdsa 签名验证
    return bootloader_secp256r1_verify(m_bootloader_public_key, p_object->swap_data, 32, p_hdr->verify_code);
}

// @brief 查找下载地址
static uint32_t bootloader_slotB_find_download_addr(bootloader_object_t *p_object)
{
    // 全量升级放在 slotB_addr 后面偏移一个单位
    bootloader_header_t image_hdr;
    bootloader_env_t* p_env = p_object->p_env;
    htd_memset(&image_hdr, 0xff, sizeof(bootloader_header_t));
    if (bootloader_config_update_type_get() == BOOTLOADER_UPDATE_TYPE_FULL) {
        bootloader_flash_read(p_object->p_flash_fwB, p_env->bankB_addr + p_object->fwB_offset, (uint8_t*)&image_hdr, sizeof(bootloader_header_t));
        if (image_hdr.magic == HTD_BOOTLOADER_MAGIC) {
            return p_env->bankB_addr + p_object->fwB_offset;
        }
        return 0xffffffff;
    }
    
    // 其他的升级方式放在最后面
    uint32_t erase_unit;
    uint32_t offset = p_env->bankB_size;
    while (offset) {
        erase_unit = bootloader_flash_erase_unit_get(p_object->p_flash_fwB, p_env->bankB_addr+offset-1);
        offset -= erase_unit;
        htd_memset(&image_hdr, 0xff, sizeof(bootloader_header_t));
        bootloader_flash_read(p_object->p_flash_fwB, p_env->bankB_addr + offset, (uint8_t*)&image_hdr, sizeof(bootloader_header_t));
        if (image_hdr.magic == HTD_BOOTLOADER_MAGIC) {
            return p_env->bankB_addr + offset;
        }
    }
    return 0xffffffff;
}

// @brief 校验 A 区固件是否正确
static bool bootloader_slotA_image_check(bootloader_object_t *p_object)
{
    bootloader_header_t image_hdr;
    bootloader_env_t* p_env = p_object->p_env;
    htd_memset(&image_hdr, 0xff, sizeof(bootloader_header_t));
    bootloader_flash_read(p_object->p_flash_fwA, p_env->bankA_addr, (uint8_t*)&image_hdr, sizeof(bootloader_header_t));
    if (image_hdr.magic != HTD_BOOTLOADER_MAGIC || image_hdr.fw_size > p_env->bankA_size) {
        return false;
    }
    
    // 固件验证
    if (!bootloader_image_fw_verify(p_object, &image_hdr, p_object->p_flash_fwA, p_env->bankA_addr, p_env->bankA_size)) {
        print_error("imageA verify failed. bankA_addr=0x%08x", p_env->bankA_addr);
        return false;
    }
    
    p_object->version = (image_hdr.ver_major<<24)|(image_hdr.ver_minor<<16)|(image_hdr.ver_revision<<8)|image_hdr.ver_reserve;
    p_object->fwA_size = image_hdr.fw_size;
    p_object->image_hdr_len = image_hdr.fw_hdr_size;
    return true;
}

// @brief 校验 B 区固件是否正确，版本号必须大于A区的版本号才会返回真
static bool bootloader_slotB_image_check(bootloader_object_t *p_object)
{
    bootloader_env_t* p_env = p_object->p_env;
    if (p_object->fwB_download_addr < p_env->bankB_addr || 
        p_object->fwB_download_addr >= p_env->bankB_addr + p_env->bankB_size) {
        return false;
    }
    
    bootloader_header_t image_hdr;
    bootloader_flash_read(p_object->p_flash_fwB, p_object->fwB_download_addr, (uint8_t*)&image_hdr, sizeof(bootloader_header_t));
    if (image_hdr.magic != HTD_BOOTLOADER_MAGIC || image_hdr.fw_size > p_env->bankB_size) {
        return false;
    }
    // the image also has to fit behind the download address, otherwise the swap
    // writes past the end of bank B
    if ((image_hdr.fw_size + (p_object->fwB_download_addr - p_env->bankB_addr)) > p_env->bankB_size) {
        print_error("image does not fit bank B. fw_size=%u, download=0x%08x", image_hdr.fw_size, p_object->fwB_download_addr);
        return false;
    }
    print_debug("fw download addr: 0x%08x", p_object->fwB_download_addr);
    
    // 固件验证
    if (!bootloader_image_fw_verify(p_object, &image_hdr, p_object->p_flash_fwB, p_object->fwB_download_addr,
                                    p_env->bankB_size - (p_object->fwB_download_addr - p_env->bankB_addr))) {
        print_error("image verify failed. fwb_download_addr=0x%08x", p_object->fwB_download_addr);
        return false;
    }
    p_object->fwB_size = image_hdr.fw_size;
    
    // 版本号, 只有大于才升级
    uint32_t ver = (image_hdr.ver_major<<24)|(image_hdr.ver_minor<<16)|(image_hdr.ver_revision<<8)|image_hdr.ver_reserve;
    if (ver <= p_object->version) {
        print_error("version check failed. ver=0x%08x->0x%08x", p_object->version, ver);
        return false;
    }
    print_warning("update version: 0x%08x->0x%08x. update_type=%d", p_object->version, ver, image_hdr.update_type);
    
    // 设置升级方式
    bootloader_config_update_type_set(image_hdr.update_type);
    return true;
}

// @brief 交换状态下重置固件信息
static bool bootloader_image_info_reset_in_swap(bootloader_object_t *p_object)
{
    // 交换状态下，A 区头部信息已经存储在 B 区
    bootloader_header_t image_hdr;
    bootloader_env_t* p_env = p_object->p_env;
    bootloader_flash_read(p_object->p_flash_fwB, p_env->bankB_addr, (uint8_t*)&image_hdr, sizeof(bootloader_header_t));
    if (image_hdr.magic != HTD_BOOTLOADER_MAGIC) {
        return false;
    }
    p_object->version = (image_hdr.ver_major<<24)|(image_hdr.ver_minor<<16)|(image_hdr.ver_revision<<8)|image_hdr.ver_reserve;
    p_object->fwA_size = image_hdr.fw_size;
    p_object->image_hdr_len = image_hdr.fw_hdr_size;
    // B 区头部信息已经存储在 A 区，或者在原有位置
    bootloader_flash_read(p_object->p_flash_fwA, p_env->bankA_addr, (uint8_t*)&image_hdr, sizeof(bootloader_header_t));
    if (image_hdr.magic != HTD_BOOTLOADER_MAGIC) {
        bootloader_flash_read(p_object->p_flash_fwB, p_env->bankB_addr+p_object->fwB_offset, (uint8_t*)&image_hdr, sizeof(bootloader_header_t));
        if (image_hdr.magic != HTD_BOOTLOADER_MAGIC) {
            return false;
        }
    }
    p_object->fwB_size = image_hdr.fw_size;
    return true;
}

// @brief 回滚状态下重置固件信息
bool bootloader_image_info_reset_in_rollback(bootloader_object_t *p_object)
{
    // 回滚状态下，A/B 区头部信息存储在 B 区
    bootloader_header_t image_hdr;
    bootloader_env_t* p_env = p_object->p_env;
    bootloader_flash_read(p_object->p_flash_fwB, p_env->bankB_addr, (uint8_t*)&image_hdr, sizeof(bootloader_header_t));
    if (image_hdr.magic != HTD_BOOTLOADER_MAGIC) {
        return false;
    }
    // 固件验证
    if (!bootloader_image_fw_verify(p_object, &image_hdr, p_object->p_flash_fwB, p_env->bankB_addr, p_env->bankB_size)) {
        print_error("image verify failed. bankB_addr=0x%08x", p_env->bankB_addr);
        return false;
    }
    
    p_object->fwA_size = image_hdr.fw_size;
    p_object->fwB_size = image_hdr.fw_size;
    p_object->image_hdr_len = image_hdr.fw_hdr_size;
    p_object->version = (image_hdr.ver_major<<24)|(image_hdr.ver_minor<<16)|(image_hdr.ver_revision<<8)|image_hdr.ver_reserve;
    return true;
}

// @brief 固件下载完成处理方式
static void bootloader_image_download_finish_opt(bootloader_object_t *p_object)
{
    p_object->fwB_download_addr = bootloader_slotB_find_download_addr(p_object);
    if (!bootloader_slotB_image_check(p_object)) {
        print_error("ImageB check failed.");
        return;
    }
    print_warning("ImageB check succuss. start swap. fwB_size=%u", p_object->fwB_size);
    
    // 全量升级
    bootloader_update_type_t update_type = bootloader_config_update_type_get();
    if (update_type == BOOTLOADER_UPDATE_TYPE_FULL) {
        bootloader_overwrite(p_object);
        return;
    } 

    // 压缩升级
#if defined(HTD_BOOTLOADER_SUPPORT_COMPRESS_QUICKLZ) || defined(HTD_BOOTLOADER_SUPPORT_COMPRESS_FASTLZ)
    if (update_type == BOOTLOADER_UPDATE_TYPE_COMPRESS_QUICKLZ ||
        update_type == BOOTLOADER_UPDATE_TYPE_COMPRESS_FASTLZ) {
        // 解压
        bootloader_config_offset_state_set(0, BOOTLOADER_STATE_DECOMPRESS); 
        bootloader_decompress(p_object);
        // 交换
        bootloader_config_update_type_set(BOOTLOADER_UPDATE_TYPE_FULL);
        bootloader_config_offset_state_set(0, BOOTLOADER_STATE_DOWNLOAD_FINISH); 
        if (bootloader_slotB_image_check(p_object)) {
            bootloader_overwrite(p_object);
        } else {
            print_error("ImageB check failed.");
        }
        return;
    } 
#endif 

    bootloader_config_offset_state_set(0, BOOTLOADER_STATE_IMAGE_OK);
    return;
}
#endif /*!defined(HTD_BOOTLOADER_MINI)*/

//////////////////////////////////////////////////////////////////////
#if defined(HTD_BOOTLOADER_MINI)
#if !defined(HTD_BOOTLOADER_OVERWRITE_COPY)
#error "HTD_BOOTLOADER_MINI must be used with HTD_BOOTLOADER_OVERWRITE_COPY"
#endif

// @brief crc32(多项式 0xEDB88320, 初值 0xffffffff, 结果取反), 与 zlib.crc32 等常见实现一致
static uint32_t bootloader_crc32_calc(uint32_t crc, const uint8_t* p_data, uint32_t data_len)
{
    uint32_t i, bit;
    for (i = 0; i < data_len; i++) {
        crc ^= p_data[i];
        for (bit = 0; bit < 8; bit++) {
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
    }
    return crc;
}

// @brief 取头部版本号
static uint32_t bootloader_hdr_version_get(const bootloader_header_t* p_hdr)
{
    return ((uint32_t)p_hdr->ver_major << 24) | ((uint32_t)p_hdr->ver_minor << 16) |
           ((uint32_t)p_hdr->ver_revision << 8) | p_hdr->ver_reserve;
}

// @brief 极简校验: 只看魔数/长度/crc32; crc32 参考值就是头部的 crc32 字段
static bool bootloader_mini_image_check(bootloader_object_t* p_object, const bootloader_flash_handle_t* p_flash,
                                        uint32_t image_addr, uint32_t image_size, bootloader_header_t* p_hdr)
{
    uint32_t crc, addr, len, data_len;

    htd_memset(p_hdr, 0xff, sizeof(bootloader_header_t));
    bootloader_flash_read(p_flash, image_addr, (uint8_t*)p_hdr, sizeof(bootloader_header_t));
    if (p_hdr->magic != HTD_BOOTLOADER_MAGIC) {
        return false;
    }
    if (p_hdr->fw_size < sizeof(bootloader_header_t) || p_hdr->fw_size > image_size) {
        print_error("fw_size out of range. fw_size=%u, image_size=%u", p_hdr->fw_size, image_size);
        return false;
    }

    // 覆盖范围与签名版一致: [fw_size 字段起始, fw_size), 头部自己(含 crc32 字段)不参与
    addr = image_addr + HTD_BOOTLOADER_VERIFY_SKIP;
    len = p_hdr->fw_size - HTD_BOOTLOADER_VERIFY_SKIP;
    crc = 0xffffffffu;
    while (len) {
        data_len = (len < sizeof(p_object->swap_data)) ? len : sizeof(p_object->swap_data);
        ASSERT(bootloader_flash_read(p_flash, addr, p_object->swap_data, data_len) == (int32_t)data_len);
        crc = bootloader_crc32_calc(crc, p_object->swap_data, data_len);
        addr += data_len;
        len -= data_len;
    }
    crc = ~crc;
    if (crc != p_hdr->crc32) {
        print_error("crc32 check failed. addr=0x%08x, crc=0x%08x, expect=0x%08x", image_addr, crc, p_hdr->crc32);
        return false;
    }
    return true;
}

// @brief 极简 boot 主流程: B 版本新(或 A 已坏)就整块拷到 A, 再校验 A 的 crc32 并跳转
static bool bootloader_mini_process(uint32_t* program_addr)
{
    bootloader_header_t hdrA, hdrB;
    bootloader_object_t* p_object = bootloader_object_create();
    ASSERT(p_object);
    bootloader_env_t* p_env = p_object->p_env;
    bool ret = false;

    // 先校验 A 区(跳转前本来就要做), 顺带拿到它的版本号
    bool a_ok = bootloader_mini_image_check(p_object, p_object->p_flash_fwA, p_env->bankA_addr, p_env->bankA_size, &hdrA);
    uint32_t verA = (hdrA.magic == HTD_BOOTLOADER_MAGIC) ? bootloader_hdr_version_get(&hdrA) : 0;

    // B 区先只读头部, 升级时才去算它的 crc32
    htd_memset(&hdrB, 0xff, sizeof(hdrB));
    bootloader_flash_read(p_object->p_flash_fwB, p_env->bankB_addr, (uint8_t*)&hdrB, sizeof(hdrB));
    uint32_t verB = (hdrB.magic == HTD_BOOTLOADER_MAGIC) ? bootloader_hdr_version_get(&hdrB) : 0;

    // A 区无效(空片/校验不过) 或 B 区版本更新 -> 整块拷到 A 区
    // A 区无效也算, 这样"拷贝到一半掉电"下次启动会自动重拷一遍
    if (hdrB.magic == HTD_BOOTLOADER_MAGIC && (!a_ok || verB > verA)) {
        if (bootloader_mini_image_check(p_object, p_object->p_flash_fwB, p_env->bankB_addr, p_env->bankB_size, &hdrB)) {
            print_warning("copy B->A. version=0x%08x->0x%08x", verA, verB);
            p_object->fwA_size = (hdrA.magic == HTD_BOOTLOADER_MAGIC) ? hdrA.fw_size : 0;
            p_object->fwB_size = hdrB.fw_size;
            p_object->fwB_download_addr = p_env->bankB_addr;
            // 覆盖流程只在这两种状态下动手, 极简模式不做进度恢复, 统一从 0 开始
            bootloader_config_offset_state_set(0, BOOTLOADER_STATE_DOWNLOAD_FINISH);
            bootloader_overwrite(p_object);
            // 拷完重新校验 A 区
            a_ok = bootloader_mini_image_check(p_object, p_object->p_flash_fwA, p_env->bankA_addr, p_env->bankA_size, &hdrA);
        } else {
            print_error("imageB check failed. keep running bankA");
        }
    } else {
        print_debug("no update. imageA_ok=%d, verA=0x%08x, verB=0x%08x", a_ok, verA, verB);
    }

    if (a_ok) {
        if (program_addr) {
            *program_addr = p_env->bankA_addr + hdrA.fw_hdr_size;
        }
        print_warning("imageA ok. version=0x%08x", bootloader_hdr_version_get(&hdrA));
        ret = true;
    } else {
        print_error("imageA check failed.");
    }

    bootloader_object_destroy(p_object);
    return ret;
}
#endif /*defined(HTD_BOOTLOADER_MINI)*/

// @brief boot 主流程
bool htd_bootloader_process(uint32_t* program_addr)
{
#if defined(HTD_BOOTLOADER_MINI)
    // 极简模式: 只有 crc32 校验 + copy 升级, 不走状态机
    return bootloader_mini_process(program_addr);
#else
    bootloader_object_t *p_object = bootloader_object_create();
    ASSERT(p_object);

    // 判断是否要升级
    bool ret = false;
    bool is_verify = true;
    bootloader_state_t bootloader_state = bootloader_config_state_get();
    print_warning("bootloader_state=%d", bootloader_state);
    switch (bootloader_state) {
        case BOOTLOADER_STATE_DOWNLOAD_FINISH: {
            ret = true;
            bootloader_image_download_finish_opt(p_object);
            break;
        }
        case BOOTLOADER_STATE_DECOMPRESS: {
            // 继续解压
            if (bootloader_decompress(p_object)) {
                // 处理交换覆盖
                bootloader_config_update_type_set(BOOTLOADER_UPDATE_TYPE_FULL);
                bootloader_config_offset_state_set(0, BOOTLOADER_STATE_DOWNLOAD_FINISH); 
                bootloader_image_download_finish_opt(p_object);
                ret = true;
            }
            break;
        }
        case BOOTLOADER_STATE_SWAP:
        case BOOTLOADER_STATE_SWAP_A2B: {
            // 提取 A/B 两区固件信息
            if (bootloader_image_info_reset_in_swap(p_object)) {
                // 继续交换
                bootloader_overwrite(p_object);
                ret = true;
            }
            break;
        }
    #if defined(HTD_BOOTLOADER_OVERWRITE_SWAP)
        case BOOTLOADER_STATE_ROLLBACK: {
            // 提取 A/B 两区固件信息
            if (bootloader_image_info_reset_in_rollback(p_object)) {
                // 继续回滚
                bootloader_rollback(p_object);
                ret = true;
            }
            break;
        }
        case BOOTLOADER_STATE_IMAGE_ERROR: {
            // 应用层没有重置为 OK，说明新的固件有问题
            if (bootloader_config_offset_get() > 5) {
                // 提取 A/B 两区固件信息
                if (bootloader_image_info_reset_in_rollback(p_object)) {
                    // 回滚
                    bootloader_rollback(p_object);
                    ret = true;
                }
            } else {
                ret = true;
            }
            break;
        }
    #endif
        default : {
            is_verify = false;
            ret = true;
            break;
        }
    }
    
    if (ret) {
        if (bootloader_slotA_image_check(p_object)) {
            print_warning("imageA check success. version=0x%08x", p_object->version);
            if (program_addr) {
                print_debug("bankA_addr=0x%08x, image_hdr_len=%d", p_object->p_env->bankA_addr, p_object->image_hdr_len);
                *program_addr = p_object->p_env->bankA_addr + p_object->image_hdr_len;
            }
            // 写入固件错误标记，程序运行起来后，写入 OK 标记
            if (is_verify) {
            #if defined(HTD_BOOTLOADER_OVERWRITE_SWAP)
                bootloader_state = (bootloader_config_state_get() == BOOTLOADER_STATE_ROLLBACK_FINISH) ? BOOTLOADER_STATE_IMAGE_OK : BOOTLOADER_STATE_IMAGE_ERROR;
            #else
                bootloader_state = BOOTLOADER_STATE_IMAGE_OK;
            #endif
                bootloader_config_offset_state_set(bootloader_config_offset_get() + 1, bootloader_state);
            }
        } else {
            print_warning("imageA check failed. fwA_size=%u", p_object->fwA_size);
            ret = false;
        }
    } else {
        print_error("bootloader_state=%d", bootloader_state);
    }
    
    bootloader_object_destroy(p_object);
    return ret;
#endif /*defined(HTD_BOOTLOADER_MINI)*/
}

// @brief 获取全量升级下载地址
uint32_t htd_bootloader_full_download_addr_get(void)
{
    bootloader_env_t* p_env = htd_bootloader_env_info_get();
#if defined(HTD_BOOTLOADER_OVERWRITE_SWAP)
    uint32_t offset = bootloader_swap_unit_get();
    return p_env->bankB_addr + offset;
#else
    return p_env->bankB_addr;
#endif
}

// @brief 获取压缩升级下载地址
uint32_t htd_bootloader_lz_download_addr_get(uint32_t filesize)
{
    bootloader_env_t* p_env = htd_bootloader_env_info_get();
    // 其他的升级方式放在最后面
    uint32_t erase_unit;
    uint32_t offset = p_env->bankB_size;
    const bootloader_flash_handle_t* p_flash = bootloader_flash_handle_get(p_env->bankB_addr);
    while (offset) {
        erase_unit = bootloader_flash_erase_unit_get(p_flash, p_env->bankB_addr+offset-1);
        offset -= erase_unit;
        if (filesize <= erase_unit) {
            return p_env->bankB_addr + offset;
        }
        filesize -= erase_unit;
    }
    return p_env->bankB_addr;
}















//////////////////////////////////////////////////////////////////////
#if defined(HTD_CONSOLE_ENABLE) && defined(DEBUG_LVL) && (defined(_WIN32))
#include "htd_components.h"
#include "quicklz.h"
#include "fastlz.h"

// @brief 验证签名
static bool bootloader_image_ecdsa_sign(const uint8_t* p_data, uint32_t data_len, uint8_t* sign_code)
{
    const static uint8_t m_bootloader_private_key[] = HTD_BOOTLOADER_SECP256R1_PRIVATE_KEY;
    return bootloader_secp256r1_sign(m_bootloader_private_key, p_data, data_len, sign_code);
}

// @brief quicklz 压缩
static uint8_t* bootloader_compress_quicklz(const uint8_t* p_data, uint32_t data_len, uint32_t* out_len)
{
    uint32_t compress_len;
    uint8_t* p_out = (uint8_t*)htd_malloc(data_len);
    ASSERT(p_out);
    htd_memset(p_out, 0, data_len);

    qlz_state_compress *state_compress = (qlz_state_compress*)htd_malloc(sizeof(qlz_state_compress));
    ASSERT(state_compress);
    htd_memset(state_compress, 0, sizeof(qlz_state_compress));

    print_debug("[qlz]compress start : ");
    uint32_t data_size = data_len;
    char* p_ptr = (char*)p_out;
    uint32_t block_size = BOOT_DECOMPRESS_BUFFER_SIZE;
    while (data_size) {
        if (data_size < block_size) {
            block_size = data_size;
        } 
        // 压缩数据
        compress_len = qlz_compress(p_data, (char*)(p_ptr+sizeof(uint32_t)), block_size, state_compress);
        p_data += block_size;
        data_size -= block_size;
        // 保存数据长度
        htd_memcpy(p_ptr, &compress_len, sizeof(uint32_t));
        p_ptr += compress_len + sizeof(uint32_t);
    }
    compress_len = p_ptr - p_out;
    print_debug("[qlz]compressed %d bytes into %d bytes, compression ratio is %d%!", data_len, compress_len, (compress_len * 100) / data_len);
    htd_free(state_compress);

    if (out_len) {
        *out_len = compress_len;
    }
    return p_out;
}

// @brief fastlz 压缩
static uint8_t* bootloader_compress_fastlz(const uint8_t* p_data, uint32_t data_len, uint32_t* out_len)
{
    uint32_t compress_len;
    uint8_t* p_out = (uint8_t*)htd_malloc(data_len);
    ASSERT(p_out);
    htd_memset(p_out, 0, data_len);

    print_debug("[flz]compress start: ");
    uint32_t data_size = data_len;
    char* p_ptr = (char*)p_out;
    uint32_t block_size = BOOT_DECOMPRESS_BUFFER_SIZE;
    while (data_size) {
        if (data_size < block_size) {
            block_size = data_size;
        } 
        // 压缩数据
        compress_len = fastlz_compress_level(1, p_data, block_size, p_ptr+sizeof(uint32_t));
        p_data += block_size;
        data_size -= block_size;
        // 保存数据长度
        htd_memcpy(p_ptr, &compress_len, sizeof(uint32_t));
        p_ptr += compress_len + sizeof(uint32_t);
    }
    compress_len = p_ptr - p_out;
    print_debug("[qlz]compressed %d bytes into %d bytes, compression ratio is %d%!", data_len, compress_len, (compress_len * 100) / data_len);
    
    if (out_len) {
        *out_len = compress_len;
    }
    return p_out;
}

// @brief 生成完整压缩升级固件
void htd_bootloader_fw_compress_make(bootloader_update_type_t update_type)
{
    uint32_t temp;
    bootloader_firmware_header_t *fw_head;
    // HTD_BOOTLOADER_SLOT_A_ADDR 这里写版本A，数据内容全为A
    uint32_t fw_size = 32*1024 + 3;
    bootloader_env_t* p_env = htd_bootloader_env_info_get();
    const bootloader_flash_handle_t* p_flash = bootloader_flash_handle_get(p_env->bankA_addr);
    uint8_t* p_fw_data = htd_malloc(fw_size + sizeof(bootloader_firmware_header_t));
    ASSERT(p_fw_data);
    fw_head = (bootloader_firmware_header_t*)p_fw_data;
    p_fw_data += sizeof(bootloader_firmware_header_t);
    htd_memset(p_fw_data, 'A', fw_size);
    // 写入头部数据
    htd_memset(fw_head, 0, sizeof(bootloader_firmware_header_t));
    fw_head->head.magic = HTD_BOOTLOADER_MAGIC;
    fw_head->head.fw_hdr_size = sizeof(bootloader_firmware_header_t);
    fw_head->head.update_type = BOOTLOADER_UPDATE_TYPE_FULL;
    fw_head->head.fw_size = fw_size + sizeof(bootloader_firmware_header_t);
    fw_head->head.ver_major = 1;
    // 计算固件 sha256
    uint8_t sha256_data[32];
    void* p_ctx = bootloader_sha256_create();
    temp = HTD_BOOTLOADER_VERIFY_SKIP;
    bootloader_sha256_update(p_ctx, ((uint8_t*)fw_head) + temp, sizeof(bootloader_firmware_header_t) - temp);
    bootloader_sha256_update(p_ctx, p_fw_data, fw_size);
    bootloader_sha256_final(p_ctx, sha256_data);
    // 填写签名验证码
    bootloader_image_ecdsa_sign(sha256_data, sizeof(sha256_data), fw_head->head.verify_code);
    // 写入
    bootloader_flash_erase(p_flash, p_env->bankA_addr, fw_size+4096);
    bootloader_flash_write(p_flash, p_env->bankA_addr, (uint8_t*)fw_head, sizeof(bootloader_firmware_header_t)+fw_size);
    htd_free(fw_head);
    print_debug("ImageA addr: 0x%08x, fw_size=0x%08x", p_env->bankA_addr, fw_size);
    
    // p_env->slotB_addr 这里写版本B，数据内容全为B
    fw_size = 34*1024 + 120;
    p_flash = bootloader_flash_handle_get(p_env->bankB_addr);
    p_fw_data = htd_malloc(fw_size + sizeof(bootloader_firmware_header_t));
    ASSERT(p_fw_data);
    fw_head = (bootloader_firmware_header_t*)p_fw_data;
    p_fw_data += sizeof(bootloader_firmware_header_t);
    htd_memset(p_fw_data, 'B', fw_size);
    // 写入头部数据
    htd_memset(fw_head, 0, sizeof(bootloader_firmware_header_t));
    fw_head->head.magic = HTD_BOOTLOADER_MAGIC;
    fw_head->head.fw_hdr_size = sizeof(bootloader_firmware_header_t);
    fw_head->head.update_type = BOOTLOADER_UPDATE_TYPE_FULL;
    fw_head->head.fw_size = fw_size + sizeof(bootloader_firmware_header_t);
    fw_head->head.ver_major = 2;
    // 计算固件 sha256
    p_ctx = bootloader_sha256_create();
    temp = HTD_BOOTLOADER_VERIFY_SKIP;
    bootloader_sha256_update(p_ctx, ((uint8_t*)fw_head) + temp, sizeof(bootloader_firmware_header_t) - temp);
    bootloader_sha256_update(p_ctx, p_fw_data, fw_size);
    bootloader_sha256_final(p_ctx, sha256_data);
    // 填写签名验证码
    bootloader_image_ecdsa_sign(sha256_data, sizeof(sha256_data), fw_head->head.verify_code);
    
    // 压缩
    uint32_t compress_data_len = 0;
    uint8_t* p_compress_data;
    if (update_type == BOOTLOADER_UPDATE_TYPE_COMPRESS_FASTLZ) {
        p_compress_data = bootloader_compress_fastlz((uint8_t*)fw_head, sizeof(bootloader_firmware_header_t)+fw_size, &compress_data_len);
    } else {
        update_type = BOOTLOADER_UPDATE_TYPE_COMPRESS_QUICKLZ;
        p_compress_data = bootloader_compress_quicklz((uint8_t*)fw_head, sizeof(bootloader_firmware_header_t)+fw_size, &compress_data_len);
    }
    // 填充头部值
    bootloader_header_t* p_hdr = &fw_head->head;
    p_hdr->fw_hdr_size = sizeof(bootloader_header_t);
    p_hdr->update_type = update_type;
    p_hdr->fw_size = compress_data_len + sizeof(bootloader_header_t);
    // 计算固件 sha256
    p_ctx = bootloader_sha256_create();
    temp = HTD_BOOTLOADER_VERIFY_SKIP;
    bootloader_sha256_update(p_ctx, ((uint8_t*)p_hdr) + temp, sizeof(bootloader_header_t) - temp);
    bootloader_sha256_update(p_ctx, p_compress_data, compress_data_len);
    bootloader_sha256_final(p_ctx, sha256_data);
    // 填写签名验证码
    bootloader_image_ecdsa_sign(sha256_data, sizeof(sha256_data), p_hdr->verify_code);
    
    // 写入数据
    temp = htd_bootloader_lz_download_addr_get(compress_data_len) - p_env->bankB_addr;
    bootloader_flash_erase(p_flash, p_env->bankB_addr, p_env->bankB_size);
    bootloader_flash_write(p_flash, p_env->bankB_addr+temp, (uint8_t*)p_hdr, sizeof(bootloader_header_t));
    bootloader_flash_write(p_flash, p_env->bankB_addr+temp+sizeof(bootloader_header_t), p_compress_data, compress_data_len);
    htd_free(fw_head);
    htd_free(p_compress_data);
    print_debug("ImageB addr: 0x%08x. fw_size=0x%08x", p_env->bankB_addr+temp, p_hdr->fw_size);

    // 写配置信息
    bootloader_state_update_in_application(update_type, BOOTLOADER_STATE_DOWNLOAD_FINISH);
}

// @brief 生成完整升级固件
void htd_bootloader_fw_full_make(void)
{
    uint32_t temp;
    bootloader_firmware_header_t *fw_head;
    // HTD_BOOTLOADER_SLOT_A_ADDR 这里写版本A，数据内容全为A
    uint32_t fw_size = 32*1024 + 3;
    bootloader_env_t* p_env = htd_bootloader_env_info_get();
    const bootloader_flash_handle_t* p_flash = bootloader_flash_handle_get(p_env->bankA_addr);
    uint8_t* p_fw_data = htd_malloc(fw_size + sizeof(bootloader_firmware_header_t));
    ASSERT(p_fw_data);
    fw_head = (bootloader_firmware_header_t*)p_fw_data;
    p_fw_data += sizeof(bootloader_firmware_header_t);
    htd_memset(p_fw_data, 'A', fw_size);
    // 写入头部数据
    htd_memset(fw_head, 0, sizeof(bootloader_firmware_header_t));
    fw_head->head.magic = HTD_BOOTLOADER_MAGIC;
    fw_head->head.fw_hdr_size = sizeof(bootloader_firmware_header_t);
    fw_head->head.update_type = BOOTLOADER_UPDATE_TYPE_FULL;
    fw_head->head.fw_size = fw_size + sizeof(bootloader_firmware_header_t);
    fw_head->head.ver_major = 1;
    // 计算固件 sha256
    uint8_t sha256_data[32];
    void* p_ctx = bootloader_sha256_create();
    temp = HTD_BOOTLOADER_VERIFY_SKIP;
    bootloader_sha256_update(p_ctx, ((uint8_t*)fw_head) + temp, sizeof(bootloader_firmware_header_t) - temp);
    bootloader_sha256_update(p_ctx, p_fw_data, fw_size);
    bootloader_sha256_final(p_ctx, sha256_data);
    // 填写签名验证码
    bootloader_image_ecdsa_sign(sha256_data, sizeof(sha256_data), fw_head->head.verify_code);
    // 写入
    bootloader_flash_erase(p_flash, p_env->bankA_addr, fw_size+4096);
    bootloader_flash_write(p_flash, p_env->bankA_addr, (uint8_t*)fw_head, sizeof(bootloader_firmware_header_t)+fw_size);
    htd_free(fw_head);
    print_debug("ImageA addr: 0x%08x, fw_size=0x%08x", p_env->bankA_addr, fw_size);
    
    // p_env->slotB_addr 这里写版本B，数据内容全为B
    fw_size = 34*1024 + 120;
    p_flash = bootloader_flash_handle_get(p_env->bankB_addr);
    p_fw_data = htd_malloc(fw_size + sizeof(bootloader_firmware_header_t));
    ASSERT(p_fw_data);
    fw_head = (bootloader_firmware_header_t*)p_fw_data;
    p_fw_data += sizeof(bootloader_firmware_header_t);
    htd_memset(p_fw_data, 'B', fw_size);
    // 写入头部数据
    htd_memset(fw_head, 0, sizeof(bootloader_firmware_header_t));
    fw_head->head.magic = HTD_BOOTLOADER_MAGIC;
    fw_head->head.fw_hdr_size = sizeof(bootloader_firmware_header_t);
    fw_head->head.update_type = BOOTLOADER_UPDATE_TYPE_FULL;
    fw_head->head.fw_size = fw_size + sizeof(bootloader_firmware_header_t);
    fw_head->head.ver_major = 2;
    // 计算固件 sha256
    p_ctx = bootloader_sha256_create();
    temp = HTD_BOOTLOADER_VERIFY_SKIP;
    bootloader_sha256_update(p_ctx, ((uint8_t*)fw_head) + temp, sizeof(bootloader_firmware_header_t) - temp);
    bootloader_sha256_update(p_ctx, p_fw_data, fw_size);
    bootloader_sha256_final(p_ctx, sha256_data);
    print_hex("sha256_data", sha256_data, 32);
    // 填写签名验证码
    bootloader_image_ecdsa_sign(sha256_data, sizeof(sha256_data), fw_head->head.verify_code);
    // 写入数据
    temp = htd_bootloader_full_download_addr_get() - p_env->bankB_addr;
    bootloader_flash_erase(p_flash, p_env->bankB_addr, fw_size+temp+4096);
    bootloader_flash_write(p_flash, p_env->bankB_addr+temp, (uint8_t*)fw_head, sizeof(bootloader_firmware_header_t)+fw_size);
    htd_free(fw_head);
    print_debug("ImageB addr: 0x%08x. fw_size=0x%08x", p_env->bankB_addr+temp, fw_size+sizeof(bootloader_firmware_header_t));

    // 写配置信息
    bootloader_state_update_in_application(BOOTLOADER_UPDATE_TYPE_FULL, BOOTLOADER_STATE_DOWNLOAD_FINISH);
}

// @brief 导出数据到文件
void htd_bootloader_dump_data(bool is_bankA, const char* p_filepath)
{
    bootloader_env_t* p_env = htd_bootloader_env_info_get();
    uint32_t addr = is_bankA ? p_env->bankA_addr : p_env->bankB_addr;
    uint32_t size = is_bankA ? p_env->bankA_size : p_env->bankB_size;

    uint8_t data[256];
    uint32_t data_len = sizeof(data);
    const bootloader_flash_handle_t* p_flash = bootloader_flash_handle_get(addr);
    ASSERT(p_flash);
    int fd = open(p_filepath, O_CREAT|O_RDWR|O_BINARY);
    while (size) {
        if (data_len > size) {
            data_len = size;
        }
        bootloader_flash_read(p_flash, addr, data, data_len);
        write(fd, data, data_len);
        addr += data_len;
        size -= data_len;
    }
    close(fd);
}

// @brief boot 命令
int bootloader_cmd(int argc, char **argv) 
{
    if (argc < 2) {
        print_error("Usage: %s full/fastlz/quicklz/swap/dump_a/dump_b", argv[0]);
        return 0;
    }
    if (0 == htd_memcmp(argv[1], "full", 5)) {
        htd_bootloader_fw_full_make();
    } else if (0 == htd_memcmp(argv[1], "quicklz", 8)) {
        htd_bootloader_fw_compress_make(BOOTLOADER_UPDATE_TYPE_COMPRESS_QUICKLZ);
    } else if (0 == htd_memcmp(argv[1], "fastlz", 7)) {
        htd_bootloader_fw_compress_make(BOOTLOADER_UPDATE_TYPE_COMPRESS_FASTLZ);
    } else if (0 == htd_memcmp(argv[1], "swap", 5)) {
        htd_bootloader_process(NULL);
    } else if (0 == htd_memcmp(argv[1], "dump_a", 6)) {
        if (argc != 3) {
            print_error("Usage: %s dump_a file", argv[0]);
            return 0;
        }
        htd_bootloader_dump_data(true, argv[2]);
    } else if (0 == htd_memcmp(argv[1], "dump_b", 6)) {
        if (argc != 3) {
            print_error("Usage: %s dump_b file", argv[0]);
            return 0;
        }
        htd_bootloader_dump_data(false, argv[2]);
    } else {
        print_error("Usage: %s full/fastlz/quicklz/swap/dump_a/dump_b", argv[0]);
    }
    return 0;
}
CONSOLE_CMD_EXPORT(bootloader_cmd, boot);
#endif

