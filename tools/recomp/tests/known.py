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

import itertools
import re
import zlib
from dataclasses import dataclass

from .gen_x87 import M1
from .templates import ESP_SHIFT
from .harness import game_place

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


REG_NAMES = ("eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi")  # driver.cpp: kRegNames


@dataclass(frozen=True)
class Range:
    """Memory that may differ: `size` bytes from `offset` past a base, which
    is 0 (None), a register's value in the state (its name), the dword at an
    address after the original's run (an int), the dword at a register's
    value plus an offset after it ((name, offset)), or any object whose
    vtable is a named global's place in the tester ("vtable:<global>")."""
    base: str | int | tuple[str, int] | None
    offset: int
    size: int


@dataclass(frozen=True)
class Ran:
    """A precondition of the allowance, shown by the original's own run of
    a state: it ran every game address of `all` and none of `none`, in any
    copy of their functions in the test's code."""
    all: tuple[int, ...]
    none: tuple[int, ...] = ()
    # Addresses that a block it ran starts at: reached by a jump, not by
    # running on from the code before.
    starts: tuple[int, ...] = ()


@dataclass(frozen=True)
class InitialBytes:
    """Exact bytes through an initial register pointer, or through the pointer
    stored at (initial register + offset). The second form names stack arguments.
    Matching includes any supplied NUL, so a longer string does not qualify."""
    base: str | tuple[str, int]
    data: bytes
    offset: int = 0


@dataclass(frozen=True)
class Allow:
    kinds: int = 0
    fsw: int = 0  # x87 status word bits that may differ
    st: tuple[Tol, ...] = ()
    mem: tuple[tuple[int, int], ...] = ()  # (address of a float, ulps)
    calls: tuple[Call, ...] = ()
    regs: tuple[str, ...] = ()  # general registers that may differ
    reg_bits: tuple[tuple[str, int], ...] = ()  # bits of a general register that may differ
    ranges: tuple[Range, ...] = ()
    # What a game function's stubs leave of the calls they took
    # (gen_overrides.record): the call log, its header, the queue's next
    # result and count_units_at's last count.
    stub_traces: bool = False
    # The states the allowance holds in: those that one of these shows the
    # precondition in (all states where there is none).
    when: tuple[Ran, ...] = ()
    # Every initial-input condition must hold, as well as a Ran alternative.
    initial: tuple[InitialBytes, ...] = ()
    # Also classify the original's two-fill difference, with these same
    # exact inputs/path and only its named registers and memory ranges.
    known_fill: bool = False


@dataclass(frozen=True)
class Known:
    pattern: str
    reason: str
    allow: Allow
    # Known-difference states in the default run: more fail it, and so does
    # none (a stale entry); 0 for entries only larger runs need.
    states: int


def tols(regs, mode: str, ulps: int = 0) -> tuple[Tol, ...]:
    return tuple(Tol(r, mode, ulps) for r in regs)


ANY = Allow(REGS | MEM | STATUS | ST | X87CTL, 0xFFFF)
# The captive's victory location (0x0044f400) ran its second pass's body
# with no path searched in the call (docs/re/departures.md, "The captive's victory location").
CAPTIVE_UNSEARCHED = Ran((0x0044F637,), (0x0044F5B5,))
# The naval transport's port search (0x0045a170) asked after the tile of
# the last scan of the map, and none of its three scans ran.
PORT_UNSCANNED = Ran((0x0045B809,), (0x0045A759, 0x0045AA43, 0x0045B06D))
CYRIX = ("Cyrix CPU check: reads ZF after div, which is undefined; the lifter's result is the Intel one, which the "
         "function returns in eax and keeps in its frame (the flags word it pushes with pushfw, and its local at "
         "[ebp-4])")
EXP_TABLE = ("CRT exp() entry in the unused exp dispatch table: fscale results beyond the double exponent range, and "
             "in range the double model's rounding of x * log2(e) before its split into an integer and a fraction, "
             "an error of about |x| ulps, which a result a double holds keeps under 768 (|x| < 745); and the low byte "
             "of the status word that fstsw stores at [ebp-0xa0], the sticky exception bits the model leaves clear: "
             "every reader in this code (0x100593f7 to 0x1005969d) takes the high byte at [ebp-0x9f]")
RAISE_FP = ("fnstsw ax exposes the sticky exception bits and C1, which the model does not keep, in al and bit 9 of "
            "eax: the CRT's raising of a floating-point exception does fstsw ax only to wait for it, reads nothing of "
            "it, and all five callers (0x00652830, 0x0065284a, 0x0065286c, 0x006529ff, 0x00652a16) overwrite eax "
            "before they read it (0x00652872, 0x00652a1f)")
POW_INTEGER = ("fnstsw ax exposes the sticky exception bits and C1, which the model does not keep, in al and bit 9 of "
               "eax: pow's test of an integer exponent gives its answer in cl and reads ah through sahf, which takes "
               "neither (C1 is no flag's); both callers (0x10050aa8, 0x10050b02) go on with cl, and eax is overwritten "
               "(0x10050aca, 0x10050b1b, 0x100598ff) or dies at pow's return, whose result is in ST(0) (0x100598ae)")
EXP_CORE = "CRT exp() core: fscale results beyond the double exponent range"
FDIV = ("MSVC's Pentium FDIV workaround (_adj_fdiv's divide), which the game never runs: its only way in, exp's "
        "divide (0x1005940f, through 0x1005fa21), takes it only where _adjust_fdiv (0x10070f54) is 1, which "
        "IsProcessorFeaturePresent(0) or the CRT's test divide (0x10051b30) makes only on a Pentium with the FDIV "
        "bug. The tester gives it two 80-bit operands from its random stack, which the double model cannot hold: "
        "unnormals, which the x87 rejects with its default NaN and the model reads as numbers, and exponents "
        "beyond the double range, which overflow or underflow; any value in ST(0)")
FDIV_SPILL = ("MSVC's Pentium FDIV workaround's entry that spills two x87 operands as 80-bit values and divides them "
              "(0x1005fa21, never run, as _adj_fdiv's divide): the divide runs with 64-bit precision control, "
              "which the double model rounds to 53 bits")
TRANSCENDENTAL = ("transcendental functions are computed with libm in double precision; the x87 keeps 64-bit "
                  "results and reduces large arguments with its own approximation of pi")

KNOWN: list[Known] = [
    Known(r"^override surface_text_width_n \| civ3_surface_text_width_n against ",
          "the short dropdown label repeats the nine-byte command skip at '=' and advances past its NUL; "
          "the original measures unset bytes, while the rewrite ends the label at the text's end "
          "(docs/re/departures.md, \"Drop-down labels that run past the text\"); only the width and "
          "measurement-call log can change",
          Allow(regs=("eax",), stub_traces=True, when=(Ran((0x005fe745, 0x005fe780)),),
                initial=(InitialBytes(("esp", 4 - ESP_SHIFT), b"$DROPLINK1choice=target>~\0"),),
                known_fill=True), 90),
    Known(r"^override surface_wrap_text \| civ3_surface_wrap_text against ",
          "the same exact short dropdown-label overrun, after the prefix fit on the line: end the label "
          "instead of wrapping unset bytes; only the returned split, remaining/cumulative width, dropdown state "
          "and measurement-call log can change (docs/re/departures.md, \"Drop-down labels that run past the text\")",
          Allow(regs=("eax",), stub_traces=True,
                ranges=(Range(("esp", 8 - ESP_SHIFT), 0, 4), Range("ecx", 0x48, 4),
                        Range(None, game_place(0x00cab2c0), 4)),
                when=(Ran((0x005fe3fa, 0x005fe41e)),),
                initial=(InitialBytes(("esp", 4 - ESP_SHIFT), b"$DROPLINK1choice=target>~\0"),),
                known_fill=True), 86),
    Known(r"^override process_text_snippet \| civ3_process_text_snippet against ",
          "a numeric plural selector's first gender-dependent choice reads its unset gender local "
          "(0x0061c025); use masculine/0, docs/re/departures.md, \"The gender of a numeric selector\"; these generated "
          "selectors have one-character alternatives, so only output byte 0 changes",
          Allow(ranges=(Range(("esp", 8 - ESP_SHIFT), 0, 1),),
                when=(Ran((0x0061c025, 0x0061c105), (0x0061c061,)),
                      Ran((0x0061c025, 0x0061c10e), (0x0061c061,)),
                      Ran((0x0061c025, 0x0061c127), (0x0061c061,)))), 14),
    Known(r"^(shld|shrd) r16, r16, imm \|", "shld/shrd with 16-bit operands are not translated (lift error, traps); "
          "the game has none", Allow(STATUS), 6624),
    Known(r"^override edit_field_paint \| civ3_edit_field_paint against ",
          "a selection on one line of an edit field of several lines whose caret's line is scrolled out of view "
          "(the mouse's wheel, 0x006259e0): the original tints it at a top it reads from a local that it sets only "
          "where the caret's line is shown (0x00624307, read at 0x00624353 and in the tints from 0x00624691), "
          "which holds what earlier calls left on its stack; the rewrite takes that line's top as the caret's "
          "would be (docs/re/departures.md, \"The edit field's selection, scrolled out of view\"): only the tints' "
          "rectangles change, "
          "which the call log has; its change flag is clear (with it set, the paint first scrolls the caret's line "
          "into view)",
          Allow(stub_traces=True, when=(Ran((0x00624353, 0x006245d8)),),
                initial=(InitialBytes("ecx", b"\0\0\0\0", 0x1938),), known_fill=True), 12),
    Known(r"^override unit_ai_captive_home \| civ3_unit_ai_captive_home against ",
          "the game's bug: where no path to a victory location of the unit's landmass was searched, the original's "
          "second pass compares the length a search that never ran left in its local; the hand-written one finds "
          "none then and asks nothing more (a departure the user chose, docs/re/departures.md, "
          "\"The captive's victory location\"), "
          "which changes its result and the calls of count_units_at's stub that the second pass makes",
          Allow(regs=("eax",), stub_traces=True, when=(CAPTIVE_UNSEARCHED,)), 35),
    Known(r"^override unit_ai_(take_captive_home|army|defence|offence) \| "
          r"civ3_unit_ai_(take_captive_home|army|defence|offence) against ",
          "the same bug, through the captive's way home (take_captive_home, which the attackers, the defenders and "
          "the armies take with a captive in Reverse Capture the Flag): its choice decides the move that follows, "
          "the go-to's or the rest of the move function's",
          # take_captive_home 28, army 52, defence 153 and offence 88.
          Allow(REGS | MEM, when=(CAPTIVE_UNSEARCHED,)), 321),
    Known(r"^override unit_ai_naval_transport \| civ3_unit_ai_naval_transport against ",
          "the same bug, where a transport carrying a captive heads for its home; and the port search's, which asks "
          "whether a captive is on the tile the last scan of the map ended on, unset where no scan ran, which the "
          "hand-written one takes as no tile (docs/re/departures.md, \"The naval transport's port search\"): "
          "either decides the move that "
          "follows",
          Allow(REGS | MEM, when=(CAPTIVE_UNSEARCHED, PORT_UNSCANNED)), 11),
    Known(r"^override map_make_regions \| civ3_map_make_regions against ",
          "a deliberate departure (docs/re/departures.md, \"The map's first region choice\"): the "
          "map's first choice of a region with a neighbour off the map reads the words its frame's end holds "
          "before any choice of the map wrote them, what the shuffle's last draw left there, which the "
          "hand-written one takes as no region: in the states whose original skipped a neighbour off the map (a "
          "check's jump to "
          "0x005ee99d, which the choice's own skips enter at 0x005ee995), the regions of the tiles and the "
          "landmasses' counts of them (the map's words at 0x3c and 0x38)",
          Allow(ranges=(Range(("ecx", 0x3C), 0, 0x20000), Range(("ecx", 0x38), 0, 0x20000)),
                when=(Ran((), starts=(0x005EE99D,)),)), 8),
    Known(r"^override replay_(construct|add|destruct) \| civ3_replay_(construct|add|destruct) against ",
          "the replay log's constructor and the turns that replay_add and the log's clear make take a byte of the "
          "original's frame that nothing set (the log's 0x1c and each turn's 0x24), which neither the game nor a "
          "save reads (replay_write and replay_turn_write, 0x0058b3a0 and 0x0058ade0, save neither); the "
          "hand-written ones write none, and the clear "
          "tail-jumps to the turn's addition, which takes it from another place: those bytes only",
          # replay_add 847 and replay_construct 82.
          Allow(ranges=(Range("ecx", 0x1C, 1), Range("vtable:replay_turn_vtable", 0x24, 1))), 929),
    # The function's frame is below the tests' shifted stack (templates.ESP_SHIFT): its local and the flags
    # word, 0xc and 8 below the return address the call pushes there.
    Known(r"^function Civ3Conquests\.exe:00642320 \|", CYRIX,
          Allow(regs=("eax",), ranges=(Range("esp", -(ESP_SHIFT + 0xC), 8),)), 24),
    Known(r"^function jgl\.dll:100593e1 \|", EXP_TABLE,
          Allow(st=tols([0], "range") + tols([0], "ulps", 768), ranges=(Range("ebp", -0xA0, 1),)), 15),
    Known(r"^function jgl\.dll:10059810 \|", EXP_CORE, Allow(st=tols([0], "range")), 3),
    Known(r"^function jgl\.dll:1005f230 \|", FDIV, Allow(st=tols([0], "any")), 12),
    Known(r"^function jgl\.dll:1005fa21 \|", FDIV_SPILL, Allow(st=tols([0], "ulps", 1)), 0),
    Known(r"^function Civ3Conquests\.exe:00652cc2 \|", RAISE_FP, Allow(reg_bits=(("eax", 0x2FF),)), 7),
    Known(r"^function jgl\.dll:10050b25 \|", POW_INTEGER, Allow(reg_bits=(("eax", 0x2FF),)), 15),
    Known(r"^block .*\bfld(pi|l2e|l2t|lg2|ln2)\b", "x87 constants have 64-bit precision on the x87, 53 bits in the "
          "double model (and results outside the double range)",
          Allow(FP_RANGE, st=tols(range(8), "ulps", 1) + tols(range(8), "range")), 0),
    # The default sample of blocks has one of jgl's exp() core (1005994a), whose fscale leaves the double range.
    Known(r"^block .*\bf(i?(add|sub|subr|mul|div|divr)p?|scale)\b", "x87 registers have a 15-bit exponent: "
          "results outside the double range (from random memory operands, or fscale) overflow, underflow or lose "
          "subnormal bits in the double model", Allow(FP_RANGE, st=tols(range(8), "range")), 15),
    # x87 modelled with doubles.
    Known(r"^(x87 constants|fldpi|fldl2e|fldl2t|fldlg2|fldln2) \|", "x87 constants have 64-bit precision on the x87, "
          "53 bits in the double model (equal once rounded to a double)", Allow(st=tols([0], "nearest")), 336),
    Known(r"^fild m64 above 2\^53 \|", "fild m64 of integers above 2^53: exact on the x87, rounded in the double "
          "model", Allow(st=tols([0], "nearest")), 47),
    Known(r"^arithmetic under rounding mode [123] \|", "the double model rounds arithmetic results to nearest; the "
          "game changes the rounding control only around fistp (_ftol) and frndint (floor/ceil)",
          Allow(st=tols([0], "ulps", 1)), 334),
    Known(r"^fst m32 rounding mode [123] \|", "the double model rounds float stores to nearest; the game changes "
          "the rounding control only around fistp (_ftol) and frndint (floor/ceil)", Allow(mem=((M1, 1),)), 46),
    Known(r"^arithmetic with precision control 64 \|", "64-bit precision control is not modelled (the runtime "
          "warns); the game sets it only inside floor()/ceil() around exact operations",
          Allow(st=tols([0], "ulps", 1)), 202),
    Known(r"^(arithmetic beyond the double exponent range|fscale exponent range) \|", "x87 registers have a 15-bit "
          "exponent: results outside the double range overflow, underflow or lose subnormal bits in the double "
          "model", Allow(st=tols([0], "range")), 32),
    Known(r"^CRT exp\(\) core on the host CPU \|", "f2xm1 is approximated with pow(2, x) - 1 in double precision; "
          "the x87 result differs in the last bit for about 0.5% of arguments", Allow(st=tols([0], "ulps", 1)), 1),
    Known(r"^(fsin|fcos)( out of range)? \|", TRANSCENDENTAL, Allow(st=tols([0], "trig", 1)), 162),
    # What fnstsw and sahf leave of the same instructions: the reference is the hardware's 64-bit result, the lifted
    # code's libm's double.
    Known(r"^(fxam ; )?(fsin|fcos) \+ fnstsw ax ; sahf \|", TRANSCENDENTAL, Allow(st=tols([0], "trig", 1)), 746),
    Known(r"^fptan \|", TRANSCENDENTAL, Allow(st=tols([1], "tan", 1)), 48),
    Known(r"^fsincos \|", TRANSCENDENTAL, Allow(st=tols([0, 1], "trig", 1)), 48),
    Known(r"^(fpatan|fyl2x) \|", TRANSCENDENTAL, Allow(st=tols([0], "ulps", 1)), 139),
    Known(r"^fyl2xp1 \|", TRANSCENDENTAL, Allow(st=tols([0], "ulps", 2)), 47),
    Known(r"^f2xm1 \|", TRANSCENDENTAL + "; f2xm1 is pow(2, x) - 1, which loses the low bits of small results",
          Allow(st=tols([0], "unit", 1)), 96),
    Known(r"^fprem1? large quotients \|", "fprem/fprem1 quotient bits (C0, C3, C1) are exact only while the quotient "
          "is below 2^52; nothing in the game reads them", Allow(fsw=0x4300), 33),
    Known(r"^fprem1? partial remainders \|", "fprem/fprem1 always compute the complete remainder; the x87 stops "
          "after 63 bits of exponent with C2=1, and the CRT loops until C2 clears (see the loop tests)",
          Allow(fsw=0x4700, st=tols([0], "any")), 96),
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


def match(group: str, desc: str) -> Known | None:
    s = f"{group} | {desc}"
    for pat, k in _COMPILED:
        if pat.search(s):
            return k
    return None


def spec_lines(a: Allow, places: dict[str, int] | None = None, copies=()) -> list[str]:
    """The driver's spec lines for an allowance, with `places` the named
    globals' places in the tester (Call.this) and `copies` the copies of
    game functions in the test's code (harness.copies_of), where Ran's
    addresses are."""
    out = [f"A {a.kinds:x} {a.fsw:x}"]
    if a.known_fill:
        if not a.initial or not a.when or a.kinds or a.fsw or a.st or a.mem or a.calls:
            raise ValueError("a known fill needs exact initial bytes and a path, and only named register/range outputs")
        if any(isinstance(r.base, str) and r.base.startswith("vtable:") for r in a.ranges):
            raise ValueError("a known fill names exact output ranges, not every object of a class")
        out.append("f")
    out += [f"P {t.st:x} {MODES[t.mode]:x} {t.ulps:x}" for t in a.st]
    out += [f"Q {addr:x} {ulps:x}" for addr, ulps in a.mem]
    if a.regs:
        out.append(f"r {sum(1 << REG_NAMES.index(r) for r in a.regs):x}")
    out += [f"x {REG_NAMES.index(r):x} {bits:x}" for r, bits in a.reg_bits]
    for condition in a.initial:
        if not condition.data:
            raise ValueError("an initial-byte condition must match at least one byte")
        if isinstance(condition.base, tuple):
            reg, offset = condition.base
            base = f"i{REG_NAMES.index(reg):x}:{offset & 0xFFFFFFFF:x}"
        else:
            base = f"r{REG_NAMES.index(condition.base):x}"
        out.append(f"b {base} {condition.offset & 0xFFFFFFFF:x} {condition.data.hex()}")
    ranges = list(a.ranges)
    if a.stub_traces:
        # Imported here, once the tester has put its compiled modules in place.
        from .gen_overrides import LOG_COUNT, LOG_END, LOG_SIZE, RESULTS, UNITS_COUNTED

        ranges += [Range(None, LOG_COUNT, 0xC), Range(LOG_END, -LOG_SIZE, LOG_SIZE), Range(None, RESULTS, 4),
                   Range(None, UNITS_COUNTED, 4)]
    for r in ranges:
        if r.base is None:
            base = "a"
        elif isinstance(r.base, tuple):
            base = f"i{REG_NAMES.index(r.base[0]):x}:{r.base[1]:x}"
        elif isinstance(r.base, int):
            base = f"p{r.base:x}"
        elif r.base.startswith("vtable:"):
            # A test without the global has no such object.
            if r.base[7:] not in (places or {}):
                continue
            base = f"o{places[r.base[7:]]:x}"
        else:
            base = f"r{REG_NAMES.index(r.base):x}"
        out.append(f"m {base} {r.offset & 0xFFFFFFFF:x} {r.size:x}")
    for r in a.when:
        def code(game: int) -> list[int]:
            return [s.entry - s.copy_of[1] + game - s.copy_of[0] for s in copies
                    if s.copy_of[0] <= game < s.copy_of[0] + s.copy_of[2]]
        need = [code(g) for g in r.all] + [code(g) for g in r.starts]
        # A precondition whose code the test has no copy of holds in no
        # state; a ruled-out address without a copy never runs.
        if any(not c for c in need):
            raise ValueError(f"no copy of {[hex(g) for g, c in zip(r.all, need) if not c]} in the test's code")
        # Any copy may be the one the state runs: a c line for each, and the
        # ruled-out addresses in none of them.
        none = " ".join(f"{x:x}" for g in r.none for x in code(g))
        out += ["c " + " ".join(f"{x:x}" if k < len(r.all) else f"={x:x}" for k, x in enumerate(pick)) + " / " + none
                for pick in itertools.product(*need)]
    if a.calls:
        from .gen_overrides import LOG_COUNT, LOG_SIZE

        for c in a.calls:
            # The call as record() logs it: the stub's tag, ecx, the
            # arguments.
            words = [zlib.crc32(c.stub.encode())] + ([(places or {})[c.this]] if c.this else []) + list(c.args)
            out.append(f"J {LOG_COUNT:x} {LOG_SIZE:x} " + " ".join(f"{w & 0xFFFFFFFF:x}" for w in words))
    return out
