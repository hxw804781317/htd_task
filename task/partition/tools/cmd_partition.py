#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
flash_map.xlsx -> flash_map.bin

把 htd_task partition 模块的分区表 Excel 转成设备可直接读取的二进制表。

二进制布局（小端）:
    32 字节表头 htd_partition_head_t
        +0x00 uint32 magic            = 0x88776655
        +0x04 uint8  reserve[16]      = 填充值（默认 0x00）
        +0x14 uint32 partition_cnt
        +0x18 uint32 partition_crc32  = CRC32(全部条目字节)
        +0x1C uint32 head_crc32       = CRC32(表头前 28 字节)
    紧跟 partition_cnt 条 htd_partition_item_t（每条 32 字节）

条目 htd_partition_item_t（32 字节，字段自然对齐且无填充）:
        +0x00 uint8  magic            = 0xA5
        +0x01 uint8  type
        +0x02 uint8  subtype
        +0x03 uint8  gc_radio
        +0x04 uint32 address
        +0x08 uint32 size
        +0x0C uint32 erase_size
        +0x10 char   name[16]

CRC 与固件 htd_sfw_crc32() 完全一致（CRC-32/ADCCP，初值 0xFFFFFFFF，结果再取反），
等价于 Python zlib.crc32()。

用法:
    partition flash_map.xlsx
    partition flash_map.xlsx -o build/flash_map.bin --pad-to 4096

每次转换同时生成:
    partition.bin           烧到分区表扇区的二进制表
    htd_partition_table.h   地址头文件，含 #define HTD_PARTITION_ADDR（取表里 partition 行）

也可以不经 env，直接当脚本跑:
    python cmd_partition.py flash_map.xlsx -o flash_map.bin

依赖: openpyxl
"""

import argparse
import os
import sys
import zlib
from struct import pack_into

try:
    import openpyxl
except ImportError:
    sys.exit("缺少依赖 openpyxl，请先执行: python -m pip install openpyxl")

# ----------------------------------------------------------------------------
# 常量（与 htd_partition.h 保持一致）
# ----------------------------------------------------------------------------
HEAD_MAGIC = 0x88776655
ITEM_MAGIC = 0xA5
ITEM_COUNT_MAX = 100

HEAD_MAGIC_OFFSET = 0
HEAD_RESERVE_OFFSET = 4
HEAD_COUNT_OFFSET = 20
HEAD_PART_CRC_OFFSET = 24
HEAD_HEAD_CRC_OFFSET = 28
HEAD_SIZE = 32

# 条目固定部分（name 之前）共 16 字节
ITEM_FIXED_SIZE = 16
ITEM_OFFSETS = {
    "magic": 0x00,
    "type": 0x01,
    "subtype": 0x02,
    "gc": 0x03,
    "address": 0x04,
    "size": 0x08,
    "erase": 0x0C,
    "name": 0x10,
}

TYPE_MAP = {
    "code": 0x00,
    "app_code": 0x00,
    "data": 0x01,
    "partition_table": 0x02,
    "ptable": 0x02,
}

# 子类型名字 -> (值, 所属类型域)；domain 仅用于给出“类型/子类型不匹配”的告警
SUBTYPE_MAP = {
    # code
    "bootloader": (0x00, "code"),
    "factory": (0x01, "code"),
    "app": (0x02, "code"),
    "bootloader_ota": (0x03, "code"),
    "app_ota": (0x04, "code"),
    # data / 文件系统
    "fatfs": (0x80, "data"),
    "spiffs": (0x81, "data"),
    "littlefs": (0x82, "data"),
    # data / flash 数据
    "flash_kv": (0x90, "data"),
    "flash_log": (0x91, "data"),
    "flash_var": (0x92, "data"),
    "flash_box": (0x93, "data"),
    # any
    "any": (0xFF, None),
}
for _i in range(16):
    SUBTYPE_MAP["ota_%d" % _i] = (0xA0 + _i, "data")

# Excel 表头 -> 内部字段
HEADER_ALIASES = {
    "name": ("名字", "名称", "name"),
    "type": ("类型", "type"),
    "subtype": ("子类型", "subtype"),
    "address": ("地址", "address", "offset"),
    "size": ("大小", "长度", "size"),
    "gc": ("gc参数", "gc", "gc系数"),
    "encrypted": ("是否加密", "加密", "encrypted"),
    "erase": ("擦除大小", "擦除", "erase", "erase_size"),
}


class ConvertError(Exception):
    pass


# 生成的地址头文件（放在 bin 同目录，供 htd_partition.h include）
HEADER_NAME = "htd_partition_table.h"
HEADER_TEMPLATE = """// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_PARTITION_TABLE_H_
#define _HTD_PARTITION_TABLE_H_


#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/


#define HTD_PARTITION_ADDR                  0x%08X


#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_HTD_PARTITION_TABLE_H_*/
"""


# ----------------------------------------------------------------------------
# 文本解析
# ----------------------------------------------------------------------------
def cell_text(value):
    if value is None:
        return ""
    if isinstance(value, str):
        return value.strip()
    return str(value).strip()


def parse_int(value, what, row):
    """支持 123 / 0x1F / '32K' / '4M' / '1G'（K/M/G 按 1024 进制）。"""
    text = cell_text(value)
    if not text:
        return None
    text = text.replace("_", "").replace(" ", "")
    multiplier = 1
    if text[-1].upper() in ("K", "M", "G"):
        multiplier = {"K": 1024, "M": 1024 ** 2, "G": 1024 ** 3}[text[-1].upper()]
        text = text[:-1]
    try:
        if text.lower().startswith("0x"):
            number = int(text, 16)
        else:
            number = int(text, 10)
    except ValueError:
        raise ConvertError("第 %d 行 %s 无法解析为数字: %r" % (row, what, value))
    return number * multiplier


def parse_name(value, row, name_len):
    text = cell_text(value)
    if not text:
        raise ConvertError("第 %d 行分区名字为空" % row)
    try:
        raw = text.encode("ascii")
    except UnicodeEncodeError:
        raise ConvertError("第 %d 行分区名字含非 ASCII 字符: %r" % (row, text))
    if len(raw) > name_len - 1:
        raise ConvertError(
            "第 %d 行分区名字 %r 长度 %d 超过上限 %d（name[%d] 至少预留 1 字节 NUL）"
            % (row, text, len(raw), name_len - 1, name_len)
        )
    return raw


def parse_type(value, row):
    text = cell_text(value).lower()
    if not text:
        raise ConvertError("第 %d 行类型为空" % row)
    if text in TYPE_MAP:
        return TYPE_MAP[text]
    try:
        return parse_int(value, "类型", row)
    except ConvertError:
        raise ConvertError(
            "第 %d 行类型 %r 未知，可用: %s 或数字" % (row, value, "/".join(sorted(TYPE_MAP)))
        )


def parse_subtype(value, stype, row):
    text = cell_text(value).lower()
    if not text:
        # data 类型允许留空，按 undefined 处理
        if stype == TYPE_MAP["data"]:
            return 0x06, None
        raise ConvertError("第 %d 行子类型为空（type=0x%02x）" % (row, stype))
    if text in SUBTYPE_MAP:
        return SUBTYPE_MAP[text]
    try:
        return parse_int(value, "子类型", row), None
    except ConvertError:
        raise ConvertError(
            "第 %d 行子类型 %r 未知，可用: %s 或数字"
            % (row, value, "/".join(sorted(SUBTYPE_MAP)))
        )


def parse_flag_yes(value):
    text = cell_text(value).lower()
    return text in ("y", "yes", "1", "true", "是", "加密")


# ----------------------------------------------------------------------------
# Excel 读取
# ----------------------------------------------------------------------------
def load_rows(xlsx_path, sheet_name):
    if not os.path.isfile(xlsx_path):
        raise ConvertError("输入文件不存在: %s" % xlsx_path)
    wb = openpyxl.load_workbook(xlsx_path, data_only=True, read_only=True)
    try:
        if sheet_name:
            if sheet_name not in wb.sheetnames:
                raise ConvertError(
                    "工作表 %r 不存在，可用: %s" % (sheet_name, ", ".join(wb.sheetnames))
                )
            ws = wb[sheet_name]
        else:
            ws = wb.worksheets[0]

        header_row = None
        header_map = {}
        for row_index, row in enumerate(ws.iter_rows(min_row=1, max_row=min(ws.max_row, 10)), 1):
            values = [cell_text(c.value).lower() for c in row]
            matched = {}
            for field, aliases in HEADER_ALIASES.items():
                for col, text in enumerate(values):
                    if text in [a.lower() for a in aliases]:
                        matched[field] = col
                        break
            if "name" in matched and "address" in matched:
                header_row, header_map = row_index, matched
                break

        if header_row is None:
            raise ConvertError("找不到表头（需要包含“名字”和“地址”列）")

        missing = [f for f in ("name", "type", "subtype", "address", "size") if f not in header_map]
        if missing:
            raise ConvertError("表头缺少必要列: %s" % ", ".join(missing))

        result = []
        for row_index, row in enumerate(
            ws.iter_rows(min_row=header_row + 1, max_row=ws.max_row), header_row + 1
        ):
            cells = [c.value for c in row]
            values = {
                field: (cells[col] if col < len(cells) else None)
                for field, col in header_map.items()
            }
            if not cell_text(values.get("name")) and not cell_text(values.get("address")):
                continue  # 空行
            result.append((row_index, values))
        return result
    finally:
        wb.close()


# ----------------------------------------------------------------------------
# 打包
# ----------------------------------------------------------------------------
def pack_item(entry, item_size, name_len):
    buf = bytearray(item_size)
    pack_into("<B", buf, ITEM_OFFSETS["magic"], ITEM_MAGIC)
    pack_into("<B", buf, ITEM_OFFSETS["type"], entry["type"])
    pack_into("<B", buf, ITEM_OFFSETS["subtype"], entry["subtype"])
    pack_into("<B", buf, ITEM_OFFSETS["gc"], entry["gc"])
    pack_into("<I", buf, ITEM_OFFSETS["address"], entry["address"])
    pack_into("<I", buf, ITEM_OFFSETS["size"], entry["size"])
    pack_into("<I", buf, ITEM_OFFSETS["erase"], entry["erase"])
    buf[ITEM_OFFSETS["name"]:ITEM_OFFSETS["name"] + len(entry["name"])] = entry["name"]
    return bytes(buf)


# ----------------------------------------------------------------------------
# 主流程
# ----------------------------------------------------------------------------
def build_entries(rows, name_len, args):
    entries = []
    warnings = []
    seen = set()

    for row_index, values in rows:
        get = values.get
        name = parse_name(get("name"), row_index, name_len)
        stype = parse_type(get("type"), row_index)
        subtype, domain = parse_subtype(get("subtype"), stype, row_index)
        if subtype > 0xFF:
            raise ConvertError("第 %d 行子类型 0x%x 超过 1 字节" % (row_index, subtype))

        if domain == "code" and stype != TYPE_MAP["code"]:
            warnings.append(
                "第 %d 行: type=%r(0x%02x) 与 code 子类型 %r(0x%02x) 不匹配"
                % (row_index, cell_text(get("type")), stype, cell_text(get("subtype")), subtype)
            )
        elif domain == "data" and stype != TYPE_MAP["data"]:
            warnings.append(
                "第 %d 行: type=%r(0x%02x) 与 data 子类型 %r(0x%02x) 不匹配"
                % (row_index, cell_text(get("type")), stype, cell_text(get("subtype")), subtype)
            )

        address = parse_int(get("address"), "地址", row_index)
        size = parse_int(get("size"), "大小", row_index)
        if address is None or size is None:
            raise ConvertError("第 %d 行地址或大小为空" % row_index)
        if address > 0xFFFFFFFF or size > 0xFFFFFFFF:
            raise ConvertError("第 %d 行地址/大小超过 32 位" % row_index)
        if size == 0:
            raise ConvertError("第 %d 行大小为 0" % row_index)
        if address + size > 0x100000000:
            raise ConvertError("第 %d 行 address+size 溢出入 32 位地址空间" % row_index)

        gc_value = parse_int(get("gc"), "gc参数", row_index)
        gc = 0 if gc_value is None else gc_value
        if not 0 <= gc <= 0xFF:
            raise ConvertError("第 %d 行 gc参数 %d 超出 uint8 范围" % (row_index, gc))

        erase_value = parse_int(get("erase"), "擦除大小", row_index)
        if erase_value is None:
            erase = args.default_erase_size
            warnings.append("第 %d 行擦除大小为空，使用默认值 0x%x" % (row_index, erase))
        else:
            erase = erase_value
        if not 0 <= erase <= 0xFFFFFFFF:
            raise ConvertError("第 %d 行擦除大小超出 uint32 范围" % row_index)

        if parse_flag_yes(get("encrypted")):
            warnings.append(
                "第 %d 行标记为加密，但 htd_partition_item_t 没有加密字段，已忽略" % row_index
            )

        key = (name, stype, subtype)
        if key in seen:
            raise ConvertError(
                "第 %d 行分区重复（name+type+subtype 必须唯一）: %s" % (row_index, name.decode())
            )
        seen.add(key)

        entries.append({
            "name": name,
            "type": stype,
            "subtype": subtype,
            "gc": gc,
            "address": address,
            "size": size,
            "erase": erase,
        })
    return entries, warnings


# ----------------------------------------------------------------------------
# 地址头文件
# ----------------------------------------------------------------------------
def pick_partition_entry(entries):
    """取分区表自身那一条：名字叫 partition 优先，其次 type=partition_table。"""
    for entry in entries:
        if entry["name"].decode().lower() == "partition":
            return entry
    for entry in entries:
        if entry["type"] == TYPE_MAP["partition_table"]:
            return entry
    return None


def write_table_header(path, address):
    """写 htd_partition_table.h，内容没变就不动文件（避免触发重编）。"""
    text = HEADER_TEMPLATE % address
    try:
        with open(path, "r", encoding="utf-8") as fp:
            if fp.read() == text:
                return False
    except OSError:
        pass

    folder = os.path.dirname(os.path.abspath(path))
    if folder and not os.path.isdir(folder):
        os.makedirs(folder)
    with open(path, "w", encoding="utf-8", newline="\n") as fp:
        fp.write(text)
    return True


def build_parser(parser):
    parser.add_argument("input", help="输入的 flash_map.xlsx")
    parser.add_argument("-o", "--output", help="输出 bin 路径（默认与输入同名 .bin）")
    parser.add_argument("--sheet", help="工作表名（默认第一张表）")
    parser.add_argument("--name-len", type=int, default=16, help="name 字段长度，默认 16")
    parser.add_argument(
        "--default-erase-size",
        type=lambda x: int(x, 0),
        default=0x1000,
        help="Excel“擦除大小”留空时的默认值，默认 0x1000",
    )
    parser.add_argument(
        "--reserve-byte",
        type=lambda x: int(x, 0),
        default=0x00,
        help="表头 reserve[16] 填充值，默认 0x00",
    )
    parser.add_argument(
        "--pad-to",
        type=lambda x: int(x, 0),
        default=0,
        help="输出按 N 字节对齐并在尾部填充 0xFF（默认 0，不填充）",
    )
    parser.add_argument("-q", "--quiet", action="store_true", help="只输出结果，不打印明细")
    parser.add_argument(
        "--header",
        help="生成的地址头文件路径（默认与输出 bin 同目录的 %s）" % HEADER_NAME,
    )
    return parser


def cmd(args):
    output = args.output
    if not output:
        output = os.path.splitext(args.input)[0] + ".bin"

    try:
        if args.name_len < 1:
            raise ConvertError("--name-len 必须 >= 1")

        rows = load_rows(args.input, args.sheet)
        if not rows:
            raise ConvertError("表格中没有有效分区行")

        entries, warnings = build_entries(rows, args.name_len, args)
        if len(entries) > ITEM_COUNT_MAX:
            raise ConvertError("分区数量 %d 超过上限 %d" % (len(entries), ITEM_COUNT_MAX))

        # 结构体整体按 4 字节对齐（含 uint32 成员），name 变短时尾部仍需补齐
        item_size = (ITEM_FIXED_SIZE + args.name_len + 3) & ~3
        body = b"".join(pack_item(e, item_size, args.name_len) for e in entries)

        head = bytearray(HEAD_SIZE)
        pack_into("<I", head, HEAD_MAGIC_OFFSET, HEAD_MAGIC)
        head[HEAD_RESERVE_OFFSET:HEAD_RESERVE_OFFSET + 16] = bytes([args.reserve_byte & 0xFF]) * 16
        pack_into("<I", head, HEAD_COUNT_OFFSET, len(entries))
        pack_into("<I", head, HEAD_PART_CRC_OFFSET, zlib.crc32(body) & 0xFFFFFFFF)
        # 与固件一致: CRC 覆盖 head_crc32 之前的 28 字节
        pack_into("<I", head, HEAD_HEAD_CRC_OFFSET,
                  zlib.crc32(bytes(head[:HEAD_HEAD_CRC_OFFSET])) & 0xFFFFFFFF)

        data = bytes(head) + body
        if args.pad_to:
            pad = (-len(data)) % args.pad_to
            if pad:
                data += b"\xFF" * pad

        out_dir = os.path.dirname(os.path.abspath(output))
        if out_dir and not os.path.isdir(out_dir):
            os.makedirs(out_dir)

        with open(output, "wb") as fp:
            fp.write(data)

        verify_file(output, args.name_len, item_size, entries)

        # 同时生成地址头文件，供固件 include
        header = args.header
        if not header:
            header = os.path.join(os.path.dirname(os.path.abspath(output)), HEADER_NAME)
        table_entry = pick_partition_entry(entries)
        header_changed = False
        if table_entry is None:
            warnings.append(
                "表里没有 partition 分区（名字 partition 或 type=partition_table），跳过生成 %s"
                % os.path.basename(header)
            )
            header = None
        else:
            header_changed = write_table_header(header, table_entry["address"])
    except ConvertError as err:
        sys.stderr.write("错误: %s\n" % err)
        sys.exit(2)

    if not args.quiet:
        for message in warnings:
            print("警告: %s" % message)
        print("")
        print("分区表: %s -> %s" % (args.input, output))
        print("表头   : magic=0x%08X  count=%d  item_size=%d  head=%d 字节"
              % (HEAD_MAGIC, len(entries), item_size, HEAD_SIZE))
        print("        partition_crc32=0x%08X  head_crc32=0x%08X"
              % (zlib.crc32(body) & 0xFFFFFFFF,
                 zlib.crc32(bytes(head[:HEAD_HEAD_CRC_OFFSET])) & 0xFFFFFFFF))
        print("")
        print("%-3s %-16s %-6s %-6s %-10s %-10s %-6s %-6s %-4s"
              % ("#", "name", "type", "sub", "address", "size", "erase", "gc", "ofs"))
        for index, entry in enumerate(entries):
            print("%-3d %-16s 0x%02X   0x%02X   0x%08X 0x%08X 0x%04X 0x%02X 0x%03X"
                  % (index,
                     entry["name"].decode(),
                     entry["type"],
                     entry["subtype"],
                     entry["address"],
                     entry["size"],
                     entry["erase"],
                     entry["gc"],
                     HEAD_SIZE + index * item_size))
        if header:
            print("")
            print("地址宏 : %s -> #define HTD_PARTITION_ADDR 0x%08X%s"
                  % (header, table_entry["address"], "" if header_changed else "（未变化）"))
        print("")
        print("文件大小: %d 字节" % len(data))
    else:
        print(output)
    return 0


def add_parser(sub):
    parser = sub.add_parser(
        "partition",
        prog="partition",
        help="把 partition 的 flash_map.xlsx 转成设备可读的 flash_map.bin",
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    build_parser(parser)
    parser.set_defaults(func=cmd)


def main(argv=None):
    parser = argparse.ArgumentParser(
        prog="partition",
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    build_parser(parser)
    args = parser.parse_args(argv)
    return cmd(args)


def verify_file(path, name_len, item_size, expected):
    """重新读回并校验，防止写出的文件与固件解析不一致。"""
    with open(path, "rb") as fp:
        raw = fp.read()

    if len(raw) < HEAD_SIZE:
        raise ConvertError("输出文件长度不足表头")

    if int.from_bytes(raw[0:4], "little") != HEAD_MAGIC:
        raise ConvertError("自检失败: 表头 magic 错误")
    count = int.from_bytes(raw[20:24], "little")
    if count != len(expected):
        raise ConvertError("自检失败: partition_cnt 不符")
    head_crc = int.from_bytes(raw[28:32], "little")
    if (zlib.crc32(raw[:28]) & 0xFFFFFFFF) != head_crc:
        raise ConvertError("自检失败: head_crc32 不符")

    body = raw[HEAD_SIZE:HEAD_SIZE + count * item_size]
    if len(body) != count * item_size:
        raise ConvertError("自检失败: 条目数据被截断")
    if (zlib.crc32(body) & 0xFFFFFFFF) != int.from_bytes(raw[24:28], "little"):
        raise ConvertError("自检失败: partition_crc32 不符")

    for index, entry in enumerate(expected):
        base = HEAD_SIZE + index * item_size
        if raw[base + ITEM_OFFSETS["magic"]] != ITEM_MAGIC:
            raise ConvertError("自检失败: 条目 %d magic 错误" % index)
        got = {
            "type": raw[base + ITEM_OFFSETS["type"]],
            "subtype": raw[base + ITEM_OFFSETS["subtype"]],
            "gc": raw[base + ITEM_OFFSETS["gc"]],
            "address": int.from_bytes(
                raw[base + ITEM_OFFSETS["address"]:base + ITEM_OFFSETS["address"] + 4], "little"),
            "size": int.from_bytes(
                raw[base + ITEM_OFFSETS["size"]:base + ITEM_OFFSETS["size"] + 4], "little"),
            "erase": int.from_bytes(
                raw[base + ITEM_OFFSETS["erase"]:base + ITEM_OFFSETS["erase"] + 4], "little"),
            "name": raw[base + ITEM_OFFSETS["name"]:
                       base + ITEM_OFFSETS["name"] + name_len].rstrip(b"\x00"),
        }
        if got != entry:
            raise ConvertError("自检失败: 条目 %d 回读内容不符" % index)


if __name__ == "__main__":
    sys.exit(main())
