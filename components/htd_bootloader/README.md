# htd_bootloader

面向 MCU 的 A/B 双区 Bootloader。只做三件事：**验固件、决定跳哪块、必要时搬数据**。

- 固件头 84 字节：magic + ECDSA(secp256r1) 签名 + crc32 + 长度 + 升级类型 + 版本号，签名/crc32 覆盖同一段 `[72, fw_size)`
- 两种形态：**完整模式**（签名校验、串口 YModem 下载、压缩升级、copy/swap 覆盖、失败回滚）和**极简模式**（`HTD_BOOTLOADER_MINI`：只 crc32 + copy）
- 两种覆盖策略：`copy`（B 区整块拷到 A 区）、`swap`（A/B 分块对调，保留旧镜像可回滚）
- 掉电可恢复：下载擦除进度、解压读写偏移、搬运进度都记在配置区（flashvar），复位后接着干
- 地址可来自分区表或编译宏；flash 访问收敛成 3 个接口，失败一律 ASSERT，模块里不散落"擦除失败/写入失败"分支

---

## 1. 目录结构

```
components/htd_bootloader/
├── Kconfig                      menuconfig 选项
├── SConscript                   RT-Thread/scons 构建入口
├── port/
│   ├── htd_bootloader_port.h    ★ 所有配置宏 + 对外接口声明
│   └── htd_bootloader_port.c    平台对接实现（flash/串口/sha256/ecc/时间）
├── src/
│   ├── htd_bootloader_process.*     固件头、A/B 校验、boot 主流程、状态机、crc32（MINI）
│   ├── htd_bootloader_config.*      配置区（flashvar）+ 状态/进度读写；MINI 下退化为纯 RAM
│   ├── htd_bootloader_overwrite_copy.c   copy 覆盖
│   ├── htd_bootloader_overwrite_swap.c   swap 覆盖 + 回滚
│   ├── htd_bootloader_decompress.*       压缩包解压（quicklz / fastlz）
│   ├── htd_bootloader_download.*         YModem 下载落盘（按擦除单位擦写、越界保护）
│   └── htd_bootloader_ymodem.*           YModem 协议层（可独立使用）
└── tools/
    ├── bootloader_key_make.py            生成 secp256r1 密钥对 → htd_bootloader_key.h
    ├── htd_bootloader_head_make.py/.exe  打固件头（改头 / 加头 + 签名 + crc32）
    ├── fastlz_compress.exe / _decompress.exe
    └── quicklz_compress.exe / _decompress.exe
```

---

## 2. 两种工作形态

| | 完整模式 | 极简模式 `HTD_BOOTLOADER_MINI` |
|---|---|---|
| 固件校验 | magic + 长度 + SHA256 + ECDSA 签名 | magic + 长度 + crc32 |
| 下载 | 串口 YModem（`.ota` / `.flz` / `.qlz` / `.bin`） | 无（串口和 YModem 强制裁掉） |
| 覆盖 | copy 或 swap | 只能 copy |
| 压缩 / 差分 | 可开 | 无 |
| 回滚 | swap 模式可用 | 无（A 坏了从 B 重拷） |
| 状态机 / 配置区 | 有，掉电续传 | 无，纯 RAM，不占配置分区 |
| 典型体积（PY32F403 + 串口） | 约 38 KB | 约 22 KB（模块自身约 3 KB） |

极简模式的判定只有一句：**B 区版本比 A 区新（或 A 区已损坏）就把 B 整块拷到 A，然后校验 A 的 crc32，过了就跳转**。没有状态机、没有进度、没有签名，掉电重来。

---

## 3. 快速上手

### 3.1 分区规划

固件共需要 4 块区域（极简模式 3 块，不需要配置区）：

| 区域 | 用途 | 约束 |
|---|---|---|
| bootloader | boot 自身 | 起始地址由链接脚本决定 |
| config | 状态/进度（flashvar） | ≥ 2 个擦除单位；**MINI 不需要** |
| bankA | 运行区 | 起始地址必须在擦除边界上 |
| bankB | 备份/下载区 | 同上；swap 模式还有额外约束（见 §5） |

地址来源二选一，由 `HTD_BOOTLOADER_USE_PARTITION` 决定：

- `=1`（默认）：从分区表读，按这三项查：

  | 用途 | 分区名 | 类型 |
  |---|---|---|
  | 运行区 bankA | `app` | `CODE / APP` |
  | 备份区 bankB | `app_ota` | `CODE / APP_OTA` |
  | 配置区 | `bootloader_data` | `DATA / FLASH_VAR` |

  本仓库例程用 `htd_partition` 组件 + `flash_map.xlsx` 生成 `partition.bin`，表里名字必须一致，查不到直接 ASSERT。

- `=0`：用 `HTD_BOOTLOADER_*_ADDR/SIZE` 宏，直接写在配置里。

### 3.2 bootloader 工程

```c
// 1) 配置（htd_config.h 由 menuconfig 生成，或在工程里自己定义）
#define HTD_BOOTLOADER_ENABLE 1
#define HTD_BOOTLOADER_IN_BOOTLOADER 1
#define HTD_BOOTLOADER_OVERWRITE_COPY 1      // 或 ..._SWAP
// #define HTD_BOOTLOADER_MINI 1             // 极简模式（必须配合 COPY）

// 2) 开跑：返回 true 表示 A 区有可用固件，program_addr 是跳转地址
uint32_t program_addr = 0;
if (htd_bootloader_process(&program_addr)) {
    jump_to_app(program_addr);               // program_addr = bankA + fw_hdr_size
}

// 3) 没有可跳转的固件时进入下载等待（仅完整模式且开了串口）
#if defined(HTD_BOOTLOADER_SUPPORT_SERIAL) && defined(HTD_BOOTLOADER_SUPPORT_SERIAL_YMODEM)
while (1) {
    uint32_t ret = htd_bootloader_download_process();
    if (ret == BOOTLOADER_DOWNLOAD_BUSY)    continue;   // 继续轮询
    if (ret == BOOTLOADER_DOWNLOAD_FINISH)  reboot();   // 传完了，复位走 boot 流程
    break;                                              // 超时：没人来升级，走别的逻辑
}
#endif
```

跳转前该做的事（关中断、关 SysTick、复位时钟、设 MSP）由调用者负责，模块只给地址。例程见 `example/py32xxx/py32F403xx-bootloader/applications/app_main.c`。

### 3.3 应用（app）工程

1. **关闭** `HTD_BOOTLOADER_IN_BOOTLOADER`，其它开关按需；
2. 镜像基址 = bankA，头部占最前面 `fw_hdr_size` 字节，**向量表必须落在 `bankA + fw_hdr_size`**（例程 scatter：`ER_FW_HEADER` 0x08010000 大小 0x200，代码紧跟其后从 0x08010200 开始）；
3. 在 flash 最前面放一个固件头段（`app_board.c` 里的 `m_header`，放进 `.firmware_header` 段），`fw_size` / crc32 / 签名由打包脚本回填；
4. **启动成功后尽早回报**：

```c
bootloader_state_update_in_application(BOOTLOADER_UPDATE_TYPE_NONE, BOOTLOADER_STATE_IMAGE_OK);
```

swap 模式下 boot 会把它记成 `IMAGE_OK`；如果连续几次启动都没写（`offset > 5`），boot 认为新固件有问题，自动回滚到旧镜像。**例程里这行默认是注释掉的**，实际项目必须按自己的"启动成功"判据打开。

### 3.4 打包

```bash
# ① 生成密钥（只需一次；默认写 ./htd_bootloader_key.h，-o 可指定路径）
#    生成的 .h 要带进 bootloader 工程（公钥编进 boot），私钥留在 PC 侧给打包脚本
python bootloader_key_make.py -o htd_bootloader_key.h

# ② app 已自带 512 字节头（.firmware_header 段）：就地改头
htd_bootloader_head_make.exe -i app.bin -o app.ota -k htd_bootloader_key.h -m 1

# ③ app 没带头：在前面插 84 字节头（`-t` 必填，脚本只认 3/4，所以纯全量包请用 ② 的形态）
htd_bootloader_head_make.exe -i app.bin -o app.ota -k htd_bootloader_key.h -m 2 -v version.h -t 4

# ④ 压缩升级：先压缩（位置参数：输入 输出），再插头并标类型（3 quicklz / 4 fastlz）
fastlz_compress.exe app.bin app.bin.flz
htd_bootloader_head_make.exe -i app.bin.flz -o app.flz -k htd_bootloader_key.h -m 2 -v version.h -t 4

# ⑤ 验证/自检（Python 版需要 PYTHONPATH 指向仓库 tools）
PYTHONPATH=D:\github-open\htd_task\tools python htd_bootloader_head_make.py -i ... -o ... -k ... -m 1
```

`.exe` 已经把 `cryptography` 和 `read_macro` 打进去了，换机器能直接跑；用 `.py` 则两个依赖必须装好，缺了直接报错退出（没有降级路径）。

### 3.5 升级（串口 YModem）

上位机用任意支持 YModem 的工具（SecureCRT、Xshell、`sb`/`lrzsz`、自家 dfu 工具）按文件名后缀决定落点：

| 文件名 | 落点 | update_type | 说明 |
|---|---|---|---|
| `xxx.bin` | bankA 起点 | NONE | 工厂首刷/救砖：直接把整包写到运行区（仅 bootloader 内） |
| `xxx.ota` | bankB + `fwB_offset` | FULL | 全量升级包（带头） |
| `xxx.flz` | bankB 尾部（按擦除单位对齐） | COMPRESS_FASTLZ | 压缩包放尾部，解压时从头部覆盖 |
| `xxx.qlz` | 同上 | COMPRESS_QUICKLZ | 同上 |

`fwB_offset` 在 swap 模式等于一个"交换单位"（= bankA 的最大擦除单位），copy 模式为 0。

---

## 4. 配置选项

全部宏都在 `port/htd_bootloader_port.h`，默认值在注释里；menuconfig 对应 `Kconfig`。

### 4.1 开关

| 宏 | 默认 | 说明 |
|---|---|---|
| `HTD_BOOTLOADER_ENABLE` | n | 总开关，自动 `select HTD_LIB_USE_MICRO_ECC` |
| `HTD_BOOTLOADER_IN_BOOTLOADER` | y | 当前工程是 boot；app 工程必须关掉 |
| `HTD_BOOTLOADER_USE_PARTITION` | y | 地址从分区表取；关掉后用下面的地址宏 |
| `HTD_BOOTLOADER_OVERWRITE_COPY` | y | copy 覆盖 |
| `HTD_BOOTLOADER_OVERWRITE_SWAP` | n | swap 覆盖 + 回滚（与 COPY 二选一） |
| `HTD_BOOTLOADER_MINI` | n | 极简模式，**必须**配 COPY，不能配 SWAP |
| `HTD_BOOTLOADER_SUPPORT_COMPRESS_QUICKLZ` | n | quicklz 压缩升级 |
| `HTD_BOOTLOADER_SUPPORT_COMPRESS_FASTLZ` | n | fastlz 压缩升级 |
| `HTD_BOOTLOADER_SUPPORT_SERIAL` | n | 串口（MINI 下强制关闭） |
| `HTD_BOOTLOADER_SUPPORT_SERIAL_YMODEM` | y | YModem 协议，依赖 `SUPPORT_SERIAL` |

### 4.2 地址（`USE_PARTITION=0` 时生效）

| 宏 | 默认 | 说明 |
|---|---|---|
| `HTD_BOOTLOADER_ADDR` / `_SIZE` | 0x8000000 / 0x8000 | boot 自身（主要给链接脚本参考） |
| `HTD_BOOTLOADER_CONFIG_ADDR` / `_SIZE` | 0x8008000 / 0x8000 | 配置区，≥ 2 个擦除单位；MINI 可整块省掉 |
| `HTD_BOOTLOADER_BANKA_ADDR` / `_SIZE` | 0x8010000 / 0x20000 | 运行区 |
| `HTD_BOOTLOADER_BANKB_ADDR` / `_SIZE` | 0x8030000 / 0x20000 | 备份区 |

### 4.3 细调

| 宏 | 默认 | 说明 |
|---|---|---|
| `HTD_BOOTLOADER_OVERWRITE_UNIT` | 256 | 搬运缓冲大小，必须是 A/B 擦除单位的公约数 |
| `HTD_BOOTLOADER_CONFIG_UNIT` | 2 | 配置区最少几个擦除单位 |
| `HTD_BOOTLOADER_SERIAL_NAME` | `"uart1"` | 串口设备名 |
| `HTD_BOOTLOADER_SERIAL_TX_PINNUM` / `_RX_PINNUM` | 0x09 / 0x0A | 引脚号（htd 的 PIN_NUM 编码） |
| `HTD_BOOTLOADER_SERIAL_BAUDRATE` | 115200 | 波特率 |
| `HTD_BOOTLOADER_SECP256R1_PUBLIC_KEY` | 内置示例值 | 换密钥时用 `htd_bootloader_key.h` 覆盖 |

**Kconfig 联动**：`MINI` 只在 `IN_BOOTLOADER + COPY` 下可见；开了 MINI 后，`DIFF` / `QUICKLZ` / `FASTLZ` / `SERIAL` 全部 `depends on !MINI` 直接隐藏，避免配出"开了但不生效"的组合。

---

## 5. 配置注意事项（违反就是启动即崩或永远不升级）

1. **bankA / bankB 起始地址必须落在擦除单位边界上**。初始化时 `bootloader_bank_addr_check()` 会 ASSERT，失败直接停住。
2. **swap 模式的额外约束**（初始化 ASSERT）：
   - bankB 区内各擦除单位必须一样大；
   - bankA 的每个擦除单位都必须是 bankB 擦除单位的整数倍。
   这是"用 bankA 的页去覆盖 bankB"的前提，不满足就没法保证一次擦除正好覆盖目标区间。
3. `HTD_BOOTLOADER_OVERWRITE_UNIT` 必须是 A/B 擦除单位的公约数。它同时是搬运缓冲，改大改小都要满足这条。
4. 配置区 ≥ 2 个擦除单位（`CONFIG_UNIT`）。flashvar 是"追加写 + 写满回绕重擦"，只有一个页会在回绕时把唯一有效记录擦掉。
5. **版本号必须单调递增**。比较规则是 `ver = major<<24 | minor<<16 | revision<<8 | buildnum`，只有 `verB > verA` 才升级，等于不升级（防止重复刷同一版本）。
6. 压缩块 4096 字节写死在 `htd_bootloader_decompress.c`（`BOOT_DECOMPRESS_BUFFER_SIZE`，**不要改**）。压缩工具按 4096 分块，因此"压缩单位是擦除单位的约数或倍数"这条要由工具保证；常见 1K/2K/4K 擦除的 NOR 都满足。
7. 极简模式：串口和 YModem 会被 `#undef` 掉，`htd_bootloader_download_process()` 连声明都没有（误调用是编译错，不是静默失败）；配置只在 RAM，**不需要配置分区**；升级只能靠外部把整包写进 bankB。
8. `SUPPORT_SERIAL_YMODEM` 必须同时开 `SUPPORT_SERIAL`，单开 YMODEM 不生效。
9. 换密钥 = 重刷 boot。boot 里编的是公钥，打包用的是私钥，两者必须成对。
10. app 工程镜像基址 = bankA、向量表在 `bankA + fw_hdr_size`，且启动后要尽早写 `IMAGE_OK`；否则 swap 模式连续 6 次启动（`offset > 5`）会判定新固件有问题并回滚。
11. `USE_PARTITION=1` 时上面那组地址宏全部失效，分区表里名字对不上就是启动即 ASSERT。

---

## 6. 结构与流程

### 6.1 完整模式：启动 + 状态机

```
上电
 │  htd_bootloader_process()
 ├─ 读配置区，取出 state / offset
 │
 ├─ DOWNLOAD_FINISH ─→ 找 B 区固件（.ota 在 bankB+offset，压缩包在 B 尾）
 │                     ├─ 校验 magic/长度/签名，版本必须 > A
 │                     ├─ FULL  ──→ 覆盖（copy / swap）
 │                     └─ 压缩  ──→ 先解压（state=DECOMPRESS），再按 FULL 覆盖
 │
 ├─ DECOMPRESS ──────→ 从记录的读写偏移续解压，完了转 FULL 覆盖
 ├─ SWAP / SWAP_A2B ─→ 从记录的偏移继续换页
 ├─ ROLLBACK ────────→ 继续把 B 区旧镜像搬回 A
 ├─ IMAGE_ERROR ─────→ offset > 5 ? 回滚 : 继续
 └─ 其它 ────────────→ 什么都不做
 │
 └─ 统一收尾：校验 A 区
      ├─ 通过 → *program_addr = bankA + fw_hdr_size，写入 IMAGE_ERROR/OK 标记，返回 true
      └─ 失败 → 返回 false（调用者可选择停在下载等待）
```

状态值（`bootloader_state_t`）：

| 值 | 名称 | 含义 |
|---|---|---|
| 0 | `NONE` | 空闲 |
| 1 | `DOWNLOAD_ING` | 正在下载 |
| 2 | `DOWNLOAD_FINISH` | 下载完成，待覆盖 |
| 3 | `SWAP_A2B` | 交换第一阶段（A→B） |
| 4 | `SWAP` | 交换中 |
| 5 | `SWAP_FINISH` | 交换完成 |
| 6 | `IMAGE_OK` | 新固件已被应用确认 |
| 7 | `IMAGE_ERROR` | 新固件未确认 |
| 8 | `ROLLBACK` | 回滚中 |
| 9 | `ROLLBACK_FINISH` | 回滚完成 |
| 10 | `DECOMPRESS` | 解压中 |

升级类型（`bootloader_update_type_t`）：`NONE`(0)、`FULL`(1)、`DIFF`(2)、`COMPRESS_QUICKLZ`(3)、`COMPRESS_FASTLZ`(4)。其中 `DIFF` 只保留枚举值（头部布局兼容），**当前没有实现**，下载端不认 `.diff`、boot 端也没有差分分支，配置项已从 Kconfig 移除。

### 6.2 极简模式：启动

```
校验 A 区（magic + fw_size + crc32）        → a_ok、verA
只读 B 区 84 字节头                          → verB
if (B 有效 && (!a_ok || verB > verA)):
    校验 B 的 crc32 → 通过则整块 B→A 拷（进度不要，掉电重来）
    拷完重新校验 A
a_ok ? (*program_addr = bankA + fw_hdr_size, 返回 true) : 返回 false
```

"`!a_ok` 也触发拷贝"是刻意的：拷一半掉电时 A 的 crc32 必然不过，下次启动会整段重拷一遍。

### 6.3 下载流程（完整模式）

```
YModem 第 0 包（文件名+大小）
  ├─ .bin  → bankA 起点，update_type=NONE（工厂首刷）
  ├─ .ota  → bankB + fwB_offset，update_type=FULL
  ├─ .flz  → bankB 尾部对齐擦除单位，update_type=COMPRESS_FASTLZ
  └─ .qlz  → 同上，update_type=COMPRESS_QUICKLZ
每包数据：
  ① 越界检查（写满整包会超出区域 → 整轮判失败，不记 DOWNLOAD_FINISH）
  ② 按擦除单位推进擦除：只补擦还没擦过的单位，不按包长擦
  ③ 写入 → 地址前进
传输结束：
  update_type != NONE → state = DOWNLOAD_FINISH；NONE（.bin 直写 A）则不记状态
握手超时 60 秒 → 返回 TIMEOUT，可以重新等待
```

### 6.4 解压（压缩升级）

压缩包放在 bankB 尾部，解压后从 bankB 头部开始写，所以不会覆盖还没读的压缩数据。

- 块大小 4096（压缩/解压缓冲都在 `.c` 里写死）；
- 每个块压缩数据前面带 4 字节长度；
- 每解完一块，把"读偏移 / 写偏移 / 起始地址 / 总大小"写进配置区（state=`DECOMPRESS`），掉电后从块边界续；
- 解压完成后把类型改成 `FULL`、状态回到 `DOWNLOAD_FINISH`，走正常覆盖。

### 6.5 copy 与 swap

| | copy | swap |
|---|---|---|
| 做法 | 逐页 B→A（擦一页、写满一页） | 分块 A/B 对调（swap-offset 算法） |
| B 区结果 | 保留新固件 | 变成旧固件的副本 |
| 回滚 | 不支持（旧 A 已被覆盖） | 支持（旧镜像在 B 里） |
| 额外约束 | 无 | 擦除单位一致性（§5.2） |
| 适用 | 空间紧、只要"能升级" | 需要"升级失败能退回" |

两种策略都按进度写配置区（`offset`），掉电后从上次的页边界继续，不会重头搬。

### 6.6 回滚

仅 swap 模式。新固件跳起来后，app 若一直不写 `IMAGE_OK`，每次启动 `offset` 加一；超过 5 次就进入 `IMAGE_ERROR → ROLLBACK`，把 B 区里那份旧镜像搬回 A，搬完置 `ROLLBACK_FINISH`，再启动时直接以 `IMAGE_OK` 放行。

---

## 7. 固件头与打包

### 7.1 `bootloader_header_t`（84 字节，所有模式统一）

| 偏移 | 字段 | 说明 |
|---|---|---|
| 0..3 | `magic` | `HTD_BOOTLOADER_MAGIC` = 0xae667182 |
| 4..67 | `verify_code[64]` | 私钥对 SHA256 的签名（r‖s 各 32 字节）；MINI 忽略 |
| 68..71 | `crc32` | 标准 crc32（poly 0xEDB88320，初值 0xFFFFFFFF，末尾取反） |
| 72..75 | `fw_size` | 固件总长（**含头部**） |
| 76..77 | `fw_hdr_size` | 头部长度：`-m 2` 打出来是 84，app 自带 512 字节头时是 512 |
| 78 | `update_type` | 升级类型 |
| 79 | `reserve0` | 保留 |
| 80..83 | `ver_major/minor/revision/reserve` | 版本号，`reserve` 打包时取 `VERSION_BUILDNUM` |

### 7.2 校验范围

签名和 crc32 都覆盖 `[HTD_BOOTLOADER_VERIFY_SKIP, fw_size)`，`VERIFY_SKIP = offsetof(fw_size) = 72`。

也就是说：**头部自己（含 `verify_code` 与 `crc32` 字段）不参与计算**，所以可以"先算校验值、再回填头部"，不会自相矛盾。设备端验签只做一次 SHA256 + ECDSA verify。

### 7.3 两种头部形态

| | app 自带头（推荐给完整模式全量包） | 打包时插头（`-m 2`） |
|---|---|---|
| 头部大小 | 512（`bootloader_firmware_header_t`，`fw_run_addr` + reserve 补齐） | 84 |
| 来源 | 工程里 `HTD_SECTION(".firmware_header")` 的常量结构体 | `htd_bootloader_head_make.py -m 2` |
| 打包 | `-m 1`（就地改头，输入必须已有 magic 且 > 512 字节） | `-m 2 -v version.h -t 3\|4`（`-t` 必填） |
| 跳转地址 | `bankA + 512` | `bankA + 84` |

因为 `-m 2` 只接受 `-t 3/4`（即只用来打压缩包），**纯全量包（`update_type=1`）请走左边那条**：app 里放 512 字节头，打包时 `-m 1`。

跳转地址一律取头里的 `fw_hdr_size`，所以两种都能用；`fw_run_addr` 只给"在 RAM 里跑"的场景用。

---

## 8. 对接方式（移植到新平台）

### 8.1 必须实现（`port/htd_bootloader_port.c`）

| 接口 | 说明 |
|---|---|
| `const bootloader_flash_handle_t* bootloader_flash_handle_get(uint32_t addr)` | 按地址返回 flash 句柄（本仓库直接复用 `htd_mtd_handle_t`） |
| `int32_t bootloader_flash_read(p_flash, addr, buf, len)` | 成功返回读到的长度 |
| `int32_t bootloader_flash_write(p_flash, addr, buf, len)` | 成功返回写入的长度 |
| `int32_t bootloader_flash_erase(p_flash, addr, size)` | 成功返回 0 |
| `uint32_t bootloader_flash_erase_unit_get(p_flash, addr)` | 返回该地址所在扇区大小（2 的幂） |
| `bool bootloader_bankA_addr_get / bankB_addr_get / config_addr_info_get` | 分区地址；`USE_PARTITION=0` 时这几个函数返回 false，模块自动回退到地址宏 |
| `bootloader_serial_open/read/write/close` | 仅 `SUPPORT_SERIAL`，MINI 不编 |
| `bootloader_sha256_create/update/final` | 验签用；MINI 不编 |
| `bool bootloader_secp256r1_verify(pub, data, len, sig)` | 验签（micro-ecc） |
| `uint32_t bootloader_start_ms_get(void)` | 毫秒计时，下载握手超时用 |

### 8.2 失败收敛

模块内部**不处理"擦除失败 / 写入失败 / 读取失败"**，三个 flash 函数里自己 ASSERT：

```c
int32_t bootloader_flash_write(const bootloader_flash_handle_t* p_flash, uint32_t addr,
                               const uint8_t* p_data, uint32_t data_len)
{
    int32_t ret = htd_mtd_write(p_flash, addr, p_data, data_len);
    ASSERT(ret == (int32_t)data_len);
    return ret;
}
```

这样上层逻辑只关心"校验过不过、版本新不新"，不用到处写错误分支。

### 8.3 可覆盖的弱依赖

`port.h` 顶部给了一套默认宏，工程里定义了就用工程的：`ASSERT`、`htd_memset/memcpy/memcmp/strlen/strcmp/malloc/free`、`print_debug/print_warning/print_error`、`MIN/MAX/ALIGN_UP/IS_ERASE_ADDR`。

### 8.4 依赖组件

- `htd_task` 的 `device` / `mtd` / `crc` / `partition`（可选）
- `micro-ecc`（`HTD_BOOTLOADER_ENABLE` 会自动 select）
- `quicklz` / `fastlz`（开了对应压缩才需要）
- 串口：`htd_device` 的 `htd_serial_*`

---

## 9. 对外接口速查

```c
// 主流程
bool     htd_bootloader_process(uint32_t* program_addr);   // true = 有可跳转固件
bootloader_env_t* htd_bootloader_env_info_get(void);
uint32_t htd_bootloader_full_download_addr_get(void);      // 全量包落点
uint32_t htd_bootloader_lz_download_addr_get(uint32_t compressed_size); // 压缩包落点
uint32_t htd_bootloader_download_process(void);            // 轮询下载（完整模式）

// 配置 / 状态（app 侧只用到最后一个）
bool     bootloader_config_init(void);
void     bootloader_config_deinit(void);
bootloader_state_t      bootloader_config_state_get(void);
bootloader_update_type_t bootloader_config_update_type_get(void);
uint32_t bootloader_config_offset_get(void);
int32_t  bootloader_config_offset_state_set(uint32_t offset, bootloader_state_t state);
void     bootloader_config_get(bootloader_info_t* p_config);
int32_t  bootloader_config_set(bootloader_info_t* p_config);
void     bootloader_state_update_in_application(bootloader_update_type_t type, bootloader_state_t state);

// YModem（可单独拿去用）
ymodem_ctx_t* htd_ymodem_create(notify, read, write);
bool          htd_ymodem_process(ymodem_ctx_t* p_ctx, uint32_t timeout_ms);
bool          htd_ymodem_is_linked(ymodem_ctx_t* p_ctx);
const char*   htd_ymodem_fileinfo_get(const uint8_t* param, uint32_t len, uint32_t* filesize);
int32_t       htd_ymodem_destroy(ymodem_ctx_t* p_ctx);
```

错误码（`htd_bootloader_config.h`，全部为负值，模块自包含、不依赖 `htd_task` 的 `ERROR_CODE_*`）：`ERR_BOOTLOADER_SUCCESS`(0)、`FAILED`(-0x20)、`INVALID_PARAM`(-0x21)、`INVALID_STATE`(-0x22)、`TIMEOUT`(-0x23)、`BUSY`(-0x24)、`NOT_FOUND`(-0x25)、`INVALID_DATA`(-0x26)、`INVALID_ADDR`(-0x27)。

YModem 事件：`YMODEM_EVT_START`（含文件名）、`YMODEM_EVT_RECV_DATA`（一包数据）、`YMODEM_EVT_FINISH`；回调返回非 0 会中止传输。

---

## 10. 测试

主机回归（Windows，MSVC + armclang 双路）：

```powershell
cd tests\htd_bootloader_host
.\run.ps1
```

- 5 个变体：`bl_copy` 111 条、`bl_swap` 122 条、`bl_lz` 173 条、`bl_ymodem` 197 条、`bl_mini` 25 条断言，覆盖 A/B 校验、版本比较、copy/swap、掉电续传、解压续传、YModem 序列号/CRC/越界、MINI 的 crc32 与"拷一半掉电重拷"；
- 同一批源码再用 armclang（Cortex-M4）逐文件编译，检查 0 error 0 warning；
- 例程：`example/py32xxx/py32F403xx-bootloader`（调试用，ASSERT 全开）、`example/stm32xxx/stm32f411xx-bootloader`（发布冒烟）。

---

## 11. 常见问题

**升级完还是跑旧程序**：版本号没加（`verB` 必须严格大于 `verA`）、签名不匹配、`fw_size` 没被脚本回填。

**串口一直在等，收不到 'C'**：`SUPPORT_SERIAL` 没开、或引脚/设备名不对；MINI 下没有串口，这是设计如此。

**拷贝后 A 区校验不过**：`OVERWRITE_UNIT` 不是擦除单位的公约数，或 bankA/bankB 起始地址不在擦除边界上（初始化 ASSERT 会先报）。

**swap 一升级就回滚**：app 没写 `IMAGE_OK`。检查 `bootloader_state_update_in_application()` 是否在启动成功路径上。

**MINI 下链接报 `htd_bootloader_download_process` 未定义**：正常，MINI 就是要没有下载链路；升级请外部写 bankB。

**MINI 还要不要配置分区**：不要。配置全在 RAM，掉电后靠"B 版本 > A 版本 + crc32"重新判定。
