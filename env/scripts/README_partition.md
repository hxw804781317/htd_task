# `partition` —— htd_env 的分区表转换命令

`partition` 把 `flash_map.xlsx` 转成设备可直接读的 `flash_map.bin`（htd_partition 模块的表），
和 `flash` 一样集成在 `htd_env_windows\scripts` 里，装一次就是全局命令。

- 表的结构、CRC 算法与固件 `htd_sfw_crc32()` 一致（等价 `zlib.crc32`）；
- 写完自动回读校验 magic、`partition_cnt`、两条 CRC 和每条条目，对不上直接报错；
- 不限制当前目录字符集，`D:\豆包项目\...` 这种中文路径可直接用。

---

## 1. 安装

在 htd_env 的 ConEmu 窗口里执行一次：

```bat
pip install -e D:\github-open\htd_env_windows\scripts --no-deps
```

改了 `cmd_partition.py` 后不用重装（`-e` 是链接安装），重装只在改 `setup.py` 的入口时做：

```bat
pip install -e D:\github-open\htd_env_windows\scripts --no-deps --force-reinstall
```

安装后有三个等价入口：

| 命令 | 说明 |
| ---- | ---- |
| `partition` | 简写，推荐 |
| `htd-partition` | 别名，避免重名时使用 |
| `htd-env partition` | 走 htd-env 的子命令分发 |

验证：

```bat
partition --help
```

---

## 2. 用法

```bat
partition flash_map.xlsx                        rem 输出同名 flash_map.bin + htd_partition_table.h
partition flash_map.xlsx -o build\flash_map.bin  rem 指定输出（头文件跟着 bin 走）
partition flash_map.xlsx --header inc\htd_partition_table.h  rem 单独指定头文件路径
partition flash_map.xlsx --pad-to 4096 -q        rem 4K 对齐，只打印输出路径
partition flash_map.xlsx --sheet Sheet1          rem 表不在第一张时指定
```

每次转换会同时写两个文件：

- `partition.bin`：烧到分区表扇区的那份；
- `htd_partition_table.h`：给固件编译用的地址宏，内容是 `#define HTD_PARTITION_ADDR 0x...`，取表里 `partition` 那一行的地址（名字优先，其次 `type=partition_table`），默认放在 bin 同目录；内容没变化时不重写文件，避免触发重编；表里没有 `partition` 行时只告警，不生成头文件。

| 参数 | 说明 |
| ---- | ---- |
| `input` | 输入 xlsx，必填 |
| `-o/--output` | 输出 bin，默认与输入同名 `.bin` |
| `--sheet` | 工作表名，默认第一张 |
| `--name-len` | `name` 字段长度，默认 16 |
| `--default-erase-size` | “擦除大小”留空时的默认值，默认 `0x1000` |
| `--reserve-byte` | 表头 `reserve[16]` 填充值，默认 `0x00` |
| `--pad-to` | 尾部按 N 字节补 `0xFF`，默认不补 |
| `--header` | 地址头文件路径，默认 bin 同目录的 `htd_partition_table.h` |
| `-q/--quiet` | 只打印输出路径 |

退出码：`0` 成功，`2` 输入/表格错误（表头缺列、地址解析失败、分区重名、超过 100 条等）。

输出示例：

```
分区表: flash_map.xlsx -> build\flash_map.bin
表头   : magic=0x88776655  count=6  item_size=32  head=32 字节
        partition_crc32=0x20B78259  head_crc32=0xE9AF8356

#   name             type   sub    address    size       erase  gc     ofs
0   app              0x00   0x02   0x08000000 0x0007E000 0x1000 0x00 0x020
...

地址宏 : build\htd_partition_table.h -> #define HTD_PARTITION_ADDR 0x0807E000
```

---

## 3. 和 `flash` 的配合

`flash` 读地址时直接看 `flash_map.xlsx`，**不依赖 bin**；bin 只是烧到芯片、给固件自己查的那份。
所以改表的流程是：

```bat
partition flash_map.xlsx -o build\flash_map.bin   rem 1. 重新生成表
flash --list                                      rem 2. 看地址和镜像对不对
flash                                             rem 3. 烧（含 partition 那一项）
```

只改 xlsx 不重新生成 bin 时，`flash` 会打 `[WARN] ... 比 ... 旧`，提醒你设备里还是旧表。

---

## 4. 也可以不装直接跑

脚本本身是独立的，没有 env 也能用：

```bat
python D:\github-open\htd_env_windows\scripts\cmds\cmd_partition.py flash_map.xlsx -o flash_map.bin
```

依赖只有 `openpyxl`。