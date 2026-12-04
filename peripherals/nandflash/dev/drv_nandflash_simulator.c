// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
//#define DEBUG_LVL       4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "nand.sim"
#include "htd_device.h"
#include "htd_dev_nand_spi.h"

#if defined(_WIN32) && (defined(HTD_NANDFLASH_DEV_USING_SIMULATE))
#include "htd_vfs_process.h"
#include "htd_vfs_posix.h"
#include "ecc_bch.h"


//////////////////////////////////////////////////////////////////////
// 模拟一块 64MB 的 SPI NAND：
//   物理块 = 4 字节块头 + 64 页 × (2048 数据 + 64 OOB)
//   文件   = 512 个物理块
#ifndef NANDFLASH_FILE_PATH
#define NANDFLASH_FILE_PATH                 "/nandflash.bin"
#endif
#define NANDFLASH_START_ADDR                0x64000000
#define NANDFLASH_SIZE                      (64*1024*1024)
#define NANDFLASH_PAGE_DATA_SIZE            2048                // 主数据区
#define NANDFLASH_PAGE_OOB_SIZE             64                  // OOB/Spare
#define NANDFLASH_PAGE_PER_BLOCK            64
#define NANDFLASH_OOB_BAD_FLAG_SIZE         4                   // OOB 前 4 字节为坏块管理区

#define NANDFLASH_PAGE_SIZE                 (NANDFLASH_PAGE_DATA_SIZE + NANDFLASH_PAGE_OOB_SIZE)
#define NANDFLASH_BLOCK_SIZE                (NANDFLASH_PAGE_DATA_SIZE * NANDFLASH_PAGE_PER_BLOCK)
#define NANDFLASH_BLOCK_COUNT               (NANDFLASH_SIZE / NANDFLASH_BLOCK_SIZE)
#define NANDFLASH_ECC_BLOCK_LEN             (256)
#define NANDFLASH_ECC_SIZE                  ((NANDFLASH_PAGE_DATA_SIZE) * 5 / NANDFLASH_ECC_BLOCK_LEN)      // 2048/256*5=40

// SLC(单层单元，理论可以擦写次数10万次)
// MLC(双层单元，理论可以擦写次数为3000-5000次)
// TLC(三层单元，理论可以擦写次数为1000次)
#define NANDFLASH_PROGRAM_COUNT              1000
#define NANDFLASH_BLOCK_HEAD_SIZE            (4)
#define NANDFLASH_BLOCK_PHYS_SIZE            (NANDFLASH_BLOCK_HEAD_SIZE + NANDFLASH_PAGE_SIZE * NANDFLASH_PAGE_PER_BLOCK)
#define NANDFLASH_FILE_SIZE                  (NANDFLASH_BLOCK_PHYS_SIZE * NANDFLASH_BLOCK_COUNT)

#ifndef NANDFLASH_SIMULATOR_SEED
#define NANDFLASH_SIMULATOR_SEED             0x4844544E
#endif

typedef struct {
    int32_t program_cnt;
} nandflash_block_head_t;

//////////////////////////////////////////////////////////////////////
static int32_t m_nandflash_fd = -1;
static bool m_nandflash_vfs_ready = false;
static const ecc_bch_t *m_ecc_bch = &bch_3bit; 

// @brief 确保 VFS 已初始化，并把 PC 目录挂到根路径
static int32_t nandflash_vfs_init(void)
{
    if (m_nandflash_vfs_ready) {
        return 0;
    }
    if (htd_vfs_init() != 0) {
        return -1;
    }
    if (htd_vfs_find("/") == NULL) {
        if (htd_vfs_mount(HTD_VFS_TYPE_WIN32, "/", NULL, false) != 0) {
            print_error("mount win32 vfs failed.");
            return -1;
        }
    }
    m_nandflash_vfs_ready = true;
    return 0;
}

// @brief 打开镜像文件
static int32_t nandflash_file_open(void)
{
    if (m_nandflash_fd < 0) {
        if (nandflash_vfs_init() != 0) {
            return -1;
        }
        m_nandflash_fd = open(NANDFLASH_FILE_PATH, O_RDWR | O_CREAT | O_BINARY, 0777);
        if (m_nandflash_fd < 0) {
            print_error("open file failed. filepath=%s", NANDFLASH_FILE_PATH);
            return -1;
        }
    }
    return m_nandflash_fd;
}

// @brief 关闭镜像文件
static void nandflash_file_close(void)
{
    if (m_nandflash_fd >= 0) {
        close(m_nandflash_fd);
        m_nandflash_fd = -1;
    }
}

// @brief 64 位文件偏移
static int32_t nandflash_seek(int32_t fd, uint64_t offset)
{
    htd_vfs_off_t pos = lseek(fd, (htd_vfs_off_t)offset, SEEK_SET);
    return pos == (htd_vfs_off_t)offset ? 0 : -1;
}

// @brief 计算页在镜像中的物理偏移
static uint64_t nandflash_page_offset(uint32_t page_id)
{
    uint32_t block_id = page_id / NANDFLASH_PAGE_PER_BLOCK;
    uint32_t page_in_block = page_id % NANDFLASH_PAGE_PER_BLOCK;
    return (uint64_t)block_id * NANDFLASH_BLOCK_PHYS_SIZE +
           NANDFLASH_BLOCK_HEAD_SIZE +
           (uint64_t)page_in_block * NANDFLASH_PAGE_SIZE;
}

// @brief 计算块头在镜像中的物理偏移
static uint64_t nandflash_block_head_offset(uint32_t block_id)
{
    return (uint64_t)block_id * NANDFLASH_BLOCK_PHYS_SIZE;
}

// @brief 读取/写入一段镜像数据
static int32_t nandflash_read_raw(uint64_t offset, void *p_data, uint32_t len)
{
    int32_t fd = nandflash_file_open();
    if (fd < 0 || !p_data || nandflash_seek(fd, offset) != 0) {
        return -1;
    }
    ssize_t ret = read(fd, p_data, len);
    return ret == (ssize_t)len ? 0 : -1;
}

static int32_t nandflash_write_raw(uint64_t offset, const void *p_data, uint32_t len)
{
    int32_t fd = nandflash_file_open();
    if (fd < 0 || !p_data || nandflash_seek(fd, offset) != 0) {
        return -1;
    }
    ssize_t ret = write(fd, p_data, len);
    return ret == (ssize_t)len ? 0 : -1;
}

// @brief 随机修改一个 bit 位（仅测试用）
static void nandflash_simulator_change_one_bit(uint8_t *b, int size)
{
    int which = rand() % (size * 8);
    int byte = which >> 3;
    uint8_t bit = 1 << (which & 7);
    b[byte] ^= bit;
}

// @brief 生成 ECC 值，返回生成的 ECC 数据长度
static uint32_t nandflash_ecc_generate(const uint8_t* p_data, uint32_t data_len, uint8_t *ecc)
{
#if 0
    uint32_t ecc_len = 0;
    uint32_t len = NANDFLASH_ECC_BLOCK_LEN;
    while (data_len) {
        if (data_len < len) {
            len = data_len;
        }
        ecc_hamming_generate(p_data, len, ecc);
        data_len -= len;
        p_data += len;
        ecc += 3;
        ecc_len += 3;
    }
    return ecc_len;
#else
    uint32_t ecc_len = 0;
    uint32_t len = NANDFLASH_ECC_BLOCK_LEN;
    while (data_len) {
        if (data_len < len) {
            len = data_len;
        }
        ecc_bch_generate(m_ecc_bch, p_data, len, ecc);
        data_len -= len;
        p_data += len;
        ecc += m_ecc_bch->ecc_bytes;
        ecc_len += m_ecc_bch->ecc_bytes;
    }
    return ecc_len;
#endif
}

// @brief 修复；数据正确返回 0，修复成功返回 1，不可修复返回 -1
static int32_t nandflash_ecc_repair(uint8_t* p_data, uint32_t data_len, uint8_t* ecc)
{
#if 0
    int32_t ret = 0;
    ecc_hamming_t ecc_val;
    uint8_t* p_start = p_data;
    uint32_t len = NANDFLASH_ECC_BLOCK_LEN;
    while (data_len) {
        if (data_len < len) {
            len = data_len;
        }
        
        ecc_val = ecc_hamming_syndrome(p_data, len, ecc);
        if (ecc_val) {
            if (0 != ecc_hamming_repair(p_data, len, ecc_val)) {
                return -1;
            }
            if (ecc_hamming_syndrome(p_data, len, ecc)) {
                return -1;
            }
            ret = 1;
        }
        
        ecc += 3;
        p_data += len;
        data_len -= len;
    }
    return ret;
#else
    int32_t ret = 0;
    uint8_t* p_start = p_data;
    uint32_t len = NANDFLASH_ECC_BLOCK_LEN;
    while (data_len) {
        if (data_len < len) {
            len = data_len;
        }
        if (ecc_bch_verify(m_ecc_bch, p_data, len, ecc) != 0) {
            ecc_bch_repair(m_ecc_bch, p_data, len, (uint8_t*)ecc);
            if (ecc_bch_verify(m_ecc_bch, p_data, len, ecc)) {
                return -1;
            }
            ret = 1;
        }
        ecc += m_ecc_bch->ecc_bytes;
        p_data += len;
        data_len -= len;
    }
    return ret;
#endif
}

// @brief 读取一个物理页（主区 + OOB），并做 ECC 校验/修复
static int32_t nandflash_page_read_phys(uint32_t page_id, uint8_t *p_page)
{
    if (nandflash_read_raw(nandflash_page_offset(page_id), p_page, NANDFLASH_PAGE_SIZE) != 0) {
        return NANDFLASH_ERR_INVALID_DATA;
    }

    int32_t ecc_ret = nandflash_ecc_repair(p_page, NANDFLASH_PAGE_DATA_SIZE,
                                           p_page + NANDFLASH_PAGE_DATA_SIZE + NANDFLASH_OOB_BAD_FLAG_SIZE);
    if (ecc_ret < 0) {
        return NANDFLASH_ERR_ECC;
    }
    if (ecc_ret > 0) {
        // 把修复后的数据写回，模拟真实芯片纠正后回写/刷新。
        if (nandflash_write_raw(nandflash_page_offset(page_id), p_page, NANDFLASH_PAGE_SIZE) != 0) {
            return NANDFLASH_ERR_FAILED;
        }
    }
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 写入数据，nandflash 最小写入单元为一页
static int32_t nandflash_simulator_page_write(uint32_t page_id, const uint8_t* p_page_data)
{
    if (page_id >= NANDFLASH_BLOCK_COUNT * NANDFLASH_PAGE_PER_BLOCK || !p_page_data) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }

    uint8_t *p_cache = (uint8_t*)htd_malloc(NANDFLASH_PAGE_SIZE);
    if (!p_cache) {
        return NANDFLASH_ERR_FAILED;
    }
    if (nandflash_read_raw(nandflash_page_offset(page_id), p_cache, NANDFLASH_PAGE_SIZE) != 0) {
        htd_free(p_cache);
        return NANDFLASH_ERR_INVALID_DATA;
    }

    // NAND 只能 1->0
    for (uint32_t i = 0; i < NANDFLASH_PAGE_DATA_SIZE; ++i) {
        p_cache[i] &= p_page_data[i];
    }

    // 保留 OOB 前 4 字节坏块标记，其余 OOB 重新生成 ECC。
    uint8_t bad_flag[NANDFLASH_OOB_BAD_FLAG_SIZE];
    htd_memcpy(bad_flag, p_cache + NANDFLASH_PAGE_DATA_SIZE, NANDFLASH_OOB_BAD_FLAG_SIZE);
    htd_memset(p_cache + NANDFLASH_PAGE_DATA_SIZE + NANDFLASH_OOB_BAD_FLAG_SIZE, 0xFF,
               NANDFLASH_PAGE_OOB_SIZE - NANDFLASH_OOB_BAD_FLAG_SIZE);
    htd_memcpy(p_cache + NANDFLASH_PAGE_DATA_SIZE, bad_flag, NANDFLASH_OOB_BAD_FLAG_SIZE);
    nandflash_ecc_generate(p_cache, NANDFLASH_PAGE_DATA_SIZE,
                           p_cache + NANDFLASH_PAGE_DATA_SIZE + NANDFLASH_OOB_BAD_FLAG_SIZE);

    int32_t ret = nandflash_write_raw(nandflash_page_offset(page_id), p_cache, NANDFLASH_PAGE_SIZE);
    htd_free(p_cache);
    return ret == 0 ? NANDFLASH_ERR_SUCCESS : NANDFLASH_ERR_FAILED;
}

// @brief 页读取
static int32_t nandflash_simulator_page_read(uint32_t page_id, uint32_t offset, uint8_t *p_page_data, uint32_t page_data_len)
{
    if (page_id >= NANDFLASH_BLOCK_COUNT * NANDFLASH_PAGE_PER_BLOCK ||
        offset > NANDFLASH_PAGE_DATA_SIZE ||
        page_data_len > (NANDFLASH_PAGE_DATA_SIZE - offset) ||
        (page_data_len && !p_page_data)) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }

    uint8_t *p_cache = (uint8_t*)htd_malloc(NANDFLASH_PAGE_SIZE);
    if (!p_cache) {
        return NANDFLASH_ERR_FAILED;
    }
    int32_t ret = nandflash_page_read_phys(page_id, p_cache);
    if (ret == NANDFLASH_ERR_SUCCESS && page_data_len) {
        htd_memcpy(p_page_data, p_cache + offset, page_data_len);
    }
    htd_free(p_cache);
    return ret;
}

// @brief 页拷贝：读源页（含 ECC 修复），再写入目标页
static int32_t nandflash_simulator_page_copy(uint32_t page_dst, uint32_t page_src)
{
    if (page_dst >= NANDFLASH_BLOCK_COUNT * NANDFLASH_PAGE_PER_BLOCK ||
        page_src >= NANDFLASH_BLOCK_COUNT * NANDFLASH_PAGE_PER_BLOCK) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }

    uint8_t *p_data = (uint8_t*)htd_malloc(NANDFLASH_PAGE_DATA_SIZE);
    if (!p_data) {
        return NANDFLASH_ERR_FAILED;
    }
    int32_t ret = nandflash_simulator_page_read(page_src, 0, p_data, NANDFLASH_PAGE_DATA_SIZE);
    if (ret == NANDFLASH_ERR_SUCCESS) {
        ret = nandflash_simulator_page_write(page_dst, p_data);
    }
    htd_free(p_data);
    return ret;
}

// @brief 读取块头
static int32_t nandflash_block_head_read(uint32_t block_id, nandflash_block_head_t *p_head)
{
    return nandflash_read_raw(nandflash_block_head_offset(block_id), p_head, sizeof(*p_head));
}

// @brief 写入块头
static int32_t nandflash_block_head_write(uint32_t block_id, const nandflash_block_head_t *p_head)
{
    return nandflash_write_raw(nandflash_block_head_offset(block_id), p_head, sizeof(*p_head));
}

// @brief 判断坏块标记字节是否有效（任一字节非 0xFF 即视为坏块）
static bool nandflash_bad_flag_is_set(const uint8_t *p_flag)
{
    for (uint32_t i = 0; i < NANDFLASH_OOB_BAD_FLAG_SIZE; ++i) {
        if (p_flag[i] != 0xFF) {
            return true;
        }
    }
    return false;
}

// @brief 判断是否为坏块；返回 1 坏块、0 好块、负值 IO 错误
static int32_t nandflash_block_is_bad(uint32_t block_id)
{
    if (block_id >= NANDFLASH_BLOCK_COUNT) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }

    nandflash_block_head_t header;
    if (nandflash_block_head_read(block_id, &header) != 0) {
        return NANDFLASH_ERR_FAILED;
    }
    if (header.program_cnt >= NANDFLASH_PROGRAM_COUNT) {
        return 1;
    }

    uint8_t bad_flag[NANDFLASH_OOB_BAD_FLAG_SIZE];
    uint64_t offset = nandflash_page_offset(block_id * NANDFLASH_PAGE_PER_BLOCK) + NANDFLASH_PAGE_DATA_SIZE;
    if (nandflash_read_raw(offset, bad_flag, sizeof(bad_flag)) != 0) {
        return NANDFLASH_ERR_FAILED;
    }
    return nandflash_bad_flag_is_set(bad_flag) ? 1 : 0;
}

// @brief 标记为坏块
static int32_t nandflash_block_bad_mark(uint32_t block_id)
{
    if (block_id >= NANDFLASH_BLOCK_COUNT) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }

    uint8_t bad_flag[NANDFLASH_OOB_BAD_FLAG_SIZE];
    htd_memset(bad_flag, 0x00, sizeof(bad_flag));
    uint64_t offset = nandflash_page_offset(block_id * NANDFLASH_PAGE_PER_BLOCK) + NANDFLASH_PAGE_DATA_SIZE;
    if (nandflash_write_raw(offset, bad_flag, sizeof(bad_flag)) != 0) {
        return NANDFLASH_ERR_FAILED;
    }
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 判断是否为空闲页；返回 1 空闲、0 已写、负值 IO 错误
static int32_t nandflash_page_is_free(uint32_t page_id)
{
    if (page_id >= NANDFLASH_BLOCK_COUNT * NANDFLASH_PAGE_PER_BLOCK) {
        return NANDFLASH_ERR_INVALID_PARAM;
    }

    uint8_t *p_data = (uint8_t*)htd_malloc(NANDFLASH_PAGE_DATA_SIZE);
    if (!p_data) {
        return NANDFLASH_ERR_FAILED;
    }
    int32_t ret = nandflash_read_raw(nandflash_page_offset(page_id), p_data, NANDFLASH_PAGE_DATA_SIZE);
    if (ret != 0) {
        htd_free(p_data);
        return NANDFLASH_ERR_FAILED;
    }
    bool is_free = true;
    for (uint32_t i = 0; i < NANDFLASH_PAGE_DATA_SIZE; ++i) {
        if (p_data[i] != 0xFF) {
            is_free = false;
            break;
        }
    }
    htd_free(p_data);
    return is_free ? 1 : 0;
}

// @brief 擦除一个块的物理数据区/OOB，不检查坏块、不递增擦写次数
static int32_t nandflash_block_erase_raw(uint32_t block_id)
{
    uint8_t *p_page = (uint8_t*)htd_malloc(NANDFLASH_PAGE_SIZE);
    if (!p_page) {
        return NANDFLASH_ERR_FAILED;
    }
    htd_memset(p_page, 0xFF, NANDFLASH_PAGE_SIZE);

    uint64_t offset = nandflash_page_offset(block_id * NANDFLASH_PAGE_PER_BLOCK);
    for (uint32_t i = 0; i < NANDFLASH_PAGE_PER_BLOCK; ++i) {
        if (nandflash_write_raw(offset, p_page, NANDFLASH_PAGE_SIZE) != 0) {
            htd_free(p_page);
            return NANDFLASH_ERR_FAILED;
        }
        offset += NANDFLASH_PAGE_SIZE;
    }
    htd_free(p_page);
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 擦除
static int32_t nandflash_simulator_block_erase(uint32_t block_id)
{
    if (block_id >= NANDFLASH_BLOCK_COUNT) {
        print_error("block_id=%u", block_id);
        return NANDFLASH_ERR_INVALID_PARAM;
    }

    int32_t is_bad = nandflash_block_is_bad(block_id);
    if (is_bad < 0) {
        return is_bad;
    }
    if (is_bad > 0) {
        return NANDFLASH_ERR_BAD_BLOCK;
    }
    print_debug("erase. block_id=%u", block_id);

    int32_t ret = nandflash_block_erase_raw(block_id);
    if (ret != NANDFLASH_ERR_SUCCESS) {
        return ret;
    }

    nandflash_block_head_t header;
    if (nandflash_block_head_read(block_id, &header) != 0) {
        return NANDFLASH_ERR_FAILED;
    }
    header.program_cnt++;
    if (header.program_cnt >= NANDFLASH_PROGRAM_COUNT) {
        header.program_cnt = NANDFLASH_PROGRAM_COUNT;
        if (nandflash_block_head_write(block_id, &header) != 0) {
            return NANDFLASH_ERR_FAILED;
        }
        nandflash_block_bad_mark(block_id);
        return NANDFLASH_ERR_BAD_BLOCK;
    }
    if (nandflash_block_head_write(block_id, &header) != 0) {
        return NANDFLASH_ERR_FAILED;
    }
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 擦除整个芯片（保留已存在的坏块标记）
static int32_t nandflash_simulator_erase_chip(void)
{
    bool *p_bad = (bool*)htd_malloc(sizeof(bool) * NANDFLASH_BLOCK_COUNT);
    if (!p_bad) {
        return NANDFLASH_ERR_FAILED;
    }
    for (uint32_t i = 0; i < NANDFLASH_BLOCK_COUNT; ++i) {
        int32_t ret = nandflash_block_is_bad(i);
        if (ret < 0) {
            htd_free(p_bad);
            return ret;
        }
        p_bad[i] = (ret > 0);
    }

    nandflash_block_head_t header = { .program_cnt = 0 };
    for (uint32_t i = 0; i < NANDFLASH_BLOCK_COUNT; ++i) {
        int32_t ret = nandflash_block_erase_raw(i);
        if (ret == NANDFLASH_ERR_SUCCESS) {
            ret = nandflash_block_head_write(i, &header);
        }
        if (ret != NANDFLASH_ERR_SUCCESS) {
            htd_free(p_bad);
            return ret;
        }
        if (p_bad[i]) {
            nandflash_block_bad_mark(i);
        }
    }
    htd_free(p_bad);
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 初始化，创建一个对等大小的文件
static int32_t nandflash_simulator_init(void)
{
    // 先确保文件已打开且尺寸正确；尺寸不正确时整份重建。
    int32_t fd = nandflash_file_open();
    if (fd < 0) {
        return NANDFLASH_ERR_FAILED;
    }
    int64_t size = (int64_t)lseek(fd, 0, SEEK_END);
    if (size == (int64_t)NANDFLASH_FILE_SIZE) {
        return NANDFLASH_ERR_SUCCESS;
    }

    nandflash_file_close();
    unlink(NANDFLASH_FILE_PATH);
    fd = nandflash_file_open();
    if (fd < 0) {
        return NANDFLASH_ERR_FAILED;
    }

    srand(NANDFLASH_SIMULATOR_SEED);

    uint8_t *p_block = (uint8_t*)htd_malloc(NANDFLASH_BLOCK_PHYS_SIZE);
    if (!p_block) {
        nandflash_file_close();
        return NANDFLASH_ERR_FAILED;
    }
    htd_memset(p_block, 0xFF, NANDFLASH_BLOCK_PHYS_SIZE);
    nandflash_block_head_t header = { .program_cnt = 0 };

    for (uint32_t i = 0; i < NANDFLASH_BLOCK_COUNT; ++i) {
        htd_memcpy(p_block, &header, sizeof(header));
        // 4% 工厂坏块，块 2 强制坏块，保证测试可覆盖。
        bool is_bad = ((rand() % 100) < 4) || (i == 2);
        if (is_bad) {
            htd_memset(p_block + NANDFLASH_BLOCK_HEAD_SIZE + NANDFLASH_PAGE_DATA_SIZE,
                       0x00, NANDFLASH_OOB_BAD_FLAG_SIZE);
        } else {
            htd_memset(p_block + NANDFLASH_BLOCK_HEAD_SIZE + NANDFLASH_PAGE_DATA_SIZE,
                       0xFF, NANDFLASH_OOB_BAD_FLAG_SIZE);
        }
        uint64_t offset = nandflash_block_head_offset(i);
        if (nandflash_write_raw(offset, p_block, NANDFLASH_BLOCK_PHYS_SIZE) != 0) {
            htd_free(p_block);
            nandflash_file_close();
            return NANDFLASH_ERR_FAILED;
        }
    }
    htd_free(p_block);
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 去初始化
static int32_t nandflash_simulator_deinit(void)
{
    nandflash_file_close();
    return NANDFLASH_ERR_SUCCESS;
}

// @brief 展示每一 block 的擦除次数
static void nandflash_simulator_info_show(void)
{
    nandflash_block_head_t header;
    uint32_t total_cnt = 0;
    int32_t max_cnt = 0, min_cnt = 0x7fffffff;

    for (uint32_t block_id = 0; block_id < NANDFLASH_BLOCK_COUNT; ++block_id) {
        if (nandflash_block_head_read(block_id, &header) != 0) {
            break;
        }
        print_debug("block_id=%u, program_cnt=%-6d", block_id, header.program_cnt);
        if (header.program_cnt <= NANDFLASH_PROGRAM_COUNT) {
            if (header.program_cnt > max_cnt) {
                max_cnt = header.program_cnt;
            }
            if (header.program_cnt < min_cnt) {
                min_cnt = header.program_cnt;
            }
            total_cnt += header.program_cnt;
        }
    }
    print_debug("program: total(%u), max(%d), min(%d)", total_cnt, max_cnt, min_cnt);
    print_debug("program data count: %u(byte)", total_cnt * NANDFLASH_BLOCK_SIZE);
    print_debug("NANDFLASH_BLOCK_COUNT=%d", NANDFLASH_BLOCK_COUNT);
}

// @brief 控制函数
static int32_t nandflash_simulator_ctrl(nandflash_cmd_t cmd, void* p_param, uint32_t param_len)
{
    if (cmd == NANDFLASH_CMD_ERASE_BLOCK) {
        if (!p_param || param_len < sizeof(uint32_t)) {
            return NANDFLASH_ERR_INVALID_PARAM;
        }
        return nandflash_simulator_block_erase(*(uint32_t*)p_param);
    }
    if (cmd == NANDFLASH_CMD_ERASE_CHIP) {
        return nandflash_simulator_erase_chip();
    }
    if (cmd == NANDFLASH_CMD_BLOCK_IS_BAD) {
        if (!p_param || param_len < sizeof(uint32_t)) {
            return NANDFLASH_ERR_INVALID_PARAM;
        }
        return nandflash_block_is_bad(*(uint32_t*)p_param);
    }
    if (cmd == NANDFLASH_CMD_BLOCK_BAD_MARK) {
        if (!p_param || param_len < sizeof(uint32_t)) {
            return NANDFLASH_ERR_INVALID_PARAM;
        }
        return nandflash_block_bad_mark(*(uint32_t*)p_param);
    }
    if (cmd == NANDFLASH_CMD_PAGE_IS_FREE) {
        if (!p_param || param_len < sizeof(uint32_t)) {
            return NANDFLASH_ERR_INVALID_PARAM;
        }
        return nandflash_page_is_free(*(uint32_t*)p_param);
    }
    if (cmd == NANDFLASH_CMD_INIT) {
        return nandflash_simulator_init();
    }
    if (cmd == NANDFLASH_CMD_UNINIT) {
        return nandflash_simulator_deinit();
    }
    if (cmd == NANDFLASH_CMD_INFO_SHOW) {
        nandflash_simulator_info_show();
        return NANDFLASH_ERR_SUCCESS;
    }
    return NANDFLASH_ERR_INVALID_PARAM;
}

// @brief 计算 floor(log2(n))；n 必须大于 0
static uint8_t nand_log2_u32(uint32_t n)
{
    uint8_t log = 0;
    while (n > 1) {
        n >>= 1;
        log++;
    }
    return log;
}

// @brief 注册到上层应用中
int32_t nandflash_simulator_register(void)
{
    static spi_nandflash_dev_t nandflash_simulator = {
        .chip_info = {
            .manufacturer_id = 0xFE,
            .device_id = 0xFE,
            .block_size = NANDFLASH_BLOCK_SIZE,
            .page_size = NANDFLASH_PAGE_DATA_SIZE,
            .oob_size = NANDFLASH_PAGE_OOB_SIZE,
            .num_blocks = NANDFLASH_BLOCK_COUNT,
            .num_planes = 1,
            .read_page_delay_us = 0,
            .erase_block_delay_us = 0,
            .program_page_delay_us = 0,
            .num_luns_per_target = 1,
        },
        .page_write_handle = nandflash_simulator_page_write,
        .page_read_handle = nandflash_simulator_page_read,
        .page_copy_handle = nandflash_simulator_page_copy,
        .ctrl_handle = nandflash_simulator_ctrl,
        .read_page_buffer = NULL,
    };
    nandflash_simulator.chip_info.log2_page_size = nand_log2_u32(NANDFLASH_PAGE_DATA_SIZE);
    nandflash_simulator.chip_info.log2_ppb = nand_log2_u32(NANDFLASH_PAGE_PER_BLOCK);
    print_debug("nandflash simulator register.");
    return spi_nandflash_dev_register(&nandflash_simulator);
}
DEVICE_INIT_FUNC_REGISTER(nandflash_simulator_register);
#endif /*defined(_WIN32) && ...*/

