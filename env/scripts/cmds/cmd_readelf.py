# -*- coding:utf-8 -*-
"""查看 ELF 文件结构，面向 MCU 固件（.elf）。

readelf 集成在 htd_env 里，用来在不额外装工具链的前提下确认：
链接地址对不对、镜像有多大、Flash/RAM 各占多少、段之间有没有地址空洞、
某个函数/变量落在哪个节、符号占了多少空间。

用法:
  readelf app.elf                 # 头部 + 段 + 节 + 内存布局
  readelf app.elf -a              # 全部（含符号表）
  readelf app.elf -s              # 只看符号表，按大小排序
  readelf app.elf -s -n 20        # 只看最大的 20 个符号
  readelf app.elf -m              # 只看内存布局和地址空洞
  readelf app.elf -g uart         # 只显示名字含 uart 的节和符号
  readelf app.elf --json          # 机器可读输出
"""
import argparse
import json
import os
import re
import sys
import unicodedata

from elftools.common.exceptions import ELFError
from elftools.elf.elffile import ELFFile
from elftools.elf.sections import SymbolTableSection

EXIT_OK = 0
EXIT_BAD_FILE = 2

# 节标志位
SHF_WRITE = 0x1
SHF_ALLOC = 0x2
SHF_EXECINSTR = 0x4
SHF_MERGE = 0x10
SHF_STRINGS = 0x20
SHF_TLS = 0x400

# 段标志位
PF_X = 0x1
PF_W = 0x2
PF_R = 0x4

E_MACHINE_NAME = {
    'EM_ARM': 'ARM (32-bit)',
    'EM_AARCH64': 'AArch64',
    'EM_386': 'x86',
    'EM_X86_64': 'x86-64',
    'EM_MIPS': 'MIPS',
    'EM_RISCV': 'RISC-V',
    'EM_AVR': 'AVR',
    'EM_XTENSA': 'Xtensa',
    'EM_PPC': 'PowerPC',
}

COLOR = False


# --------------------------------------------------------------------------
# 输出辅助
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


def _enable_color(mode):
    """mode: auto / always / never"""
    if mode == 'always':
        return True
    if mode == 'never':
        return False
    if os.getenv('NO_COLOR'):
        return False
    try:
        return bool(sys.stdout.isatty())
    except Exception:
        return False


def _title(text):
    if COLOR:
        print('\n\033[1;36m%s\033[0m' % text)
    else:
        print('\n%s' % text)


def _dwidth(text):
    """终端显示宽度：CJK 宽字符算 2 列。"""
    return sum(2 if unicodedata.east_asian_width(ch) in ('W', 'F') else 1 for ch in text)


def _kv(key, value, width=26):
    label = key + ':'
    print('  %s%s%s' % (label, ' ' * max(1, width - _dwidth(label)), value))


def _clip(text, width):
    """按显示宽度截断，超长用 .. 结尾，避免表格错位。"""
    if len(text) <= width:
        return text.ljust(width)
    if width <= 2:
        return text[:width]
    return text[:width - 2] + '..'


def _size_str(n):
    if n >= 1024:
        return '%d B (%.1f KiB)' % (n, n / 1024.0)
    return '%d B' % n


def _section_flags(value):
    out = ''
    out += 'W' if value & SHF_WRITE else ' '
    out += 'A' if value & SHF_ALLOC else ' '
    out += 'X' if value & SHF_EXECINSTR else ' '
    out += 'M' if value & SHF_MERGE else ' '
    out += 'S' if value & SHF_STRINGS else ' '
    out += 'T' if value & SHF_TLS else ' '
    return out.rstrip() or '-'


def _segment_flags(value):
    return ('R' if value & PF_R else '-') + ('W' if value & PF_W else '-') + ('X' if value & PF_X else '-')


# --------------------------------------------------------------------------
# 数据收集
# --------------------------------------------------------------------------
def _collect_header(elf):
    ident = elf.header['e_ident']
    hdr = elf.header
    machine = hdr['e_machine']
    return {
        'magic': ' '.join('%02x' % b for b in ident['EI_MAG']),
        'class': 'ELF32' if ident['EI_CLASS'] == 'ELFCLASS32' else 'ELF64',
        'data': 'little endian' if ident['EI_DATA'] == 'ELFDATA2LSB' else 'big endian',
        'version': ident['EI_VERSION'],
        'osabi': ident['EI_OSABI'],
        'type': hdr['e_type'],
        'machine': machine,
        'machine_name': E_MACHINE_NAME.get(machine, machine),
        'entry': hdr['e_entry'],
        'phoff': hdr['e_phoff'],
        'shoff': hdr['e_shoff'],
        'flags': hdr['e_flags'],
        'ehsize': hdr['e_ehsize'],
        'phentsize': hdr['e_phentsize'],
        'phnum': hdr['e_phnum'],
        'shentsize': hdr['e_shentsize'],
        'shnum': hdr['e_shnum'],
        'shstrndx': hdr['e_shstrndx'],
    }


def _collect_segments(elf):
    segs = []
    for idx, seg in enumerate(elf.iter_segments()):
        h = seg.header
        segs.append({
            'index': idx,
            'type': h['p_type'],
            'offset': h['p_offset'],
            'vaddr': h['p_vaddr'],
            'paddr': h['p_paddr'],
            'filesz': h['p_filesz'],
            'memsz': h['p_memsz'],
            'flags': h['p_flags'],
            'flags_str': _segment_flags(h['p_flags']),
            'align': h['p_align'],
        })
    return segs


def _collect_sections(elf):
    secs = []
    for idx, sec in enumerate(elf.iter_sections()):
        secs.append({
            'index': idx,
            'name': sec.name,
            'type': sec['sh_type'],
            'addr': sec['sh_addr'],
            'offset': sec['sh_offset'],
            'size': sec['sh_size'],
            'entsize': sec['sh_entsize'],
            'flags': sec['sh_flags'],
            'flags_str': _section_flags(sec['sh_flags']),
            'link': sec['sh_link'],
            'info': sec['sh_info'],
            'align': sec['sh_addralign'],
        })
    return secs


def _pick_symbol_table(elf, wanted=None):
    """优先用 .symtab，没有就退回第一个符号表节。"""
    fallback = None
    for sec in elf.iter_sections():
        if not isinstance(sec, SymbolTableSection):
            continue
        if wanted:
            if sec.name == wanted:
                return sec
            continue
        if sec.name == '.symtab':
            return sec
        if fallback is None:
            fallback = sec
    return fallback


def _collect_symbols(elf, table):
    syms = []
    if table is None:
        return syms
    for sym in table.iter_symbols():
        info = sym['st_info']
        shndx = sym['st_shndx']
        syms.append({
            'name': sym.name,
            'value': sym['st_value'],
            'size': sym['st_size'],
            'type': info['type'],
            'bind': info['bind'],
            'vis': sym['st_other']['visibility'],
            'shndx': shndx if isinstance(shndx, str) else int(shndx),
        })
    return syms


def _collect_memory(segments):
    """按 PT_LOAD 段统计 Flash/RAM 占用，并找地址空洞。"""
    loads = [s for s in segments if s['type'] == 'PT_LOAD']
    flash = sum(s['filesz'] for s in loads)
    ram = sum(s['memsz'] for s in loads)

    gaps = []
    overlaps = []
    span_start = span_end = 0
    if loads:
        span_start = min(s['paddr'] for s in loads)
        span_end = max(s['paddr'] + s['filesz'] for s in loads)
        ordered = sorted(loads, key=lambda s: s['paddr'])
        cur_end = ordered[0]['paddr'] + ordered[0]['filesz']
        for seg in ordered[1:]:
            start = seg['paddr']
            end = start + seg['filesz']
            if start > cur_end:
                gaps.append({'start': cur_end, 'end': start, 'size': start - cur_end})
            elif start < cur_end:
                overlaps.append({'start': start, 'end': min(cur_end, end), 'size': min(cur_end, end) - start})
            cur_end = max(cur_end, end)

    return {
        'load_segments': len(loads),
        'flash_size': flash,
        'ram_size': ram,
        'image_start': span_start,
        'image_end': span_end,
        'gaps': gaps,
        'overlaps': overlaps,
    }


# --------------------------------------------------------------------------
# 打印
# --------------------------------------------------------------------------
def _print_header(hdr):
    _title('ELF Header')
    _kv('Magic', hdr['magic'])
    _kv('Class', hdr['class'])
    _kv('Data', hdr['data'])
    _kv('Version', hdr['version'])
    _kv('OS/ABI', hdr['osabi'])
    _kv('Type', hdr['type'])
    _kv('Machine', '%s  (%s)' % (hdr['machine_name'], hdr['machine']))
    _kv('Entry point', '0x%08x' % hdr['entry'])
    _kv('Program header offset', '0x%08x  (%d x %d B)' % (hdr['phoff'], hdr['phnum'], hdr['phentsize']))
    _kv('Section header offset', '0x%08x  (%d x %d B)' % (hdr['shoff'], hdr['shnum'], hdr['shentsize']))
    _kv('Flags', '0x%08x' % hdr['flags'])
    _kv('ELF header size', '%d B' % hdr['ehsize'])
    _kv('String table section', hdr['shstrndx'])


def _print_segments(segments):
    _title('Program Headers (%d)' % len(segments))
    print(('  %-3s %-16s %-5s %-12s %-12s %-12s %-12s %-6s %s'
           % ('#', 'Type', 'Flags', 'Offset', 'Vaddr', 'Paddr', 'FileSiz', 'MemSiz', 'Align')).rstrip())
    for s in segments:
        print(('  %-3d %-16s %-5s 0x%08x   0x%08x   0x%08x   0x%08x   0x%08x  0x%x'
               % (s['index'], s['type'], s['flags_str'], s['offset'],
                  s['vaddr'], s['paddr'], s['filesz'], s['memsz'], s['align'])).rstrip())


def _print_sections(sections):
    _title('Section Headers (%d)' % len(sections))
    print(('  %-3s %-24s %-20s %-10s %-9s %-10s %-4s %-4s %-4s %-4s'
           % ('#', 'Name', 'Type', 'Addr', 'Offset', 'Size', 'ES', 'Flg', 'Lk', 'Al')).rstrip())
    for s in sections:
        print(('  %-3d %s %-20s 0x%08x 0x%07x 0x%08x %-4d %-4s %-4d %-4d'
               % (s['index'], _clip(s['name'], 24), s['type'], s['addr'], s['offset'],
                  s['size'], s['entsize'], s['flags_str'], s['link'], s['align'])).rstrip())


def _print_symbols(symbols, table_name, total):
    _title('Symbols (%s, %d)' % (table_name or '-', total))
    if not symbols:
        print('  （无匹配符号）')
        return
    print(('  %-10s %-9s %-11s %-11s %-12s %-5s %s'
           % ('Value', 'Size', 'Type', 'Bind', 'Vis', 'Ndx', 'Name')).rstrip())
    for s in symbols:
        print(('  0x%08x %-9d %-11s %-11s %-12s %-5s %s'
               % (s['value'], s['size'], s['type'], s['bind'], s['vis'], s['shndx'], s['name'])).rstrip())


def _print_memory(mem, segments):
    _title('Memory Layout')
    loads = [s for s in segments if s['type'] == 'PT_LOAD']
    if not loads:
        print('  没有 PT_LOAD 段，无法统计镜像占用')
        return

    print(('  %-3s %-5s %-12s %-12s %-12s %-12s %s'
           % ('#', 'Flg', 'Paddr', 'Vaddr', 'FileSiz', 'MemSiz', '备注')).rstrip())
    for s in loads:
        note = ''
        if s['memsz'] > s['filesz']:
            note = '.bss/未初始化 +%d B' % (s['memsz'] - s['filesz'])
        print(('  %-3d %-5s 0x%08x   0x%08x   0x%08x   0x%08x   %s'
               % (s['index'], s['flags_str'], s['paddr'], s['vaddr'],
                  s['filesz'], s['memsz'], note)).rstrip())

    print()
    _kv('Flash 占用 (FileSiz 合计)', _size_str(mem['flash_size']))
    _kv('RAM   占用 (MemSiz 合计)', _size_str(mem['ram_size']))
    _kv('镜像区间', '0x%08x - 0x%08x  (%s)'
        % (mem['image_start'], mem['image_end'] - 1, _size_str(mem['image_end'] - mem['image_start'])))

    if mem['gaps']:
        print('  地址空洞（bin 转换后会被填充，多为对齐间隙）:')
        for g in mem['gaps']:
            print('    0x%08x - 0x%08x  %s' % (g['start'], g['end'] - 1, _size_str(g['size'])))
    else:
        print('  地址空洞: 无，各 PT_LOAD 段首尾相接，可直接 objcopy 成单个 bin')

    if mem['overlaps']:
        print('  地址重叠（需要检查链接脚本）:')
        for o in mem['overlaps']:
            print('    0x%08x - 0x%08x  %s' % (o['start'], o['end'] - 1, _size_str(o['size'])))


# --------------------------------------------------------------------------
# 过滤与排序
# --------------------------------------------------------------------------
def _matcher(pattern, use_regex):
    if not pattern:
        return lambda name: True
    if use_regex:
        try:
            rx = re.compile(pattern, re.IGNORECASE)
        except re.error as exc:
            print('error: 正则表达式无效: %s' % exc)
            raise SystemExit(EXIT_BAD_FILE)
        return lambda name: bool(rx.search(name or ''))
    low = pattern.lower()
    return lambda name: low in (name or '').lower()


def _sort_symbols(symbols, key):
    if key == 'addr':
        return sorted(symbols, key=lambda s: (s['value'], s['name']))
    if key == 'name':
        return sorted(symbols, key=lambda s: s['name'])
    return sorted(symbols, key=lambda s: (-s['size'], s['name']))


def _limit(items, top):
    return items[:top] if top and top > 0 else items


# --------------------------------------------------------------------------
# 主流程
# --------------------------------------------------------------------------
def _dump_json(path, hdr, segments, sections, symbols, table_name, mem):
    data = {
        'file': os.path.abspath(path),
        'header': hdr,
        'segments': segments,
        'sections': sections,
        'symbols': {
            'table': table_name,
            'count': len(symbols),
            'entries': symbols,
        },
        'memory': mem,
    }
    print(json.dumps(data, indent=2, ensure_ascii=False))


def cmd(args):
    global COLOR
    _prepare_console()

    path = getattr(args, 'elf_file', None)
    if not path:
        print('error: 需要指定 ELF 文件')
        sys.exit(EXIT_BAD_FILE)
    if not os.path.isfile(path):
        print('error: 文件不存在: %s' % path)
        sys.exit(EXIT_BAD_FILE)

    grep = getattr(args, 'elf_grep', None)
    use_regex = getattr(args, 'elf_regex', False)
    top = getattr(args, 'elf_top', 0)
    min_size = getattr(args, 'elf_min_size', 0)
    sort_key = getattr(args, 'elf_sort', 'size')
    symtab = getattr(args, 'elf_symtab', None)
    as_json = getattr(args, 'elf_json', False)

    show_all = getattr(args, 'elf_all', False)
    show = {
        'header': show_all or getattr(args, 'elf_header', False),
        'segments': show_all or getattr(args, 'elf_segments', False),
        'sections': show_all or getattr(args, 'elf_sections', False),
        'symbols': show_all or getattr(args, 'elf_symbols', False),
        'memory': show_all or getattr(args, 'elf_memory', False),
    }
    if not any(show.values()):
        show.update(header=True, segments=True, sections=True, memory=True)

    COLOR = _enable_color(getattr(args, 'elf_color', 'auto'))

    try:
        with open(path, 'rb') as fp:
            elf = ELFFile(fp)

            hdr = _collect_header(elf)
            segments = _collect_segments(elf)
            sections = _collect_sections(elf)
            mem = _collect_memory(segments)

            table = _pick_symbol_table(elf, symtab)
            table_name = table.name if table is not None else None
            symbols = _collect_symbols(elf, table)
    except ELFError as exc:
        print('error: 不是有效的 ELF 文件: %s' % exc)
        sys.exit(EXIT_BAD_FILE)
    except OSError as exc:
        print('error: 打开文件失败: %s' % exc)
        sys.exit(EXIT_BAD_FILE)

    if symtab and table_name != symtab:
        print('[WARN] 没有找到符号表节 %s，符号表部分按空处理' % symtab)

    match = _matcher(grep, use_regex)
    sections_hit = [s for s in sections if match(s['name'])]

    # STT_FILE / STT_SECTION 是编译单元和节的名字，没有地址和大小，列出来只会碍眼
    named = [s for s in symbols if s['name'] and s['type'] not in ('STT_FILE', 'STT_SECTION')]
    symbols_hit = [s for s in named if match(s['name']) and s['size'] >= min_size]

    if as_json:
        # 没有任何过滤条件时输出完整符号表，有过滤条件则只输出命中的部分
        json_symbols = symbols_hit if (grep or min_size) else named
        _dump_json(path, hdr, segments, sections, json_symbols, table_name, mem)
        return EXIT_OK

    try:
        if show['header']:
            _print_header(hdr)
        if show['segments']:
            _print_segments(segments)
        if show['sections']:
            _print_sections(_limit(sections_hit, top) if grep else sections)
        if show['symbols']:
            _print_symbols(_limit(_sort_symbols(symbols_hit, sort_key), top), table_name, len(named))
        if show['memory']:
            _print_memory(mem, segments)
    except (BrokenPipeError, OSError):
        # 输出被管道提前关闭（例如接 head / Select-Object -First），按正常结束处理
        try:
            sys.stdout.close()
        except Exception:
            pass
        return EXIT_OK
    return EXIT_OK

# --------------------------------------------------------------------------
# 命令行
# --------------------------------------------------------------------------
def build_parser(parser):
    parser.add_argument('elf_file', help='ELF 文件路径')
    parser.add_argument('-a', '--all', action='store_true', default=False, dest='elf_all',
                        help='显示全部：头部 + 段 + 节 + 符号 + 内存布局')
    parser.add_argument('-H', '--header', action='store_true', default=False, dest='elf_header',
                        help='显示 ELF 头部')
    parser.add_argument('-l', '--segments', action='store_true', default=False, dest='elf_segments',
                        help='显示程序头（段）')
    parser.add_argument('-S', '--sections', action='store_true', default=False, dest='elf_sections',
                        help='显示节表')
    parser.add_argument('-s', '--symbols', action='store_true', default=False, dest='elf_symbols',
                        help='显示符号表（略过 STT_FILE / STT_SECTION）')
    parser.add_argument('-m', '--memory', action='store_true', default=False, dest='elf_memory',
                        help='显示 Flash/RAM 占用与地址空洞')
    parser.add_argument('-g', '--grep', default=None, dest='elf_grep',
                        help='按名称过滤节和符号（不区分大小写的子串）')
    parser.add_argument('-E', '--regex', action='store_true', default=False, dest='elf_regex',
                        help='把 --grep 的值当作正则表达式')
    parser.add_argument('-n', '--top', type=int, default=0, dest='elf_top',
                        help='节/符号最多显示条数，0 表示不限制')
    parser.add_argument('--min-size', type=int, default=0, dest='elf_min_size',
                        help='只显示不小于该字节数的符号')
    parser.add_argument('--sort', choices=('size', 'addr', 'name'), default='size', dest='elf_sort',
                        help='符号排序方式，默认 size（从大到小）')
    parser.add_argument('--symtab', default=None, dest='elf_symtab',
                        help='指定符号表节名，默认优先 .symtab')
    parser.add_argument('--json', action='store_true', default=False, dest='elf_json',
                        help='输出 JSON，便于其他脚本处理')
    parser.add_argument('--color', choices=('auto', 'always', 'never'), default='auto', dest='elf_color',
                        help='彩色输出策略，默认 auto')
    parser.add_argument('--no-color', action='store_const', const='never', dest='elf_color',
                        help='等价于 --color never')
    parser.set_defaults(elf_color='auto')
    return parser


def add_parser(sub):
    parser = sub.add_parser(
        'readelf',
        prog='readelf',
        help='查看 ELF 文件的段/节/符号/内存布局',
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    build_parser(parser)
    parser.set_defaults(func=cmd)


def main(argv=None):
    parser = argparse.ArgumentParser(
        prog='readelf',
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    build_parser(parser)
    args = parser.parse_args(argv)
    return cmd(args)


if __name__ == '__main__':
    sys.exit(main())
