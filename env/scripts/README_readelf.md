# `readelf` —— htd_env 的 ELF 查看命令

`readelf` 是集成进 `htd_env_windows\scripts` 的一个命令，用来在 ConEmu 里直接看 MCU 固件 `.elf` 的
头部、段、节、符号表和内存占用，不用另外装 GNU 工具链，也不依赖 `arm-none-eabi-readelf`。

用在构建之后的自检：

- 链接地址对不对（`.text` / `.data` 落在哪个地址）；
- **Flash / RAM 各占多少**，离芯片容量还有多少余量；
- 各 `PT_LOAD` 段之间有没有**地址空洞**（有空洞时 objcopy 出来的 bin 会带填充，体积会变大）；
- 某个函数 / 全局变量有多大，落在哪个节；
- 符号表是否被 `strip` 掉了。

---

## 1. 安装

在 htd_env 的 ConEmu 窗口里执行一次即可：

```bat
pip install D:\github-open\htd_env_windows\scripts
```

改过 `scripts\cmds\cmd_readelf.py` 或 `scripts\env.py` 之后需要重装：

```bat
pip install D:\github-open\htd_env_windows\scripts --no-deps --force-reinstall
```

装完 `readelf` 出现在 `.venv\Scripts\` 下，`htd-env readelf ...` 与 `readelf ...` 两种写法等价。
命令只读文件，不需要 `Kconfig`，当前目录是中文路径（如 `D:\豆包项目\...`）也能直接用。

---

## 2. 基本用法

```bat
readelf app.elf              :: 默认：头部 + 段 + 节 + 内存布局
readelf app.elf -a           :: 全部，含符号表
readelf app.elf -m           :: 只看 Flash/RAM 占用和地址空洞
readelf app.elf -s           :: 只看符号表（按大小从大到小）
readelf app.elf -s -n 20     :: 只看最大的 20 个符号
readelf app.elf -g uart      :: 只看名字含 uart 的节和符号
readelf app.elf --json       :: 输出 JSON，给其他脚本用
```

文件不存在或不是 ELF 时打印一行 `error: ...` 并以退出码 `2` 结束，方便接在 `scons` 后面做检查。

---

## 3. 参数

### 3.1 显示内容

| 参数 | 说明 |
| --- | --- |
| 无参数 | 头部 + 程序头 + 节表 + 内存布局 |
| `-a`, `--all` | 上面这些再加符号表 |
| `-H`, `--header` | ELF 头：Class、Data、Machine、Entry、phoff/shoff 等 |
| `-l`, `--segments` | 程序头，含 Type / Flags / Vaddr / Paddr / FileSiz / MemSiz |
| `-S`, `--sections` | 节表，含 Name / Type / Addr / Offset / Size / Flg / Lk / Al |
| `-s`, `--symbols` | 符号表，含 Value / Size / Type / Bind / Vis / Ndx / Name；自动略过 `STT_FILE`、`STT_SECTION` 这类没有地址和大小的条目 |
| `-m`, `--memory` | 按 `PT_LOAD` 统计 Flash（FileSiz）和 RAM（MemSiz），并列出段间空洞、重叠 |

多个开关可以叠加，给了开关就只显示给的那几块；一个都不给时走默认组合。

### 3.2 过滤与排序

| 参数 | 说明 |
| --- | --- |
| `-g`, `--grep PATTERN` | 按名字过滤节和符号，默认不区分大小写、按子串匹配 |
| `-E`, `--regex` | 把 `--grep` 的值当正则用，例如 `-E -g "^rt_(thread|hw_)"` |
| `-n`, `--top N` | 节/符号最多显示 N 条，`0` 表示不限制 |
| `--min-size N` | 只显示不小于 N 字节的符号，找“谁把 Flash 吃完了”时很好用 |
| `--sort size\|addr\|name` | 符号排序，默认 `size`（从大到小），`addr` 按地址 |
| `--symtab NAME` | 指定符号表节名，默认优先 `.symtab`，没有就用第一个符号表节 |

`--symtab` 指定的节不存在时会打一行 `[WARN]`，符号部分按空处理，不影响其他内容。

### 3.3 输出

| 参数 | 说明 |
| --- | --- |
| `--json` | 输出 JSON（header / segments / sections / symbols / memory），忽略显示开关，总是给全量 |
| `--color auto\|always\|never` | 彩色策略，默认 `auto`：只在交互终端上色 |
| `--no-color` | 等价于 `--color never`，重定向到文件时建议加上 |

`--json` 的结构：

```json
{
  "file": "D:\\...\\app.elf",
  "header":   { "class": "ELF32", "machine": "EM_ARM", "entry": 134217728, "...": "..." },
  "segments": [ { "index": 0, "type": "PT_LOAD", "paddr": 134217728, "filesz": 4096, "...": "..." } ],
  "sections": [ { "index": 1, "name": ".text", "addr": 134217728, "size": 3720, "...": "..." } ],
  "symbols":  { "table": ".symtab", "count": 5222, "entries": [ { "name": "main", "size": 40, "...": "..." } ] },
  "memory":   { "flash_size": 5120, "ram_size": 6144, "image_start": 134217728,
                "image_end": 134222848, "gaps": [], "overlaps": [] }
}
```

地址都是十进制整数，十六进制只是人看的打印格式。

---

## 4. 输出示例

```text
Memory Layout
  #   Flg   Paddr        Vaddr        FileSiz      MemSiz       备注
  1   RWX   0x60010000   0x60010000   0x000a1a80   0x000b8c4c   .bss/未初始化 +94668 B

  Flash 占用 (FileSiz 合计): 662144 B (646.6 KiB)
  RAM   占用 (MemSiz 合计): 756812 B (739.1 KiB)
  镜像区间:                 0x60010000 - 0x600b1a7f  (662144 B (646.6 KiB))
  地址空洞: 无，各 PT_LOAD 段首尾相接，可直接 objcopy 成单个 bin
```

有空洞时逐条列出，例如：

```text
  地址空洞（bin 转换后会被填充，多为对齐间隙）:
    0x08001000 - 0x08002fff  8192 B (8.0 KiB)
```

段之间出现重叠会单独列在 `地址重叠` 下，这种情况基本可以确定链接脚本写错了。

节标志（`Flg`）含义：`W` 可写、`A` 需要占地址、`X` 可执行、`M` 可合并、`S` 字符串表、`T` TLS。
只看代码/常量用 `AX`（或单独的 `A`），`WA` 是 `.data`/`.bss`。

---

## 5. 常见用法

**确认镜像会不会超 Flash**

```bat
readelf build\app.elf -m
```

看 `Flash 占用` 和芯片容量对比；`RAM 占用` 是各段 `MemSiz` 之和，含 `.bss`，比 `FileSiz` 大是正常的。

**找出谁占了最大的一块**

```bat
readelf build\app.elf -s -n 30
readelf build\app.elf -s --min-size 1024
```

**查某个外设驱动编译进来没有、落在哪**

```bat
readelf build\app.elf -s -g uart
readelf build\app.elf -s -E -g "^rt_hw_"
```

**检查符号表有没有被 strip**

```bat
readelf build\app.elf -S -g symtab
```

没有任何输出说明符号表已经没了，此时 `-s` 只会打印 `（无匹配符号）`。

**给自动化脚本取数据**

```bat
readelf build\app.elf --json --no-color > build\elf_info.json
```

---

## 6. 与 `flash` 的配合

`flash` 按 `flash.json` 里的地址烧录，`readelf` 用来核对地址和大小是否和 JSON 一致：

```bat
readelf build\htd_app.elf -m          :: 先看 app 的实际地址区间和大小
flash --list                          :: 再看 flash.json 里配置的 addr / max_size
```

两者都只读文件或只读配置，`--list` 和 `readelf` 都不会碰硬件。
