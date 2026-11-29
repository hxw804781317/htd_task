# htd_elfdl ELF 动态模块

在目标板上加载并运行 ELF 模块（`.mo`）和动态库（`.so`）：解析 ELF、重定位符号、申请程序空间、跳转执行。模块文件放在 VFS 里，所以本组件自动 `select HTD_VFS_ENABLE`。

## 1. 加载模式

| 模式 | 开关 | 说明 |
| ---- | ---- | ---- |
| 模拟加载 | `ELFDL_LOAD_IN_SIMULATE`（默认） | 逐段解析、按段申请内存并拷贝，适合 RAM 充足的 MCU |
| RAM 加载 | `ELFDL_LOAD_IN_RAM` | 整体拷贝到连续 RAM 后执行 |
| XIP 加载 | `ELFDL_LOAD_IN_XIP` | 模块直接在原地址执行（NOR/PSRAM 映射） |

程序空间由 `elfdl_dev_t` 描述，**必须支持内存映射（XIP）或可执行 RAM**；普通文件系统（littlefs/fatfs）只能做“存放”，不能直接执行。

## 2. 数据结构

```c
typedef struct {
    uint8_t is_relative;            // 该符号是否需要重定位
    elf_relocate_t rel;
    elf_addr_t symbol;
    elf_addr_t where;
    elf_addr_t where_val;
} symlink_info_t;

typedef struct {
    uint32_t checkval;
    char program_path[ELFDL_PATH_MAX_LEN];      // 64
    char install_path[ELFDL_PATH_MAX_LEN];      // 64
    void* init_fun;                             // 模块导出 init
    void* deinit_fun;                           // 模块导出 deinit
    uint8_t* p_entry_addr;                      // 程序入口
    elf_symtab_t* p_symtab;                     // 链接表
    uint32_t symtab_cnt;
    uint32_t magic;                             // ELFDL_INSTALL_MAGIC_VAL=0x8765abcd
} elfdl_module_t;

typedef struct {
    void* addr;
    const char* name;
} elf_symtab_t;
```

符号导出：固件侧用 `ELFDL_EXPORT(fun)` 把函数注册到 `htd_elfdl` 段，模块链接时通过这些符号解析外部依赖。

## 3. 符号与安装接口

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `int32_t htd_elfdl_symbol_find_handle_register(elfdl_fun_find_t handle)` | `0` | 注册兜底查找回调 `uint32_t (*)(const char*)`；只在静态表找不到时调用 |
| `elf_addr_t htd_elfdl_symboll_find(const char* sym_str)` | 地址 / `0` | 先查 `ELFDL_EXPORT` 静态表，再查注册回调 |
| `uint32_t htd_elfdl_section_identify_get(void)` | 段识别值 | 用于校验模块与固件是否匹配 |
| `void htd_elfdl_symbol_print(void)` | — | 打印所有已导出符号 |
| `int32_t htd_elfdl_module_install(elfdl_module_t* p_module, const char* p_infilepath, const char* p_program_path, const char* p_install_path)` | `0` / 负错误码 | 从 `p_infilepath` 读 ELF，写到 `p_program_path` 对应的程序空间，并在 `p_install_path` 生成安装信息 |
| `int32_t htd_elfdl_module_reinstall(elfdl_module_t* p_module, const char* p_install_path)` | `0` / 负错误码 | 用已有安装文件重建符号表/入口 |
| `void htd_elfdl_module_symtab_free(elfdl_module_t* p_module)` | — | 释放 `p_symtab` |
| `void htd_elfdl_module_uninstall(elfdl_module_t* p_module)` | — | 删除程序空间与安装信息 |
| `int32_t htd_elfdl_module_check(const char* p_install_path, elfdl_module_t* p_install_info)` | `>0` 正常 / `0` 需重装 / `<0` 错误 | 校验安装信息；`0` 表示文件存在但需要重新安装 |
| `void htd_elfdl_module_info_show(elfdl_module_t* p_module)` | — | 打印模块信息 |
| `void htd_elfdl_module_run(elfdl_module_t* p_module, int argc, char** argv)` | — | 调模块入口 `int main(int argc, char** argv)`，不返回结果 |
| `elf_addr_t htd_elfdl_addr_relocate(symlink_info_t* p_relink)` | 重定位后的地址 | 内部使用，一般不直接调 |

错误码（`htd_elfdl_port.h`）：`ERR_ELFDL_SUCCESS`(0)、`FAILED`(-0x3201)、`INVALID_FILE`(-0x3202)、`INVALID_FORMAT`(-0x3203)、`NOT_FOUND`(-0x3204)。

## 4. 程序空间设备接口

```c
typedef struct {
    uint16_t malloc_max_size_kb;        // 单次申请上限，KB
    uint8_t  is_ram;                    // 1=RAM 空间，0=映射 Flash
    elfdl_fd_t (*create_func)(const char* p_filepath, uint32_t filesize);
    elfdl_fd_t (*open_func)(const char* p_filepath);
    int32_t (*close_func)(elfdl_fd_t p_fd);
    uint32_t (*space_size_get_func)(elfdl_fd_t p_fd);
    elf_addr_t (*phy_addr_get_func)(elfdl_fd_t p_fd);
    int32_t (*write_func)(elfdl_fd_t p_fd, const void* p_data, uint32_t data_len);
    int32_t (*delete_func)(const char* p_filepath);
    int32_t (*delete_dir_func)(const char* p_dir_path);
    int32_t (*stat_func)(const char* p_filepath);
} elfdl_dev_t;
```

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `int32_t elfdl_dev_register(const elfdl_dev_t* p_dev)` | `0` / 负错误码 | 注册程序空间，只能注册一个 |
| `bool elfdl_space_is_ram(void)` | `true` 为 RAM | — |
| `elfdl_fd_t elfdl_space_create(const char* p_filepath, uint32_t filesize)` | 句柄 / `NULL` | 创建一块程序空间 |
| `int32_t elfdl_space_destroy(const char* p_filepath)` | `0` / 负错误码 | 删除空间 |
| `elfdl_fd_t elfdl_space_open(const char* p_filepath)` | 句柄 / `NULL` | 打开已有空间 |
| `int32_t elfdl_space_close(elfdl_fd_t p_fd)` | `0` / 负错误码 | 关闭，空间保留 |
| `uint32_t elfdl_space_size_get(elfdl_fd_t p_fd)` | 空间大小 | — |
| `elf_addr_t elfdl_space_addr_get(elfdl_fd_t p_fd)` | 物理/映射地址 | 重定位基准 |
| `int32_t elfdl_space_write(elfdl_fd_t p_fd, const void* p_data, uint32_t data_len)` | `0` / 负错误码 | 写入程序镜像 |
| `int32_t elfdl_space_dir_delete(const char* p_path)` | `0` / 负错误码 | 删除目录下全部模块 |
| `int32_t elfdl_space_stat(const char* p_filepath)` | 存在返回非 0 | — |

## 5. shell 命令

| 命令 | 说明 |
| ---- | ---- |
| `elf` | 查看/校验模块信息（`htd_elfdl_parse.c`） |
| `program` | 运行模块（`htd_elfdl_dev_simulator.c`） |

## 6. 样例与工具

`example/elfdl_module/`：

| 目录 | 内容 |
| ---- | ---- |
| `helloworld/` | 最简模块：`hello_module.c` + 链接脚本 `mod.lds` + `SConstruct`/`SConscript`，产物 `helloworld.mo` |
| `lib/` | 动态库示例：`lib.c` → `lib.so` |
| `tools/` | `edl_check.py`（模块校验）、`gen_bsp_inc.py`（导出 BSP 头文件）、`building.py`、`ua.py` |

模块的符号解析依赖固件侧注册的查找回调，`gen_bsp_inc.py` 会把可被模块调用的 BSP 接口导出成头文件，编译模块时引用。

## 7. 注意

- 模块必须针对目标 ABI 编译（ARM Thumb / 对应浮点 ABI），PC 仿真模块不能拿到板上跑；
- 安装/运行需要可写文件系统或 RAM 盘；XIP 模式要求模块链接地址与 Flash 映射地址一致；
- `HTD_ELFDL_ENABLE` 默认 n，打开后自动开 VFS，注意同时配好文件系统和 `HTD_VFS_FD_MAX`；
- 安装信息里保存的是绝对路径，换挂载点后 `module_check()` 会返回 0，需要重装；
- 模块入口固定为 `int main(int argc, char** argv)`，返回值被忽略。
