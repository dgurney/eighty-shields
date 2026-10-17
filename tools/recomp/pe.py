"""Minimal PE32 image model for the recompiler.

The image is mapped exactly as the Windows loader would place it at its
preferred base, so addresses seen by the translator are the addresses the
original code uses at runtime.
"""

from __future__ import annotations

import hashlib
import struct
from dataclasses import dataclass, field

import pefile


def fnv1a64(data: bytes) -> int:
    h = 0xCBF29CE484222325
    for b in data:
        h = ((h ^ b) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


@dataclass
class Section:
    name: str
    va: int
    vsize: int
    raw_size: int
    executable: bool
    writable: bool

    @property
    def end(self) -> int:
        return self.va + self.vsize


@dataclass
class Import:
    dll: str
    name: str  # symbol name, or "#<ordinal>"
    iat: int  # VA of the IAT slot


@dataclass
class Image:
    path: str
    md5: str
    file_size: int
    fnv1a: int
    base: int
    size: int
    entry: int
    is_dll: bool
    mem: bytearray
    sections: list[Section]
    imports: list[Import]
    exports: dict[str, int]
    relocs: list[int] = field(default_factory=list)  # VAs of HIGHLOW fixups

    @classmethod
    def load(cls, path: str) -> "Image":
        raw = open(path, "rb").read()
        pe = pefile.PE(data=raw, fast_load=False)
        opt = pe.OPTIONAL_HEADER
        base = opt.ImageBase
        size = opt.SizeOfImage
        mem = bytearray(size)
        mem[: opt.SizeOfHeaders] = raw[: opt.SizeOfHeaders]
        sections = []
        for s in pe.sections:
            name = s.Name.rstrip(b"\0").decode("latin-1")
            data = s.get_data()[: s.Misc_VirtualSize or s.SizeOfRawData]
            mem[s.VirtualAddress : s.VirtualAddress + len(data)] = data
            sections.append(
                Section(
                    name=name,
                    va=base + s.VirtualAddress,
                    vsize=max(s.Misc_VirtualSize, s.SizeOfRawData),
                    raw_size=s.SizeOfRawData,
                    executable=bool(s.Characteristics & 0x20000000),
                    writable=bool(s.Characteristics & 0x80000000),
                )
            )

        imports = []
        for entry in getattr(pe, "DIRECTORY_ENTRY_IMPORT", []):
            dll = entry.dll.decode("latin-1")
            for imp in entry.imports:
                name = imp.name.decode("latin-1") if imp.name else f"#{imp.ordinal}"
                imports.append(Import(dll=dll, name=name, iat=imp.address))

        exports = {}
        if hasattr(pe, "DIRECTORY_ENTRY_EXPORT"):
            for sym in pe.DIRECTORY_ENTRY_EXPORT.symbols:
                name = sym.name.decode("latin-1") if sym.name else f"#{sym.ordinal}"
                exports[name] = base + sym.address

        relocs = []
        for block in getattr(pe, "DIRECTORY_ENTRY_BASERELOC", []):
            for e in block.entries:
                if e.type == 3:  # IMAGE_REL_BASED_HIGHLOW
                    relocs.append(base + e.rva)

        return cls(
            path=path,
            md5=hashlib.md5(raw).hexdigest(),
            file_size=len(raw),
            fnv1a=fnv1a64(raw),
            base=base,
            size=size,
            entry=base + opt.AddressOfEntryPoint,
            is_dll=bool(pe.FILE_HEADER.Characteristics & 0x2000),
            mem=mem,
            sections=sections,
            imports=imports,
            exports=exports,
            relocs=sorted(relocs),
        )

    # -- queries ---------------------------------------------------------

    def contains(self, va: int) -> bool:
        return self.base <= va < self.base + self.size

    def section_of(self, va: int) -> Section | None:
        for s in self.sections:
            if s.va <= va < s.end:
                return s
        return None

    def is_code(self, va: int) -> bool:
        s = self.section_of(va)
        return s is not None and s.executable

    def read(self, va: int, n: int) -> bytes:
        off = va - self.base
        return bytes(self.mem[off : off + n])

    def u32(self, va: int) -> int:
        return struct.unpack_from("<I", self.mem, va - self.base)[0]

    def code_sections(self) -> list[Section]:
        return [s for s in self.sections if s.executable]

    def data_sections(self) -> list[Section]:
        """Sections that may hold code pointers: not code, relocations or
        resources (resource text like UTF-16 "AB" can look like a .text
        address)."""
        return [s for s in self.sections if not s.executable and s.name not in (".reloc", ".rsrc")]
