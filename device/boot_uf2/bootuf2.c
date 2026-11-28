/*
 * Copyright (c) 2024, sakumisu
 * Copyright (c) 2024, Egahp
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#define DEBUG_LVL       4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "bootuf2"
#include "htd_task.h"
#include "bootuf2.h"
//#include "usbd_core.h"

char file_INFO[] = {
    "CherryUSB UF2 BOOT\r\n"
    "Model: " CONFIG_PRODUCT "\r\n"
    "Board-ID: " CONFIG_BOARD "\r\n"
};

/*!< define DBRs */
static const bootuf2_DBR_t m_bootuf2_DBR = {
    .JMPInstruction = { 0xEB, 0x3C, 0x90 },
    .OEM = "UF2 UF2 ",
    .BPB = {
        .BytesPerSector = CONFIG_BOOTUF2_SECTOR_SIZE,
        .SectorsPerCluster = CONFIG_BOOTUF2_SECTOR_PER_CLUSTER,
        .ReservedSectors = CONFIG_BOOTUF2_SECTOR_RESERVED,
        .NumberOfFAT = CONFIG_BOOTUF2_NUM_OF_FAT,
        .RootEntries = CONFIG_BOOTUF2_ROOT_ENTRIES,
        .Sectors = (BOOTUF2_SECTORS(0) > 0xFFFF) ? 0 : BOOTUF2_SECTORS(0),
        .MediaDescriptor = 0xF8,
        .SectorsPerFAT = BOOTUF2_SECTORS_PER_FAT(0),
        .SectorsPerTrack = 1,
        .Heads = 1,
        .HiddenSectors = 0,
        .SectorsOver32MB = (BOOTUF2_SECTORS(0) > 0xFFFF) ? BOOTUF2_SECTORS(0) : 0,
        .BIOSDrive = 0x80,
        .Reserved = 0,
        .ExtendBootSignature = 0x29,
        .VolumeSerialNumber = 0x00420042,
        .VolumeLabel = "HTD-DFU",
        .FileSystem = "FAT16  ",
    },
};

// @brief 拷贝文件名字
static void fname_copy(char *dst, char const *src, uint16_t len)
{
    for (size_t i=0; i<len; ++i) {
        if (*src) {
            *dst++ = *src++;
        } else {
            *dst++ = ' ';
        }
    }
}

static void fcalculate_cluster(bootuf2_data_t *p_ctx)
{
    /*!< init files cluster */
    uint16_t cluster_beg = 2;
    for (int i=0; i<ARRAY_COUNT(p_ctx->files); i++) {
        p_ctx->files[i].ClusterBeg = cluster_beg;
        p_ctx->files[i].ClusterEnd = -1 + cluster_beg + BOOTUF2_DIVCEIL(p_ctx->files[i].FileSize, p_ctx->DBR->BPB.BytesPerSector * p_ctx->DBR->BPB.SectorsPerCluster);
        cluster_beg = p_ctx->files[i].ClusterEnd + 1;
    }
}

static int ffind_by_cluster(bootuf2_data_t *p_ctx, uint32_t cluster)
{
    if (cluster >= 0xFFF0) {
        return -1;
    }
    for (uint32_t i=0; i<ARRAY_COUNT(p_ctx->files); i++) {
        if ((p_ctx->files[i].ClusterBeg <= cluster) && (cluster <= p_ctx->files[i].ClusterEnd)) {
            return i;
        }
    }
    return -1;
}

// @brief 查看是否可写
static bool bootuf2block_check_writable(bootuf2_state_t *p_state, struct bootuf2_BLOCK *uf2, uint32_t block_max)
{
    if (uf2->NumberOfBlock) {
        if (uf2->BlockIndex < block_max) {
            uint8_t mask = 1 << (uf2->BlockIndex % 8);
            uint32_t pos = uf2->BlockIndex / 8;
            if ((p_state->Mask[pos] & mask) == 0) {
                return true;
            }
        }
    }
    return false;
}

// @brief 
static void bootuf2block_state_update(bootuf2_state_t *p_state, struct bootuf2_BLOCK *uf2, uint32_t block_max)
{
    if (uf2->NumberOfBlock) {
        if (p_state->NumberOfBlock != uf2->NumberOfBlock) {
            if ((uf2->NumberOfBlock >= BOOTUF2_BLOCKSMAX) || p_state->NumberOfBlock) {
                /*!< uf2 block only can be update once */
                /*!< this will cause never auto reboot */
                p_state->NumberOfBlock = 0xffffffff;
            } else {
                p_state->NumberOfBlock = uf2->NumberOfBlock;
            }
        }
        if (uf2->BlockIndex < block_max) {
            uint8_t mask = 1 << (uf2->BlockIndex % 8);
            uint32_t pos = uf2->BlockIndex / 8;
            if ((p_state->Mask[pos] & mask) == 0) {
                p_state->Mask[pos] |= mask;
                p_state->NumberOfWritten++;
            }
        }
    }
    print_debug("UF2 block total %d written %d index %d", uf2->NumberOfBlock, p_state->NumberOfWritten, uf2->BlockIndex);
}

static bool bootuf2block_state_check(bootuf2_state_t *p_state)
{
    return (p_state->NumberOfWritten >= p_state->NumberOfBlock) && p_state->NumberOfBlock;
}

// @brief 
static int bootuf2_flash_flush(bootuf2_data_t *p_ctx)
{
    if (p_ctx->cached_bytes == 0) {
        return 0;
    }
    int err = p_ctx->flash_write_handle(p_ctx->cached_address, p_ctx->cache, p_ctx->cached_bytes);
    if (err) {
        print_error("UF2 slot flash write error %d at offset %08lx len %d.", err, p_ctx->cached_address, p_ctx->cached_bytes);
        return -1;
    }
    p_ctx->cached_bytes = 0;
    return 0;
}

// @brief 
static int bootuf2_flash_write_internal(bootuf2_data_t *p_ctx, struct bootuf2_BLOCK *uf2)
{
    /*!< 1.cache not empty and address not continue */
    /*!< 2.cache full */
    if ((p_ctx->cached_bytes && ((p_ctx->cached_address + p_ctx->cached_bytes) != uf2->TargetAddress)) || (p_ctx->cached_bytes == sizeof(p_ctx->cache))) {
        int err = bootuf2_flash_flush(p_ctx);
        if (err) {
            return err;
        }
    }
    /*!< write len always is 256, cache_size always is a multiple of 256 */
    htd_memcpy(p_ctx->cache + p_ctx->cached_bytes, uf2->Data, uf2->PayloadSize);
    p_ctx->cached_address = uf2->TargetAddress - p_ctx->cached_bytes;
    p_ctx->cached_bytes += uf2->PayloadSize;
    return 0;
}

// @brief 初始化
void bootuf2_init(bootuf2_data_t *p_ctx, flash_write_handle_t flash_write_handle)
{
    if (p_ctx == NULL || flash_write_handle == NULL) {
        print_error("param error. p_ctx=%p, flash_write_handle=%p", p_ctx, flash_write_handle);
        return;
    }
    
    static const char file_ID__[12] = BOOTUF2_FAMILYID_ARRAY;
    htd_memset(p_ctx, 0, sizeof(bootuf2_data_t));
    p_ctx->DBR = &m_bootuf2_DBR;
    p_ctx->state.Enable = 1;
    p_ctx->files[0].Name = file_ID__;
    p_ctx->files[0].Content = NULL;
    p_ctx->files[0].FileSize = 0;
    p_ctx->files[1].Name = "INFO_UF2TXT";
    p_ctx->files[1].Content = file_INFO;
    p_ctx->files[1].FileSize = sizeof(file_INFO) - 1;
    fcalculate_cluster(p_ctx);
    p_ctx->cached_bytes = 0;
    p_ctx->cached_address = 0;
    p_ctx->flash_write_handle = flash_write_handle;
}

// @brief 扇区写入
int bootuf2_read_sector(bootuf2_data_t *p_ctx, uint32_t start_sector, uint8_t *buff, uint32_t sector_count)
{
    while (sector_count) {
        htd_memset(buff, 0, p_ctx->DBR->BPB.BytesPerSector);
        uint32_t sector_relative = start_sector;
        if (start_sector == BOOTUF2_SECTOR_DBR_END) {
            /*!< DBR sector */
            htd_memcpy(buff, p_ctx->DBR, sizeof(bootuf2_DBR_t));
            buff[510] = 0x55;
            buff[511] = 0xaa;
        } else if (start_sector < BOOTUF2_SECTOR_FAT_END(p_ctx->DBR)) {
            /*!< FAT sector */
            uint16_t *buff16 = (uint16_t*)buff;
            sector_relative -= BOOTUF2_SECTOR_RSVD_END(p_ctx->DBR);
            /*!< Perform the same operation on all FAT tables */
            while (sector_relative >= p_ctx->DBR->BPB.SectorsPerFAT) {
                sector_relative -= p_ctx->DBR->BPB.SectorsPerFAT;
            }
            uint16_t cluster_unused = p_ctx->files[ARRAY_COUNT(p_ctx->files) - 1].ClusterEnd + 1;
            uint16_t cluster_absolute_first = sector_relative * BOOTUF2_FAT16_PER_SECTOR(p_ctx->DBR);
            /*!< cluster used link to chain, or unsed */
            for (uint16_t i=0, cluster_absolute=cluster_absolute_first; i<BOOTUF2_FAT16_PER_SECTOR(p_ctx->DBR); i++, cluster_absolute++) {
                if (cluster_absolute >= cluster_unused) {
                    buff16[i] = 0;
                } else {
                    buff16[i] = cluster_absolute + 1;
                }
            }
            /*!< cluster 0 and 1 */
            if (sector_relative == 0) {
                buff[0] = p_ctx->DBR->BPB.MediaDescriptor;
                buff[1] = 0xff;
                buff16[1] = 0xffff;
            }
            /*!< cluster end of file */
            for (uint32_t i=0; i<ARRAY_COUNT(p_ctx->files); i++) {
                uint16_t cluster_file_last = p_ctx->files[i].ClusterEnd;
                if (cluster_file_last >= cluster_absolute_first) {
                    uint16_t idx = cluster_file_last - cluster_absolute_first;
                    if (idx < BOOTUF2_FAT16_PER_SECTOR(p_ctx->DBR)) {
                        buff16[idx] = 0xffff;
                    }
                }
            }
        } else if (start_sector < BOOTUF2_SECTOR_ROOT_END(p_ctx->DBR)) {
            /*!< root entries */
            sector_relative -= BOOTUF2_SECTOR_FAT_END(p_ctx->DBR);
            struct bootuf2_ENTRY *ent = (void *)buff;
            int remain_entries = BOOTUF2_ENTRY_PER_SECTOR(p_ctx->DBR);
            uint32_t file_index_first;

            /*!< volume label entry */
            if (sector_relative == 0) {
                fname_copy(ent->Name, (char const *)p_ctx->DBR->BPB.VolumeLabel, 11);
                ent->Attribute = 0x28;
                ent++;
                remain_entries--;
                file_index_first = 0;
            } else {
                /*!< -1 to account for volume label in first sector */
                file_index_first = sector_relative * BOOTUF2_ENTRY_PER_SECTOR(p_ctx->DBR) - 1;
            }
            for (uint32_t idx=file_index_first; (remain_entries > 0) && (idx < ARRAY_COUNT(p_ctx->files)); idx++, ent++) {
                const uint32_t cluster_beg = p_ctx->files[idx].ClusterBeg;
                const bootuf2_file_t *f = &p_ctx->files[idx];
                if ((0 == f->FileSize) && (0 != idx)) {
                    continue;
                }
                fname_copy(ent->Name, f->Name, 11);
                ent->Attribute = 0x05;
                ent->CreateTimeTeenth = BOOTUF2_SECONDS_INT % 2 * 100;
                ent->CreateTime = BOOTUF2_DOS_TIME;
                ent->CreateDate = BOOTUF2_DOS_DATE;
                ent->LastAccessDate = BOOTUF2_DOS_DATE;
                ent->FirstClustH16 = cluster_beg >> 16;
                ent->UpdateTime = BOOTUF2_DOS_TIME;
                ent->UpdateDate = BOOTUF2_DOS_DATE;
                ent->FirstClustL16 = cluster_beg & 0xffff;
                ent->FileSize = f->FileSize;
            }
        } else if (start_sector < BOOTUF2_SECTOR_DATA_END(p_ctx->DBR)) {
            // /*!< data */
            sector_relative -= BOOTUF2_SECTOR_ROOT_END(p_ctx->DBR);
            int fid = ffind_by_cluster(p_ctx, 2 + sector_relative / p_ctx->DBR->BPB.SectorsPerCluster);
            if (fid >= 0) {
                const bootuf2_file_t *f = &p_ctx->files[fid];
                uint32_t sector_relative_file = sector_relative - (p_ctx->files[fid].ClusterBeg - 2) * p_ctx->DBR->BPB.SectorsPerCluster;
                size_t fcontent_offset = sector_relative_file * p_ctx->DBR->BPB.BytesPerSector;
                size_t fcontent_length = f->FileSize;
                if (fcontent_length > fcontent_offset) {
                    const void *src = (void*)((uint8_t*)(f->Content) + fcontent_offset);
                    size_t copy_size = fcontent_length - fcontent_offset;
                    if (copy_size > p_ctx->DBR->BPB.BytesPerSector) {
                        copy_size = p_ctx->DBR->BPB.BytesPerSector;
                    }
                    htd_memcpy(buff, src, copy_size);
                }
            }
        }
        /*!< unknown sector, ignore */
        start_sector++;
        sector_count--;
        buff += p_ctx->DBR->BPB.BytesPerSector;
    }
    return 0;
}

// @brief 扇区写入
int bootuf2_write_sector(bootuf2_data_t *p_ctx, uint32_t start_sector, const uint8_t *buff, uint32_t sector_count)
{
    while (sector_count) {
        struct bootuf2_BLOCK *uf2 = (void *)buff;
        if ((uf2->MagicStart0 == BOOTUF2_MAGIC_START0) && (uf2->MagicStart1 == BOOTUF2_MAGIC_START1) &&
              (uf2->MagicEnd == BOOTUF2_MAGIC_END) && (uf2->Flags & BOOTUF2_FLAG_FAMILID_PRESENT) &&
              !(uf2->Flags & BOOTUF2_FLAG_NOT_MAIN_FLASH)) {
            if (uf2->FamilyID == CONFIG_BOOTUF2_FAMILYID) {
                if (bootuf2block_check_writable(&p_ctx->state, uf2, CONFIG_BOOTUF2_FLASHMAX)) {
                    bootuf2_flash_write_internal(p_ctx, uf2);
                    bootuf2block_state_update(&p_ctx->state, uf2, CONFIG_BOOTUF2_FLASHMAX);
                } else {
                    print_debug("UF2 block %d already written", uf2->BlockIndex);
                }
            } else {
                print_debug("UF2 block illegal id %08x", uf2->FamilyID);
            }
        }
        start_sector++;
        sector_count--;
        buff += p_ctx->DBR->BPB.BytesPerSector;
    }
    return 0;
}

// @brief 获取扇区大小
uint16_t bootuf2_get_sector_size(bootuf2_data_t *p_ctx)
{
    return p_ctx->DBR->BPB.BytesPerSector;
}

// @brief 获取扇区数量
uint32_t bootuf2_get_sector_count(bootuf2_data_t *p_ctx)
{
    return p_ctx->DBR->BPB.SectorsOver32MB + p_ctx->DBR->BPB.Sectors;
}

// @brief 
bool bootuf2_is_write_done(bootuf2_data_t *p_ctx)
{
    if (bootuf2block_state_check(&p_ctx->state)) {
        bootuf2_flash_flush(p_ctx);
        print_debug("UF2 update ok");
        return true;
    } else {
        return false;
    }
}

