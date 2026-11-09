//! The known differences' table, its addresses as numbers (game_place's, M1): `known.rs` has what it means.

use super::*;

pub static KNOWN: &[Known] = &[
    Known {
        pattern: "^override military_advisor_mouse_move \\| civ3_military_advisor_mouse_move against ",
        reason: "the leaders' cursor set (0x28d34, by 0x0056fc52 on an earlier move) and no region under the pointer (0x0060f240 leaves the local unset, 0x0056fc04 taken): the original tests the unset local at 0x0056fe2b, whatever earlier code left, and keeps the cursor on 6 or 7; the rewrite takes no region and restores it (docs/re/departures.md, \"The military advisor's cursor\"); only the flag and the calls after it can change",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x28d34, size: 0x1 }], stub_traces: true, when: &[Ran { all: &[0x56fe2b], none: &[0x56fc0a], starts: &[] }], initial: &[InitialBytes { base: InitialBase::Reg("ecx"), data: b"\x01", offset: 0x28d34 }], known_fill: true, ..NONE },
        states: 273,
    },
    Known {
        pattern: "^override surface_text_width_n \\| civ3_surface_text_width_n against ",
        reason: "the short dropdown label repeats the nine-byte command skip at '=' and advances past its NUL; the original measures unset bytes, while the rewrite ends the label at the text's end (docs/re/departures.md, \"Drop-down labels that run past the text\"); only the width and measurement-call log can change",
        allow: Allow { regs: &["eax"], stub_traces: true, when: &[Ran { all: &[0x5fe745, 0x5fe780], none: &[], starts: &[] }], initial: &[InitialBytes { base: InitialBase::Field("esp", -24572), data: b"$DROPLINK1choice=target>~\x00", offset: 0x0 }], known_fill: true, ..NONE },
        states: 90,
    },
    Known {
        pattern: "^override surface_wrap_text \\| civ3_surface_wrap_text against ",
        reason: "the same exact short dropdown-label overrun, after the prefix fit on the line: end the label instead of wrapping unset bytes; only the returned split, remaining/cumulative width, dropdown state and measurement-call log can change (docs/re/departures.md, \"Drop-down labels that run past the text\")",
        allow: Allow { regs: &["eax"], ranges: &[Range { base: Base::Field("esp", -24568), offset: 0x0, size: 0x4 }, Range { base: Base::Reg("ecx"), offset: 0x48, size: 0x4 }, Range { base: Base::Zero, offset: 0x218ab2c0, size: 0x4 }], stub_traces: true, when: &[Ran { all: &[0x5fe3fa, 0x5fe41e], none: &[], starts: &[] }], initial: &[InitialBytes { base: InitialBase::Field("esp", -24572), data: b"$DROPLINK1choice=target>~\x00", offset: 0x0 }], known_fill: true, ..NONE },
        states: 86,
    },
    Known {
        pattern: "^override process_text_snippet \\| civ3_process_text_snippet against ",
        reason: "a numeric plural selector's first gender-dependent choice reads its unset gender local (0x0061c025); use masculine/0, docs/re/departures.md, \"The gender of a numeric selector\"; these generated selectors have one-character alternatives, so only output byte 0 changes",
        allow: Allow { ranges: &[Range { base: Base::Field("esp", -24568), offset: 0x0, size: 0x1 }], when: &[Ran { all: &[0x61c025, 0x61c105], none: &[0x61c061], starts: &[] }, Ran { all: &[0x61c025, 0x61c10e], none: &[0x61c061], starts: &[] }, Ran { all: &[0x61c025, 0x61c127], none: &[0x61c061], starts: &[] }], ..NONE },
        states: 14,
    },
    Known {
        pattern: "^(shld|shrd) r16, r16, imm \\|",
        reason: "shld/shrd with 16-bit operands are not translated (lift error, traps); the game has none",
        allow: Allow { kinds: 0x4, ..NONE },
        states: 6624,
    },
    Known {
        pattern: "^override edit_field_paint \\| civ3_edit_field_paint against ",
        reason: "a selection on one line of an edit field of several lines whose caret's line is scrolled out of view (the mouse's wheel, 0x006259e0): the original tints it at a top it reads from a local that it sets only where the caret's line is shown (0x00624307, read at 0x00624353 and in the tints from 0x00624691), which holds what earlier calls left on its stack; the rewrite takes that line's top as the caret's would be (docs/re/departures.md, \"The edit field's selection, scrolled out of view\"): only the tints' rectangles change, which the call log has; its change flag is clear (with it set, the paint first scrolls the caret's line into view)",
        allow: Allow { stub_traces: true, when: &[Ran { all: &[0x624353, 0x6245d8], none: &[], starts: &[] }], initial: &[InitialBytes { base: InitialBase::Reg("ecx"), data: b"\x00\x00\x00\x00", offset: 0x1938 }], known_fill: true, ..NONE },
        states: 12,
    },
    Known {
        pattern: "^override domestic_advisor_sort \\| civ3_domestic_advisor_sort against ",
        reason: "every city past the first pass's bound (9999): the original marks taken the row of a local it never set (written at 0x00521ff7, read at 0x00522017), here left at 0x300, a word past the list; the rewrite takes the first row, which the final copy overwrites (docs/re/departures.md, \"The advisors' sorts past their bounds\"): only that stray word differs",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x4680, size: 0x2 }], when: &[Ran { all: &[0x522017], none: &[0x521ff7], starts: &[] }], initial: &[InitialBytes { base: InitialBase::Reg("esp"), data: b"\x00\x03\x00\x00", offset: -0x6418 }], ..NONE },
        states: 6,
    },
    Known {
        pattern: "^override culture_advisor_sort \\| civ3_culture_advisor_sort against ",
        reason: "every city past the first pass's bound (99999999): the original marks taken the row of a local it never set (written at 0x004fc1cc, 0x004fc21e, 0x004fc294, 0x004fc31d, 0x004fc36f and 0x004fc41c, read at 0x004fc43f), here left at 0x300, a dword past the list; the rewrite takes the first row, which the final copy overwrites (docs/re/departures.md, \"The advisors' sorts past their bounds\"): only that stray dword differs",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x3550, size: 0x4 }], when: &[Ran { all: &[0x4fc43f], none: &[0x4fc1cc, 0x4fc21e, 0x4fc294, 0x4fc31d, 0x4fc36f, 0x4fc41c], starts: &[] }], initial: &[InitialBytes { base: InitialBase::Reg("esp"), data: b"\x00\x03\x00\x00", offset: -0x6418 }], ..NONE },
        states: 12,
    },
    Known {
        pattern: "^override unit_ai_captive_home \\| civ3_unit_ai_captive_home against ",
        reason: "the game's bug: where no path to a victory location of the unit's landmass was searched, the original's second pass compares the length a search that never ran left in its local; the hand-written one finds none then and asks nothing more (a departure the user chose, docs/re/departures.md, \"The captive's victory location\"), which changes its result and the calls of count_units_at's stub that the second pass makes",
        allow: Allow { regs: &["eax"], stub_traces: true, when: &[Ran { all: &[0x44f637], none: &[0x44f5b5], starts: &[] }], ..NONE },
        states: 38,
    },
    Known {
        pattern: "^override unit_ai_(take_captive_home|army|defence|offence) \\| civ3_unit_ai_(take_captive_home|army|defence|offence) against ",
        reason: "the same bug, through the captive's way home (take_captive_home, which the attackers, the defenders and the armies take with a captive in Reverse Capture the Flag): its choice decides the move that follows, the go-to's or the rest of the move function's",
        allow: Allow { kinds: 0x3, when: &[Ran { all: &[0x44f637], none: &[0x44f5b5], starts: &[] }], ..NONE },
        states: 324,
    },
    Known {
        pattern: "^override unit_ai_naval_transport \\| civ3_unit_ai_naval_transport against ",
        reason: "the same bug, where a transport carrying a captive heads for its home; and the port search's, which asks whether a captive is on the tile the last scan of the map ended on, unset where no scan ran, which the hand-written one takes as no tile (docs/re/departures.md, \"The naval transport's port search\"): either decides the move that follows",
        allow: Allow { kinds: 0x3, when: &[Ran { all: &[0x44f637], none: &[0x44f5b5], starts: &[] }, Ran { all: &[0x45b809], none: &[0x45a759, 0x45aa43, 0x45b06d], starts: &[] }], ..NONE },
        states: 10,
    },
    Known {
        pattern: "^override map_make_regions \\| civ3_map_make_regions against ",
        reason: "a deliberate departure (docs/re/departures.md, \"The map's first region choice\"): the map's first choice of a region with a neighbour off the map reads the words its frame's end holds before any choice of the map wrote them, what the shuffle's last draw left there, which the hand-written one takes as no region: in the states whose original skipped a neighbour off the map (a check's jump to 0x005ee99d, which the choice's own skips enter at 0x005ee995), the regions of the tiles and the landmasses' counts of them (the map's words at 0x3c and 0x38)",
        allow: Allow { ranges: &[Range { base: Base::Field("ecx", 0x3c), offset: 0x0, size: 0x20000 }, Range { base: Base::Field("ecx", 0x38), offset: 0x0, size: 0x20000 }], when: &[Ran { all: &[], none: &[], starts: &[0x5ee99d] }], ..NONE },
        states: 8,
    },
    Known {
        pattern: "^override shade_tables_make \\| civ3_shade_tables_make against ",
        reason: "the explosion palette's PCX not opened (pcx_read returns 6 at 0x005fc9dd before it gives the palette its entries, and palette_construct, 0x005fbfa0, leaves no jgl palette): the original skips the entries' call (0x0062c10e) and picks the colours from its RGB buffer unset, while the rewrite takes none (docs/re/departures.md, \"The shade tables without a palette\"); only the tables past the 15 shades (the heap from 0x241f0008, the end of 15 tables of 0x10000 bytes, to 0x24300008, the end of the 31 that 16 colours make and the 0x10000 bytes past it that the last one's RGB565 indices, of 16 bits, write in both), the heap's next block and the call log, whose operator new's size and pixel-format calls follow the tables' count, can change",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x2000001c, size: 0x4 }, Range { base: Base::Zero, offset: 0x241f0008, size: 0x110000 }], stub_traces: true, when: &[Ran { all: &[0x62c121], none: &[0x62c10e], starts: &[] }], initial: &[InitialBytes { base: InitialBase::Field("esp", -24572), data: b"\x00\x00\x00\x00", offset: 0x0 }], known_fill: true, ..NONE },
        states: 21,
    },
    Known {
        pattern: "^override replay_(construct|add|destruct) \\| civ3_replay_(construct|add|destruct) against ",
        reason: "the replay log's constructor and the turns that replay_add and the log's clear make take a byte of the original's frame that nothing set (the log's 0x1c and each turn's 0x24), which neither the game nor a save reads (replay_write and replay_turn_write, 0x0058b3a0 and 0x0058ade0, save neither); the hand-written ones write none, and the clear tail-jumps to the turn's addition, which takes it from another place: those bytes only",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x1c, size: 0x1 }, Range { base: Base::Vtable("replay_turn_vtable"), offset: 0x24, size: 0x1 }], ..NONE },
        states: 929,
    },
    Known {
        pattern: "^override serialize_game_data \\| civ3_serialize_game_data against ",
        reason: "the units a load makes: the unit's base constructor (unit_base_construct, 0x005b2850) copies a byte of its frame that nothing set into the escorters' vector's allocator (the unit's 0x21c), an empty class's byte that neither the game nor a save reads (the IDLS record is the vector's count and ids, and the value hash leaves the allocators out); the hand-written body calls the constructor from its entry esp, where the original's frame and its earlier calls' return addresses put other bytes: that byte of each unit only",
        allow: Allow { ranges: &[Range { base: Base::Vtable("unit_vtable"), offset: 0x21c, size: 0x1 }], ..NONE },
        states: 566,
    },
    Known {
        pattern: "^function Civ3Conquests\\.exe:00642320 \\|",
        reason: "Cyrix CPU check: reads ZF after div, which is undefined; the lifter's result is the Intel one, which the function returns in eax and keeps in its frame (the flags word it pushes with pushfw, and its local at [ebp-4])",
        allow: Allow { regs: &["eax"], ranges: &[Range { base: Base::Reg("esp"), offset: -24588, size: 0x8 }], ..NONE },
        states: 24,
    },
    Known {
        pattern: "^function jgl\\.dll:100593e1 \\|",
        reason: "CRT exp() entry in the unused exp dispatch table: fscale results beyond the double exponent range, and in range the double model's rounding of x * log2(e) before its split into an integer and a fraction, an error of about |x| ulps, which a result a double holds keeps under 768 (|x| < 745); and the low byte of the status word that fstsw stores at [ebp-0xa0], the sticky exception bits the model leaves clear: every reader in this code (0x100593f7 to 0x1005969d) takes the high byte at [ebp-0x9f]",
        allow: Allow { st: &[Tol { st: 0, mode: "range", ulps: 0 }, Tol { st: 0, mode: "ulps", ulps: 768 }], ranges: &[Range { base: Base::Reg("ebp"), offset: -0xa0, size: 0x1 }], ..NONE },
        states: 15,
    },
    Known {
        pattern: "^function jgl\\.dll:10059810 \\|",
        reason: "CRT exp() core: fscale results beyond the double exponent range",
        allow: Allow { st: &[Tol { st: 0, mode: "range", ulps: 0 }], ..NONE },
        states: 3,
    },
    Known {
        pattern: "^function jgl\\.dll:1005f230 \\|",
        reason: "MSVC's Pentium FDIV workaround (_adj_fdiv's divide), which the game never runs: its only way in, exp's divide (0x1005940f, through 0x1005fa21), takes it only where _adjust_fdiv (0x10070f54) is 1, which IsProcessorFeaturePresent(0) or the CRT's test divide (0x10051b30) makes only on a Pentium with the FDIV bug. The tester gives it two 80-bit operands from its random stack, which the double model cannot hold: unnormals, which the x87 rejects with its default NaN and the model reads as numbers, and exponents beyond the double range, which overflow or underflow; any value in ST(0)",
        allow: Allow { st: &[Tol { st: 0, mode: "any", ulps: 0 }], ..NONE },
        states: 12,
    },
    Known {
        pattern: "^function jgl\\.dll:1005fa21 \\|",
        reason: "MSVC's Pentium FDIV workaround's entry that spills two x87 operands as 80-bit values and divides them (0x1005fa21, never run, as _adj_fdiv's divide): the divide runs with 64-bit precision control, which the double model rounds to 53 bits",
        allow: Allow { st: &[Tol { st: 0, mode: "ulps", ulps: 1 }], ..NONE },
        states: 0,
    },
    Known {
        pattern: "^function Civ3Conquests\\.exe:00652cc2 \\|",
        reason: "fnstsw ax exposes the sticky exception bits and C1, which the model does not keep, in al and bit 9 of eax: the CRT's raising of a floating-point exception does fstsw ax only to wait for it, reads nothing of it, and all five callers (0x00652830, 0x0065284a, 0x0065286c, 0x006529ff, 0x00652a16) overwrite eax before they read it (0x00652872, 0x00652a1f)",
        allow: Allow { reg_bits: &[("eax", 0x2FF)], ..NONE },
        states: 7,
    },
    Known {
        pattern: "^function jgl\\.dll:10050b25 \\|",
        reason: "fnstsw ax exposes the sticky exception bits and C1, which the model does not keep, in al and bit 9 of eax: pow's test of an integer exponent gives its answer in cl and reads ah through sahf, which takes neither (C1 is no flag's); both callers (0x10050aa8, 0x10050b02) go on with cl, and eax is overwritten (0x10050aca, 0x10050b1b, 0x100598ff) or dies at pow's return, whose result is in ST(0) (0x100598ae)",
        allow: Allow { reg_bits: &[("eax", 0x2FF)], ..NONE },
        states: 15,
    },
    Known {
        pattern: "^block .*\\bfld(pi|l2e|l2t|lg2|ln2)\\b",
        reason: "x87 constants have 64-bit precision on the x87, 53 bits in the double model (and results outside the double range)",
        allow: Allow { kinds: 0x20, st: &[Tol { st: 0, mode: "ulps", ulps: 1 }, Tol { st: 1, mode: "ulps", ulps: 1 }, Tol { st: 2, mode: "ulps", ulps: 1 }, Tol { st: 3, mode: "ulps", ulps: 1 }, Tol { st: 4, mode: "ulps", ulps: 1 }, Tol { st: 5, mode: "ulps", ulps: 1 }, Tol { st: 6, mode: "ulps", ulps: 1 }, Tol { st: 7, mode: "ulps", ulps: 1 }, Tol { st: 0, mode: "range", ulps: 0 }, Tol { st: 1, mode: "range", ulps: 0 }, Tol { st: 2, mode: "range", ulps: 0 }, Tol { st: 3, mode: "range", ulps: 0 }, Tol { st: 4, mode: "range", ulps: 0 }, Tol { st: 5, mode: "range", ulps: 0 }, Tol { st: 6, mode: "range", ulps: 0 }, Tol { st: 7, mode: "range", ulps: 0 }], ..NONE },
        states: 0,
    },
    Known {
        pattern: "^block .*\\bf(i?(add|sub|subr|mul|div|divr)p?|scale)\\b",
        reason: "x87 registers have a 15-bit exponent: results outside the double range (from random memory operands, or fscale) overflow, underflow or lose subnormal bits in the double model",
        allow: Allow { kinds: 0x20, st: &[Tol { st: 0, mode: "range", ulps: 0 }, Tol { st: 1, mode: "range", ulps: 0 }, Tol { st: 2, mode: "range", ulps: 0 }, Tol { st: 3, mode: "range", ulps: 0 }, Tol { st: 4, mode: "range", ulps: 0 }, Tol { st: 5, mode: "range", ulps: 0 }, Tol { st: 6, mode: "range", ulps: 0 }, Tol { st: 7, mode: "range", ulps: 0 }], ..NONE },
        states: 15,
    },
    Known {
        pattern: "^(x87 constants|fldpi|fldl2e|fldl2t|fldlg2|fldln2) \\|",
        reason: "x87 constants have 64-bit precision on the x87, 53 bits in the double model (equal once rounded to a double)",
        allow: Allow { st: &[Tol { st: 0, mode: "nearest", ulps: 0 }], ..NONE },
        states: 336,
    },
    Known {
        pattern: "^fild m64 above 2\\^53 \\|",
        reason: "fild m64 of integers above 2^53: exact on the x87, rounded in the double model",
        allow: Allow { st: &[Tol { st: 0, mode: "nearest", ulps: 0 }], ..NONE },
        states: 47,
    },
    Known {
        pattern: "^arithmetic under rounding mode [123] \\|",
        reason: "the double model rounds arithmetic results to nearest; the game changes the rounding control only around fistp (_ftol) and frndint (floor/ceil)",
        allow: Allow { st: &[Tol { st: 0, mode: "ulps", ulps: 1 }], ..NONE },
        states: 334,
    },
    Known {
        pattern: "^fst m32 rounding mode [123] \\|",
        reason: "the double model rounds float stores to nearest; the game changes the rounding control only around fistp (_ftol) and frndint (floor/ceil)",
        allow: Allow { mem: &[(0x21000200, 1)], ..NONE },
        states: 46,
    },
    Known {
        pattern: "^arithmetic with precision control 64 \\|",
        reason: "64-bit precision control is not modelled (the runtime warns); the game sets it only inside floor()/ceil() around exact operations",
        allow: Allow { st: &[Tol { st: 0, mode: "ulps", ulps: 1 }], ..NONE },
        states: 202,
    },
    Known {
        pattern: "^(arithmetic beyond the double exponent range|fscale exponent range) \\|",
        reason: "x87 registers have a 15-bit exponent: results outside the double range overflow, underflow or lose subnormal bits in the double model",
        allow: Allow { st: &[Tol { st: 0, mode: "range", ulps: 0 }], ..NONE },
        states: 32,
    },
    Known {
        pattern: "^CRT exp\\(\\) core on the host CPU \\|",
        reason: "f2xm1 is approximated with pow(2, x) - 1 in double precision; the x87 result differs in the last bit for about 0.5% of arguments",
        allow: Allow { st: &[Tol { st: 0, mode: "ulps", ulps: 1 }], ..NONE },
        states: 1,
    },
    Known {
        pattern: "^(fsin|fcos)( out of range)? \\|",
        reason: "transcendental functions are computed with libm in double precision; the x87 keeps 64-bit results and reduces large arguments with its own approximation of pi",
        allow: Allow { st: &[Tol { st: 0, mode: "trig", ulps: 1 }], ..NONE },
        states: 162,
    },
    // What fnstsw and sahf leave of the same instructions: the reference is the hardware's
    // 64-bit result, the lifted code's libm's double.
    Known {
        pattern: "^(fxam ; )?(fsin|fcos) \\+ fnstsw ax ; sahf \\|",
        reason: "transcendental functions are computed with libm in double precision; the x87 keeps 64-bit results and reduces large arguments with its own approximation of pi",
        allow: Allow { st: &[Tol { st: 0, mode: "trig", ulps: 1 }], ..NONE },
        states: 746,
    },
    Known {
        pattern: "^fptan \\|",
        reason: "transcendental functions are computed with libm in double precision; the x87 keeps 64-bit results and reduces large arguments with its own approximation of pi",
        allow: Allow { st: &[Tol { st: 1, mode: "tan", ulps: 1 }], ..NONE },
        states: 48,
    },
    Known {
        pattern: "^fsincos \\|",
        reason: "transcendental functions are computed with libm in double precision; the x87 keeps 64-bit results and reduces large arguments with its own approximation of pi",
        allow: Allow { st: &[Tol { st: 0, mode: "trig", ulps: 1 }, Tol { st: 1, mode: "trig", ulps: 1 }], ..NONE },
        states: 48,
    },
    Known {
        pattern: "^(fpatan|fyl2x) \\|",
        reason: "transcendental functions are computed with libm in double precision; the x87 keeps 64-bit results and reduces large arguments with its own approximation of pi",
        allow: Allow { st: &[Tol { st: 0, mode: "ulps", ulps: 1 }], ..NONE },
        states: 139,
    },
    Known {
        pattern: "^fyl2xp1 \\|",
        reason: "transcendental functions are computed with libm in double precision; the x87 keeps 64-bit results and reduces large arguments with its own approximation of pi",
        allow: Allow { st: &[Tol { st: 0, mode: "ulps", ulps: 2 }], ..NONE },
        states: 47,
    },
    Known {
        pattern: "^f2xm1 \\|",
        reason: "transcendental functions are computed with libm in double precision; the x87 keeps 64-bit results and reduces large arguments with its own approximation of pi; f2xm1 is pow(2, x) - 1, which loses the low bits of small results",
        allow: Allow { st: &[Tol { st: 0, mode: "unit", ulps: 1 }], ..NONE },
        states: 96,
    },
    Known {
        pattern: "^fprem1? large quotients \\|",
        reason: "fprem/fprem1 quotient bits (C0, C3, C1) are exact only while the quotient is below 2^52; nothing in the game reads them",
        allow: Allow { fsw: 0x4300, ..NONE },
        states: 33,
    },
    Known {
        pattern: "^fprem1? partial remainders \\|",
        reason: "fprem/fprem1 always compute the complete remainder; the x87 stops after 63 bits of exponent with C2=1, and the CRT loops until C2 clears (see the loop tests)",
        allow: Allow { fsw: 0x4700, st: &[Tol { st: 0, mode: "any", ulps: 0 }], ..NONE },
        states: 96,
    },
];

