#ifndef _HTD_CONFIG_H_
#define _HTD_CONFIG_H_

#define SOC_FAMILY_PY32 1
#define SOC_SERIES_PY32F4 1
#define SOC_SERIES_PY32F403XX 1
#define SOC_PY32F403xD 1

/* HTD-TASK */
#define HTD_TASK_ENABLE 1
#define HTD_TLV_ENABLE 1
#define HTD_PARTITION_ENABLE 1
#define HTD_TASK_NONOS 1
/* HTD_TASK_FREERTOS is not set */
#define HTD_MEMHEAP_FF_ENABLE 1
#define HTD_MEMHEAP_SRAM_DEV_COUNT 2
/* HTD_MEMHEAP_FF_USE_TRACE is not set */
/* HTD_PRINTF_SUPPORT_FLOAT is not set */
/* HTD_MEM_USE_BYTELOOP is not set */
/* HTD_VER_RELEASE is not set */
/* end of HTD-TASK */

#define ARCH_ARM 1
#define ARCH_ARM_CORTEX_M 1
#define ARCH_ARM_CORTEX_FPU 1
#define ARCH_ARM_CORTEX_M4 1

/* components config */
/* HTD_BOOTLOADER_ENABLE is not set */
#define HTD_CONSOLE_ENABLE 1
#define HTD_CONSOLE_NAME "htd"
#define HTD_CONSOLE_SUPPORT_CMD 1
#define HTD_CONSOLE_SUPPORT_CMD_HISTORY 1
#define HTD_CONSOLE_HISTORY_LINES 5
#define HTD_CONSOLE_CMD_SIZE 48
#define HTD_CONSOLE_SERIAL_NAME "segger_rtt"
#define HTD_CONSOLE_SERIAL_TX_PINNUM 0x09
#define HTD_CONSOLE_SERIAL_RX_PINNUM 0x0A
#define HTD_CONSOLE_SERIAL_BAUDRATE 115200
#define HTD_BUTTON_ENABLE 1
#define HTD_BUTTON_SUPPORT_MATRIX 1
#define BUTTON_MATRIX_SUPPORT_REPEAT 1
/* HTD_BUTTON_SUPPORT_CHARLIE is not set */
#define HTD_LED_ENABLE 1
/* HTD_LED_SUPPORT_CHARLIE is not set */
/* HTD_LED_SUPPORT_MATRIX is not set */
/* HTD_LED_USE_HW_TIMER is not set */
/* HTD_FLASH_UTILITY_BOX_ENABLE is not set */
#define HTD_VFS_ENABLE 1
#define HTD_VFS_USING_POSIX 1
#define HTD_VFS_FD_MAX 16
/* HTD_VFS_USING_ROMFS is not set */
/* HTD_VFS_USING_RAMFS is not set */
/* HTD_VFS_USING_SPIFFS is not set */
#define HTD_VFS_USING_ELM_FATFS 1

/* elm-chan's FatFs, Generic FAT Filesystem Module */
#define VFS_ELM_FATFS_CODE_PAGE 437
#define VFS_ELM_FATFS_WORD_ACCESS 1
/* VFS_ELM_FATFS_USE_LFN_0 is not set */
/* VFS_ELM_FATFS_USE_LFN_1 is not set */
/* VFS_ELM_FATFS_USE_LFN_2 is not set */
#define VFS_ELM_FATFS_USE_LFN_3 1
#define VFS_ELM_FATFS_USE_LFN 3
#define VFS_ELM_FATFS_MAX_LFN 255
#define VFS_ELM_FATFS_LFN_UNICODE_0 1
/* VFS_ELM_FATFS_LFN_UNICODE_1 is not set */
/* VFS_ELM_FATFS_LFN_UNICODE_2 is not set */
/* VFS_ELM_FATFS_LFN_UNICODE_3 is not set */
#define VFS_ELM_FATFS_LFN_UNICODE 0
#define VFS_ELM_FATFS_DRIVES 1
#define VFS_ELM_FATFS_REENTRANT 1
/* end of elm-chan's FatFs, Generic FAT Filesystem Module */

/* HTD_VFS_USING_NANDFLASH_DEV is not set */
#define HTD_VFS_USING_SDCARD_DEV 1
#define HTD_VFS_USING_NORFLASH_DEV 1
#define HTD_VFS_USING_LITTLE_FS 1
/* HTD_ELFDL_ENABLE is not set */
/* end of components config */

/* Hardware Drivers Config */
/* HTD_USING_NANDFLASH is not set */
#define HTD_USING_NORFLASH 1
#define HTD_NORFLASH_START_ADDR 0x12000000
#define HTD_NORFLASH_CAPACITY 32
#define HTD_NORFLASH_BUS_NAME "spim3"
#define HTD_NORFLASH_POWER_PIN -1
#define HTD_NORFLASH_PIN_SPI_CS 67
#define HTD_NORFLASH_PIN_SPI_SCK 19
#define HTD_NORFLASH_PIN_SPI_MOSI 21
#define HTD_NORFLASH_PIN_SPI_MISO 20
#define HTD_NORFLASH_PIN_QSPI_CS -1
#define HTD_NORFLASH_PIN_QSPI_SCK -1
#define HTD_NORFLASH_PIN_QSPI_IO0 -1
#define HTD_NORFLASH_PIN_QSPI_IO1 -1
#define HTD_NORFLASH_PIN_QSPI_IO2 -1
#define HTD_NORFLASH_PIN_QSPI_IO3 -1
#define HTD_NORFLASH_PIN_QSPI_RB -1
#define HTD_EEPROM_BUS_I2C 1
#define HTD_EEPROM_USING_AT24CXX 1
#define HTD_USING_EEPROM 1
/* HTD_EEPROM_USING_SIMULATE is not set */
/* HTD_EEPROM_USING_AT24C01 is not set */
/* HTD_EEPROM_USING_AT24C02 is not set */
/* HTD_EEPROM_USING_AT24C04 is not set */
/* HTD_EEPROM_USING_AT24C08 is not set */
/* HTD_EEPROM_USING_AT24C16 is not set */
/* HTD_EEPROM_USING_AT24C32 is not set */
#define HTD_EEPROM_USING_AT24C64 1
/* HTD_EEPROM_USING_AT24C128 is not set */
/* HTD_EEPROM_USING_AT24C256 is not set */
/* HTD_EEPROM_USING_AT24C512 is not set */
/* HTD_EEPROM_USING_AT24CM01 is not set */
/* HTD_EEPROM_USING_AT24CM02 is not set */
#define HTD_EEPROM_BUS_NAME "sfw_i2cm1"
#define HTD_EEPROM_POWER_PIN -1
#define HTD_EEPROM_I2C_ADDR 0x50
#define HTD_EEPROM_I2C_PIN_SDA 25
#define HTD_EEPROM_I2C_PIN_SCK 24
#define HTD_USING_SDCARD 1
#define HTD_SDCARD_USING_SIMULATE 1
/* HTD_SDCARD_USING_SDIO is not set */
/* HTD_SDCARD_USING_SPI is not set */
/* HTD_SENSOR_USING_BAROMETER is not set */
/* HTD_SENSOR_USING_GSENSOR is not set */
#define HTD_6AXIS_BUS_I2C 1
#define HTD_SENSOR_USING_6AXIS 1
/* HTD_6AXIS_USING_SIMULATE is not set */
#define HTD_6AXIS_USING_MPU6050 1
#define HTD_6AXIS_BUS_NAME "i2cm1"
#define HTD_6AXIS_I2C_ADDR 0x68
#define HTD_6AXIS_I2C_PIN_SDA 23
#define HTD_6AXIS_I2C_PIN_SCK 22
#define HTD_6AXIS_SAMPLE_FREQ 50
#define HTD_6AXIS_INT_PIN -1
#define HTD_6AXIS_POWER_PIN -1
#define HTD_PIXEL_LED_BUS_1WIRE 1
#define HTD_USING_PIXEL_LED 1
/* HTD_PIXEL_LED_USING_SIMULATE is not set */
#define HTD_PIXEL_LED_USING_WS2812B 1
#define HTD_PIXEL_LED_COUNT 2
#define HTD_PIXEL_LED_1WIRE_PIN 17
#define HTD_PIXEL_LED_1WIRE_USE_PWM 1
#define HTD_PIXEL_LED_BUS_NAME "pwm3"
/* HTD_USING_NETWORK_SENSOR is not set */
/* end of Hardware Drivers Config */

/* external config */
/* HTD_LIB_USE_EASYTLV is not set */
/* HTD_LIB_USE_MICRO_ECC is not set */
/* HTD_LIB_USE_QUICKLZ is not set */
/* HTD_LIB_USE_FASTLZ is not set */
/* HTD_LIB_USE_SDL2 is not set */
#define HTD_LIB_USE_SEGGER_RTT 1
/* HTD_LIB_USE_FREERTOS is not set */
/* end of external config */

#define BSP_USING_TIMER 1
#define BSP_USING_PWM 1

/* On-chip Peripheral Drivers */
#define BSP_USING_UART 1
/* BSP_USING_UART1 is not set */
/* BSP_USING_UART2 is not set */
#define BSP_USING_UART3 1
#define BSP_UART3_RX_USING_DMA 1
#define BSP_UART3_TX_USING_DMA 1
/* BSP_USING_UART4 is not set */
/* BSP_USING_UART5 is not set */
#define BSP_USING_SPIM 1
/* BSP_USING_SPIM1 is not set */
/* BSP_USING_SPIM2 is not set */
#define BSP_USING_SPIM3 1
/* BSP_SPIM3_USING_DMA is not set */
/* BSP_USING_SFW_SPIM1 is not set */
/* BSP_USING_SFW_SPIM2 is not set */
/* BSP_USING_SFW_SPIM3 is not set */
#define BSP_USING_I2CM 1
#define BSP_USING_I2CM1 1
/* BSP_USING_I2CM2 is not set */
#define BSP_USING_SFW_I2CM1 1
/* BSP_USING_SFW_I2CM2 is not set */
#define BSP_USING_SDIO 1
#define BSP_USING_SDIO1 1
#define BSP_SDIO1_USING_DMA 1
#define BSP_USING_ADC 1
#define BSP_USING_ADC1 1
#define BSP_USING_ADC2 1
#define BSP_USING_ADC3 1
#define BSP_USING_RTC 1
#define BSP_USING_WDT 1
#define BSP_WDT_TIMEOUT_MS 3000
#define BSP_USING_PM 1
#define BSP_USING_CRC 1
#define BSP_USING_USB_DEVICE 1
#define BSP_USB_DEVICE_SPEED_FS 1
/* BSP_USB_DEVICE_SPEED_HS is not set */
/* BSP_USB_DEVICE_SPEED_AUTO is not set */
#define BSP_USBD_VID 0x0483
#define BSP_USBD_PID 0xffff
#define BSP_USBD_MENUFATURER_NAME "htd"
#define BSP_USBD_PRODUCT_NAME "usbd-dfu"
#define BSP_USING_USBD_CDC_ACM 1
/* BSP_USING_USBD_CDC_RNDIS is not set */
/* BSP_USING_USBD_CDC_ECM is not set */
/* BSP_USING_USBD_CDC_NCM is not set */
/* BSP_USING_USBD_ADB is not set */
#define BSP_USING_USBD_DFU 1
#define BSP_USING_USBD_HID 1
#define BSP_USING_USBD_MSC 1
#define BSP_USBD_MSC_DEV_COUNT 2
/* BSP_USING_USBD_MTP is not set */
/* BSP_USING_USBD_VIDEO is not set */
/* BSP_USING_USBD_AUDIO is not set */
/* BSP_USING_USBD_VENDOR_PLAYER is not set */
/* BSP_USING_USBD_GAMEPAD is not set */
#define BSP_USING_USBD_MSC_BOOTUF2 1
#define BSP_USING_TIM_PWM_OCC 1
/* BSP_USING_TIM1 is not set */
/* BSP_USING_TIM2 is not set */
#define BSP_USING_TIM3 1
/* BSP_USING_TIM3_MODE_TIM is not set */
#define BSP_USING_TIM3_MODE_PWM 1
/* BSP_USING_TIM3_MODE_OCC is not set */
#define BSP_TIM3_USING_DMA 1
/* BSP_USING_TIM4 is not set */
/* BSP_USING_TIM5 is not set */
#define BSP_USING_TIM6 1
#define BSP_USING_TIM6_MODE_TIM 1
/* BSP_USING_TIM7 is not set */
/* BSP_USING_TIM8 is not set */
/* BSP_USING_TIM9 is not set */
/* BSP_USING_TIM10 is not set */
/* BSP_USING_TIM11 is not set */
/* BSP_USING_TIM12 is not set */
/* BSP_USING_TIM13 is not set */
/* BSP_USING_TIM14 is not set */
/* end of On-chip Peripheral Drivers */

#include "htd_partition_table.h"

#include "version.h"

#include "htd_config_project.h"

#endif /*_HTD_CONFIG_H_*/
