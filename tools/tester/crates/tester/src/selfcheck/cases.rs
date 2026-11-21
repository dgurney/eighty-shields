//! Tests with known outcomes, through the real harness and driver: which states count as
//! compared, that a test that compares nothing fails, that a known difference allows
//! exactly what its entry says, which lifter warnings fail a run, that objects are
//! rebuilt when a header they include changes, the fill check, and that the flag-passing
//! edge cases catch lifter bugs planted in them.

use super::patch::Patches;
use super::report;
use crate::cxx::{self, HandWritten, Job};
use crate::work::{self, Results, Shared, TestSlot};
use civ3_engine::results::Counts;
use civ3_gen::build::{self, link_variants};
use civ3_gen::harness::{self as h, Con, Snip, Snippet, StateGen, Test, CODE_BASE, DATA, EAX, EBX, ECX, OPT_COVER, OPT_FUNC, OPT_X87};
use civ3_gen::gen_x87::M1;
use civ3_gen::known::{self, Allow, Base, InitialBase, InitialBytes, Known, Ran, Range, Tol, FP_RANGE, MEM, STATUS};
use civ3_gen::state::X87;
use civ3_gen::templates as t;
use civ3_gen::values::dbits;
use civ3_recomp::cfg::FlagBug;
use std::collections::BTreeMap;
use std::path::{Path, PathBuf};
use std::sync::Arc;

fn lines(code: &[&str]) -> Vec<String> {
    code.iter().map(|l| (*l).to_owned()).collect()
}

fn plain(code: &[&str]) -> Snippet {
    t::t_plain(&lines(code), false)
}

const NO_ALLOW: Allow = known::NONE;

fn leak<T>(v: Vec<T>) -> &'static [T] {
    Vec::leak(v)
}

fn known_of(allow: Allow) -> &'static Known {
    Box::leak(Box::new(Known { pattern: "", reason: "", allow, states: known::Count::Recorded(0) }))
}

fn tols(st: &[i64], mode: &'static str, ulps: i64) -> &'static [Tol] {
    leak(st.iter().map(|st| Tol { st: *st, mode, ulps }).collect())
}

fn absolute(offset: i64, size: i64) -> &'static [Range] {
    leak(vec![Range { base: Base::Zero, offset, size }])
}

/// The states that ran the copy, and those that did not.
fn ran(when: i64, not: bool) -> &'static [Ran] {
    let all: &'static [i64] = leak(vec![when]);
    leak(vec![Ran { all, none: if not { all } else { &[] }, starts: &[] }])
}

/// x87 stack holding `values` (ST(0) first), rounding control `rc`.
fn x87_fixed(rc: i64, values: &[f64]) -> Con {
    let values = values.to_vec();
    h::con(move |_, st| {
        let mut regs = [0u64; 8];
        for (r, v) in regs.iter_mut().zip(&values) {
            *r = dbits(*v);
        }
        st.x87 = Some(X87 { cw: 0x027F | rc << 10, sw: 0, tag: 0xFFFF & !((1i64 << (2 * values.len())) - 1), regs });
    })
}

fn state_gen(cons: Vec<Con>, x87: Option<Con>) -> Arc<StateGen> {
    StateGen::with(cons, x87, false)
}

fn test(snip: Snippet, group: &str, desc: &str, gen_: Arc<StateGen>, opts: i64, nstates: usize) -> Test {
    let mut test = Test::new(snip.share(), "self", group, desc, gen_).opts(opts);
    test.nstates = nstates;
    test
}

fn x87_test(code: &[&str], desc: &str, rc: i64, values: &[f64], allow: Option<Allow>) -> Test {
    let mut x = test(plain(code), "x87", desc, state_gen(Vec::new(), Some(x87_fixed(rc, values))), OPT_X87, 4);
    x.known = allow.map(known_of);
    x
}

/// The game address that a copied test's code stands for.
const COPIED: i64 = 0x00400000;

/// `code` as a copy of a game function at COPIED, whose blocks the reference's runs
/// record (known.Ran), on an x87 stack rounding down.
fn copied_test(code: &[&str], desc: &str, allow: Allow, cons: Vec<Con>) -> Test {
    let mut snip = plain(code);
    snip.copy_of = Some((COPIED, 0, 0x100));
    let mut x = Test::new(snip.share(), "self", "x87", desc, state_gen(cons, Some(x87_fixed(1, &[0.1])))).opts(OPT_X87 | OPT_COVER);
    x.nstates = 4;
    x.known = Some(known_of(allow));
    x
}

/// fst m32 rounding down into an object of an id list (Base::Items): the list at M1 + 0x100,
/// whose one slot (at M1 + 0x200) holds the object's list-item base, 0x1c into it at M1.
fn items_test(desc: &str, offset: i64) -> Test {
    let list = M1 + 0x100;
    let slots = M1 + 0x200;
    let world = h::con(move |_, st| {
        st.write32(list + 4, slots);
        st.write32(list + 0x10, 0);
        st.write32(slots, -1);
        st.write32(slots + 4, M1 + 0x1C);
    });
    let fst = format!("fst dword ptr [{}]", h::hb(M1));
    let mut x = test(plain(&[&fst]), "x87", desc, state_gen(vec![world], Some(x87_fixed(1, &[0.1]))), OPT_X87, 4);
    x.places = Arc::new([("a_list".to_owned(), list)].into_iter().collect());
    x.known = Some(known_of(Allow { ranges: leak(vec![Range { base: Base::Items("a_list", 0x1C), offset, size: 4 }]), ..NO_ALLOW }));
    x
}

/// fst m32 rounding down into an element of a vector (Base::Elements): the vector at M1 + 0x100,
/// whose one element of 12 bytes is at M1, the vector a place's or ecx's.
fn elements_test(desc: &str, offset: i64, by_register: bool) -> Test {
    let vector = M1 + 0x100;
    let world = h::con(move |_, st| {
        st.write32(vector + 4, M1);
        st.write32(vector + 8, M1 + 0xC);
        if by_register {
            st.regs[ECX] = vector;
        }
    });
    let fst = format!("fst dword ptr [{}]", h::hb(M1));
    let mut x = test(plain(&[&fst]), "x87", desc, state_gen(vec![world], Some(x87_fixed(1, &[0.1]))), OPT_X87, 4);
    x.places = Arc::new([("a_vector".to_owned(), vector)].into_iter().collect());
    let name = if by_register { "ecx" } else { "a_vector" };
    x.known = Some(known_of(Allow { ranges: leak(vec![Range { base: Base::Elements(name, 0xC), offset, size: 4 }]), ..NO_ALLOW }));
    x
}

/// The same with the vector a field of ecx's object (Base::FieldElements): the object at M1 + 0xF4,
/// its vector at 0xC into it; and with the field's offset off by 4, which finds no element.
fn field_elements_test(desc: &str, field: i64) -> Test {
    let object = M1 + 0xF4;
    let vector = object + 0xC;
    let world = h::con(move |_, st| {
        // The allocator's dword 0, so that the field off by 4 reads a vector from 0 to M1, far below it.
        st.write32(vector, 0);
        st.write32(vector + 4, M1);
        st.write32(vector + 8, M1 + 0xC);
        st.regs[ECX] = object;
    });
    let fst = format!("fst dword ptr [{}]", h::hb(M1));
    let mut x = test(plain(&[&fst]), "x87", desc, state_gen(vec![world], Some(x87_fixed(1, &[0.1]))), OPT_X87, 4);
    x.known = Some(known_of(Allow { ranges: leak(vec![Range { base: Base::FieldElements("ecx", field, 0xC), offset: 0, size: 4 }]), ..NO_ALLOW }));
    x
}

fn shld_test(allow: Option<Allow>) -> Test {
    let desc = format!("shld r16 {} a trap allowed", if allow.is_some() { "with" } else { "without" });
    let mut x = test(plain(&["shld ax, bx, 3"]), "status", &desc, StateGen::new(Vec::new()), 0, 4);
    x.known = allow.map(known_of);
    x
}

/// A signalling NaN loaded with fld m32, which the x87 and the lifted code both quiet,
/// also when it stores it again (as in game block 100496ee).
fn nan_test(store: &str, desc: &str) -> Test {
    let load = format!("fld dword ptr [{}]", h::hb(M1 + 32));
    let write = h::con(|_, st| st.write(M1 + 32, &0x7F800010u32.to_le_bytes()));
    test(plain(&[&load, store]), "nan", desc, state_gen(vec![write], Some(x87_fixed(0, &[]))), OPT_X87, 4)
}

/// A function that returns past its return address, into the wrapper's next instruction;
/// the lifted code returns structurally.
fn bad_return_test() -> Test {
    let callee = Snippet::named(lines(&["skip_ret:", "add dword ptr [esp], 5", "ret"]), "skip_ret").share();
    let mut code = lines(&["popfd"]);
    code.extend(t::save_esp(true));
    code.extend(lines(&["call skip_ret", "R_skip_ret:", "mov eax, 1"]));
    code.extend(t::restore_esp(true));
    code.push("ret".to_owned());
    let mut x = Test::new(Snippet::with_deps(code, vec![callee]).share(), "self", "return", "function returns past its return address", StateGen::new(Vec::new())).opts(OPT_FUNC);
    x.nstates = 4;
    x.ret_label = "R_skip_ret".to_owned();
    x
}

/// ebx points at the (read-only) code in the first `n` states, into the data region
/// after that. The states run in order, in one worker.
fn first_states_hit_code(n: usize) -> Con {
    let count = std::sync::atomic::AtomicUsize::new(0);
    h::con(move |_, st| {
        let k = count.fetch_add(1, std::sync::atomic::Ordering::Relaxed);
        st.regs[EBX] = if k < n { CODE_BASE } else { DATA + 0x100 };
    })
}

/// A lifted function that never returns, as a lifter bug could produce.
fn endless(entry: u32) -> String {
    format!("void dt_{entry:08x}(rc::Cpu&) {{\n    for (;;) asm volatile(\"\");\n}}\n")
}

/// What a case expects of its test: (passed, failed, trapped, inconclusive, wrong, known).
type Want = (u32, u32, u32, u32, u32);

struct Case {
    test: Test,
    want: Want,
    nothing: bool,
    /// Text in every failing-state line.
    text: &'static str,
}

fn case(test: Test, want: Want, nothing: bool) -> Case {
    Case { test, want, nothing, text: "" }
}

const KNOWN4: Want = (0, 0, 0, 0, 4);
const FAIL4: Want = (0, 4, 0, 0, 0);
const PASS4: Want = (4, 0, 0, 0, 0);

fn allow_st(st: &'static [Tol]) -> Allow {
    Allow { st, ..NO_ALLOW }
}

/// Each conditional allowance cannot escape its exact original input.
fn initial_byte_cases() -> Vec<Case> {
    const SHORT: &[u8] = b"$DROPLINK1choice=target>~\0";
    const LONGER: &[u8] = b"$DROPLINK1choice=target>~a longer initialized tail\0";
    let pointer = DATA + 0x800;
    let stack_slot = h::ESP0 - t::ESP_SHIFT + 4;
    let through_stack = InitialBase::Field("esp", (4 - t::ESP_SHIFT) & h::M32);
    let list: Vec<(&str, &'static [u8], InitialBase, &'static [u8], i64, bool, i64, bool)> = vec![
        ("short malformed label, initial bytes and path match", SHORT, InitialBase::Reg("ebx"), SHORT, 0, false, pointer, true),
        ("longer label, the NUL must match too", LONGER, InitialBase::Reg("ebx"), SHORT, 0, false, pointer, false),
        ("short label, the required path did not run", SHORT, InitialBase::Reg("ebx"), SHORT, 0, true, pointer, false),
        ("short label through an initial stack pointer", SHORT, InitialBase::Field("esp", (4 - t::ESP_SHIFT) & h::M32), SHORT, 0, false, pointer, true),
        ("short label through a pointer plus offset", SHORT, InitialBase::Reg("ebx"), &SHORT[2..], 2, false, pointer, true),
        ("an unmapped initial pointer cannot match", SHORT, through_stack, SHORT, 0, false, 0, false),
    ];
    let mut out = Vec::new();
    for (desc, text, base, data, offset, not_run, stack_pointer, accepted) in list {
        // Both runs overwrite the input. The condition must use its initial bytes, and
        // its stack pointer must be captured before this store.
        let store = format!("mov dword ptr [{stack_slot:#x}], 0");
        let fst = format!("fst dword ptr [{}]", h::hb(M1));
        let code = ["mov byte ptr [ebx], 0", &store, &fst];
        let allow = Allow { ranges: absolute(M1, 4), when: ran(COPIED, not_run), initial: leak(vec![InitialBytes { base, data, offset }]), ..NO_ALLOW };
        let inputs = h::con(move |_, st| {
            st.regs[EBX] = pointer;
            st.write(pointer, text);
            st.write(stack_slot, &(stack_pointer as u32).to_le_bytes());
        });
        let x = copied_test(&code, desc, allow, vec![inputs]);
        out.push(case(x, if accepted { KNOWN4 } else { FAIL4 }, false));
    }
    out
}

/// The generated allocator's boundary, overflow (`out-of-heap`) and `realloc` top-block rules.
fn alloc_cases() -> Vec<Case> {
    use civ3_gen_stubs::{consts as g, helpers as gs};
    let heap = DATA + 0x200;
    let init = |left: i64| {
        h::con(move |_, st| {
            st.write(heap - 8, &[0; 8]);
            st.write32(g::HEAP, heap);
            st.write32(g::HEAP_START, heap);
            st.write32(g::HEAP_END, heap + 0x30);
            st.write32(g::LAST_BLOCK, 0);
            st.write32(g::ALLOC_LEFT, left);
        })
    };
    let mut alloc_code = lines(&["alloc_stub:"]);
    alloc_code.extend(gs::alloc(false));
    alloc_code.push("ret".to_owned());
    let alloc_fn = Snippet::named(alloc_code, "alloc_stub").share();

    let mut realloc_code = lines(&["realloc_stub:", "mov ecx, dword ptr [esp+8]"]);
    realloc_code.extend(gs::realloc_alloc());
    realloc_code.push("ret".to_owned());
    let realloc_fn = Snippet::named(realloc_code, "realloc_stub").share();

    let with_dep = |body: Vec<String>, dep: Snip| {
        let mut s = t::t_plain(&body, false);
        s.deps = vec![dep];
        s
    };
    let exact = with_dep(lines(&["mov ecx, 0x10", "call alloc_stub", "mov ecx, 0x10", "call alloc_stub"]), alloc_fn.clone());
    let over = with_dep(
        lines(&["mov ecx, 0x10", "call alloc_stub", "mov ecx, 0x10", "call alloc_stub", "mov ecx, 0x10", "call alloc_stub"]),
        alloc_fn,
    );
    let realloc_checks = |want_left: i64| {
        with_dep(
            lines(&[
                "push 0x10",
                "push 0",
                "call realloc_stub",
                "add esp, 8",
                "push eax",
                "push 0x28",
                "push eax",
                "call realloc_stub",
                "add esp, 8",
                "pop edx",
                "cmp eax, edx",
                "je 1f",
                "ud2",
                "1:",
                &format!("cmp dword ptr [{:#x}], {:#x}", g::HEAP, heap + 0x30),
                "je 2f",
                "ud2",
                "2:",
                "push 0",
                "push eax",
                "call realloc_stub",
                "add esp, 8",
                "test eax, eax",
                "jz 3f",
                "ud2",
                "3:",
                &format!("cmp dword ptr [{:#x}], 0", g::LAST_BLOCK),
                "je 4f",
                "ud2",
                "4:",
                &format!("cmp dword ptr [{:#x}], {want_left}", g::ALLOC_LEFT),
                "je 5f",
                "ud2",
                "5:",
            ]),
            realloc_fn.clone(),
        )
    };
    vec![
        case(test(exact, "heap", "allocator fills the heap to HEAP_END without failing", StateGen::new(vec![init(16)]), OPT_FUNC | h::OPT_NO_DEMAND, 4), PASS4, false),
        Case {
            test: test(over, "heap", "allocator past HEAP_END fails as out of heap", StateGen::new(vec![init(16)]), OPT_FUNC | h::OPT_NO_DEMAND, 4),
            want: (0, 4, 0, 0, 0),
            nothing: false,
            text: " out-of-heap",
        },
        case(test(realloc_checks(0), "heap", "realloc grows top block in place and size 0 frees at exhausted budget", StateGen::new(vec![init(2)]), OPT_FUNC | h::OPT_NO_DEMAND, 4), PASS4, false),
        case(test(realloc_checks(1), "heap", "realloc size 0 frees without consuming positive ALLOC_LEFT", StateGen::new(vec![init(3)]), OPT_FUNC | h::OPT_NO_DEMAND, 4), PASS4, false),
    ]
}

fn known_cases() -> Vec<Case> {
    let fst = format!("fst dword ptr [{}]", h::hb(M1));
    let fst = fst.as_str();
    let mov_eax = format!("mov eax, dword ptr [{}]", h::hb(M1));
    let mov_eax = mov_eax.as_str();
    let tiny = f64::from_bits(0x00000078F0A508DE);
    let fstp4 = format!("fstp qword ptr [{}]", h::hb(M1 + 4));
    let stored = format!("fstp qword ptr [{}]", h::hb(M1));
    let code_store = format!("mov dword ptr [{CODE_BASE:#x}], eax");
    let store = ["mov dword ptr [ebx], eax"];
    let mem_of = |at: i64| -> &'static [(i64, i64)] { leak(vec![(at, 0)]) };
    let mem_ulps = |at: i64, n: i64| -> &'static [(i64, i64)] { leak(vec![(at, n)]) };
    let mut out = vec![
        // 0.1 + 0.2 and float(0.1) round up to nearest: rounded down, they are one ulp lower.
        case(x87_test(&["fadd st, st(1)"], "fadd rounding down, 1 ulp allowed", 1, &[0.1, 0.2], Some(allow_st(tols(&[0], "ulps", 1)))), KNOWN4, false),
        case(x87_test(&["fadd st, st(1)"], "fadd rounding down, 0 ulps allowed", 1, &[0.1, 0.2], Some(allow_st(tols(&[0], "ulps", 0)))), FAIL4, false),
        case(x87_test(&["fadd st, st(1)"], "fadd rounding down, ST(1) allowed", 1, &[0.1, 0.2], Some(allow_st(tols(&[1], "ulps", 1)))), FAIL4, false),
        case(x87_test(&["fadd st, st(1)"], "fadd rounding down, memory allowed", 1, &[0.1, 0.2], Some(Allow { kinds: MEM, ..NO_ALLOW })), FAIL4, false),
        // 1e300 * 1e300 overflows a double, not an x87 register.
        case(x87_test(&["fmul st, st(1)"], "fmul beyond the double range, range allowed", 0, &[1e300, 1e300], Some(allow_st(tols(&[0], "range", 0)))), KNOWN4, false),
        case(x87_test(&["fmul st, st(1)"], "fmul beyond the double range, 1 ulp allowed", 0, &[1e300, 1e300], Some(allow_st(tols(&[0], "ulps", 1)))), FAIL4, false),
        case(x87_test(&["fldpi"], "fldpi, rounded to nearest", 0, &[], Some(allow_st(tols(&[0], "nearest", 0)))), KNOWN4, false),
        case(x87_test(&["fldpi"], "fldpi, no allowance", 0, &[], None), FAIL4, false),
        case(x87_test(&["fldpi", &stored], "fldpi stored as a double", 0, &[], None), PASS4, false),
        case(x87_test(&[fst], "fst m32 rounding down, 1 ulp allowed", 1, &[0.1], Some(Allow { mem: mem_ulps(M1, 1), ..NO_ALLOW })), KNOWN4, false),
        case(x87_test(&[fst], "fst m32 rounding down, 0 ulps allowed", 1, &[0.1], Some(Allow { mem: mem_of(M1), ..NO_ALLOW })), FAIL4, false),
        case(x87_test(&[fst], "fst m32 rounding down, another address allowed", 1, &[0.1], Some(Allow { mem: mem_ulps(M1 + 4, 1), ..NO_ALLOW })), FAIL4, false),
        // float(0.1) rounded down, and its bits in eax.
        case(x87_test(&[fst, mov_eax], "fst m32 rounding down, eax and the float allowed", 1, &[0.1], Some(Allow { regs: &["eax"], ranges: absolute(M1, 4), ..NO_ALLOW })), KNOWN4, false),
        case(x87_test(&[fst, mov_eax], "fst m32 rounding down, another register allowed", 1, &[0.1], Some(Allow { regs: &["ebx"], ranges: absolute(M1, 4), ..NO_ALLOW })), FAIL4, false),
        case(x87_test(&[fst, mov_eax], "fst m32 rounding down, another range allowed", 1, &[0.1], Some(Allow { regs: &["eax"], ranges: absolute(M1 + 4, 4), ..NO_ALLOW })), FAIL4, false),
        case(copied_test(&[fst], "fst m32 rounding down, in states that ran the copy", Allow { ranges: absolute(M1, 4), when: ran(COPIED, false), ..NO_ALLOW }, Vec::new()), KNOWN4, false),
        case(copied_test(&[fst], "fst m32 rounding down, in states that did not run the copy", Allow { ranges: absolute(M1, 4), when: ran(COPIED, true), ..NO_ALLOW }, Vec::new()), FAIL4, false),
        case(items_test("fst m32 rounding down into a listed object, its bytes allowed", 0), KNOWN4, false),
        case(items_test("fst m32 rounding down into a listed object, other bytes allowed", 4), FAIL4, false),
        case(elements_test("fst m32 rounding down into a vector's element, its bytes allowed", 0, false), KNOWN4, false),
        case(elements_test("fst m32 rounding down into a vector's element, other bytes allowed", 4, false), FAIL4, false),
        case(elements_test("fst m32 rounding down into the element of ecx's vector, its bytes allowed", 0, true), KNOWN4, false),
        case(field_elements_test("fst m32 rounding down into the element of a vector at ecx's 0xc, its bytes allowed", 0xC), KNOWN4, false),
        case(field_elements_test("fst m32 rounding down into the element of a vector at ecx's 0xc, another field named", 0x8), FAIL4, false),
        case(nan_test(&format!("fstp dword ptr [{}]", h::hb(M1 + 9)), "NaN stored with fstp m32 (unaligned)"), PASS4, false),
        case(nan_test(&format!("fstp qword ptr [{}]", h::hb(M1 + 9)), "NaN stored with fstp m64 (unaligned)"), PASS4, false),
        // A subnormal product (from a game block): the x87 rounds it to 53 bits and then,
        // in fstp, to a subnormal, one step from the double.
        case(x87_test(&["fmul st, st(1)", &fstp4], "subnormal stored, range allowed", 0, &[tiny, -2138.5817228179785], Some(Allow { kinds: FP_RANGE, ..NO_ALLOW })), KNOWN4, false),
        case(x87_test(&["fmul st, st(1)", &fstp4], "subnormal stored, no allowance", 0, &[tiny, -2138.5817228179785], None), FAIL4, false),
        case(shld_test(Some(Allow { kinds: STATUS, ..NO_ALLOW })), KNOWN4, false),
        case(shld_test(None), FAIL4, false),
        case(test(plain(&[&code_store]), "trap", "store into the code, both sides fault", StateGen::new(Vec::new()), 0, 4), (0, 0, 4, 0, 0), true),
        // #355: a compiler can keep or drop a dead load. Both cases are
        // inconclusive for whole functions; stores and instruction tests stay strict.
        case(test(plain(&["mov eax, dword ptr [0x12345000]"]), "trap", "retained data read faults", StateGen::new(Vec::new()), OPT_FUNC | h::OPT_NO_DEMAND, 4), (0, 0, 0, 4, 0), true),
        case(test(plain(&["mov eax, dword ptr [0x12345000]", "xor eax, eax"]), "trap", "dead data read may be dropped", StateGen::new(Vec::new()), OPT_FUNC | h::OPT_NO_DEMAND, 4), (0, 0, 0, 4, 0), true),
        case(test(plain(&["mov eax, dword ptr [0x0e0e0000]"]), "trap", "intentional EXIT read still compares memory", StateGen::new(Vec::new()), OPT_FUNC | h::OPT_NO_DEMAND, 4), PASS4, false),
        Case { test: test(plain(&["mov eax, dword ptr [0x0e0f0000]"]), "trap", "HEAP_OVERFLOW read fails the state as out of heap", StateGen::new(Vec::new()), OPT_FUNC | h::OPT_NO_DEMAND, 4), want: (0, 4, 0, 0, 0), nothing: false, text: " out-of-heap" },
        case(test(plain(&[&code_store]), "trap", "store into the code, a trap is expected", StateGen::new(Vec::new()), 0, 4).traps(true), (0, 0, 4, 0, 0), false),
        case(bad_return_test(), (0, 0, 0, 4, 0), true),
        case(test(plain(&["2:", "jmp 2b"]), "loop", "endless loop in a function: the reference's limit", StateGen::new(Vec::new()), OPT_FUNC, 3), (0, 0, 0, 3, 0), true),
        Case { test: test(plain(&["2:", "jmp 2b"]), "loop", "endless loop in a snippet: the reference's limit", StateGen::new(Vec::new()), 0, 3), want: (0, 3, 0, 0, 0), nothing: false, text: " status=-/timeout " },
        // The lifted code of these two is replaced by endless(): each state costs the
        // lifted side's time limit.
        Case { test: test(plain(&["mov eax, 1"]), "loop", "lifted snippet does not end: its time limit", StateGen::new(Vec::new()), 0, 1), want: (0, 1, 0, 0, 0), nothing: false, text: " status=timeout/ok" },
        Case { test: test(plain(&["mov eax, 2"]), "loop", "lifted function does not end: its time limit", StateGen::new(Vec::new()), OPT_FUNC, 1), want: (0, 1, 0, 0, 0), nothing: false, text: " status=timeout/ok" },
        case(
            {
                let mut x = test(plain(&store), "reserve", "reserve states run until one is compared", StateGen::new(vec![first_states_hit_code(6)]), 0, 4);
                x.reserve = 8;
                x
            },
            (1, 0, 6, 0, 0),
            false,
        ),
        case(
            {
                let mut x = test(plain(&store), "reserve", "reserve states do not run after a compared state", StateGen::new(vec![first_states_hit_code(0)]), 0, 4);
                x.reserve = 8;
                x
            },
            PASS4,
            false,
        ),
        case(test(plain(&["mov eax, dword ptr [0xfffffffe]"]), "wrap", "load that wraps around 4 GiB", StateGen::new(Vec::new()), 0, 4), PASS4, false),
        // The driver's GDT and its user code segment's descriptor.
        case(test(plain(&["mov dword ptr [0x3fffe020], eax"]), "system pages", "store into the descriptors the reference enters the snippets with", StateGen::new(Vec::new()), 0, 4), PASS4, false),
    ];
    out.extend(initial_byte_cases());
    out.extend(alloc_cases());
    out
}

/// Counts of a run, by test.
struct Outcome {
    slots: Vec<TestSlot>,
    results: Results,
}

impl Outcome {
    fn counts(&self, tid: usize) -> Want {
        let c: Counts = self.slots[tid].counts;
        (c.pass, c.fail, c.trapped, c.inconclusive, c.known)
    }
}

/// `compared_nothing`: every state was inconclusive or trapped on both sides, which
/// checks only the kind of trap, unless the test expects one.
fn compared_nothing(t: &Test, c: Want) -> bool {
    c.0 + c.1 + c.4 + if t.traps { c.2 } else { 0 } == 0
}

struct Builder {
    dir: PathBuf,
    jobs: usize,
    root: PathBuf,
    verbose: bool,
    cxx: String,
}

impl Builder {
    fn build(&self) -> cxx::Build {
        cxx::Build { root: self.root.clone(), dir: self.dir.clone(), hand_dir: self.dir.clone(), jobs: self.jobs, verbose: self.verbose, defines: Vec::new(), cxx: self.cxx.clone() }
    }

    /// The tests' lifted code, with `bug` planted in the lifter.
    fn lift(&self, snippets: &[Snip], bug: FlagBug) -> Result<(build::Assembled, civ3_gen::lift::Lifted), String> {
        let assembled = build::assemble(snippets, &self.dir);
        let mut request = build::lift_request(snippets, &assembled.symbols);
        request.flag_bug = bug;
        let (lifted, _) = civ3_gen::lift::run(&assembled.code, &request, self.jobs)?;
        Ok((assembled, lifted))
    }

    /// Runs the tests, four states each where they don't say, with `edit` of the lifted
    /// functions.
    fn run(&self, tests: &[Test], bug: FlagBug, edit: impl FnOnce(&mut Vec<(u32, String)>)) -> Outcome {
        let snippets = h::snippets_of(tests.iter());
        let (assembled, mut lifted) = self.lift(&snippets, bug).unwrap_or_else(|e| crate::die(&e));
        edit(&mut lifted.funcs);
        let hand = HandWritten { names: Vec::new(), named: Vec::new(), headers: Vec::new(), source: String::new(), files_header: String::new(), clock_header: String::new() };
        let compiled = self.build().compile(&lifted.funcs, &hand, &[]).unwrap_or_else(|e| crate::die(&e));
        let opened = cxx::open(&compiled.so, false);
        let (code_fd, code_size) = civ3_engine::driver::code_file(&assembled.code);
        let [small, big] = h::layouts();
        let plan = work::Plan {
            tests,
            work: tests.iter().filter(|t| t.variant_of.is_none()).map(|t| t.tid).collect(),
            symbols: &assembled.symbols,
            masked: &[0x00402001],
            copied_stores: &[(0x00401005, (3, 1))],
            nstates: 4,
            seed: 1,
            max_print: 3,
            code_fd,
            code_size,
            image: Vec::new(),
            code_base: h::CODE_BASE as u32,
            fs_base: h::FS_BASE as u32,
            regions: [small, big],
            zones: None,
            keep: None,
            planted: Vec::new(),
        };
        let shared = Shared::new(tests.len(), self.jobs);
        work::run(&plan, &mut Patches::none(), &shared, self.jobs).unwrap_or_else(|e| crate::die(&e));
        let mut results = Results::default();
        for k in 0..self.jobs {
            work::read_arena(shared.arena(k), &mut results);
        }
        let slots = (0..tests.len()).map(|k| shared.slot(k)).collect();
        unsafe {
            libc::dlclose(opened);
            libc::close(code_fd);
        }
        Outcome { slots, results }
    }
}

fn number(tests: &mut [Test]) {
    for (k, x) in tests.iter_mut().enumerate() {
        x.tid = k;
    }
}

fn check_cases(b: &Builder) -> usize {
    let cases = known_cases();
    let mut tests: Vec<Test> = cases.iter().map(|c| c.test.clone()).collect();
    number(&mut tests);
    let out = b.run(&tests, FlagBug::None, |funcs| {
        for x in &tests {
            if x.desc.starts_with("lifted ") {
                let entry = x.snip.entry() as u32;
                funcs.iter_mut().find(|f| f.0 == entry).unwrap().1 = endless(entry);
            }
        }
    });
    let mut bad = 0;
    for (x, c) in tests.iter().zip(&cases) {
        let got = out.counts(x.tid);
        let none = compared_nothing(x, got);
        let lines = out.results.lines.get(&(x.tid as u32));
        let texts = c.text.is_empty() || lines.is_some_and(|l| l.iter().all(|f| format!("{} ", f.fields).contains(c.text)));
        let ok = got == c.want && none == c.nothing && texts;
        bad += report(ok, &x.desc, format!("{got:?} (expected {:?}, compared nothing: {})", c.want, c.nothing));
    }
    bad
}

/// Flags read after div and lift errors a known difference allows are expected; other
/// lift errors fail the run, and flags read after an indirect call are a recompiler
/// error.
fn check_lift_warnings(b: &Builder) -> usize {
    let mut bad = 0;
    let snip = plain(&["call ebx", "sete al"]).share();
    match b.lift(&[snip], FlagBug::None) {
        Ok(_) => bad += report(false, "flags read after an indirect call", "lifted without a recompiler error"),
        Err(e) => bad += report(true, "flags read after an indirect call", e),
    }
    let undefined = h::U_CF | h::U_PF | h::U_ZF | h::U_SF | h::U_OF;
    let cases: Vec<(&str, Snippet, Option<Allow>, bool)> = vec![
        ("flags read after div", t::t_setcc(&lines(&["div ebx"]), undefined, false).0, None, true),
        ("shld r16, its trap allowed", plain(&["shld ax, bx, 3"]), Some(Allow { kinds: STATUS, ..NO_ALLOW }), true),
        ("shld r16, no allowance", plain(&["shld ax, bx, 3"]), None, false),
    ];
    for (what, snip, allow, ok) in cases {
        let mut x = Test::new(snip.share(), "self", "warnings", what, StateGen::new(Vec::new()));
        x.known = allow.map(known_of);
        let (_, lifted) = b.lift(std::slice::from_ref(&x.snip), FlagBug::None).unwrap_or_else(|e| crate::die(&e));
        let tests = [x];
        let w = crate::report::check_warnings(&lifted.warnings, &tests);
        let holds = if ok { !w.expected.is_empty() && w.unexpected.is_empty() } else { !w.unexpected.is_empty() };
        let unexpected: Vec<&String> = w.unexpected.iter().map(|u| &u.0).collect();
        bad += report(holds, &format!("lifter warnings, {what}"), format!("expected {:?}, unexpected {unexpected:?}", w.expected));
    }
    bad
}

/// An object is rebuilt when a header it includes (not only its source) changes, or its
/// flags do.
fn check_rebuild(b: &Builder) -> usize {
    let d = b.dir.join("rebuild");
    std::fs::create_dir_all(&d).unwrap();
    let (header, source) = (d.join("selfcheck.h"), d.join("selfcheck.cpp"));
    std::fs::write(&header, "inline int selfcheck_value() { return 1; }\n").unwrap();
    std::fs::write(&source, "#include \"selfcheck.h\"\nint selfcheck() { return selfcheck_value(); }\n").unwrap();
    let flags: Vec<String> = lines(&["-std=c++20", "-I", d.to_str().unwrap()]);
    let mut build = b.build();
    build.dir = d;
    let compiled = |flags: &[String]| build.compile_object(&Job { src: source.clone(), flags: flags.to_vec(), dir: build.dir.clone(), pch: None }).unwrap_or_else(|e| crate::die(&e)).1;
    let first = compiled(&flags);
    let cacheable = build.dir.join("selfcheck.cpp.o.flags").is_file();
    let mut steps = vec![first, compiled(&flags)];
    let later = std::time::SystemTime::now() + std::time::Duration::from_secs(10);
    std::fs::File::options().write(true).open(&header).unwrap().set_modified(later).unwrap();
    steps.push(compiled(&flags));
    let mut more = flags.clone();
    more.push("-O1".to_owned());
    steps.push(compiled(&more));
    let expected = [true, !cacheable, true, true];
    report(steps == expected, "rebuild when an included header or the flags change", format!("compiled: {steps:?} (expected {expected:?})"))
}

/// The flag-passing edge cases pass, and fail (in the groups and numbers of tests
/// expected, with the lifter warnings expected) with each of the lifter's bugs.
fn check_flag_passing(b: &Builder) -> usize {
    let mut tests = civ3_gen::gen_edge::flag_passing();
    number(&mut tests);
    let snippets = h::snippets_of(tests.iter());
    let mut bad = 0;
    let planted: [(&str, FlagBug, &[(&str, u32)], bool); 5] = [
        ("no bug", FlagBug::None, &[], false),
        (
            "tail jumps do not publish entry flags",
            FlagBug::TailsKeepFlags,
            &[("flags read at tail-jump target", 32), ("flags read on entry by a callee's callee", 4), ("flags returned through a tail jump", 4)],
            false,
        ),
        ("conditional tail jumps do not publish entry flags", FlagBug::ConditionalTailsKeepFlags, &[("flags read at tail-jump target", 28)], false),
        // All but `call (cmp ; jmp inc-stub) ; jb/jae`: the jump still publishes the CF
        // that inc-stub reads on entry and leaves alone.
        ("flag returns not passed on to tail-jump targets", FlagBug::ReturnsStopAtTails, &[("flags returned through a tail jump", 78)], false),
        // The recompiler also warns: the flags it now takes as undefined after a call
        // are passed into a function that reads them.
        ("entry flags not passed on through calls", FlagBug::CallsReadNoFlags, &[("flags read on entry by a callee's callee", 12), ("flags read at callee entry", 3)], true),
    ];
    for (name, bug, want, warns) in planted {
        let (_, lifted) = b.lift(&snippets, bug).unwrap_or_else(|e| crate::die(&e));
        let warnings = crate::report::check_warnings(&lifted.warnings, &tests);
        let unexpected: Vec<String> = warnings.unexpected.iter().map(|u| u.0.clone()).collect();
        let out = b.run(&tests, bug, |_| {});
        let mut got: BTreeMap<&str, u32> = BTreeMap::new();
        for x in &tests {
            if out.counts(x.tid).1 > 0 {
                *got.entry(x.group.as_str()).or_default() += 1;
            }
        }
        let want: BTreeMap<&str, u32> = want.iter().copied().collect();
        let warned = if warns { !unexpected.is_empty() && unexpected.iter().all(|w| w.contains("passes flag ") && w.contains(" after call")) } else { unexpected.is_empty() };
        bad += report(got == want && warned, &format!("flag passing, {name}"), format!("failing tests {got:?} (expected {want:?}), unexpected lifter warnings {unexpected:?}"));
    }
    bad
}

/// A fill-dependent outcome is found, and one that copies or masks hide is not, including
/// where a later variant overwrites it or a dense page differs.
fn check_fills(b: &Builder) -> usize {
    let path = b.dir.join("fill-input.bin");
    let bytes: Vec<u8> = (0..33 * 256).map(|k| k as u8).collect();
    std::fs::write(&path, bytes).unwrap();
    let path = path.to_str().unwrap().to_owned();
    let inputs = h::con(move |rng, st| {
        let data = rng.randbytes(0x2100);
        st.write(DATA + 3, &data);
        st.write_zeros(DATA + 0x3003, 0x2100);
        st.write_file(DATA + 0x6003, &path);
    });
    let gen_ = StateGen::new(vec![inputs]);
    let at = |off: i64| h::hb(DATA + off);
    let unset = format!("mov eax, dword ptr [{}]", at(0xe000));
    let make = |desc: &str, code: Snippet| {
        let mut x = Test::new(code.share(), "overrides", "fill-selfcheck", desc, gen_.clone());
        x.nstates = 4;
        x
    };
    let code = |list: &[&str]| plain(list);
    let mut cases: Vec<(Test, u32)> = vec![
        (
            make("written inputs, full and partial pages", code(&[&format!("mov eax, dword ptr [{}]", at(0x1000)), &format!("add eax, dword ptr [{}]", at(0x4000)), &format!("add eax, dword ptr [{}]", at(0x7000))])),
            0,
        ),
        (make("unset register result", code(&[&unset])), 4),
        (make("computed unset memory", code(&[&unset, "add eax, 1", &format!("mov dword ptr [{}], eax", at(0xf000)), "xor eax, eax"])), 4),
        (make("copied padding", code(&[&unset, &format!("mov dword ptr [{}], eax", at(0xf000)), "xor eax, eax"])), 0),
        // #351: reproducing the original's unset local can still change a later
        // game decision. A matching copy is no evidence that the field is padding.
        (
            {
                let mut x = make("unset local copied into a live field", code(&["mov eax, dword ptr [esp-8]", &format!("mov dword ptr [{}], eax", at(0xf000)), "xor eax, eax"]));
                x.dead = Some((h::STACK, h::ESP0));
                x
            },
            4,
        ),
        (make("masked register", code(&[&unset])).gpr(h::Masks::from([(EAX as i64, 0)])), 0),
        (
            {
                let mut x = make("dead frame", code(&[&unset, "mov dword ptr [esp-8], eax", "xor eax, eax"]));
                x.dead = Some((h::STACK, h::ESP0));
                x
            },
            0,
        ),
    ];
    // The synthetic audit marks only byte 3 of the store at 0x00401005.
    // Its padding passes; live bytes copied by the very same dword store fail.
    for (partial, mixed, want) in [(true, false, 0), (false, false, 4), (true, true, 0), (false, true, 4)] {
        let extra = if mixed { format!("mov dl, byte ptr [{}]\nmov byte ptr [{}], dl\nxor edx, edx", at(0xf080), at(0xf100)) } else { String::new() };
        let mut snip = code(&["mov eax, dword ptr [esp-8]", &format!("mov dword ptr [{}], eax", at(0xf000)), &extra, "xor eax, eax"]);
        snip.copy_of = Some((0x00401000, 0, 0x100));
        let mut x = make(if mixed && partial { "ordinary copies beside audited stack padding" } else if mixed { "ordinary copies do not excuse unaudited stack bytes" } else if partial { "audited stack padding byte" } else { "unaudited bytes beside stack padding" }, snip);
        x.dead = Some((h::STACK, h::ESP0));
        if partial {
            let mut cons = x.gen_.cons.clone();
            cons.push(h::con(|_, st| st.write(h::ESP0 - 4, &[1, 2, 3])));
            x.gen_ = StateGen::new(cons);
        }
        cases.push((x, want));
    }
    for (partial, arithmetic, want) in [(false, false, 0), (true, false, 0), (false, true, 4)] {
        let mut snip = code(&["mov eax, dword ptr [esp-8]", if arithmetic { "add eax, 1" } else { "nop" }, &format!("mov dword ptr [{}], eax", at(0xf000)), "xor eax, eax"]);
        snip.copy_of = Some((0x00402000, 0, 0x100));
        let mut x = make(if arithmetic { "an audited reader does not excuse arithmetic" } else if partial { "audited mixed stack read" } else { "audited stack reader" }, snip);
        x.dead = Some((h::STACK, h::ESP0));
        if partial {
            let mut cons = x.gen_.cons.clone();
            cons.push(h::con(|_, st| st.write(h::ESP0 - 4, &[1])));
            x.gen_ = StateGen::new(cons);
        }
        cases.push((x, want));
    }
    for (changed, want) in [(false, 0), (true, 4)] {
        // Like terrain_read after its array's constructors: a later unset
        // read belongs to another object, while these reserved bits survive.
        let mut snip = code(&[
            &format!("mov eax, dword ptr [{}]", at(0xf000)),
            "and eax, -16",
            &format!("mov dword ptr [{}], eax", at(0xf000)),
            "mov edx, dword ptr [esp-8]",
            &format!("mov eax, dword ptr [{}]", at(0xf000)),
            if changed { "not eax" } else { "or eax, 3" },
            &format!("mov dword ptr [{}], eax", at(0xf000)),
            "xor edx, edx",
            "xor eax, eax",
        ]);
        snip.copy_of = Some((0x00402000, 0, 0x100));
        let mut x = make(if changed { "an earlier audited read does not excuse changed bits" } else { "masked bits survive intervening unset reads" }, snip);
        x.dead = Some((h::STACK, h::ESP0));
        cases.push((x, want));
    }
    let slot = h::SLOT_CALL;
    let callee = |name: &str, body: Vec<String>| {
        let mut list = vec![format!("{name}:")];
        list.extend(body);
        Snippet::named(list, name).share()
    };
    let original = callee("fill_original", vec![unset.clone(), "ret".to_owned()]);
    let replacement = callee("fill_replacement", lines(&["mov eax, 7", "ret"]));
    let call_through = |name: &str| vec![format!("mov dword ptr [{slot:#x}], offset {name}"), format!("call dword ptr [{slot:#x}]")];
    let first = {
        let mut snip = t::t_plain(&call_through("fill_original"), false);
        snip.deps = vec![original.clone(), replacement.clone()];
        make("first variant reads unset bytes", snip)
    };
    let mut later = Test::new(first.snip.clone(), "self", "fill-selfcheck", "later variant replaces the result", first.gen_.clone());
    later.redirect = vec![(original, replacement)];
    let body = vec!["cld".to_owned(), format!("mov edi, {:#x}", DATA + 0x9000), "mov ecx, 0x800".to_owned(), "mov eax, 7".to_owned(), "rep stosd".to_owned()];
    let dense = callee("fill_dense", body.iter().cloned().chain(["ret".to_owned()]).collect());
    let changed = callee("fill_changed", body.iter().cloned().chain([format!("mov dword ptr [{:#x}], 8", DATA + 0xaffc), "ret".to_owned()]).collect());
    let hashed = {
        let mut snip = t::t_plain(&call_through("fill_dense"), false);
        snip.deps = vec![dense.clone(), changed.clone()];
        let mut x = make("dense page restored before a differing variant", snip);
        x.dead = Some((h::STACK, h::ESP0));
        x
    };
    let mut different = Test::new(hashed.snip.clone(), "self", "fill-selfcheck", "last word of hashed page differs", hashed.gen_.clone());
    different.dead = hashed.dead;
    different.redirect = vec![(dense, changed)];
    cases.push((first, 4));
    cases.push((hashed, 0));
    let n = cases.len();
    let (first_at, hashed_at) = (n - 2, n - 1);
    later.variant_of = Some(first_at);
    different.variant_of = Some(hashed_at);
    let wants: Vec<u32> = cases.iter().map(|c| c.1).collect();
    let mut all: Vec<Test> = cases.into_iter().map(|c| c.0).collect();
    all.push(later);
    all.push(different);
    let keep = vec![true; all.len()];
    let mut tests = link_variants(all, &keep);
    number(&mut tests);
    let out = b.run(&tests, FlagBug::None, |_| {});
    let mut bad = 0;
    for (k, want) in wants.iter().enumerate() {
        let x = tests.iter().find(|x| x.tid == k).unwrap();
        let got = out.slots[k].fills;
        bad += report(got[0] == 4 && got[1] == *want, &format!("fill check, {}", x.desc), format!("{got:?}"));
    }
    let different = tests.iter().find(|x| x.desc == "last word of hashed page differs").unwrap();
    bad + report(out.counts(different.tid).1 == 4, "a differing page fails", format!("{:?}", out.counts(different.tid)))
}

fn check_known_fills(b: &Builder) -> usize {
    const SHORT: &[u8] = b"$DROPLINK1choice=target>~\0";
    const LONG: &[u8] = b"$DROPLINK1choice=target>~long initialized tail\0";
    let pointer = DATA + 0x800;
    let unlisted_memory = format!("mov dword ptr [{:#x}], eax", M1 + 4);
    // (what, text, whether the path is the wrong one, more code, whether the allowance
    // opts in, states failing, states classified).
    let list: [(&str, &'static [u8], bool, &str, bool, u32, u32); 6] = [
        ("exact conditional fill", SHORT, false, "", true, 0, 4),
        ("longer fill input stays strict", LONG, false, "", true, 4, 0),
        ("wrong fill path stays strict", SHORT, true, "", true, 4, 0),
        ("unlisted fill memory stays strict", SHORT, false, &unlisted_memory, true, 4, 0),
        ("unlisted fill register stays strict", SHORT, false, "mov edx, eax", true, 4, 0),
        ("an existing allowance does not opt in to fill", SHORT, false, "", false, 4, 0),
    ];
    let mut tests = Vec::new();
    let mut wants = Vec::new();
    for (desc, text, not_run, extra, enabled, failing, classified) in list {
        let unset = format!("mov eax, dword ptr [{:#x}]", DATA + 0xe000);
        let store = format!("mov dword ptr [{M1:#x}], eax");
        let mut code = vec!["mov byte ptr [ebx], 0", &unset, "add eax, 1", &store];
        if !extra.is_empty() {
            code.push(extra);
        }
        code.push("xor eax, eax");
        let mut snip = plain(&code);
        snip.copy_of = Some((COPIED, 0, 0x100));
        let inputs = h::con(move |_, st| {
            st.regs[EBX] = pointer;
            st.write(pointer, text);
        });
        let mut x = Test::new(snip.share(), "overrides", "known-fill-selfcheck", desc, StateGen::new(vec![inputs])).opts(OPT_COVER);
        x.nstates = 4;
        x.known = Some(known_of(Allow {
            ranges: absolute(M1, 4),
            when: ran(COPIED, not_run),
            initial: leak(vec![InitialBytes { base: InitialBase::Reg("ebx"), data: SHORT, offset: 0 }]),
            known_fill: enabled,
            ..NO_ALLOW
        }));
        tests.push(x);
        wants.push((failing, classified));
    }
    for (desc, kind, want) in [
        ("store-qualified unset local", 0, (0, 4)),
        ("unlisted store beside a departure", 1, (4, 0)),
        ("unlisted overwrite of a departure", 2, (4, 0)),
    ] {
        // popfd is byte 0; the skipped setter is at 3, the read at 11,
        // and the audited five-byte moffs store at 18.
        let store = format!("mov dword ptr [{M1:#x}], eax");
        let extra = match kind {
            0 => String::new(),
            1 => format!("mov dword ptr [{:#x}], eax", M1 + 4),
            _ => format!("add eax, 1\n{store}"),
        };
        let jump = format!("jmp short fill_unset_{kind}");
        let label = format!("fill_unset_{kind}:");
        let mut snip = plain(&[&jump, "mov dword ptr [esp-8], 1", &label, "mov eax, dword ptr [esp-8]", "add eax, 1", &store, &extra, "xor eax, eax"]);
        snip.copy_of = Some((COPIED, 0, 0x100));
        let mut x = Test::new(snip.share(), "overrides", "known-fill-selfcheck", desc, StateGen::new(Vec::new())).opts(OPT_COVER);
        x.dead = Some((h::STACK, h::ESP0));
        x.nstates = 4;
        x.known = Some(known_of(Allow {
            ranges: absolute(M1, 8),
            when: leak(vec![Ran { all: leak(vec![COPIED]), none: leak(vec![COPIED + 3]), starts: &[] }]),
            known_fill: true,
            fill_stores: leak(vec![COPIED + 18]),
            ..NO_ALLOW
        }));
        tests.push(x);
        wants.push(want);
    }
    number(&mut tests);
    let out = b.run(&tests, FlagBug::None, |_| {});
    let mut bad = 0;
    for (x, (failing, classified)) in tests.iter().zip(wants) {
        let got = out.slots[x.tid].fills;
        bad += report(got[1] == failing && got[4] == classified, &x.desc, format!("{got:?}"));
    }
    bad
}

pub fn run_all(a: &crate::Args, root: &Path, dir: &Path, phases: &mut crate::Phases) -> usize {
    std::fs::create_dir_all(dir).unwrap();
    let b = Builder { dir: dir.to_owned(), jobs: a.jobs, root: root.to_owned(), verbose: a.verbose, cxx: std::env::var("CXX").unwrap_or_else(|_| "g++".to_owned()) };
    let mut bad = check_cases(&b);
    phases.done("the known outcomes");
    bad += check_lift_warnings(&b) + check_rebuild(&b);
    bad += check_flag_passing(&b);
    phases.done("flag passing");
    bad += check_fills(&b) + check_known_fills(&b);
    phases.done("the fill check");
    bad + crate::assumptions::self_check(&dir.join("assumptions"), a.jobs)
}
