#ifndef _HTD_PARTITION_H_
#define _HTD_PARTITION_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif


//////////////////////////////////////////////////////////////////////
#ifndef HTD_PARTITION_ADDR
    #define HTD_PARTITION_ADDR                  0x8000000
#endif

// 错误码
#define PARTITION_ERR_SUCCESS                   0
#define PARTITION_ERR_FAILED                    -0x8401
#define PARTITION_ERR_NOT_FOUND                 -0x8402
#define PARTITION_ERR_INVALID                   -0x8403

/**
 * @brief Partition type
 */
#define HTD_PARTITION_TYPE_CODE                 0x00        //!< 程序代码
#define HTD_PARTITION_TYPE_DATA                 0x01        //!< 数据
#define HTD_PARTITION_TYPE_PARTITION_TABLE      0x02        //!< 
#define HTD_PARTITION_TYPE_ANY                  0xff        //!< 
typedef uint8_t partition_type_t;

/**
 * @brief Partition subtype
 */
#define PARTITION_SUBTYPE_CODE_BOOTLOADER       0x00        //!< 引导程序
#define PARTITION_SUBTYPE_CODE_FACTORY          0x01        //!< 厂测程序
#define PARTITION_SUBTYPE_CODE_APP              0x02        //!< 应用程序
#define PARTITION_SUBTYPE_CODE_BOOTLOADER_OTA   0x03        //!< bootloader 升级暂存区
#define PARTITION_SUBTYPE_CODE_APP_OTA          0x04        //!< 应用程序升级暂存区
// 文件系统
#define PARTITION_SUBTYPE_DATA_FATFS            0x80        //!< FAT partition
#define PARTITION_SUBTYPE_DATA_SPIFFS           0x81        //!< SPIFFS partition
#define PARTITION_SUBTYPE_DATA_LITTLEFS         0x82        //!< LITTLEFS partition
// flash 数据
#define PARTITION_SUBTYPE_DATA_FLASH_KV         0x90        //!< htd_flash_kv 数据
#define PARTITION_SUBTYPE_DATA_FLASH_LOG        0x91        //!< htd_flash_log 数据
#define PARTITION_SUBTYPE_DATA_FLASH_VAR        0x92        //!< htd_flash_var 数据
#define PARTITION_SUBTYPE_DATA_FLASH_BOX        0x93        //!< htd_flash_box 数据

// 数据块升级区
#define PARTITION_SUBTYPE_DATA_OTA_MIN          0xa0        //!< Base for OTA partition subtypes
#define PARTITION_SUBTYPE_DATA_OTA_0            (PARTITION_SUBTYPE_DATA_OTA_MIN + 0)
#define PARTITION_SUBTYPE_DATA_OTA_1            (PARTITION_SUBTYPE_DATA_OTA_MIN + 1) 
#define PARTITION_SUBTYPE_DATA_OTA_2            (PARTITION_SUBTYPE_DATA_OTA_MIN + 2)
#define PARTITION_SUBTYPE_DATA_OTA_3            (PARTITION_SUBTYPE_DATA_OTA_MIN + 3) 
#define PARTITION_SUBTYPE_DATA_OTA_4            (PARTITION_SUBTYPE_DATA_OTA_MIN + 4) 
#define PARTITION_SUBTYPE_DATA_OTA_5            (PARTITION_SUBTYPE_DATA_OTA_MIN + 5)
#define PARTITION_SUBTYPE_DATA_OTA_6            (PARTITION_SUBTYPE_DATA_OTA_MIN + 6)  
#define PARTITION_SUBTYPE_DATA_OTA_7            (PARTITION_SUBTYPE_DATA_OTA_MIN + 7) 
#define PARTITION_SUBTYPE_DATA_OTA_8            (PARTITION_SUBTYPE_DATA_OTA_MIN + 8)   
#define PARTITION_SUBTYPE_DATA_OTA_9            (PARTITION_SUBTYPE_DATA_OTA_MIN + 9) 
#define PARTITION_SUBTYPE_DATA_OTA_10           (PARTITION_SUBTYPE_DATA_OTA_MIN + 10) 
#define PARTITION_SUBTYPE_DATA_OTA_11           (PARTITION_SUBTYPE_DATA_OTA_MIN + 11)
#define PARTITION_SUBTYPE_DATA_OTA_12           (PARTITION_SUBTYPE_DATA_OTA_MIN + 12) 
#define PARTITION_SUBTYPE_DATA_OTA_13           (PARTITION_SUBTYPE_DATA_OTA_MIN + 13) 
#define PARTITION_SUBTYPE_DATA_OTA_14           (PARTITION_SUBTYPE_DATA_OTA_MIN + 14) 
#define PARTITION_SUBTYPE_DATA_OTA_15           (PARTITION_SUBTYPE_DATA_OTA_MIN + 15) 
#define PARTITION_SUBTYPE_DATA_OTA_MAX          (PARTITION_SUBTYPE_DATA_OTA_MIN + 16) 

// 其他数据块
#define PARTITION_SUBTYPE_DATA_AUTHOR           0x94        //!< htd_author 认证数据

// 无效值
#define PARTITION_SUBTYPE_ANY                   0xff
typedef uint8_t partition_subtype_t;

// 读flash句柄
typedef int32_t (*partition_flash_read_handle_t)(uint32_t addr, uint8_t* p_data, uint32_t data_len);

/**
 * @brief partition 头部信息
 */
typedef struct {
    uint32_t magic;
    uint8_t reserve[16];                /*!< 保留字节*/
    
    uint32_t partition_cnt;             /*!< 后面带的 partition 个数*/
    uint32_t partition_crc32;           /*!< 后面数据的校验值*/
    uint32_t head_crc32;                /*!< 上面数据的校验值*/
} htd_partition_head_t;
#define HTD_PARTITION_HEAD_MAGIC        0x88776655
#define HTD_PARTITION_ITEM_COUNT_MAX    100

/**
 * @brief partition 条目内容
 */
typedef struct {
    uint8_t magic;
    partition_type_t type;              /*!< 类型 */
    partition_subtype_t subtype;        /*!< 子类型 */
    uint8_t gc_radio;                   /*!< gc 垃圾回收系数*/
    uint32_t address;                   /*!< 地址 */
    uint32_t size;                      /*!< 长度 */
    uint32_t reserve;                   /*!< 保留字节，运行时擦除单位以 htd_mtd 为准 */
    char name[16];                      /*!< 名字 */
} htd_partition_item_t;
#define HTD_PARTITION_ITEM_MAGIC        0xa5


// @brief 初始化
int32_t htd_partition_init(void);
// @brief 查找块(所有块，名字+type+subtype必须唯一)
int32_t htd_partition_get(htd_partition_item_t* p_item, const char* p_name, partition_type_t type, partition_subtype_t subtype);
// @brief 按指定序号获取，返回 PARTITION_ERR_NOT_FOUND 就停下来
int32_t htd_partition_query(uint32_t idx, htd_partition_item_t* p_item);
// @brief 打印整个区块信息
void htd_partition_show(void);

#ifdef __cplusplus
}
#endif
#endif /*_HTD_PARTITION_H_*/

