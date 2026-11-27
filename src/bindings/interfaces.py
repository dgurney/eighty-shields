"""Expose source symbol identities and the expected class tables to C++."""

from pathlib import Path
import sys
import tomllib


def write(path, lines):
    text = "\n".join(lines) + "\n"
    if not path.exists() or path.read_text() != text:
        path.write_text(text)


def interfaces(module, root, out):
    with (root / module / "overrides.toml").open("rb") as f:
        functions = tomllib.load(f)
    globals_ = functions.pop("globals")
    functions.pop("imports")
    names = ["#pragma once", "#include <cstdint>"]
    if module == "civ3":
        names.append('#include "civ3_waits.h"')
    addresses = {k: hex(v["address"]) for k, v in globals_.items()}
    entries = {k: hex(v["address"]) for k, v in functions.items()}
    for namespace, values in [("globals", addresses), ("entries", entries)]:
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
if __name__ == "__main__":
    interfaces(sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3]))
