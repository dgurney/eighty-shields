"""ranges.json in the Rust tester's format, ranges.bin: tests/ranges.py writes
both, whose values are the same (`text` of each, and ranges-print of the
Rust tester's crate gen-checks, give the same lines). Its description is in
that crate's src/record.rs.

    python ranges_pack.py <ranges.json> <ranges.bin>
    python ranges_pack.py --text <ranges.json>
"""

from __future__ import annotations

import json
import struct
import sys

MAGIC = b"CIV3RNG1"
FIELD_KEYS = {"type", "size", "offset", "n", "dims", "addresses", "nulls", "nans", "lo", "hi", "values"}
BASE_KEYS = {"addr", "dims", "fields", "kind", "n", "offset", "parent", "size"}
INPUT_KEYS = {"n", "nulls", "pointers", "scalars", "lo", "hi", "values", "pointees"}
TOP_KEYS = {"generated", "walks", "calls", "sessions", "bases", "functions"}


class Writer:
    def __init__(self):
        self.body = bytearray()
        self.index: dict[str, int] = {}
        self.strings: list[str] = []

    def u(self, v: int):
        if type(v) is not int or v < 0:
            raise ValueError(f"not a count: {v!r}")
        while v >= 0x80:
            self.body.append(v & 0x7F | 0x80)
            v >>= 7
        self.body.append(v)

    def s(self, v: int):
        if type(v) is not int or not -(1 << 63) <= v < 1 << 63:
            raise ValueError(f"not a 64-bit int: {v!r}")
        self.u((v << 1 ^ v >> 63) & 0xFFFFFFFFFFFFFFFF)

    def str(self, v: str):
        k = self.index.get(v)
        if k is None:
            k = self.index[v] = len(self.strings)
            self.strings.append(v)
        self.u(k)

    def number(self, v):
        """An int, or a float by its bits: flags tell them apart."""
        if type(v) is float:
            self.body += struct.pack("<d", v)
        else:
            self.s(v)

    def dims(self, dims: list):
        self.u(len(dims))
        for stride, count in dims:
            self.s(stride)
            self.s(count)

    def values(self, v: list | None):
        """None as 0, n values as n + 1."""
        self.u(0 if v is None else len(v) + 1)
        for x in v or ():
            self.s(x)


def _known(what: str, d: dict, keys: set):
    if set(d) - keys:
        raise ValueError(f"{what}: keys the format has not: {sorted(set(d) - keys)}")


def pack(record: dict) -> bytes:
    """The record's bytes (src/record.rs of the crate gen-checks)."""
    _known("the record", record, TOP_KEYS)
    w = Writer()
    w.str(record["generated"])
    w.u(record["walks"])
    w.u(record["calls"])
    w.u(record["sessions"])
    w.u(len(record["bases"]))
    for key, b in record["bases"].items():
        _known(key, b, BASE_KEYS)
        w.str(key)
        w.str(b["parent"])
        w.body.append(ord(b["kind"]))
        w.s(b["addr"])
        w.u(b["n"])
        w.s(b["offset"])
        w.s(b["size"])
        w.dims(b["dims"])
        w.u(len(b["fields"]))
        for name, f in b["fields"].items():
            _known(f"{key}|{name}", f, FIELD_KEYS)
            w.str(name)
            w.body.append(ord(f["type"]))
            w.s(f["size"])
            w.s(f["offset"])
            w.u(f["n"])
            w.dims(f["dims"])
            flags = sum(1 << k for k, name_ in enumerate(("addresses", "nulls", "nans", "lo", "hi", "values"))
                        if name_ in f)
            flags |= (type(f.get("lo")) is float) << 6 | (type(f.get("hi")) is float) << 7
            w.body.append(flags)
            for k in ("addresses", "nulls", "nans"):
                if k in f:
                    w.u(f[k])
            for k in ("lo", "hi"):
                if k in f:
                    w.number(f[k])
            if "values" in f:
                w.values(f["values"])
    w.u(len(record["functions"]))
    for name, fs in record["functions"].items():
        _known(name, fs, {"calls", "inputs"})
        w.str(name)
        w.u(fs["calls"])
        w.u(len(fs["inputs"]))
        for input_, r in fs["inputs"].items():
            _known(f"{name} {input_}", r, INPUT_KEYS)
            w.str(input_)
            for k in ("n", "nulls", "pointers", "scalars"):
                w.u(r[k])
            w.body.append(sum(1 << k for k, name_ in enumerate(("lo", "hi", "values", "pointees")) if name_ in r))
            for k in ("lo", "hi"):
                if k in r:
                    w.s(r[k])
            if "values" in r:
                w.values(r["values"])
            if "pointees" in r:
                w.u(len(r["pointees"]))
                for where, n in r["pointees"].items():
                    w.str(where)
                    w.u(n)
    head = Writer()
    head.u(len(w.strings))
    for s in w.strings:
        b = s.encode()
        head.u(len(b))
        head.body += b
    return MAGIC + bytes(head.body) + bytes(w.body)


def write(json_path: str, bin_path: str):
    with open(json_path) as f:
        record = json.load(f)
    with open(bin_path, "wb") as f:
        f.write(pack(record))


def _number(v) -> str:
    return f"f{struct.unpack('<Q', struct.pack('<d', v))[0]:016x}" if type(v) is float else str(v)


def _optional(d: dict, keys) -> str:
    return "".join(f" {k}={_number(d[k])}" for k in keys if k in d)


def _values(d: dict) -> str:
    if "values" not in d:
        return ""
    v = d["values"]
    return " values=null" if v is None else " values=[" + ",".join(str(x) for x in v) + "]"


def _dims(dims: list) -> str:
    return "[" + ",".join(f"{a}:{b}" for a, b in dims) + "]"


def text(record: dict) -> list[str]:
    """Every value of the record, one line for each base, field, function and
    input, in the file's order, as ranges-print prints them."""
    out = [f"generated {record['generated']}",
           f"walks {record['walks']} calls {record['calls']} sessions {record['sessions']}"]
    for key, b in record["bases"].items():
        out.append(f"base {key} parent={b['parent']} kind={b['kind']} addr={b['addr']} n={b['n']} "
                   f"offset={b['offset']} size={b['size']} dims={_dims(b['dims'])}")
        for name, f in b["fields"].items():
            out.append(f"field {key}|{name} type={f['type']} size={f['size']} offset={f['offset']} n={f['n']} "
                       f"dims={_dims(f['dims'])}" + _optional(f, ("addresses", "nulls", "nans", "lo", "hi")) +
                       _values(f))
    for name, fs in record["functions"].items():
        out.append(f"function {name} calls={fs['calls']}")
        for input_, r in fs["inputs"].items():
            pointees = ""
            if "pointees" in r:
                pointees = " pointees=[" + ",".join(f"{k}={n}" for k, n in r["pointees"].items()) + "]"
            out.append(f"input {name} {input_} n={r['n']} nulls={r['nulls']} pointers={r['pointers']} "
                       f"scalars={r['scalars']}" + _optional(r, ("lo", "hi")) + _values(r) + pointees)
    return out


def main(argv: list[str]) -> int:
    if len(argv) == 2 and argv[0] == "--text":
        with open(argv[1]) as f:
            print("\n".join(text(json.load(f))))
        return 0
    if len(argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    write(argv[0], argv[1])
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
