"""Known differences: where the recompiled code differs from the CPU by
design (see docs/recomp-verification.md), or a hand-written function from
the original where the difference changes nothing that matters, and
exactly how much.

Each entry names the tests it covers (a regex on "<group> | <desc>") and
the differences it allows. The driver checks every state against that
allowance: a state that differs only within it counts as a known
difference, any other difference fails the test. TOP, the control word,
the status-word bits not listed, the other stack registers, registers and
memory stay exact unless an entry allows them.
"""

from __future__ import annotations

import re
import zlib
from dataclasses import dataclass

from .gen_x87 import M1

# Kinds of differences an entry may allow wholesale.
REGS = 1  # general registers
MEM = 2  # any memory word, including the flag observation slots
STATUS = 4  # how the run ended (a trap on one side only)
ST = 8  # any value in any x87 stack register
X87CTL = 16  # TOP and the control word
# A float or double stored with fst/fstp one step from the reference's in the
# subnormal range, where the x87 rounds twice (to its precision, then to the
# format).
FP_RANGE = 32

# Tolerance modes for one x87 stack register (driver.cpp: Tol::Mode). The
# reference is the x87's 64-bit value, the lifted one a double.
MODES = {
    "nearest": 0,  # the lifted value is the reference rounded to the nearest double
    "ulps": 1,  # within `ulps` ulps of the reference rounded to a double
    "trig": 2,  # as ulps, plus |x| * 2^-64 for the argument x (the x87's argument reduction)
    "tan": 3,  # as trig, scaled by the derivative 1 + tan^2
    "unit": 4,  # as ulps, plus `ulps` ulps of 1.0 (f2xm1 computed as pow(2, x) - 1)
    "range": 5,  # only for references outside the double range: the reference converted to a double
    "any": 6,  # any value
}


@dataclass(frozen=True)
class Tol:
    st: int  # ST(i), relative to the reference's final TOP
    mode: str
    ulps: int = 0


@dataclass(frozen=True)
class Call:
    """A call of a game function's stub (gen_overrides.GAME_STUBS) that may
    be in the call log more or fewer times, anywhere: the logs compare
    equal without it (driver.cpp, J lines). The stub must take no result
    from the queue, so that the calls after it get the same results."""
    stub: str
    this: str | None  # the named global in ecx, for a thiscall stub
    args: tuple[int, ...]


@dataclass(frozen=True)
class Allow:
    kinds: int = 0
    fsw: int = 0  # x87 status word bits that may differ
    st: tuple[Tol, ...] = ()
    mem: tuple[tuple[int, int], ...] = ()  # (address of a float, ulps)
    calls: tuple[Call, ...] = ()


@dataclass(frozen=True)
class Known:
    pattern: str
    reason: str
    allow: Allow
    # Known-difference states in the default run on the Steam and on the GOG
    # release: more fail it, and so does none (a stale entry); 0 for entries
    # only larger runs need.
    states: int
    states_gog: int
    # The release whose binaries the pattern's addresses are in (variants.py),
    # or None for an entry that names no address.
    release: str | None = None


def tols(regs, mode: str, ulps: int = 0) -> tuple[Tol, ...]:
    return tuple(Tol(r, mode, ulps) for r in regs)


ANY = Allow(REGS | MEM | STATUS | ST | X87CTL, 0xFFFF)
CYRIX = "Cyrix CPU check: reads ZF after div, which is undefined; the lifter's result is the Intel one"
EXP_TABLE = "CRT exp() entry in the unused exp dispatch table: fscale results beyond the double exponent range"
EXP_CORE = "CRT exp() core: fscale results beyond the double exponent range"
FDIV = ("MSVC's Pentium FDIV workaround (_adj_fdiv, and %s, which spills two x87 operands as 80-bit values and "
        "calls it; inactive on correct CPUs): runs with 64-bit precision control and takes its operands on the x87 "
        "stack")
TRANSCENDENTAL = ("transcendental functions are computed with libm in double precision; the x87 keeps 64-bit "
                  "results and reduces large arguments with its own approximation of pi")

KNOWN: list[Known] = [
    Known(r"^(shld|shrd) r16, r16, imm \|", "shld/shrd with 16-bit operands are not translated (lift error, traps); "
          "the game has none", Allow(STATUS), 6624, 6624),
    Known(r"^function Civ3Conquests\.exe:00659350 \|", CYRIX, ANY, 24, 0, "steam"),
    Known(r"^override unit_type_read \| civ3_unit_type_read against Civ3Conquests\.exe:005f4d20$",
          "a list's first int that the file ends before is an uninitialised local's, which GOG's build keeps in the "
          "slot of the 0 and Steam's in the stream's argument slot; the hand-written one gives 0, and the game "
          "faults on such a scenario before it uses the list (int_list_read, docs/re/bic.md)",
          # 12 since the records cut short end their files (rules.py), which
          # made more of the states end a list early.
          Allow(MEM), 12, 0, "steam"),
    Known(r"^override unit_ai_(take_)?captive_home \| civ3_unit_ai_(take_)?captive_home against ",
          "where no path to a victory location of the captive's landmass was searched, the original's second pass "
          "compares the length of a path search that never ran, a local its builds keep in different slots of what "
          "earlier code left there (the game's bug); the hand-written one finds none then, and the way home with "
          "it (docs/re/units.md, \"The fleet's AI\")",
          # 76 and 75 since the AI's worlds keep their units on the map with
          # whole chains of units (#267), whose searches more of the states run.
          ANY, 76, 75),
    Known(r"^override unit_ai_(army|defence|offence|naval_transport) \| "
          r"civ3_unit_ai_(army|defence|offence|naval_transport) against ",
          "the same, for the move functions of the attackers, the defenders and the armies, which take a captive "
          "they carry home (bring_captive, in a game of Reverse Capture the Flag) through the captive's search, "
          "and of the transports, which head for its home's landmass",
          # 26 and 26 since the stubs answer as the game does (#270): the
          # transports' states, on the worlds that keep the invariants (#272),
          # reach the captive's home landmass in 3 of them.
          ANY, 26, 26),
    Known(r"^override map_make_regions \| civ3_map_make_regions against ",
          "a region's first choice at the map's edge reads the words its frame's end holds before any choice of "
          "the map wrote them, what the shuffle's last draw left there, which differs by release; a generated map "
          "has no land on its edge rows, and the hand-written one leaves what is there (docs/re/map.md, \"The "
          "land's terrain\")",
          # 27 and 26 since the generation's maps are ones the game makes (#267).
          Allow(MEM), 27, 26),
    Known(r"^override fighter_fight \| civ3_fighter_fight against ",
          "whether the attack's animation has started is a local the original tests before it first sets it, which "
          "GOG's build keeps in the slot of its copy of began and Steam's in a slot that holds what earlier code left "
          "there; the hand-written one starts it as began, and it decides only the animator's round pauses "
          "(docs/re/combat.md, \"The battle\")",
          Allow(calls=(Call("animator_wait", "tile_effects", (0x28A, 0)),)), 0, 0),
    Known(r"^override unit_step \| civ3_unit_step against ",
          "a defender in state 0xf gets as its animation's next kind a local of the battle's frame that the "
          "original never sets, which the hand-written battle reads where the original has it (fight.cpp's "
          "kind_at) and which holds what earlier code left there, the hand-written callees' leftovers on this "
          "side; only the animator reads the kind, and the UNIT record saves no animation (docs/re/combat.md, "
          "\"The battle\")",
          # 4 on Steam since the move worlds' escorters are the units that
          # escort, as a game's are (#268).
          Allow(MEM), 4, 0),
    Known(r"^override replay_(construct|add|destruct) \| civ3_replay_(construct|add|destruct) against ",
          "the replay log's constructor and the turns that replay_add and the log's clear make take a byte of the "
          "original's frame that nothing set (the log's 0x1c and each turn's 0x24), which neither the game nor a "
          "save reads (docs/re/saves.md, \"The replay log\"); the hand-written ones write none, and GOG's clear "
          "tail-jumps to the turn's addition, which takes it from another place",
          # Steam's 943 since the replays' states that crashed the original
          # or read unset bytes compare (#267, #268).
          Allow(MEM), 943, 991),
    Known(r"^function Civ3Conquests\.exe:00642320 \|", CYRIX, ANY, 0, 24, "gog"),
    Known(r"^function jgl\.dll:100574c1 \|", EXP_TABLE, ANY, 3, 0, "steam"),
    Known(r"^function jgl\.dll:100593e1 \|", EXP_TABLE, ANY, 0, 4, "gog"),
    Known(r"^function jgl\.dll:100578f0 \|", EXP_CORE, ANY, 4, 0, "steam"),
    Known(r"^function jgl\.dll:10059810 \|", EXP_CORE, ANY, 0, 3, "gog"),
    Known(r"^function jgl\.dll:(1005cf00|1005d6f1) \|", FDIV % "1005d6f1", ANY, 16, 0, "steam"),
    Known(r"^function jgl\.dll:(1005f230|1005fa21) \|", FDIV % "1005fa21", ANY, 0, 16, "gog"),
    Known(r"^block .*\bfld(pi|l2e|l2t|lg2|ln2)\b", "x87 constants have 64-bit precision on the x87, 53 bits in the "
          "double model (and results outside the double range)",
          Allow(FP_RANGE, st=tols(range(8), "ulps", 1) + tols(range(8), "range")), 0, 0),
    # GOG's default sample of blocks has one of jgl's exp() core (1005994a), whose fscale leaves the double range.
    Known(r"^block .*\bf(i?(add|sub|subr|mul|div|divr)p?|scale)\b", "x87 registers have a 15-bit exponent: "
          "results outside the double range (from random memory operands, or fscale) overflow, underflow or lose "
          "subnormal bits in the double model", Allow(FP_RANGE, st=tols(range(8), "range")), 0, 15),
    # x87 modelled with doubles.
    Known(r"^(x87 constants|fldpi|fldl2e|fldl2t|fldlg2|fldln2) \|", "x87 constants have 64-bit precision on the x87, "
          "53 bits in the double model (equal once rounded to a double)", Allow(st=tols([0], "nearest")), 336, 336),
    Known(r"^fild m64 above 2\^53 \|", "fild m64 of integers above 2^53: exact on the x87, rounded in the double "
          "model", Allow(st=tols([0], "nearest")), 47, 47),
    Known(r"^arithmetic under rounding mode [123] \|", "the double model rounds arithmetic results to nearest; the "
          "game changes the rounding control only around fistp (_ftol) and frndint (floor/ceil)",
          Allow(st=tols([0], "ulps", 1)), 334, 334),
    Known(r"^fst m32 rounding mode [123] \|", "the double model rounds float stores to nearest; the game changes "
          "the rounding control only around fistp (_ftol) and frndint (floor/ceil)", Allow(mem=((M1, 1),)), 46, 46),
    Known(r"^arithmetic with precision control 64 \|", "64-bit precision control is not modelled (the runtime "
          "warns); the game sets it only inside floor()/ceil() around exact operations",
          Allow(st=tols([0], "ulps", 1)), 202, 202),
    Known(r"^(arithmetic beyond the double exponent range|fscale exponent range) \|", "x87 registers have a 15-bit "
          "exponent: results outside the double range overflow, underflow or lose subnormal bits in the double "
          "model", Allow(st=tols([0], "range")), 32, 32),
    Known(r"^CRT exp\(\) core on the host CPU \|", "f2xm1 is approximated with pow(2, x) - 1 in double precision; "
          "the x87 result differs in the last bit for about 0.5% of arguments", Allow(st=tols([0], "ulps", 1)), 1, 1),
    Known(r"^(fsin|fcos)( out of range)? \|", TRANSCENDENTAL, Allow(st=tols([0], "trig", 1)), 210, 162),
    Known(r"^fptan \|", TRANSCENDENTAL, Allow(st=tols([1], "tan", 1)), 48, 48),
    Known(r"^fsincos \|", TRANSCENDENTAL, Allow(st=tols([0, 1], "trig", 1)), 48, 48),
    Known(r"^(fpatan|fyl2x) \|", TRANSCENDENTAL, Allow(st=tols([0], "ulps", 1)), 139, 139),
    Known(r"^fyl2xp1 \|", TRANSCENDENTAL, Allow(st=tols([0], "ulps", 2)), 47, 47),
    Known(r"^f2xm1 \|", TRANSCENDENTAL + "; f2xm1 is pow(2, x) - 1, which loses the low bits of small results",
          Allow(st=tols([0], "unit", 1)), 96, 96),
    Known(r"^fprem1? large quotients \|", "fprem/fprem1 quotient bits (C0, C3, C1) are exact only while the quotient "
          "is below 2^52; nothing in the game reads them", Allow(fsw=0x4300), 33, 33),
    Known(r"^fprem1? partial remainders \|", "fprem/fprem1 always compute the complete remainder; the x87 stops "
          "after 63 bits of exponent with C2=1, and the CRT loops until C2 clears (see the loop tests)",
          Allow(fsw=0x4700, st=tols([0], "any")), 96, 96),
]
_COMPILED = [(re.compile(k.pattern), k) for k in KNOWN]

# Tests ("<group> | <desc>") in which Unicorn disagrees with the host CPU,
# which only an x86-64 host can run as the reference (README.md).
_NEEDS_HOST_X87 = re.compile("|".join([
    r"^(f2xm1|fsin|fcos|fsincos|fptan|fpatan|fyl2x|fyl2xp1|fprem1?|ftst|fu?comp{0,2})[ _|]",
    r"^NaN propagation: two operands \|",
    r"^NaN propagation: one operand \| (fptan|fxtract)$",
    r"^NaN propagation: invalid operation \| (fsin|fcos|fsincos|fptan|fprem1?|fyl2x)$",
    r"^fscale \| fscale with st0=(-?0\.0, st1=inf|-?inf, st1=-inf)$",
    r"^fxtract \| fxtract with st0=(-?inf|nan)$",
    r"^CRT exp\(\) core on the host CPU \|",
]))


def needs_host_x87(group: str, desc: str) -> bool:
    return bool(_NEEDS_HOST_X87.search(f"{group} | {desc}"))


def applies(k: Known, release: str) -> bool:
    return k.release in (None, release)


def recorded_states(k: Known, release: str) -> int:
    return k.states_gog if release == "gog" else k.states


def match(group: str, desc: str, release: str) -> Known | None:
    s = f"{group} | {desc}"
    for pat, k in _COMPILED:
        if applies(k, release) and pat.search(s):
            return k
    return None


def spec_lines(a: Allow, places: dict[str, int] | None = None) -> list[str]:
    """The driver's spec lines for an allowance, with `places` the named
    globals' places in the tester (Call.this)."""
    out = [f"A {a.kinds:x} {a.fsw:x}"]
    out += [f"P {t.st:x} {MODES[t.mode]:x} {t.ulps:x}" for t in a.st]
    out += [f"Q {addr:x} {ulps:x}" for addr, ulps in a.mem]
    if a.calls:
        from .gen_overrides import LOG_COUNT, LOG_SIZE

        for c in a.calls:
            # The call as record() logs it: the stub's tag, ecx, the
            # arguments.
            words = [zlib.crc32(c.stub.encode())] + ([(places or {})[c.this]] if c.this else []) + list(c.args)
            out.append(f"J {LOG_COUNT:x} {LOG_SIZE:x} " + " ".join(f"{w & 0xFFFFFFFF:x}" for w in words))
    return out
