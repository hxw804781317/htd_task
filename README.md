# htd_task

htd_task 是一款面向 MCU 的开源嵌入式任务管理与通用组件框架。同一套上层代码可以在**裸机**、**FreeRTOS** 或“调度器独立线程”三种模式下运行；换 MCU 时只替换 `device/drv_xxx` 驱动层。

两条设计主线：

- **section 自动注册**：设备、控制台命令、Flash 句柄、文件系统、ELF 模块都通过链接段自动收集，无需中心注册表，裁剪靠编译开关。
- **统一设备接口**：外设统一为 `htd_dev_*` / `htd_pin_*`，应用代码不直接依赖某家 HAL/SDK。

## 运行模式

| 模式       | 开关                    | 适用场景                                 |
| ---------- | ----------------------- | ---------------------------------------- |
| 裸机       | `HTD_TASK_NONOS`        | 无 RTOS，单主循环 + 软件定时器           |
| FreeRTOS   | `HTD_TASK_FREERTOS`     | 已有 FreeRTOS 工程，复用其任务/队列      |
| 调度器线程 | `htd_task_thread_sch.c` | 需要多个独立调度上下文，每个模块一个线程 |

三种模式对上层暴露同一套 `htd_task_load_*` / `htd_sem_*` / `htd_mq_*` / `htd_timer_*` 接口；其中 `htd_mq_*` 与 `htd_thread_*` 在裸机模式下是断言占位，需要线程能力时请用 FreeRTOS 或线程化调度器。

## 最小接入

1. 从 `example/` 复制一个最接近的工程，改 `config.py` 的芯片、工具链和 `EXEC_PATH`；
2. 修改分区配置文件 flash_map.xlsx 和烧录配置文件 flash.json
3. 在 `htd_config.h` 打开需要的组件（console / vfs / flash / boot / elfdl / button / led）；
4. 在 `app_board_init()` 里按“时钟 → 堆 → 控制台 → RTC/PM → 调度器 → 设备”的顺序初始化；
5. 用 `HTD_DEV_REGISTER` 注册板级设备、`CONSOLE_CMD_EXPORT` 注册调试命令；
6. 业务任务用 `htd_task_load_timer_function()` / `htd_task_load_function()` 挂到调度器，主循环交给 `htd_task_sch_loop()`。

## 主要特性

- 裸机调度器：软件定时器、紧急/空闲任务、中断回调、数据投递
- 线程化调度器：调度器跑在独立线程中，可多实例（`htd_os_*`）
- FreeRTOS 适配：信号量、互斥锁、消息队列、定时器、线程统一接口
- PC 仿真：Windows + SDL2，业务代码先仿真后上板
- 控制台：命令自动注册、行编辑、历史记录、`help` / `clear`
- Flash 存储：kv / var / log / box，掉电保护 + 磨损平衡
- 虚拟文件系统：ramfs / romfs / elm-fatfs / littlefs / spiffs，可选 dhara FTL
- Bootloader：A/B 双区、签名固件头、copy/swap、YModem、quicklz/fastlz
- ELF 动态模块：`.mo` / `.so` 安装、符号解析、重定位、运行
- 按键 / LED：GPIO、查理复用、矩阵
- 多池内存堆、fifo/list/bitmap/base16·32·64/tlv 等通用工具

## 快速开始

环境要求：Python 3.8+、SCons 4.x、Keil MDK5 / IAR / arm-none-eabi-gcc 任一；PC 仿真需 VS2022 + SDL2。

```bash
git clone https://github.com/hxw804781317/htd_task.git
cd htd_task/example/stm32xxx/stm32f411xx
```

修改 `config.py`：

```python
CROSS_TOOL = 'keil'      # 'keil' / 'iar' / 'gcc'
BUILD      = 'debug'     # 'debug' / 'release'
```

`EXEC_PATH` 在对应工具链分支里设置（Keil 默认 `C:/Keil_v5`，IAR 默认 `C:/Program Files (x86)/IAR Systems/Embedded Workbench 8.3`）。

编译 / 清理 / 生成 IDE 工程：

```bash
scons                    # 编译，中间产物在 build/
scons -c                 # 清理
scons --target=mdk5      # 生成 Keil 工程 project.uvprojx
scons --target=cmake     # 生成 CMakeLists.txt
```

`--target` 还支持 `mdk4` / `iar` / `vs` / `vs2012` / `vsc` / `cb` / `cdk` / `ses` / `makefile` / `eclipse` / `si` / `codelite` / `cmake-armclang` / `xmake`；另有 `--dist`（打包）、`--buildlib=<group>`（单独编组件库）、`--stackanalysis`（线程栈分析）、`--genconfig`（由 `htd_config.h` 生成 `.config`）。

配置入口是工程目录下的 `htd_config.h`（组件开关、RTOS 模式、堆参数），板级参数在 `htd_config_project.h`；`Kconfig` 描述全部选项。

PC 仿真：用 VS2022 打开 `example/simulate/vs_sdl2_simulate/project.sln`，SDL2 在 `external/SDL2-2.0.7`。

## 烧录

地址只在 `flash_map.xlsx` 里定义。`flash` 直接读这张表取地址，`flash_map.bin` 只是烧到芯片、给固件自己查的那份：

```
flash_map.xlsx ──┬─▶ flash 按分区名取地址 ──▶ openocd / J-Link program
                 └─partition 命令──────────────▶ partition.bin ──▶ 烧到 0x08048000 ──▶ 芯片分区表
```

`flash.json` 里只写"哪个文件进哪个分区"（`"partition": "app"`），地址不用手填。

| 命令                          | 说明                           |
| ----------------------------- | ------------------------------ |
| `flash --list`                | 校验配置，列出镜像和用到的分区 |
| `flash --dry-run`             | 只打印 OpenOCD 命令，不连板    |
| `flash`                       | 按 `flash.json` 烧录           |
| `flash --only bootloader,app` | 只烧指定项                     |
| `flash other.json`            | 指定配置文件                   |

命令行来自 `htd_env_windows` 的 env 环境，命令名 `flash`。改了 xlsx 要重新生成 bin 并**重烧 `partition` 这一项**，否则芯片跑的还是旧表（`flash` 发现 bin 比 xlsx 旧会打 `[WARN]`）；详细流程见 [`example/stm32xxx/stm32f411xx-bootapp/README_flash_auto.md`](example/stm32xxx/stm32f411xx-bootapp/README_flash_auto.md)。

## 目录结构

| 目录           | 内容                                                            |
| -------------- | --------------------------------------------------------------- |
| `task/`        | 调度器、同步原语、RTOS/线程/仿真端口、通用工具、内存堆          |
| `components/`  | console、flash、vfs、boot、elfdl、button、led                   |
| `device/`      | 统一设备接口、软件实现、各 MCU 驱动、UF2 boot                   |
| `peripherals/` | nor/nand flash、eeprom、sd 卡、网络、气压计、IMU、像素灯        |
| `mcu_sdk/`     | STM32 / GD32 / PY32 官方 SDK                                    |
| `external/`    | FreeRTOS、SDL2、SEGGER RTT、micro-ecc、quicklz、FastLZ、easytlv |
| `example/`     | 各芯片样例、PC 仿真、ELF 模块样例                               |
| `tools/`       | SCons 构建、Kconfig/版本/打包/哈希/UF2/栈分析、IDE 工程生成     |

## 模块文档

接口表、使用示例和平台限制都放在各目录的 `README.md`：

| 模块         | 文档                                                                   | 主要内容                                              |
| ------------ | ---------------------------------------------------------------------- | ----------------------------------------------------- |
| 任务调度     | [`task/README.md`](task/README.md)                                     | 调度接口、三种运行模式、同步原语、接口契约、port 限制 |
| 通用工具     | [`task/common/README.md`](task/common/README.md)                       | fifo、list/slist、bitmap、编码、tlv、时间、日志       |
| 内存堆       | [`task/memheap/README.md`](task/memheap/README.md)                     | ff 算法、多池路由、接口、掉电无关的堆使用限制         |
| 控制台       | [`components/htd_console/README.md`](components/htd_console/README.md) | 命令注册、行编辑、历史、配置项                        |
| Flash 存储   | [`components/htd_flash/README.md`](components/htd_flash/README.md)     | 句柄注册、kv / var / log / box 接口与掉电语义         |
| 虚拟文件系统 | [`components/htd_vfs/README.md`](components/htd_vfs/README.md)         | 文件系统、挂载、POSIX 接口、shell 命令                |
| Bootloader   | [`components/htd_bootloader/README.md`](components/htd_bootloader/README.md)       | 固件头、A/B 分区、升级方式、工具链                    |
| ELF 动态模块 | [`components/htd_elfdl/README.md`](components/htd_elfdl/README.md)     | 模块安装/运行、三种加载模式                           |
| 按键         | [`components/htd_button/README.md`](components/htd_button/README.md)   | GPIO / 查理复用 / 矩阵按键                            |
| LED          | [`components/htd_led/README.md`](components/htd_led/README.md)         | 开关、延时、周期闪、自定义序列（呼吸未实现）          |
| 设备框架     | [`device/README.md`](device/README.md)                                 | 设备模型、`htd_dev_*` 接口、MCU 支持表                |
| 外设驱动     | [`peripherals/README.md`](peripherals/README.md)                       | nor/nand、sd、网络、传感器等                          |

## 支持的芯片与样例

| 系列                   | 驱动目录               | 样例工程                                                                                                                         |
| ---------------------- | ---------------------- | -------------------------------------------------------------------------------------------------------------------------------- |
| STM32F0/F1/F2/F3/F4/F7 | `device/drv_stm32fxxx` | `stm32f072xx`、`stm32f103xx`、`stm32f207xx`、`stm32f303xx`、`stm32f401xx`、`stm32f411xx`（含 bootapp/bootloader）、`stm32f730xx` |
| GD32F1/F2/F3/F4        | `device/drv_gd32fxxx`  | `gd32f107xx`、`gd32f205xx`、`gd32f307xx`、`gd32f407xx`                                                                           |
| PY32F4（PY32F403）     | `device/drv_py32fxxx`  | `py32F403xx`（含 bootapp/bootloader）                                                                                            |
| Windows 仿真           | `device/drv_win32`     | `simulate/vs_sdl2_simulate`                                                                                                      |

ELF 模块样例在 `example/elfdl_module/`（`helloworld`、`lib`、`tools`）。每个工程均含 `SConstruct`、`config.py`、`SConscript`、`Kconfig`、`htd_config.h`、`htd_config_project.h` 和 Keil 工程 `project.uvprojx`。

## 配置速查

| 宏                                                                          | 默认       | 说明                                    |
| --------------------------------------------------------------------------- | ---------- | --------------------------------------- |
| `HTD_TASK_ENABLE`                                                           | y          | 任务框架总开关                          |
| `HTD_TASK_NONOS` / `HTD_TASK_FREERTOS`                                      | y / n      | 裸机或 FreeRTOS，二选一                 |
| `HTD_TASK_THREAD_PRIORITY` / `HTD_TASK_THREAD_STACK_SIZE`                   | 28 / 4096  | 线程化调度器参数                        |
| `HTD_MEMHEAP_FF_ENABLE` / `HTD_MEMHEAP_SRAM_DEV_COUNT`                      | y / 2      | 内存堆与堆设备数量                      |
| `HTD_CONSOLE_ENABLE` / `HTD_CONSOLE_CMD_SIZE` / `HTD_CONSOLE_HISTORY_LINES` | y / 48 / 5 | 控制台                                  |
| `HTD_VFS_ENABLE` / `HTD_VFS_USING_POSIX` / `HTD_VFS_FD_MAX`                 | y / y / 16 | 文件系统                                |
| `HTD_FLASH_UTILITY_BOX_ENABLE`                                              | n          | Flash 存储总开关，kv/box/log/var 默认 n |
| `HTD_ELFDL_ENABLE`                                                          | n          | ELF 动态模块（自动开 VFS）              |
| `HTD_BOOT_ENABLE`                                                           | n          | Bootloader（自动开 micro-ecc）          |
| `HTD_BUTTON_ENABLE` / `HTD_LED_ENABLE`                                      | n / n      | 按键 / LED                              |

## 外部依赖

`external/` 内置 FreeRTOS-Kernel-10.5.1、SDL2-2.0.7、segger_rtt、micro-ecc、quicklz、FastLZ、easytlv，开关在 `external/Kconfig`（`HTD_LIB_USE_*`，默认全关），各库遵循原始许可证。

## 工具脚本

`tools/building.py` 是 SCons 主流程；`options.py` 提供全部命令行选项；`genconfig.py` 生成 `.config`；`generate_version.py` 生成 `version.h`；`mkdist.py` 打包；`sha256.py` / `md5.py` 做哈希；`uf2conv.py` / `dfu/` 转换 UF2/DFU；`WorstCaseStack.py` 做栈分析；`ide/` 生成 Keil、IAR、VS、Eclipse、CMake、VSCode 等工程；`keil_scripts/` 是 Keil 编译前后钩子。

## 编码规范与许可

- 源文件统一两行头：`// Copyright (c) 2026 Daven <804781317@qq.com>` + `// SPDX-License-Identifier: MIT`
- 编码 UTF-8 无 BOM、LF 换行
- 模块前缀 `htd_`，静态变量 `m_`，宏全大写；内部函数 `static`
- 自动注册统一走 `HTD_SECTION_ITEM_REGISTER`，遍历按**字节步长**前进（32/64 位通用）
- 项目整体 MIT，见根目录 `LICENSE`

## 测试结论

主要组件在 PC 侧做过 MSVC x64/x86 双架构白盒回归：

- `task`：330+ 项断言 0 失败（调度、NONOS、线程、FreeRTOS 适配、port）
- `task/common`：fifo、list/slist、bitmap、base16/32/64、tlv、时间、printf 全量用例 0 失败
- `memheap`：32 位 139383 项、64 位 136619 项 0 失败（含 20 万次随机压力）
- `htd_flash`：kv 掉电注入 39466 项、var 掉电注入 4338 项 0 失败
- `htd_console`：141 + 44 + 963 项 0 失败
- section 步长：x64/x86 遍历无越界、无中间字段误判

新增模块建议覆盖：正常路径、边界长度、掉电/复位、并发与中断上下文。
