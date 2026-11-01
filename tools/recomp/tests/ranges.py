"""The values that real games give the hand-written functions' inputs, and
the overrides suite's check of its made-up states against them (README.md,
"Real values").

The record: tools/tests/ranges.sh plays the golden master's sessions on a
shadow build (-DCIV3_SHADOW=ON) with CIV3R_RANGES (civ3/state/value_hash.cpp),
which records at every call of a hand-written function its registers eax,
ecx and edx, its first stack dwords and the globals that overrides.toml has
the tester set for it (`probes` lists them), and at each value hash and
every so many calls, every field of the game's state that the value walk
reaches, by its base (a static object, an element of an array in one, or an
object elsewhere: a unit, a city, a tile, a BLDG record) and its place in it;
`merge` sums the sessions into tools/recomp/data/<release>/ranges.json:

    python -m recomp.tests.ranges probes --game <install> > probes.txt
    python -m recomp.tests.ranges merge --game <install> <session>.json...

An input's record is how many calls had it null, a pointer (an address of
the game's memory or image) or another value, the least and greatest of
those others, up to 16 of them, and what the pointers pointed to, of the
last walk's objects (`units[]+0x0`). A field's is its type, size, place, how
many times the walks saw it, and its least and greatest value (or how often
a pointer was null). Nothing of the game's files is in it: only the values
the sessions' states held.

The check (`check`, at the end of each state of gen_overrides.make_args)
reads what the state writes, after the image's globals, and finds the
values outside the record:
- each argument and global of the function (overrides.toml's args and
  globals): null where the games never had it null, a pointer where they
  never passed one, or another value outside their least and greatest;
- for a pointer argument that the games passed to one kind of object (a
  unit, at one offset), the fields of the object that the state writes, as
  that object's;
- the fields of the game's static objects that the state writes (the game
  object, the scenario with its map, the players, the lists by id, the
  trade network), and of the objects they lead to through the lists by id
  (units, cities, citizens), the map's tiles and the arrays their pointers
  point to.
A field or input that the record has nothing of (a function no session
calls, a field no walk reached) is not checked; the report counts the
functions without a record.

A value outside the record that the game reaches all the same is an edge
case, which the generator that makes it marks with `reached`, with its
reason (README.md, "Reachable states"); the check passes it.

DIFFTEST_RANGES (the tester's --ranges) switches the check: `off` (the
default until the generators keep the record), `report`, which lists what
it finds in the report without failing, and `fail`, which fails the tests
whose states have a value outside the record.
"""

from __future__ import annotations

import argparse
import bisect
import itertools
import json
import os
import struct
import sys

from . import harness

M32 = 0xFFFFFFFF
DATA_DIR = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "data"))
TOML = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "..", "civ3", "overrides.toml"))
MODES = ("off", "report", "fail")
# The stack dwords that the record has of each call (value_hash.cpp's
# stack_args).
STACK_ARGS = 12
# The bases that the walk reaches otherwise than through a pointer field
# named as they are: the lists by id, by the list (a static object, or a
# field of the base's parent) whose slots hold their item bases, and the
# map's tiles, an array of pointers to them.
ID_LISTS = {"units[]": ("unit_list", None), "cities[]": ("city_list", None),
            "cities[].citizen_objects[]": (None, "citizens")}
POINTER_ARRAYS = {"scenario.map.tiles[]": ("map.tiles", "map.tile_count")}
# id_list.h: a list's slots and last, a slot's size and item, and the item
# base in each object.
LIST_SLOTS, LIST_LAST, SLOT_SIZE, SLOT_ITEM, ITEM_BASE = 0x04, 0x10, 8, 4, 0x1C
# The most elements of an array that the check follows.
MOST_ELEMENTS = 4096


def mode() -> str:
    m = os.environ.get("DIFFTEST_RANGES", "off")
    if m not in MODES:
        raise ValueError(f"DIFFTEST_RANGES={m!r}: not one of {', '.join(MODES)}")
    return m


def data_path(release: str) -> str:
    return os.path.join(DATA_DIR, release, "ranges.json")


# ------------------------------------------------------------------ record


def probes(game_dir: str) -> list[str]:
    """CIV3R_RANGES_PROBES's lines: `<function> <global> <address> <size>`
    for each global that overrides.toml has the tester set for a
    hand-written function, as the tester writes it (a dword), but for the
    image's data, which every state has as the image does."""
    from .. import overrides as overrides_toml
    from ..pe import Image
    from ..variants import metadata_for
    img = Image.load(os.path.join(game_dir, "Conquests", "Civ3Conquests.exe"))
    release = metadata_for(img)[0]
    names = overrides_toml.names(TOML, release, img)
    out = []
    for ov in sorted(overrides_toml.load(TOML, release).values(), key=lambda o: o.name):
        if ov.recompiled:
            continue
        for g, kind in ov.globals:
            if kind.partition(":")[0] in ("image", "table", "vtable", "cfltcvt-table", "onexit", "stdio-world"):
                continue
            name, offset = overrides_toml.global_field(TOML, ov.name, g)
            out.append(f"{ov.name} {g} {names.globals[name] + offset:x} 4")
    return out


def inputs(ov) -> list[str | None]:
    """The record's names of an override's args, globals and thread fields
    (gen_overrides.parse_args' order): eax, ecx or edx, s<n> for the n-th
    stack dword, g:<global> (overrides.toml's key), and None for what the
    record has not (the x87's, a 64-bit pair, the thread's)."""
    out: list[str | None] = []
    slot = 0
    for a in ov.args:
        reg, _, kind = a.rpartition("=")
        if reg:
            out.append(reg if reg in ("eax", "ecx", "edx") else None)
            continue
        wide = kind.partition(":")[0] in ("int64", "divisor64", "double")
        out.append(None if wide or slot >= STACK_ARGS else f"s{slot}")
        slot += 2 if wide else 1
    out += [f"g:{g}" for g, _ in ov.globals]
    out += [None for _ in ov.thread]
    return out


def _merge_values(a, b):
    if a is None or b is None:
        return None
    v = sorted(set(a) | set(b))
    return None if len(v) > 16 else v


def _merge_dims(a: list, b: list) -> list:
    out = [list(d) for d in a]
    for k, (stride, count) in enumerate(b):
        if k < len(out):
            out[k][1] = max(out[k][1], count)
        else:
            out.append([stride, count])
    return out


def _merge_range(into: dict, s: dict, count: str):
    """Adds the least, greatest and values of `s` to `into`, both with
    `count` of them."""
    if not s.get(count):
        return
    if not into.get(count):
        for k in ("lo", "hi", "values"):
            into[k] = s.get(k)
    else:
        into["lo"], into["hi"] = min(into["lo"], s["lo"]), max(into["hi"], s["hi"])
        if "values" in s or "values" in into:
            into["values"] = _merge_values(into.get("values"), s.get("values"))
    into[count] = into.get(count, 0) + s[count]


def merge(records: list[dict]) -> dict:
    """The sessions' records as one."""
    out = {"walks": 0, "calls": 0, "sessions": 0, "bases": {}, "functions": {}}
    for r in records:
        out["walks"] += r["walks"]
        out["calls"] += r["calls"]
        out["sessions"] += 1
        for key, b in r["bases"].items():
            o = out["bases"].setdefault(key, {k: v for k, v in b.items() if k not in ("fields", "n")} |
                                        {"n": 0, "fields": {}})
            o["n"] += b["n"]
            o["dims"] = _merge_dims(o["dims"], b["dims"])
            for name, f in b["fields"].items():
                of = o["fields"].setdefault(name, {k: f[k] for k in ("type", "size", "offset")} |
                                            {"dims": [], "n": 0})
                of["dims"] = _merge_dims(of["dims"], f["dims"])
                if f["type"] == "p":
                    of["n"] += f["n"]
                    of["nulls"] = of.get("nulls", 0) + f["nulls"]
                elif f["type"] == "f":
                    if f["n"]:
                        of["lo"] = min(of.get("lo", f["lo"]), f["lo"])
                        of["hi"] = max(of.get("hi", f["hi"]), f["hi"])
                    of["n"] += f["n"]
                    of["nans"] = of.get("nans", 0) + f["nans"]
                else:
                    of["addresses"] = of.get("addresses", 0) + f.get("addresses", 0)
                    _merge_range(of, f, "n")
        for name, fs in r["functions"].items():
            o = out["functions"].setdefault(name, {"calls": 0, "inputs": {}})
            o["calls"] += fs["calls"]
            for input_, s in fs["inputs"].items():
                oi = o["inputs"].setdefault(input_, {"n": 0, "nulls": 0, "pointers": 0})
                for k in ("n", "nulls", "pointers"):
                    oi[k] += s[k]
                _merge_range(oi, s, "scalars")
                oi.setdefault("scalars", 0)
                for where, n in s.get("pointees", {}).items():
                    p = oi.setdefault("pointees", {})
                    p[where] = p.get(where, 0) + n
    return out


# ------------------------------------------------------------------- check


class Memory:
    """The bytes a state writes, the last write of each, by page."""

    def __init__(self, writes: list[tuple[int, bytes]]):
        self.pages: dict[int, tuple[bytearray, bytearray]] = {}
        self.runs: list[tuple[int, int]] = []
        for a, data in writes:
            n = len(data)
            if not n:
                continue
            self.runs.append((a, a + n))
            at = 0
            while at < n:
                p, off = (a + at) >> 12, (a + at) & 0xFFF
                k = min(n - at, 0x1000 - off)
                page = self.pages.get(p)
                if page is None:
                    page = self.pages[p] = (bytearray(0x1000), bytearray(0x1000))
                page[0][off:off + k] = data[at:at + k]
                page[1][off:off + k] = b"\1" * k
                at += k
        # Merged, so that an object's runs are found by bisection.
        merged: list[tuple[int, int]] = []
        for lo, hi in sorted(self.runs):
            if merged and lo <= merged[-1][1]:
                merged[-1] = (merged[-1][0], max(merged[-1][1], hi))
            else:
                merged.append((lo, hi))
        self.runs = merged
        self.starts = [lo for lo, _ in merged]

    def read(self, a: int, n: int) -> bytes | None:
        """The n bytes at a, or None where the state leaves one to the
        driver's fill."""
        p, off = a >> 12, a & 0xFFF
        if off + n <= 0x1000:
            page = self.pages.get(p)
            if page is None or page[1].find(0, off, off + n) >= 0:
                return None
            return bytes(page[0][off:off + n])
        if off + n > 0x1000:
            first = self.read(a, 0x1000 - off)
            rest = self.read(a + 0x1000 - off, n - (0x1000 - off))
            return first + rest if first is not None and rest is not None else None
        page = self.pages.get(p)
        if page is None or page[1].find(0, off, off + n) >= 0:
            return None
        return bytes(page[0][off:off + n])

    def written(self, a: int, n: int) -> bool:
        """Whether the state writes any byte of [a, a + n)."""
        for p in range(a >> 12, ((a + n - 1) >> 12) + 1):
            page = self.pages.get(p)
            if page is None:
                continue
            lo, hi = max(a, p << 12) - (p << 12), min(a + n, (p + 1) << 12) - (p << 12)
            if page[1].find(1, lo, hi) >= 0:
                return True
        return False

    def u32(self, a: int) -> int | None:
        b = self.read(a, 4)
        return None if b is None else struct.unpack("<I", b)[0]


_TESTER = tuple((lo, lo + n) for lo, n in harness.REGIONS + [(harness.BIG, harness.BIG_SIZE),
                                                              (harness.DEEP_STACK, harness.DEEP_STACK_SIZE),
                                                              (harness.CODE_BASE, 0x1000000)])


def tester_pointer(v: int) -> bool:
    """Whether v is an address of the tester's memory: what it gives for a
    pointer."""
    for lo, hi in _TESTER:
        if lo <= v < hi:
            return True
    return False


def signed(v: int, size: int) -> int:
    v &= (1 << 8 * size) - 1
    return v - (1 << 8 * size) if v >> (8 * size - 1) else v


class Record:
    """A release's record (ranges.json), with each base's fields laid out
    for the check: (offset, size, type, label, field) by offset, the fields
    of the elements in place with their own indices, and those of the bases
    in place in it (players[] in players)."""

    def __init__(self, data: dict):
        self.data = data
        self.bases = data["bases"]
        self.functions = data["functions"]
        self._flat: dict[str, tuple[list[int], list[tuple]]] = {}
        self.children: dict[str, list[str]] = {}
        for key, b in self.bases.items():
            if b["kind"] in ("e", "h") and b["parent"]:
                self.children.setdefault(b["parent"], []).append(key)

    def flat(self, key: str) -> tuple[list[int], list[tuple]]:
        if key not in self._flat:
            out = []
            b = self.bases[key]
            for name, f in b["fields"].items():
                if not f["n"] and not f.get("addresses"):
                    continue
                for idx in itertools.product(*(range(c) for _, c in f["dims"])):
                    off = f["offset"] + sum(i * s for i, (s, _) in zip(idx, f["dims"]))
                    out.append((off, f["size"], f["type"], f"{key}|{name}", f))
            for child in self.children.get(key, ()):
                c = self.bases[child]
                if c["kind"] != "e":
                    continue
                _, fields = self.flat(child)
                for idx in itertools.product(*(range(n) for _, n in c["dims"])):
                    at = c["offset"] + sum(i * s for i, (s, _) in zip(idx, c["dims"]))
                    out += [(at + off, size, t, label, f) for off, size, t, label, f in fields]
            out.sort(key=lambda x: x[0])
            self._flat[key] = ([x[0] for x in out], out)
        return self._flat[key]


_records: dict[str, Record | None] = {}


def record(release: str) -> Record | None:
    if release not in _records:
        path = data_path(release)
        _records[release] = None
        if os.path.exists(path):
            with open(path) as f:
                _records[release] = Record(json.load(f))
    return _records[release]


def preload(release: str):
    """Loads the release's record and lays out its bases, before the
    tester's workers fork, so that they share it rather than each making
    its own."""
    rec = record(release)
    if rec is not None:
        for key in rec.bases:
            rec.flat(key)


def reached(st, at: int | str, why: str, size: int = 4):
    """Marks a value of the state as an edge case the game reaches, for the
    reason `why` (a comment of the generator's, said shortly): at an address
    of the state, `size` bytes of it, or an input of the function by its
    record's name (eax, ecx, edx, s<n> for the n-th stack dword, g:<global>)."""
    if not why:
        raise ValueError("an edge case the game reaches says how it reaches it")
    st.reached.append((at, size, why))


def _marked(st, at: int | str, size: int = 4) -> bool:
    for where, n, _ in st.reached:
        if isinstance(where, str) or isinstance(at, str):
            if where == at:
                return True
        elif where < at + size and at < where + n:
            return True
    return False


def _input_finding(rec: dict, v: int) -> str | None:
    """Why the value v of an input is outside its record, or None."""
    v &= M32
    if v == 0 and rec["nulls"]:
        return None
    if v and tester_pointer(v) and rec["pointers"]:
        return None
    if rec.get("scalars") and rec["lo"] <= signed(v, 4) <= rec["hi"]:
        return None
    if v == 0:
        return "null, never in the games"
    if tester_pointer(v) and not rec.get("scalars"):
        return "a pointer, never in the games"
    if tester_pointer(v):
        return f"a pointer, never in the games, whose other values are {rec['lo']}..{rec['hi']}"
    if not rec.get("scalars"):
        return f"{signed(v, 4)}, where the games pass {'pointers' if rec['pointers'] else 'only null'}"
    return f"{signed(v, 4)}, outside {rec['lo']}..{rec['hi']}"


def _field_finding(mem: Memory, a: int, size: int, t: str, f: dict) -> tuple[str, int | float] | None:
    b = mem.read(a, size)
    if b is None:
        return None
    if t == "p":
        v = struct.unpack("<I", b)[0]
        if v == 0 and not f["nulls"]:
            return "null, never in the games", v
        if v and f["nulls"] == f["n"]:
            return "not null, always null in the games", v
        return None
    if t == "f":
        x = struct.unpack("<f" if size == 4 else "<d", b)[0]
        if x != x:
            return (None if f.get("nans") else ("NaN, never in the games", x))
        if not f["n"]:
            return None
        return None if f["lo"] <= x <= f["hi"] else (f"{x!r}, outside {f['lo']!r}..{f['hi']!r}", x)
    v = int.from_bytes(b, "little", signed=t == "i")
    # A number that holds an address (a vtable's) is one of the tester's.
    if size == 4 and v and tester_pointer(v & M32):
        if f.get("addresses"):
            return None
        if not f["n"] or not f["lo"] <= v <= f["hi"]:
            return "an address, never in the games" + (f", whose values are {f['lo']}..{f['hi']}" if f["n"] else ""), v
        return None
    if not f["n"]:
        return f"{v}, where the games have addresses", v
    return None if f["lo"] <= v <= f["hi"] else (f"{v}, outside {f['lo']}..{f['hi']}", v)


def check(st, release: str | None, name: str, inputs: list[str | None], args: list, vals: list,
          start: int, edge: bool) -> list[tuple[str, str, bool]]:
    """The state's values outside the record of the function `name`'s
    inputs (`inputs`: each of `args`' record name, or None for one the
    record has not) and of the game's objects, as (input, why, edge), edge
    for the test's edge states, but for those `reached` marks: the first
    of each input or field (of every player's, say), which is what the
    report counts, as the states are kept until their test's are all made.
    Its writes from `start` on are the state's own, after the image's
    globals."""
    rec = record(release) if release else None
    if rec is None:
        return []
    out: dict[str, str] = {}
    mem = Memory(st.writes[start:])
    fs = rec.functions.get(name)
    checked: set[tuple[str, int]] = set()

    def fields_of(base: str, at: int, label: str = ""):
        """The fields of the object of `base` at the tester's address `at`
        that the state writes, but for those marked."""
        if (base, at) in checked or base not in rec.bases:
            return
        checked.add((base, at))
        offs, fields = rec.flat(base)
        size = rec.bases[base]["size"]
        if not mem.written(at, size):
            return
        first = max(0, bisect.bisect_right(mem.starts, at) - 1)
        for lo, hi in itertools.islice(mem.runs, first, None):
            if lo >= at + size:
                break
            if hi <= at:
                continue
            k = bisect.bisect_left(offs, max(lo, at) - at)
            while k < len(fields) and at + fields[k][0] < min(hi, at + size):
                off, n, t, flabel, f = fields[k]
                k += 1
                if label + flabel in out:
                    continue
                found = _field_finding(mem, at + off, n, t, f)
                if found and not _marked(st, at + off, n):
                    out[label + flabel] = found[0]

    if fs is not None:
        for where, (_, k), v in zip(inputs, args, vals):
            if where is None or not isinstance(v, int) or k.base in ("int64", "divisor64", "double"):
                continue
            ri = fs["inputs"].get(where)
            if ri is None:
                continue
            why = _input_finding(ri, v)
            if why and not _marked(st, where):
                out.setdefault(f"{where} {k.text}", why)
            # The object a pointer points to, where the games' pointers all
            # point to one kind, at one offset.
            pointees = ri.get("pointees", {})
            if v and tester_pointer(v) and pointees:
                (top, n), total = max(pointees.items(), key=lambda x: x[1]), sum(pointees.values())
                base, _, off = top.rpartition("+")
                if n == total:
                    fields_of(base, (v - int(off, 16)) & M32, f"{where}->")
    # The static objects, and what they lead to.
    addrs: dict[str, list[int]] = {}

    def objects(key: str) -> list[int]:
        """The tester's objects of the base `key` that the state has."""
        if key in addrs:
            return addrs[key]
        addrs[key] = []
        b = rec.bases[key]
        found: list[int] = []
        if b["kind"] == "r":
            if harness.IMAGE_BASE <= b["addr"] < harness.IMAGE_BASE + harness.ABS_SIZE:
                found = [harness.game_place(b["addr"])]
        elif b["kind"] == "h" and key in ID_LISTS:
            static, field = ID_LISTS[key]
            if static is not None:
                lists = [harness.game_place(rec.bases[static]["addr"])] if static in rec.bases else []
            else:
                pf = rec.bases[b["parent"]]["fields"].get(field + ".slots")
                lists = [o + pf["offset"] - LIST_SLOTS for o in objects(b["parent"])] if pf else []
            for lst in lists:
                slots, last = mem.u32(lst + LIST_SLOTS), mem.u32(lst + LIST_LAST)
                if not slots or last is None:
                    continue
                for i in range(min(signed(last, 4) + 1, MOST_ELEMENTS)):
                    item = mem.u32(slots + SLOT_SIZE * i + SLOT_ITEM)
                    if item:
                        found.append((item - ITEM_BASE) & M32)
        elif b["kind"] == "h" and key in POINTER_ARRAYS:
            ptr, count = POINTER_ARRAYS[key]
            parent = rec.bases[b["parent"]]["fields"]
            for o in objects(b["parent"]):
                tiles = mem.u32(o + parent[ptr]["offset"]) if ptr in parent else None
                n = mem.u32(o + parent[count]["offset"]) if count in parent else None
                if tiles and n is not None:
                    for i in range(min(n, MOST_ELEMENTS)):
                        t = mem.u32(tiles + 4 * i)
                        if t:
                            found.append(t)
        elif b["kind"] == "h" and b["parent"] in rec.bases and key.endswith("[]"):
            # An array that a field of its parent points to, as far as the
            # state writes it.
            name = key[len(b["parent"]) + 1:-2]
            pf = rec.bases[b["parent"]]["fields"].get(name)
            if pf and pf["type"] == "p" and b["size"]:
                for o in objects(b["parent"]):
                    first = mem.u32(o + pf["offset"])
                    for i in range(MOST_ELEMENTS if first else 0):
                        if not mem.written(first + i * b["size"], b["size"]):
                            break
                        found.append(first + i * b["size"])
        addrs[key] = found
        return found

    for key, b in rec.bases.items():
        if b["kind"] in ("r", "h"):
            for at in objects(key):
                fields_of(key, at)
    # objects calls itself, a cycle through its closure that would keep the
    # state's memory until the collector, which counts objects, not bytes.
    del objects, fields_of
    return [(sys.intern(i), sys.intern(why), edge) for i, why in out.items()]


# ------------------------------------------------------------------- report


def read_findings(directory: str) -> tuple[dict[str, int], dict[tuple[str, str], list]]:
    """What the spec processes found (harness.Build.write_spec, a line per
    state and input: test, state, whether an edge state, input, why, group;
    the why only on the first line of an input in a file), summed as they
    are read, as a full run's are tens of millions: the states by group,
    and by group and input the random and edge states and the first why."""
    states: dict[str, int] = {}
    inputs: dict[tuple[str, str], list] = {}
    if not os.path.isdir(directory):
        return states, inputs
    for n in sorted(os.listdir(directory)):
        last = None
        with open(os.path.join(directory, n)) as f:
            for line in f:
                tid, state, edge, input_, why, group = line.rstrip("\n").split("\t")
                if (tid, state) != last:
                    last = (tid, state)
                    states[group] = states.get(group, 0) + 1
                e = inputs.get((group, input_))
                if e is None:
                    e = inputs[(group, input_)] = [0, 0, why]
                e[1 if edge == "1" else 0] += 1
                if not e[2]:
                    e[2] = why
    return states, inputs


def report_lines(tests, findings: tuple, release: str) -> tuple[list[str], list[str], dict[str, int]]:
    """The summary's lines, the report's, and the states outside the record
    by group."""
    rec = record(release)
    counts, by_input = findings
    unrecorded = sorted({t.group for t in tests if t.suite == "overrides" and t.group.startswith("override ")
                         and rec is not None and t.group.removeprefix("override ") not in rec.functions})
    summary = [f"overrides states with values outside the real games' (ranges.py, {mode()}): "
               f"{sum(counts.values())} in {len(counts)} groups; functions no session calls: {len(unrecorded)}"
               + ("" if rec is not None else f" (no record for {release})")]
    lines = ["## overrides states with values outside the real games' (ranges.py): by group and input, "
             "the random and edge states with a value outside, and the first one's reason"]
    of_group: dict[str, list] = {}
    for (g, input_), e in by_input.items():
        of_group.setdefault(g, []).append((input_, e))
    for g in sorted(counts, key=lambda g: (-counts[g], g)):
        lines.append(f"  {counts[g]:6} states  {g}")
        for input_, (random_, edges, why) in sorted(of_group.get(g, ()), key=lambda x: (-x[1][0] - x[1][1], x[0])):
            lines.append(f"      {random_:6} random {edges:6} edge  {input_}: {why}")
    if unrecorded:
        lines += ["", "## overrides functions that no session of the record calls (not checked)"]
        lines += [f"  {g}" for g in unrecorded]
    return summary, lines, counts


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(prog="python -m recomp.tests.ranges", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("probes", help="print CIV3R_RANGES_PROBES's lines")
    p.add_argument("--game", required=True)
    m = sub.add_parser("merge", help="merge the sessions' records into the release's ranges.json")
    m.add_argument("--game", required=True)
    m.add_argument("--out", help="the merged record (default: tools/recomp/data/<release>/ranges.json)")
    m.add_argument("sessions", nargs="+")
    args = ap.parse_args(argv)
    if args.cmd == "probes":
        print("\n".join(probes(args.game)))
        return 0
    from ..pe import Image
    from ..variants import metadata_for

    release = metadata_for(Image.load(os.path.join(args.game, "Conquests", "Civ3Conquests.exe")))[0]
    records = []
    for path in args.sessions:
        with open(path) as f:
            records.append(json.load(f))
    out = merge(records)
    out = {"generated": "tools/tests/ranges.sh (tools/recomp/tests/ranges.py): the golden master's sessions' "
                        "values of the hand-written functions' inputs", "release": release} | out
    path = args.out or data_path(release)
    with open(path, "w") as f:
        json.dump(out, f, indent=None, separators=(",", ":"), sort_keys=True)
        f.write("\n")
    print(f"{path}: {out['sessions']} sessions, {out['walks']} walks, {out['calls']} calls, "
          f"{len(out['functions'])} functions, {len(out['bases'])} bases", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
