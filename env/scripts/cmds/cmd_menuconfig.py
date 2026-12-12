# -*- coding:utf-8 -*-
import os
import platform
import re
import sys
from vars import Import

# 获取生成的目标文件名字
def get_target_file(filename):
    try:
        config = open(filename, "r")
    except:
        print('open config:%s failed' % filename)
        return None
    for line in config:
        line = line.lstrip(' ').replace('\n', '').replace('\r', '')
        if len(line) == 0:
            continue

        if line[0] == '#':
            continue
        else:
            setting = line.split('=')
            if len(setting) >= 2:
                if setting[0].startswith('CONFIG_TARGET_FILE'):
                    target_fn = re.findall(r"^.*?=(.*)$", line)[0]
                    if target_fn.startswith('"'):
                        target_fn = target_fn.replace('"', '')
                    if target_fn == '':
                        return None
                    else:
                        return target_fn
    return 'htd_config.h'

# 判断是否需要包含 htd_partition_table.h 头文件
# partition 命令会把 flash_map.xlsx 转成 bin，同时生成 htd_partition_table.h（地址宏）
FLASH_MAP_NAME = 'flash_map.xlsx';
PARTITION_ROW_NAMES = ('partition',);                    # 分区表自身那一行：名字 partition
PARTITION_ROW_TYPES = ('partition_table', 'ptable');     # 或者类型为 partition_table

# 没有 openpyxl 时退化为扫描 xlsx 的共享字符串（xlsx 本质是 zip）
def xlsx_has_partition_row_by_strings(xlsx_path):
    import zipfile
    try:
        with zipfile.ZipFile(xlsx_path) as zf:
            try:
                raw = zf.read('xl/sharedStrings.xml')
            except KeyError:
                return False
    except Exception:
        return False
    text = raw.decode('utf-8', 'ignore').lower()
    return re.search(r'>\s*(partition|partition_table|ptable)\s*<', text) is not None

# flash_map.xlsx 里是否存在 partition 分区行（名字 partition 或 类型 partition_table）
def xlsx_has_partition_row(xlsx_path):
    try:
        import openpyxl
    except ImportError:
        return xlsx_has_partition_row_by_strings(xlsx_path)

    try:
        wb = openpyxl.load_workbook(xlsx_path, data_only=True, read_only=True)
    except Exception:
        return False

    try:
        for ws in wb.worksheets:
            for row in ws.iter_rows(values_only=True):
                for value in row:
                    text = str(value).strip().lower() if value is not None else '';
                    if text in PARTITION_ROW_NAMES or text in PARTITION_ROW_TYPES:
                        return True
        return False
    finally:
        wb.close()

# 是否需要包含 htd_partition_table.h：
#   1) 头文件已经存在（partition 命令生成过） -> 需要
#   2) 头文件不存在，但 flash_map.xlsx 存在且表里有 partition 分区 -> 需要（构建时会生成）
def need_partition_table_include():
    if os.path.isfile('htd_partition_table.h'):
        return True
    if os.path.isfile(FLASH_MAP_NAME) and xlsx_has_partition_row(FLASH_MAP_NAME):
        return True
    return False

# 生成配置文件
def mk_config(filename):
    try:
        config = open(filename, 'r');
    except Exception as e:
        print('Error message:%s' % e);
        print('open config:%s failed' % filename);
        return

    target_fn = get_target_file(filename);
    if target_fn == None:
        return

    config_fd = open(target_fn, 'w');
    config_fd.write('#ifndef _HTD_CONFIG_H_\n');
    config_fd.write('#define _HTD_CONFIG_H_\n\n');
    for line in config:
        line = line.lstrip(' ').replace('\n', '').replace('\r', '');
        if len(line) == 0:
            config_fd.write('\n');
            continue
        if line[0] == '#':
            if len(line) == 1:
                continue
            if line.startswith('# CONFIG_'):
                line = ' ' + line[9:];
            else:
                line = line[1:]
            config_fd.write('/*%s */\n' % line);
        else:
            setting = line.split('=');
            if len(setting) >= 2:
                if setting[0].startswith('CONFIG_'):
                    setting[0] = setting[0][7:];
                if setting[1] == 'y':
                    config_fd.write('#define %s 1\n' % setting[0]);
                else:
                    config_fd.write('#define %s %s\n' % (setting[0], re.findall(r"^.*?=(.*)$", line)[0]));
    
    if need_partition_table_include():
        config_fd.write('\n#include "htd_partition_table.h"\n');
        
    if os.path.isfile('version.h'):
        config_fd.write('\n#include "version.h"\n');
    if os.path.isfile('htd_config_project.h'):
        config_fd.write('\n#include "htd_config_project.h"\n');
    
    config_fd.write('\n');
    config_fd.write('#endif /*_HTD_CONFIG_H_*/\n');
    config_fd.close();

# 执行命令
def cmd(args):
    import menuconfig
    import defconfig
    
    # 不存在 Kconfig 时，报错提示
    if not os.path.exists('Kconfig'):
        if platform.system() == "Windows":  # 切UTF‑8打印红色中文报错
            os.system('chcp 65001  > nul')
        print("\n\033[1;31;40mYou should check if there is a Kconfig file in your bsp root first.\033[0m")
        return False
        
    # 切回437，准备启动menuconfig绘制边框UI
    if platform.system() == "Windows":
        os.system('chcp 437  > nul')

    # 直接生成 htd_config.h 
    if args.menuconfig_g:
        print('generate htd_config.h from .config')
        mk_config(".config")
        return
    
    # 记录当前 .config 的时间属性
    if os.path.isfile(".config"):
        mtime = os.path.getmtime(".config")
    else:
        mtime = -1

    # 使用指定的配置文件作为 .config 
    if args.menuconfig_fn:
        print('use', args.menuconfig_fn)
        import shutil
        shutil.copy(args.menuconfig_fn, ".config")

    # 绘制配置页面
    sys.argv = ['menuconfig', 'Kconfig']
    menuconfig._main()
    
    # .config 有更新的话，生成 htd_config.h
    if os.path.isfile(".config"):
        mtime2 = os.path.getmtime(".config")
    else:
        mtime2 = -1
    if mtime != mtime2:
        mk_config(".config");

# 命令解析
def add_parser(sub):
    parser = sub.add_parser(
        'menuconfig',
        help=__doc__,
        description=__doc__,
    )
    parser.add_argument(
        '--config',
        help='Using the user specified configuration file.',
        dest='menuconfig_fn',
    )
    parser.add_argument(
        '--generate',
        help='generate htd_config.h by .config.',
        action='store_true',
        default=False,
        dest='menuconfig_g',
    )
    parser.set_defaults(func=cmd)
