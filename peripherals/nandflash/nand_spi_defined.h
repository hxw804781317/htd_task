// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _NAND_SPI_DEFINED_H_
#define _NAND_SPI_DEFINED_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif


//////////////////////////////////////////////////////////////////////
// 命令
#define CMD_SET_REGISTER    0x1F
#define CMD_READ_REGISTER   0x0F
#define CMD_WRITE_ENABLE    0x06
#define CMD_READ_ID         0x9F
#define CMD_PAGE_READ       0x13
#define CMD_PROGRAM_EXECUTE 0x10
#define CMD_PROGRAM_LOAD    0x84
#define CMD_PROGRAM_LOAD_X4 0x34
#define CMD_PROGRAM_LOAD_QUAD 0x32      // 四线输入页编程（1-1-4）：地址 1 线、数据 4 线
#define CMD_READ_FAST       0x0B
#define CMD_READ_X2         0x3B
#define CMD_READ_X4         0x6B
#define CMD_ERASE_BLOCK     0xD8
#define CMD_READ_DIO        0xBB        // 双线 I/O 快读（1-2-2）
#define CMD_READ_QIO        0xEB        // 四线 I/O 快读（1-4-4）

// 各读命令在地址之后的空时钟数（1 字节 dummy = 8 个时钟）
#define NAND_DUMMY_CLOCKS_1X        8       // 0x0B / 0x3B / 0x6B
#define NAND_DUMMY_CLOCKS_DIO       4       // 0xBB
#define NAND_DUMMY_CLOCKS_QIO       4       // 0xEB，芯片可用 qio_dummy_cycles 覆盖
#define NAND_DUMMY_CLOCKS_LOAD_X4   8       // 0x32

#define REG_PROTECT                     0xA0
#define REG_CONFIG                      0xB0
#define REG_STATUS                      0xC0

#define STAT_BUSY                       (1 << 0)
#define STAT_WRITE_ENABLED              (1 << 1)
#define STAT_ERASE_FAILED               (1 << 2)
#define STAT_PROGRAM_FAILED             (1 << 3)



// 厂商 ID
#define NANDFLASH_MI_GIGADEVICE         0xC8
#define NANDFLASH_MI_ALLIANCE           0x52
#define NANDFLASH_MI_WINBOND            0xEF
#define NANDFLASH_MI_MICRON             0x2C
#define NANDFLASH_MI_ZETTA              0xBA
#define NANDFLASH_MI_ZBIT               0x5E
#define NANDFLASH_MI_XTX                0x0B
#define NANDFLASH_MI_FM                 0xA1  // Fudan Microelectronics
#define NANDFLASH_MI_MACRONIX           0xC2

// GigaDevice 设备 ID
#define GIGADEVICE_DI_51                0x51
#define GIGADEVICE_DI_41                0x41
#define GIGADEVICE_DI_31                0x31
#define GIGADEVICE_DI_21                0x21
#define GIGADEVICE_DI_52                0x52
#define GIGADEVICE_DI_42                0x42
#define GIGADEVICE_DI_32                0x32
#define GIGADEVICE_DI_22                0x22
#define GIGADEVICE_DI_55                0x55
#define GIGADEVICE_DI_45                0x45
#define GIGADEVICE_DI_35                0x35
#define GIGADEVICE_DI_25                0x25
#define GIGADEVICE_DI_95                0x95
#define GIGADEVICE_DI_85                0x85
#define GIGADEVICE_DI_92                0x92
#define GIGADEVICE_DI_82                0x82
#define GIGADEVICE_DI_91                0x91
#define GIGADEVICE_DI_81                0x81
#define GIGADEVICE_DI_94                0x94   // GD5F4GM7UExxG
#define GIGADEVICE_DI_99                0x99   // GD5F8GM8UExxG

// Alliance Memory  设备 ID
#define ALLIANCE_DI_25                  0x25   // AS5F31G04SND-08LIN
#define ALLIANCE_DI_2E                  0x2E   // AS5F32G04SND-08LIN
#define ALLIANCE_DI_8E                  0x8E   // AS5F12G04SND-10LIN
#define ALLIANCE_DI_2F                  0x2F   // AS5F34G04SND-08LIN
#define ALLIANCE_DI_8F                  0x8F   // AS5F14G04SND-10LIN
#define ALLIANCE_DI_2D                  0x2D   // AS5F38G04SND-08LIN
#define ALLIANCE_DI_8D                  0x8D   // AS5F18G04SND-10LIN

// Winbond  设备 ID
#define WINBOND_DI_AA20                 0xAA20
#define WINBOND_DI_BA20                 0xBA20
#define WINBOND_DI_AA21                 0xAA21
#define WINBOND_DI_BA21                 0xBA21
#define WINBOND_DI_BC21                 0xBC21
#define WINBOND_DI_AA22                 0xAA22
#define WINBOND_DI_AA23                 0xAA23

// Micron  设备 ID
#define MICRON_DI_34                    0x34
#define MICRON_DI_14                    0x14
#define MICRON_DI_15                    0x15
#define MICRON_DI_24                    0x24   // MT29F2G

// Zetta  设备 ID
#define ZETTA_DI_71                     0x71

// Zbit  设备 ID
#define ZBIT_DI_C1                      0xC1   // ZB35Q01CYIG

// XTX  设备 ID
#define XTX_DI_37                       0x37

// Fudan Microelectronics
#define FM_DI_D5                        0xD5

// Macronix
#define MACRONIX_DI_26                  0x26   //MX35LF2GE4AD (2Gb)
#define MACRONIX_DI_37                  0x37   //MX35LF4GE4AD (4Gb)


#ifdef __cplusplus
}
#endif
#endif /*_NAND_SPI_DEFINED_H_*/

