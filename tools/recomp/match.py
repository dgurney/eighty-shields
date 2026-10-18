"""Function-by-function comparison of two builds of a game binary (the Steam
and GOG releases' Civ3Conquests.exe or jgl.dll), for reverse engineering.

    cd tools && .venv/bin/python -m recomp.match ../game_steam/Conquests/Civ3Conquests.exe \\
        ../game_gog/Conquests/Civ3Conquests.exe [--json out.json] [--list]

Both builds come from the same compiler (MSVC 6), so a function whose source
did not change compiles to the same instructions apart from the addresses it
uses. Instructions are compared with every address in the image replaced by
what it refers to: an import by name, a string by its text, other code and
data by a placeholder. Functions are paired in rounds:

1. functions whose normalised instructions occur exactly once in each build;
2. the code and data that paired functions refer to at the same place in
   their (aligned) instructions;
3. the remaining functions by the paired functions they call and are called
   by, and the strings, imports and data they use, when each is the other's
   best candidate (first sharing half of these, then less).

A pair is "same" when the normalised instructions are equal, "reordered"
when they are the same instructions in another order or with other
constants (the compilers scheduled differently, a structure's fields moved),
otherwise "changed" with the share of instructions that align. What is left is only in
one build. The data addresses that paired functions use at the same place
give a map between the builds' globals.
"""

from __future__ import annotations

import argparse
import difflib
import json
import re
import sys
from collections import Counter, defaultdict

import iced_x86 as ix

from .cfg import Program
from .pe import Image
from .variants import metadata_for

OK = ix.OpKind


class Build:
    def __init__(self, path: str):
        self.img = Image.load(path)
        self.release, meta = metadata_for(self.img)
        self.prog = Program(self.img, meta)
        self.prog.discover()
        self.iat = {i.iat: f"{i.dll.lower()}!{i.name}" for i in self.img.imports}
        self.functions = sorted(self.prog.functions)
        self.tokens: dict[int, list[str]] = {}
        self.refs: dict[int, list[tuple[int, str, int]]] = {}  # (token index, "code"|"data", address)
        self.anchors: dict[int, set[str]] = {}  # imports ("I:dll!name") and strings ("S:text") used
        self.callers: dict[int, set[int]] = defaultdict(set)
        for va in self.functions:
            self._normalise(va)
        self.hash = {va: hash(tuple(t)) for va, t in self.tokens.items()}

    def string_at(self, va: int) -> str | None:
        """A NUL-terminated printable string of at least 4 characters."""
        if not self.img.contains(va) or self.img.is_code(va):
            return None
        out = bytearray()
        while self.img.contains(va + len(out)) and len(out) < 256:
            b = self.img.mem[va + len(out) - self.img.base]
            if b == 0:
                break
            if not (32 <= b < 127 or b in (9, 10, 13)):
                return None
            out.append(b)
        return out.decode("latin-1") if len(out) >= 4 else None

    def _ref(self, v: int, refs: list, anchors: set, k: int) -> str:
        if v in self.iat:
            anchors.add(f"I:{self.iat[v]}")
            return f"I:{self.iat[v]}"
        if self.img.is_code(v):
            refs.append((k, "code", v))
            return "C"
        refs.append((k, "data", v))
        s = self.string_at(v)
        if s is not None:
            anchors.add(f"S:{s}")
            return f"S:{s!r}"
        return "D"

    def _normalise(self, entry: int):
        fn = self.prog.functions[entry]
        insns = sorted((ins for b in fn.blocks.values() for ins in b.insns), key=lambda x: x.ip)
        inside = {ins.ip for ins in insns}
        tokens, refs, anchors = [], [], set()
        for k, ins in enumerate(insns):
            i = ins.i
            parts = [ins.mn]
            for n in range(i.op_count):
                kind = i.op_kind(n)
                if kind == OK.REGISTER:
                    parts.append(str(i.op_register(n)))
                elif kind in (OK.NEAR_BRANCH32, OK.NEAR_BRANCH16):
                    t = i.near_branch_target
                    if t in inside:
                        parts.append(f"L{t - entry:x}")
                    else:
                        parts.append(self._ref(t, refs, anchors, k))
                        if ins.i.flow_control == ix.FlowControl.CALL:
                            self.callers[t].add(entry)
                elif kind == OK.MEMORY:
                    disp = i.memory_displacement & 0xFFFFFFFF
                    d = self._ref(disp, refs, anchors, k) if self.img.contains(disp) else f"{disp:x}"
                    parts.append(f"[{i.memory_segment}:{i.memory_base}+{i.memory_index}*{i.memory_index_scale}"
                                 f"+{d}]{i.memory_size}")
                elif kind in (OK.IMMEDIATE8, OK.IMMEDIATE16, OK.IMMEDIATE32, OK.IMMEDIATE8TO16,
                              OK.IMMEDIATE8TO32, OK.IMMEDIATE8_2ND):
                    v = i.immediate(n) & 0xFFFFFFFF
                    parts.append(self._ref(v, refs, anchors, k) if kind == OK.IMMEDIATE32 and self.img.contains(v)
                                 else f"#{v:x}")
                else:
                    parts.append(str(kind))
            if i.has_rep_prefix or i.has_repne_prefix:
                parts.append("rep" if i.has_rep_prefix else "repne")
            tokens.append(" ".join(parts))
        self.tokens[entry] = tokens
        self.refs[entry] = refs
        self.anchors[entry] = anchors

    def name(self, va: int) -> str:
        n = self.prog.names.get(va)
        return n if n and not n.startswith(("FUN_", "sub_")) else ""


# Shares of features that a pair found by context must have in common, in
# the order the rounds use them.
CONTEXT_THRESHOLDS = (0.5, 0.3)


class Matcher:
    def __init__(self, a: Build, b: Build):
        self.a, self.b = a, b
        self.pairs: dict[int, int] = {}  # a -> b
        self.rev: dict[int, int] = {}
        self.how: dict[int, str] = {}
        self.data_votes: dict[int, Counter] = defaultdict(Counter)

    def pair(self, x: int, y: int, how: str) -> bool:
        if x in self.pairs or y in self.rev:
            return False
        self.pairs[x], self.rev[y], self.how[x] = y, x, how
        return True

    def run(self):
        a, b = self.a, self.b
        ha, hb = Counter(a.hash.values()), Counter(b.hash.values())
        byhash = {h: va for va, h in b.hash.items() if hb[h] == 1}
        for va, h in a.hash.items():
            if ha[h] == 1 and h in byhash:
                self.pair(va, byhash[h], "unique")
        self.pair(a.img.entry, b.img.entry, "entry")
        for name, va in a.img.exports.items():
            if name in b.img.exports:
                self.pair(va, b.img.exports[name], "export")
        done = set()
        threshold = 0
        while True:
            before = len(self.pairs)
            for x in [x for x in self.pairs if x not in done]:
                done.add(x)
                self.propagate(x, self.pairs[x])
            if len(self.pairs) == before:
                # Looser rounds only once the stricter ones find nothing.
                while threshold < len(CONTEXT_THRESHOLDS) and not self.by_context(CONTEXT_THRESHOLDS[threshold]):
                    threshold += 1
                if threshold == len(CONTEXT_THRESHOLDS):
                    break

    def aligned(self, x: int, y: int):
        """Index pairs of equal tokens in the two functions."""
        ta, tb = self.a.tokens[x], self.b.tokens[y]
        if ta == tb:
            return [(k, k) for k in range(len(ta))]
        sm = difflib.SequenceMatcher(None, ta, tb, autojunk=False)
        return [(i + k, j + k) for i, j, n in sm.get_matching_blocks() for k in range(n)]

    def propagate(self, x: int, y: int):
        ra, rb = defaultdict(list), defaultdict(list)
        for k, kind, v in self.a.refs[x]:
            ra[k].append((kind, v))
        for k, kind, v in self.b.refs[y]:
            rb[k].append((kind, v))
        for i, j in self.aligned(x, y):
            for (ka, va), (kb, vb) in zip(ra.get(i, ()), rb.get(j, ())):
                if ka != kb:
                    continue
                if ka == "data":
                    self.data_votes[va][vb] += 1
                elif va in self.a.prog.functions and vb in self.b.prog.functions:
                    self.pair(va, vb, "reference")

    def by_context(self, threshold: float) -> bool:
        """Pairs remaining functions that share the most paired neighbours,
        strings and imports, when each is the other's best candidate."""
        a, b = self.a, self.b
        dmap = {va: c.most_common(1)[0][0] for va, c in self.data_votes.items()}

        def features(build: Build, va: int, to_b) -> set:
            f = {("A", t) for t in build.anchors[va]}
            fn = build.prog.functions[va]
            f |= {("callee", to_b(t)) for t in fn.calls if to_b(t) is not None}
            f |= {("caller", to_b(t)) for t in build.callers.get(va, ()) if to_b(t) is not None}
            f |= {("data", to_b(v, True)) for _, kind, v in build.refs[va] if kind == "data"
                  and to_b(v, True) is not None}
            return f

        def a_to_b(v, data=False):
            return dmap.get(v) if data else self.pairs.get(v)

        def b_to_b(v, data=False):
            return v if data or v in self.rev else None

        fa = {va: features(a, va, a_to_b) for va in a.functions if va not in self.pairs}
        fb = {vb: features(b, vb, b_to_b) for vb in b.functions if vb not in self.rev}
        index = defaultdict(set)
        for vb, f in fb.items():
            for t in f:
                index[t].add(vb)

        def best(f: set, pool: dict, idx) -> tuple[float, int | None]:
            counts = Counter(c for t in f for c in idx.get(t, ()))
            top = (0.0, None)
            for c, n in counts.items():
                if n < 2:
                    continue
                s = n / len(f | pool[c])
                if s > top[0]:
                    top = (s, c)
            return top

        rindex = defaultdict(set)
        for va, f in fa.items():
            for t in f:
                rindex[t].add(va)
        added = False
        for va, f in fa.items():
            if not f:
                continue
            s, vb = best(f, fb, index)
            if vb is None or s < threshold:
                continue
            s2, back = best(fb[vb], fa, rindex)
            if back == va:
                added |= self.pair(va, vb, f"context {s:.2f}")
        return added

    def report(self) -> dict:
        a, b = self.a, self.b
        same, reordered, changed = [], [], []
        for x, y in sorted(self.pairs.items()):
            if a.tokens[x] == b.tokens[y]:
                same.append((x, y))
            elif sorted(map(without_constants, a.tokens[x])) == sorted(map(without_constants, b.tokens[y])):
                reordered.append((x, y))
            else:
                n = len(self.aligned(x, y))
                changed.append((x, y, 2 * n / (len(a.tokens[x]) + len(b.tokens[y]))))
        return {
            "same": same,
            "reordered": reordered,
            "changed": changed,
            "only_a": [va for va in a.functions if va not in self.pairs],
            "only_b": [vb for vb in b.functions if vb not in self.rev],
            "data": {va: c.most_common(1)[0][0] for va, c in sorted(self.data_votes.items())},
        }


def without_constants(token: str) -> str:
    """An instruction without its immediates, displacements and branch
    offsets."""
    return re.sub(r"#[0-9a-f]+|\+[0-9a-f]+\]|\bL[0-9a-f]+", "N", token)


def describe(build: Build, va: int) -> str:
    n = len(build.tokens[va])
    strings = sorted(t[2:] for t in build.anchors[va] if t.startswith("S:"))
    imports = sorted(t.split("!")[1] for t in build.anchors[va] if t.startswith("I:"))
    extra = []
    if build.name(va):
        extra.append(build.name(va))
    if imports:
        extra.append("imports " + ", ".join(imports[:6]))
    if strings:
        extra.append("strings " + ", ".join(repr(s[:40]) for s in strings[:4]))
    return f"{va:08x} ({n} insns){': ' + '; '.join(extra) if extra else ''}"


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(prog="python -m recomp.match", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("a")
    ap.add_argument("b")
    ap.add_argument("--json", help="write the pairs, unpaired functions and the data map here")
    ap.add_argument("--list", action="store_true", help="list changed and unpaired functions")
    args = ap.parse_args(argv)
    a, b = Build(args.a), Build(args.b)
    m = Matcher(a, b)
    m.run()
    r = m.report()
    insns = lambda build, vas: sum(len(build.tokens[v]) for v in vas)  # noqa: E731
    print(f"{a.release}: {len(a.functions)} functions; {b.release}: {len(b.functions)} functions")
    print(f"same: {len(r['same'])} ({insns(a, [x for x, _ in r['same']])} instructions)")
    print(f"reordered: {len(r['reordered'])} ({insns(a, [x for x, _ in r['reordered']])} instructions)")
    print(f"changed: {len(r['changed'])} ({insns(a, [x for x, _, _ in r['changed']])} instructions)")
    print(f"only {a.release}: {len(r['only_a'])} ({insns(a, r['only_a'])} instructions)")
    print(f"only {b.release}: {len(r['only_b'])} ({insns(b, r['only_b'])} instructions)")
    print(f"data addresses mapped: {len(r['data'])}")
    if args.list:
        print(f"\nchanged ({a.release} -> {b.release}, share of aligned instructions):")
        for x, y, s in sorted(r["changed"], key=lambda t: t[2]):
            print(f"  {s:.2f}  {describe(a, x)}  ->  {describe(b, y)}  [{m.how[x]}]")
        for rel, build, vas in ((a.release, a, r["only_a"]), (b.release, b, r["only_b"])):
            print(f"\nonly {rel}:")
            for va in vas:
                print(f"  {describe(build, va)}")
    if args.json:
        with open(args.json, "w") as f:
            json.dump({
                "a": {"release": a.release, "file": args.a},
                "b": {"release": b.release, "file": args.b},
                "same": [[f"{x:08x}", f"{y:08x}"] for x, y in r["same"]],
                "reordered": [[f"{x:08x}", f"{y:08x}"] for x, y in r["reordered"]],
                "changed": [[f"{x:08x}", f"{y:08x}", round(s, 3)] for x, y, s in r["changed"]],
                "only_a": [f"{v:08x}" for v in r["only_a"]],
                "only_b": [f"{v:08x}" for v in r["only_b"]],
                "data": {f"{x:08x}": f"{y:08x}" for x, y in r["data"].items()},
            }, f, indent=0)
    return 0


if __name__ == "__main__":
    sys.exit(main())
