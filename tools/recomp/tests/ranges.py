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
`merge` sums the sessions into tools/recomp/data/ranges.json:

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
functions without a record. A field of a scenario's record (a GOVT
record's, `scenario.governments[]`) also passes inside what the install's
own scenario files hold of it (real_biq): the game that loads one holds
those values, which the sessions, all of the default rules, never had.

A value outside the record that the game reaches all the same is an edge
case, which the generator that makes it marks with `reached`, with its
reason (README.md, "Reachable states"); the check passes it.

The check is part of every run of the overrides suite: it fails the tests
whose states have a value outside the record that neither a limit nor a
`reached` mark allows.
"""

from __future__ import annotations

import argparse
import bisect
import heapq
import itertools
import json
import os
import struct
import sys
import cython
from array import array

if cython.compiled:
    from cython.cimports.cpython.bytes import PyBytes_AS_STRING
    from cython.cimports.cpython.bytes import PyBytes_FromStringAndSize
    from cython.cimports.recomp.tests.store import WriteList
    from cython.cimports.recomp.tests.memory import Memory as NativeMemory
    from cython.cimports.recomp.tests.memory import Placements as NativePlacements
    from cython.cimports.recomp.tests.fields import FieldRule as NativeFieldRule, FieldRules as NativeFieldRules
    from cython.cimports.recomp.tests.fields import FieldTable as NativeFieldTable, FieldState as NativeFieldState
else:
    WriteList = object
    NativeMemory = object
    NativePlacements = object
    NativeFieldRule = NativeFieldRules = NativeFieldTable = NativeFieldState = object

from . import harness, real_biq

M32 = 0xFFFFFFFF
DATA_DIR = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "data"))
TOML = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "..", "civ3", "overrides.toml"))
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
# The arrays that a pointer field points to whose element count is a field
# of the game's: by the array's base, the base that holds the count (None
# for the array's parent), the count's field, and the elements per count
# (the views' comments: civ3/include/civ3/game/scenario.h, game.h,
# player.h). The check reads no element past it where the state writes the
# count, as the bytes after an array are the layout's next object's.
_SCENARIO_ARRAYS = {"buildings": "building_count", "cities": "city_count", "citizens": "citizen_count",
                    "civilizations": "civilization_count", "colonies": "colony_count",
                    "cultures": "culture_count", "difficulties": "difficulty_count", "eras": "era_count",
                    "espionage": "espionage_count", "experience": "experience_count",
                    "governments": "government_count", "leaders": "leader_count",
                    "resources": "resource_count", "start_locations": "start_location_count",
                    "techs": "tech_count", "terrains": "terrain_count", "unit_types": "unit_type_count",
                    "units": "unit_count", "worker_jobs": "worker_job_count",
                    "world_sizes": "world_size_count", "game_setup.playable_civs": "game_setup.playable_civ_count",
                    "rules.spaceship_parts": "rules.spaceship_part_count",
                    "rules.culture_level_names": "rules.culture_level_count"}
# The globals that hold a copy of the scenario's count of a section's
# records (the loader sets both), by the scenario's field.
SCENARIO_COUNT_GLOBALS = {"scenario_good_count": "resource_count", "scenario_building_count": "building_count",
                          "scenario_civilization_count": "civilization_count",
                          "scenario_government_count": "government_count", "scenario_tech_count": "tech_count",
                          "scenario_unit_type_count": "unit_type_count",
                          "scenario_worker_job_count": "worker_job_count"}
ARRAY_COUNTS: dict[str, tuple[str | None, str, int]] = {
    **{f"scenario.{a}[]": (None, c, 1) for a, c in _SCENARIO_ARRAYS.items()},
    **{f"game.per_tech_{k}[]": ("scenario", "tech_count", 1) for k in (1, 2)},
    **{f"game.per_building_{k}[]": ("scenario", "building_count", 1) for k in (1, 2, 3, 4)},
    **{f"game.per_unit_type_{k}[]": ("scenario", "unit_type_count", 1) for k in (1, 2)},
    "game.per_continent[]": (None, "continent_count", 1),
    **{f"players[].{a}[]": ("scenario", "building_count", 1)
       for a in ("building_counts", "unknown_15e0", "unknown_15e4", "unknown_15e8", "unknown_15ec")},
    **{f"players[].{a}[]": ("scenario", "unit_type_count", 1)
       for a in ("unit_type_counts", "unknown_15f4", "unknown_15f8")},
    "players[].spaceship_parts[]": ("scenario", "rules.spaceship_part_count", 1),
    **{f"players[].{a}[]": (None, "landmass_count", 1)
       for a in ("unknown_1600", "unknown_1604", "unknown_1608", "unknown_160c", "cities_on_landmass")},
    "players[].unknown_1614[]": ("scenario", "resource_count", 32 * 3),
    "players[].unknown_1618[]": ("scenario", "resource_count", 1),
    "scenario.cities[].buildings[]": (None, "building_count", 1),
    "scenario.civilizations[].city_names[]": (None, "city_name_count", 1),
    "scenario.civilizations[].military_leaders[]": (None, "military_leader_count", 1),
    "scenario.civilizations[].scientific_leaders[]": (None, "scientific_leader_count", 1),
    "scenario.governments[].relations[]": (None, "relation_count", 1),
    "scenario.leaders[].start_techs[]": (None, "start_tech_count", 1),
    "scenario.leaders[].start_units[]": (None, "start_unit_count", 1),
    "replay.turns[]": (None, "turn_count", 1),
    "replay.turns[].entries[]": (None, "entry_count", 1),
    "cities[].timers[]": (None, "timer_count", 1),
    "cities[].buildings.entries[]": (None, "buildings.count", 1),
    # A list's slots, as many as its capacity (id_list.h).
    "cities[].citizens.slots[]": (None, "citizens.capacity", 1),
    "city_list.slots[]": (None, "capacity", 1),
    "unit_list.slots[]": (None, "capacity", 1),
    "tile_units.slots[]": (None, "capacity", 1),
    "units[].escorters.ids[]": (None, "escorters.count", 1),
}
# id_list.h: a list's slots and last, a slot's size and item, and the item
# base in each object.
LIST_SLOTS, LIST_LAST, SLOT_SIZE, SLOT_ITEM, ITEM_BASE = 0x04, 0x10, 8, 4, 0x1C
# The most elements of an array that the check follows.
MOST_ELEMENTS = 4096


LIMITS_PATH = os.path.join(DATA_DIR, "limits.toml")
CRT_DIR = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "..", "civ3", "crt"))
_crt: set[str] | None = None


def crt_functions() -> set[str]:
    """The hand-written functions of the C runtime (civ3/crt/), by their
    overrides.toml names."""
    global _crt
    if _crt is None:
        import re
        _crt = set()
        for n in os.listdir(CRT_DIR):
            if n.endswith(".cpp"):
                for m in re.finditer(r"CIV3_(?!RECOMPILED)[A-Z_]+\(\s*([A-Za-z_0-9]+)", open(os.path.join(CRT_DIR, n)).read()):
                    _crt.add(m.group(1))
    return _crt
_limits: dict[str, dict] | None = None
# The bases of the scenario's arrays of records that the install's scenario
# files have (real_biq.DECODED), by their section.
SCENARIO_RECORDS = {"scenario.buildings[]": "BLDG", "scenario.citizens[]": "CTZN", "scenario.cultures[]": "CULT",
                    "scenario.difficulties[]": "DIFF", "scenario.eras[]": "ERAS", "scenario.espionage[]": "ESPN",
                    "scenario.experience[]": "EXPR", "scenario.resources[]": "GOOD", "scenario.techs[]": "TECH",
                    "scenario.worker_jobs[]": "TFRM", "scenario.world_sizes[]": "WSIZ",
                    "scenario.governments[]": "GOVT", "scenario.leaders[]": "LEAD",
                    "scenario.unit_types[]": "PRTO", "scenario.civilizations[]": "RACE",
                    "scenario.terrains[]": "TERR", "scenario.cities[]": "CITY", "scenario.units[]": "UNIT",
                    "scenario.colonies[]": "CLNY", "scenario.start_locations[]": "SLOC"}
_scenario_limits: dict[str, tuple[int, int]] | None = None


def scenario_limits(rec: "Record") -> dict[str, tuple[int, int]]:
    """The least and greatest value of each integer field of the scenario's
    records (SCENARIO_RECORDS) among the install's scenario files, and of
    the scenario's count of each, by the check's label; none where real_biq
    has not read them."""
    global _scenario_limits
    if _scenario_limits is None:
        _scenario_limits = {}
        for key, tag in SCENARIO_RECORDS.items():
            for name, f in rec.bases.get(key, {}).get("fields", {}).items():
                if f["type"] not in ("i", "u"):
                    continue
                offs = [f["offset"]]
                for stride, count in f["dims"]:
                    offs = [o + stride * i for o in offs for i in range(count)]
                vals = [v for o in offs for v in real_biq.field_values(tag, o, f["size"], f["type"] == "i")]
                if vals:
                    _scenario_limits[f"{key}|{name}"] = (min(vals), max(vals))
        # And the arrays those records point to.
        for key in real_biq.NESTED:
            for name, f in rec.bases.get(key, {}).get("fields", {}).items():
                vals = real_biq.nested_values(key, f["offset"], f["size"], f["type"] == "i") \
                    if f["type"] in ("i", "u") and not f["dims"] else ()
                if vals:
                    _scenario_limits[f"{key}|{name}"] = (min(vals), max(vals))
        # And the scenario's counts of them, each file's.
        for array, count in _SCENARIO_ARRAYS.items():
            n = real_biq.counts(SCENARIO_RECORDS.get(f"scenario.{array}[]", ""))
            if n:
                _scenario_limits[f"scenario|{count}"] = (min(n), max(n))
        for g, count in SCENARIO_COUNT_GLOBALS.items():
            if f"scenario|{count}" in _scenario_limits:
                _scenario_limits[f"g:{g}"] = _scenario_limits[f"scenario|{count}"]
    return _scenario_limits


def dumps(record: dict) -> str:
    """The record as JSON with each function and each base's field on a
    line of its own, keys sorted, so that git merges records that differ in
    different functions or fields."""
    def one(v) -> str:
        return json.dumps(v, separators=(",", ":"), sort_keys=True)

    def block(items: dict, inner) -> str:
        return "{\n" + ",\n".join(f"{one(k)}:{inner(v)}" for k, v in sorted(items.items())) + "\n}"

    def base(b: dict) -> str:
        rest = {k: v for k, v in b.items() if k != "fields"}
        return "{" + ",".join(f"{one(k)}:{one(v)}" for k, v in sorted(rest.items())) + \
            ("," if rest else "") + '"fields":' + block(b.get("fields", {}), one) + "}"

    parts = []
    for k, v in sorted(record.items()):
        if k == "bases":
            parts.append(f'"bases":' + block(v, base))
        elif k == "functions":
            parts.append(f'"functions":' + block(v, one))
        else:
            parts.append(f"{one(k)}:{one(v)}")
    return "{\n" + ",\n".join(parts) + "\n}\n"


def limits() -> dict[str, dict]:
    """The game's own limits of fields (data/limits.toml), by the check's
    label, each with its reason."""
    global _limits
    if _limits is None:
        import tomllib

        with open(LIMITS_PATH, "rb") as f:
            _limits = tomllib.load(f)
        for key, e in _limits.items():
            kinds = [k for k in ("mask", "values", "lo") if k in e]
            if set(e) - {"lo", "hi", "even", "mask", "values", "why"} or not e.get("why") or len(kinds) != 1 or \
                    kinds == ["lo"] and not e["lo"] <= e.get("hi", e["lo"] - 1) or \
                    kinds != ["lo"] and {"lo", "hi", "even"} & set(e):
                raise ValueError(f"{LIMITS_PATH}: [{key}] needs lo <= hi, a mask of the game's bits or the values "
                                 "the game sets, and its why, and nothing else")
    return _limits


def bits(label: str) -> int:
    """The bits the game defines of the flag word of `label` (a mask of
    data/limits.toml), which the generators set only of."""
    return limits()[label]["mask"]


def data_path() -> str:
    return os.path.join(DATA_DIR, "ranges.json")


# ------------------------------------------------------------------ record


def probes(game_dir: str) -> list[str]:
    """CIV3R_RANGES_PROBES's lines: `<function> <global> <address> <size>`
    for each global that overrides.toml has the tester set for a
    hand-written function, a dword or the global's own bytes where it is
    narrower (the tester's value is the global's, the bytes after it other
    globals'), but for the image's data, which every state has as the image
    does."""
    from .. import overrides as overrides_toml
    from ..pe import Image
    from ..metadata import metadata_for
    img = Image.load(os.path.join(game_dir, "Conquests", "Civ3Conquests.exe"))
    metadata_for(img)
    names = overrides_toml.names(TOML, img)
    out = []
    for ov in sorted(overrides_toml.load(TOML).values(), key=lambda o: o.name):
        if ov.recompiled:
            continue
        for g, kind in ov.globals:
            if kind.partition(":")[0] in ("image", "table", "vtable", "cfltcvt-table", "onexit", "stdio-world"):
                continue
            name, offset = overrides_toml.global_field(TOML, ov.name, g)
            size = min(names.sizes.get(name, 4), 4) if not offset else 4
            out.append(f"{ov.name} {g} {names.globals[name] + offset:x} {size}")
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
        wide = kind.partition(":")[0] == "double"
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
    """The sessions' records as one. A record merged before counts as the
    sessions it holds, so that new sessions add to the record of earlier
    ones."""
    out = {"walks": 0, "calls": 0, "sessions": 0, "bases": {}, "functions": {}}
    for r in records:
        out["walks"] += r["walks"]
        out["calls"] += r["calls"]
        out["sessions"] += r.get("sessions", 1)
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


@cython.cclass
class Memory:
    """The bytes a state writes, the last write of each, by page."""

    pages = cython.declare(dict, visibility="public")
    runs = cython.declare(list, visibility="public")
    starts = cython.declare(list, visibility="public")
    __weakref__ = cython.declare(object)
    core = cython.declare(NativeMemory)

    @cython.locals(a=cython.longlong, n=cython.Py_ssize_t, at=cython.Py_ssize_t,
                   p=cython.longlong, off=cython.Py_ssize_t, k=cython.Py_ssize_t,
                   data=bytes, buf=bytearray, mask=bytearray)
    def __init__(self, writes: list[tuple[int, bytes]], start=0):
        if cython.compiled:
            if isinstance(writes, WriteList):
                flat = cython.declare(WriteList, writes)
                flat.core.copy_to(self.core, start)
            else:
                for a, data in writes[start:]:
                    self.core.write(a, PyBytes_AS_STRING(data), len(data))
            self.core.seal()
        else:
            self._python_init(writes[start:])

    def _python_init(self, writes):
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

    @cython.ccall
    @cython.locals(a=cython.longlong, n=cython.Py_ssize_t, p=cython.longlong, off=cython.Py_ssize_t)
    def read(self, a: int, n: int) -> bytes | None:
        """The n bytes at a, or None where the state leaves one to the
        driver's fill."""
        if cython.compiled:
            if not n:
                return b"" if self.core.has_page(a) else None
            value = cython.declare(bytes, PyBytes_FromStringAndSize(cython.NULL, n))
            return value if self.core.read(a, PyBytes_AS_STRING(value), n) else None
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

    @cython.ccall
    @cython.locals(a=cython.longlong, n=cython.longlong)
    def written(self, a: int, n: int) -> bool:
        """Whether the state writes any byte of [a, a + n)."""
        if cython.compiled:
            return self.core.written(a, n)
        k = bisect.bisect_left(self.starts, a + n) - 1
        return n > 0 and k >= 0 and self.runs[k][1] > a

    @cython.ccall
    @cython.locals(a=cython.longlong, word=cython.ulonglong)
    def u32(self, a: int) -> int | None:
        if cython.compiled:
            word = self.core.word(a, 4)
            return None if not word else word & 0xFFFFFFFF
        b = self.read(a, 4)
        return None if b is None else struct.unpack("<I", b)[0]

    @cython.ccall
    @cython.returns(cython.ulonglong)
    @cython.locals(a=cython.longlong, size=cython.int)
    def word32(self, a: int, size: int) -> int:
        """Up to four input bytes, with bit 32 saying every byte is set."""
        if cython.compiled:
            return self.core.word(a, size)
        b = self.read(a, size)
        return 0 if b is None else (1 << 32) | int.from_bytes(b, "little")

    @cython.ccall
    @cython.returns(cython.Py_ssize_t)
    @cython.locals(a=cython.longlong)
    def first_run(self, a):
        if cython.compiled:
            return self.core.first_run(a)
        return max(0, bisect.bisect_right(self.starts, a) - 1)

    @cython.ccall
    @cython.returns(cython.Py_ssize_t)
    @cython.locals(a=cython.longlong)
    def stop_run(self, a):
        if cython.compiled:
            return self.core.stop_run(a)
        return bisect.bisect_left(self.starts, a)

    @cython.ccall
    @cython.returns(cython.longlong)
    @cython.locals(k=cython.Py_ssize_t)
    def run_lo(self, k):
        if cython.compiled:
            return self.core.run_lo(k)
        return self.runs[k][0]

    @cython.ccall
    @cython.returns(cython.longlong)
    @cython.locals(k=cython.Py_ssize_t)
    def run_hi(self, k):
        if cython.compiled:
            return self.core.run_hi(k)
        return self.runs[k][1]


_TESTER = tuple((lo, lo + n) for lo, n in harness.REGIONS + [(harness.BIG, harness.BIG_SIZE),
                                                              (harness.DEEP_STACK, harness.DEEP_STACK_SIZE),
                                                              (harness.CODE_BASE, 0x1000000)])
_TESTER_STARTS, _TESTER_ENDS = zip(*sorted(_TESTER))
_POINTER_WORDS = cython.declare(cython.uint[:], array("I", [v for pair in _TESTER for v in pair]))
_POINTER_MIN = cython.declare(cython.uint, min(_TESTER_STARTS))
_POINTER_MAX = cython.declare(cython.uint, max(_TESTER_ENDS))


@cython.ccall
@cython.returns(cython.bint)
@cython.locals(v=cython.uint, k=cython.Py_ssize_t)
def pointer32(v: int) -> bool:
    if v < _POINTER_MIN or v >= _POINTER_MAX:
        return False
    for k in range(0, len(_POINTER_WORDS), 2):
        if _POINTER_WORDS[k] <= v < _POINTER_WORDS[k + 1]:
            return True
    return False


def tester_pointer(v: int) -> bool:
    """Whether v is an address of the tester's memory: what it gives for a
    pointer."""
    k = bisect.bisect_right(_TESTER_STARTS, v) - 1
    return k >= 0 and v < _TESTER_ENDS[k]


def signed(v: int, size: int) -> int:
    v &= (1 << 8 * size) - 1
    return v - (1 << 8 * size) if v >> (8 * size - 1) else v


@cython.cclass
class FieldCheck:
    """A native fast path for passing integer fields; findings still use
    _field_finding, including every case this path does not handle."""

    supported = cython.declare(cython.bint)
    seen_token = cython.declare(object)
    native_slot = cython.declare(cython.Py_ssize_t)
    pointer = cython.declare(cython.bint)
    signed = cython.declare(cython.bint)
    known = cython.declare(cython.bint)
    addresses = cython.declare(cython.bint)
    zero = cython.declare(cython.bint)
    all_null = cython.declare(cython.bint)
    even = cython.declare(cython.bint)
    limited = cython.declare(cython.bint)
    masked = cython.declare(cython.bint)
    scenario = cython.declare(cython.bint)
    size = cython.declare(cython.int)
    lo = cython.declare(cython.longlong)
    hi = cython.declare(cython.longlong)
    limit_lo = cython.declare(cython.longlong)
    limit_hi = cython.declare(cython.longlong)
    scenario_lo = cython.declare(cython.longlong)
    scenario_hi = cython.declare(cython.longlong)
    mask = cython.declare(cython.uint)

    def __init__(self, size, kind, field, limit, scenarios):
        self.native_slot = -1
        self.supported = kind in ("i", "u", "p") and size in (1, 2, 4)
        if not self.supported:
            return
        self.size, self.pointer, self.signed = size, kind == "p", kind == "i"
        self.known, self.addresses = bool(field["n"]), bool(field.get("addresses"))
        self.zero, self.all_null = bool(field.get("nulls")), field.get("nulls") == field["n"]
        self.lo, self.hi = field.get("lo") or 0, field.get("hi") or 0
        self.even = bool(limit and limit.get("even"))
        self.masked = limit is not None and "mask" in limit
        self.mask = limit["mask"] & M32 if self.masked else 0
        self.limited = limit is not None and "lo" in limit and "hi" in limit and not self.masked and \
            "values" not in limit and isinstance(limit["lo"], int) and isinstance(limit["hi"], int) and \
            -0x8000000000000000 <= limit["lo"] <= limit["hi"] <= 0x7FFFFFFFFFFFFFFF
        self.limit_lo, self.limit_hi = (limit["lo"], limit["hi"]) if self.limited else (0, 0)
        self.scenario = scenarios is not None
        self.scenario_lo, self.scenario_hi = scenarios if scenarios is not None else (0, 0)

    @cython.ccall
    @cython.returns(cython.bint)
    @cython.locals(mem=Memory, at=cython.longlong, word=cython.ulonglong, raw=cython.uint, value=cython.longlong)
    def passes(self, mem, at):
        if not self.supported:
            return False
        word = mem.word32(at, self.size)
        if not word:
            return True
        raw = word & 0xFFFFFFFF
        value = raw
        if self.signed and raw & (cython.cast(cython.longlong, 1) << (8 * self.size - 1)):
            value -= cython.cast(cython.longlong, 1) << (8 * self.size)
        if self.pointer:
            return self.zero if not raw else not self.all_null and pointer32(raw)
        if self.size == 4 and raw and pointer32(raw):
            return self.addresses or self.known and self.lo <= value <= self.hi
        if not self.known or self.even and value % 2:
            return False
        return self.lo <= value <= self.hi or self.masked and not (raw & ~self.mask) or \
            self.limited and self.limit_lo <= value <= self.limit_hi or \
            self.scenario and self.scenario_lo <= value <= self.scenario_hi


@cython.cclass
class FieldEntry:
    offset = cython.declare(cython.longlong, visibility="public")
    size = cython.declare(cython.int)
    kind = cython.declare(object)
    label = cython.declare(object)
    field = cython.declare(object)
    fast = cython.declare(FieldCheck)

    def __init__(self, offset, size, kind, label, field, fast):
        self.offset, self.size, self.kind = offset, size, kind
        self.label, self.field, self.fast = label, field, fast


@cython.cclass
class FieldRules:
    core = cython.declare(NativeFieldRules)

    def __init__(self):
        if cython.compiled:
            for lo, hi in _TESTER:
                self.core.region(lo, hi)

    @cython.locals(fast=FieldCheck, rule=NativeFieldRule)
    def add(self, fast):
        if cython.compiled:
            rule.flags = fast.supported | fast.pointer << 1 | fast.signed << 2 | fast.known << 3 | \
                fast.addresses << 4 | fast.zero << 5 | fast.all_null << 6 | fast.even << 7 | \
                fast.limited << 8 | fast.masked << 9 | fast.scenario << 10
            rule.size, rule.mask = fast.size, fast.mask
            rule.lo, rule.hi = fast.lo, fast.hi
            rule.limit_lo, rule.limit_hi = fast.limit_lo, fast.limit_hi
            rule.scenario_lo, rule.scenario_hi = fast.scenario_lo, fast.scenario_hi
            return self.core.add(rule)


@cython.cclass
class FieldTable:
    core = cython.declare(NativeFieldTable)
    entries = cython.declare(list)

    @cython.locals(rules=FieldRules, entry=FieldEntry)
    def __init__(self, rules, entries, base_id, object_size):
        self.entries = entries
        if cython.compiled:
            self.core.base_id, self.core.object_size = base_id, object_size
            for entry in entries:
                if entry.fast.native_slot < 0:
                    entry.fast.native_slot = rules.add(entry.fast)
                self.core.add(entry.offset, entry.fast.native_slot, entry.size)


@cython.cclass
class FieldState:
    core = cython.declare(NativeFieldState)


class Record:
    """The record (ranges.json), with each base's fields laid out
    for the check as FieldEntry objects by offset, the fields
    of the elements in place with their own indices, and those of the bases
    in place in it (players[] in players)."""

    def __init__(self, data: dict):
        self.data = data
        self.bases = data["bases"]
        self._base_names = list(self.bases)
        self._base_ids = {key: i for i, key in enumerate(self.bases)}
        self.functions = data["functions"]
        self._flat: dict[str, tuple[list[int], list[FieldEntry]]] = {}
        self._native_flat = {}
        if cython.compiled:
            self._native_rules = FieldRules()
        self._elements: dict[str, tuple[tuple[int, ...], int, int]] = {}
        self.children: dict[str, list[str]] = {}
        for key, b in self.bases.items():
            if b["kind"] in ("e", "h") and b["parent"]:
                self.children.setdefault(b["parent"], []).append(key)

    def elements(self, key: str) -> tuple[tuple[int, ...], int, int]:
        """Embedded element offsets and the span containing all of them."""
        if key not in self._elements:
            b = self.bases[key]
            offsets = tuple(b["offset"] + sum(i * s for i, (s, _) in zip(idx, b["dims"]))
                            for idx in itertools.product(*(range(n) for _, n in b["dims"])))
            self._elements[key] = (offsets, min(offsets, default=0), max(offsets, default=0) + b["size"])
        return self._elements[key]

    def flat(self, key: str) -> tuple[list[int], list[FieldEntry]]:
        if key not in self._flat:
            out = []
            b = self.bases[key]
            for name, f in b["fields"].items():
                if not f["n"] and not f.get("addresses"):
                    continue
                label = f"{key}|{name}"
                fast = FieldCheck(f["size"], f["type"], f, limits().get(label), scenario_limits(self).get(label))
                for idx in itertools.product(*(range(c) for _, c in f["dims"])):
                    off = f["offset"] + sum(i * s for i, (s, _) in zip(idx, f["dims"]))
                    out.append(FieldEntry(off, f["size"], f["type"], label, f, fast))
            for child in self.children.get(key, ()):
                c = self.bases[child]
                if c["kind"] != "e":
                    continue
                _, fields = self.flat(child)
                for idx in itertools.product(*(range(n) for _, n in c["dims"])):
                    at = c["offset"] + sum(i * s for i, (s, _) in zip(idx, c["dims"]))
                    entry = cython.declare(FieldEntry)
                    for entry in fields:
                        out.append(FieldEntry(at + entry.offset, entry.size, entry.kind, entry.label,
                                              entry.field, entry.fast))
            out.sort(key=lambda x: x.offset)
            self._flat[key] = ([x.offset for x in out], out)
        return self._flat[key]

    def native_flat(self, key):
        if key not in self._native_flat:
            self._native_flat[key] = FieldTable(self._native_rules, self.flat(key)[1], self._base_ids[key],
                                                self.bases[key]["size"])
        return self._native_flat[key]


_record: list[Record | None] = []
# A debugging aid: where check() found each field outside the record, by its
# label, when set to a dict (tools that trace a generator's writes).
WHERE: dict[str, int] | None = None


def record() -> Record | None:
    """The record, or None if there is none."""
    if not _record:
        path = data_path()
        _record.append(None)
        if os.path.exists(path):
            with open(path) as f:
                _record[0] = Record(json.load(f))
    return _record[0]


def preload():
    """Loads the record and lays out its bases, before the tester's workers
    fork, so that they share it rather than each making its own."""
    rec = record()
    if rec is not None:
        for key in rec.bases:
            rec.flat(key)
            if cython.compiled:
                rec.native_flat(key)
            if rec.bases[key]["kind"] == "e":
                rec.elements(key)
        scenario_limits(rec)


def static_field(rec: Record | None, base: str, field: str) -> int | None:
    """The tester's address of a field of a static object of the record
    `rec` (a count of the scenario's that no global names), or None without
    a record."""
    if rec is None or base not in rec.bases or field not in rec.bases[base]["fields"]:
        return None
    return harness.game_place(rec.bases[base]["addr"]) + rec.bases[base]["fields"][field]["offset"]


def recorded_outside(rec: Record | None, name: str, where: str | None, values) -> list[int]:
    """The values of the input `where` (an input's record name) of the
    function `name` that real games passed outside `values`, in the record
    `rec`: its least and greatest, or the recorded values, of those
    outside; none without a record. What a generator gives beyond a kind's
    usual values."""
    rec = rec if where else None
    fs = rec.functions.get(name) if rec is not None else None
    r = fs["inputs"].get(where) if fs is not None else None
    if r is None or not r.get("scalars"):
        return []
    inside = {signed(v, 4) for v in values}
    candidates = r.get("values") or [r["lo"], r["hi"]]
    return [v for v in candidates if v not in inside]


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


def _input_finding(rec: dict, v: int, limit: dict | None = None) -> str | None:
    """Why the value v of an input is outside its record and its limit
    (data/limits.toml: the input's, `g:<global>` or `<function>:<input>`, or
    `input:<input>`, or its kind's, `kind:<kind>`), or None."""
    v &= M32
    if _in_limit(limit, signed(v, 4)):
        return None
    if v == 0 and rec["nulls"]:
        return None
    if limit is not None and not tester_pointer(v) and _in_limit(limit, signed(v, 4)):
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


def _in_limit(limit: dict | None, v: int | float) -> bool:
    if limit is not None and "mask" in limit:
        return not int(v) & M32 & ~limit["mask"]
    if limit is not None and "values" in limit:
        return v in limit["values"]
    return limit is not None and limit["lo"] <= v <= limit["hi"] and not (limit.get("even") and v % 2)


def _limit_text(limit: dict) -> str:
    if "values" in limit:
        return "the game's " + ",".join(str(v) for v in limit["values"])
    return f"the game's bits {limit['mask']:#x}" if "mask" in limit else f"the game's {limit['lo']}..{limit['hi']}"


@cython.locals(mem=Memory)
def _field_finding(mem: Memory, a: int, size: int, t: str, f: dict, limit: dict | None = None,
                   scenarios: tuple[int, int] | None = None) -> tuple[str, int | float] | None:
    """Why the field at a is outside its record, its limit (data/limits.toml)
    and the scenario files' values of it (scenario_limits), with its value,
    or None. Pointers are strict: null where the games never had null, a
    number where they had pointers."""
    b = mem.read(a, size)
    if b is None:
        return None
    if t == "p":
        v = struct.unpack("<I", b)[0]
        if v == 0 and not f["nulls"]:
            return "null, never in the games", v
        if v and f["nulls"] == f["n"]:
            return "not null, always null in the games", v
        if v and not tester_pointer(v):
            return "a number where the games have pointers", v
        return None
    if t == "f":
        x = struct.unpack("<f" if size == 4 else "<d", b)[0]
        if x != x:
            return (None if f.get("nans") else ("NaN, never in the games", x))
        if not f["n"]:
            return None
        if f["lo"] <= x <= f["hi"] or _in_limit(limit, x):
            return None
        return f"{x!r}, outside {f['lo']!r}..{f['hi']!r}", x
    v = int.from_bytes(b, "little", signed=t == "i")
    # A number that holds an address (a vtable's) is one of the tester's.
    if size == 4 and v and tester_pointer(v & M32):
        if f.get("addresses") or _in_limit(limit, v):
            return None
        if not f["n"] or not f["lo"] <= v <= f["hi"]:
            return "an address, never in the games" + (f", whose values are {f['lo']}..{f['hi']}" if f["n"] else ""), v
        return None
    if not f["n"]:
        return f"{v}, where the games have addresses", v
    if limit is not None and limit.get("even") and v % 2:
        return f"{v}, odd, where the game makes it even", v
    if f["lo"] <= v <= f["hi"] or _in_limit(limit, v) or scenarios and scenarios[0] <= v <= scenarios[1]:
        return None
    return f"{v}, outside {f['lo']}..{f['hi']}" + (f" and {_limit_text(limit)}" if limit else "") + \
        (f" and the scenarios' {scenarios[0]}..{scenarios[1]}" if scenarios else ""), v


@cython.locals(mem=Memory)
def array_count(rec: Record, mem: Memory, objects, key: str, parent_at: int) -> int | None:
    """The elements of the array `key` (ARRAY_COUNTS) of the parent object at
    `parent_at`, where the state writes its count, else None."""
    entry = ARRAY_COUNTS.get(key)
    if entry is None:
        return None
    holder, field, per = entry
    base = holder or rec.bases[key]["parent"]
    f = rec.bases.get(base, {}).get("fields", {}).get(field)
    if f is None:
        return None
    ats = [parent_at] if holder is None else objects(holder)
    if not ats:
        return None
    b = mem.read(ats[0] + f["offset"], f["size"])
    if b is None:
        return None
    return max(0, int.from_bytes(b, "little", signed=f["type"] == "i")) * per


class Walker:
    """Objects reached through a state's writes, without a recursive closure.

    Keeping the walk on an object releases its memory as soon as the check
    ends, rather than retaining whole states until cyclic collection runs.
    """

    def __init__(self, rec: Record, mem: Memory, end, parts, typed_parts):
        self.rec, self.mem, self.end = rec, mem, end
        self.addrs = {}
        typed_spans = {(lo, hi, at) for (_, at), spans in (typed_parts or {}).items() for lo, hi in spans}
        record_parts: dict[int, list[tuple[int, int]]] = {}
        for part in parts:
            if len(part) == 3 and part not in typed_spans:
                record_parts.setdefault(part[2], []).append((part[0], part[1]))
        self.owned = dict(typed_parts or {})
        self.record_parts = record_parts

    def has(self, base: str, o: int, off: int) -> bool:
        spans = self.owned.get((base, o), self.record_parts.get(o))
        if spans is not None:
            return any(lo <= o + off and o + off + 4 <= hi for lo, hi in spans)
        return self.end is None or o + off + 4 <= self.end(o)

    def __call__(self, key: str) -> list[int]:
        """The tester's objects of the base `key` that the state has."""
        mem = cython.declare(Memory, self.mem)
        rec, end = self.rec, self.end
        addrs, owned, record_parts = self.addrs, self.owned, self.record_parts
        objects, has = self, self.has
        if key in addrs:
            return addrs[key]
        addrs[key] = []
        b = rec.bases[key]
        found: list[int] = []
        if b["kind"] == "r":
            if harness.IMAGE_BASE <= b["addr"] < harness.IMAGE_BASE + harness.ABS_SIZE:
                found = [harness.game_place(b["addr"])]
        elif b["kind"] == "e" and b["parent"] in rec.bases:
            # Elements in place in their parent: those the state writes.
            offsets, lo, hi = rec.elements(key)
            for o in objects(b["parent"]):
                if not mem.written(o + lo, hi - lo):
                    continue
                for off in offsets:
                    at = o + off
                    parent_parts = owned.get((b["parent"], o), record_parts.get(o))
                    if parent_parts is not None:
                        spans = [(max(lo, at), min(hi, at + b["size"])) for lo, hi in parent_parts
                                 if lo < at + b["size"] and at < hi]
                    else:
                        stop = min(at + b["size"], end(o)) if end is not None else at + b["size"]
                        spans = [(at, stop)] if at < stop else []
                    if not spans:
                        continue
                    owned[(key, at)] = spans
                    if any(mem.written(lo, hi - lo) for lo, hi in spans):
                        found.append(at)
        elif b["kind"] == "h" and key in ID_LISTS:
            static, field = ID_LISTS[key]
            if static is not None:
                lists = [harness.game_place(rec.bases[static]["addr"])] if static in rec.bases else []
            else:
                pf = rec.bases[b["parent"]]["fields"].get(field + ".slots")
                lists = [o + pf["offset"] - LIST_SLOTS for o in objects(b["parent"])
                         if has(b["parent"], o, pf["offset"] - LIST_SLOTS + LIST_LAST)] if pf else []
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
                if ptr in parent and not has(b["parent"], o, parent[ptr]["offset"]):
                    continue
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
                    if not has(b["parent"], o, pf["offset"]):
                        continue
                    first = mem.u32(o + pf["offset"])
                    most = array_count(rec, mem, objects, key, o)
                    stop = end(first) if first and end is not None and first not in record_parts and \
                        (key, first) not in owned else None
                    for i in range(min(MOST_ELEMENTS, most if most is not None else MOST_ELEMENTS) if first else 0):
                        at = first + i * b["size"]
                        if stop is not None and at >= stop:
                            break
                        size = min(b["size"], stop - at) if stop is not None else b["size"]
                        if not mem.written(at, size):
                            break
                        found.append(at)
        addrs[key] = found
        return found



def walker(rec: Record, mem: Memory, end=None, parts=(), typed_parts=None):
    """Objects of each recorded base that the state writes, within its
    placements and the parts of records it owns."""
    return Walker(rec, mem, end, parts, typed_parts)


@cython.cclass
class PlacementEnds:
    core = cython.declare(NativePlacements)
    fallback = cython.declare(object)

    @cython.locals(lo=cython.longlong, hi=cython.longlong)
    def __init__(self, spans):
        if cython.compiled:
            for lo, hi in spans:
                self.core.add(lo, hi)
            self.core.seal()
        else:
            self.fallback = _python_placement_ends(spans)

    @cython.locals(at=cython.longlong)
    def __call__(self, at):
        if cython.compiled:
            return self.core.end(at)
        return self.fallback(at)


def placement_ends(spans):
    return PlacementEnds(spans)


def _python_placement_ends(spans):
    """The innermost placement's end at each address, including overlaps.

    A world can have thousands of placements and query each many times.
    Index their boundaries once rather than searching every earlier span.
    """
    events = sorted([(lo, hi) for lo, hi in spans] + [(hi, 0) for _, hi in spans])
    starts, ends, active = [], [], []
    for at, group in itertools.groupby(events, key=lambda e: e[0]):
        for _, hi in group:
            if hi > at:
                heapq.heappush(active, hi)
        while active and active[0] <= at:
            heapq.heappop(active)
        starts.append(at)
        ends.append(active[0] if active else M32 + 1)

    def end(at):
        k = bisect.bisect_right(starts, at) - 1
        return ends[k] if k >= 0 else M32 + 1

    return end


def check(st, rec: Record | None, name: str, inputs: list[str | None], args: list, vals: list,
          start: int, edge: bool, used: list[tuple[int, int]] = (), native_fields: bool = True) -> list[tuple[str, str, bool]]:
    """The state's values outside the record `rec` of the function `name`'s
    inputs (`inputs`: each of `args`' record name, or None for one the
    record has not) and of the game's objects, as (input, why, edge), edge
    for the test's edge states, but for those `reached` marks: the first
    of each input or field (of every player's, say), which is what the
    report counts, as the states are kept until their test's are all made.
    Its writes from `start` on are the state's own, after the image's
    globals. An object that starts in one of the layout's placements
    (`used`) ends with it: a generator places a shorter one than the game's
    where the code reads only its first fields, and what follows is
    another object's."""
    if rec is None:
        return []
    out: dict[str, str] = {}
    lims = limits()
    scens = scenario_limits(rec)
    mem = cython.declare(Memory, Memory(st.writes, start))
    fs = rec.functions.get(name)
    native = cython.declare(cython.bint, cython.compiled and native_fields)
    checked = None if native else set()
    token = None if native else object()
    native_rules = cython.declare(FieldRules)
    native_state = cython.declare(FieldState)
    if native:
        native_rules, native_state = rec._native_rules, FieldState()
    end = cython.declare(PlacementEnds, placement_ends(used))
    typed_spans = {(lo, hi, at) for (_, at), spans in st.typed_parts.items() for lo, hi in spans}
    parts = sorted(p for p in st.parts if p not in typed_spans)
    part_starts = [p[0] for p in parts]
    if native:
        for p in parts:
            native_state.core.part(p[0], p[1], p[2] if len(p) >= 3 else 0, len(p) >= 3)
        native_state.core.seal_parts()
        for (base, at), spans in st.typed_parts.items():
            if base not in rec._base_ids:
                continue
            native_state.core.typed_begin(rec._base_ids[base], at)
            for lo, hi in spans:
                native_state.core.typed_part(rec._base_ids[base], at, lo, hi)
        for p in parts:
            if len(p) == 3:
                native_state.core.partial_at(p[2], p[0] <= p[2] < p[1])

    def fields_of(base: str, at: int, label: str = "", start: int | None = None):
        """The fields of the object of `base` at the tester's address `at`
        that the state writes, but for those marked; with `start`, an
        address in it that a pointer gives (a part of the object that the
        state places on its own, a map in the scenario), those of the part
        from there to its placement's end."""
        entry = cython.declare(FieldEntry)
        native_table = cython.declare(FieldTable)
        base_at = cython.declare(cython.longlong, at)
        off = cython.declare(cython.longlong)
        n = cython.declare(cython.int)
        k = cython.declare(cython.Py_ssize_t)
        lo = cython.declare(cython.longlong)
        hi = cython.declare(cython.longlong)
        stop_at = cython.declare(cython.longlong)
        fields = cython.declare(list)
        lo_at = cython.declare(cython.longlong)
        if native:
            if base not in rec.bases:
                return
            native_table = rec.native_flat(base)
            lo_at = base_at if start is None else start
            if not native_state.core.prepare(native_table.core, base_at, lo_at, mem.core, end.core):
                return
            k = native_table.core.first(lo_at - base_at)
            while k < native_table.core.size():
                k = native_state.core.next(native_table.core, native_rules.core, mem.core,
                                           base_at, native_state.core.object_stop(), k, not label)
                if k == native_table.core.size():
                    break
                entry = native_table.entries[k]
                k += 1
                off, n, flabel = entry.offset, entry.size, entry.label
                if label + flabel in out:
                    continue
                found = _field_finding(mem, base_at + off, n, entry.kind, entry.field, lims.get(flabel), scens.get(flabel))
                if found and not _marked(st, base_at + off, n):
                    out[label + flabel] = found[0]
                    if not label:
                        native_state.core.mark(entry.fast.native_slot)
                    if WHERE is not None:
                        WHERE[label + flabel] = base_at + off
            return
        if (base, at) in checked or base not in rec.bases:
            return
        checked.add((base, at))
        offs, fields = rec.flat(base)
        lo_at = base_at if start is None else start
        # A record of parts placed apart (State.parts) is those parts alone,
        # whatever lies between them; another ends with its placement.
        full = cython.declare(cython.longlong, rec.bases[base]["size"])
        k = bisect.bisect_left(part_starts, at)
        own = [p for p in parts[k:bisect.bisect_left(part_starts, at + full)]
               if p[1] <= at + full and (len(p) < 3 or p[2] == at)]
        typed = st.typed_parts.get((base, at))
        if typed is not None:
            own = typed
        size = cython.declare(cython.longlong, full if own else min(full, end(lo_at) - base_at))
        if not mem.written(lo_at, base_at + size - lo_at):
            return
        first = cython.declare(cython.Py_ssize_t, mem.first_run(lo_at))
        stop = cython.declare(cython.Py_ssize_t, mem.stop_run(base_at + size))
        run = cython.declare(cython.Py_ssize_t)
        for run in range(first, stop):
            lo, hi = mem.run_lo(run), mem.run_hi(run)
            if hi <= lo_at:
                continue
            k = bisect.bisect_left(offs, max(lo, lo_at) - base_at)
            stop_at = min(hi, base_at + size)
            while k < len(fields):
                entry = fields[k]
                if base_at + entry.offset >= stop_at:
                    break
                off, n, flabel = entry.offset, entry.size, entry.label
                k += 1
                if not label and entry.fast.seen_token is token:
                    continue
                if entry.fast.passes(mem, base_at + off):
                    continue
                if label + flabel in out:
                    continue
                if own and not any(p[0] <= base_at + off and base_at + off + n <= p[1] for p in own):
                    continue
                found = _field_finding(mem, base_at + off, n, entry.kind, entry.field, lims.get(flabel), scens.get(flabel))
                if found and not _marked(st, base_at + off, n):
                    out[label + flabel] = found[0]
                    if not label:
                        entry.fast.seen_token = token
                    if WHERE is not None:
                        WHERE[label + flabel] = base_at + off

    objects = walker(rec, mem, end, parts, st.typed_parts)
    for key, b in rec.bases.items():
        if b["kind"] in ("r", "h"):
            for at in objects(key):
                fields_of(key, at)
    # The arguments, after the objects, whose kinds a pointer's is told by.
    kind_of = None
    if native:
        base_id = cython.declare(cython.size_t)
        object_at = cython.declare(cython.longlong)
        for key in rec.bases:
            base_id = rec._base_ids[key]
            for object_at in objects(key):
                native_state.core.kind(base_id, object_at)
        native_state.core.seal_kinds()
    else:
        kind_of: dict[int, set[str]] = {}
        anchored = {p[2] for p in parts if len(p) == 3 and p[0] <= p[2] < p[1]}
        partial = {p[2] for p in parts if len(p) == 3}
        for key in rec.bases:
            for at in objects(key):
                # A strided record may own only its late fields. Its nominal
                # base is free for another allocation, so it does not identify
                # the kind of an unrelated pointer to those bytes.
                typed = st.typed_parts.get((key, at))
                if typed is not None and not any(lo <= at < hi for lo, hi in typed):
                    continue
                if typed is None and at in partial and at not in anchored:
                    continue
                kind_of.setdefault(at, set()).add(key)
    if fs is not None:
        for where, (_, k), v in zip(inputs, args, vals):
            if where is None or not isinstance(v, int) or k.base == "double":
                continue
            ri = fs["inputs"].get(where)
            if ri is None:
                continue
            label = f"{where} {k.text}"
            # (A global's copy of a scenario's count passes at the counts of
            # the install's scenario files, as the scenario's field does.)
            scen = scens.get(where) if where.startswith("g:") else None
            why = _input_finding(ri, v, lims.get(where if where.startswith("g:") else f"{name}:{where}")
                                 or lims.get(f"input:{where}") or lims.get(f"kind:{k.base}")
                                 or (scen and {"lo": scen[0], "hi": scen[1]}))
            if why and not _marked(st, where):
                out.setdefault(label, why)
            pointees = ri.get("pointees", {})
            # The C runtime's functions are generic: a string, buffer or
            # stream argument is any of its kind, whatever the sessions
            # happened to pass (_stricmp's strings were all cities' names),
            # so only its kind is theirs to check (null or a pointer, above),
            # not the object it points to. The game's functions keep the rule.
            if not (v and tester_pointer(v) and pointees) or name in crt_functions():
                continue
            # A pointer to an object of another kind than the games' (one
            # the state has as another base's, at none of the games' offsets).
            places = [(base, int(off, 16)) for base, _, off in (p.rpartition("+") for p in pointees)]
            if native:
                matches = any(native_state.core.has_kind((v - off) & M32,
                              rec._base_ids.get(base, len(rec._base_names))) for base, off in places)
                other = [] if matches else sorted(rec._base_names[i] for i in native_state.core.kinds_at(v & M32))
            else:
                matches = any(base in kind_of.get((v - off) & M32, ()) for base, off in places)
                other = sorted(kind_of.get(v & M32, ()))
            if not matches:
                if other and not _marked(st, where):
                    out.setdefault(label, f"a pointer to {other[0]}, where the games' point to "
                                          f"{', '.join(sorted({b for b, _ in places}))}")
            # The object a pointer points to, where the games' pointers all
            # point to one kind, at one offset.
            (top, n), total = max(pointees.items(), key=lambda x: x[1]), sum(pointees.values())
            base, _, off = top.rpartition("+")
            if n == total:
                fields_of(base, (v - int(off, 16)) & M32, f"{where}->", v & M32 if int(off, 16) else None)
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


def report_lines(tests, findings: tuple) -> tuple[list[str], list[str], dict[str, int]]:
    """The summary's lines, the report's, and the states outside the record
    by group."""
    rec = record()
    counts, by_input = findings
    unrecorded = sorted({t.group for t in tests if t.suite == "overrides" and t.group.startswith("override ")
                         and rec is not None and t.group.removeprefix("override ") not in rec.functions})
    summary = [f"overrides states with values outside the real games' (ranges.py): "
               f"{sum(counts.values())} in {len(counts)} groups; functions no session calls: {len(unrecorded)}"
               + ("" if rec is not None else " (no record)")]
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
    m = sub.add_parser("merge", help="merge the sessions' records into ranges.json")
    m.add_argument("--game", required=True)
    m.add_argument("--out", help="the merged record (default: tools/recomp/data/ranges.json)")
    m.add_argument("sessions", nargs="+")
    args = ap.parse_args(argv)
    if args.cmd == "probes":
        print("\n".join(probes(args.game)))
        return 0
    from ..pe import Image
    from ..metadata import metadata_for

    # The sessions are the game's that the record is of.
    metadata_for(Image.load(os.path.join(args.game, "Conquests", "Civ3Conquests.exe")))
    records = []
    for path in args.sessions:
        with open(path) as f:
            records.append(json.load(f))
    out = merge(records)
    out = {"generated": "tools/tests/ranges.sh (tools/recomp/tests/ranges.py): the golden master's sessions' "
                        "values of the hand-written functions' inputs"} | out
    path = args.out or data_path()
    with open(path, "w") as f:
        f.write(dumps(out))
    # The Rust tester's copy of it (ranges_pack.py), which stays in step.
    from .. import ranges_pack
    ranges_pack.write(path, os.path.splitext(path)[0] + ".bin")
    print(f"{path}: {out['sessions']} sessions, {out['walks']} walks, {out['calls']} calls, "
          f"{len(out['functions'])} functions, {len(out['bases'])} bases", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
