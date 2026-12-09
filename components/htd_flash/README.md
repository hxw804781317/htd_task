# htd_flash Flash 存储

把一片 NOR/NAND Flash 抽象成 `flash_handle_t`，再在其上提供四种存储形态：kv、box、log、var。四种形态共用 `flash_config_t`（起止地址 + 锁回调），区别只在数据组织方式。

## 1. 物理 Flash 句柄

```c
typedef struct {
    uint32_t magic;
    const char* p_name;
    uint32_t page_size;                        // 页大小（读/写粒度）
    uint32_t erase_unit;                       // 擦除单位（扇区大小）
    void (*flash_write)(uint32_t addr, const uint8_t* p_buff, uint32_t buff_len);
    void (*flash_read)(uint32_t addr, uint8_t* p_buff, uint32_t buff_len);
    void (*flash_erase)(uint32_t addr, uint32_t size);
    void (*flash_sync)(void);
} flash_handle_t;

HTD_FLASH_HANDLE_REGISTER(name, page_size, erase_unit, read, write, erase, sync);
```

句柄自动注册到 `htd_flash_handle` 段，`flash_config_t.p_name` 按名字引用：

```c
static const flash_config_t m_cfg = {
    .p_name = "norflash_4k",
    .start = NORFLASH_MAP_START_ADDR,       // 仅控制台调试用；生产代码请改用 htd_partition 查询到的地址
    .end = NORFLASH_MAP_START_ADDR + (64 * 1024),
    .lock_handle = my_lock,          // 可为 NULL
    .unlock_handle = my_unlock,
};
```

公共约定：

- 区域至少 **2 个擦除单位**，`start / end` 按擦除单位对齐；
- `page_size`、`erase_unit` 必须是 2 的幂（内部用掩码做地址运算）；
- 写接口要求 **地址和长度都 4 字节对齐**；不对齐时底层返回 `ERR_FLASH_INVALID_ARG`，但 `htd_flash_write()` 仍会返回 `ERR_FLASH_SUCCESS`（返回值被吞），调用方必须自己保证对齐；
- **回调是 `void` 返回值**：驱动错误无法上传，`htd_flash_write / erase` 永远返回 `ERR_FLASH_SUCCESS`，需要对结果负责时自己在驱动里做读回校验；
- 并发保护用 `flash_config_t.lock_handle / unlock_handle`，多任务/中断同时访问时必须配；`htd_flash_init(lock, unlock)` 可设置全局锁（只生效一次，后传的会被忽略）。
- 组件自带的控制台调试命令（`flashkv_test` / `flashvar_test` / `flashbox_test`）在固定的 `NORFLASH_MAP_START_ADDR` 窗口上自检，**不经过 `htd_partition`**，由 `HTD_FLASH_DEBUG_ENABLE` 控制，生产构建必须保持关闭；应用层请通过 `htd_partition_get()` 取到分区地址后再初始化，不要照抄调试段里的地址。

## 2. 公共接口

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `void htd_flash_init(void (*lock)(void), void (*unlock)(void))` | — | 设置全局锁，只能设一次 |
| `const flash_handle_t* htd_flash_handle_find(const char* p_name)` | 句柄 / `NULL` | 按注册名查找 |
| `int32_t htd_flash_erase(const flash_handle_t* p_flash, uint32_t page_addr)` | 恒 `ERR_FLASH_SUCCESS` | 擦一个 `erase_unit`；`page_addr` 需按擦除单位对齐，否则擦错扇区 |
| `int32_t htd_flash_read(const flash_handle_t* p_flash, uint32_t addr, void* p_dst, uint32_t len)` | `ERR_FLASH_SUCCESS` / `ERR_FLASH_INVALID_ARG` | 自动按 `page_size` 拆分跨页读 |
| `int32_t htd_flash_write(const flash_handle_t* p_flash, uint32_t addr, const void* p_data, uint32_t data_len)` | 恒 `ERR_FLASH_SUCCESS` | 按 `page_size` 拆分跨页写；**不擦除、不做读改写**，写前目标区必须已擦干净；`addr/len` 需 4 字节对齐 |
| `void htd_flash_sync(const flash_handle_t* p_flash)` | — | 调驱动的 `flash_sync`（可为 NULL） |
| `int32_t htd_flash_range_erase(const flash_config_t* cfg, const flash_handle_t* p_flash, uint32_t page_addr, uint32_t page_count)` | `ERR_FLASH_SUCCESS` | 从 `page_addr` 起擦 `page_count` 个擦除单位，到 `cfg->end` 后回绕到 `cfg->start` |
| `void htd_flash_range_read(const flash_config_t* cfg, const flash_handle_t* p_flash, uint32_t addr, void* p_data, uint16_t data_len)` | — | 在 `[start,end)` 内读，越界自动回绕 |
| `void htd_flash_range_write(const flash_config_t* cfg, const flash_handle_t* p_flash, uint32_t addr, const void* p_data, uint32_t data_len)` | — | 在 `[start,end)` 内写，越界自动回绕 |
| `uint32_t htd_flash_prev_page_addr_get(cfg, p_flash, addr)` | 上一页地址 | 跨过 `start` 回到 `end - erase_unit` |
| `uint32_t htd_flash_next_page_addr_get(cfg, p_flash, addr)` | 下一页地址 | 跨过 `end` 回到 `start` |
| `uint32_t htd_flash_addr_distance(cfg, pos1, pos2)` | 环形距离 | 同地址返回 0 |
| `bool htd_flash_addr_in_range(cfg, start, end, addr)` | 是否在区间 | 处理回绕 |
| `uint32_t htd_flash_next_addr_get(cfg, addr, distance)` | 环形加偏移后的地址 | — |
| `bool htd_flash_mem_allof(const uint8_t* dst, uint8_t val, uint16_t n)` | 全等于 `val` 返回 true | 用于判断“空白/已擦除” |

内联辅助（`htd_flash_common.h`）：`htd_flash_is_erase_addr`、`htd_flash_erase_addr`、`htd_flash_next_page_addr`、`htd_flash_page_remain_len`、`htd_flash_page_position_get`、`htd_flash_is_same_page`，参数都是 `flash_handle_t*` + 地址。

错误码（`htd_flash_port.h`）：

| 宏 | 值 | 含义 |
| ---- | ---- | ---- |
| `ERR_FLASH_SUCCESS` | 0 | 成功 |
| `ERR_FLASH_FAILED` | -0x8001 | 通用失败 |
| `ERR_FLASH_NO_MEM` | -0x8002 | 空间不足 |
| `ERR_FLASH_INVALID_ARG` | -0x8003 | 参数错误 |
| `ERR_FLASH_NOT_FOUND` | -0x8004 | 未找到 |
| `ERR_FLASH_INVALID_DATA` | -0x8005 | 数据非法 |
| `ERR_FLASH_BUSY` | -0x8006 | 忙 |
| `ERR_FLASH_NOT_SUPPORTED` | -0x8007 | 不支持 |
| `ERR_FLASH_CHECKSUM_FAILED` | -0x8008 | 校验失败 |

## 3. htd_flash_kv 键值对存储

把区域当成“小型配置数据库”：key 为 `0 ~ key_count-1` 的序号，`key_count` 必须小于 4095（`0xFFF` 是内部“无效 key”保留值），值长度可变、最长 2032 字节（`FLASHKV_VAL_MAX_LEN = 2048-16`）。开关 `HTD_FLASH_KV_ENABLE`。

```c
typedef struct {
    uint32_t init_flag;
    volatile uint32_t addr;             // 当前写入地址
    volatile uint32_t swap_addr;        // 交换区写入地址
    key_table_t* p_key_table;           // RAM 索引表，key_table_t 为 uint16_t
    uint16_t key_count;
    const flash_config_t* p_cfg;
    const flash_handle_t* p_flash;
} flashkv_t;
```

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `int32_t htd_flashkv_init(flashkv_t* p_fkv, const flash_config_t* p_cfg, key_table_t* p_key_table, uint16_t key_count)` | `ERR_FLASH_SUCCESS` / 负错误码 | 扫描区域重建 RAM 索引表；`p_key_table` 由调用方提供，常驻 RAM（每 key 2 字节） |
| `int32_t htd_flashkv_uninit(flashkv_t* p_fkv)` | `0` | 只清 RAM 侧状态 |
| `int32_t htd_flashkv_write(flashkv_t* p_fkv, uint16_t key, const void* p_data, uint16_t data_len)` | 写入长度 `data_len` | `data_len=0` 等价删除该 key；空间不足时自动做页交换/GC |
| `int32_t htd_flashkv_read(flashkv_t* p_fkv, uint16_t key, void* p_data, uint16_t data_len)` | 数据长度 / 负错误码 | 带 crc8 校验；未初始化返回 **0**（不是错误码）；`dat_len` 小于实际长度返回 `ERR_FLASH_INVALID_ARG` |
| `int32_t htd_flashkv_data_len_read(flashkv_t* p_fkv, uint16_t key)` | 数据长度 / `ERR_FLASH_NOT_FOUND` | 只取长度，不读内容 |
| `int32_t htd_flashkv_read_direct(flashkv_t* p_fkv, uint16_t key, void* p_data, uint16_t data_len)` | 实读长度 / 负错误码 | 只读前 `data_len` 字节，**不做 crc 校验**；请求超过记录长度时按对齐后的记录长度截断 |
| `void* htd_flashkv_data_addr_get(flashkv_t* p_fkv, uint16_t key)` | 数据区地址 / `NULL` | 返回的是 flash 内部地址（`addr + sizeof(head)`），能否直接解引用取决于该地址是否在 CPU 映射区 |
| `void htd_flashkv_delete(flashkv_t* p_fkv, uint16_t key)` | — | 内部写一条空记录作废 |
| `void htd_flashkv_clear(flashkv_t* p_fkv)` | — | 清空所有 key |

使用要点：

- 写满自动做页交换，没有单独的 gc 接口；
- 掉电语义（逐字节掉电注入验证，39466 项检查 0 失败）：只允许“正在写的那条”丢或回退成旧值，其它 key 不受影响，也不会永久写不进去；
- 8 位 crc8 对“写到一半被掉电撕裂”的记录有 1/256 概率漏判成新值，属已知限制（未为此改 on-flash 格式）。

```c
static flashkv_t m_kv;
static key_table_t m_key_table[8];

htd_flashkv_init(&m_kv, &m_cfg, m_key_table, ARRAY_COUNT(m_key_table));
htd_flashkv_write(&m_kv, 0, &net_cfg, sizeof(net_cfg));       // key 0 存一份配置
htd_flashkv_read(&m_kv, 0, &net_cfg, sizeof(net_cfg));
```

## 4. htd_flash_box 分区记录存储

按 `tag + index` 组织数据块，同一 tag 可顺序追加多条同格式数据，支持块截断与遍历，适合事件记录、参数快照。开关 `HTD_FLASH_BOX_ENABLE`。

```c
typedef struct {
    uint32_t serials;               // 块序列号
    uint16_t addr;                  // 块地址编码
    uint16_t tag;                   // 标签
    uint16_t eidx;                  // 结束序号（不含）
    uint16_t sidx;                  // 起始序号
} block_info_t;

typedef struct {
    const flash_handle_t* p_flash;
    const flash_config_t* p_cfg;
    uint32_t block_len;             // 每块字节数
    uint32_t last_serials;          // 最大序列号，初始 0xFFFFFFFF
    block_info_t* p_block;          // 块表，调用方提供
    uint16_t init_flag;
    uint16_t data_count;            // 每块可放多少条数据
    uint8_t block_count;
    uint8_t fixed_size_flag:1;      // 定长/变长
    uint8_t data_len:7;             // 每条数据长度（≤64）
    uint16_t user_data_len;         // 每块附带的用户数据区长度
} flash_box_t;

FLASH_BOX_DEFAULT(p_ftl, block_len, data_len, fixed_size, user_data_len);
```

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `int32_t htd_flashbox_init(flash_box_t* p_ftlb, const flash_config_t* p_cfg, block_info_t* p_block, uint8_t block_count)` | `ERR_FLASH_SUCCESS` / 负错误码 | 绑定分区与块表；块表由调用方提供（RAM） |
| `int32_t htd_flashbox_uninit(flash_box_t* p_ftlb)` | `0` / `ERR_FLASH_INVALID_ARG` | 只清 RAM 状态 |
| `bool htd_flashbox_is_inited(flash_box_t* p_ftlb)` | `true` 已初始化 | — |
| `int32_t htd_flashbox_add(flash_box_t* p_ftlb, uint16_t tag, uint16_t index, const void* p_data)` | `ERR_FLASH_SUCCESS` / 负错误码 | **要求 `fixed_size_flag=true`**；`index < data_count`；`p_data` 不能全 `0xFF` |
| `int32_t htd_flashbox_append(flash_box_t* p_ftlb, uint16_t tag, const void* p_data)` | `ERR_FLASH_SUCCESS` / 负错误码 | 追加到该 tag 的最后，块满自动开新块；`NO_MEM` 表示块表用尽 |
| `int32_t htd_flashbox_block_add(flash_box_t* p_ftlb, uint16_t tag)` | `ERR_FLASH_SUCCESS` / `ERR_FLASH_NO_MEM` | 显式新开一个块 |
| `bool htd_flashbox_append_lots(flash_box_t* p_ftlb, uint16_t tag, const void* p_data, uint16_t unit_len, uint8_t count)` | `true` 全部写入 | 批量追加；`unit_len ≤ data_len`，`data_len ≤ 64` |
| `int32_t htd_flashbox_block_trunc(flash_box_t* p_ftlb, uint16_t tag, uint32_t index)` | `ERR_FLASH_SUCCESS` / `ERR_FLASH_INVALID_ARG` | 把块截到 `index`（该 index 之后作废） |
| `int32_t htd_flashbox_get(flash_box_t* p_ftlb, uint16_t tag, uint16_t index, void* p_data)` | `ERR_FLASH_SUCCESS` / `ERR_FLASH_FAILED` | 块不存在返回 `FAILED`；`index` 越界时把输出填 `0xFF` 并返回成功 |
| `int32_t htd_flashbox_last_get(flash_box_t* p_ftlb, uint16_t tag, void* p_data)` | `ERR_FLASH_SUCCESS` / 负错误码 | 读该 tag 最后一条 |
| `uint16_t htd_flashbox_max_serials_get(flash_box_t* p_ftlb, uint16_t tag)` | 当前结束序号 `eidx` / `0` | 名字叫 serials，实际返回该 tag 的 `eidx`（已写条数）；0 表示无该 tag 或未初始化 |
| `uint16_t htd_flashbox_tag_get(const flash_box_t* p_ftlb, uint16_t tag, bool is_forward)` | 相邻 tag / `0xFFFF` | `tag=0xFFFF` 取第一个（正向）或最后一个（反向） |
| `uint16_t htd_flashbox_last_tag_get(const flash_box_t* p_ftlb)` | 最后一个 tag / `0xFFFF` | — |
| `bool htd_flashbox_block_check(flash_box_t* p_ftlb, uint16_t tag)` | 是否存在 | — |
| `bool htd_flashbox_block_serials_get(flash_box_t* p_ftlb, uint16_t tag, uint16_t* p_sidx, uint16_t* p_eidx)` | 是否存在 | 输出起止序号，指针可传 `NULL` |
| `int32_t htd_flashbox_clear(flash_box_t* p_ftlb)` | `ERR_FLASH_SUCCESS` | 擦除全部块数据 |
| `void htd_flashbox_block_clear(flash_box_t* p_ftlb, uint16_t tag)` | — | 擦一个 tag 的块 |
| `bool flash_box_block_data_check(flash_box_t* p_ftlb, uint16_t tag, uint32_t data_bit_flag)` | 是否存在某类数据 | 位标记查询 |
| `void flash_box_block_data_clear(flash_box_t* p_ftlb, uint16_t tag, uint32_t data_bit_flag)` | — | 按位标记清除 |
| `int32_t htd_flashbox_user_data_read(flash_box_t* p_ftlb, uint16_t tag, uint32_t offset, void* p_data, uint16_t data_size)` | 实读长度 / `0`（块不存在） | 每块尾部用户数据区 |
| `int32_t htd_flashbox_user_data_write(flash_box_t* p_ftlb, uint16_t tag, uint32_t offset, const void* p_data, uint16_t data_len)` | 写入长度 / `0`（块不存在或目标非空） | 目标区必须仍是 `0xFF`，否则整次跳过；每次调用会 `htd_malloc(user_data_len - offset)` 做读回检查，注意堆余量 |
| `int32_t htd_flashbox_get_lots_continuity(flash_box_t* p_ftlb, uint16_t tag, uint32_t index, uint8_t* p_data, uint8_t pos, uint8_t len, uint32_t* p_count, bool* p_is_end)` | 实读字节数 / 负错误码 | 跨多条连续读；`pos/len` 为每条内的字节偏移与长度；`p_count` 返回条数，`p_is_end` 标记是否到块尾 |
| `uint32_t htd_flashbox_block_size_get(uint32_t data_size, uint32_t user_size, uint32_t erase_unit)` | 对齐后的块大小 | 规划分区用 |
| `void htd_flashbox_block_info_print(flash_box_t* p_ftlb)` | — | 打印所有块信息 |

时间戳辅助（`htd_flash_box.h` 内联）：`timestamps2tag(ts)`（天）、`timestamps2index(ts)`（当天第几分钟，一分钟一条）、`timestamps_increase/decrease(ts)`（±60 秒）。

## 5. htd_flash_log 数据流日志

把区域当成环形日志区：一直往后追加，写满后按页覆盖最旧数据。开关 `HTD_FLASH_LOG_ENABLE`。

```c
typedef struct {
    uint16_t init_flag;
    uint32_t rpos;                  // 最旧数据位置
    uint32_t wpos;                  // 最新数据位置
    uint32_t pidx;                  // 最后页序列号
    const flash_config_t* p_cfg;
    const flash_handle_t* p_flash;
} flashlog_t;
```

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `int32_t htd_flashlog_init(flashlog_t* p_rngbuf, const flash_config_t* p_cfg)` | `ERR_FLASH_SUCCESS` / 负错误码 | 扫描页头，找出最旧页（读指针）与最新页（写指针），并算出写断点 |
| `int32_t htd_flashlog_uninit(flashlog_t* p_rngbuf)` | `0` | 只清 RAM 侧标志 |
| `int32_t htd_flashlog_write(flashlog_t* p_rngbuf, const uint8_t* p_buff, uint32_t buff_len)` | 写入长度 | 长度可超过一页（内部按页拆分） |
| `int32_t htd_flashlog_read(flashlog_t* p_rngbuf, uint32_t offset, uint8_t* p_buff, uint32_t buff_len)` | 实读长度 / `ERR_FLASH_FAILED` | 从最旧数据起按偏移读；`offset` 超过有效长度返回 `ERR_FLASH_FAILED` |
| `void htd_flashlog_clear(flashlog_t* p_rngbuf)` | — | 所有页头写无效，再擦第一页重写页头 |
| `uint32_t htd_flashlog_data_len(flashlog_t* p_rngbuf)` | 有效数据长度 | 已扣掉每页 8 字节页头 |
| `int32_t htd_flashlog_line_print(flashlog_t* p_rngbuf, const char* fmt, ...)` | 写入长度 | printf 风格写一行；内部 320 字节缓冲，超长截断，不自动加 `\n` |

使用要点：

- `erase_unit` 必须是 2 的幂，区域至少 2 个擦除单位；
- 每页开头 8 字节页头（页序号 `pidx` + magic + crc16），可用空间 `erase_unit - 8`；
- 覆盖按页丢最旧数据，不是按字节；`read` 的 `offset=0` 永远指向最旧有效数据；
- 日志是裸数据流，没有逐条校验和分隔：掉电后最后一条可能被截断，读端自己按格式（如行尾 `\n`）判断。

```c
htd_flashlog_init(&m_log, &m_cfg);
htd_flashlog_line_print(&m_log, "boot: %s, tick=%d\n", "ok", 100);
uint8_t buff[256];
int32_t len = htd_flashlog_read(&m_log, 0, buff, sizeof(buff));
int32_t total = htd_flashlog_data_len(&m_log);
```

## 6. htd_flash_var 单变量存储

只存“一个变量”（可为结构体），每次 set 覆盖更新，适合节点参数、校准值。开关 `HTD_FLASH_VAR_ENABLE`。

```c
typedef struct {
    uint32_t init_flag;
    uint16_t index;
    uint16_t var_len;               // 最后写入长度
    uint32_t var_addr;              // 最后写入地址
    uint32_t var_waddr;             // 下次可写地址
    const flash_config_t* p_cfg;
    const flash_handle_t* p_flash;
} flashvar_t;

#ifndef FLASHVAR_MAX_SIZE
    #define FLASHVAR_MAX_SIZE       256
#endif
```

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `int32_t htd_flashvar_init(flashvar_t* p_var, const flash_config_t* p_cfg)` | `ERR_FLASH_SUCCESS` / 负错误码 | 扫描区域找最新记录并定位写指针 |
| `int32_t htd_flashvar_set(flashvar_t* p_var, const void* p_buff, uint16_t buff_len)` | 写入长度 / 负错误码 | `buff_len + 头长度 ≤ FLASHVAR_MAX_SIZE`（默认 256，即 payload 约 240 字节）；写满回绕 |
| `int32_t htd_flashvar_get(flashvar_t* p_var, void* p_buff, uint16_t buff_size)` | 数据长度 / 负错误码 | 缓冲小于实际长度返回 `ERR_FLASH_INVALID_ARG`；无数据返回 `ERR_FLASH_NOT_FOUND` |

使用要点：

- 区域至少 2 个擦除单位、按擦除单位对齐；
- 掉电语义（逐字节掉电注入 + 1/2/4 页回绕用例，4338 项检查 0 失败）：重启后只会读到“旧值”或“新值”，不会读到半条，也不会永久写不进去；
- 同样有 crc8 撕裂 1/256 漏判的已知限制。

```c
htd_flashvar_init(&m_var, &m_cfg);
htd_flashvar_set(&m_var, &cfg, sizeof(cfg));       // 掉电最多丢这一条，回退旧值
htd_flashvar_get(&m_var, &cfg, sizeof(cfg));
```

## 7. 命令与开关

- shell 命令：`flashkv_test`、`flashbox_test`、`flashvar_test`（`HTD_CONSOLE_SUPPORT_CMD` 打开时可用）；
- 总开关 `HTD_FLASH_UTILITY_BOX_ENABLE` 默认 n，四种子开关默认 n，按需打开。
