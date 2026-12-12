// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4
#define DEBUG_TAG              "flash.box"
#include "htd_flash_common.h"
#include "htd_flash_box.h"


#if defined(HTD_FLASH_BOX_ENABLE)
//////////////////////////////////////////////////////////////////////
#if 0
|------------------box------------------|
|-------block1------|-------block2------|
|  magic....data    |  magic....data    |
#endif
typedef struct {
    uint32_t magic;             // 0xf1f25b5c
    uint32_t serials;           // 序列号, 最大 0xfffffff8; 0 表示未分配
    uint32_t user_flag;         // 页数，一个block最多32页
    uint16_t tag;               // 该片区的标签
    uint16_t addr;              // 该片区的起始地址(按擦除单位编码), 放最后
                                // 头部撕裂时尾部先丢, 用这个字段和物理扫描地址互验
} block_head_t;
const static uint32_t m_flashbox_default_magic = 0xa7b85d5a;
// 序列号上限, 留出 0xfffffff9..0xffffffff 作为非法值(头部撕裂时读到全 0xff 必须被丢弃)
const static uint32_t m_flashbox_serials_max = 0xfffffff8;

// 每条记录尾部 4 字节提交字: 用户数据写完后再写 0, 写到一半掉电时该字段必不为 0
#define FLASHBOX_COMMIT_WORD        0x00000000u
// 记录尾部提交字占用的字节数, 实际槽长 = data_len + FLASHBOX_SLOT_EXTRA
#define FLASHBOX_SLOT_EXTRA         ((uint8_t)sizeof(uint32_t))
#define FLASHBOX_SLOT_MAX_LEN       (FLASHBOX_DATA_MAX_LEN + 4)
// 0xfff0..0xffff 为保留 tag, 业务不可使用: 0xffff 表示空槽;
// 写进 flash 的 tag 落在这一段说明头部没写完, 扫描时整块丢弃
#define FLASHBOX_TAG_RESERVED       0xfff0u
#define FLASHBOX_TAG_INVALID        0xffffu

// @brief 写一条记录: 用户数据和提交字拼在同一个缓冲, 一次写完
// 提交字在槽尾, NOR 编程从低地址往高地址落 1->0, 掉电时它必然最后落
// 只要它不为 0 就说明这条没写完, 读取时据此判定撕裂并作废
static void flashbox_record_write(htd_flashbox_t* p_fbx, uint32_t waddr, const void* p_data)
{
    uint8_t slot[FLASHBOX_SLOT_MAX_LEN];
    uint32_t commit = FLASHBOX_COMMIT_WORD;
    htd_memcpy(slot, p_data, p_fbx->data_len);
    htd_memcpy(&slot[p_fbx->data_len], &commit, sizeof(uint32_t));
    htd_flash_range_write(&p_fbx->flash, waddr, slot, p_fbx->data_len+sizeof(uint32_t));
}

// @brief 读一条记录
// @return 完整记录返回 SUCCESS; 撕裂记录填 0xff 并返回 INVALID_DATA;
//         空洞(整槽 0xff, 从没写过)填 0xff 并返回 SUCCESS
static int32_t flashbox_record_read(htd_flashbox_t* p_fbx, uint32_t waddr, void* p_data)
{
    int32_t ret = ERR_FLASH_INVALID_DATA;
    uint8_t slot[FLASHBOX_SLOT_MAX_LEN];
    htd_memset(slot, 0xff, sizeof(slot));
    htd_flash_range_read(&p_fbx->flash, waddr, slot, p_fbx->slot_len);
    if (htd_flash_mem_allof(slot, 0xff, p_fbx->slot_len)) {
        ret = ERR_FLASH_SUCCESS;
    } else if (htd_flash_mem_allof(&slot[p_fbx->data_len], 0x00, FLASHBOX_SLOT_EXTRA)) {
        htd_memcpy(p_data, slot, p_fbx->data_len);
        return ERR_FLASH_SUCCESS;
    }
    htd_memset(p_data, 0xff, p_fbx->data_len);
    return ret;
}


//////////////////////////////////////////////////////////////////////
// @brief 地址编码
__STATIC_INLINE uint16_t flashbox_addr_encode(const flash_handle_t* p_flash, uint32_t addr)
{
    return (addr - p_flash->start) / p_flash->erase_unit;
}
// @brief 地址解码
__STATIC_INLINE uint32_t flashbox_addr_decode(const flash_handle_t* p_flash, uint16_t addr)
{
    return (addr * p_flash->erase_unit) + p_flash->start;
}

// @brief 获取片区某一条数据地址
static uint32_t flashbox_data_start_addr_get(const htd_flashbox_t* p_fbx, flashbox_block_t* p_block, uint16_t index)
{
    uint32_t start;
    start = flashbox_addr_decode(&p_fbx->flash, p_block->addr);
    start += (sizeof(block_head_t) + p_fbx->user_data_len);
    start = htd_flash_next_addr_get(&p_fbx->flash, start, (uint32_t)index * p_fbx->slot_len);
    return start;
}

// @brief 获取片区某一条数据的结束地址(槽尾, 含提交字)
static uint32_t flashbox_data_end_addr_get(const htd_flashbox_t* p_fbx, flashbox_block_t* p_block, uint16_t index)
{
    uint32_t addr, offset;
    addr = flashbox_addr_decode(&p_fbx->flash, p_block->addr);
    offset = sizeof(block_head_t) + p_fbx->user_data_len;
    index++;
    offset += (uint32_t)index * p_fbx->slot_len;
    offset--;
    return htd_flash_next_addr_get(&p_fbx->flash, addr, offset);
}

// @brief 写入头部: 结构体一次写完(16 字节, 4 字节对齐)
// pages 表示头部和用户数据区已经占用的页数, 这些页在 user_flag 里要标成"已用"
// 撕裂时只会出现"前若干字节有效、后面全 0xff", 扫描靠首尾两个字段判定:
// magic(偏移 0) 不对 -> 不是块头; addr(偏移 14) 对不上物理地址 -> 头没写完, 丢块
static void flashbox_head_write(htd_flashbox_t* p_fbx, uint32_t page_addr, const flashbox_block_t* p_block, uint32_t pages)
{
    block_head_t hdr;

    htd_memset(&hdr, 0xff, sizeof(hdr));
    hdr.magic = m_flashbox_default_magic;
    hdr.addr = p_block->addr;
    hdr.tag = p_block->tag;
    hdr.serials = p_block->serials;
    hdr.user_flag = (pages >= 32) ? 0 : (0xffffffffu << pages);
    print_debug("head write: block_addr=%d, page_addr=%08x, tag=%d, serials=%u, user_flag=%08x",
                p_block->addr, page_addr, p_block->tag, p_block->serials, hdr.user_flag);
    htd_flash_write(&p_fbx->flash, page_addr, &hdr, sizeof(block_head_t));
}

// @brief 更新使用位
static void flashbox_user_flag_update(htd_flashbox_t* p_fbx, const flashbox_block_t* p_block, uint32_t erase_addr)
{
    uint32_t user_flag = 0xffffffff;
    uint32_t start, addr;
    uint32_t val;
    uint32_t index = 0;

    flash_handle_t* p_flash = &p_fbx->flash;
    start = flashbox_addr_decode(p_flash, p_block->addr); 
    htd_flash_read(p_flash, start + OFFSETOF(block_head_t, user_flag), &user_flag, sizeof(uint32_t));
    addr = start;
    while (addr != erase_addr) {
        index++;
        print_debug("addr=%08x, erase_addr=%08x", addr, erase_addr);
        addr = htd_flash_next_page_addr_get(p_flash, addr);
    }
    
    val = 1 << index;
    if (user_flag & val) {
        user_flag &= ~val;
        htd_flash_write(p_flash, start + OFFSETOF(block_head_t, user_flag), &user_flag, sizeof(uint32_t));
    }
    print_debug("user_flag=%08x, index=%d", user_flag, index);
}

// @brief 删除片区
static void flashbox_delete(htd_flashbox_t * p_fbx, uint8_t index, bool move)
{
    uint32_t addr;
    flashbox_block_t* p_block;
    uint32_t val = ~m_flashbox_default_magic;

    flash_handle_t* p_flash = &p_fbx->flash;
    p_block = &p_fbx->p_block[index];
    if (p_block->addr != 0xffff && p_block->tag != 0xffff) {
        addr = flashbox_addr_decode(p_flash, p_block->addr);
        addr += OFFSETOF(block_head_t, magic);
        htd_flash_write(p_flash, addr, &val, sizeof(uint32_t));
        if (move) {
            // 删除某一个，将后面的全部往前移
            htd_memmove(&p_fbx->p_block[index], &p_fbx->p_block[index+1], (p_fbx->block_count - 1 - index) * sizeof(flashbox_block_t));
            p_block = &p_fbx->p_block[p_fbx->block_count - 1];
            print_debug("block delete: tag=%d, addr=%d, %d, %d", p_block->tag, p_block->addr, index, p_fbx->block_count-1-index);
        }
    }
    p_block->addr = 0xffff;
    p_block->tag = 0xffff;
    p_block->eidx = 0;
    p_block->serials = 0;
}

// @brief 参数检测
static int32_t flashbox_param_assert(const htd_flashbox_t* p_fbx, uint8_t block_count, uint32_t block_len)
{
    uint32_t size;
    
    ASSERT(p_fbx);
    const flash_handle_t* p_flash = &p_fbx->flash;
    ASSERT(p_flash->flash_erase);
    ASSERT(p_flash->flash_read);
    ASSERT(p_flash->flash_write);
    
    if (! IS_POWER_OF_TWO(p_flash->erase_unit)) {
        print_error("ftl variable init failed. erase_unit=%d", p_flash->erase_unit);
        return ERR_FLASH_INVALID_ARG;
    }
    if (! IS_ERASE_ADDR(p_flash->start, p_flash->erase_unit)) {
        print_error("start=0x%08x, %d", p_flash->start, p_flash->erase_unit);
        return ERR_FLASH_INVALID_ARG;
    }
    if (! IS_ERASE_ADDR(p_flash->end, p_flash->erase_unit)) {
        print_error("end=0x%08x, %d", p_flash->end, p_flash->erase_unit);
        return ERR_FLASH_INVALID_ARG;
    }
    if (! IS_ERASE_ADDR(block_len, p_flash->erase_unit)) {
        print_error("day_len=0x%08x, %d", block_len, p_flash->erase_unit);
        return ERR_FLASH_INVALID_ARG;
    }
    if (p_flash->start > p_flash->end) {
        print_error("end=%08x, start=%08x", p_flash->end, p_flash->start);
        return ERR_FLASH_INVALID_ARG;
    }
    size = p_flash->end - p_flash->start;
    if (size < p_flash->erase_unit * block_count) {
        print_error("end-start=%08x->%08x", size, p_flash->erase_unit * block_count);
        return ERR_FLASH_INVALID_ARG;
    }
    if (block_len <= p_fbx->user_data_len + sizeof(block_head_t) + p_fbx->slot_len) {
        print_error("block_len=%u, user_data_len=%d, slot_len=%d", block_len, p_fbx->user_data_len, p_fbx->slot_len);
        return ERR_FLASH_INVALID_ARG;
    }
    if (block_len / p_flash->erase_unit >= 32) {
        print_error("block_len error. size=%u, max=%u", (uint32_t)size, (uint32_t)(32 * p_flash->erase_unit - p_fbx->user_data_len - sizeof(block_head_t)));
        return ERR_FLASH_INVALID_ARG;
    }
    if (p_fbx->fixed_size_flag) {
        size = p_flash->end - p_flash->start;
        if (size < block_len * block_count) {
            print_error("end-start=%08x, block_len=%08x, block_count=%d", size, block_len, block_count);
            return ERR_FLASH_INVALID_ARG;
        }   
    } else {
        if (size < block_len) {
            print_error("end-start=%08x, block_len=%08x, block_count=%d", size, block_len, block_count);
            return ERR_FLASH_INVALID_ARG;
        }
    }
    return ERR_FLASH_SUCCESS;
}

// @brief 调整片区最后的序列号
// 从最后一条往前扫描, 找出最后一条"写过"的记录, 不依赖 user_flag:
// add() 跳号写入时 user_flag 只标到最远的一页, 一旦该标记掉电丢失, 依赖它就会少算 eidx
// 并在下次写入时覆盖已有记录
static void flashbox_eidx_adjust(const htd_flashbox_t* p_fbx, flashbox_block_t* p_block)
{
    p_block->eidx = 0;
    if (p_block->tag == FLASHBOX_TAG_INVALID || p_block->addr == 0xffff) {
        return;
    }

    uint32_t i, base, addr;
    uint8_t data[FLASHBOX_SLOT_MAX_LEN * 4];
    const flash_handle_t* p_flash = &p_fbx->flash;
    uint32_t remain = p_fbx->data_count;
    uint32_t n = sizeof(data) / FLASHBOX_SLOT_MAX_LEN;
    while (remain) {
        if (n > remain) {
            n = remain;
        }
        base = remain - n;
        addr = flashbox_data_start_addr_get(p_fbx, p_block, (uint16_t)base);
        htd_memset(data, 0xff, sizeof(data));
        htd_flash_range_read(p_flash, addr, data, (uint16_t)(n * p_fbx->slot_len));
        for (i=n; i>0; --i) {
            if (!htd_flash_mem_allof(&data[(i - 1) * p_fbx->slot_len], 0xff, p_fbx->slot_len)) {
                p_block->eidx = (uint16_t)(base + i);
                print_debug("eidx adjust. tag=%d, eidx=%d", p_block->tag, p_block->eidx);
                return;
            }
        }
        remain = base;
    }
    print_debug("eidx adjust. tag=%d, empty block", p_block->tag);
}

// @brief 查找对应地址的片区序号
// 同一 tag 出现两块时(trunc 建完新块、删旧块之前掉电)按 serials 取较新的那块
static flashbox_block_t* flashbox_block_find(htd_flashbox_t* p_fbx, uint16_t tag)
{   
    if (tag >= FLASHBOX_TAG_RESERVED) {
        return NULL;
    }
    flashbox_block_t* p_found = NULL;
    for (uint32_t i=0; i<p_fbx->block_count; ++i) {
        if (p_fbx->p_block[i].tag != tag) {
            continue;
        }
        if (p_found == NULL || p_fbx->p_block[i].serials > p_found->serials) {
            p_found = &p_fbx->p_block[i];
        }
    }
    return p_found;
}

// @brief 移除起始地址相同的片区
static void flashbox_remove_same_start_addr_block(htd_flashbox_t* p_fbx, uint16_t tag, uint32_t addr)
{
    uint32_t i;
    for (i=0; i<p_fbx->block_count; ++i) {
        if (tag == p_fbx->p_block[i].tag || p_fbx->p_block[i].tag == 0xffff) {
            continue;
        }
        if (flashbox_addr_decode(&p_fbx->flash, p_fbx->p_block[i].addr) == addr) {
            p_fbx->p_block[i].tag = 0xffff;
        }
    }
}

// @brief 上一次写入的地址(返回页地址)
static uint32_t flashbox_prev_write_addr_get(htd_flashbox_t* p_fbx, flashbox_block_t* p_block)
{
    uint32_t addr;
    if (p_block->eidx == 0) {
        // 还没有写过数据: 上一个"写页"就是块头部所在页, eidx-1 不能用
        addr = flashbox_addr_decode(&p_fbx->flash, p_block->addr);
        return ERASE_ADDR(addr, p_fbx->flash.erase_unit);
    }
    addr = flashbox_data_end_addr_get(p_fbx, p_block, p_block->eidx-1);
    return ERASE_ADDR(addr, p_fbx->flash.erase_unit);
}

// @brief 往片区写入一条数据
static int32_t flashbox_insert(htd_flashbox_t* p_fbx, flashbox_block_t* p_block, uint16_t index, const void* p_data)
{
    uint32_t waddr;
    if (index < p_block->eidx || index >= p_fbx->data_count) {
        //ftl_warming("ftl block write failed. index=%d, eidx=%d", index, p_block->eidx);
        return ERR_FLASH_INVALID_ARG;
    }
    
    const flash_handle_t* p_flash = &p_fbx->flash;
    uint32_t start_erase = flashbox_prev_write_addr_get(p_fbx, p_block);
    waddr = flashbox_data_end_addr_get(p_fbx, p_block, index);
    uint32_t end_erase = ERASE_ADDR(waddr, p_flash->erase_unit);
    while (start_erase != end_erase) {
        start_erase = htd_flash_next_page_addr_get(p_flash, start_erase);
        htd_flash_erase(p_flash, start_erase);
        flashbox_user_flag_update(p_fbx, p_block, start_erase);
    }
    
    //TODO: 写入数据之前，可以先对数据进行加密
    p_block->eidx = index + 1;
    waddr = flashbox_data_start_addr_get(p_fbx, p_block, index);
    print_debug("write: tag=%d, addr=%08x, index=%d, eidx=%d", p_block->tag, waddr, index, p_block->eidx);
    flashbox_record_write(p_fbx, waddr, p_data);
    return ERR_FLASH_SUCCESS;
}

// @brief 往片区追加一条数据
static int32_t flashbox_append(htd_flashbox_t* p_fbx, flashbox_block_t* p_block, const void* p_data)
{
    uint32_t waddr;
    uint32_t end_erase, start_erase;

    if (p_block->eidx >= p_fbx->data_count) {
        // 块已经写满: 不能再往这条记录之后写, 否则会越过块尾写进相邻块的头部
        print_warning("ftl block full. eidx=%d, max=%d", p_block->eidx, p_fbx->data_count);
        return ERR_FLASH_INVALID_ARG;
    }
    
    const flash_handle_t* p_flash = &p_fbx->flash;
    start_erase = flashbox_prev_write_addr_get(p_fbx, p_block);
    waddr = flashbox_data_end_addr_get(p_fbx, p_block, p_block->eidx);
    end_erase = ERASE_ADDR(waddr, p_flash->erase_unit);
    if (start_erase != end_erase) {
        if (false == p_fbx->fixed_size_flag) {
            flashbox_remove_same_start_addr_block(p_fbx, p_block->tag, end_erase);
        }
        htd_flash_erase(p_flash, end_erase);
        flashbox_user_flag_update(p_fbx, p_block, end_erase);
    }
    //TODO: 写入数据之前，可以先对数据进行加密
    waddr = flashbox_data_start_addr_get(p_fbx, p_block, p_block->eidx);
    flashbox_record_write(p_fbx, waddr, p_data);
    print_debug("write: tag=%d, addr=%08x, eidx=%d", p_block->tag, waddr, p_block->eidx);
    p_block->eidx++;
    return ERR_FLASH_SUCCESS;
}

// @brief 获取片区地址
static uint16_t flashbox_block_addr_get(htd_flashbox_t* p_fbx, flashbox_block_t* p_block)
{
    uint32_t addr;
    const flash_handle_t* p_flash = &p_fbx->flash;
    if (p_fbx->fixed_size_flag) {
        addr = flashbox_addr_decode(p_flash, p_block->addr) + p_fbx->block_len;
    } else {
        addr = flashbox_data_start_addr_get(p_fbx, p_block, p_block->eidx);
        addr = htd_flash_next_page_addr_get(p_flash, addr);
    }
    if (addr >= p_flash->end) {
        addr -= p_flash->end;
        addr += p_flash->start;
    }
    return flashbox_addr_encode(p_flash, addr);
}

// @brief 判断连续N个block的tag是否都未使用
bool flashbox_nblock_is_all_unused(flashbox_block_t* p_block, uint32_t n)
{
    for (uint32_t i=0; i<n; ++i) {
        if (p_block->tag != 0xffff) {
            return false;
        }
    }
    return true;
}

// @brief 创建一个新的块
void flashbox_new_block_create(htd_flashbox_t* p_fbx, flashbox_block_t* p_block)
{
    uint32_t waddr, addr;
    const flash_handle_t* p_flash = &p_fbx->flash;
    addr = flashbox_addr_decode(p_flash, p_block->addr);
    flashbox_remove_same_start_addr_block(p_fbx, p_block->tag, addr);

    uint32_t erase_size = (sizeof(block_head_t) + p_fbx->user_data_len);
    uint32_t page_count = erase_size / p_flash->erase_unit;
    if (! IS_ERASE_ADDR(erase_size, p_flash->erase_unit)) {
        page_count++;
    }
    htd_flash_range_erase(p_flash, addr, page_count);
    flashbox_head_write(p_fbx, addr, p_block, page_count);
    addr += erase_size;
    
    if (p_fbx->fixed_size_flag) {
        waddr = flashbox_data_start_addr_get(p_fbx, p_block, 0);
        waddr = ERASE_ADDR(waddr, p_flash->erase_unit);
        if (ERASE_ADDR(addr, p_flash->erase_unit) != waddr) {
            htd_flash_erase(p_flash, waddr);
            flashbox_user_flag_update(p_fbx, p_block, waddr);
        }
    }
}

// @brief 取下一个序列号
// 到顶归 1 后重新递增. 0xfffffff8 次建块实际不可达, 这里只是不让越界值写进块头,
// 否则下次上电扫描会把它当成撕裂头, 整块数据被静默丢弃
static uint32_t flashbox_serials_next(htd_flashbox_t* p_fbx)
{
    if (p_fbx->last_serials >= m_flashbox_serials_max) {
        p_fbx->last_serials = 0;
    }
    return ++p_fbx->last_serials;
}

// @brief 获取新的片区
// 块的起始序号恒为 0: 序号是"当天第几条"的绝对位置, 前面没采到的位置留作空洞(0xff),
// 不预留反而会在时间回拨/补采时丢失可写空间, 也不占额外容量
static flashbox_block_t* flashbox_new_block_get(htd_flashbox_t* p_fbx, uint16_t tag)
{
    uint32_t i;
    flashbox_block_t* p_block;

    ASSERT(tag < FLASHBOX_TAG_RESERVED);
    p_block = flashbox_block_find(p_fbx, tag);
    if (p_block) {
        return p_block;
    }

    // 查找未使用的
    for (i=0; i<p_fbx->block_count; ++i) {
        if (p_fbx->p_block[i].tag == FLASHBOX_TAG_INVALID) {
            ASSERT(flashbox_nblock_is_all_unused(&p_fbx->p_block[i], p_fbx->block_count-i));
            p_block = &p_fbx->p_block[i];
            htd_memset(p_block, 0, sizeof(flashbox_block_t));
            if (i == 0) {
                p_block->addr = flashbox_addr_encode(&p_fbx->flash, p_fbx->flash.start);
            } else {
                p_block->addr = flashbox_block_addr_get(p_fbx, &p_fbx->p_block[i-1]);
            }
            p_block->serials = flashbox_serials_next(p_fbx);
            p_block->tag = tag;
            p_block->eidx = 0;
            flashbox_new_block_create(p_fbx, p_block);
            return p_block;
        }
    }
    
    // 片区已经满了, 删掉第一个
    flashbox_delete(p_fbx, 0, true);
    i = p_fbx->block_count - 1;
    p_block = &p_fbx->p_block[i];
    htd_memset(p_block, 0, sizeof(flashbox_block_t));
    p_block->addr = flashbox_block_addr_get(p_fbx, &p_fbx->p_block[i-1]);
    p_block->tag = tag;
    p_block->eidx = 0;
    p_block->serials = flashbox_serials_next(p_fbx);
    flashbox_new_block_create(p_fbx, p_block);
    return p_block;
}


//////////////////////////////////////////////////////////////////////
// @brief 根据序列号插入新的块
static uint32_t flashbox_block_insert(flashbox_block_t* p_block, uint32_t n, uint32_t nmax, flashbox_block_t* p_new)
{
    uint32_t i;
    for (i=0; i<n; ++i) {
        if (p_new->serials < p_block[i].serials) {
            break;
        }
    }
    if (n >= nmax) {
        print_warning("block table full. serials=%u, n=%d", p_new->serials, n);
        if (i == 0) {
            return n;
        }
        htd_memmove(&p_block[0], &p_block[1], sizeof(flashbox_block_t) * (i - 1));
        i--;
        n--;
    } else {
        htd_memmove(&p_block[i+1], &p_block[i], sizeof(flashbox_block_t) * (n - i));
    }
    htd_memcpy(&p_block[i], p_new, sizeof(flashbox_block_t));
    return n + 1;
}

// @brief 数据初始化
htd_flashbox_t* htd_flashbox_create(const flashbox_config_t* p_config)
{
    uint32_t addr;
    block_head_t head;
    uint32_t idx;
    flashbox_block_t block;
    
    ASSERT(p_config);
    ASSERT(p_config->block_count > 0);
    ASSERT(p_config->data_len <= FLASHBOX_DATA_MAX_LEN);

    htd_flash_init();
    htd_flashbox_t* p_fbx = htd_malloc(sizeof(htd_flashbox_t) + sizeof(flashbox_block_t) * p_config->block_count);
    ASSERT(p_fbx);
    htd_memset(p_fbx, 0, sizeof(htd_flashbox_t));
    flash_handle_t* p_flash = &p_fbx->flash;
    int32_t err_code = htd_flash_handle_init(p_flash, p_config->start_addr, p_config->flash_size);
    if (err_code != ERR_FLASH_SUCCESS) {
        htd_free(p_fbx);
        return NULL;
    }
    // 先把配置搬进对象，后面的校验和计算都依赖这些字段
    p_fbx->block_len = p_config->block_len;
    p_fbx->user_data_len = ALIGN_UP(p_config->user_data_len, 4);
    p_fbx->fixed_size_flag = p_config->fixed_size_flag;
    p_fbx->data_len = p_config->data_len;
    // 每条记录尾部多 4 字节提交字, 实际占用的槽长 = data_len + 4
    p_fbx->slot_len = (uint8_t)(p_fbx->data_len + FLASHBOX_SLOT_EXTRA);
    p_fbx->block_count = p_config->block_count;
    p_fbx->p_block = (flashbox_block_t*)(p_fbx + 1);
    p_fbx->last_serials = 0;

    if (flashbox_param_assert(p_fbx, p_fbx->block_count, p_fbx->block_len) != ERR_FLASH_SUCCESS) {
        ASSERT(0);
        htd_free(p_fbx);
        return NULL;
    }
    // data_len 是 7 位位域, 超过 127 会被静默截断成另一个合法值, 必须用配置原值判断
    if ((p_config->data_len > FLASHBOX_DATA_MAX_LEN) || (p_fbx->data_len & 0x03) || (p_fbx->data_len == 0) || (p_fbx->slot_len > FLASHBOX_SLOT_MAX_LEN)) {
        print_error("ftl data init failed. data_len=%d, slot_len=%d", p_config->data_len, p_fbx->slot_len);
        ASSERT(0);
        htd_free(p_fbx);
        return NULL;
    }
    p_fbx->data_count = (p_fbx->block_len - sizeof(block_head_t) - p_fbx->user_data_len) / p_fbx->slot_len;
    htd_memset(p_fbx->p_block, 0xff, sizeof(flashbox_block_t) * p_config->block_count);

    // 第一遍: 找出全表最大的 serials, 给头部撕裂、序号缺失的块留出分配空间
    // 只统计会被第二遍认领的块: 头部首尾字段都对得上, 且 tag 不在保留段
    for (addr=p_flash->start; addr<p_flash->end; addr+=p_flash->erase_unit) {
        htd_memset(&head, 0xff, sizeof(block_head_t));
        htd_flash_read(p_flash, addr, &head, sizeof(block_head_t));
        if (head.magic != m_flashbox_default_magic) {
            continue;
        }
        if (head.addr != flashbox_addr_encode(p_flash, addr)) {
            continue;
        }
        if (head.serials > m_flashbox_serials_max || head.tag >= FLASHBOX_TAG_RESERVED) {
            continue;
        }
        if (head.serials > p_fbx->last_serials) {
            p_fbx->last_serials = head.serials;
        }
    }

    // 第二遍: 按序列号排序建块表. 头部靠首尾两个字段验证:
    // magic 在头(0), addr 在尾(14), 撕裂时尾部先丢, 所以只要 addr 对得上, 整个头就是完整的
    idx = 0;
    for (addr=p_flash->start; addr<p_flash->end; addr+=p_flash->erase_unit) {
        htd_memset(&head, 0xff, sizeof(block_head_t));
        htd_flash_read(p_flash, addr, &head, sizeof(block_head_t));
        if (head.magic != m_flashbox_default_magic) {
            print_debug("no magic. addr=%08x", addr);
            continue;
        }
        if (head.addr != flashbox_addr_encode(p_flash, addr)) {
            // 尾部的 addr 对不上: 头部没写完(或这块不属于本分区), 整块丢弃.
            // 头在数据之前写, 头不完整必然没有数据; 它占的地址空间会在后续新建块
            // 落到该地址时被擦除回收
            print_warning("head addr mismatch, block dropped. addr=%08x, head.addr=%04x", addr, head.addr);
            continue;
        }
        if (head.serials > m_flashbox_serials_max || head.tag >= FLASHBOX_TAG_RESERVED) {
            // 头没写完的块不可能有数据(头在数据之前写), 直接丢掉:
            // 不建表、不补序号、不写 flash, 地址空间由后续新建块落到该地址时擦除回收
            print_warning("torn head, block dropped. addr=%08x, tag=%04x", addr, head.tag);
            continue;
        }
        htd_memset(&block, 0, sizeof(flashbox_block_t));
        // addr 已和物理地址互验过, 统一用物理地址
        block.addr = flashbox_addr_encode(p_flash, addr);
        block.eidx = 0;
        block.tag = head.tag;
        block.serials = head.serials;
        idx = flashbox_block_insert(p_fbx->p_block, idx, p_fbx->block_count, &block);
        print_warning("serials=%u, tag=%d, addr=%08x, idx=%d", block.serials, block.tag, addr, idx);
    }
    
    // 调整结束位置
    if (idx > 0) {
        for (addr=0; addr<idx; ++addr) {
            flashbox_eidx_adjust(p_fbx, &p_fbx->p_block[addr]);
        }
    } 
    p_fbx->lock = htd_flash_lock_create("flash_box");
    ASSERT(p_fbx->lock);
    htd_flashbox_block_info_print(p_fbx);
    return p_fbx;
}

// @brief 数据初始化
int32_t htd_flashbox_destroy(htd_flashbox_t* p_ftlb)
{
    if (p_ftlb) {
        if (p_ftlb->lock) {
            htd_flash_lock_destroy(p_ftlb->lock);
            p_ftlb->lock = NULL;
        }
        htd_free(p_ftlb);
    }
    return ERR_FLASH_SUCCESS;
}

// @brief 指定序号添加数据, fixed_size_flag 必须为 true, 才能指定index进行添加
// @param tag 标签; index 序号; p_data 数据内容
// @node: 加入的数据p_data 不能全部都是0xff
int32_t htd_flashbox_add(htd_flashbox_t* p_fbx, uint16_t tag, uint16_t index, const void* p_data)
{
    flashbox_block_t* p_block;
    int32_t ret;
    
    ASSERT(NULL != p_data);
    ASSERT(NULL != p_fbx);
    ASSERT(p_fbx->fixed_size_flag);
    
    if (index >= p_fbx->data_count) {
        print_warning("ftl block write failed. index=%d, max=%d", index, p_fbx->data_count);
        return ERR_FLASH_INVALID_ARG;
    }
    // 获取对应的片区
    htd_flash_lock(p_fbx->lock);
    p_block = flashbox_new_block_get(p_fbx, tag);
    if (p_block == NULL) {
        htd_flash_unlock(p_fbx->lock);
        return ERR_FLASH_NO_MEM;
    }
    ret = flashbox_insert(p_fbx, p_block, index, p_data);
    htd_flash_sync(&p_fbx->flash);
    htd_flash_unlock(p_fbx->lock);
    return ret;
}

// @brief 按序添加数据
// @node: 加入的数据p_data 不能全部都是0xff
int32_t htd_flashbox_append(htd_flashbox_t* p_fbx, uint16_t tag, const void* p_data)
{
    flashbox_block_t* p_block;
    int32_t ret;
    
    ASSERT(NULL != p_data);
    ASSERT(NULL != p_fbx);
    
    // 获取对应的片区
    htd_flash_lock(p_fbx->lock);
    p_block = flashbox_new_block_get(p_fbx, tag);
    if (p_block == NULL) {
        htd_flash_unlock(p_fbx->lock);
        return ERR_FLASH_NO_MEM;
    }

    // 计算对应区域位置
    ret = flashbox_append(p_fbx, p_block, p_data);
    htd_flash_sync(&p_fbx->flash);
    //ftl_warming("ret=%d, tag=%d, eidx=%d", ret, tag, p_block->eidx);
    htd_flash_unlock(p_fbx->lock);
    return ret;
}

// @brief 新增一个块
int32_t htd_flashbox_block_add(htd_flashbox_t* p_fbx, uint16_t tag)
{
    flashbox_block_t* p_block;
    
    ASSERT(NULL != p_fbx);

     // 获取对应的片区
    htd_flash_lock(p_fbx->lock);
    p_block = flashbox_new_block_get(p_fbx, tag);
    if (p_block == NULL) {
        htd_flash_unlock(p_fbx->lock);
        return ERR_FLASH_NO_MEM;
    }
    htd_flash_sync(&p_fbx->flash);
    print_warning("tag=%d, eidx=%d", tag, p_block->eidx);
    htd_flash_unlock(p_fbx->lock);
    return ERR_FLASH_SUCCESS;
}

// @brief 添加添加多个日志
bool htd_flashbox_append_lots(htd_flashbox_t* p_fbx, uint16_t tag, const void* p_data, uint16_t unit_len, uint8_t count)
{
    flashbox_block_t* p_block;
    int32_t ret = ERR_FLASH_SUCCESS;
    uint8_t buff[FLASHBOX_DATA_MAX_LEN];      //FIXME
    
    ASSERT(NULL != p_data);
    ASSERT(NULL != p_fbx);
    ASSERT(unit_len <= p_fbx->data_len);
    ASSERT(p_fbx->data_len <= sizeof(buff));
    
    // 获取对应的片区
    htd_flash_lock(p_fbx->lock);
    p_block = flashbox_new_block_get(p_fbx, tag);
    if (p_block == NULL) {
        htd_flash_unlock(p_fbx->lock);
        return false;
    }
    while (count--) {
        htd_memset(buff, 0, sizeof(buff));
        htd_memcpy(buff, p_data, unit_len);
        ret = flashbox_append(p_fbx, p_block, buff);
        if (ret != ERR_FLASH_SUCCESS) {
            break;
        }
        p_data = (uint8_t*)p_data + unit_len;
    }
    htd_flash_sync(&p_fbx->flash);
    htd_flash_unlock(p_fbx->lock);
    return (ret == ERR_FLASH_SUCCESS);
}

// @brief 取一个空闲块: 只分配地址和序号并把要用的区域一次擦干净, 头部留到最后写
// @param data_len 这个块要容纳的记录数据字节数(0 表示只擦 head+user 所在的页)
// @param p_pages 带出擦除的页数, 供写头部时填 user_flag; 不需要可传 NULL
// 这样"建块 -> 拷数据 -> 写头"的过程中掉电时, 这个块没有 magic, 扫描会直接忽略它
static flashbox_block_t* flashbox_block_take(htd_flashbox_t* p_fbx, uint16_t tag, uint32_t data_len, uint32_t* p_pages)
{
    uint32_t i, erase_size, page_count;
    flashbox_block_t* p_block = NULL;
    const flash_handle_t* p_flash = &p_fbx->flash;
    uint32_t addr;

    for (i=0; i<p_fbx->block_count; ++i) {
        if (p_fbx->p_block[i].tag == 0xffff) {
            p_block = &p_fbx->p_block[i];
            break;
        }
    }
    if (p_block == NULL) {
        // 块表满了, 淘汰最老的一个
        flashbox_delete(p_fbx, 0, true);
        i = p_fbx->block_count - 1;
        p_block = &p_fbx->p_block[i];
    }
    if (i == 0) {
        addr = p_fbx->flash.start;
    } else {
        addr = flashbox_addr_decode(p_flash, flashbox_block_addr_get(p_fbx, &p_fbx->p_block[i-1]));
    }

    htd_memset(p_block, 0, sizeof(flashbox_block_t));
    p_block->addr = flashbox_addr_encode(p_flash, addr);
    p_block->tag = tag;
    p_block->eidx = 0;
    p_block->serials = flashbox_serials_next(p_fbx);

    flashbox_remove_same_start_addr_block(p_fbx, tag, addr);
    // 一次擦到位: head + user_data + 待写入的数据. 从低地址往高地址擦,
    // 即使擦到一半掉电, head 页也已经先擦成 0xff, 扫描不会认领这个块
    erase_size = sizeof(block_head_t) + p_fbx->user_data_len + data_len;
    page_count = erase_size / p_flash->erase_unit;
    if (! IS_ERASE_ADDR(erase_size, p_flash->erase_unit)) {
        page_count++;
    }
    htd_flash_range_erase(p_flash, addr, page_count);
    if (p_pages) {
        *p_pages = page_count;
    }
    return p_block;
}

// @brief 将一个块截短
// 做法: 新开一块, 按顺序把前 index 条拷过去, 写完头部(正式 tag)再删旧块.
// 拷贝途中掉电时新块没有头部, 扫描忽略它, 旧块完好; 头部写完后掉电则新旧两块同 tag,
// 扫描按 serials 取新的那块, 内容正好是截短后的结果.
int32_t htd_flashbox_block_trunc(htd_flashbox_t* p_fbx, uint16_t tag, uint32_t index)
{
    flashbox_block_t* p_prev, *p_block, prev;
    uint8_t* p_data;
    uint32_t i, start, unit, raddr, waddr, first_page, pages;

    ASSERT(NULL != p_fbx);

    flash_handle_t* p_flash = &p_fbx->flash;
    htd_flash_lock(p_fbx->lock);
    p_prev = flashbox_block_find(p_fbx, tag);
    if (p_prev == NULL || p_prev->eidx <= index) {
        htd_flash_unlock(p_fbx->lock);
        return ERR_FLASH_SUCCESS;
    }
    // 记下旧块的地址: block_take 可能移动块表, p_prev 会失效, 先拷一份
    htd_memset(&prev, 0, sizeof(prev));
    prev.addr = p_prev->addr;

    // 块头 + 用户数据 + 前 index 条记录占的区域由 block_take 一次擦好, 这里不再重复擦
    p_block = flashbox_block_take(p_fbx, tag, index * p_fbx->slot_len, &pages);
    if (p_block == NULL) {
        htd_flash_unlock(p_fbx->lock);
        return ERR_FLASH_NO_MEM;
    }
    first_page = flashbox_addr_decode(p_flash, p_block->addr);

    // 按槽整体搬: 源块和新块的槽布局一致(用户数据 + 提交字), 连提交字一起拷即可.
    // 中途掉电留下的是一段合法前缀, 且新块还没有 magic, 扫描会忽略它
    unit = 4096 / p_fbx->slot_len;
    if (unit == 0) {
        unit = 1;
    }
    p_data = htd_malloc(unit * p_fbx->slot_len);
    ASSERT(p_data);
    start = 0;
    raddr = flashbox_data_start_addr_get(p_fbx, &prev, 0);
    waddr = flashbox_data_start_addr_get(p_fbx, p_block, 0);
    while (start < index) {
        uint32_t n = index - start;
        uint32_t len;
        if (n > unit) {
            n = unit;
        }
        len = n * p_fbx->slot_len;
        htd_flash_range_read(p_flash, raddr, p_data, (uint16_t)len);
        raddr = htd_flash_next_addr_get(p_flash, raddr, len);
        htd_flash_range_write(p_flash, waddr, p_data, len);
        waddr = htd_flash_next_addr_get(p_flash, waddr, len);
        start += n;
    }
    htd_free(p_data);

    // 头部最后写: 数据搬完这块才可见, user_flag 记下用了几页.
    // 拷贝途中掉电时新块没有 magic, 扫描会忽略它, 旧块完好
    flashbox_head_write(p_fbx, first_page, p_block, pages);
    p_block->eidx = index;

    // 删掉旧块
    for (i=0; i<p_fbx->block_count; ++i) {
        if (p_fbx->p_block[i].tag == tag && p_fbx->p_block[i].addr == prev.addr) {
            flashbox_delete(p_fbx, i, true);
            break;
        }
    }
    htd_flash_sync(p_flash);
    htd_flash_unlock(p_fbx->lock);
    return ERR_FLASH_SUCCESS;
}

// @brief 指定序号读取数据
int32_t htd_flashbox_get(htd_flashbox_t* p_fbx, uint16_t tag, uint16_t index, void* p_data)
{
    uint32_t raddr;
    int32_t ret;
    flashbox_block_t* p_block;
    
    // 参数判断
    ASSERT(NULL != p_data);
    ASSERT(NULL != p_fbx);
    
    // 查找对应的片
    htd_flash_lock(p_fbx->lock);
    p_block = flashbox_block_find(p_fbx, tag);
    if (p_block == NULL) {
        htd_flash_unlock(p_fbx->lock);
        print_warning("can't find block. tag=%d", tag);
        return ERR_FLASH_FAILED;
    }
    if (index >= p_block->eidx) {
        htd_flash_unlock(p_fbx->lock);
        htd_memset(p_data, 0xff, p_fbx->data_len);
        print_warning("index=%d, eidx=%d", index, p_block->eidx);
        return ERR_FLASH_SUCCESS;
    }
    // 读取对应区域数据
    raddr = flashbox_data_start_addr_get(p_fbx, p_block, index);
    ret = flashbox_record_read(p_fbx, raddr, p_data);
    if (ret != ERR_FLASH_SUCCESS) {
        // 写入途中掉电: 这条记录作废, 填 0xff 交给上层(上报时按 0 处理), 不回写也不重试
        print_warning("torn record. tag=%d, index=%d, addr=%08x", tag, index, raddr);
    }
    htd_flash_unlock(p_fbx->lock);
    return ret;
}

// @brief 获取片区最大序列号
// @return 返回0表明不存在该tag对应的片区
uint16_t htd_flashbox_max_serials_get(htd_flashbox_t* p_fbx, uint16_t tag)
{
    uint16_t idx = 0;
    flashbox_block_t* p_block;
    
    ASSERT(NULL != p_fbx);

    // 查找对应地址
    htd_flash_lock(p_fbx->lock);
    p_block = flashbox_block_find(p_fbx, tag);
    if (p_block) {
        idx = p_block->eidx;
    }
    htd_flash_unlock(p_fbx->lock);
    return idx;
}

// @brief 轮训获取标签
uint16_t htd_flashbox_tag_get(const htd_flashbox_t* p_fbx, uint16_t tag, bool is_forward)
{
    uint16_t dst_tag = 0xffff;
    
    ASSERT(NULL != p_fbx);
    
    htd_flash_lock(p_fbx->lock);
    if (is_forward) {
        for (uint32_t i=0; i<p_fbx->block_count; ++i) {
            if (tag == FLASHBOX_TAG_INVALID) {
                if (p_fbx->p_block[i].tag != FLASHBOX_TAG_INVALID) {
                    dst_tag = p_fbx->p_block[i].tag;
                    break;
                }
            } else {
                if (tag == p_fbx->p_block[i].tag) {
                    tag = 0xffff;
                }
            }
        }
    } else {
        int32_t i = p_fbx->block_count - 1;
        for (; i>=0; --i) {
            if (tag == FLASHBOX_TAG_INVALID) {
                if (p_fbx->p_block[i].tag != FLASHBOX_TAG_INVALID) {
                    dst_tag = p_fbx->p_block[i].tag;
                    break;
                }
            } else {
                if (tag == p_fbx->p_block[i].tag) {
                    tag = 0xffff;
                }
            }
        }
    }
    htd_flash_unlock(p_fbx->lock);
    return dst_tag;
}

// @brief 获取最后的标签
uint16_t htd_flashbox_last_tag_get(const htd_flashbox_t* p_fbx)
{
    uint32_t i;
    uint16_t tag = 0xffff;
    
    ASSERT(NULL != p_fbx);
    
    htd_flash_lock(p_fbx->lock);
    for (i=0; i<p_fbx->block_count; ++i) {
        if (p_fbx->p_block[i].tag == FLASHBOX_TAG_INVALID) {
            break;
        }
        tag = p_fbx->p_block[i].tag;
    }
    htd_flash_unlock(p_fbx->lock);
    return tag;
}

// @brief 获取最后一个数值
int32_t htd_flashbox_last_get(htd_flashbox_t* p_fbx, uint16_t tag, void* p_data)
{
    uint32_t raddr;
    int32_t ret;
    flashbox_block_t* p_block;
    
    // 参数判断
    ASSERT(NULL != p_data);
    ASSERT(NULL != p_fbx);
    
    // 查找对应的片
    htd_flash_lock(p_fbx->lock);
    p_block = flashbox_block_find(p_fbx, tag);
    if (p_block == NULL) {
        htd_flash_unlock(p_fbx->lock);
        print_warning("can't find block. tag=%d", tag);
        return ERR_FLASH_FAILED;
    }
    if (p_block->eidx == 0) {
        // 空块没有"最后一条", eidx-1 会回绕成 0xffff 读到别的片区去
        htd_flash_unlock(p_fbx->lock);
        htd_memset(p_data, 0xff, p_fbx->data_len);
        print_warning("empty block. tag=%d", tag);
        return ERR_FLASH_FAILED;
    }
    // 读取对应区域数据
    raddr = flashbox_data_start_addr_get(p_fbx, p_block, p_block->eidx - 1);
    ret = flashbox_record_read(p_fbx, raddr, p_data);
    if (ret != ERR_FLASH_SUCCESS) {
        print_warning("torn record. tag=%d, index=%d, addr=%08x", tag, p_block->eidx - 1, raddr);
    }
    htd_flash_unlock(p_fbx->lock);
    return ret;
}

// @brief 是否存在某个片区
bool htd_flashbox_block_check(htd_flashbox_t* p_fbx, uint16_t tag)
{
    flashbox_block_t* p_block;
    ASSERT(NULL != p_fbx);
    
    htd_flash_lock(p_fbx->lock);
    p_block = flashbox_block_find(p_fbx, tag);
    htd_flash_unlock(p_fbx->lock);
    return (p_block != NULL);
}

// @brief 获取某个片区最后一条记录的序号
bool htd_flashbox_block_serials_get(htd_flashbox_t* p_fbx, uint16_t tag, uint16_t* p_eidx)
{
    flashbox_block_t* p_block;
    
    ASSERT(NULL != p_fbx);
    
    htd_flash_lock(p_fbx->lock);
    p_block = flashbox_block_find(p_fbx, tag);
    if (p_block) {
        if (p_block->eidx == 0) {
            htd_flash_unlock(p_fbx->lock);
            return false;
        }
        if (p_eidx) {
            *p_eidx = p_block->eidx - 1;
        }
    }
    htd_flash_unlock(p_fbx->lock);
    return (p_block != NULL);
}

// @brief 擦除整块数据
int32_t htd_flashbox_clear(htd_flashbox_t* p_fbx)
{
    uint32_t i;
    ASSERT(NULL != p_fbx);
    
    htd_flash_lock(p_fbx->lock);
    for (i=0; i<p_fbx->block_count; ++i) {
        flashbox_delete(p_fbx, i, false);
    }
    htd_flash_sync(&p_fbx->flash);
    htd_flash_unlock(p_fbx->lock);
    return ERR_FLASH_SUCCESS;
}

// @brief 擦除一片数据
void htd_flashbox_block_clear(htd_flashbox_t* p_fbx, uint16_t tag)
{
    uint32_t i;
    
    ASSERT(NULL != p_fbx);
    
    htd_flash_lock(p_fbx->lock);
    for (i=0; i<p_fbx->block_count; ++i) {
        if (p_fbx->p_block[i].tag == tag) {
            flashbox_delete(p_fbx, i, true);
            break;
        }
    }
    htd_flash_sync(&p_fbx->flash);
    htd_flash_unlock(p_fbx->lock);
}

// @brief 获取用户数据
int32_t htd_flashbox_user_data_read(htd_flashbox_t* p_fbx, uint16_t tag, uint32_t offset, void* p_data, uint16_t data_size)
{
    int32_t ret = 0;
    uint32_t addr;
    flashbox_block_t* p_block;
    
    ASSERT(p_fbx);
    ASSERT(p_fbx->user_data_len > 0);
    ASSERT(p_data);
    ASSERT(data_size + offset <= p_fbx->user_data_len);
    // 底层读写要求地址和长度 4 字节对齐, 不满足时驱动会直接拒绝, 这里先卡住
    ASSERT((offset & 0x03) == 0 && (data_size & 0x03) == 0);
    
    htd_flash_lock(p_fbx->lock);
    p_block = flashbox_block_find(p_fbx, tag);
    if (p_block) {
        addr = flashbox_addr_decode(&p_fbx->flash, p_block->addr);
        addr += sizeof(block_head_t) + offset;
        ret = htd_flash_read(&p_fbx->flash, addr, p_data, data_size);
    }
    htd_flash_unlock(p_fbx->lock);
    return ret;
}

// @brief 写入用户数据
int32_t htd_flashbox_user_data_write(htd_flashbox_t* p_fbx, uint16_t tag, uint32_t offset, const void* p_data, uint16_t data_len)
{
    int32_t ret = 0;
    uint32_t addr;
    flashbox_block_t* p_block;
    uint32_t remain_len;
    
    ASSERT(p_fbx);
    ASSERT(p_data);
    ASSERT(data_len + offset <= p_fbx->user_data_len);
    // 底层读写要求地址和长度 4 字节对齐, 不满足时驱动会直接拒绝, 这里先卡住
    ASSERT((offset & 0x03) == 0 && (data_len & 0x03) == 0);

    flash_handle_t* p_flash = &p_fbx->flash;
    htd_flash_lock(p_fbx->lock);
    p_block = flashbox_block_find(p_fbx, tag);
    if (p_block && data_len) {
        addr = flashbox_addr_decode(p_flash, p_block->addr);
        addr += sizeof(block_head_t) + offset;
        remain_len = p_fbx->user_data_len - offset;
        
        uint8_t* p_buff = htd_malloc(remain_len);
        ASSERT(p_buff);
        htd_memset(p_buff, 0, remain_len);
        htd_flash_read(p_flash, addr, p_buff, remain_len);
        if (htd_flash_mem_allof(p_buff, 0xff, data_len)) {
            ret = htd_flash_write(p_flash, addr, p_data, data_len);
            htd_flash_sync(p_flash);
        }
        htd_free(p_buff);
    }
    htd_flash_unlock(p_fbx->lock);
    return ret;
}


// @brief 打印所有片区信息
void htd_flashbox_block_info_print(htd_flashbox_t* p_fbx)
{
    uint32_t i;
    flashbox_block_t* p_block;
    ASSERT(NULL != p_fbx);
    
    print_debug("------------------------------------------------------");
    flash_handle_t* p_flash = &p_fbx->flash;
    htd_flash_lock(p_fbx->lock);
    print_debug("ftlb info: start=%08x, end=%08x, data_len=%d, data_count=%d", 
        p_flash->start, p_flash->end, p_fbx->data_len, p_fbx->data_count);
    print_debug("           block_len=%d", p_fbx->block_len);
    for (i=0; i<p_fbx->block_count; ++i) {
        p_block = &p_fbx->p_block[i];
        if (p_block->tag == 0xffff) {
            break;
        }
        print_debug("block[%p]: addr=%08x, tag=%u, eidx=%4d, serials=%u", p_block, 
                  flashbox_addr_decode(p_flash, p_block->addr), p_block->tag, p_block->eidx, p_block->serials);
    }
    htd_flash_unlock(p_fbx->lock);
    print_debug("------------------------------------------------------");
}

// @brief 连续读取多个数据
// @param pos 偏移几个字节, len 获取几个字节
int32_t htd_flashbox_get_lots_continuity(htd_flashbox_t* p_fbx, uint16_t tag, uint32_t index, uint8_t* p_data, uint8_t pos, uint8_t len, uint32_t* p_count, bool* p_is_end)
{
    flashbox_block_t* p_block;
    uint32_t raddr;
    uint8_t buff[FLASHBOX_DATA_MAX_LEN];
    uint32_t read_count, real_cnt;
    int32_t ret = ERR_FLASH_SUCCESS;
    
    // 参数判断
    ASSERT(NULL != p_fbx);
    ASSERT(NULL != p_data);
    ASSERT(NULL != p_count);

    read_count = *p_count;
    *p_count = 0;
    htd_flash_lock(p_fbx->lock);
    if (pos + len > p_fbx->data_len) {
        htd_flash_unlock(p_fbx->lock);
        print_error("pos=%d, len=%d, data_len=%d", pos, len, p_fbx->data_len);
        return ERR_FLASH_INVALID_ARG;
    }
    // 查找对应地址
    p_block = flashbox_block_find(p_fbx, tag);
    if (p_block == NULL) {
        htd_flash_unlock(p_fbx->lock);
        print_warning("can't find start addr. tag=%d", tag);
        return ERR_FLASH_FAILED;
    }
    
    // 计算对应区域位置
    if (index >= p_block->eidx) {
        if (p_is_end) {
            *p_is_end = true;
        }
        htd_flash_unlock(p_fbx->lock);
        return ERR_FLASH_SUCCESS;
    }
    if (read_count > p_block->eidx - index) {
        read_count = p_block->eidx - index;
    }
    if (read_count == 0) {
        if (p_is_end) {
            *p_is_end = true;
        }
        htd_flash_unlock(p_fbx->lock);
        return ERR_FLASH_SUCCESS;
    }
    // 逐条读取: 撕裂的记录填 0xff 后继续, 不中断整批
    real_cnt = 0;
    while (read_count) {
        htd_memset(buff, 0xff, p_fbx->data_len);
        raddr = flashbox_data_start_addr_get(p_fbx, p_block, (uint16_t)index);
        flashbox_record_read(p_fbx, raddr, buff);
        htd_memcpy(p_data, &buff[pos], len);
        p_data += len;
        index++;
        read_count--;
        real_cnt++;
    }

    *p_count = real_cnt;
    if (p_is_end) {
        *p_is_end = (index >= p_block->eidx) ? true : false;
    }
    print_debug("real_cnt=%d, eidx=%d, index=%u", real_cnt, p_block->eidx, index);

    htd_flash_unlock(p_fbx->lock);
    return ret;
}

// @brief 计算一个块有多大
uint32_t htd_flashbox_block_size_get(uint32_t data_size, uint32_t user_size, uint32_t erase_unit)
{
    erase_unit--;
    data_size += user_size + sizeof(block_head_t);
    data_size += erase_unit;
    data_size &= ~erase_unit;
    return data_size;
}

// @brief 增加一整片的数据(一条一条添加，对内存要求较低，速度较慢)
int32_t htd_flashbox_add_block_data(htd_flashbox_t* p_fbx, uint16_t tag, const void* p_data, int32_t data_len, uint8_t pos, uint8_t len)
{
    flashbox_block_t* p_block;
    uint8_t* p_fdata;
    int32_t ret = ERR_FLASH_SUCCESS;

    ASSERT(p_fbx);
    ASSERT(p_data && data_len > len);

    if (pos + len > p_fbx->data_len) {
        return ERR_FLASH_INVALID_ARG;
    }
    p_fdata = htd_malloc(p_fbx->data_len);
    ASSERT(p_fdata);
    htd_memset(p_fdata, 0xff, p_fbx->data_len);

    htd_flashbox_block_clear(p_fbx, tag);
    htd_flash_lock(p_fbx->lock);
    p_block = flashbox_new_block_get(p_fbx, tag);
    while (data_len > 0) {
        htd_memcpy(&p_fdata[pos], p_data, len);
        ret = flashbox_insert(p_fbx, p_block, p_block->eidx, p_fdata);
        if (ERR_FLASH_SUCCESS != ret) {
            print_error("ftlb write data failed. ret=%d", ret);
            break;
        }
        data_len -= len;
        p_data = (const void*)((uint8_t*)p_data + len);
    }
    htd_flash_sync(&p_fbx->flash);
    htd_flash_unlock(p_fbx->lock);
    
    htd_free(p_fdata);
    return ret;
}

// @brief 快速增加一整片的数据(p_data 数据已经整理好，一次性写入，速度较快)
// @node 每条记录整槽一次写(用户数据 + 4 字节提交字), 擦页一次做完
int32_t htd_flashbox_fast_add_block_data(htd_flashbox_t* p_fbx, uint16_t tag, const void* p_data, int32_t data_len)
{
    flashbox_block_t* p_block;
    uint32_t addr, waddr, count, i;

    ASSERT(p_fbx);
    ASSERT(p_data && data_len >= p_fbx->data_len);
    ASSERT((data_len % (int32_t)p_fbx->data_len) == 0);
    ASSERT(data_len <= (int32_t)(p_fbx->data_count * p_fbx->data_len));

    flash_handle_t* p_flash = &p_fbx->flash;
    count = (uint32_t)data_len / p_fbx->data_len;
    htd_flashbox_block_clear(p_fbx, tag);
    htd_flash_lock(p_fbx->lock);
    p_block = flashbox_new_block_get(p_fbx, tag);
    // 擦除需要写入的数据区间: head+user 所在的页已经由建块擦过, 从下一页开始,
    // 一直擦到数据结束所在的页(包括只写了一半的最后一页)
    addr = flashbox_data_start_addr_get(p_fbx, p_block, 0);
    if (count) {
        uint32_t first, last, cur;
        first = ERASE_ADDR(addr, p_flash->erase_unit);
        last = addr + count * p_fbx->slot_len - 1;
        if (last >= p_flash->end) {
            last = last - p_flash->end + p_flash->start;
        }
        last = ERASE_ADDR(last, p_flash->erase_unit);
        // 数据只落在 head 页内时(first == last)没有额外的页要擦, 否则从下一页依次擦到结束页
        if (first != last) {
            cur = first;
            do {
                cur = htd_flash_next_page_addr_get(p_flash, cur);
                htd_flash_erase(p_flash, cur);
                flashbox_user_flag_update(p_fbx, p_block, cur);
            } while (cur != last);
        }
    }
    
    // 写入整块数据: 逐条写, 每条整槽一次写(用户数据 + 提交字)
    for (i = 0; i < count; ++i) {
        waddr = flashbox_data_start_addr_get(p_fbx, p_block, (uint16_t)i);
        flashbox_record_write(p_fbx, waddr, (const uint8_t*)p_data + i * p_fbx->data_len);
    }
    p_block->eidx = (uint16_t)count;
    htd_flash_sync(p_flash);
    htd_flash_unlock(p_fbx->lock);
    return ERR_FLASH_SUCCESS;
}

// @brief 读取多个数据(可以间隔的读)
// @param inter 间隔多长, pos 偏移几个字节, len 获取几个字节
// @node 未做压测
int32_t htd_flashbox_get_lots(htd_flashbox_t* p_fbx, uint16_t tag, uint16_t index, uint8_t* p_data, uint32_t ftlb_info, uint32_t* p_count, bool* p_is_end)
{
    flashbox_block_t* p_block;
    uint32_t raddr;
    uint8_t buff[FLASHBOX_DATA_MAX_LEN];
    uint32_t read_count, i;
    int32_t ret = ERR_FLASH_SUCCESS;
    uint16_t real_cnt;
    uint8_t inter, pos, len;

    ASSERT(p_fbx);
    ASSERT(p_data && p_count);

    read_count = *p_count;
    *p_count = 0;
    // 参数判断
    inter = (ftlb_info >> 16) & 0xff;
    pos = (ftlb_info >> 8) & 0xff;
    len = ftlb_info & 0xff;
    if (inter == 0) {
        print_error("inter=%d", inter);
        return ERR_FLASH_INVALID_ARG;
    }

    htd_flash_lock(p_fbx->lock);
    if (pos + len > p_fbx->data_len) {
        htd_flash_unlock(p_fbx->lock);
        print_error("pos=%d, len=%d, data_len=%d", pos, len, p_fbx->data_len);
        return ERR_FLASH_INVALID_ARG;
    }

    // 查找对应地址
    p_block = flashbox_block_find(p_fbx, tag);
    if (p_block == NULL) {
        htd_flash_unlock(p_fbx->lock);
        print_error("can't find start addr.");
        return ERR_FLASH_FAILED;
    }

    // 读取数据: 撕裂的记录填 0xff 后继续
    real_cnt = 0;
    for (i=0; i<read_count; i++) {
        if (index >= p_block->eidx) {
            break;
        }
        htd_memset(buff, 0xff, p_fbx->data_len);
        raddr = flashbox_data_start_addr_get(p_fbx, p_block, index);
        flashbox_record_read(p_fbx, raddr, buff);
        htd_memcpy(p_data, &buff[pos], len);
        p_data += len;
        index += inter;
        real_cnt++;
    }
    *p_count = real_cnt;
    if (p_is_end) {
        *p_is_end = (index >= p_block->eidx) ? true : false;
    }
    print_debug("real_cnt=%d, eidx=%d, index=%d, read_count=%d", real_cnt, p_block->eidx, index, read_count);
    htd_flash_unlock(p_fbx->lock);
    return ret;
}


#endif /*defined(HTD_FLASH_BOX_ENABLE)*/

