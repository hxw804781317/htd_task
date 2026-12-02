# peripherals 外设驱动

板级器件驱动层，位于 `device`（MCU 片上外设）之上、业务组件之下。每个器件都按“`htd_xxx_dev` 注册 + `htd_xxx_process` 业务封装”两段式实现：底层只负责搬运数据，上层负责采样节奏、滤波、通知回调。

## 1. 存储器类

### 1.1 EEPROM

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `int32_t htd_dev_eeprom_register(const htd_eeprom_dev_t* p_eeprom)` | `0` / 负值 | 注册 EEPROM 器件，只能一个 |
| `int32_t htd_dev_eeprom_init(void)` | `0` / 负值 | 初始化总线与器件 |
| `int32_t htd_dev_eeprom_uninit(void)` | `0` / 负值 | 去初始化 |
| `int32_t htd_dev_eeprom_read(uint32_t addr, uint8_t* p_data, uint32_t data_len)` | `0` / 负值 | 字节地址读，内部处理跨页 |
| `int32_t htd_dev_eeprom_write(uint32_t addr, const uint8_t* p_data, uint32_t data_len)` | `0` / 负值 | 自动按页拆分并等写周期 |
| `uint32_t htd_dev_eeprom_size_get(void)` | 容量字节数 | — |
| `void htd_dev_eeprom_show(void)` | — | 打印器件信息 |

### 1.2 NOR Flash

```c
typedef struct {
    const char* p_name;
    uint32_t erase_unit;        // 擦除单位（扇区）
    uint32_t page_size;         // 页大小
    uint32_t capacity;          // 容量，>16MB 用 4 字节地址
    int32_t (*init_handle)(void);
    int32_t (*write_handle)(uint32_t addr, const uint8_t* p_buff, uint32_t buff_len);
    int32_t (*read_handle)(uint32_t addr, uint8_t* p_buff, uint32_t buff_len);
    int32_t (*ctrl_handle)(norflash_cmd_t cmd, void* p_param, uint32_t param_len);
} dev_norflash_t;
```

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `int32_t htd_dev_norflash_register(const dev_norflash_t* p_norflash)` | `0` / 负值 | 注册，只能一个 |
| `int32_t htd_dev_norflash_read(uint32_t addr, uint8_t* p_data, uint32_t data_len)` | `0` / 负值 | 任意长度读 |
| `int32_t htd_dev_norflash_write(uint32_t addr, const uint8_t* p_data, uint32_t data_len)` | `0` / 负值 | 写前需已擦除 |
| `int32_t htd_dev_norflash_erase(uint32_t addr, uint32_t size)` | `0` / 负值 | 按扇区对齐擦除 |
| `uint32_t htd_dev_norflash_page_read(uint32_t page_idx, uint8_t* p_data, uint32_t data_len)` | 实读长度 | 按页号读 |
| `void htd_dev_norflash_show(void)` | — | 打印容量/扇区/页大小 |

命令：`NORFLASH_CMD_SIZE_GET`（取容量）等，见 `htd_dev_norflash.h`。典型接法是把本驱动的 read/write/erase 包成 `flash_handle_t`，再交给 `htd_flash` / `htd_vfs`。

### 1.3 SPI NAND Flash

SPI NAND 分四层：`htd_dev_nand_spi` 芯片抽象、`htd_dev_nand_spi_dhara` 应用接口、`nand_spi_dhara_port` Dhara 对接、`dev/drv_nandflash_simulator` PC 模拟后端。

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `int32_t nandspi_dev_register(const nandspi_dev_t* p_dev)` | `0` / 负值 | 注册芯片抽象，全局单实例 |
| `int32_t nandspi_dev_init(void)` / `nandspi_dev_uninit(void)` | `0` / 负值 | 初始化/关闭底层芯片 |
| `const nandspi_chip_info_t* nandspi_dev_chip_info_get(void)` | 指针 | 页大小、OOB、块大小、块数、log2 几何参数 |
| `int32_t nandspi_dev_page_read(uint32_t page_id, uint32_t offset, uint8_t* p_data, uint32_t len)` | `0` / 负值 | 页内偏移读，底层负责 ECC |
| `int32_t nandspi_dev_page_write(uint32_t page_id, const uint8_t* p_data)` | `0` / 负值 | 整页主区写 |
| `int32_t nandspi_dev_page_copy(uint32_t dst, uint32_t src)` | `0` / 负值 | 页拷贝 |
| `int32_t nandspi_dev_block_erase(uint32_t block_id)` / `nandspi_dev_chip_erase(void)` | `0` / 负值 | 块擦/整片擦 |
| `bool nandspi_dev_block_is_bad(uint32_t block_id)` / `nandspi_dev_page_is_free(uint32_t page_id)` | `true`/`false` | 坏块/空页判断 |
| `int32_t htd_dev_nandflash_init(uint8_t gc_ratio)` / `htd_dev_nandflash_uninit(void)` | `0` / 负值 | 建立/销毁 Dhara FTL |
| `int32_t htd_dev_nandflash_read/write(uint32_t page_id, uint8_t* p_data, uint32_t page_count)` | `0` / 负值 | 按逻辑页连续读写 |
| `int32_t htd_dev_nandflash_sync/trim/gc/erase_chip(void)` | `0` / 负值 | 落盘、删除逻辑页、GC、整片擦除 |
| `htd_dev_nandflash_page_size_get/oob_size_get/block_size_get/block_count_get/page_count_get/capacity_get` | 对应数值 | 供 VFS/FatFs 规划分区 |

Dhara 逻辑容量受 `gc_ratio` 和保留块影响，通常小于物理页数；分区通过 `dhara_nand.start_block_id` 支持非零起始块。

### 1.4 SD 卡

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `int32_t htd_dev_sdcard_init(void)` | `0` / 负值 | 初始化 SDIO/SPI 与卡 |
| `bool htd_dev_sdcard_is_plug_in(void)` | `true` 在位 | 插拔检测，插拔时广播 `HTD_DEV_EVT_SDCARD_PLUG` |
| `int32_t htd_dev_sdcard_block_read(sdcard_handle_t p_handle, uint32_t block_idx, uint8_t* p_data, uint32_t block_count)` | `0` / 负值 | 块读，块大小通常 512B |
| `int32_t htd_dev_sdcard_block_write(sdcard_handle_t p_handle, uint32_t block_idx, const uint8_t* p_data, uint32_t block_count)` | `0` / 负值 | 块写 |
| `int32_t htd_dev_sdcard_block_erase(sdcard_handle_t p_handle, uint32_t block_idx, uint32_t block_count)` | `0` / 负值 | 块擦（部分卡不支持） |
| `int32_t htd_dev_sdcard_info_get(sdcard_handle_t p_handle, dev_sdcard_info_t* p_info)` | `0` / 负值 | 容量、块大小、卡类型 |
| `int32_t htd_dev_sdcard_close(sdcard_handle_t p_handle)` | `0` / 负值 | 关闭 |

## 2. 显示类

### 2.1 像素灯（WS2812 类）

```c
typedef struct { uint8_t r, g, b; } pled_color_t;   // 具体字段顺序以头文件为准
```

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `int32_t htd_dev_pled_register(const htd_pled_dev_t* p_pled)` | `0` / 负值 | 注册（SPI/PWM/DMA 后端） |
| `int32_t htd_dev_pled_init(void)` / `htd_dev_pled_uninit(void)` | `0` / 负值 | 初始化/去初始化 |
| `int32_t htd_dev_pled_set(uint32_t index, const pled_color_t* p_led, uint32_t count)` | `0` / 负值 | 从 `index` 起连续设置 `count` 个灯，写完自动刷新 |
| `void htd_dev_pled_show(void)` | — | 打印灯珠数量与后端 |

## 3. 传感器类

三类 IMU 的封装方式一致：`xxx_dev` 负责总线读写与量程配置，`xxx_process` 负责采样周期、缓存和回调通知。

| 模块 | 主要入口 | 说明 |
| ---- | ---- | ---- |
| `imu_3axis_gsensor` | `htd_gsensor_init()`、`htd_gsensor_uninit(bool)`、`htd_gsensor_sample_freq_get()`、`htd_gsensor_sample_interval_set(ms)`、`htd_gsensor_indicate_handle_register/unregister(cb)` | 三轴加速度，回调 `void(htd_gsensor_val_t*, count)` |
| `imu_6axis` | `htd_6axis_init()`、`htd_6axis_uninit(bool)`、`htd_6axis_sample_freq_get()`、`htd_6axis_sample_interval_set(ms)`、`htd_6axis_indicate_handle_register/unregister(cb)`、`htd_6axis_dev_fifo_data_get(val, &count)` | 加速度 + 陀螺，默认 500ms 采样，FIFO 批量读出 |
| `imu_9axis` | 同 6 轴，另加磁力计；`htd_9axis_*` | 姿态解算所需原始数据 |
| `barometer` | `htd_barometer_start/stop()`、`htd_barometer_pressure_get()`（Pa）、`htd_barometer_altitude_get()`（有符号高度值）、`htd_barometer_factory_calibrate_set(pa, sea_pa)`、`htd_barometer_sea_leval_pressure_set(pa)`、`htd_barometer_factory_flash_read/write()` | 气压计，含出厂校准参数存取与滤波（`htd_barometer_filter.c`） |

采样周期通过 `sample_interval_set()` 修改，返回改后的实际周期（受传感器最小周期限制）；回调在采样上下文执行，不要阻塞。

## 4. 网络类

### 4.1 以太网设备

```c
typedef struct {
    const char* p_name;
    int32_t (*write_handle)(const uint8_t* p_buff, uint32_t buff_len);
    int32_t (*read_handle)(uint8_t* p_buff, uint32_t buff_len);
    int32_t (*ctrl_handle)(net_dev_cmd_t cmd, void* p_param, uint32_t param_len);
    int32_t (*open_handle)(const char* p_macaddr);
} dev_network_t;
```

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `int32_t htd_network_dev_register(const dev_network_t* p_dev)` | `0` / 负值 | 注册网卡（如 LAN8720 + MAC） |
| `int32_t htd_network_dev_open(const char* p_macaddr)` | `0` / 负值 | 打开并配置 MAC |
| `int32_t htd_network_dev_close(void)` | `0` / 负值 | 关闭，进低功耗 |
| `int32_t htd_network_dev_read(uint8_t* p_data, uint32_t data_len)` | 帧长度 / 负值 | 取一帧（≤ `MAX_FRAMELEN`=1518） |
| `int32_t htd_network_dev_write(const uint8_t* p_data, uint32_t data_len)` | `0` / 负值 | 发一帧 |
| `int32_t htd_network_dev_ctrl(net_dev_cmd_t cmd, void* p_param, uint32_t param_len)` | `0` / 负值 | `INDICATE_HANDLE_SET` / `CLOSE` / `LED1_ONOFF` / `MAC_ADDR_GET` / `DUMP` |
| `const char* htd_network_dev_name_get(char* p_name)` | 设备名 | — |

事件 `NET_DEV_INDICATE_DATA_RECV`（收到数据）、`NET_DEV_INDICATE_PHY_LINK`（链路状态）。

### 4.2 协议栈适配

`network/lib/` 内含两套协议栈：

- `lwip-2.1.2`：`htd_network_thread.c` 提供 netif 收发线程，配合 `htd_network_dev_*`；
- `uip-1.0`：轻量 TCP/IP，适合 RAM 很小的 MCU。

上层用标准 socket / netif 接口，切换协议栈只改 Kconfig。

## 5. 新增外设

1. 在 `peripherals/<器件>/` 下加 `htd_dev_<器件>.h/.c`，定义 `dev_xxx_t` 与 `htd_dev_xxx_register()`；
2. 需要周期采样/缓存的，再加 `htd_<器件>_process.c`，内部用 `htd_task_load_timer_function()` 或线程；
3. 在 `Kconfig` 加开关，`SConscript` 按开关决定参与编译的源文件；
4. 在样例工程里接一个实际器件跑通读 ID → 配置 → 读数据 → 掉电重配。

## 6. 注意

- 所有 `*_register()` 都是“单实例”，同一器件注册两次返回失败；
- 传感器回调在采样上下文执行，业务侧要尽快返回，重活投递到任务；
- NAND/NOR 的擦除单位必须与 `htd_flash` / `htd_vfs` 的配置一致，否则格式化后读写异常；
- 网络驱动的 `read` 一次只取一帧，缓冲区至少 `MAX_FRAMELEN` 字节。
