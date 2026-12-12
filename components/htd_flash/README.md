# htd_flash

建立在 MTD 之上的 NOR Flash 存储工具集。一个公共层（地址换算 + 跨页读写 + 窗口保护）加四个开箱即用的数据组织方式。

- 四件套：**flashbox**（分块存记录，块可整块淘汰）、**flashkv**（key-value）、**flashlog**（环形日志）、**flashvar**（单条最新值）
- 地址模型统一：一段 `[start, end)` 的窗口 + 擦除单位，所有跨页、回绕由 common 层处理，上层只写"逻辑地址"
- 掉电语义明确：box 靠**槽尾提交字**、kv 靠**头部 checksum + index**、log 靠**页头 crc**、var 靠**记录头 crc8 + index**，都做到"写一半的那条自动作废、不影响其它数据"
- 驱动失败只有一个出口：`htd_flash_port.c` 里三个函数各一句 `ASSERT`，模块内部不散落"擦除失败/写入失败"分支
- 句柄不自建：`htd_flash_handle_init()` 按 `[start, len)` 去 MTD 设备表里找设备，找不到返回错误
- 纯 C99、无 OS 依赖（锁通过 port 层弱宏映射到信号量），主机侧可全量回归（含掉电注入）

---

## 1. 目录结构

```
components/htd_flash/
├── Kconfig                      menuconfig 选项（总开关 + 四个子开关）
├── SConscript                   scons 构建入口
├── htd_flash_port.h             ★ 对外总头：错误码、弱依赖宏、四个功能开关
├── htd_flash_port.c             ★ 平台对接：flash 三个接口 + sync，句柄初始化
├── htd_flash_common.h/.c        地址换算、跨页读写、range 系列、锁、crc8 包装
├── htd_flash_section.h          section/region 宏（编译期常量表用，与存储逻辑无关）
├── htd_flash_box.h/.c           flashbox：分块 + 记录 + 提交字
├── htd_flash_kv.h/.c            flashkv：key-value + 页交换 + 局部 GC
├── htd_flash_log.h/.c           flashlog：环形页日志
└── htd_flash_var.h/.c           flashvar：单条最新值
```

依赖方向是单向的：`box/kv/log/var` → `common` → `port` → `htd_dev_mtd`。四件套之间互不依赖，可以只编其中一个。

---

## 2. 四个模块怎么选

| | flashbox | flashkv | flashlog | flashvar |
|---|---|---|---|---|
| 数据形态 | 多条等长记录，按 tag 分块 | key → 变长值 | 不定长字节流 | 单条最新值 |
| 容量上限 | 由分区和块表决定 | 单条 2032 B | 只受分区大小限制 | 单条 248 B |
| 旧数据 | 块写满/块表满时整块淘汰 | 同 key 覆盖，旧记录变垃圾回收 | 环绕覆盖最旧页 | 只保留最后一条 |
| 掉电粒度 | 一条记录（槽尾提交字） | 一条记录（头 checksum） | 一页（页头 crc） | 一条记录（crc8 + index） |
| 最小分区 | 1 个擦除单位 × 块数 | 3 个擦除单位 | 2 个擦除单位 | 2 个擦除单位 |
| 典型用途 | 采集数据按天分块、按序号回读 | 设备参数、标定值 | 运行日志、崩溃现场 | 升级进度、状态机、断电续传点 |

一句话选型：

- 要"按时间/序号取某一条"→ **flashbox**
- 要"给我 key 就还我值，断电不丢"→ **flashkv**
- 要"一直往里写，读最近 N 字节"→ **flashlog**
- 只要"最后一个值"（进度、状态）→ **flashvar**

---

## 3. 设计思路与优势

### 3.1 四条设计原则

**① 一种数据形态配一种结构**

四个模块各自固定 on-flash 布局，没有 schema、没有名字索引、没有通用查询层。一条记录的元数据开销被压到 4~8 字节：

| 模块 | 每条元数据 | 内容 |
|---|---|---|
| flashbox | 4 B | 提交字（撕裂判定） |
| flashkv | 8 B | checksum 8b / key 12b / len 12b / index 32b |
| flashlog | 0（每页 8 B） | pidx / magic / crc |
| flashvar | 8 B | magic / crc8 / len / index |

代价是"一种形态一个模块"，收益是每条记录几乎没有额外开销，格式一旦定稿也很难跑偏。

**② 索引放 RAM，flash 只存数据**

- box：块表 12 B/块（≤255 块）
- kv：key 表 2 B/key（≤4094 key）
- log / var：无索引

读取时先查 RAM 里的表拿到地址，再去 flash 读那一条，不需要"扫 flash 找名字"。代价是 RAM 随规模线性增长并且有上限，收益是读延迟基本不随分区里已有的数据量变化。

**③ 写一次编程，擦除显式化**

- box 一条记录 = 数据 + 提交字，一次 `htd_flash_write`
- kv 一条记录 = 8 B 头 + 值，一次写
- log 一页 = 页头 + 数据，跨页才擦
- var 一条 = 头 + 值，一次写

common 层不隐式擦除：`htd_flash_write` 只写不擦，擦哪一页由调用方用 `erase` / `range_erase` 显式决定——擦除是破坏性的，只有上层知道哪一页可以丢。

代价是掉电判定必须靠结构（提交字、crc、长度上限），不能靠"状态字 + 事务"；收益是每条记录的编程次数是 1，不需要把一条记录拆成多次编程。

**④ 策略外置：设备端只负责"存得可靠、取得出来"**

- `tag + index` 是无状态游标：消费方自己记住"取到第几段第几条"，设备不维护"是否已读/已上报"
- 块表满按 `serials` 淘汰最老的块，是纯 FIFO，不猜"哪条已经没用了"
- 段元数据（功能名、开始时间、采样率）放 `user_data`，不参与格式

这样设备端不背消费者状态机：多消费者（本地屏 + 云端）各自持游标互不干扰，换设备、清数据也不影响消费侧的续传逻辑。

四条原则落到可测量的指标上：

- **写**：稳态一次编程（约 0.7 ms），不需要为一条记录付多次编程
- **读**：一次块表/数组查找加 1~2 次 flash 读，与分区里已有多少数据无关
- **RAM**：2 B/key、12 B/块，没有隐藏缓存，容量可以按 key 数/块数直接算出来
- **抖动**：没有"整扇区搬运"式的长阻塞，最坏是一次页擦除加一页内的搬运
- **掉电**：box 的撕裂判定是确定性的（槽尾提交字），不依赖概率校验

### 3.2 写入性能

写延迟 ≈ 编程次数 × 页编程时间 + 擦除次数 × 擦除时间。以常见 SPI NOR 为例（页编程 0.7 ms、4 KB 扇区擦除 45 ms 量级，具体以器件手册为准）：

| 操作 | 编程次数 | 擦除次数 | 说明 |
|---|---|---|---|
| box append（同页） | 1 | 0 | 数据 + 提交字一次写 |
| box append（跨页） | 2 | 1 | 擦新页 + 写 user_flag + 写记录 |
| box add（跳号） | 1 | 跨页数 | 中间页擦成空洞 |
| box 建块 | 1 | 1 | 擦 head+user_data 页 + 写头 |
| box trunc | N+2 | 1 | 搬前 N 条 + 写新头 + 写旧头 |
| kv write（同页） | 1 | 0 | 8 B 头 + 值 |
| kv write（换页） | κ+3 | 1 | 残尾封口 + 搬 κ 条 + 交换标记 + 写新记录 |
| log write（同页） | 1 | 0 | |
| log write（跨页） | 2 | 1 | 写页头 + 数据 |
| var set（同页） | 1 | 0 | |
| var set（换页） | 1 | 1 | 新页整条写 |

稳态（不跨页、不换页）每次写 = **1 次编程 ≈ 0.7 ms**，延迟与分区大小、已有数据量无关。

抖动来自擦除。这些动作的频率是"每页一次"，不是"每次写一次"：

| 模块 | 擦除频率 | 一次擦除时是否搬运数据 |
|---|---|---|
| box | 每建一块一次 | 不搬（块淘汰是整块作废） |
| kv | 每写满一页一次 | 搬一页内仍有效的 key |
| log | 每写满一页一次 | 不搬（直接覆盖最旧页） |
| var | 每写满一页一次 | 不搬（丢掉该页最旧一条） |

写放大（写入量 / 有效数据量）：

- box ≈ 1.0（块淘汰不搬运，只有 trunc 会搬一次前 N 条）
- kv ≈ 1 + κ/n（n 为一页能装的有效记录数，κ 为换页时搬走的条数）
- log ≈ 1.0，代价是最旧数据被覆盖
- var ≈ 1.0

### 3.3 读取性能

| 操作 | flash 读次数 | 复杂度 | 说明 |
|---|---|---|---|
| box get(tag, index) | 1 | O(块数)，RAM 内线性扫 | 12 B/项，≤255 项 |
| box last_get(tag) | 1 | 同上 | 用 eidx 直接算槽位 |
| box get_lots | ⌈len / data_len⌉ | 同上 | 连续批读 |
| kv read(key) | 2 | O(1) | 8 B 头取 index + 读值 |
| log read(offset, len) | ⌈len / 页容量⌉ | O(1) | 按逻辑偏移跨页 |
| var get | 2 | O(1) | 读记录头 + 读值 |

关键特性：**读延迟与分区里已有的数据量无关**。100 条和 10000 条，`get(tag, index)` 都是一次块表查找加一次读；10 个 key 和 1000 个 key，`read` 都是一次数组下标加两次读。

挂载是一次性的 O(总页数) 扫描，只发生在上电：

| 模块 | 挂载做什么 | 量级 |
|---|---|---|
| box | 两遍扫块头 + 每块从尾部批扫 eidx | 页数 + 每块 N/4 次批读 |
| kv | 扫页头找数据起点与交换页链 | 页数 × 1 次读 |
| log | 扫页头选最旧/最新页 | 页数 × 1 次读 |
| var | 扫记录头取最新一条 | 有效记录数 × 1 次读 |

### 3.4 资源占用

对象 RAM 由 `create` 分配，模块自身没有静态 RAM（实测四个模块的 RW/ZI 都是 0，common 只有 4 B 的全局锁指针）：

| 模块 | 对象本身 | 随规模增长 | 上限 |
|---|---|---|---|
| flashbox | 约 64 B | 12 B/块 | 255 块 → 约 3.0 KB |
| flashkv | 约 56 B | 2 B/key | 4094 key → 约 8.0 KB |
| flashlog | 约 52 B | 0 | — |
| flashvar | 约 56 B | 0 | — |

典型配置的 RAM 总账：

| 配置 | RAM |
|---|---|
| 200 个参数的 kv（64 KB 分区） | 56 + 400 ≈ 460 B |
| 7 段 × 64 KB 的 box（64 KB 分区） | 64 + 84 ≈ 150 B |
| log 64 KB + var 8 KB | 52 + 56 ≈ 110 B |

栈峰值：box 一条记录用 64 B 槽缓冲（`FLASHBOX_DATA_MAX_LEN + 4`）加少量局部变量，约 100 B；kv / log / var 都在 100 B 以内。

ROM（armclang -O2，Cortex-M4，`-Wall`，fromelf 实测）：

| 模块 | text | RO Data |
|---|---|---|
| flashbox | 14.1 KB | 1.26 KB |
| flashkv | 5.7 KB | 1.03 KB |
| flashlog | 2.6 KB | 0.36 KB |
| flashvar | 1.7 KB | 0.35 KB |
| common | 1.8 KB | 0.23 KB |
| port | 0.4 KB | 0.10 KB |
| 合计 | 26.3 KB | 3.33 KB |

RO Data 主要是调试打印格式串和 `ASSERT` 字符串；四个 `.c` 的 `DEBUG_LVL` 独立定义，可以按模块关掉打印。

### 3.5 适配场景与容量估算

适合：

| 场景 | 用哪个 | 关键理由 |
|---|---|---|
| 定时采集（一分钟一条），按天/按会话分块 | box | tag = 段，index = 段内序号，随机可寻址 |
| 按需开启的会话采集（心率、运动、诊断） | box | 不需要绝对时间，段与段天然隔离 |
| 设备参数、标定值、出厂信息 | kv | 整数 key，2 B/key，读 O(1) |
| 运行日志、崩溃现场、告警流水 | log | 字节流，零记录开销，环形覆盖 |
| 升级进度、状态机、断电续传点 | var | 单值，一次写，8 KB 分区即可 |
| 多消费者各自记录消费进度 | box | 无状态，游标在消费方 |

需要换方案或调整参数的情况：

| 需求 | 原因 | 出路 |
|---|---|---|
| 单条记录 > 60 B | `FLASHBOX_DATA_MAX_LEN` 默认 60，位域上限 127 | 调大宏（同时抬栈）或改用非定长方案 |
| 按时间范围检索历史 | box 只有 tag/index，没有时间轴 | 上层用 tag 编码时间，或自己维护"时间 → tag"映射 |
| 记录级"已上报/已处理"标记 | 设计上不固化消费状态 | 放上位机 |
| 跨记录事务 | 无事务层 | 用"写新块 + 旧块作废"的模式自己实现（`trunc` 就是这么做的） |
| key 数 > 4094 或分区 > 256 KB | 16 位 key 表 / 16 位地址编码 | 拆成多个实例、多个分区 |

容量估算：

```
box：每块 = ALIGN_UP(16 + ALIGN4(user_data_len) + N × (data_len + 4), erase_unit)
     N 由块容量决定（index 为 16 位，最多 65535），且 block_len / erase_unit < 32
     分区 ≥ erase_unit × block_count（fixed 模式还要 ≥ block_len × block_count）

kv： 有效数据 = Σ(8 + len)，分区 ≥ 3 × erase_unit
     留 1 页做交换，再留约 20% 余量给 append 产生的垃圾

log：可用 ≈ (页数 - 1) × (erase_unit - 8)

var：单条 ≤ min(FLASHVAR_MAX_SIZE - 8, erase_unit - 8)，分区 ≥ 2 × erase_unit
```

举例（4 KB 页）：

- 心率：每条 16 B，一段最多 300 条 → 每块约 6 KB，向上取 8 KB；8 段 = 64 KB
- 参数：100 个 key、平均 100 B → 约 10.5 KB 有效数据，32 KB 分区就有足够余量
- 日志：64 KB 分区 → 约 60 KB 可读数据

---

## 4. 快速上手

### 4.1 前置：先有 MTD 设备

`htd_flash` 不碰寄存器，它通过 `htd_dev_mtd_find(start, len)` 找一个**覆盖该区间**的 MTD 设备，然后从设备上取 `page_size` / `erase_unit`。所以使用前必须已经把 flash 注册进 MTD（内 flash、NOR、SPI NAND 的驱动都会向 MTD 注册设备）。

```c
// 注册由驱动完成，应用侧只需要给出分区地址
flash_handle_t flash;
int32_t ret = htd_flash_handle_init(&flash, 0x08040000, 64 * 1024);
if (ret != ERR_FLASH_SUCCESS) {
    // ERR_FLASH_NOT_FOUND：这段地址没有设备覆盖（分区表/驱动没配对）
}
```

四个模块的 `create()` 内部都会自己调一次 `htd_flash_handle_init`，一般不需要手动建句柄。

### 4.2 flashbox

```c
static const flashbox_config_t cfg = {
    .start_addr      = 0x08040000,
    .flash_size      = 7 * 64 * 1024,
    .block_len       = 64 * 1024,   // 一天一块：64KB
    .data_len        = 60,          // 一条记录 60 字节（4 的倍数，<= FLASHBOX_DATA_MAX_LEN）
    .user_data_len   = 32,          // 每块预存 32 字节自定义头
    .fixed_size_flag = 1,           // 块大小固定，支持按 index 跳号写
    .block_count     = 7,           // 最多 7 块（7 天）
};

htd_flashbox_t* p_box = htd_flashbox_create(&cfg);
ASSERT(p_box);

// tag = 天（timestamps / 86400），index = 当天第几条（从 0 开始）
htd_flashbox_add(p_box, day_tag, minute_index, &sample);   // 指定序号写（可跳号）
htd_flashbox_append(p_box, day_tag, &sample);              // 顺序写（写在 eidx 处）

uint8_t buf[60];
htd_flashbox_get(p_box, day_tag, minute_index, buf);       // 按序号读
htd_flashbox_last_get(p_box, day_tag, buf);                // 读最后一条
```

### 4.3 flashkv

```c
flashkv_t* p_kv = htd_flashkv_create(0x08060000, 64 * 1024, 8);  // 8 个 key
ASSERT(p_kv);

uint32_t baud = 115200;
htd_flashkv_write(p_kv, 0, &baud, sizeof(baud));      // key 0

int32_t len = htd_flashkv_read(p_kv, 0, &baud, sizeof(baud));
if (len < 0) { /* ERR_FLASH_NOT_FOUND：这个 key 从没写过 */ }
```

### 4.4 flashlog

```c
flashlog_t* p_log = htd_flashlog_create(0x08070000, 64 * 1024);
ASSERT(p_log);

htd_flashlog_line_print(p_log, "boot, reason=%d", 3);  // 带换行的格式化写
uint8_t buf[256];
uint32_t total = htd_flashlog_data_len(p_log);         // 当前有效字节数
int32_t n = htd_flashlog_read(p_log, total - 100, buf, 100);  // 读最近 100 字节
```

### 4.5 flashvar

```c
flashvar_t* p_var = htd_flashvar_create(0x08080000, 8 * 1024);
ASSERT(p_var);

uint32_t offset = 0x1234;
htd_flashvar_set(p_var, &offset, sizeof(offset));       // 覆盖式更新

uint32_t back = 0;
if (htd_flashvar_get(p_var, &back, sizeof(back)) < 0) { /* ERR_FLASH_NOT_FOUND */ }
```

---

## 5. 配置选项

### 5.1 Kconfig

| 选项 | 默认 | 说明 |
|---|---|---|
| `HTD_FLASH_UTILITY_BOX_ENABLE` | n | 总开关，`SConscript` 的 `depend` 就是它；关掉整个组件不参与编译 |
| `HTD_FLASH_BOX_ENABLE` | n | 编入 `htd_flash_box.c` |
| `HTD_FLASH_KV_ENABLE` | n | 编入 `htd_flash_kv.c` |
| `HTD_FLASH_LOG_ENABLE` | n | 编入 `htd_flash_log.c` |
| `HTD_FLASH_VAR_ENABLE` | n | 编入 `htd_flash_var.c` |

总开关只决定"这个 components 目录参不参与构建"，具体哪个 .c 有没有内容由子开关决定。

### 5.2 编译期宏

| 宏 | 默认 | 说明 |
|---|---|---|
| `FLASHBOX_DATA_MAX_LEN` | 60 | 一条记录的用户数据上限（`htd_flash_box.h`）。改它会同时抬高 RAM 里的槽缓冲 |
| `FLASHKV_VAL_MAX_LEN` | 2032 | kv 单条值上限（`2048 - 16`，`htd_flash_kv.h`） |
| `FLASHVAR_MAX_SIZE` | 256 | var 单字节数（含 8 字节头，可用 248），`htd_flash_var.h` |
| `DEBUG_LVL` | 各 .c 内 4 | 每个 .c 顶部单独定义；`print_debug` 随 `htd_task.h` 的 `DEBUG_LVL` 开关 |

### 5.3 弱依赖（`htd_flash_port.h` 顶部，工程里定义了就用工程的）

`ASSERT`、`htd_memset/memcpy/memmove/memcmp/strlen/strcmp`、`htd_malloc/free`、`print_debug/print_warning/print_error`、`htd_snprintf/htd_vsnprintf`。

port.h 自带的 `ASSERT` 默认是**空宏**，目的是让组件能独立编译；实际工程里由 `htd_task.h` 提供真正的 `ASSERT`（DEBUG 版本下生效）。**调试期务必打开**——模块把所有"不可能发生"的情况都收敛到 ASSERT 上了。

---

## 6. 配置注意事项（违反就是编译过但跑飞 / 静默丢数据）

1. **`erase_unit` 必须是 2 的幂，`start` / `end` 必须落在擦除单位边界上**。`handle_init` 与各模块的 `param_assert` 都会检查，不满足直接返回 `ERR_FLASH_INVALID_ARG`（`create` 返回 NULL）。
2. **`page_size <= erase_unit`**。`handle_init` 里 ASSERT。common 层按 `page_size` 切分单次写，按 `erase_unit` 做擦除与地址编码。
3. **所有 `htd_flash_read/write` 的地址和长度必须 4 字节对齐**，不满足直接返回 `ERR_FLASH_INVALID_ARG`（写路径还会打 warning）。上层结构体都是 4/8 字节倍长，正常使用不会踩；自己算偏移时注意。
4. **`htd_flash_write` 只写不擦**。名字里的"跨页"只是把一次写按 `page_size` 切成多次调用，**不会**替你擦目标页。往没擦的区域写，NOR 是 1→0 叠加，数据看起来"写进去了"其实是脏的。
5. **`htd_flash_erase` 一次只擦一个擦除单位**，地址必须是擦除单位对齐；跨页/回绕用 `htd_flash_range_erase(p_flash, page_addr, page_count)`，它会环绕到 `start`。
6. **`htd_flash_write/read` 不做窗口回绕**，`[addr, addr+len)` 必须完整落在 `[start, end)` 内；需要环绕用 `htd_flash_range_write/range_read`。
7. **flashbox 的 `data_len` 取值 4..60 且 4 字节对齐**。它是 `uint8_t data_len:7` 位域，超过 127 会回绕；因此 `create` 里用**配置原值**做 `> FLASHBOX_DATA_MAX_LEN` 拦截，别把这个判断改到位域上（132 会静默变成 4 并通过所有检查）。
8. **flashbox 的 `block_len` 必须是擦除单位整数倍**，且 `block_len / erase_unit < 32`（`user_flag` 只有 32 位，一页一位）。`user_data_len` 会向上对齐到 4。
9. **flashbox 的 tag 只能用 `0x0000..0xffef`**。`0xfff0..0xffff` 是保留段（`0xffff` = 空槽，写进 flash 的 tag 落在这段说明头部没写完，扫描整块丢弃）。业务传保留 tag 会 ASSERT。
10. **flashbox 的 `flash_size` 至少 `erase_unit * block_count`**；`fixed_size_flag=1` 时还要满足 `flash_size >= block_len * block_count`。
11. **flashkv 分区不能超过 256 KB**。key 表是一张 `uint16` 数组，存的是 `(addr - start) >> 2`，16 位 × 4 字节粒度 = 256 KB 上限，超了地址编码会截断。
12. **flashkv 的 `key_count` 必须 1..4094**，key 取值 `0..key_count-1`；`0xfff` 是无效 key 标记。分区至少 3 个擦除单位（1 个数据页 + 1 个交换页 + 1 个转动余量）。
13. **`FLASHVAR_MAX_SIZE` 改了要重刷**。var 读取时按 `head.len` 校验上限，改小后老记录会被判成非法整条跳过。
14. **四个 .c 用的是 `#if defined(HTD_FLASH_XXX_ENABLE)`**，只要宏被定义就参与编译——`#define HTD_FLASH_KV_ENABLE 0` 依然会把这个模块编进来。不想用就**不要定义**。
15. **别把 flashbox 的提交字搬到数据前面**。整套撕裂判定依赖"槽尾 4 字节是最后落地的"这一个物理事实（NOR 编程从低地址往高地址推进），换位置等于换语义。

---

## 7. 结构与流程

### 7.1 common 层：窗口 + 环形地址

所有模块共用同一个 `flash_handle_t`：

```c
struct flash_handle_s {
    uint32_t start;         // 窗口起点（擦除单位对齐）
    uint32_t end;           // 窗口终点（擦除单位对齐，不含）
    uint32_t page_size;     // 编程页大小，单次写按它切分
    uint32_t erase_unit;    // 擦除单位，也是地址编码粒度
    int32_t (*flash_write)(...);   // 全部由 port.c 填充
    int32_t (*flash_read)(...);
    int32_t (*flash_erase)(...);   // 成功返回擦除字节数
    int32_t (*flash_sync)(...);
    void*   p_user_data;    // 指向 htd_mtd_handle_t
};
```

两层地址换算，语义不同，别混：

| 函数 | 越界行为 | 用途 |
|---|---|---|
| `htd_flash_next_page_addr_get` | 到头**回到 start** | 页级环形遍历（log、kv、box 地址推进） |
| `htd_flash_next_addr_get(p, addr, distance)` | 到头**回到 start** | 字节级环形前进（box 槽地址计算） |
| `htd_flash_read/write` | 越界**返回错误**，不回绕 | 普通读写 |
| `htd_flash_range_read/write` | 越界**自动绕回 start** | log 数据流、box 跨块拷贝 |

### 7.2 flashbox：块布局

```
分区起始（擦除单位对齐）
┌─ block（block_len 字节，固定/不固定两种模式）
│ +0   magic      u32   0xa7b85d5a
│ +4   serials    u32   块序号，全表单调递增（新建块 = last_serials + 1）
│ +8   user_flag  u32   位图：bit N = 第 N 页还没用过（写头时按已占页数清 0，每擦一页清一位）
│ +12  tag        u16   片区标签
│ +14  addr       u16   本块起始地址（按擦除单位编码），放最后与物理地址互验
├─
│ +16  user_data  user_data_len 字节（4 字节向上对齐），每块预存一段自定义数据
├─
│ slot 0: data[data_len] + commit(4B = 0x00000000)
│ slot 1: data[data_len] + commit(4B = 0x00000000)
│ ...
│ 条数 data_count = (block_len - 16 - user_data_len) / (data_len + 4)
└──────────────────────────────────────────────────────────────
```

`serials` 决定"哪块更新"：同一个 tag 出现两块时（trunc 拷完、删旧块之前掉电），`flashbox_block_find` 取 `serials` 大的那块。

块是**从分区头往下顺序排**的：新块地址 = 上一块地址 + 上一块实际占用长度（固定尺寸模式就是 `+ block_len`）。块表满了就淘汰最老的一块（`tag` 置 `0xffff`）并复用它的槽位。

### 7.3 flashbox：记录槽与撕裂判定

一条记录 = `data_len` 字节数据 + 4 字节提交字，**一次写完**：

```
slot:  [ data (data_len) ][ commit 0x00000000 ]
                ↑ 先落                ↑ 后落（NOR 从低地址往高地址编程）
```

读取三态：

| 槽内容 | 判定 | 返回 |
|---|---|---|
| 整槽全 `0xff` | 空洞（从没写过 / 跳号跳过的位置） | `ERR_FLASH_SUCCESS`，数据填 `0xff` |
| 提交字 4 字节全 `0x00` | 完整记录 | `ERR_FLASH_SUCCESS`，数据有效 |
| 其它（提交字有 `0xff` 残留） | 写一半掉电，撕裂 | `ERR_FLASH_INVALID_DATA`，数据填 `0xff` |

撕裂记录**不迁移、不重写**，调用方拿到 `0xff` 就当这条作废，接着往后写即可——这是"采集数据掉一条不影响整体"的核心约定。

`eidx`（块内已写到第几条）不依赖 `user_flag`，而是**从块尾往前按 4 槽一批扫**，找到最后一个非全 `0xff` 的槽位：这样跳号写（`add`）留下的空洞不会让 `eidx` 算小，也就不会覆盖已有记录。

### 7.4 flashbox：create 的两遍扫描

```
第 1 遍（求序号基线 last_serials）
  按擦除单位逐页扫整个分区，每页读 16 字节头
    magic == 0xa7b85d5a ?
    addr  == (页地址 - start) / erase_unit ?      ← 首尾双验证，撕裂头必被拦
    tag   <  0xfff0 ?
  三条都过 → last_serials = max(last_serials, serials)

第 2 遍（建块表）
  同样三条过滤，通过的块按 serials 升序插入块表（最多 block_count 项）
  每条插入后做 eidx_adjust（从尾部批扫）

挂载过程只读 flash，不写任何东西：上电不会因为"修复"而丢数据。
```

为什么 `addr` 要放在结构体最后：头部撕裂通常发生在**尾部字段没落地**，`addr` 在最后一位，它和"扫描时的物理地址"对不上就说明头没写完；而 `serials` 变成 `0x00FF00FF` 这种中间态是漏过"全 `0xff`"检查的，必须靠 `addr` 兜住。

### 7.5 flashbox：写路径

```
append（顺序写）
  ├─ eidx >= data_count ? → ERR_FLASH_INVALID_ARG（块满，换块由上层决定）
  ├─ 目标槽所在页 != 上次写页 ? → erase(下一页) → 清 user_flag 对应位
  └─ 写整槽（数据 + 提交字）→ eidx++

add（指定序号写，要求 fixed_size_flag=1）
  ├─ index >= data_count 或 index < eidx ? → ERR_FLASH_INVALID_ARG
  ├─ 从上次写页的下一页起，逐页擦到目标槽所在页（中间页擦成 0xff，读出来就是空洞）
  └─ 写整槽 → eidx = index + 1
```

`add` 的存在理由：设备断电一小时后重新上电，这段时间的采集点全空着；上层用时间反推出序号直接 `add`，比"补一堆假记录"干净。

### 7.6 flashbox：新建块与截断

```
新建块（首次写某个 tag）
  ① 找空槽位 → 算出地址（上一块之后 / 或复用被淘汰块的地址）
  ② range_erase(head + user_data + 本次要写的数据)  ← 一次擦到位
  ③ 写 16 字节头（magic 最后可见）
  → 擦到一半掉电：head 页已被擦成 0xff，扫描不会认领这个块

trunc（把块截短到前 index 条）
  ① 新开一块，一次擦好 head+user_data+前 index 条所需页数
  ② 按槽整体拷贝前 index 条（连提交字一起拷，源/目的槽布局一致）
  ③ 数据搬完才写新块头（user_flag 填实际用了几页）
  ④ 旧块 magic 取反（= ~0xa7b85d5a），旧块从扫描视野里消失
  → ②途中掉电：新块没 magic，被忽略；旧块完好
  → ③之后掉电：两块同 tag，按 serials 取新的那块，内容正好是截断结果
```

### 7.7 flashkv：页交换 + 局部 GC

```
一页（erase_unit）内的记录：
  +0  head 8B: checksum:8 | key:12 | len:12 | index:32
  +8  data (len 按 8 字节向上对齐)
  ...

交换页标记（每页第一个记录位）：
  key=0xfff, checksum=0xff, len=4, index=swap_index, 数据 = 0xb5a6a7a5

写入时：
  当前页放不下这条？
    ├─ 本页剩余空间 >= 8B → 写一条"无效记录"把残尾封住（key=0xfff）
    ├─ addr 跳到 swap_addr
    ├─ flashkv_gc_section()：把 swap 页的下一页里仍有效的 key 搬进 swap 页
    ├─ swap_addr 后移一页，擦除，写入 swap_index+1 的标记
    └─ 新数据写在 swap 页里
```

`index` 是**每个 key 独立递增**的版本号（不是全局），读取时直接信 key 表指向的地址，`index` 只在回绕与 GC 校验时用。回绕上限 `0xfffffff8`，超过就从 1 重新开始。

`checksum` 是对值做 crc8，读的时候重算，不符就返回 `ERR_FLASH_INVALID_DATA`——这就是"写一半的那条无效"的判据。

### 7.8 flashlog：环形页

```
一页： +0 pidx(u32) | +4 magic(u16=0xf3f3) | +6 crc(u16，前 6 字节 hash) | +8 数据...
                                                        ↑ 有效数据 = erase_unit - 8

写入：数据不够当前页（或正好写到页首）→ 擦页 → 写页头(pidx+1) → 写数据
      绕回分区头时，最旧的一页被直接覆盖，rpos 前移
      同一个写请求跨页时：先把当前页剩余空间写满，再擦新页、写页头、接着写
      （顺序不能反：先擦页写头会让当前页尾部留下没写过的空白，重启后被当成有效数据读出来）
```

`pidx` 单调递增（上限 `0xfffffff8`）。挂载时扫全部分区，只认 magic/crc/pidx 都合法的页：
pidx 最大的那页对应 `wpos`，pidx 最小的对应 `rpos`；一页都认不出就按首次初始化重建
（擦首页、pidx=1）。页头 crc 不过的页不参与这个选举，但读流是按地址连续走的——
它若落在 `rpos..wpos` 之间，里面写了一半的内容仍会被读出来，表现就是"日志里夹一段残行"。

`htd_flashlog_read(offset, buf, len)` 的 `offset` 是**从最旧数据算起**的逻辑偏移，跨页时自动跳过页头；`offset >= data_len` 直接返回 `ERR_FLASH_FAILED`。

### 7.9 flashvar：追加 + 回绕

```
一条记录： +0 magic(u8=0x8a) | +1 crc(u8，crc8 覆盖数据) | +2 len(u16) | +4 index(u32) | +8 data
                                                                    ↑ 整体按 8 字节向上对齐

set()：整条（头+数据）一次写
       当前页剩余不够 → 跳到下一页；如果跨到了新页 → 先擦这一页
       （擦新页 = 丢弃该页里最旧的那条，等价于环形淘汰）
index 到 0xfffffff8 → 在 create/set 里归 1，保证 index+1 永不越过上限
```

挂载时全片扫一遍：空白槽（`magic/len/crc/index` 全 `0xff`）跳过、头非法按 8 字节步长跳过、crc 不过整条越过，剩下的按"无符号差值小于半程"比较新旧，取最新的一条。

---

## 8. 掉电语义一览

| 场景 | 结果 | 依据 |
|---|---|---|
| flashbox 记录写一半 | 该条作废（读出 `0xff`），后续记录不受影响，位置不再复用 | 槽尾提交字 ≠ 0 |
| flashbox 建块擦一半 | 块不可见，下次重新建 | 头部 magic 未落地 |
| flashbox trunc 拷一半 | 新块不可见，旧块完好，重来一遍 | 新块头最后写 |
| flashbox trunc 删旧块前掉电 | 两块同 tag，取 serials 大的（新块） | `serials` 比较 |
| flashbox 块头撕裂在尾部 | 整块丢弃 | `addr` 与物理地址互验 |
| flashkv 记录写一半 | 该条 crc8 不过 → 读取报 `ERR_FLASH_INVALID_DATA`，同 key 的上一条仍有效 | 头部 checksum |
| flashkv 页交换中掉电 | 交换页标记的 `index` 递增，挂载时按"连续 index"选当前交换页 | 页首标记链 |
| flashlog 页写一半 | 该页页头 crc 不过 → 不参与"最旧/最新页"选举；若它是分区里唯一写过的页，挂载按首次初始化重建，该页内容丢弃 | 页头 hash |
| flashvar 记录写一半 | crc8 不过 → 整条越过，退回上一条 | 头部 crc8 |

已知概率性弱点（未修改 on-flash 格式，如实说明）：

- `crc8` 对"撕裂后恰好算出同样校验值"的漏判概率约 1/256；`flashkv` 与 `flashvar` 都用 crc8（历史格式，改动需要迁移）。
- `flashlog` 的页头 hash 是 16 位，漏判概率约 1/65536。
- `flashbox` 的提交字是**确定性**判定（不是概率校验），写一半必然 ≠ 0。

已知容量限制：

- `flashlog` 的 `pidx` 到 `0xfffffff8` 后，新页头会被判非法（> `m_flashlog_pidx_max`），此后该页不再被认作有效页。按 4 KB 页、64 KB 分区算，要写满约 2.7 亿次整片才会到，实际项目碰不到；真到了调用一次 `htd_flashlog_clear()` 重建即可。

---

## 9. 对接方式（移植到新平台）

### 9.1 必须实现

`htd_flash_port.c` 依赖 MTD 的四个接口，通常不需要改：

| MTD 接口 | 被谁用 |
|---|---|
| `htd_dev_mtd_find(start, len)` | `htd_flash_handle_init` 找设备 |
| `htd_dev_mtd_page_size_get` / `erase_unit_get` | 填充 `page_size` / `erase_unit` |
| `htd_dev_mtd_read` / `write` / `erase` / `sync` | 三个 flash 回调 + sync |

自己的平台如果没有 MTD，把 `htd_flash_handle_init` 里"查设备 + 取 page_size / erase_unit + 挂 4 个回调"这几行换成直接读驱动参数即可，其余代码不用动。

### 9.2 失败收敛

**只有 port.c 判断驱动返回值**，三个函数各一句 ASSERT，上层完全不判错：

```c
static int32_t _flash_write(const flash_handle_t* p_fhandle, uint32_t addr, const uint8_t* p_buff, uint32_t buff_len)
{
    int32_t ret = htd_dev_mtd_write((htd_mtd_handle_t*)p_fhandle->p_user_data, addr, buff_len, p_buff);
    ASSERT(ret == (int32_t)buff_len);
    return ret;
}
```

这样"擦除失败/写入失败/读取失败"不会散落成几十个 if 分支；驱动不能完成请求就说明驱动坏了，就地停住比带着脏数据继续跑安全。

### 9.3 依赖组件

- `device/htd_dev_mtd`（必须）
- `common` 的 crc8（`htd_sfw_crc8`）、信号量锁（`htd_sem_lock_*`）、`htd_malloc/free`
- 无 OS 时把 `htd_flash_port.h` 里的锁宏和 malloc 宏换成裸机实现即可

---

## 10. 对外接口速查

```c
// ---- 公共层 ----
int32_t htd_flash_handle_init(flash_handle_t* p, uint32_t start_addr, uint32_t len);
void    htd_flash_init(void);                       // 建全局锁，可重复调用
int32_t htd_flash_erase(const flash_handle_t* p, uint32_t page_addr);   // 擦 1 个单位
int32_t htd_flash_read(const flash_handle_t* p, uint32_t addr, void* dst, uint32_t len);
int32_t htd_flash_write(const flash_handle_t* p, uint32_t addr, const void* src, uint32_t len);
void    htd_flash_sync(const flash_handle_t* p);
int32_t htd_flash_range_erase(const flash_handle_t* p, uint32_t page_addr, uint32_t page_count);
void    htd_flash_range_read(const flash_handle_t* p, uint32_t addr, void* data, uint16_t len);
void    htd_flash_range_write(const flash_handle_t* p, uint32_t addr, const void* data, uint32_t len);
uint32_t htd_flash_prev_page_addr_get(const flash_handle_t* p, uint32_t addr);
uint32_t htd_flash_next_page_addr_get(const flash_handle_t* p, uint32_t addr);
uint32_t htd_flash_addr_distance(const flash_handle_t* p, uint32_t pos1, uint32_t pos2);
bool     htd_flash_addr_in_range(const flash_handle_t* p, uint32_t start, uint32_t end, uint32_t addr);
uint32_t htd_flash_next_addr_get(const flash_handle_t* p, uint32_t addr, uint32_t distance);
bool     htd_flash_mem_allof(const uint8_t* dst, uint8_t val, uint16_t n);

// ---- flashbox ----
htd_flashbox_t* htd_flashbox_create(const flashbox_config_t* p_config);
int32_t htd_flashbox_destroy(htd_flashbox_t* p);
int32_t htd_flashbox_add(htd_flashbox_t* p, uint16_t tag, uint16_t index, const void* p_data);
int32_t htd_flashbox_append(htd_flashbox_t* p, uint16_t tag, const void* p_data);
bool    htd_flashbox_append_lots(htd_flashbox_t* p, uint16_t tag, const void* p_data, uint16_t unit_len, uint8_t count);
int32_t htd_flashbox_block_add(htd_flashbox_t* p, uint16_t tag);
int32_t htd_flashbox_block_trunc(htd_flashbox_t* p, uint16_t tag, uint32_t index);
int32_t htd_flashbox_get(htd_flashbox_t* p, uint16_t tag, uint16_t index, void* p_data);
int32_t htd_flashbox_last_get(htd_flashbox_t* p, uint16_t tag, void* p_data);
uint16_t htd_flashbox_max_serials_get(htd_flashbox_t* p, uint16_t tag);
uint16_t htd_flashbox_tag_get(const htd_flashbox_t* p, uint16_t tag, bool is_forward);
uint16_t htd_flashbox_last_tag_get(const htd_flashbox_t* p);
bool    htd_flashbox_block_check(htd_flashbox_t* p, uint16_t tag);
bool    htd_flashbox_block_serials_get(htd_flashbox_t* p, uint16_t tag, uint16_t* p_eidx);
int32_t htd_flashbox_get_lots_continuity(htd_flashbox_t* p, uint16_t tag, uint32_t index,
                                         uint8_t* p_data, uint8_t pos, uint8_t len,
                                         uint32_t* p_count, bool* p_is_end);
int32_t htd_flashbox_get_lots(htd_flashbox_t* p, uint16_t tag, uint16_t index,
                              uint8_t* p_data, uint32_t ftlb_info, uint32_t* p_count, bool* p_is_end);
int32_t htd_flashbox_add_block_data(htd_flashbox_t* p, uint16_t tag, const void* p_data,
                                    int32_t data_len, uint8_t pos, uint8_t len);
int32_t htd_flashbox_fast_add_block_data(htd_flashbox_t* p, uint16_t tag, const void* p_data, int32_t data_len);
uint32_t htd_flashbox_block_size_get(uint32_t data_size, uint32_t user_size, uint32_t erase_unit);
int32_t htd_flashbox_user_data_read(htd_flashbox_t* p, uint16_t tag, uint32_t offset, void* p_data, uint16_t size);
int32_t htd_flashbox_user_data_write(htd_flashbox_t* p, uint16_t tag, uint32_t offset, const void* p_data, uint16_t len);
void    htd_flashbox_block_clear(htd_flashbox_t* p, uint16_t tag);
int32_t htd_flashbox_clear(htd_flashbox_t* p);
void    htd_flashbox_block_info_print(htd_flashbox_t* p);

// ---- flashkv ----
flashkv_t* htd_flashkv_create(uint32_t start_addr, uint32_t len, uint16_t key_count);
int32_t htd_flashkv_destroy(flashkv_t* p);
int32_t htd_flashkv_read(flashkv_t* p, uint16_t key, void* p_data, uint16_t dat_len);
int32_t htd_flashkv_data_len_read(flashkv_t* p, uint16_t key);
int32_t htd_flashkv_write(flashkv_t* p, uint16_t key, const void* p_data, uint16_t data_len);
int32_t htd_flashkv_read_direct(flashkv_t* p, uint16_t key, void* p_data, uint16_t data_len);
void*   htd_flashkv_data_addr_get(flashkv_t* p, uint16_t key);
void    htd_flashkv_delete(flashkv_t* p, uint16_t key);
void    htd_flashkv_clear(flashkv_t* p);

// ---- flashlog ----
flashlog_t* htd_flashlog_create(uint32_t start_addr, uint32_t len);
int32_t htd_flashlog_destroy(flashlog_t* p);
int32_t htd_flashlog_write(flashlog_t* p, const uint8_t* p_buff, uint32_t buff_len);
int32_t htd_flashlog_read(flashlog_t* p, uint32_t offset, uint8_t* p_buff, uint32_t buff_len);
uint32_t htd_flashlog_data_len(flashlog_t* p);
void    htd_flashlog_clear(flashlog_t* p);
int32_t htd_flashlog_line_print(flashlog_t* p, const char* fmt, ...);

// ---- flashvar ----
flashvar_t* htd_flashvar_create(uint32_t start_addr, uint32_t len);
int32_t htd_flashvar_destroy(flashvar_t* p);
int32_t htd_flashvar_get(flashvar_t* p, void* p_buff, uint16_t buff_size);
int32_t htd_flashvar_set(flashvar_t* p, const void* p_buff, uint16_t buff_len);
```

错误码（`htd_flash_port.h`，全部负值）：`ERR_FLASH_SUCCESS`(0)、`FAILED`(-0x8001)、`NO_MEM`(-0x8002)、`INVALID_ARG`(-0x8003)、`NOT_FOUND`(-0x8004)、`INVALID_DATA`(-0x8005)、`BUSY`(-0x8006)、`NOT_SUPPORTED`(-0x8007)、`CHECKSUM_FAILED`(-0x8008)。

返回值约定：`create` 成功返回对象指针、失败返回 `NULL`；读接口成功返回**读到的字节数**、失败返回负错误码；写接口成功返回**写入的字节数**、失败返回负错误码。

---

## 11. 测试

主机回归（Windows，MSVC x64 + armclang Cortex-M4 双路）：

```powershell
cd tests\htd_mtd_host
pwsh -File .\run.ps1
```

| 变体 | 断言数 | 覆盖内容 |
|---|---|---|
| `test_mtd` | 79 | MTD 注册/查找/读写擦边界、ram 后端、core 层跨页与 range 回绕 |
| `test_modules` | 83 | kv / log / var / box 的基本读写、覆盖、删除、容量打满 |
| `test_power` | 1018 | kv / log / var 的掉电注入（每一步写操作后断电重启再校验） |
| `test_box` | 764 | flashbox 全量：20 组用例，含撕裂记录、跳号 add、块淘汰、trunc、addr 尾字段校验、tag 保留段 |
| `test_ext` | 25 | MTD 适配层移除保护 |
| `test_vfs_nand` | 22 | VFS FatFs NAND 后端（回归面，非本组件） |

- 合计 1991 条断言，全 0 失败；日志在 `build\host_test.log`，整体退出码 0。
- 同一批源码再用 armclang（Cortex-M4，`-O2 -Wall`）逐文件编译，含 `dbg_` 调试实例与 vfs 变体，全部 0 error 0 warning。
- 掉电模拟在 `sim_flash.c`：`sim_power_cut()` / `sim_power_cut_shape(n, torn_bytes, erase_percent)`，可以对"第 N 次操作"或"第 N 次写的第几个字节"精确断电，`torn` 只在触发那一次生效。

---

## 12. 常见问题

**`create` 返回 NULL，日志是 `no mtd device covers addr=..., len=...`**：分区地址没被任何 MTD 设备覆盖。检查分区表与驱动注册范围是否包含 `[start, start+len)`。

**`create` 返回 NULL，日志是 `end-start=...`**：分区太小，不满足模块最小擦除单位数（box 看块数、kv 3 个、log/var 2 个）。

**kv 读出来是 0，或者 `ERR_FLASH_NOT_FOUND`**：这个 key 从没写过；写过但读到 `ERR_FLASH_INVALID_DATA` 说明该条 crc 不过，是掉电撕裂的记录。

**flashbox 读某一条得到全 `0xff`**：三种可能——该序号从没写过（跳号空洞）、该条写一半掉电被作废、块本身已被淘汰。三者行为一致，调用方按"这条无效"处理即可。

**flashbox 写入返回 `ERR_FLASH_INVALID_ARG`**：`index >= data_count`（序号超块容量）、`index < eidx`（不许回头覆盖）、或 `append` 时块已满。块满要换 tag（新块）而不是硬塞。

**改了 `data_len` 之后老数据读不出来**：`data_len` 参与槽长计算，改了槽长整块布局就变了。分区里已有数据时不要改 `data_len` / `user_data_len`，要么清空分区要么换 tag。

**`flash_var` 的值莫名变回上一条**：说明最后一条 crc8 不过（写一半掉电），读取退回了前一条有效记录。这是设计行为。

**`flashlog` 里读到一段乱掉的残行**：那是写一半掉电的那一页。它的页头 crc 不过，不参与"最旧/最新页"选举，但读流是按地址连续走的，落在读区间里就会被读出来。按行解析时丢弃解析失败的那行即可。

**为什么 `htd_flash_write` 不帮我擦**：擦除是 `erase_unit` 粒度的破坏性操作，由上层决定擦哪一页才安全（哪些数据可以丢）。common 层只提供 `erase` / `range_erase` 两个显式入口。
