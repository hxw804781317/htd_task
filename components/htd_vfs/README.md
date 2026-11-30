# htd_vfs 虚拟文件系统

在 NOR / NAND / SD 卡之上提供统一挂载点、文件操作与目录遍历，可选 POSIX 风格接口和 shell 命令。核心是一张 `htd_vfs_t` 挂载链表 + 每类文件系统自己的函数表。

## 1. 支持的文件系统

| 类型 | 宏 | 类型值 | 说明 |
| ---- | ---- | ---- | ---- |
| RAMFS | `HTD_VFS_USING_RAMFS` | `HTD_VFS_TYPE_RAMFS`(1) | 内存文件系统，掉电丢失 |
| ROMFS | `HTD_VFS_USING_ROMFS` | `HTD_VFS_TYPE_ROMFS`(2) | 只读，镜像直接映射 |
| elm-fatfs | `HTD_VFS_USING_ELM_FATFS` | `HTD_VFS_TYPE_ELM_FATFS`(3) | FAT12/16/32，适合 SD 卡 |
| littlefs | `HTD_VFS_USING_LITTLE_FS` | `HTD_VFS_TYPE_LITTLE_FS`(5) | littlefs 2.11.1，掉电安全 |
| SPIFFS | `HTD_VFS_USING_SPIFFS` | `HTD_VFS_TYPE_SPIFFS`(4) | spiffs 0.3.7 |
| UFFS | `HTD_VFS_TYPE_UFFS`(6) | — | 仅保留类型号，当前未实现 |
| WIN32 | 仿真工程 | `HTD_VFS_TYPE_WIN32`(7) | PC 目录映射，供 `vs_sdl2_simulate` 使用 |

后端设备开关：`HTD_VFS_USING_NORFLASH_DEV`、`HTD_VFS_USING_NANDFLASH_DEV`、`HTD_VFS_USING_SDCARD_DEV`；NAND/NOR 可叠加 `HTD_VFS_USING_LIB_DHARA`（dhara FTL，做磨损平衡与坏块管理）。

## 2. 挂载与管理

```c
typedef struct htd_vfs_s htd_vfs_t;
typedef struct {
    size_t f_bsize;             // 块大小
    size_t f_blocks;            // 总块数
    size_t f_bfree;             // 空闲块数
} htd_vfs_statfs_t;
```

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `int htd_vfs_init(void)` | `0` 成功 | 初始化挂载链表与工作目录，挂载前必须调用 |
| `int htd_vfs_mount(htd_vfs_type_t fs_type, const char* p_path, const void* fs_dev, bool is_force)` | `0` 成功 / 非 0 失败 | `fs_dev` 由后端解释（Flash 设备句柄 / SD 卡句柄 / PC 路径等）；`is_force=true` 时挂载失败会先格式化再重挂 |
| `int htd_vfs_unmount(const char* p_path)` | `0` / `<0` | 卸载，`p_path` 为挂载点 |
| `int htd_vfs_mkfs(const char* p_fs_name, void* p_param)` | `0` / `<0` | 格式化已挂载的文件系统；`p_param` 由后端使用，可传 `NULL` |
| `htd_vfs_t* htd_vfs_find(const char* p_path)` | 挂载项 / `NULL` | 按路径做最长前缀匹配 |
| `htd_vfs_t* htd_vfs_query(htd_vfs_t* p_vfs)` | 下一项 / `NULL` | 传 `NULL` 取第一项，迭代遍历 |
| `int htd_vfs_statfs(const char* p_path, htd_vfs_statfs_t* p_statfs)` | `0` / `<0` | 空间统计，单位是块 |
| `int htd_vfs_df(const char* path)` | `0` / `<0` | 打印空间信息 |
| `uint32_t htd_vfs_free_space_size_get(const char* p_path)` | 剩余字节数 | 内部用 `f_bfree * f_bsize` |
| `const char* htd_vfs_work_dir_get(void)` | 当前工作目录 | 不以 `/` 结尾 |
| `void htd_vfs_work_dir_set(const char* p_path)` | — | 只改内存中的工作路径，不校验是否存在 |
| `void htd_vfs_lock(void)` / `htd_vfs_unlock(void)` | — | 全局递归锁，多任务访问时用 |

> `VFS_FILESYSTEMS_MAX` 默认 8，`VFS_PATH_MAX` 默认 256 字节；拼接后的路径超过 `VFS_PATH_MAX` 会返回 `NULL`，挂载点数达到上限后 `htd_vfs_mount` 返回 `-ERROR_CODE_NO_SPACE`。

```c
htd_vfs_init();
htd_vfs_mount(HTD_VFS_TYPE_LITTLE_FS, "/", p_nor_dev, true);
```

## 3. 文件接口（不依赖 POSIX 宏）

`htd_vfs_file.h` 提供两套：`FILE*` 风格和 `fd` 风格，二者都默认可用。

### 3.1 FILE 风格

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `htd_vfs_fd_t* htd_vfs_fopen(const char* p_path, const char* mode)` | 句柄 / `NULL` | `mode` 支持 `r/w/a/+` 组合，语义同 C 标准 |
| `int htd_vfs_fclose(htd_vfs_fd_t* p_fd)` | `0` / `<0` | 关闭并释放 fd |
| `ssize_t htd_vfs_fread(htd_vfs_fd_t* p_fd, void* p_buff, size_t buff_size)` | 实读长度 / `<0` | — |
| `ssize_t htd_vfs_fwrite(htd_vfs_fd_t* p_fd, const void* p_buff, size_t buff_len)` | 实写长度 / `<0` | — |
| `int htd_vfs_fflush(htd_vfs_fd_t* p_fd)` | `0` / `<0` | 刷缓冲到底层 |
| `htd_vfs_off_t htd_vfs_fseek(htd_vfs_fd_t* p_fd, htd_vfs_off_t offset, int whence)` | 新位置 | `whence`：`SEEK_SET/CUR/END` |
| `htd_vfs_off_t htd_vfs_ftell(htd_vfs_fd_t* p_fd)` | 当前位置 | — |
| `bool htd_vfs_feof(htd_vfs_fd_t* p_fd)` | `true` 到末尾 | — |
| `htd_vfs_off_t htd_vfs_fsize(htd_vfs_fd_t* p_fd)` | 文件大小 | — |
| `void htd_vfs_rewind(htd_vfs_fd_t* p_fd)` | — | 位置归零 |
| `int htd_vfs_remove(const char* path)` | `0` / `<0` | 删除文件 |
| `int htd_vfs_rename(const char* p_oldpath, const char* p_newpath)` | `0` / `<0` | 重命名 |
| `int htd_vfs_file_is_open(const char* p_pathname)` | `0` 已打开 / `-1` 未打开 | 调试用 |

### 3.2 fd 风格

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `int htd_vfs_file_open(const char* p_path, int flags)` | `fd` / `-1` | `flags` 为 `O_RDONLY/O_WRONLY/O_RDWR` 加 `O_CREAT/O_TRUNC/O_APPEND/O_EXCL/O_DIRECTORY/O_BINARY` |
| `int htd_vfs_file_close(int file_id)` | `0` / `<0` | — |
| `ssize_t htd_vfs_file_read(int file_id, void* p_buff, size_t buff_size)` | 实读长度 / `<0` | 返回 0 表示无数据 |
| `ssize_t htd_vfs_file_write(int file_id, const void* p_buff, size_t buff_len)` | 实写长度 / `<0` | — |
| `htd_vfs_off_t htd_vfs_file_lseek(int file_id, htd_vfs_off_t offset, int whence)` | 新位置 / `<0` | — |
| `int htd_vfs_file_ioctl(int file_id, int cmd, void* args)` | `0` / `<0` | 后端私有命令 |
| `int htd_vfs_file_fcntl(int file_id, int cmd, ...)` | 依 cmd | — |
| `int htd_vfs_file_fsync(int file_id)` | `0` / `<0` | — |
| `int htd_vfs_file_fstat(int file_id, htd_vfs_stat_t* p_info)` | `0` / `<0` | — |
| `int htd_vfs_file_stat(const char* path, htd_vfs_stat_t* p_info)` | `0` / `<0` | — |
| `int htd_vfs_file_ftruncate(int file_id, htd_vfs_off_t length)` | `0` / `<0` | — |
| `int htd_vfs_file_unlink(const char* path)` | `0` / `<0` | — |
| `int htd_vfs_file_getdents(int file_id, htd_vfs_dirent_t* p_dir)` | `0` 成功 / `<0` 结束 | 目录流读取 |

### 3.3 目录与工具

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `int htd_vfs_mkdir(const char* p_path)` | `0` / `<0` | 单级目录 |
| `bool htd_vfs_mkdir_pp(const char* p_path)` | `true` 成功 | 递归创建，类似 `mkdir -p` |
| `void htd_vfs_rmdir_rf(const char* p_path)` | — | 递归删除目录及内容 |
| `DIR* htd_vfs_dir_open(const char* p_namepath)` | 目录流 / `NULL` | — |
| `int htd_vfs_dir_close(DIR* p_dir)` | `0` / `<0` | — |
| `htd_vfs_dirent_t* htd_vfs_dir_read(DIR* p_dir)` | 条目 / `NULL` | 条目含 `d_type`（`DT_DIR/DT_REG`）、`d_namlen`、`d_name[256]` |
| `int htd_vfs_dir_change(const char* path)` | `0` / `<0` | 切换工作目录 |
| `long htd_vfs_dir_tell(DIR* p_dir)` | 当前流位置 | — |
| `uint32_t htd_vfs_dir_size_get(const char* p_path)` | 目录总字节数 | 递归统计，大目录慎用 |
| `void htd_vfs_ls(const char* p_pathname)` | — | 打印目录 |
| `void htd_vfs_file_cat(const char* p_filename)` | — | 打印文件内容 |
| `uint32_t htd_vfs_file_size_get(const char* filepath)` | 文件大小 / 0 | 文件不存在返回 0 |
| `void htd_vfs_copy(const char* src, const char* dst)` | — | 拷贝文件 |

## 4. POSIX 接口

`HTD_VFS_USING_POSIX`（默认 y）打开后，`htd_vfs_posix.h` 把标准名映射到 VFS：

`open` / `creat` / `close` / `read` / `write` / `lseek` / `rename` / `unlink` / `stat` / `fstat` / `fsync` / `fcntl` / `ioctl` / `ftruncate` / `statfs` / `mkdir` / `mkdir_pp` / `rmdir` / `rmdir_rf` / `opendir` / `readdir` / `telldir` / `seekdir` / `rewinddir` / `closedir` / `chdir` / `getcwd` / `access`。

返回约定与标准 POSIX 一致：成功 0 或非负长度，失败 `-1` 或负错误码。注意 `rename` 在 `_WIN32` 下不提供（避免与系统头冲突）。

同时打开文件数上限 `HTD_VFS_FD_MAX`，默认 16；fd 结构 `htd_vfs_fd_t` 含 `magic`（`VFS_FD_MAGIC=0xfdfd`）、`type`、`fd`、`ref_count`、`flags`、`size`、`pos`、`p_vfs`、`path`、`data`。

`htd_vfs_stat_t` 字段：`st_ino`、`st_mode`、`st_nlink`、`st_uid`、`st_gid`（各 `uint16_t`），`st_size`、`st_atime`、`st_mtime`（`uint32_t`）。

## 5. shell 命令

`ls`、`cd`、`pwd`、`cat`、`touch`、`cp`、`mv`、`rm`、`mkdir`、`mkfs`、`mount`、`umount`、`df`、`echo`、`tail`。

命令源码在 `htd_vfs_cmd.c`，注册方式与控制台一致（`CONSOLE_CMD_EXPORT`），因此依赖 `HTD_CONSOLE_SUPPORT_CMD`。

## 6. 配置项

| 宏 | 默认 | 说明 |
| ---- | ---- | ---- |
| `HTD_VFS_ENABLE` | y | 总开关 |
| `HTD_VFS_USING_POSIX` | y | POSIX 风格接口 |
| `HTD_VFS_FD_MAX` | 16 | 最大打开文件数 |
| `HTD_VFS_USING_NORFLASH_DEV` | n | NOR 后端 |
| `HTD_VFS_USING_NANDFLASH_DEV` | n | NAND 后端 |
| `HTD_VFS_USING_SDCARD_DEV` | n | SD 卡后端 |
| `HTD_VFS_USING_LIB_DHARA` | n | dhara FTL |
| `HTD_VFS_USING_ROMFS/RAMFS/SPIFFS/ELM_FATFS/LITTLE_FS` | n | 各文件系统 |

## 7. 注意

- 挂载点、设备句柄的生命周期由调用方保证，`htd_vfs_unmount` 后再释放设备；
- littlefs / spiffs 的块大小、页大小必须与 `flash_handle_t` 的 `erase_unit / page_size` 一致，否则格式化后读写异常；
- WIN32 后端把 PC 目录映射成挂载点，仅用于仿真，不要在产品固件中打开；
- `statfs` 的 `f_bsize` 可能为 0（后端未填），做除法前先判 0；
- 本模块未做 PC 侧白盒全量回归，稳定性依赖各后端自身测试。
