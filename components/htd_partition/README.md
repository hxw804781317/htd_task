# htd_partition 分区表组件

把 Flash 里的一张分区描述表解析成可查询的 `htd_partition_item_t`，上层按「名字 + 类型 + 子类型」定位分区，拿到地址、大小、擦除单位和 GC 系数。

```
flash_map.xlsx ──(partion_flash_map_to_bin.py)──> partition.bin ──(烧录)──> Flash @ HTD_PARTITION_ADDR
                                                                                  │
                                                                        htd_partition_init()
                                                                                  │
                                                        htd_partition_get() / htd_partition_show()
```

特点：

- 表结构固定 32 字节头 + 32 字节条目，小端，带双重 CRC。
- Excel 维护、脚本生成、写盘后回读自检。
- 平台相关能力全部收敛到 `htd_partition_port`，核心代码不碰硬件。

## 1. 目录结构

| 路径                                | 说明                                                                             |
| ----------------------------------- | -------------------------------------------------------------------------------- |
| `htd_partition.h`                   | 对外 API、`htd_partition_head_t` / `htd_partition_item_t`、类型/子类型宏、错误码 |
| `htd_partition.c`                   | 表解析、CRC 校验、查找、整表打印                                                 |
| `htd_partition_port.h`              | 平台对接声明：读句柄类型、CRC、地址与通用宏                                      |
| `htd_partition_port.c`              | 平台对接参考实现：按地址分派片内 Flash / 外部 NOR Flash                          |
| `Kconfig`                           | `HTD_PARTITION_ENABLE`、`HTD_PARTITION_ADDR`                                     |
| `SConscript`                        | 组件编译脚本，`Glob('./*.c')`                                                    |
| `tools/flash_map.xlsx`              | 分区表源文件（人工维护）                                                         |
| `tools/flash_map.bin`               | 由脚本生成、烧录到设备的二进制表（示例数据，7 条 / 256 字节）                    |
| `tools/partion_flash_map_to_bin.py` | Excel → bin 转换脚本（注意文件名拼写是 `partion`）                               |

## 2. 构建接入

### 2.1 Kconfig

```
menuconfig HTD_PARTITION_ENABLE      # 默认 y
    config HTD_PARTITION_ADDR        # hex，默认 0x8008000
```

`HTD_PARTITION_ADDR` 是分区表在 Flash 中的**绝对地址**，编译和烧录前按实际规划配置为预留扇区，并与 Excel 中的地址规划保持一致。

### 2.2 SConscript

```python
src += Glob('./*.c');
objs = DefineGroup('htd_console', src, depend=['HTD_PARTITION_ENABLE'], CPPPATH=inc)
```

`htd_partition_port.c` 依赖 `htd_task.h` 中的 Flash 驱动声明，需保证 include 路径可达。

### 2.3 工程目录自动生成 partition.bin

`tools/building.py` 的 `PrepareBuilding()` 里已加了自动生成逻辑，规则：

1. 取 `SConstruct` 所在目录，若存在 `flash_map.xlsx` 则调用 `tools/partition/partion_flash_map_to_bin.py`，输出同目录 `partition.bin`；
2. `partition.bin` 的 mtime 不早于 xlsx 时跳过，避免每次 scons 都转换；
3. 转换失败会直接终止 scons（非 0 退出），不会带着旧表/坏表继续编译；
4. `scons -c` 不生成，并把 `partition.bin` 纳入清理列表。

所以工程里放一份 `flash_map.xlsx`，直接 `scons` 就会得到 `partition.bin`；脚本运行环境需要 `openpyxl`。

## 3. 二进制格式

### 3.1 表头 `htd_partition_head_t`（32 字节，小端）

| 偏移 | 类型        | 字段              | 说明                                               |
| ---- | ----------- | ----------------- | -------------------------------------------------- |
| 0x00 | `uint32`    | `magic`           | 固定 `0x88776655`，文件里是 `55 66 77 88`          |
| 0x04 | `uint8[16]` | `reserve`         | 保留，脚本默认填 `0x00`                            |
| 0x14 | `uint32`    | `partition_cnt`   | 条目个数，上限 `HTD_PARTITION_ITEM_COUNT_MAX`(100) |
| 0x18 | `uint32`    | `partition_crc32` | 全部条目字节的 CRC32                               |
| 0x1C | `uint32`    | `head_crc32`      | 表头前 28 字节的 CRC32                             |

### 3.2 条目 `htd_partition_item_t`（32 字节，小端）

| 偏移 | 类型       | 字段         | 说明                                               |
| ---- | ---------- | ------------ | -------------------------------------------------- |
| 0x00 | `uint8`    | `magic`      | 固定 `0xA5`                                        |
| 0x01 | `uint8`    | `type`       | `0x00` code / `0x01` data / `0x02` partition_table |
| 0x02 | `uint8`    | `subtype`    | 见 4.3                                             |
| 0x03 | `uint8`    | `gc_radio`   | GC 系数，0–255                                     |
| 0x04 | `uint32`   | `address`    | 分区起始**绝对地址**（字节）                       |
| 0x08 | `uint32`   | `size`       | 分区长度（字节）                                   |
| 0x0C | `uint32`   | `erase_size` | 擦除单位（字节）                                   |
| 0x10 | `char[16]` | `name`       | ASCII，不足补 `0x00`，最长 15 字符                 |

### 3.3 CRC 与文件长度

- CRC 为 CRC-32/ADCCP（反射多项式 `0xEDB88320`），初值 `0xFFFFFFFF`、结果取反，等价于 Python `zlib.crc32()`。
- `head_crc32 = crc32(head[0:28])`；`partition_crc32 = crc32(所有条目字节)`。
- 文件长度 = `32 + partition_cnt * 32`，脚本默认不做尾部填充（需要按扇区补齐时用 `--pad-to`）。
- 空表约定：`partition_cnt == 0` 时脚本写 `partition_crc32 = 0`，固件此时**跳过条目 CRC 比对**。

结构不变式：`sizeof(head) == 32`、`sizeof(item) == 32`，`htd_partition_init()` 里有 `ASSERT` 守着。改结构体必须同步改脚本里的 `ITEM_FIXED_SIZE` / `ITEM_OFFSETS`、本文档的两张表，以及 `host_test/`。

## 4. Excel 填写

### 4.1 表头识别

默认取第一张工作表（可用 `--sheet` 指定）。脚本在前 10 行内寻找表头：同时包含「名字」和「地址」列的那一行即为表头。列顺序任意，多余列忽略。

### 4.2 列说明

| 列名（别名）                   | 必填 | 说明                                               |
| ------------------------------ | ---- | -------------------------------------------------- |
| `名字`（名称/name）            | 是   | ASCII，≤15 字符；`名字+type+subtype` 全局唯一      |
| `类型`（type）                 | 是   | `code` / `data` / `partition_table`，也可写 `0xNN` |
| `子类型`（subtype）            | 是*  | 见 4.3；`data` 类型留空按 `0x06`(undefined) 处理   |
| `地址`（address/offset）       | 是   | 绝对地址，支持 `0x…`、十进制、`32K/1M/4M`          |
| `大小`（长度/size）            | 是   | 字节数，格式同上，必须 > 0                         |
| `gc参数`（gc）                 | 否   | 0–255，留空按 0                                    |
| `擦除大小`（erase/erase_size） | 否   | 留空按 `--default-erase-size`（默认 `0x1000`）     |
| `是否加密`（加密）             | 否   | 结构体无此字段，脚本告警后忽略                     |
| `备注`                         | 否   | 纯注释，不参与生成                                 |

示例（`tools/flash_map.xlsx`，7 条）：

| 名字       | 类型 | 子类型     | 地址       | 大小 | gc参数 | 擦除大小 |
| ---------- | ---- | ---------- | ---------- | ---- | ------ | -------- |
| bootloader | code | bootloader | 0x08000000 | 32K  |        | 0x1000   |
| app        | code | app        | 0x08008000 | 128K |        | 0x1000   |
| app_ota    | code | app_ota    | 0x08028000 | 128K |        | 0x1000   |
| app_data   | data | flash_kv   | 0x12000000 | 32K  |        | 0x1000   |
| app_log    | code | flash_log  | 0x12008000 | 1M   |        | 0x1000   |
| music      | data | fatfs      | 0x64000000 | 4M   | 4      |          |
| image      | data | littlefs   | 0x64400000 | 4M   | 4      |          |

### 4.3 类型 / 子类型取值

`type`：`code`=0x00、`data`=0x01、`partition_table`/`ptable`=0x02，或直接写数字。

`subtype`：

| 写法             | 值        | 所属类型 |
| ---------------- | --------- | -------- |
| `bootloader`     | 0x00      | code     |
| `factory`        | 0x01      | code     |
| `app`            | 0x02      | code     |
| `bootloader_ota` | 0x03      | code     |
| `app_ota`        | 0x04      | code     |
| `fatfs`          | 0x80      | data     |
| `spiffs`         | 0x81      | data     |
| `littlefs`       | 0x82      | data     |
| `flash_kv`       | 0x90      | data     |
| `flash_log`      | 0x91      | data     |
| `flash_var`      | 0x92      | data     |
| `flash_box`      | 0x93      | data     |
| `ota_0`…`ota_15` | 0xA0–0xAF | data     |
| `any`            | 0xFF      | 不限     |
| `0xNN`           | 原值      | 自定义   |

大小写不敏感，也可直接写数字。

### 4.4 填写注意事项

1. **地址和大小必须显式填写**，脚本不自动排布，留空报错。
2. **地址是绝对地址**，不是相对偏移；`address + size` 不得溢出 32 位。
3. **脚本不检查重叠和 Flash 容量**，app / OTA / 文件系统区间要人工核对。
4. **大小按擦除单位对齐**（NOR 一般 0x1000），否则擦除会跨到相邻分区。
5. **名字 ASCII、≤15 字符**：`name[16]` 要留 `\0`；固件按 `strlen(name)+1` 比较，超长名字固件会直接判 NOT_FOUND。
6. **`名字+类型+子类型` 唯一**，重复会被脚本拒绝；同名不同类型允许。
7. **最多 100 条**。
8. 公式单元格要先保存/重算，脚本用 `data_only=True` 读缓存值，否则读到 `None`。
9. 不要用合并单元格、隐藏行列存数据。
10. `是否加密` 列当前无效，加密策略由上层按 type/subtype 决定。
11. 名字和地址都为空视为空行跳过；只填一个会报错。

## 5. 生成脚本

### 5.1 环境

```powershell
python -m pip install openpyxl
```

Python 3.7+，仅依赖 `openpyxl`。

### 5.2 用法

```powershell
# 默认输出同名 .bin
python tools\partition\partion_flash_map_to_bin.py flash_map.xlsx

# 指定输出
python tools\partition\partion_flash_map_to_bin.py flash_map.xlsx -o partition.bin

# 按 4KB 对齐，尾部补 0xFF
python tools\partition\partion_flash_map_to_bin.py flash_map.xlsx -o partition.bin --pad-to 4096

# 多工作表时指定
python tools\partition\partion_flash_map_to_bin.py flash_map.xlsx --sheet partitions_two_ota
```

### 5.3 参数

| 参数                   | 默认        | 说明                                                               |
| ---------------------- | ----------- | ------------------------------------------------------------------ |
| `input`                | —           | 输入 xlsx（位置参数）                                              |
| `-o/--output`          | 同名 `.bin` | 输出路径                                                           |
| `--sheet`              | 第一张表    | 工作表名                                                           |
| `--name-len`           | 16          | name 字段长度，条目大小按 4 字节对齐；**固件固定 32 字节，不要改** |
| `--default-erase-size` | `0x1000`    | 擦除大小留空时的默认值                                             |
| `--reserve-byte`       | `0x00`      | 表头 `reserve[16]` 填充值                                          |
| `--pad-to`             | 0           | 输出按 N 字节对齐、补 `0xFF`；0 不填充                             |
| `-q/--quiet`           | 关          | 只打印输出路径                                                     |

### 5.4 输出与自检

```
分区表: flash_map.xlsx -> partition.bin
表头   : magic=0x88776655  count=7  item_size=32  head=32 字节
        partition_crc32=0x68A0DC71  head_crc32=0x5B254A97

#   name             type   sub    address    size       erase  gc     ofs
0   bootloader       0x00   0x00   0x08000000 0x00008000 0x1000 0x00 0x020
...
文件大小: 256 字节
```

写文件后会回读校验 magic、count、两个 CRC 和逐条字段，任一不符报错，不会留下错误文件。退出码：`0` 成功、`2` Excel 解析/校验失败。

### 5.5 常见报错

| 报错                                        | 原因                         |
| ------------------------------------------- | ---------------------------- |
| `找不到表头（需要包含"名字"和"地址"列）`    | 表头不在前 10 行，或列名写错 |
| `第 N 行分区名字 ... 超过上限 15`           | 名字太长                     |
| `第 N 行分区重复`                           | `名字+type+subtype` 重复     |
| `第 N 行地址或大小为空`                     | 必填项缺失                   |
| `第 N 行 address+size 溢出入 32 位地址空间` | 地址+大小越界                |
| `分区数量 N 超过上限 100`                   | 条目过多                     |
| `缺少依赖 openpyxl`                         | 未安装依赖                   |

## 6. 固件 API

```c
int32_t htd_partition_init(void);   // 解析并校验分区表
int32_t htd_partition_get(htd_partition_item_t *p_item, const char *p_name,
                          partition_type_t type, partition_subtype_t subtype);
void    htd_partition_show(void);   // 按脚本同款格式打印整表
```

`htd_partition_init()` 的行为：

1. 入口先清空内部句柄和条目数，失败不会残留上一次的表；
2. 取读句柄，失败返回 `PARTITION_ERR_NOT_FOUND`；
3. 校验 magic、`partition_cnt <= 100`，不符返回 `PARTITION_ERR_FAILED`；
4. 校验 `head_crc32`，不符返回 `PARTITION_ERR_INVALID`；
5. 按 64 字节分块读条目并累加 CRC；读失败返回 `PARTITION_ERR_FAILED`；`cnt != 0` 时 CRC 不符返回 `PARTITION_ERR_INVALID`；
6. 成功保存句柄与条目数。

`htd_partition_get()` 的行为：

- 未初始化、`cnt == 0`、或 `strlen(p_name) >= 16` → `PARTITION_ERR_NOT_FOUND`；
- 逐条比较 `magic == 0xA5`、`type`、`subtype`，再把条目 `name` 拷到本地 17 字节缓冲补 `'\0'` 后比较；
- 命中则整条拷贝到 `p_item`，返回 `PARTITION_ERR_SUCCESS`。

错误码：

| 宏                        | 值      | 含义                               |
| ------------------------- | ------- | ---------------------------------- |
| `PARTITION_ERR_SUCCESS`   | 0       | 成功                               |
| `PARTITION_ERR_FAILED`    | -0x8401 | 表头格式错误、读 Flash 失败        |
| `PARTITION_ERR_NOT_FOUND` | -0x8402 | 地址无读后端、未初始化、未找到条目 |
| `PARTITION_ERR_INVALID`   | -0x8403 | CRC 校验失败                       |

示例：

```c
htd_partition_item_t item;
if (htd_partition_init() != PARTITION_ERR_SUCCESS) {
    /* 分区表不可用，不要继续 get */
}
if (htd_partition_get(&item, "app_data",
                      HTD_PARTITION_TYPE_DATA,
                      PARTITION_SUBTYPE_DATA_FLASH_KV) == PARTITION_ERR_SUCCESS) {
    /* item.address / item.size / item.erase_size 可用 */
}
```

## 7. `htd_partition_port` 对接

组件不直接操作硬件，平台能力收敛到两个函数 + 一组可覆盖宏（`htd_memset` / `htd_memcpy` / `htd_memcmp` / `htd_strlen` / `ASSERT` / `HTD_PARTITION_ADDR`）。

### 7.1 必须实现的两个接口

```c
typedef int32_t (*partition_flash_read_handle_t)(uint32_t addr, uint8_t *p_data, uint32_t data_len);

partition_flash_read_handle_t partition_flash_read_handle_get(uint32_t addr);
uint32_t partition_crc32(uint8_t *p_data, uint32_t data_len, uint32_t crcval);
```

读句柄约定：

- 按绝对地址读任意长度，**返回 0 表示成功，负值表示失败**（与 `peripherals/README.md` 中 `htd_dev_norflash_read` 的 `0 / 负值` 契约一致）；
- 必须支持非对齐的 32 字节读（表头）和 64 字节分块读（条目）；
- `partition_flash_read_handle_get()` 收到的是 `HTD_PARTITION_ADDR`，按地址判断落在片内 Flash 还是外部 NOR，返回对应读函数；无法识别返回 `NULL`；
- 表头和条目必须由同一个句柄读取，整张表不能跨区域。

### 7.2 集成步骤

1. 把 `htd_partition.c`、`htd_partition_port.c` 加入工程，头文件路径加入 include；
2. 配置 `HTD_PARTITION_ADDR` 为分区表预留扇区的地址；
3. 确保 Flash / NOR 驱动在 `htd_partition_init()` 之前初始化完成；
4. 启动阶段调用一次 `htd_partition_init()` 并检查返回值，失败时不要使用 `get()`；
5. 用脚本生成 bin，烧录到 `HTD_PARTITION_ADDR`，复位后 `htd_partition_show()` 对照脚本输出。

## 8. 集成检查清单

- [ ] `HTD_PARTITION_ADDR` 与烧录地址一致，且不与任何分区重叠
- [ ] `partition_cnt <= 100`，名字 ≤15 字符且 ASCII
- [ ] `名字+type+subtype` 唯一，地址大小不溢出
- [ ] bin 长度 = `32 + cnt*32`，头部 `55 66 77 88`
- [ ] `htd_partition_init()` 返回 `PARTITION_ERR_SUCCESS`
- [ ] `htd_partition_show()` 输出与脚本输出逐行一致
- [ ] `get()` 能查到预期分区，不存在的分区返回 `PARTITION_ERR_NOT_FOUND`
