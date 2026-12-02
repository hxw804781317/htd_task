# SPI NAND Flash 驱动

本目录是重新设计的 SPI NAND 驱动，按四层拆分：

| 层 | 文件 | 职责 |
| --- | --- | --- |
| 芯片抽象 | `htd_dev_nand_spi.c/.h` | 注册、几何校验、页读写/拷贝、块擦、坏块与空页判断、锁 |
| 应用接口 | `htd_dev_nand_spi_dhara.c/.h` | 面向业务提供连续逻辑页读写、sync、trim、GC、整片擦除和容量查询 |
| Dhara 对接 | `nand_spi_dhara_port.c`、`dhara/dhara_port.h` | 把 Dhara 的块/页操作接到 `nandspi_dev_*`，支持 `start_block_id` 分区 |
| PC 模拟后端 | `dev/drv_nandflash_simulator.c` | 用 69 MB 文件模拟 512 块 × 64 页 × (2 KB + 64 B OOB)；文件读写走 `htd_vfs_posix`，ECC 走 `dhara/ecc/bch.c` |

## 物理布局

- 主区：`2048 B / 页`
- OOB：`64 B / 页`，坏块标记在块首页 OOB 前 4 B
- 页：`2112 B`
- 块：`64 页`，主区 `131072 B`，物理 `135168 B`
- 片：`512 块`，模拟文件 `69208064 B`

## 关键约定

- `nandspi_dev_page_read()` 成功返回 `0`，不是读取长度。
- `nandspi_dev_page_write()` 只接收 `page_size` 字节主区数据，OOB 由底层维护。
- `ctrl(PAGE_IS_FREE/BLOCK_IS_BAD)` 返回 `>0` 表示 true，负值表示错误。
- Dhara 对接层失败统一返回 `-1`，并通过 `dhara_error_t` 区分坏块/ECC。
- 模拟器默认使用 `/nandflash.bin`，通过 `htd_vfs_posix` 的 `htd_vfs_posix_open/close/read/write/lseek/unlink` 访问；VFS 根目录映射到当前目录，实际文件为 `nandflash.bin`。
- 每 256 B 主区生成 5 B BCH 校验，2048 B 共 40 B；ECC 实现来自 `dhara/ecc/bch.c` 的 `bch_3bit`。

## 测试

PC 侧测试位于 `D:\豆包项目\htd_task\tests\htd_nand_spi_dhara`：

- `build_test.ps1`：驱动 + Dhara + BCH + 主测试
- `build_vfs_test.ps1`：VFS 适配层分区测试
- 掉电恢复：`nand_driver_test.exe --power-child` 后执行 `--power-check`

当前结果：主测试 4924 项、VFS 分区 1511 项、掉电恢复 203 项，全部 0 失败；VS 仿真工程 `Debug|Win32` 链接通过。

## 未覆盖

- 真实 Winbond/Micron SPI NAND 硬件后端尚未实现，当前只有模拟器。
- 模拟器 ECC 使用 Dhara BCH 模型，不等同于真实片内 ECC 寄存器语义。
- 完整 FatFs `f_mount/f_open/f_write` 压力测试尚未加入，只验证到 VFS 分区 map 层。
