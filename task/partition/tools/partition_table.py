#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
partition_table.py —— 分区表自检工具：xlsx 与烧进设备的 bin 是否一致。

分工:
    flash_map.xlsx     人编辑，也是唯一真源（json 不再需要，Excel 本身可跟踪、可 BCompare 比对）
    flash_map.bin      烧进设备（由 env 的 partition 命令生成；scons 构建时自动生成）

常用命令:
    # 自检 xlsx（重叠/对齐/擦除粒度/命名），再和已生成的 bin 对账
    python partition_table.py flash_map.xlsx --bin build/flash_map.bin

    # 只打印表格
    python partition_table.py --dump-json flash_map.json   （可选，仅调试用）

    # 需要一份可读快照时（可选，烧录链路不依赖）
    python partition_table.py flash_map.xlsx -j /tmp/flash_map.json

依赖: openpyxl（只在读 xlsx 时需要）
"""

import argparse
import json
import os
import sys
import zlib
from types import SimpleNamespace

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import partion_flash_map_to_bin as conv  # noqa: E402  复用 xlsx 解析与打包逻辑

HEAD_MAGIC = conv.HEAD_MAGIC
ITEM_SIZE = conv.ITEM_SIZE
ITEM_NAME_LEN = conv.ITEM_NAME_LEN
JSON_VERSION = 1

# 类型/子类型反查表，仅用于把数值还原成名字写进 json
TYPE_NAMES = {
    0x00: "code",
    0x01: "data",
    0x02: "partition_table",
}
SUBTYPE_NAMES = {
    0x00: "bootloader",
    0x01: "factory",
    0x02: "app",
    0x03: "bootloader_ota",
    0x04: "app_ota",
    0x80: "fatfs",
    0x81: "spiffs",
    0x82: "littlefs",
    0x90: "flash_kv",
    0x91: "flash_log",
    0x92: "flash_var",
    0x93: "flash_box",
    0xFF: "any",
}


class TableError(Exception):
    pass


# ----------------------------------------------------------------------------
# 数据结构
# ----------------------------------------------------------------------------
class Table:
    """一张分区表。entries 里每一项都是 dict，name 为 str。"""

    def __init__(self, entries, source=None, sheet=None):
        self.entries = entries
        self.source = source
        self.sheet = sheet

    # -- 查询 ---------------------------------------------------------------
    def get(self, name):
        for entry in self.entries:
            if entry["name"] == name:
                return entry
        return None

    def need(self, name):
        entry = self.get(name)
        if entry is None:
            raise TableError(
                "分区表里没有名为 %r 的分区，可用: %s"
                % (name, ", ".join(e["name"] for e in self.entries))
            )
        return entry

    def addr_of(self, name):
        return self.need(name)["address"]

    def size_of(self, name):
        return self.need(name)["size"]

    def erase_of(self, name):
        return self.need(name)["erase"]

    # -- 计算 ---------------------------------------------------------------
    def crc32(self):
        body = b"".join(
            conv.pack_item(self._as_bin_entry(e), ITEM_SIZE, ITEM_NAME_LEN)
            for e in self.entries
        )
        return zlib.crc32(body) & 0xFFFFFFFF

    @staticmethod
    def _as_bin_entry(entry):
        """把 json 形态（name 为 str）转成打包用的形态（name 为 bytes）。"""
        name = entry["name"]
        return {
            "name": name.encode("utf-8") if isinstance(name, str) else name,
            "type": entry["type_id"],
            "subtype": entry["subtype_id"],
            "gc": entry["gc"],
            "address": entry["address"],
            "size": entry["size"],
            "erase": entry["erase"],
        }


# ----------------------------------------------------------------------------
# 读取
# ----------------------------------------------------------------------------
def from_xlsx(xlsx_path, sheet=None, default_erase=0x1000):
    """xlsx -> Table。解析规则与 partion_flash_map_to_bin.py 完全一致。"""
    rows = conv.load_rows(xlsx_path, sheet)
    if not rows:
        raise TableError("表格中没有有效分区行")
    args = SimpleNamespace(default_erase_size=default_erase)
    entries, warnings = conv.build_entries(rows, ITEM_NAME_LEN, args)
    for message in warnings:
        sys.stderr.write("警告: %s\n" % message)

    normalized = []
    for entry in entries:
        normalized.append({
            "name": entry["name"].decode("utf-8", "replace"),
            "type": TYPE_NAMES.get(entry["type"], "0x%02x" % entry["type"]),
            "type_id": entry["type"],
            "subtype": SUBTYPE_NAMES.get(entry["subtype"], "0x%02x" % entry["subtype"]),
            "subtype_id": entry["subtype"],
            "address": entry["address"],
            "size": entry["size"],
            "erase": entry["erase"],
            "gc": entry["gc"],
        })
    return Table(normalized, source=os.path.basename(xlsx_path), sheet=sheet)


def _parse_int(value, what):
    if isinstance(value, bool):
        raise TableError("%s: 不能是布尔值" % what)
    if isinstance(value, int):
        return value
    if isinstance(value, str):
        try:
            return int(value.strip().replace("_", ""), 0)
        except ValueError:
            raise TableError("%s: 无法解析为整数 -> %r" % (what, value))
    raise TableError("%s: 类型不支持 -> %s" % (what, type(value).__name__))


def load_json(path):
    with open(path, "r", encoding="utf-8-sig") as fp:
        text = fp.read()
    try:
        raw = json.loads(_strip_comments(text))
    except json.JSONDecodeError as err:
        raise TableError("JSON 解析失败: %s 第 %d 行: %s" % (path, err.lineno, err.msg))

    items = raw.get("partitions")
    if not isinstance(items, list) or not items:
        raise TableError("%s: 缺少非空的 partitions 数组" % path)

    entries = []
    for index, item in enumerate(items, start=1):
        if not isinstance(item, dict):
            raise TableError("partitions[%d] 必须是对象" % index)
        name = str(item.get("name") or "").strip()
        if not name:
            raise TableError("partitions[%d] 缺少 name" % index)
        entries.append({
            "name": name,
            "type": str(item.get("type") or ""),
            "type_id": _parse_int(item.get("type_id", 0), "[%s].type_id" % name),
            "subtype": str(item.get("subtype") or ""),
            "subtype_id": _parse_int(item.get("subtype_id", 0), "[%s].subtype_id" % name),
            "address": _parse_int(item.get("address"), "[%s].address" % name),
            "size": _parse_int(item.get("size"), "[%s].size" % name),
            "erase": _parse_int(item.get("erase", 0x1000), "[%s].erase" % name),
            "gc": _parse_int(item.get("gc", 0), "[%s].gc" % name),
        })
    return Table(entries, source=raw.get("source"), sheet=raw.get("sheet"))


def _strip_comments(text):
    """允许 json 里写 // 与 /* */ 注释，与 flash.json 保持一致的习惯。"""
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
            elif ch == "\\":
                escaped = True
            elif ch == '"':
                in_str = False
            i += 1
            continue
        if ch == '"':
            in_str = True
            out.append(ch)
            i += 1
        elif ch == "/" and i + 1 < n and text[i + 1] == "/":
            while i < n and text[i] != "\n":
                i += 1
        elif ch == "/" and i + 1 < n and text[i + 1] == "*":
            i += 2
            while i + 1 < n and not (text[i] == "*" and text[i + 1] == "/"):
                i += 1
            i = min(i + 2, n)
        else:
            out.append(ch)
            i += 1
    return "".join(out)


# ----------------------------------------------------------------------------
# 写出
# ----------------------------------------------------------------------------
def dump_json(table, out_path):
    payload = {
        "_说明": "由 flash_map.xlsx 生成，请勿手改；改表请改 xlsx 后重跑 partition_table.py。"
                 "flash 命令按 name 查 address/size，不要再在 flash.json 里手填地址。",
        "version": JSON_VERSION,
        "source": table.source,
        "sheet": table.sheet or "",
        "head_magic": "0x%08X" % HEAD_MAGIC,
        "item_size": ITEM_SIZE,
        "partition_crc32": "0x%08X" % table.crc32(),
        "partitions": [
            {
                "name": e["name"],
                "type": e["type"],
                "type_id": "0x%02X" % e["type_id"],
                "subtype": e["subtype"],
                "subtype_id": "0x%02X" % e["subtype_id"],
                "address": "0x%08X" % e["address"],
                "size": "0x%08X" % e["size"],
                "erase": "0x%08X" % e["erase"],
                "gc": e["gc"],
            }
            for e in table.entries
        ],
    }
    with open(out_path, "w", encoding="utf-8", newline="\n") as fp:
        json.dump(payload, fp, ensure_ascii=False, indent=2)
        fp.write("\n")


# ----------------------------------------------------------------------------
# 检查
# ----------------------------------------------------------------------------
def check(table):
    """返回 (errors, warnings)。只看表自身，不涉及硬件。"""
    errors = []
    warnings = []

    seen = {}
    for entry in table.entries:
        name = entry["name"]
        if name in seen:
            errors.append("分区重名: %s" % name)
        seen[name] = entry

        if entry["size"] == 0:
            errors.append("[%s] size 为 0" % name)
        if entry["erase"] == 0:
            errors.append("[%s] erase 为 0" % name)
        elif entry["erase"] & (entry["erase"] - 1):
            warnings.append("[%s] erase 0x%X 不是 2 的幂，擦除粒度可能不对"
                            % (name, entry["erase"]))
        if entry["erase"] and entry["address"] % entry["erase"]:
            errors.append("[%s] address 0x%08X 未按擦除粒度 0x%X 对齐"
                          % (name, entry["address"], entry["erase"]))
        if entry["erase"] and entry["size"] % entry["erase"]:
            warnings.append("[%s] size 0x%X 不是擦除粒度 0x%X 的整数倍，最后一个块会跨区"
                            % (name, entry["size"], entry["erase"]))
        if entry["address"] + entry["size"] > 0x100000000:
            errors.append("[%s] address+size 溢出 32 位地址空间" % name)

    ordered = sorted(table.entries, key=lambda e: e["address"])
    for a, b in zip(ordered, ordered[1:]):
        a_end = a["address"] + a["size"]
        if a_end > b["address"]:
            errors.append("分区重叠: %s [0x%08X,0x%08X) 与 %s 0x%08X"
                          % (a["name"], a["address"], a_end, b["name"], b["address"]))

    if not any(e["type_id"] == 0x02 for e in table.entries):
        warnings.append("表里没有 type=partition_table 的分区，烧录工具无法自定位分区表")

    return errors, warnings


def cross_check_bin(table, bin_path):
    """确认已生成的 bin 与 json 是同一张表（防止改了 xlsx 忘重新生成）。"""
    with open(bin_path, "rb") as fp:
        raw = fp.read()
    if len(raw) < conv.HEAD_SIZE:
        raise TableError("%s: 长度不足表头" % bin_path)
    magic = int.from_bytes(raw[0:4], "little")
    if magic != HEAD_MAGIC:
        raise TableError("%s: 表头 magic 错误 (0x%08X)" % (bin_path, magic))
    count = int.from_bytes(raw[conv.HEAD_COUNT_OFFSET:conv.HEAD_COUNT_OFFSET + 4], "little")
    if count != len(table.entries):
        raise TableError("%s: 条目数 %d 与表 %d 不一致，bin 是旧的"
                         % (bin_path, count, len(table.entries)))
    body = raw[conv.HEAD_SIZE:conv.HEAD_SIZE + count * conv.ITEM_SIZE]
    bin_crc = zlib.crc32(body) & 0xFFFFFFFF
    if bin_crc != table.crc32():
        raise TableError("%s: partition_crc32 0x%08X 与表 0x%08X 不一致，bin 是旧的"
                         % (bin_path, bin_crc, table.crc32()))
    expected = [Table._as_bin_entry(e) for e in table.entries]
    conv.verify_file(bin_path, ITEM_NAME_LEN, conv.ITEM_SIZE, expected)
    return bin_crc


# ----------------------------------------------------------------------------
# CLI
# ----------------------------------------------------------------------------
def _print_table(table):
    print("%-14s %-16s %-6s %-6s %-12s %-12s %-8s %s"
          % ("name", "type/subtype", "id", "sid", "address", "size", "erase", "gc"))
    for entry in table.entries:
        print("%-14s %-16s 0x%02X   0x%02X   0x%08X   0x%08X   0x%06X %d"
              % (entry["name"], "%s/%s" % (entry["type"], entry["subtype"]),
                 entry["type_id"], entry["subtype_id"],
                 entry["address"], entry["size"], entry["erase"], entry["gc"]))
    print("")
    print("条目数 %d，partition_crc32=0x%08X" % (len(table.entries), table.crc32()))


def main(argv=None):
    parser = argparse.ArgumentParser(
        description="分区表 xlsx/json 互转与自检（烧录与固件共用的地址来源）")
    parser.add_argument("xlsx", nargs="?", help="输入 flash_map.xlsx")
    parser.add_argument("-j", "--json", dest="json_out", help="输出 flash_map.json")
    parser.add_argument("--json-in", help="直接用已有 json（与 --check 二选一）")
    parser.add_argument("--sheet", help="工作表名（默认第一张表）")
    parser.add_argument("--default-erase", type=lambda x: int(x, 0), default=0x1000,
                        help="擦除大小留空时的默认值，默认 0x1000")
    parser.add_argument("--bin", help="同时对账已生成的 flash_map.bin")
    parser.add_argument("--check", metavar="JSON", help="只检查 json 表")
    parser.add_argument("--dump", metavar="JSON", help="打印 json 表")
    parser.add_argument("-q", "--quiet", action="store_true", help="只输出结果路径")
    args = parser.parse_args(argv)

    try:
        if args.check:
            table = load_json(args.check)
            errors, warnings = check(table)
        elif args.dump:
            table = load_json(args.dump)
            _print_table(table)
            errors, warnings = check(table)
        elif args.json_in:
            table = load_json(args.json_in)
            errors, warnings = check(table)
        elif args.xlsx:
            table = from_xlsx(args.xlsx, args.sheet, args.default_erase)
            errors, warnings = check(table)
        else:
            parser.print_help()
            return 2
    except (TableError, conv.ConvertError) as err:
        sys.stderr.write("错误: %s\n" % err)
        return 2

    for message in warnings:
        print("警告: %s" % message)
    if errors:
        print("检查未通过:")
        for message in errors:
            print("  - %s" % message)
        return 2

    if args.json_out:
        dump_json(table, args.json_out)
        if not args.quiet:
            print("已生成: %s" % args.json_out)

    if args.bin:
        try:
            crc = cross_check_bin(table, args.bin)
        except (TableError, conv.ConvertError, OSError) as err:
            print("对账失败: %s" % err)
            return 2
        if not args.quiet:
            print("与 %s 一致（partition_crc32=0x%08X）" % (args.bin, crc))

    if not args.quiet and not args.dump:
        _print_table(table)
    return 0


if __name__ == "__main__":
    sys.exit(main())