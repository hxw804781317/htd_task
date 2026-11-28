# 1、使用方式

git clone https://github.com/hxw804781317/htd_task

# 2、介绍

htd_task 是一款开源的轻量级嵌入式任务管理器，方便开发者基于裸机系统和RTOS系统的开发和移植。资源占用低，支持多种 MCU。

# 3、目录介绍

| 文件夹          | 功能      | 备注                                               |
|:---------------:| --------- | -------------------------------------------------- |
| **components**  | 功能组件  |                                                    |
| **device**      | MCU驱动   | 提供统一的MCU驱动接口，方便项目在不同的MCU之间迁移 |
| **example**     | 工程样例  |                                                    |
| **external**    | 开源模块  |                                                    |
| **mcu_sdk**     | MCU SDK包 |                                                    |
| **peripherals** | 外设驱动  |                                                    |
| **task**        | 任务调度  |                                                    |
| **tools**       | 脚本工具  |                                                    |

## 3.1 功能组件介绍，components 文件夹

| 文件夹      | 功能               | 描述                                                                                                                                                                                                                                                                                                                      |
| ----------- | ------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| htd_console | 控制台             | 1、提供命令行输入功能<br/>2、提供命令行历史保存功能                                                                                                                                                                                                                                                                       |
| htd_button  | 按键               | 1、通用按键事件驱动，GPIO/ADC驱动<br/>2、查理复用按键<br/>3、矩阵按键                                                                                                                                                                                                                                                     |
| htd_led     | LED 灯             | 1、通用LED灯，GPIO/PWM驱动<br/>2、查理复用 LED<br/>3、矩阵LED                                                                                                                                                                                                                                                             |
| htd_boot    | bootloader启动程序 | 1、支持YModem协议通信<br/>2、支持固件fastlz/quicklz压缩解压<br/>3、支持                                                                                                                                                                                                                                                   |
| htd_flash   | flash抽象接口      | 1、flashkv支持key-value为键值对的数据存储模式<br/>2、flashbox支持信息记录以序列顺序存储，支持同种数据格式存储为多个数据块<br/>3、flashlog 支持以数据流的模式存储数据，后面数据超出配置大小会占用前面存储的数据<br/>4、flashvar 支持单个变量存储，该变量可以是结构体<br/>5、磨损平衡，掉电保护<br/>6、内存占用极小，运行快 |
| htd_vfs     | 虚拟文件系统       | 1、支持文件系统 ramfs/romfs/fatfs/littlefs/spifs<br/>2、支持外部                                                                                                                                                                                                                                                          |

## 3.1.1 htd_flash_kv，键值对存储

把一片 flash 当成“小型配置数据库”：一个 key 对应一条数据，key 是 `0 ~ key_count-1` 的序号（上限 4094），值长度可变、最长 2032 字节（`FLASHKV_VAL_MAX_LEN`）。编译开关 `HTD_FLASH_KV_ENABLE`。

| 接口                                                     | 说明                                         |
| -------------------------------------------------------- | -------------------------------------------- |
| `htd_flashkv_init(p_fkv, p_cfg, p_key_table, key_count)` | 初始化，扫描区域并重建索引表                 |
| `htd_flashkv_uninit(p_fkv)`                              | 去初始化，清掉 RAM 侧状态                    |
| `htd_flashkv_write(p_fkv, key, p_data, data_len)`        | 写入/更新一个 key，`data_len=0` 即清空该 key |
| `htd_flashkv_read(p_fkv, key, p_data, dat_len)`          | 读一个 key（带 crc 校验）                    |
| `htd_flashkv_data_len_read(p_fkv, key)`                  | 只取该 key 的数据长度，不读内容              |
| `htd_flashkv_read_direct(p_fkv, key, p_data, data_len)`  | 只读数据前 `data_len` 字节，不校验           |
| `htd_flashkv_data_addr_get(p_fkv, key)`                  | 取该 key 数据在 flash 中的地址（可映射直读） |
| `htd_flashkv_delete(p_fkv, key)`                         | 删除一个 key（内部写一条空记录作废）         |
| `htd_flashkv_clear(p_fkv)`                               | 清空所有 key                                 |

使用要点：

- 区域至少 **2 个擦除单位**，`flash_config_t.start / end` 按擦除单位对齐；
- 索引表 `key_table_t[键数]` 常驻 RAM（每个 key 2 字节），`init` 时扫描重建；
- 写满自动做页交换，没有单独的 gc 接口；
- 掉电语义（做过逐字节掉电注入验证，39466 项检查 0 失败）：只允许“正在写的那条”丢或回退成旧值，**其它 key 不受影响，也不会永久写不进去**；
- 8 位 crc8 对“写到一半被掉电撕裂”的记录有 1/256 概率漏判成新值，属已知限制（掉电本身概率很低，未为此改 on-flash 格式）。

```c
static flashkv_t m_kv;
static key_table_t m_key_table[8];                  // 8 个 key
static const flash_config_t m_cfg = {
    .p_name = "norflash_4k",                        // HTD_FLASH_HANDLE_REGISTER 注册的名字
    .start = NORFLASH_MAP_START_ADDR,
    .end = NORFLASH_MAP_START_ADDR + (64 * 1024),
};

htd_flashkv_init(&m_kv, &m_cfg, m_key_table, ARRAY_COUNT(m_key_table));
htd_flashkv_write(&m_kv, 0, &net_cfg, sizeof(net_cfg));       // key 0 存一份配置
htd_flashkv_read(&m_kv, 0, &net_cfg, sizeof(net_cfg));
```

## 3.1.2 htd_flash_var，单变量存储

只存“一个变量”，变量可以是结构体，每次 set 都是覆盖更新，适合节点参数、校准值这类只有一份的数据。编译开关 `HTD_FLASH_VAR_ENABLE`。

| 接口                                         | 说明                                     |
| -------------------------------------------- | ---------------------------------------- |
| `htd_flashvar_init(p_var, p_cfg)`            | 初始化，扫描区域找出最新记录并定位写指针 |
| `htd_flashvar_set(p_var, p_buff, buff_len)`  | 写入/更新变量，成功返回写入长度          |
| `htd_flashvar_get(p_var, p_buff, buff_size)` | 读取当前变量，成功返回数据长度           |

使用要点：

- 区域至少 **2 个擦除单位**，`flash_config_t.start / end` 按擦除单位对齐；
- 掉电语义（逐字节掉电注入 + 1/2/4 页回绕用例，4338 项检查 0 失败）：重启后只会读到“旧值”或“新值”，不会读到半条，也不会永久写不进去；
- `get` 时缓冲小于实际长度返回 `ERR_FLASH_INVALID_ARG`，区域里还没有数据返回 `ERR_FLASH_NOT_FOUND`；
- 同样有 crc8 撕裂 1/256 漏判的已知限制。

```c
static flashvar_t m_var;
static const flash_config_t m_cfg = {
    .p_name = "norflash_4k",
    .start = NORFLASH_MAP_START_ADDR,
    .end = NORFLASH_MAP_START_ADDR + (2 * 4096),        // 至少 2 个擦除单位
};

htd_flashvar_init(&m_var, &m_cfg);
htd_flashvar_set(&m_var, &cfg, sizeof(cfg));            // 掉电最多丢这一条，回退旧值
htd_flashvar_get(&m_var, &cfg, sizeof(cfg));
```

## 3.1.3 htd_flash_log，数据流日志

把一片 flash 当成“环形日志区”：数据一直往后追加，写满整个区域后按页覆盖最旧的数据，适合存运行日志、事件流水。编译开关 `HTD_FLASH_LOG_ENABLE`。

| 接口                                                  | 说明                                                                             |
| ----------------------------------------------------- | -------------------------------------------------------------------------------- |
| `htd_flashlog_init(p_flog, p_cfg)`                    | 初始化，扫描所有页头，找出最旧页（读指针）和最新页（写指针），并算出写断点       |
| `htd_flashlog_uninit(p_flog)`                         | 去初始化，只清 RAM 侧标志                                                        |
| `htd_flashlog_write(p_flog, p_buff, buff_len)`        | 追加写入，长度可以超过一页（内部按页拆分）                                       |
| `htd_flashlog_read(p_flog, offset, p_buff, buff_len)` | 从最旧数据起按偏移读，返回实读长度；`offset` 超过有效长度返回 `ERR_FLASH_FAILED` |
| `htd_flashlog_data_len(p_flog)`                       | 当前有效数据长度（已扣掉每页 8 字节页头）                                        |
| `htd_flashlog_clear(p_flog)`                          | 清空所有数据（所有页头写无效，再擦第一页重写页头）                               |
| `htd_flashlog_line_print(p_flog, fmt, ...)`           | printf 风格写一行，内部 320 字节缓冲，超长截断，**不自动加 `\n`**                |

使用要点：

- 区域至少 **2 个擦除单位**，`start / end` 按擦除单位对齐，`erase_unit` 必须是 2 的幂；
- 每页开头有 8 字节页头（页序号 `pidx` + magic + crc16），可用空间是 `erase_unit - 8`；
- 写入长度、地址都不用对齐，内部按 4 字节补齐（NOR 不支持字节写）；
- 覆盖是**按页丢最旧的数据**，不是按字节。`read` 的 `offset=0` 永远指向最旧的有效数据，读端不用自己算回绕；
- 日志是裸数据流，没有逐条记录的校验和分隔：掉电后最后一条可能被截断，读端要自己按格式（比如行尾 `\n`）判断；
- 并发保护用 `flash_config_t.lock_handle / unlock_handle`，要配好。

```c
static flashlog_t m_log;
static const flash_config_t m_cfg = {
    .p_name = "norflash_4k",
    .start = NORFLASH_MAP_START_ADDR,
    .end = NORFLASH_MAP_START_ADDR + (32 * 1024),       // 至少 2 个擦除单位
};

htd_flashlog_init(&m_log, &m_cfg);
htd_flashlog_line_print(&m_log, "boot: %s, tick=%d\n", "ok", 100);
uint8_t buff[256];
int32_t len = htd_flashlog_read(&m_log, 0, buff, sizeof(buff));   // 从头读最早的数据
int32_t total = htd_flashlog_data_len(&m_log);                   // 当前有多少字节
```

## 3.2 MCU驱动，device文件夹

| 文件夹        | 功能           | 描述                                                                                                                                     |
| ------------- | -------------- | ---------------------------------------------------------------------------------------------------------------------------------------- |
| drv_stm32fxxx | stm32f系列驱动 | 1、gpio<br/>2、uart/uarts<br/>3、RTC<br/>4、SPI_Master<br/>5、I2C_Master<br/>6、CRC<br/>7、随机值RNG<br/>8、PM管理，支持低功耗休眠和唤醒 |
|               |                |                                                                                                                                          |
|               |                |                                                                                                                                          |

## 3.3 外设驱动，peripherals文件夹

## 3.4 任务管理，task文件夹

| 文件夹  | 功能                 | 描述                                                                                                                                                           |
| ------- | -------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| common  | 通用的数据结构和功能 | 1、先进先出队列fifo<br/>2、双链表list和单链表slist<br/>3、时间转换<br/>4、base16/base32/base64<br/>5、格式化拼接功能<br/>6、bit位控制操作<br/>7、section块管理 |
| memheap | 内存堆               | 提供malloc/free接口                                                                                                                                            |

## 3.4.1 htd_memheap，内存堆

分两层：`htd_memheap_ff.c` 是首次适配（first-fit）的堆算法，`htd_memheap_sram_dev.c` 在它上面做“多设备路由 + 加锁”，并给出 `htd_malloc / htd_free` 这套宏。

| 接口                                            | 说明                                                                                    |
| ----------------------------------------------- | --------------------------------------------------------------------------------------- |
| `htd_memheap_ff_init(start_addr, size)`         | 用一段连续内存建堆，返回堆设备句柄，空间不够返回 NULL                                   |
| `htd_memheap_sram_dev_add(p_dev)`               | 注册堆设备（默认最多 `HTD_MEMHEAP_SRAM_DEV_COUNT` = 2 个），重复注册返回 0，表满返回 -1 |
| `htd_memheap_sram_dev_del(p_dev)`               | 注销设备                                                                                |
| `htd_memheap_sram_malloc(size, fun)`            | 申请，按注册顺序逐个设备尝试，`fun` 只用于调试追踪                                      |
| `htd_memheap_sram_calloc(count, size, fun)`     | 申请后清零                                                                              |
| `htd_memheap_sram_realloc(p_ptr, newsize, fun)` | 在原设备内扩容/缩容，`newsize=0` 等价 free                                              |
| `htd_memheap_sram_free(p_ptr)`                  | 按地址自动找归属设备再释放                                                              |
| `htd_memheap_sram_dump(void)`                   | 打印所有设备的堆布局和统计                                                              |
| `htd_malloc/htd_calloc/htd_realloc/htd_free`    | 宏，自动把 `__func__` 当 `fun` 传进去                                                   |

使用要点：

- 池地址按指针宽度对齐（4 / 8 字节），大小至少“头部开销 + 2 个块头”：32 位实测最小 80 字节可用，64 位 160 字节；
- 块头 12 字节（32 位）/ 24 字节（64 位），最小分配块 32 字节，**小池子效率低**（1024 字节的池，32 位只能分出 21 个 32 字节块），建议池 ≥ 1KB；
- 全局锁保护（`htd_sem_lock`），**不要在中断里调用**；
- 设备按注册顺序回落：第一个池不够就试下一个；`realloc` 只能留在原设备，跨设备扩容失败返回 NULL（原指针仍有效）；
- `malloc` 空间不足返回 NULL；`realloc` 失败返回 NULL 且原块不动（数据不丢）；
- 已知限制：`free` 只按地址范围找设备，不做归属校验，传野指针 / 非本堆指针会崩，双重 free 也不拦（release 版 `ASSERT` 会被编掉），调用方要自己保证；
- 已做双架构全量验证：32 位 139383 项检查 0 失败，64 位 136619 项 0 失败（另含 20 万次随机压力）。

```c
static uint32_t m_heap_pool[4 * 1024];                  // 16KB 池，天然 4 字节对齐
static htd_memheap_dev_t* m_heap_dev;

void heap_init(void)
{
    m_heap_dev = htd_memheap_ff_init(m_heap_pool, sizeof(m_heap_pool));
    ASSERT(m_heap_dev);
    htd_memheap_sram_dev_add(m_heap_dev);               // 注册后 htd_malloc 才可用
}

void* p = htd_malloc(128);                              // = htd_memheap_sram_malloc(128, __func__)
ASSERT(p);
p = htd_realloc(p, 256);
htd_free(p);
```
