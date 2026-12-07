# htd_boot Bootloader

面向 MCU 的 A/B 双区 Bootloader：带签名固件头、串口 YModem 升级、压缩升级和 copy/swap 两种覆盖策略。

## 1. 分区与配置

| 宏 | 默认 | 说明 |
| ---- | ---- | ---- |
| `HTD_BOOTLOADER_ENABLE` | n | 总开关，自动 `select HTD_LIB_USE_MICRO_ECC` |
| `HTD_BOOTLOADER_IN_BOOTLOADER` | y | 当前工程是否为 bootloader |
| `HTD_BOOTLOADER_ADDR` / `HTD_BOOTLOADER_SIZE` | 0x8000000 / 0x10000 | bootloader 分区 |
| `HTD_BOOTLOADER_BANKA_ADDR` / `HTD_BOOTLOADER_BANKA_SIZE` | 0 / 0x10000 | A 区 |
| `HTD_BOOTLOADER_BANKB_ADDR` / `HTD_BOOTLOADER_BANKB_SIZE` | 0 / 0x10000 | B 区 |
| `HTD_BOOTLOADER_CONFIG_ADDR` / `HTD_BOOTLOADER_CONFIG_SIZE` | 0 / 0x8000 | 升级状态/配置区 |
| `HTD_BOOTLOADER_OVERWRITE_COPY` / `_SWAP` | copy | 覆盖方式：拷贝到运行区 / A/B 交换 |
| `HTD_BOOTLOADER_SUPPORT_SERIAL` | n | 串口升级 |
| `HTD_BOOTLOADER_SUPPORT_SERIAL_YMODEM` | y（依赖串口） | YModem 协议 |
| `HTD_BOOTLOADER_SUPPORT_COMPRESS_QUICKLZ` / `_FASTLZ` | n | 压缩升级，自动 select 对应库 |

串口参数：`HTD_BOOTLOADER_SERIAL_NAME`（默认 `uart1`）、TX `0x09`、RX `0x0A`、115200。

`HTD_BOOTLOADER_IN_BOOTLOADER` 未定义时编译成“应用侧”代码：只保留 `boot_state_update_in_application()` 和配置读写，不包含跳转/搬运逻辑。

## 2. 固件头

固件头固定 512 字节（`boot_firmware_header_t`），前 80 字节为 `boot_header_t`：

| 字段 | 类型 | 说明 |
| ---- | ---- | ---- |
| `magic` | `uint32_t` | `HTD_BOOTLOADER_MAGIC`（0xae667182），固件与 boot 必须一致 |
| `verify_code[64]` | `uint8_t` | 私钥对固件 SHA256 的签名，boot 用内置公钥（secp256r1）校验 |
| `fw_size` | `uint32_t` | 固件大小（含头部），单位字节 |
| `fw_hdr_size` | `uint16_t` | 头部大小，`sizeof(boot_firmware_header_t)` |
| `update_type` | `uint8_t` | 升级方式/固件类型 |
| `ver_major/minor/revision` | `uint8_t` | 版本号；`ver_reserve` 保留 |

`boot_firmware_header_t` 在 `boot_header_t` 之后有 `fw_run_addr`（供 RAM 内启动的固件使用），其余空间保留，保证整个结构 512 字节。

升级方式常量：

| 宏 | 值 | 说明 |
| ---- | ---- | ---- |
| `BOOT_UPDATE_TYPE_FULL` | 1 | 全量升级，A/B 两个区，可回滚 |
| `BOOT_UPDATE_TYPE_DIFF` | 2 | 差分升级，A/B 一大一小，**不可回滚** |
| `BOOT_UPDATE_TYPE_COMPRESS_QUICKLZ` | 3 | quicklz 压缩 |
| `BOOT_UPDATE_TYPE_COMPRESS_FASTLZ` | 4 | fastlz 压缩 |

状态机（`boot_state_t`）：`NONE` → `DOWNLOAD_ING` → `DOWNLOAD_FINISH` → `SWAP_A2B` → `SWAP` → `SWAP_FINISH` → `IMAGE_OK`；异常分支 `IMAGE_ERROR`、`ROLLBACK`、`ROLLBACK_FINISH`、`DECOMPRESS`。

## 3. 配置接口

```c
typedef struct {
    uint32_t magic;                 // BOOT_INFO_MAGIC=0x32999ad3
    boot_state_t state;
    boot_update_type_t update_type;
    uint32_t offset;                // 当前下载/搬运偏移
    uint32_t offset1;               // 辅助偏移
    uint32_t start_addr;
    uint32_t size;
} boot_info_t;
```

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `bool boot_config_init(void)` | `true` 成功 | 扫描配置区、恢复状态；配置区使用 `boot_flashvar_t` 存储 |
| `void boot_config_deinit(void)` | — | 去初始化 |
| `boot_update_type_t boot_config_update_type_get(void)` | 当前升级类型 | — |
| `void boot_config_update_type_set(boot_update_type_t update_type)` | — | 只改 RAM 值，需 `boot_config_set()` 落盘 |
| `boot_state_t boot_config_state_get(void)` | 当前状态 | — |
| `uint32_t boot_config_offset_get(void)` | 当前偏移 | 断点续传用 |
| `int32_t boot_config_offset_state_set(uint32_t offset, boot_state_t state)` | `0` / 负错误码 | 同时保存进度与状态 |
| `void boot_config_get(boot_info_t* p_config)` | — | 取完整配置副本 |
| `int32_t boot_config_set(boot_info_t* p_config)` | `0` / 负错误码 | 写入完整配置（带掉电保护） |
| `void boot_state_update_in_application(boot_update_type_t update_type, boot_state_t state)` | — | 应用侧把“新固件已启动成功”写回配置区，boot 下次不再回滚 |

## 4. 对外接口

```c
typedef struct {
    uint32_t bankA_addr, bankA_size;
    uint32_t bankB_addr, bankB_size;
} htd_boot_env_t;

typedef struct {
    uint32_t version;
    uint16_t fwB_offset;
    uint16_t image_hdr_len;
    uint32_t fwA_size;
    uint32_t fwB_download_addr;
    uint32_t fwB_size;
    htd_boot_env_t* p_env;
    const boot_flash_handle_t* p_flash_fwA;
    const boot_flash_handle_t* p_flash_fwB;
    uint32_t addrA_src, addrB_src;
    uint32_t addrA_dst, addrB_dst;
    uint8_t swap_data[HTD_BOOTLOADER_OVERWRITE_UNIT];
} htd_boot_object_t;
```

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `htd_boot_env_t* htd_boot_env_info_get(void)` | 分区表 / `NULL` | 取 A/B 区地址与大小 |
| `bool htd_boot_process(uint32_t* program_addr)` | `true` 有可跳转固件 | boot 主流程：校验 A/B 区固件、必要时搬运/回滚，`program_addr` 输出入口地址 |
| `uint32_t htd_boot_full_download_addr_get(void)` | 下载地址 | 全量升级写入位置（B 区） |
| `uint32_t htd_boot_lz_download_addr_get(uint32_t filesize)` | 下载地址 | 按压缩后大小计算 B 区落点 |
| `uint32_t htd_boot_download_process(void)` | `1` 下载完成 / `0` 继续 | 在 `while` 循环里反复调用，内部驱动 YModem/状态机 |

## 5. YModem 协议层

只在 `HTD_BOOTLOADER_SUPPORT_SERIAL` + `HTD_BOOTLOADER_SUPPORT_SERIAL_YMODEM` 打开时编译。

```c
typedef struct {
    ymodem_serial_read_func_t serial_read_handle;    // int32_t (*)(uint8_t*, int32_t, uint32_t)
    ymodem_serial_write_func_t serial_write_handle;  // int32_t (*)(const uint8_t*, int32_t)
    ymodem_evt_notify_t evt_notify_handle;           // int32_t (*)(evt, param, len)
    uint8_t recv_data[1024 + 5];
    ymodem_state_t state;
    boot_update_type_t update_type;
    void* p_dev;
} ymodem_ctx_t;
```

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `ymodem_ctx_t* htd_ymodem_create(notify, read, write)` | 上下文 / `NULL` | `notify` 可为 `NULL` |
| `bool htd_ymodem_process(ymodem_ctx_t* p_ctx, uint32_t timeout_ms)` | `false` 已结束 / `true` 继续 | 轮询驱动状态机 |
| `bool htd_ymodem_is_linked(ymodem_ctx_t* p_ctx)` | `true` 已握手 | 收到 `'C'` 并回 `ACK` 后为真 |
| `const char* htd_ymodem_fileinfo_get(const uint8_t* p_param, uint32_t param_len, uint32_t* filesize)` | 文件名字符串 / `NULL` | 从第 0 包（文件名包）解析名字与长度 |
| `int32_t htd_ymodem_destroy(ymodem_ctx_t* p_ctx)` | `0` | 释放上下文 |

事件（`ymodem_evt_t`）：`YMODEM_EVT_START`（收到文件信息）、`YMODEM_EVT_RECV_DATA`（收到一包数据，`p_param` 为数据、`param_len` 为长度）、`YMODEM_EVT_FINISH`（传输结束）。

错误码：`YMODEM_ERR_OK`(0)、`TIMEOUT`(-0x10)、`CMD`(-0x11)、`SEQ`(-0x12)、`CRC`(-0x13)、`DATA_SIZE`(-0x14)、`CANCEL`(-0x15)。通知回调返回非 0 会中止传输。

## 6. 升级流程

1. 上位机用 `htd_bootloader_head_make.py` 给固件加 512 字节头并签名，需要压缩时先用 `fastlz_compress` / `quicklz_compress` 处理；
2. 通过串口 YModem 下发到 B 区（或全量下载区）；
3. boot 校验 magic、长度、签名，按 `update_type` 解压；
4. 按 copy 或 swap 策略写入 A 区并更新 config 区；
5. 复位后 `htd_boot_process()` 选择有效区跳转；
6. 应用启动成功后调用 `boot_state_update_in_application()` 把状态置为 `IMAGE_OK`，否则下次启动会回滚到旧固件。

## 7. 工具（`components/htd_bootloader/tools/`）

| 工具 | 用途 |
| ---- | ---- |
| `boot_key_make.py` | 生成 secp256r1 密钥对，输出 `htd_bootloader_key.h` |
| `htd_bootloader_head_make.py` | 给固件追加 512 字节头、计算 SHA256 并签名 |
| `fastlz_compress.exe` / `fastlz_decompress.exe` | fastlz 压缩/解压 |
| `quicklz_compress.exe` / `quicklz_decompress.exe` | quicklz 压缩/解压 |

## 8. 样例

- `example/stm32xxx/stm32f411xx-bootloader` + `stm32f411xx-bootapp`
- `example/py32xxx/py32F403xx-bootloader` + `py32F403xx-bootapp`

bootapp 工程把 `HTD_BOOTLOADER_IN_BOOTLOADER` 关掉，按普通应用编译，但链接地址要落在 A 区。

## 9. 注意

- 串口 YModem 必须先打开 `HTD_BOOTLOADER_SUPPORT_SERIAL`，只开 `HTD_BOOTLOADER_SUPPORT_SERIAL_YMODEM` 不生效；
- 差分升级（`DIFF`）没有回滚能力，掉电中断后需要重新全量升级；
- `HTD_BOOTLOADER_CONFIG_SIZE` 建议至少 2 个擦除单位（配置区基于 `boot_flashvar` 实现，需要回绕空间）；
- 签名校验依赖 micro-ecc，公钥在 `htd_bootloader_key.h` 中，换密钥必须同时重刷 boot。
