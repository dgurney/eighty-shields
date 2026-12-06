#!/usr/bin/env python3
"""Prints the constant tables of the Bink 1 video decoder as Rust consts.

Usage: tools/re/bink_tables_video.py <path to binkw32.dll>

Its output, followed by tools/re/bink_tables_audio.py's, is
platform/movie/src/bink/tables.rs.

Every table is read from the bytes of the DLL (the 2006 build shipped with
Civilization III Complete, 357939 bytes, image base 0x30000000). Nothing is
typed in by hand. The virtual address of each table is in its comment.
"""
import struct
import sys

# (virtual address, size, file offset) of the sections the tables live in.
SECTIONS = [
    (0x30047000, 0x6D37, 0x36600),  # .rdata
    (0x30054000, 0xFDE0, 0x40000),  # BINKDATA
]


def main():
    data = open(sys.argv[1], "rb").read()

    def read(va, size):
        for start, length, offset in SECTIONS:
            if start <= va and va + size <= start + length:
                return data[offset + va - start : offset + va - start + size]
        raise SystemExit(f"address {va:#x} is outside the known sections")

    def rows(values, per_row, indent="\t"):
        out = []
        for i in range(0, len(values), per_row):
            out.append(indent + ", ".join(str(v) for v in values[i : i + per_row]) + ",")
        return "\n".join(out)

    # --- Huffman trees -----------------------------------------------------
    # 0x30047b98: 16 bytes, the longest code length of each tree.
    # 0x30063da0: 16 pointers to lookup tables of 1 << longest entries. An
    # entry is (code length << 4) | leaf index, indexed by the next `longest`
    # bits of the stream (first bit read in bit 0). Converted here to one
    # (code, length) pair per leaf; the code is given with its first bit in
    # bit 0.
    longest = list(read(0x30047B98, 16))
    pointers = struct.unpack("<16I", read(0x30063DA0, 64))
    lengths, codes = [], []
    for tree in range(16):
        table = read(pointers[tree], 1 << longest[tree])
        tree_lengths, tree_codes = [None] * 16, [None] * 16
        for index, entry in enumerate(table):
            length, leaf = entry >> 4, entry & 15
            code = index & ((1 << length) - 1)
            if tree_lengths[leaf] is None:
                tree_lengths[leaf], tree_codes[leaf] = length, code
            assert (tree_lengths[leaf], tree_codes[leaf]) == (length, code)
        assert None not in tree_lengths
        assert sum(1 << (longest[tree] - n) for n in tree_lengths) == 1 << longest[tree]
        lengths.append(tree_lengths)
        codes.append(tree_codes)
    print("// Code length in bits of each leaf of the 16 fixed Huffman trees.")
    print("// DLL: lookup tables via the pointers at 0x30063da0, longest lengths at 0x30047b98.")
    print("pub const TREE_LENGTHS: [[u8; 16]; 16] = [")
    for tree in lengths:
        print("\t[" + ", ".join(str(v) for v in tree) + "],")
    print("];\n")
    print("// Code of each leaf; the first bit read from the stream is bit 0.")
    print("// DLL: same lookup tables as TREE_LENGTHS.")
    print("pub const TREE_CODES: [[u8; 16]; 16] = [")
    for tree in codes:
        print("\t[" + ", ".join(f"{v:#04x}" for v in tree) + "],")
    print("];\n")

    # --- Block-type run lengths ---------------------------------------------
    print("// Run lengths of block-type symbols 12..=15. DLL: 0x30047ba8.")
    print("pub const TYPE_RUN_LENGTHS: [u8; 4] = [" + ", ".join(str(v) for v in read(0x30047BA8, 4)) + "];\n")

    # --- Coefficient scan ---------------------------------------------------
    scan = list(read(0x3004BE40, 64))
    assert sorted(scan) == list(range(64))
    print("// Position in the 8x8 block (row * 8 + column) of the coefficient or")
    print("// residue with each coding index. DLL: 0x3004be40.")
    print("pub const SCAN: [u8; 64] = [\n" + rows(scan, 16) + "\n];\n")

    # --- Run-fill patterns --------------------------------------------------
    print("// The 16 pixel orders of run-fill blocks (row * 8 + column). DLL: 0x3004be88.")
    print("pub const RUN_PATTERNS: [[u8; 64]; 16] = [")
    for pattern in range(16):
        values = list(read(0x3004BE88 + 64 * pattern, 64))
        assert sorted(values) == list(range(64))
        print("\t[\n" + rows(values, 16, "\t\t") + "\n\t],")
    print("];\n")

    # --- Dequantisation -----------------------------------------------------
    for name, va, kind in (("INTRA_QUANT", 0x30047DC0, "intra"), ("INTER_QUANT", 0x30049E00, "inter")):
        print(f"// Dequantisation multipliers of {kind} DCT blocks: 16 quantisers of 64")
        print("// multipliers indexed by block position (row * 8 + column). The IDCT's")
        print(f"// per-coefficient scale factors are already folded in. DLL: {va:#x}.")
        print(f"pub const {name}: [[i32; 64]; 16] = [")
        for quantiser in range(16):
            values = struct.unpack("<64i", read(va + 256 * quantiser, 256))
            print("\t[\n" + rows(values, 8, "\t\t") + "\n\t],")
        print("];\n")


if __name__ == "__main__":
    main()
