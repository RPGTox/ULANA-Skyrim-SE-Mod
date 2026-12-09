"""Address Library (AE, format 2) lookup + disassembly, to check hook sites against the installed game.

Usage: python tools/addrlib.py <versionlib-*.bin> <SkyrimSE.exe> <id> [<id> ...] [--len N]
Prints each id's RVA and disassembles N bytes from it (needs capstone + pefile).
Development tool only; not shipped.
"""
import struct
import sys


def load(path):
    with open(path, "rb") as f:
        b = f.read()
    pos = 0

    def rd(fmt):
        nonlocal pos
        v = struct.unpack_from(fmt, b, pos)
        pos += struct.calcsize(fmt)
        return v[0]

    fmt = rd("<i")
    if fmt != 2:
        raise SystemExit(f"unsupported address library format {fmt}")
    for _ in range(4):
        rd("<i")
    name_len = rd("<i")
    pos += name_len
    ptr_size = rd("<i")
    count = rd("<i")
    table = {}
    pvid = 0
    poff = 0
    for _ in range(count):
        t = rd("<B")
        lo, hi = t & 0xF, t >> 4
        if lo == 0: q1 = rd("<Q")
        elif lo == 1: q1 = pvid + 1
        elif lo == 2: q1 = pvid + rd("<B")
        elif lo == 3: q1 = pvid - rd("<B")
        elif lo == 4: q1 = pvid + rd("<H")
        elif lo == 5: q1 = pvid - rd("<H")
        elif lo == 6: q1 = rd("<H")
        elif lo == 7: q1 = rd("<I")
        else: raise SystemExit("bad id encoding")
        tpoff = poff // ptr_size if hi & 8 else poff
        h = hi & 7
        if h == 0: q2 = rd("<Q")
        elif h == 1: q2 = tpoff + 1
        elif h == 2: q2 = tpoff + rd("<B")
        elif h == 3: q2 = tpoff - rd("<B")
        elif h == 4: q2 = tpoff + rd("<H")
        elif h == 5: q2 = tpoff - rd("<H")
        elif h == 6: q2 = rd("<H")
        elif h == 7: q2 = rd("<I")
        if hi & 8:
            q2 *= ptr_size
        table[q1] = q2
        pvid, poff = q1, q2
    return table


def main():
    args = sys.argv[1:]
    n = 0x100
    if "--len" in args:
        i = args.index("--len")
        n = int(args[i + 1], 0)
        del args[i:i + 2]
    lib, exe, ids = args[0], args[1], [int(x, 0) for x in args[2:]]
    table = load(lib)
    import capstone
    import pefile
    pe = pefile.PE(exe, fast_load=True)
    base = pe.OPTIONAL_HEADER.ImageBase
    rev = {v: k for k, v in table.items()}
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    for i in ids:
        rva = table.get(i)
        if rva is None:
            print(f"id {i}: not found")
            continue
        print(f"== id {i}: rva 0x{rva:X}")
        code = pe.get_data(rva, n)
        for ins in md.disasm(code, base + rva):
            note = ""
            if ins.mnemonic in ("call", "jmp") and ins.op_str.startswith("0x"):
                t = int(ins.op_str, 16) - base
                if t in rev:
                    note = f"   ; id {rev[t]}"
            print(f"  +0x{ins.address - base - rva:03X}  {ins.mnemonic} {ins.op_str}{note}")


if __name__ == "__main__":
    main()
