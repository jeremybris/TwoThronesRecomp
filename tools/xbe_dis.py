#!/usr/bin/env python3
"""Disassemble a range of an XBE by virtual address, naming known symbols and kernel imports.

usage: xbe_dis.py <default.xbe> <start_va> [count=40] [--toml config/game.toml]
       start_va may be prefixed with '~' to start a little before it and resync.
"""
import os
import re
import struct
import sys

import capstone

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from xbe_info import Xbe  # noqa: E402


def load_names(path):
    names = {}
    if not path or not os.path.exists(path):
        return names
    for line in open(path):
        m = re.match(r"\s*([A-Za-z_][\w]*)\s*=\s*(0x[0-9A-Fa-f]+)\s*$", line)
        if m and int(m.group(2), 16) > 0x10000:
            names[int(m.group(2), 16)] = m.group(1)
    return names


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    toml = sys.argv[sys.argv.index("--toml") + 1] if "--toml" in sys.argv else "config/game.toml"
    if "--toml" in sys.argv:
        args.remove(toml)
    xbe = Xbe(open(args[0], "rb").read())
    near = args[1].startswith("~")
    start = int(args[1].lstrip("~"), 16)
    count = int(args[2]) if len(args) > 2 else 40
    names = load_names(toml)
    for imp in xbe.kernel_imports():
        names[imp["slot_va"]] = "[krnl]" + imp["name"]
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)

    def code(va, size):
        off = xbe.va2off(va)
        return xbe.d[off:off + size]

    if near:
        # try start offsets before the target until a decode lands exactly on it
        for back in range(48, 0, -1):
            insns = list(md.disasm(code(start - back, back + 16), start - back))
            if any(i.address == start for i in insns):
                start -= back
                count += len([i for i in insns if i.address < start + back])
                break
    n = 0
    for i in md.disasm(code(start, count * 16), start):
        note = ""
        for m in re.finditer(r"0x([0-9a-f]+)", i.op_str):
            v = int(m.group(1), 16)
            if v in names:
                note = "  ; " + names[v]
        print(f"{i.address:08X}  {i.bytes.hex():<20} {i.mnemonic} {i.op_str}{note}")
        n += 1
        if n >= count:
            break


if __name__ == "__main__":
    main()
