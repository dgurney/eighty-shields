"""Expose the source address maps to C++ until the guest backing is retired."""

from pathlib import Path
import sys
import tomllib


def write(path, lines):
    text = "\n".join(lines) + "\n"
    if not path.exists() or path.read_text() != text:
        path.write_text(text)


def layout_checks(globals_):
    lines = ["#include <cstddef>", "#include <utility>"]
    containers = {n: g for n, g in globals_.items() if "container" in g}
    for name, g in globals_.items():
        addr, size = g["address"], g.get("size", 4)
        enclosing = (c for n, c in containers.items() if n != name and
                     c["address"] <= addr and addr + size <= c["address"] + c["size"])
        parent = min(enclosing, key=lambda c: c["size"], default=None)
        if parent is None or not isinstance(layout := parent["container"], dict):
            continue
        field = name.removeprefix(layout.get("prefix", ""))
        ty = layout["type"]
        lines.extend([f'#include "{layout["header"]}"',
                      f'static_assert(offsetof({ty}, {field}) == {addr - parent["address"]:#x});',
                      f'static_assert(sizeof(std::declval<{ty}&>().{field}) == {size:#x});'])
    return lines


def interfaces(module, root, out):
    with (root / module / "overrides.toml").open("rb") as f:
        functions = tomllib.load(f)
    globals_ = functions.pop("globals")
    aliases = functions.pop("imports")
    slots = {}
    imports, thunks = [], []
    for line in (root / "src/bindings" / f"{module}-imports.txt").read_text().splitlines():
        if line.startswith("#"):
            continue
        dll, symbol, address, *entry = line.split()
        slots.setdefault((dll.lower().removesuffix(".dll"), symbol), address)
        if entry:
            thunks.append(f"IMPORT_ENTRY({len(imports)}, {entry[0]})")
        imports.append(f'{{"{dll}", "{symbol}", {address}}},')

    names = ["#pragma once", "#include <cstdint>"]
    if module == "civ3":
        names.append('#include "civ3_waits.h"')
    addresses = {k: hex(v["address"]) for k, v in globals_.items()}
    entries = {k: hex(v["address"]) for k, v in functions.items()}
    named_imports = {}
    for dll, symbols in aliases.items():
        for symbol in symbols:
            name, alias = (symbol, symbol) if isinstance(symbol, str) else (symbol["name"], symbol["as"])
            named_imports[alias] = slots[dll.lower().removesuffix(".dll"), name]
    for namespace, values in [("globals", addresses), ("entries", entries), ("imports", named_imports)]:
        names.append(f"namespace {module}::{namespace} {{")
        names.extend(f"inline constexpr uint32_t {name} = {addr};" for name, addr in values.items())
        names.append("}")
    names.extend([f"namespace {module}::tables {{",
                  "struct Expected { const char* name; uint32_t addr; bool is_vbtable; };",
                  "inline constexpr Expected expected[] = {"])
    for name, addr in addresses.items():
        if "vtable" in name or "vbtable" in name:
            vb = "true" if "vbtable" in name else "false"
            names.append(f'{{"{name}", {addr}, {vb}}},')
    names.extend(["};", "inline constexpr uint32_t count = sizeof(expected) / sizeof(Expected);", "}"])
    out.mkdir(parents=True, exist_ok=True)
    write(out / f"{module}_names.h", names)
    write(out / f"{module}_imports.inc", imports)
    write(out / f"{module}_thunks.inc", thunks)
    write(out / f"{module}_entries.inc", [f"ENTRY({k}, {entries[k]})" for k, v in functions.items()
                                          if not v.get("recompiled")])
    write(out / f"{module}_funcs.h", ["#pragma once", '#include "rc/guest.h"',
                                      f"extern const rc::ModuleDesc {module}_module;",
                                      f"#define ENTRY(name, addr) void {module}_##name(rc::Cpu&);",
                                      f'#include "{module}_entries.inc"', "#undef ENTRY"])
    write(out / f"{module}_layout_ties.h", layout_checks(globals_))


if __name__ == "__main__":
    interfaces(sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3]))
