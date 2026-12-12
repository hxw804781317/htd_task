# -*- coding:utf-8 -*-
"""按 JSON 配置调用 OpenOCD 批量烧录。

一份 JSON 描述所有镜像（bootloader / app / app_b / 配置区 / 任意数据区），
一次 OpenOCD 会话内连续 program，J-Link 只连一次。

地址优先来自分区表: 配置里写 "partition_table": "flash_map.xlsx"，
images[].partition 填分区名，地址/大小由分区表提供，不再手填；
要烧不在分区表里的裸数据时，仍可直接写 images[].addr。

用法:
  flash                      # 使用当前目录 flash.json
  flash my_board.json        # 指定配置
  flash --init               # 生成一份 flash.json 模板
  flash --list               # 只校验配置并列出镜像
  flash --dry-run            # 只打印 OpenOCD 命令
  flash --only bootloader,app
  flash --no-verify

OpenOCD 打不开探针（J-Link 装的是 SEGGER 驱动，libusb 看不到）时改用 J-Link：
  flash --jlink                 （需要 flash.json 里写 jlink.device）
  flash --jlink --jlink-exe D:\path\JLink.exe
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
import zlib
from datetime import datetime
from pathlib import Path

EXIT_OK = 0
EXIT_RUN_FAIL = 1
EXIT_CFG_FAIL = 2
EXIT_NO_TOOL = 3

NO_ADDR_SUFFIX = ('.elf', '.hex')

# htd_partition 的表结构（与 htd_partition.h / partion_flash_map_to_bin.py 一致）
PART_MAGIC = 0x88776655
PART_HEAD_SIZE = 32
PART_ITEM_SIZE = 32
PART_COUNT_OFFSET = 20
PART_BODY_CRC_OFFSET = 24
PART_HEAD_CRC_OFFSET = 28
PART_ITEM_ADDR_OFFSET = 4
PART_ITEM_SIZE_OFFSET = 8
PART_ITEM_ERASE_OFFSET = 12
PART_ITEM_NAME_OFFSET = 16
PART_NAME_LEN = 16

TEMPLATE = """{
  "partition_table": "flash_map.xlsx",

  "openocd": {
    "interface": "interface/jlink.cfg",
    "transport": "swd",
    "target": "target/stm32f4x.cfg",
    "adapter_speed_khz": 2000,
    "pre_init": [],
    "post_program": []
  },

  "jlink": {
    "device": "",
    "interface": "SWD",
    "speed_khz": 2000
  },

  "options": {
    "base_dir": ".",
    "verify": true,
    "halt_before": true,
    "reset_after": "run",
    "mass_erase": false,
    "strict_overlap": true
  },

  "images": [
    {
      "name": "bootloader",
      "partition": "bootloader",
      "file": "build/htd_boot.bin",
      "enabled": true,
      "optional": false,
      "note": "bootloader 区，地址取自分区表"
    },
    {
      "name": "app",
      "partition": "app",
      "file": "build/htd_app.bin",
      "enabled": true,
      "optional": false,
      "note": "A 区应用，地址取自分区表"
    }
  ]
}
"""


# --------------------------------------------------------------------------
# 基础工具
# --------------------------------------------------------------------------
def _prepare_console():
    """cp437 / ascii 终端下切到 UTF-8，避免中文乱码；cp936 保持不动。"""
    if os.name != 'nt':
        return
    enc = (getattr(sys.stdout, 'encoding', '') or '').lower().replace('_', '-')
    if enc in ('utf-8', 'utf8', 'cp936', 'gbk', 'gb2312', 'cp950', 'big5'):
        return
    try:
        os.system('chcp 65001 > nul')
    except Exception:
        pass
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.reconfigure(encoding='utf-8', errors='replace')
        except Exception:
            pass


def _strip_comments(text):
    """去掉 // 、/* */ 和 # 注释，字符串内部不处理。"""
    out = []
    i, n = 0, len(text)
    in_str = False
    escaped = False
    while i < n:
        ch = text[i]
        if in_str:
            out.append(ch)
            if escaped:
                escaped = False
            elif ch == '\\':
                escaped = True
            elif ch == '"':
                in_str = False
            i += 1
            continue

        if ch == '"':
            in_str = True
            out.append(ch)
            i += 1
        elif ch == '/' and i + 1 < n and text[i + 1] == '/':
            while i < n and text[i] != '\n':
                i += 1
        elif ch == '/' and i + 1 < n and text[i + 1] == '*':
            i += 2
            while i + 1 < n and not (text[i] == '*' and text[i + 1] == '/'):
                i += 1
            i = min(i + 2, n)
        elif ch == '#':
            while i < n and text[i] != '\n':
                i += 1
        else:
            out.append(ch)
            i += 1
    return ''.join(out)


def _parse_int(value, field):
    if isinstance(value, bool):
        raise ValueError('%s: 不能是布尔值' % field)
    if isinstance(value, int):
        return value
    if isinstance(value, str):
        s = value.strip().replace('_', '')
        try:
            return int(s, 0)
        except ValueError:
            raise ValueError('%s: 无法解析为整数 -> %r' % (field, value))
    raise ValueError('%s: 类型不支持 -> %s' % (field, type(value).__name__))


def _fmt_size(n):
    if n < 1024:
        return '%d B' % n
    if n < 1024 * 1024:
        return '%.1f KB' % (n / 1024.0)
    return '%.2f MB' % (n / 1024.0 / 1024.0)


def _resolve(value, base):
    p = Path(value)
    return p if p.is_absolute() else (base / p)


def _tcl_path(path):
    return Path(path).resolve().as_posix()


# --------------------------------------------------------------------------
# 分区表：flash_map.xlsx 是地址的唯一来源
# --------------------------------------------------------------------------
TABLE_HEADERS = {
    'name': ('名字', '名称', 'name'),
    'address': ('地址', 'address', 'offset'),
    'size': ('大小', '长度', 'size'),
    'erase': ('擦除大小', '擦除', 'erase', 'erase_size'),
}

XL_SUFFIX = ('.xlsx', '.xlsm')


def _xl_int(value, field, row):
    """Excel 单元格转整数：支持 0x 前缀、十进制、以及 32K / 1M 这种写法。"""
    if isinstance(value, bool):
        raise ValueError('第 %d 行 %s 不能是布尔值' % (row, field))
    if isinstance(value, (int, float)):
        return int(value)

    text = str(value).strip().replace('_', '')
    if not text:
        raise ValueError('第 %d 行 %s 为空' % (row, field))

    scale = 1
    if text[-1] in 'kKmMgG':
        scale = {'k': 1024, 'm': 1024 * 1024, 'g': 1024 * 1024 * 1024}[text[-1].lower()]
        text = text[:-1].strip()

    try:
        return int(text, 0) * scale
    except ValueError:
        raise ValueError('第 %d 行 %s 无法解析为整数 -> %r' % (row, field, value))


def _load_xlsx_table(path):
    """直接从 flash_map.xlsx 读分区地址，不经过中间产物。"""
    try:
        import openpyxl
    except ImportError:
        print('[ERROR] 读 %s 需要 openpyxl' % path.name)
        print('        D:\\github-open\\htd_env_windows\\.venv\\Scripts\\python.exe 里已装，')
        print('        或改回 partition_table 指向 flash_map.bin')
        sys.exit(EXIT_NO_TOOL)

    try:
        book = openpyxl.load_workbook(path, data_only=True, read_only=True)
    except Exception as e:
        print('[ERROR] 打开 %s 失败: %s' % (path, e))
        sys.exit(EXIT_CFG_FAIL)

    sheet = book.active
    rows = list(sheet.iter_rows(values_only=True))
    book.close()

    # 表头行：找到第一行同时含名字列和地址列
    col = {}
    header_index = None
    for index, row in enumerate(rows):
        got = {}
        for key, aliases in TABLE_HEADERS.items():
            for cell_index, cell in enumerate(row):
                text = str(cell).strip() if cell is not None else ''
                if text in aliases:
                    got[key] = cell_index
                    break
        if 'name' in got and 'address' in got:
            col = got
            header_index = index
            break

    if header_index is None:
        print('[ERROR] %s 里找不到表头（需要“名字”“地址”两列）' % path)
        sys.exit(EXIT_CFG_FAIL)

    parts = {}
    for index in range(header_index + 1, len(rows)):
        row = rows[index]
        lineno = index + 1
        name = row[col['name']] if col['name'] < len(row) else None
        name = str(name).strip() if name is not None else ''
        if not name:
            continue
        try:
            address = _xl_int(row[col['address']], '地址', lineno)
            size = _xl_int(row[col['size']], '大小', lineno) if 'size' in col else 0
            erase = _xl_int(row[col['erase']], '擦除大小', lineno) if 'erase' in col else 0
        except (IndexError, ValueError) as e:
            print('[ERROR] %s' % e)
            sys.exit(EXIT_CFG_FAIL)
        parts[name] = {'address': address, 'size': size, 'erase': erase}

    if not parts:
        print('[ERROR] %s 只有表头，没有分区数据' % path)
        sys.exit(EXIT_CFG_FAIL)

    return {
        'path': path,
        'source': 'xlsx',
        'crc': None,
        'count': len(parts),
        'mtime': datetime.fromtimestamp(path.stat().st_mtime).strftime('%Y-%m-%d %H:%M'),
        'parts': parts,
    }


def _load_table(cfg, base, json_dir):
    """读 partition_table 指向的分区表。没有配置就返回 None（老配置照旧用 addr）。

    支持两种来源，按后缀自动分派：
      * flash_map.xlsx —— 人编辑的真源，直接从这里取地址（默认用法）；
      * flash_map.bin  —— 编好的二进制表，兼容老配置，读的时候顺带校验 magic / 两条 CRC。
    """
    rel = cfg.get('partition_table')
    if not rel:
        return None

    path = _resolve(str(rel), json_dir)
    if not path.is_file():
        alt = _resolve(str(rel), base)
        if alt.is_file():
            path = alt
        else:
            print('[ERROR] 分区表不存在: %s' % rel)
            print('        分区表就是工程里的 flash_map.xlsx（人编辑，一行一个分区）')
            sys.exit(EXIT_CFG_FAIL)

    if path.suffix.lower() in XL_SUFFIX:
        return _load_xlsx_table(path)

    try:
        raw = path.read_bytes()
    except OSError as e:
        print('[ERROR] 读取分区表失败: %s' % path)
        print('        %s' % e)
        sys.exit(EXIT_CFG_FAIL)

    if len(raw) < PART_HEAD_SIZE:
        print('[ERROR] 分区表 %s 不足 %d 字节表头' % (path, PART_HEAD_SIZE))
        sys.exit(EXIT_CFG_FAIL)

    magic = int.from_bytes(raw[0:4], 'little')
    if magic != PART_MAGIC:
        print('[ERROR] %s 不是 htd_partition 的表: magic=0x%08X（期望 0x%08X）'
              % (path, magic, PART_MAGIC))
        sys.exit(EXIT_CFG_FAIL)

    count = int.from_bytes(raw[PART_COUNT_OFFSET:PART_COUNT_OFFSET + 4], 'little')
    body = raw[PART_HEAD_SIZE:PART_HEAD_SIZE + count * PART_ITEM_SIZE]
    if len(body) != count * PART_ITEM_SIZE:
        print('[ERROR] 分区表 %s 条目被截断: 需要 %d 字节，实际 %d'
              % (path, count * PART_ITEM_SIZE, len(body)))
        sys.exit(EXIT_CFG_FAIL)

    head_crc = int.from_bytes(raw[PART_HEAD_CRC_OFFSET:PART_HEAD_CRC_OFFSET + 4], 'little')
    if (zlib.crc32(raw[:PART_HEAD_CRC_OFFSET]) & 0xFFFFFFFF) != head_crc:
        print('[ERROR] %s 表头 CRC 不符，文件已损坏' % path)
        sys.exit(EXIT_CFG_FAIL)

    body_crc = int.from_bytes(raw[PART_BODY_CRC_OFFSET:PART_BODY_CRC_OFFSET + 4], 'little')
    if (zlib.crc32(body) & 0xFFFFFFFF) != body_crc:
        print('[ERROR] %s 分区条目 CRC 不符，文件已损坏' % path)
        sys.exit(EXIT_CFG_FAIL)

    parts = {}
    for index in range(count):
        item = PART_HEAD_SIZE + index * PART_ITEM_SIZE
        part_magic = raw[item]
        if part_magic != 0xA5:
            print('[ERROR] %s 第 %d 条 magic=0x%02X（期望 0xA5）' % (path, index, part_magic))
            sys.exit(EXIT_CFG_FAIL)
        name = raw[item + PART_ITEM_NAME_OFFSET:
                   item + PART_ITEM_NAME_OFFSET + PART_NAME_LEN].split(b'\x00')[0]
        name = name.decode('utf-8', 'replace').strip()
        if not name:
            continue
        parts[name] = {
            'address': int.from_bytes(
                raw[item + PART_ITEM_ADDR_OFFSET:item + PART_ITEM_ADDR_OFFSET + 4], 'little'),
            'size': int.from_bytes(
                raw[item + PART_ITEM_SIZE_OFFSET:item + PART_ITEM_SIZE_OFFSET + 4], 'little'),
            'erase': int.from_bytes(
                raw[item + PART_ITEM_ERASE_OFFSET:item + PART_ITEM_ERASE_OFFSET + 4], 'little'),
        }

    return {
        'path': path,
        'source': 'bin',
        'crc': '0x%08X' % body_crc,
        'count': len(parts),
        'mtime': datetime.fromtimestamp(path.stat().st_mtime).strftime('%Y-%m-%d %H:%M'),
        'parts': parts,
    }


def _table_summary(table):
    if table is None:
        return '(未使用，地址取自 images[].addr)'
    if table.get('crc'):
        return '%s  (%d 个分区, bin, crc=%s, 生成于 %s)' % (
            table['path'], table['count'], table['crc'], table.get('mtime', '-'))
    return '%s  (%d 个分区, xlsx, 修改于 %s)' % (
        table['path'], table['count'], table.get('mtime', '-'))


def _warn_stale_table(table, images):
    """地址取自 xlsx 时，提醒设备里那张表（partition 镜像）是否比表旧。"""
    if table is None or table.get('source') != 'xlsx':
        return
    for im in images:
        if im.get('part') != 'partition':
            continue
        try:
            if Path(im['path']).stat().st_mtime < Path(table['path']).stat().st_mtime:
                print('[WARN] %s 比 %s 旧，设备里可能是旧表：'
                      % (Path(im['path']).name, Path(table['path']).name))
                print('       先重新生成再烧: partition flash_map.xlsx '
                      '-o %s' % im['path'].name)
        except OSError:
            pass


# --------------------------------------------------------------------------
# OpenOCD 定位
# --------------------------------------------------------------------------
def _find_openocd(cfg, base, cli_path=None):
    candidates = []

    if cli_path:
        candidates.append(_resolve(cli_path, base))

    exe = (cfg.get('openocd') or {}).get('exe')
    if exe:
        candidates.append(_resolve(exe, base))

    env_exe = os.environ.get('OPENOCD_EXE')
    if env_exe:
        candidates.append(Path(env_exe))

    env_root = os.environ.get('ENV_ROOT')
    if env_root:
        candidates.append(Path(env_root) / 'openocd' / 'bin' / 'openocd.exe')
        candidates.append(Path(env_root) / 'bin' / 'openocd.exe')
        candidates.append(Path(env_root) / 'bin' / 'openocd.bat')

    which = shutil.which('openocd')
    if which:
        candidates.append(Path(which))

    for c in candidates:
        try:
            if c.is_file():
                return c
        except OSError:
            continue
    return None


def _find_scripts(cfg, exe, cli_dir=None):
    candidates = []

    if cli_dir:
        candidates.append(Path(cli_dir))

    scripts = (cfg.get('openocd') or {}).get('scripts')
    if scripts:
        candidates.append(Path(scripts))

    env_scripts = os.environ.get('OPENOCD_SCRIPTS')
    if env_scripts:
        candidates.append(Path(env_scripts))

    # <openocd>/bin/openocd.exe -> <openocd>/share/openocd/scripts
    candidates.append(Path(exe).parent.parent / 'share' / 'openocd' / 'scripts')

    for c in candidates:
        try:
            if (c / 'target').is_dir():
                return c
        except OSError:
            continue
    return None


# --------------------------------------------------------------------------
# 配置读取与校验
# --------------------------------------------------------------------------
def _load(path):
    try:
        raw = path.read_text(encoding='utf-8-sig')
    except OSError as e:
        print('[ERROR] 读取配置失败: %s\n        %s' % (path, e))
        sys.exit(EXIT_CFG_FAIL)

    try:
        cfg = json.loads(_strip_comments(raw))
    except json.JSONDecodeError as e:
        print('[ERROR] JSON 解析失败: %s' % path)
        print('        第 %d 行 第 %d 列: %s' % (e.lineno, e.colno, e.msg))
        sys.exit(EXIT_CFG_FAIL)

    if not isinstance(cfg, dict):
        print('[ERROR] JSON 顶层必须是对象')
        sys.exit(EXIT_CFG_FAIL)
    return cfg


def _collect(cfg, base, only, no_verify, strict_overlap, table=None):
    items = cfg.get('images')
    if not isinstance(items, list) or not items:
        print('[ERROR] 配置里缺少非空的 images 数组')
        sys.exit(EXIT_CFG_FAIL)

    opts = cfg.get('options') or {}
    global_verify = bool(opts.get('verify', True)) and not no_verify

    images = []
    errors = []

    for idx, item in enumerate(items, start=1):
        if not isinstance(item, dict):
            errors.append('images[%d] 必须是对象' % idx)
            continue

        name = str(item.get('name') or 'image%d' % idx).strip()

        if only and name not in only:
            continue
        if not item.get('enabled', True):
            continue

        file_field = item.get('file')
        if not file_field:
            errors.append('[%s] 缺少 file 字段' % name)
            continue

        path = _resolve(str(file_field), base)
        if not path.is_file():
            if item.get('optional', False):
                print('[SKIP] %s: 文件不存在，按 optional 跳过 -> %s' % (name, path))
                continue
            errors.append('[%s] 文件不存在 -> %s' % (name, path))
            continue

        addr_field = item.get('addr', item.get('offset'))

        # 分区名 -> 地址。分区表是唯一来源，addr 只作为裸 blob 的逃生口
        part_name = str(item.get('partition') or '').strip()
        part = None
        if part_name:
            if table is None:
                errors.append('[%s] 写了 partition=%r，但配置里没有 partition_table'
                              % (name, part_name))
                continue
            part = table['parts'].get(part_name)
            if part is None:
                errors.append('[%s] 分区表里没有 %r，可用: %s'
                              % (name, part_name, ', '.join(sorted(table['parts']))))
                continue

        addr = None
        if addr_field in (None, ''):
            if part is not None:
                addr = part['address']
            elif path.suffix.lower() not in NO_ADDR_SUFFIX:
                errors.append('[%s] %s 必须填 partition 或 addr' % (name, path.suffix))
                continue
        else:
            try:
                addr = _parse_int(addr_field, '[%s].addr' % name)
            except ValueError as e:
                errors.append(str(e))
                continue
            if part is not None and addr != part['address']:
                errors.append('[%s] addr %#010x 与分区 %s 的地址 %#010x 不一致（地址只该由分区表决定）'
                              % (name, addr, part_name, part['address']))
                continue

        max_size = None
        if item.get('max_size') not in (None, ''):
            try:
                max_size = _parse_int(item['max_size'], '[%s].max_size' % name)
            except ValueError as e:
                errors.append(str(e))
                continue
            if part is not None and max_size != part['size']:
                print('[WARN] [%s] max_size %s 与分区 %s 的 size %s 不一致，以分区表为准'
                      % (name, _fmt_size(max_size), part_name, _fmt_size(part['size'])))
        if part is not None:
            max_size = part['size']

        size = path.stat().st_size
        if max_size is not None and size > max_size:
            errors.append('[%s] 文件 %s 超出区大小 %s'
                          % (name, _fmt_size(size), _fmt_size(max_size)))
            continue

        images.append({
            'name': name,
            'path': path,
            'addr': addr,
            'size': size,
            'max_size': max_size,
            'part': part_name or None,
            'verify': global_verify and bool(item.get('verify', True)),
            'pad': bool(item.get('pad', False)),
        })

    if errors:
        print('[ERROR] 配置校验未通过:')
        for e in errors:
            print('        - %s' % e)
        sys.exit(EXIT_CFG_FAIL)

    if not images:
        print('[ERROR] 没有可烧录的镜像（全部被过滤或禁用）')
        sys.exit(EXIT_CFG_FAIL)

    # 地址重叠
    ranged = [im for im in images if im['addr'] is not None]
    ranged.sort(key=lambda x: x['addr'])
    for a, b in zip(ranged, ranged[1:]):
        a_end = a['addr'] + a['size']
        if a_end > b['addr']:
            msg = ('地址重叠: %s [%#010x,%#010x) 与 %s %#010x'
                   % (a['name'], a['addr'], a_end, b['name'], b['addr']))
            if strict_overlap:
                print('[ERROR] %s' % msg)
                sys.exit(EXIT_CFG_FAIL)
            print('[WARN] %s' % msg)

    # Flash 范围
    flash_base = opts.get('flash_base')
    flash_size = opts.get('flash_size')
    if flash_base is not None and flash_size is not None:
        try:
            lo = _parse_int(flash_base, 'options.flash_base')
            hi = lo + _parse_int(flash_size, 'options.flash_size')
        except ValueError:
            lo = hi = None
        if lo is not None:
            for im in ranged:
                if im['addr'] < lo or im['addr'] + im['size'] > hi:
                    print('[WARN] %s 超出 flash 范围 [%#010x,%#010x)，请确认 flash_size'
                          % (im['name'], lo, hi))

    return images


# --------------------------------------------------------------------------
# 命令拼装与执行
# --------------------------------------------------------------------------
def _build(cfg, exe, scripts, images):
    oc = cfg.get('openocd') or {}
    opts = cfg.get('options') or {}

    cmd = [str(exe)]
    if scripts is not None:
        cmd += ['-s', Path(scripts).as_posix()]

    if oc.get('interface'):
        cmd += ['-f', str(oc['interface'])]

    if oc.get('transport'):
        cmd += ['-c', 'transport select %s' % oc['transport']]

    if oc.get('target'):
        cmd += ['-f', str(oc['target'])]

    if oc.get('adapter_speed_khz'):
        cmd += ['-c', 'adapter speed %d' % int(oc['adapter_speed_khz'])]

    for extra in oc.get('pre_init') or []:
        cmd += ['-c', str(extra)]

    cmd += ['-c', 'init']

    if opts.get('halt_before', True):
        cmd += ['-c', 'reset halt']

    if opts.get('mass_erase', False):
        # STM32F4 整片擦除；换芯片时改成对应的 mass_erase 命令
        cmd += ['-c', 'stm32f4x mass_erase 0']

    for im in images:
        piece = 'program {%s}' % _tcl_path(im['path'])
        if im['addr'] is not None:
            piece += ' %#010x' % im['addr']
        if im['verify']:
            piece += ' verify'
        if im['pad']:
            piece += ' pad'
        cmd += ['-c', piece]

    for extra in oc.get('post_program') or []:
        cmd += ['-c', str(extra)]

    reset_after = str(opts.get('reset_after', 'run')).lower()
    if reset_after == 'run':
        cmd += ['-c', 'reset run']
    elif reset_after == 'halt':
        cmd += ['-c', 'reset halt']

    cmd += ['-c', 'shutdown']
    return cmd


def _wrap_shell(cmd):
    """openocd 若解析到 .bat/.cmd 包装脚本，需要 cmd /c 启动。"""
    if Path(cmd[0]).suffix.lower() in ('.bat', '.cmd'):
        return [os.environ.get('COMSPEC', 'cmd.exe'), '/c'] + cmd
    return cmd


# --------------------------------------------------------------------------
# J-Link 后端
#
# OpenOCD 靠 libusb 打开探针，而 J-Link 装的是 SEGGER 自己的内核驱动，
# 于是 OpenOCD 会报 "LIBUSB_ERROR_NOT_FOUND / No J-Link device found"。
# Keil 能烧是因为它直接调 SEGGER 的 DLL。所以这里给一条同样的路：
# 生成 J-Link Commander 脚本，交给 JLink.exe 执行，不动驱动。
# --------------------------------------------------------------------------
JLINK_COMMON = (
    r'C:\Keil_v5\ARM\Segger\JLink.exe',
    r'C:\Program Files\SEGGER\JLink\JLink.exe',
    r'C:\Program Files (x86)\SEGGER\JLink\JLink.exe',
)


def _find_jlink(cfg, cli_path=None):
    candidates = []

    if cli_path:
        candidates.append(Path(cli_path))

    jl = cfg.get('jlink') or {}
    if jl.get('exe'):
        candidates.append(_resolve(jl['exe'], Path.cwd()))

    env_exe = os.environ.get('JLINK_EXE')
    if env_exe:
        candidates.append(Path(env_exe))

    env_root = os.environ.get('ENV_ROOT')
    if env_root:
        candidates.append(Path(env_root) / 'Segger' / 'JLink.exe')

    for c in JLINK_COMMON:
        candidates.append(Path(c))

    which = shutil.which('JLink.exe') or shutil.which('JLink')
    if which:
        candidates.append(Path(which))

    for c in candidates:
        try:
            if c.is_file():
                return c
        except OSError:
            continue
    return None


def _jlink_path(path):
    """JLink 命令里用引号包路径，统一正斜杠，避免反斜杠被当转义。"""
    return str(path).replace('\\', '/')


def _build_jlink_script(cfg, images):
    jl = cfg.get('jlink') or {}
    opts = cfg.get('options') or {}

    device = str(jl.get('device') or '').strip()
    if not device:
        print('[ERROR] --jlink 需要在 flash.json 里写 jlink.device，例如 "STM32F411CE"')
        print('        型号对应 JLink.exe 的 device 名，ST 的规则是 STM32F411CE 这种写法')
        sys.exit(EXIT_CFG_FAIL)

    speed = jl.get('speed_khz') or (cfg.get('openocd') or {}).get('adapter_speed_khz') or 2000

    lines = [
        'si %s' % str(jl.get('interface', 'SWD')).upper(),
        'speed %d' % int(speed),
        'device %s' % device,
        'connect',
    ]

    if opts.get('halt_before', True):
        lines.append('r')

    if opts.get('mass_erase', False):
        lines.append('erase')

    for im in images:
        path = _jlink_path(im['path'])
        if Path(im['path']).suffix.lower() == '.bin' and im['addr'] is not None:
            lines.append('loadbin "%s" %#010x' % (path, im['addr']))
            if im['verify']:
                lines.append('verifybin "%s" %#010x' % (path, im['addr']))
        else:
            # .elf / .hex 自带地址，loadfile 会自己解析
            lines.append('loadfile "%s"' % path)

    reset_after = str(opts.get('reset_after', 'run')).lower()
    if reset_after == 'run':
        lines += ['r', 'g']
    elif reset_after == 'halt':
        lines += ['r', 'h']

    lines.append('qc')
    return lines


def _print_plan_jlink(cfg, exe, script, images, table=None):
    jl = cfg.get('jlink') or {}
    speed = jl.get('speed_khz') or (cfg.get('openocd') or {}).get('adapter_speed_khz') or 2000

    print('=' * 78)
    print(' J-Link 批量烧录')
    print('=' * 78)
    print(' JLink   : %s' % exe)
    print(' 芯片    : %s' % jl.get('device', '-'))
    print(' 接口    : %s  speed=%d kHz' % (str(jl.get('interface', 'SWD')).upper(), int(speed)))
    print(' 分区表  : %s' % _table_summary(table))
    print('-' * 78)
    print(' %-3s%-13s%-12s%-14s%-12s%s' % ('#', '名称', '分区', '地址', '大小', '文件'))
    total = 0
    for i, im in enumerate(images, start=1):
        addr = ('%#010x' % im['addr']) if im['addr'] is not None else '(ELF/HEX)'
        print(' %-3d%-13s%-12s%-14s%-12s%s'
              % (i, im['name'], im.get('part') or '-', addr, _fmt_size(im['size']), im['path']))
        total += im['size']
    print('-' * 78)
    print(' 共 %d 个镜像，合计 %s' % (len(images), _fmt_size(total)))
    print('=' * 78)


def _print_hint_jlink(rc):
    print()
    print('常见问题:')
    print('  1) Cannot connect to J-Link -> 拔插一次 USB，确认没被 Keil / J-Flash 占用')
    print('     （同一颗 J-Link 同时只能被一个程序打开）')
    print('  2) Could not connect to target -> 检查 VTref、GND、SWDIO(PA13)、SWCLK(PA14)、NRST，')
    print('     确认板子已上电，必要时把 speed_khz 降到 1000')
    print('  3) Unknown device -> jlink.device 写错，用 JLink.exe 的 device 名（如 STM32F411CE）')
    print('  JLink 退出码: %d' % rc)


def _print_plan(cfg, exe, scripts, images, table=None):
    oc = cfg.get('openocd') or {}
    print('=' * 78)
    print(' OpenOCD 批量烧录')
    print('=' * 78)
    print(' OpenOCD : %s' % exe)
    print(' scripts : %s' % (scripts if scripts else '(使用 OpenOCD 默认搜索路径)'))
    print(' 接口    : %s  transport=%s' % (oc.get('interface', '-'), oc.get('transport', '-')))
    print(' 目标    : %s' % oc.get('target', '-'))
    print(' 分区表  : %s' % _table_summary(table))
    print('-' * 78)
    print(' %-3s%-13s%-12s%-14s%-12s%s' % ('#', '名称', '分区', '地址', '大小', '文件'))
    total = 0
    for i, im in enumerate(images, start=1):
        addr = ('%#010x' % im['addr']) if im['addr'] is not None else '(ELF/HEX)'
        print(' %-3d%-13s%-12s%-14s%-12s%s'
              % (i, im['name'], im.get('part') or '-', addr, _fmt_size(im['size']), im['path']))
        total += im['size']
    print('-' * 78)
    print(' 共 %d 个镜像，合计 %s' % (len(images), _fmt_size(total)))
    print('=' * 78)


def _print_hint(rc):
    print()
    print('常见问题:')
    print('  1) No J-Link device found -> J-Link 未被识别，先用 SEGGER 工具确认能连；')
    print('     Windows 下 OpenOCD 的 jlink 驱动与 SEGGER 驱动可能冲突，必要时换 WinUSB 驱动。')
    print('  2) flash write failed / timeout -> 检查 VTref、GND、SWDIO(PA13)、SWCLK(PA14)、NRST；')
    print('     确认目标板已上电，必要时把 adapter_speed_khz 降到 1000 或 500。')
    print('  3) 地址相关报错 -> 地址由分区表决定，核对 flash_map.xlsx 与链接脚本是否一致；'
          '改过表要重新生成 flash_map.bin 并重烧 partition。')
    print('  OpenOCD 退出码: %d' % rc)


def _init_template(path):
    if path.is_file():
        print('[ERROR] %s 已存在，不覆盖' % path)
        sys.exit(EXIT_CFG_FAIL)
    path.write_text(TEMPLATE, encoding='utf-8')
    print('[OK] 已生成模板: %s' % path)
    print('     1) 先按实际布局准备分区表（flash_map.xlsx），生成 flash_map.bin:')
    print('        partition flash_map.xlsx -o build/flash_map.bin')
    print('     2) 再改 images[].file / partition（名字要和分区表里一致），然后执行 flash')
    sys.exit(EXIT_OK)


# --------------------------------------------------------------------------
# 命令入口
# --------------------------------------------------------------------------
def _run_jlink(cfg, images, table, json_path, args):
    """J-Link 后端：生成 Commander 脚本并交给 JLink.exe 执行，跑完直接退出。"""
    exe = _find_jlink(cfg, args.flash_jlink_exe)
    if exe is None:
        print('[ERROR] 找不到 JLink.exe')
        print('        默认查 Keil 自带的 C:\\Keil_v5\\ARM\\Segger\\JLink.exe 和 SEGGER 安装目录，')
        print('        也可用 --jlink-exe 指定，或设置环境变量 JLINK_EXE。')
        sys.exit(EXIT_NO_TOOL)

    exe = exe.resolve()
    script = _build_jlink_script(cfg, images)
    _print_plan_jlink(cfg, exe, script, images, table)

    if args.flash_list:
        sys.exit(EXIT_OK)

    if args.flash_dry_run:
        print('[DRY-RUN] 将执行:')
        print()
        print(subprocess.list2cmdline([str(exe), '-NoGui', '1', '-ExitOnError', '1',
                                       '-CommanderScript', '<脚本>']))
        print()
        print('脚本内容:')
        for line in script:
            print('  ' + line)
        print()
        sys.exit(EXIT_OK)

    fd, script_path = tempfile.mkstemp(prefix='htd_flash_', suffix='.jlink')
    os.close(fd)
    try:
        Path(script_path).write_text('\n'.join(script) + '\n', encoding='ascii')
        cmdline = [str(exe), '-NoGui', '1', '-ExitOnError', '1', '-CommanderScript', script_path]

        print('开始烧录 ...')
        print()
        try:
            rc = subprocess.call(cmdline)
        except OSError as e:
            print('[ERROR] 无法启动 JLink.exe: %s' % e)
            sys.exit(EXIT_NO_TOOL)
    finally:
        try:
            os.remove(script_path)
        except OSError:
            pass

    print()
    if rc == 0:
        print('[OK] 烧录完成，共 %d 个镜像' % len(images))
        sys.exit(EXIT_OK)

    print('[FAILED] J-Link 返回 %d' % rc)
    _print_hint_jlink(rc)
    sys.exit(EXIT_RUN_FAIL)


def cmd(args):
    _prepare_console()

    json_path = Path(args.flash_json).resolve() if args.flash_json else Path.cwd() / 'flash.json'

    if args.flash_init:
        _init_template(json_path)
        return

    if not json_path.is_file():
        print('[ERROR] 配置文件不存在: %s' % json_path)
        print('        在工程目录执行 flash --init 可生成模板')
        sys.exit(EXIT_CFG_FAIL)

    cfg = _load(json_path)
    base = _resolve(str((cfg.get('options') or {}).get('base_dir', '.')), json_path.parent)
    table = _load_table(cfg, base, json_path.parent)

    only = None
    if args.flash_only:
        only = set(s.strip() for s in args.flash_only.split(',') if s.strip())

    strict_overlap = args.flash_strict_overlap or bool(
        (cfg.get('options') or {}).get('strict_overlap', False))

    images = _collect(cfg, base, only, args.flash_no_verify, strict_overlap, table)
    _warn_stale_table(table, images)

    if args.flash_jlink:
        _run_jlink(cfg, images, table, json_path, args)

    exe = _find_openocd(cfg, json_path.parent, args.flash_openocd)
    if exe is None:
        print('[ERROR] 找不到 openocd')
        print('        请在 htd_env 环境里执行（ENV_ROOT 已导出），或设置环境变量 OPENOCD_EXE，')
        print('        或用 --openocd 指定可执行文件路径。')
        sys.exit(EXIT_NO_TOOL)

    exe = exe.resolve()
    scripts = _find_scripts(cfg, exe, args.flash_scripts)
    if scripts is not None:
        scripts = scripts.resolve()

    _print_plan(cfg, exe, scripts, images, table)

    if args.flash_list:
        sys.exit(EXIT_OK)

    cmdline = _wrap_shell(_build(cfg, exe, scripts, images))

    if args.flash_dry_run:
        print('[DRY-RUN] 将执行:')
        print()
        print(subprocess.list2cmdline(cmdline))
        print()
        sys.exit(EXIT_OK)

    print('开始烧录 ...')
    print()
    try:
        rc = subprocess.call(cmdline)
    except OSError as e:
        print('[ERROR] 无法启动 OpenOCD: %s' % e)
        sys.exit(EXIT_NO_TOOL)

    print()
    if rc == 0:
        print('[OK] 烧录完成，共 %d 个镜像' % len(images))
        sys.exit(EXIT_OK)

    print('[FAILED] OpenOCD 返回 %d' % rc)
    _print_hint(rc)
    sys.exit(EXIT_RUN_FAIL)


def add_parser(sub):
    parser = sub.add_parser(
        'flash',
        prog='flash',
        help='按 JSON 配置调用 OpenOCD 批量烧录多个固件/数据区',
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument(
        'flash_json',
        nargs='?',
        default=None,
        help='JSON 配置路径，默认使用当前目录的 flash.json',
    )
    parser.add_argument(
        '--init',
        action='store_true',
        default=False,
        dest='flash_init',
        help='在当前目录生成 flash.json 模板',
    )
    parser.add_argument(
        '--list',
        action='store_true',
        default=False,
        dest='flash_list',
        help='只校验配置并列出镜像，不烧录',
    )
    parser.add_argument(
        '--dry-run',
        action='store_true',
        default=False,
        dest='flash_dry_run',
        help='只打印 OpenOCD 命令，不执行',
    )
    parser.add_argument(
        '--only',
        default=None,
        dest='flash_only',
        help='只烧录指定名称，逗号分隔，如 bootloader,app',
    )
    parser.add_argument(
        '--no-verify',
        action='store_true',
        default=False,
        dest='flash_no_verify',
        help='关闭回读校验',
    )
    parser.add_argument(
        '--strict-overlap',
        action='store_true',
        default=False,
        dest='flash_strict_overlap',
        help='地址重叠时直接报错',
    )
    parser.add_argument(
        '--jlink',
        action='store_true',
        default=False,
        dest='flash_jlink',
        help='改用 J-Link 烧录（JLink.exe），适用于 OpenOCD 打不开 SEGGER 驱动探针的情况',
    )
    parser.add_argument(
        '--jlink-exe',
        default=None,
        dest='flash_jlink_exe',
        help='指定 JLink.exe 路径',
    )
    parser.add_argument(
        '--openocd',
        default=None,
        dest='flash_openocd',
        help='指定 openocd 可执行文件路径',
    )
    parser.add_argument(
        '--scripts',
        default=None,
        dest='flash_scripts',
        help='指定 OpenOCD scripts 目录',
    )
    parser.set_defaults(func=cmd)