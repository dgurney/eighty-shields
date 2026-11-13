//! Hand-written edge cases: shift/rotate counts, multiply/divide
//! edges, bit tests with far offsets, string instructions with rep and DF=1,
//! atomics, high-byte registers, flag idioms, calls, returns, loops, switch
//! jumps, jumps back into a running function and returns past the caller.

use crate::harness::*;
use crate::isa::{undefined_flags, MemOp};
use crate::lines;
use crate::random::Random;
use crate::state::State;
use crate::templates as t;
use crate::values::{c_div, c_ptr, c_reg, c_reg_part, c_string};
use std::sync::atomic::{AtomicU32, Ordering};

/// Absolute memory operand (random contents).
const A: i64 = ABS + 0x100;
const R8: [&str; 8] = ["al", "cl", "dl", "bl", "ah", "ch", "dh", "bh"];
const R16: [&str; 7] = ["ax", "cx", "dx", "bx", "si", "di", "bp"];
const R32: [&str; 7] = ["eax", "ecx", "edx", "ebx", "esi", "edi", "ebp"];

fn reg(bits: i64) -> &'static [&'static str] {
    match bits {
        8 => &R8,
        16 => &R16,
        _ => &R32,
    }
}

fn ptr(bits: i64) -> &'static str {
    match bits {
        8 => "byte",
        16 => "word",
        _ => "dword",
    }
}

static STUBS: AtomicU32 = AtomicU32::new(0);
static LOCALS: AtomicU32 = AtomicU32::new(0);

fn stub_label_next() -> String {
    format!("stubl{}", LOCALS.fetch_add(1, Ordering::Relaxed) + 1)
}

fn stub_label_cur() -> String {
    format!("stubl{}", LOCALS.load(Ordering::Relaxed))
}

fn stub_snippet(body: Vec<String>) -> Snippet {
    let n = STUBS.fetch_add(1, Ordering::Relaxed) + 1;
    let mut lines = Vec::with_capacity(body.len() + 1);
    lines.push(format!("stub{n}:"));
    lines.extend(body);
    Snippet { lines, name: format!("stub{n}"), ..Default::default() }
}

fn stub(body: Vec<String>) -> Snip {
    stub_snippet(body).share()
}

fn with_deps(lines: Vec<String>, deps: Vec<Snip>) -> Snip {
    Snippet { lines, deps, ..Snippet::default() }.share()
}

#[derive(Default)]
struct F {
    cons: Vec<Con>,
    undef: FlagSet,
    df: bool,
    gpr: Masks,
    all_branches: bool,
    esp: bool,
    nstates: usize,
    traps: bool,
}

/// The code's lines without their comments, joined by " ; ".
fn describe(code: &[String]) -> String {
    let parts: Vec<&str> = code.iter().map(|c| c.split('#').next().unwrap().trim()).collect();
    parts.join(" ; ")
}

struct Edge {
    tests: Vec<Test>,
    cc_cursor: usize,
}

const SZP: FlagSet = U_SF | U_ZF | U_PF;
const OSP: FlagSet = U_OF | U_SF | U_PF;

fn edge_regs(rng: &mut Random, st: &mut State) {
    for r in [EAX, EBX, ECX, EDX] {
        if rng.random() < 0.5 {
            st.regs[r] =
                rng.choice(&[0, 1, 0xFFFFFFFF, 0x80000000, 0x7FFFFFFF, 0xFFFF, 0x8000, 0x7FFF, 0xFF, 0x80, 0x7F, 0x10000, 0xFFFF8000, 0xFFFFFF80]) & M32;
        }
    }
}

fn dividend(bits: i64, n: i128, dreg: usize, d: i64) -> Con {
    con(move |_rng, st| {
        let m = (1i64 << bits) - 1;
        let n2 = n & ((1i128 << (2 * bits)) - 1);
        let (lo, hi) = ((n2 & m as i128) as i64, (n2 >> bits) as i64);
        if bits == 8 {
            st.regs[EAX] = (st.regs[EAX] & !0xFFFF) | (hi << 8) | lo;
        } else if bits == 16 {
            st.regs[EAX] = (st.regs[EAX] & !0xFFFF) | lo;
            st.regs[EDX] = (st.regs[EDX] & !0xFFFF) | hi;
        } else {
            st.regs[EAX] = lo;
            st.regs[EDX] = hi;
        }
        st.regs[dreg] = (st.regs[dreg] & !m | (d & m)) & M32;
    })
}

fn mid_esi(rng: &mut Random, st: &mut State) {
    st.regs[ESI] = DATA + DATA_SIZE / 2 + rng.randrange_step(-64, 64, 2);
}

enum Dst {
    Addr(i64),
    Edx,
}

fn acc_equals(dst: Dst, bits: i64) -> Con {
    con(move |rng, st| {
        if rng.random() < 0.5 {
            return;
        }
        let m = (1i64 << bits) - 1;
        let v = st.regs[EAX] & m;
        match dst {
            Dst::Addr(a) => st.write_le(a, v, (bits / 8) as usize),
            Dst::Edx => st.regs[EDX] = (st.regs[EDX] & !m) | v,
        }
    })
}

impl Edge {
    fn add(&mut self, snip: Snip, group: &str, desc: String, g: &std::sync::Arc<StateGen>, masks: Masks, gpr: &Masks, nstates: usize, traps: bool) {
        self.tests.push(
            Test::new(snip, "edge", group, desc, g.clone()).masks(masks).gpr(gpr.clone()).nstates(nstates).traps(traps),
        );
    }

    /// A test with only what most tests give.
    fn test(&mut self, snip: Snip, group: &str, desc: impl Into<String>, g: std::sync::Arc<StateGen>) -> &mut Test {
        self.tests.push(Test::new(snip, "edge", group, desc, g));
        self.tests.last_mut().unwrap()
    }

    /// Flag observation templates around `code`.
    fn flags(&mut self, group: &str, code: &[String], f: F) {
        let g = StateGen::with(f.cons, None, f.df);
        let desc = describe(code);
        let (snip, masks) = t::t_setcc(code, f.undef, f.esp);
        self.add(snip.share(), group, format!("{desc} | setcc"), &g, masks, &f.gpr, f.nstates, f.traps);
        let (snip, masks) = t::t_successor(code, f.undef, f.esp);
        self.add(snip.share(), group, format!("{desc} | successor"), &g, masks, &f.gpr, f.nstates, f.traps);
        if f.undef & U_CF == 0 {
            for s in t::t_carry(code, f.esp) {
                self.add(s.share(), group, format!("{desc} | carry"), &g, Masks::new(), &f.gpr, f.nstates, f.traps);
            }
        }
        let ccs: Vec<&str> = if f.all_branches {
            CCS.to_vec()
        } else {
            let out = (0..4).map(|k| CCS[(self.cc_cursor + 4 * k) % 16]).collect();
            self.cc_cursor += 1;
            out
        };
        for cc in ccs {
            if cc_flags(cc) & f.undef != 0 {
                continue;
            }
            self.add(t::t_branch(code, cc, f.esp).share(), group, format!("{desc} | j{cc}"), &g, Masks::new(), &f.gpr, 24, f.traps);
        }
    }

    fn flags0(&mut self, group: &str, code: Vec<String>) {
        self.flags(group, &code, F::default());
    }

    fn shifts(&mut self) {
        let counts = [0, 1, 2, 7, 8, 9, 15, 16, 17, 31, 32, 33];
        for op in ["shl", "sal", "shr", "sar", "rol", "ror", "rcl", "rcr"] {
            for bits in [8i64, 16, 32] {
                let rs = reg(bits);
                let dsts = [rs[0].to_owned(), (if bits == 8 { rs[4] } else { rs[3] }).to_owned(), format!("{} ptr [{}]", ptr(bits), hb(A))];
                for dst in &dsts {
                    for n in counts {
                        let undef = undefined_flags(op, bits, Some(n & 31));
                        self.flags(&format!("shift {op} r/m{bits}, imm"), &lines![format!("{op} {dst}, {n}")], F { undef, ..F::default() });
                    }
                    for (lo, hi) in [(0, 0), (1, 1), (2, bits - 1), (bits, bits), (bits + 1, 31), (32, 32), (33, 255)] {
                        if lo > hi {
                            continue;
                        }
                        let mut undef = 0;
                        for c in lo..=hi {
                            undef |= undefined_flags(op, bits, Some(c & 31));
                        }
                        self.flags(
                            &format!("shift {op} r/m{bits}, cl"),
                            &lines![format!("{op} {dst}, cl")],
                            F { cons: vec![c_reg_part(ECX, lo, hi)], undef, ..F::default() },
                        );
                    }
                }
            }
        }
        // Count zero must leave the flags of an earlier instruction intact.
        for op in ["shl", "shr", "sar", "rol", "rcr"] {
            self.flags(
                "shift count 0 keeps flags",
                &lines!["cmp eax, ebx", format!("{op} edx, cl")],
                F { cons: vec![c_reg_part(ECX, 0, 0)], all_branches: true, ..F::default() },
            );
            self.flags("shift count 0 keeps flags", &lines!["cmp eax, ebx", format!("{op} edx, 0")], F { all_branches: true, ..F::default() });
        }
    }

    fn double_shifts(&mut self) {
        for op in ["shld", "shrd"] {
            for dst in ["eax".to_owned(), format!("dword ptr [{}]", hb(A))] {
                for n in [0, 1, 2, 8, 16, 31] {
                    self.flags(
                        &format!("{op} r/m32, r32, imm"),
                        &lines![format!("{op} {dst}, ebx, {n}")],
                        F { undef: undefined_flags(op, 32, Some(n)), ..F::default() },
                    );
                }
                for (lo, hi) in [(0, 0), (1, 1), (2, 31), (32, 63)] {
                    let mut undef = 0;
                    for c in lo..=hi {
                        undef |= undefined_flags(op, 32, Some(c & 31));
                    }
                    self.flags(
                        &format!("{op} r/m32, r32, cl"),
                        &lines![format!("{op} {dst}, ebx, cl")],
                        F { cons: vec![c_reg_part(ECX, lo, hi)], undef, ..F::default() },
                    );
                }
            }
        }
    }

    fn muldiv(&mut self) {
        let er = || vec![con(edge_regs)];
        for bits in [8i64, 16, 32] {
            let rs = reg(bits);
            let m = format!("{} ptr [{}]", ptr(bits), hb(A));
            for op in ["mul", "imul"] {
                for src in [rs[3].to_owned(), m.clone()] {
                    self.flags(&format!("{op} r/m{bits}"), &lines![format!("{op} {src}")], F { cons: er(), undef: SZP, ..F::default() });
                }
            }
            if bits > 8 {
                self.flags(&format!("imul r{bits}, r/m{bits}"), &lines![format!("imul {}, {}", rs[0], rs[3])], F { cons: er(), undef: SZP, ..F::default() });
                self.flags(&format!("imul r{bits}, r/m{bits}"), &lines![format!("imul {}, {m}", rs[1])], F { cons: er(), undef: SZP, ..F::default() });
                for imm in [3, -1, 0x7F, -128, 1000, 0x7FFF] {
                    self.flags(
                        &format!("imul r{bits}, r/m{bits}, imm"),
                        &lines![format!("imul {}, {}, {imm}", rs[0], rs[3])],
                        F { cons: er(), undef: SZP, ..F::default() },
                    );
                }
            }
            for op in ["div", "idiv"] {
                let r = rs[3];
                let dreg = EBX;
                let undef = U_CF | U_OF | U_SF | U_ZF | U_PF;
                self.flags(
                    &format!("{op} r/m{bits}"),
                    &lines![format!("{op} {r}")],
                    F { cons: vec![c_div(bits, op == "idiv", Some(dreg), 0, None)], undef, ..F::default() },
                );
                let mo = MemOp::new(None, None, 1, A, bits / 8, "ds");
                self.flags(
                    &format!("{op} r/m{bits}"),
                    &lines![format!("{op} {m}")],
                    F { cons: vec![c_div(bits, op == "idiv", None, 0, Some(mo))], undef, ..F::default() },
                );
                // Overflow and division by zero: both sides must trap.
                let first: (i128, i64) = if op == "div" { (1i128 << (2 * bits - 1), 1i64 << bits) } else { (-(1i128 << (2 * bits - 1)), -1) };
                for (n, d) in [first, (5, 0)] {
                    self.flags(
                        &format!("{op} r/m{bits} faults"),
                        &lines![format!("{op} {r}")],
                        F { cons: vec![dividend(bits, n, dreg, d)], undef, nstates: 4, traps: true, ..F::default() },
                    );
                }
            }
        }
        // cdq/cbw/cwde/cwd
        for op in ["cdq", "cbw", "cwde", "cwd"] {
            self.flags("sign extension", &lines![op], F { cons: er(), ..F::default() });
        }
    }

    fn bits(&mut self) {
        let mid = MemOp::new(Some(ESI), None, 1, 0, 4, "ds");
        for op in ["bt", "bts", "btr", "btc"] {
            for bits in [16i64, 32] {
                let (r0, r1) = (reg(bits)[0], reg(bits)[1]);
                self.flags(&format!("{op} r{bits}, r{bits}"), &lines![format!("{op} {r0}, {r1}")], F { undef: OSP, ..F::default() });
                for n in [0, 5, bits - 1, bits, bits + 3, 255] {
                    self.flags(&format!("{op} r{bits}, imm"), &lines![format!("{op} {r0}, {n}")], F { undef: OSP, ..F::default() });
                    self.flags(
                        &format!("{op} m{bits}, imm"),
                        &lines![format!("{op} {} ptr [esi], {n}", ptr(bits))],
                        F { cons: vec![c_ptr(mid)], undef: OSP, ..F::default() },
                    );
                }
                for (lo, hi) in [(-64, 64), (-0x3FFFF, 0x3FFFF), (bits - 1, bits + 1)] {
                    self.flags(
                        &format!("{op} m{bits}, r{bits}"),
                        &lines![format!("{op} {} ptr [esi], {r1}", ptr(bits))],
                        F { cons: vec![con(mid_esi), c_reg(ECX, move |rng| rng.randint(lo, hi))], undef: OSP, ..F::default() },
                    );
                }
            }
        }
        for op in ["bsf", "bsr"] {
            for bits in [16i64, 32] {
                for zero in [false, true] {
                    let cons = if zero { vec![c_reg(EBX, |_| 0)] } else { Vec::new() };
                    self.flags(
                        &format!("{op} r{bits}, r/m{bits}"),
                        &lines![format!("{op} {}, {}", reg(bits)[0], reg(bits)[3])],
                        F { cons, undef: U_CF | U_OF | U_SF | U_PF, ..F::default() },
                    );
                }
            }
        }
        self.flags0("bswap", lines!["bswap ecx"]);
    }

    fn strings(&mut self) {
        for base in ["movs", "stos", "lods", "scas", "cmps"] {
            for (sz, suf) in [(1, "b"), (2, "w"), (4, "d")] {
                for rep in ["", "rep", "repne"] {
                    if !rep.is_empty() && matches!(base, "movs" | "stos" | "lods") && rep == "repne" {
                        continue;
                    }
                    let pre = match rep {
                        "" => "",
                        "rep" => {
                            if matches!(base, "scas" | "cmps") { "repe " } else { "rep " }
                        }
                        _ => "repne ",
                    };
                    let code = lines![format!("{pre}{base}{suf}")];
                    self.flags(
                        &format!("string {pre}{base}"),
                        &code,
                        F {
                            cons: vec![c_string(&format!("{base}{suf}"), sz, !rep.is_empty())],
                            df: true,
                            all_branches: matches!(base, "scas" | "cmps"),
                            ..F::default()
                        },
                    );
                }
            }
        }
    }

    fn atomics(&mut self) {
        for bits in [8i64, 16, 32] {
            let rs = reg(bits);
            let r1 = if bits > 8 { rs[1] } else { "cl" };
            let m = format!("{} ptr [{}]", ptr(bits), hb(A));
            self.flags0(&format!("xadd r/m{bits}"), lines![format!("xadd {}, {r1}", rs[2])]);
            self.flags0(&format!("xadd r/m{bits}"), lines![format!("lock xadd {m}, {r1}")]);
            self.flags(&format!("cmpxchg r/m{bits}"), &lines![format!("cmpxchg {}, {r1}", rs[2])], F { cons: vec![acc_equals(Dst::Edx, bits)], ..F::default() });
            self.flags(&format!("cmpxchg r/m{bits}"), &lines![format!("lock cmpxchg {m}, {r1}")], F { cons: vec![acc_equals(Dst::Addr(A), bits)], ..F::default() });
            self.flags0(&format!("xchg r/m{bits}"), lines![format!("xchg {m}, {r1}")]);
            self.flags0(&format!("xchg r/m{bits}"), lines![format!("xchg {}, {r1}", rs[2])]);
            for op in ["add", "sub", "and", "or", "xor"] {
                self.flags0(&format!("lock {op} m{bits}"), lines![format!("lock {op} {m}, {r1}")]);
            }
            for op in ["inc", "dec"] {
                self.flags0(&format!("lock {op} m{bits}"), lines![format!("lock {op} {m}")]);
            }
        }
        // Unaligned operands: inside an aligned 8-byte word, straddling two
        // words, straddling a page.
        let sets: [(i64, &[i64]); 2] = [(16, &[0x0F01, 0x0F07, 0x0FFF]), (32, &[0x0F02, 0x0F03, 0x0F06, 0x0FFE])];
        for (bits, offs) in sets {
            let r1 = reg(bits)[1];
            for off in offs {
                let a = ABS + off;
                let m = format!("{} ptr [{}]", ptr(bits), hb(a));
                let mut cases: Vec<(String, Vec<Con>)> = vec![
                    (format!("lock xadd {m}, {r1}"), Vec::new()),
                    (format!("lock cmpxchg {m}, {r1}"), vec![acc_equals(Dst::Addr(a), bits)]),
                    (format!("xchg {m}, {r1}"), Vec::new()),
                ];
                for op in ["add", "sub", "and", "or", "xor"] {
                    cases.push((format!("lock {op} {m}, {r1}"), Vec::new()));
                }
                for op in ["inc", "dec"] {
                    cases.push((format!("lock {op} {m}"), Vec::new()));
                }
                for (code, cons) in cases {
                    let (snip, masks) = t::t_setcc(std::slice::from_ref(&code), 0, false);
                    self.test(snip.share(), &format!("unaligned atomics m{bits}"), format!("{code} | setcc"), StateGen::new(cons)).masks = masks;
                }
            }
        }
        self.flags0("xchg r8h", lines!["xchg ah, al"]);
        self.flags0("xchg same", lines!["xchg eax, eax"]);
        // Same register as both operands (not used by the game).
        for code in ["xadd eax, eax", "xadd cl, cl", "xadd dx, dx", "cmpxchg eax, eax", "cmpxchg ecx, ecx", "cmpxchg al, al", "xchg cl, cl"] {
            self.flags0("same-register atomics", lines![code]);
        }
    }

    fn high_bytes(&mut self) {
        let a = hb(A);
        for code in [
            "add ah, bh".to_owned(),
            "sub al, ah".to_owned(),
            "adc ah, al".to_owned(),
            "sbb dh, ch".to_owned(),
            "cmp ah, 5".to_owned(),
            "test ch, dh".to_owned(),
            "inc ah".to_owned(),
            "dec bh".to_owned(),
            "neg dh".to_owned(),
            "not ch".to_owned(),
            "mov ah, ch".to_owned(),
            "movzx eax, ah".to_owned(),
            "movsx ecx, bh".to_owned(),
            "shl bh, cl".to_owned(),
            "xor ah, ah".to_owned(),
            "and ch, 0x0f".to_owned(),
            "or dh, al".to_owned(),
            "setl ah".to_owned(),
            "setb ch".to_owned(),
            "mov ax, -1".to_owned(),
            "mov al, 5".to_owned(),
            format!("mov ah, byte ptr [{a}]"),
            format!("mov byte ptr [{a}], dh"),
            format!("cmp byte ptr [{a}], bh"),
        ] {
            self.flags0("high-byte registers", vec![code]);
        }
    }

    fn extensions(&mut self) {
        let (bm, wm) = (format!("byte ptr [{}]", hb(A)), format!("word ptr [{}]", hb(A)));
        for src in ["al".to_owned(), "ah".to_owned(), "bl".to_owned(), "ax".to_owned(), "bx".to_owned(), bm, wm] {
            let byte = src.starts_with("byte") || matches!(src.as_str(), "al" | "ah" | "bl");
            let is_word_reg = matches!(src.as_str(), "ax" | "bx");
            for op in ["movzx", "movsx"] {
                let dsts: &[&str] = if !src.ends_with('x') || is_word_reg { &["eax", "ecx"] } else { &["eax", "ecx", "cx"] };
                for dst in dsts {
                    if (src.starts_with("word") || is_word_reg) && *dst == "cx" {
                        continue;
                    }
                    self.flags0("movzx/movsx", lines![format!("{op} {dst}, {src}")]);
                }
            }
            for dst in ["cx", "dx"] {
                if byte {
                    self.flags0("movzx/movsx r16", lines![format!("movzx {dst}, {src}")]);
                    self.flags0("movzx/movsx r16", lines![format!("movsx {dst}, {src}")]);
                }
            }
        }
    }

    fn lea(&mut self) {
        for code in [
            "lea eax, [ebx+ecx*8+0x7fffffff]",
            "lea eax, [eax+eax*4]",
            "lea esi, [esi-1]",
            "lea ecx, [edx*2+0x80000000]",
            "lea edx, [ebp-0x10]",
            "lea ax, [ecx+edx]",
            "lea edi, [esi+edi*8-4]",
            "lea eax, [0xfffffffc]",
        ] {
            self.flags0("lea wraparound", lines![code]);
        }
    }

    fn flag_ops(&mut self) {
        let ah_rand = con(|rng, st| st.regs[EAX] = (st.regs[EAX] & !0xFF00) | (rng.getrandbits(8) << 8));
        self.flags("sahf", &lines!["sahf"], F { cons: vec![ah_rand], all_branches: true, ..F::default() });
        let g = || Masks::from([(EAX as i64, !0x1000 & M32)]);
        self.flags("lahf", &lines!["lahf"], F { gpr: g(), ..F::default() });
        self.flags("lahf after cmp", &lines!["cmp eax, ebx", "lahf"], F { gpr: g(), ..F::default() });
        self.flags("lahf after inc", &lines!["inc eax", "lahf"], F { gpr: g(), ..F::default() });
        for code in [
            lines!["cmc"],
            lines!["clc"],
            lines!["stc"],
            lines!["cmp eax, ebx", "cmc"],
            lines!["stc", "inc eax"],
            lines!["clc", "dec eax"],
            lines!["cmp eax, ebx", "inc ecx"],
            lines!["cmp eax, ebx", "clc"],
            lines!["test eax, eax", "stc"],
            lines!["sub eax, ebx", "cmc"],
        ] {
            self.flags("flag manipulation", &code, F { all_branches: true, ..F::default() });
        }
        self.flags0("cld/std", lines!["std"]);
        self.flags0("cld/std", lines!["cld"]);
        // popf (16-bit) and pushf: low word of EFLAGS only.
        let word_flags = con(|rng, st| st.write_le(ESP0 + 4 - t::ESP_SHIFT, rand_eflags(rng, true) & 0xFFFF, 2));
        self.flags("popf/pushf 16-bit", &lines!["popf"], F { cons: vec![word_flags], esp: true, all_branches: true, ..F::default() });
        let (snip, masks) = t::t_setcc(&lines!["pushf", "pop ax"], 0, true);
        let test = self.test(snip.share(), "popf/pushf 16-bit", "pushf | setcc", StateGen::new(Vec::new()));
        test.masks = masks;
        test.gpr_masks = Masks::from([(EAX as i64, !0x10 & M32)]);
    }

    /// Registers and memory a flag producer read change before the consumer;
    /// the lazily evaluated flags must use the old values.
    fn lazy_flags(&mut self) {
        let m = format!("dword ptr [{}]", hb(A));
        let seqs = [
            lines!["cmp eax, ebx", "mov eax, ecx"],
            lines!["cmp eax, ebx", "mov ebx, 7", "xchg eax, ecx"],
            lines!["test eax, eax", "mov eax, 0"],
            lines!["test eax, ebx", "lea eax, [eax+1]"],
            lines!["sub eax, ebx", "mov eax, edx"],
            lines!["add eax, ebx", "mov ebx, eax", "mov eax, 3"],
            lines![format!("cmp {m}, eax"), format!("mov {m}, ebx")],
            lines![format!("cmp eax, {m}"), format!("inc dword ptr [{}]", hb(A + 4))],
            lines!["and eax, ebx", "push eax", "pop ebx"],
            lines!["cmp al, bl", "mov al, cl"],
            lines!["xor eax, eax", "mov eax, ebx"],
            lines!["neg eax", "mov eax, ecx"],
            lines!["inc eax", "mov eax, ebx"],
            lines!["cmp ax, bx", "mov ax, cx"],
            lines!["imul eax, ebx", "mov eax, ecx"],
            lines!["bt eax, ecx", "mov eax, 0"],
            lines!["sahf", "mov eax, 0"],
            lines!["shl eax, 3", "mov eax, ebx"],
            lines!["sar eax, cl", "mov eax, ebx"],
            lines!["cmp eax, ebx", "movzx eax, cl"],
            lines!["cmp eax, ebx", "cdq"],
            lines!["cmp eax, ebx", "lea eax, [ebx+ecx]"],
            lines![format!("cmpxchg {m}, ecx"), "mov eax, 0"],
            lines!["xadd eax, ebx", "mov ebx, 0", "mov eax, 0"],
            lines!["cmp eax, ebx", "setl cl", "mov eax, ecx"],
        ];
        for code in &seqs {
            let mut undef = if code[0].starts_with("imul") { SZP } else { 0 };
            if code[0].starts_with("bt") {
                undef = OSP;
            }
            if code[0].starts_with("sar eax, cl") {
                self.flags(
                    "lazy flags: operands change before use",
                    code,
                    F { cons: vec![c_reg_part(ECX, 1, 1)], all_branches: true, ..F::default() },
                );
                continue;
            }
            if code[0].starts_with("shl") {
                undef = U_OF;
            }
            self.flags("lazy flags: operands change before use", code, F { undef, all_branches: true, ..F::default() });
        }
        // Two consumers in different blocks: the second reads materialised flags.
        for prod in ["cmp eax, ebx", "test eax, ecx", "sub eax, ebx", "add eax, ebx", "dec eax"] {
            for (c1, c2) in [("l", "g"), ("b", "a"), ("e", "s"), ("le", "be"), ("o", "p")] {
                let (t1, t2, d) = (t::label("x"), t::label("y"), t::label("z"));
                let f = hb(SLOT_FLAGS);
                let snip = Snippet::new(lines![
                    "popfd",
                    prod,
                    format!("j{c1} {t1}"),
                    format!("j{c2} {t2}"),
                    format!("mov byte ptr [{f}], 1"),
                    format!("jmp {d}"),
                    format!("{t1}:"),
                    format!("mov byte ptr [{f}], 2"),
                    format!("jmp {d}"),
                    format!("{t2}:"),
                    format!("mov byte ptr [{f}], 3"),
                    format!("{d}:"),
                    "ret",
                ]);
                self.test(snip.share(), "two branches on one compare", format!("{prod} ; j{c1} ; j{c2}"), StateGen::new(Vec::new())).nstates = 32;
            }
        }
        // sbb/adc idioms on lazily evaluated CF.
        for code in [
            lines!["cmp eax, ebx", "sbb eax, eax"],
            lines!["neg eax", "sbb eax, eax"],
            lines!["cmp eax, 1", "sbb eax, -1"],
            lines!["sub eax, ebx", "adc ecx, 0"],
            lines!["add eax, ebx", "adc edx, ecx"],
            lines!["test eax, eax", "sbb ecx, ecx"],
            lines!["shr eax, 1", "adc eax, 0"],
            lines!["bt ecx, 3", "sbb eax, eax"],
            lines!["cmp al, 0x80", "rcr eax, 1"],
            lines!["sub eax, ebx", "sbb edx, ecx"],
            lines!["inc eax", "adc ebx, 0"],
            lines!["stc", "adc eax, ebx"],
        ] {
            let undef = if code[0].starts_with("bt") { OSP } else { 0 };
            self.flags("carry idioms", &code, F { undef, all_branches: true, ..F::default() });
        }
    }

    fn misc(&mut self) {
        self.flags(
            "xlat",
            &lines!["xlatb"],
            F { cons: vec![con(|rng, st| st.regs[EBX] = DATA + rng.randrange(0x100, 0x8000))], ..F::default() },
        );
        let esp = || F { esp: true, ..F::default() };
        self.flags("enter/leave", &lines!["enter 0x20, 0", "leave"], esp());
        self.flags("enter/leave", &lines!["mov ebp, esp", "sub esp, 0x10", "leave"], esp());
        self.flags("pushad/popad", &lines!["pushad", "mov eax, 1", "mov ebx, 2", "popad"], esp());
        self.flags(
            "push/pop",
            &lines!["push eax", format!("push dword ptr [{}]", hb(A)), "pop ecx", format!("pop dword ptr [{}]", hb(A + 8))],
            esp(),
        );
        self.flags("push/pop", &lines!["push 0x12345678", "push -1", "pop eax", "pop ebx"], esp());
        self.flags("push/pop", &lines!["push esp", "pop eax"], esp());
        self.flags("push/pop", &lines!["pop dword ptr [esp]"], esp());
        self.flags("push/pop", &lines!["push ax", "pop cx"], esp());
        for cc in ["o", "b", "e", "be", "s", "p", "l", "le"] {
            self.flags0("cmov (not used by the game)", lines!["cmp eax, ebx", format!("cmov{cc} ecx, edx")]);
        }
        for code in [
            "sub eax, eax", "xor eax, eax", "xor ax, ax", "xor al, al", "sub ebx, ebx", "or eax, eax", "and eax, eax",
            "test eax, eax", "cmp eax, eax", "sbb eax, eax", "adc eax, eax", "add eax, eax",
        ] {
            self.flags("same-register idioms", &lines![code], F { all_branches: true, ..F::default() });
        }
        for bits in [8i64, 16, 32] {
            let (r, m) = (reg(bits)[2], format!("{} ptr [{}]", ptr(bits), hb(A)));
            for op in ["neg", "not", "inc", "dec"] {
                self.flags(&format!("unary r/m{bits}"), &lines![format!("{op} {r}")], F { all_branches: true, ..F::default() });
                self.flags0(&format!("unary r/m{bits}"), lines![format!("{op} {m}")]);
            }
            for op in ["adc", "sbb", "add", "sub", "cmp", "and", "or", "xor", "test"] {
                self.flags0(&format!("binary r/m{bits}"), lines![format!("{op} {r}, {}", reg(bits)[3])]);
                self.flags0(&format!("binary r/m{bits}"), lines![format!("{op} {m}, {}", reg(bits)[3])]);
                let imm = match bits {
                    8 => 0x80,
                    16 => 0x8000,
                    _ => -1,
                };
                self.flags0(&format!("binary r/m{bits}"), lines![format!("{op} {r}, {imm}")]);
            }
        }
    }

    /// Loops, jecxz, calls through every form, ret n and switch tables.
    fn control(&mut self) {
        let f = hb(SLOT_FLAGS);
        for op in ["loop", "loope", "loopne", "jecxz"] {
            let (l, d) = (t::label("t"), t::label("d"));
            let mut lines = lines!["popfd"];
            if matches!(op, "loope" | "loopne") {
                lines.push("cmp eax, ebx".to_owned());
            }
            lines.extend(lines![
                format!("{op} {l}"),
                format!("mov byte ptr [{f}], 1"),
                format!("jmp {d}"),
                format!("{l}:"),
                format!("mov byte ptr [{f}], 2"),
                format!("{d}:"),
                "ret"
            ]);
            let g = StateGen::new(vec![c_reg(ECX, |rng| rng.choice(&[0, 1, 2, 3, 0xFFFFFFFF]))]);
            self.test(Snippet::new(lines).share(), op, op, g);
        }
        // A counted loop.
        let l = t::label("l");
        let snip = Snippet::new(lines!["popfd", "xor eax, eax", format!("{l}:"), "add eax, ecx", format!("loop {l}"), "ret"]);
        self.test(snip.share(), "loop", "loop sum", StateGen::new(vec![c_reg(ECX, |rng| rng.randint(1, 20))]));
        // Calls. The callees are separate snippets (functions) that both
        // sides run; they are not tests themselves.
        let stub1 = stub(lines!["add eax, 0x11", "ret"]);
        let stub2 = stub(lines!["add eax, ebx", "ret 8"]);
        let (s1, s2, a) = (stub1.name.clone(), stub2.name.clone(), hb(A));
        let calls: Vec<(Vec<String>, Vec<Con>)> = vec![
            (lines![format!("call {s1}")], Vec::new()),
            (lines!["push 1", "push 2", format!("call {s2}")], Vec::new()),
            (lines![format!("mov ecx, offset {s1}"), "call ecx"], Vec::new()),
            (lines![format!("mov dword ptr [{a}], offset {s1}"), format!("call dword ptr [{a}]")], Vec::new()),
            (
                lines![format!("mov dword ptr [esi+8], offset {s1}"), "call dword ptr [esi+8]"],
                vec![c_ptr(MemOp::new(Some(ESI), None, 1, 8, 4, "ds"))],
            ),
        ];
        for (code, cons) in calls {
            let mut lines = lines!["popfd"];
            lines.extend(t::save_esp(true));
            lines.extend_from_slice(&code);
            lines.extend(t::restore_esp(true));
            lines.push("ret".to_owned());
            let snip = with_deps(lines, vec![stub1.clone(), stub2.clone()]);
            self.test(snip, "call", code.join(" ; "), StateGen::new(cons)).nstates = 16;
        }
        // A call that ends the state, as the tester's _exit does by reading the exit address
        // (driver.rs, EXIT), then a jump to itself, as the copies of functions that end in a call
        // that does not return have (generate.rs, seal). Lifted, the jump is a loop with no way
        // out, which Clang deleted with every path into it (#354).
        let faults = stub(lines!["mov eax, dword ptr [0x0e0e0000]", "ret"]);
        let (l, d) = (t::label("l"), t::label("d"));
        let lines = lines![
            "popfd",
            format!("mov byte ptr [{f}], 1"),
            "test eax, eax",
            format!("jz {d}"),
            format!("mov byte ptr [{f}], 2"),
            format!("{d}:"),
            format!("call {}", faults.name),
            format!("{l}:"),
            format!("jmp {l}")
        ];
        let test = self.test(with_deps(lines, vec![faults]), "jump to itself", "call that faults ; jmp $", StateGen::new(Vec::new()));
        test.nstates = 8;
        test.traps = true;
        // Unmapped, as the copies' tests have it, rather than filled on demand.
        test.opts |= OPT_NO_DEMAND;
        // ret n
        for n in [0, 4, 8, 0x10] {
            let lines = if n != 0 { lines!["popfd", format!("ret {n}")] } else { lines!["popfd", "ret"] };
            self.test(Snippet::new(lines).share(), "ret imm16", format!("ret {n}"), StateGen::new(Vec::new())).nstates = 8;
        }
        // A switch table resolved from `cmp reg, N; ja default; jmp [reg*4+table]`.
        let (tbl, dflt) = (t::label("tbl"), t::label("def"));
        let cases: Vec<String> = (0..5).map(|_| t::label("c")).collect();
        let mut lines = lines!["popfd", "cmp eax, 4", format!("ja {dflt}"), format!("jmp dword ptr [eax*4+{tbl}]")];
        for (k, c) in cases.iter().enumerate() {
            lines.extend(lines![format!("{c}:"), format!("mov ecx, {}", k + 10), "ret"]);
        }
        lines.extend(lines![format!("{dflt}:"), "mov ecx, 99", "ret", ".p2align 2", format!("{tbl}:")]);
        lines.extend(cases.iter().map(|c| format!(".long {c}")));
        self.test(
            Snippet::new(lines).share(),
            "switch table",
            "jmp [eax*4+table]",
            StateGen::new(vec![c_reg(EAX, |rng| rng.choice(&[0, 1, 2, 3, 4, 5, 0xFFFFFFFF]))]),
        );
        // Switches with a compare that does not bound the index on every path
        // to the jump: all four entries of the table are reachable. Each body
        // gets the table and default labels and ends in the jump.
        let a = hb(A);
        type Body = Box<dyn Fn(&str, &str) -> Vec<String>>;
        let join: Body = Box::new(|tbl, dflt| {
            let (disp, other) = (t::label("disp"), t::label("other"));
            lines![
                "test ebx, ebx",
                format!("jnz {other}"),
                "cmp eax, 1",
                format!("ja {dflt}"),
                format!("{disp}:"),
                format!("jmp dword ptr [eax*4+{tbl}]"),
                format!("{other}:"),
                "and eax, 3",
                format!("jmp {disp}"),
            ]
        });
        let slot_write = |write: Vec<String>| -> Body {
            let a = a.clone();
            Box::new(move |tbl, dflt| {
                let mut out = lines![format!("mov dword ptr [{a}], eax"), format!("cmp dword ptr [{a}], 1"), format!("ja {dflt}")];
                out.extend_from_slice(&write);
                out.extend(lines![format!("mov ecx, dword ptr [{a}]"), format!("jmp dword ptr [ecx*4+{tbl}]")]);
                out
            })
        };
        let base_write: Body = Box::new(|tbl, dflt| {
            lines![
                "and eax, 3",
                "mov dword ptr [esi], eax",
                "mov dword ptr [esi+4], 0",
                "cmp dword ptr [esi+4], 1",
                format!("ja {dflt}"),
                "sub esi, 4",
                "mov ecx, dword ptr [esi+4]",
                format!("jmp dword ptr [ecx*4+{tbl}]"),
            ]
        });
        let push: Body = Box::new(|tbl, dflt| {
            lines![
                "and eax, 3",
                "mov dword ptr [esp+4], eax",
                "mov dword ptr [esp+8], 0",
                "cmp dword ptr [esp+8], 1",
                format!("ja {dflt}"),
                "push ebx",
                "mov ecx, dword ptr [esp+8]",
                format!("jmp dword ptr [ecx*4+{tbl}]"),
            ]
        });
        let index = c_reg(EAX, |rng| rng.choice(&[0, 1, 2, 3, 4, 5, 0xFFFFFFFF]));
        let switches: Vec<(&str, Body, Vec<Con>, bool)> = vec![
            ("cmp on one path to a join", join, vec![c_reg(EBX, |rng| rng.choice(&[0, 1]))], false),
            ("inc [slot] after cmp", slot_write(lines![format!("inc dword ptr [{a}]")]), Vec::new(), false),
            ("add [slot], 2 after cmp", slot_write(lines![format!("add dword ptr [{a}], 2")]), Vec::new(), false),
            ("pop [slot] after cmp", slot_write(lines!["push 3", format!("pop dword ptr [{a}]")]), Vec::new(), true),
            ("mov [slot], imm after cmp", slot_write(lines![format!("mov dword ptr [{a}], 3")]), Vec::new(), false),
            ("base register changed after cmp", base_write, vec![c_ptr(MemOp::new(Some(ESI), None, 1, 0, 8, "ds"))], false),
            ("push after cmp [esp+8]", push, Vec::new(), true),
        ];
        for (desc, body, cons, stack) in switches {
            let (tbl, dflt, done) = (t::label("tbl"), t::label("def"), t::label("done"));
            let cases: Vec<String> = (0..4).map(|_| t::label("c")).collect();
            let mut lines = lines!["popfd"];
            lines.extend(t::save_esp(stack));
            lines.extend(body(&tbl, &dflt));
            for (k, c) in cases.iter().enumerate() {
                lines.extend(lines![format!("{c}:"), format!("mov edx, {}", k + 10), format!("jmp {done}")]);
            }
            lines.extend(lines![format!("{dflt}:"), "mov edx, 99", format!("{done}:")]);
            lines.extend(t::restore_esp(stack));
            lines.extend(lines!["ret", ".p2align 2", format!("{tbl}:")]);
            lines.extend(cases.iter().map(|c| format!(".long {c}")));
            lines.push(".long 0".to_owned());
            let mut all = vec![index.clone()];
            all.extend(cons);
            self.test(Snippet::new(lines).share(), "switch bound", desc, StateGen::new(all));
        }
    }

    fn jumper() -> Con {
        con(|rng, st| {
            let last = rng.getrandbits(32);
            st.regs[ECX] = rng.choice(&[0, 1, 5, last]);
        })
    }

    fn top(callee: &Snip, deps: &[Snip], args: &[String]) -> Snip {
        let mut lines = lines!["popfd"];
        lines.extend(t::save_esp(true));
        lines.extend_from_slice(args);
        lines.push(format!("call {}", callee.name));
        lines.extend(t::restore_esp(true));
        lines.push("ret".to_owned());
        let mut all = vec![callee.clone()];
        all.extend_from_slice(deps);
        with_deps(lines, all)
    }

    /// Jumps that resume a function further up the call stack: longjmp to a
    /// setjmp return address, an SEH __except block called the way
    /// _except_handler3 calls it, a C++ catch continuation jumped to the way
    /// _JumpToContinuation does. The jumping code imitates MSVC's CRT.
    fn nonlocal_jumps(&mut self) {
        let (buf, obs) = (hb(ABS + 0x200), ABS + 0x600);
        let mut sj = stub_snippet(lines![
            "mov edx, dword ptr [esp+4]",
            "mov dword ptr [edx], ebp",
            "mov dword ptr [edx+4], ebx",
            "mov dword ptr [edx+8], edi",
            "mov dword ptr [edx+12], esi",
            "mov dword ptr [edx+16], esp",
            "mov eax, dword ptr [esp]",
            "mov dword ptr [edx+20], eax",
            "xor eax, eax",
            "ret",
        ]);
        sj.symbol = "__setjmp3".to_owned();
        let sj = sj.share();
        let lj = stub(lines![
            "mov edx, dword ptr [esp+4]",
            "mov eax, dword ptr [esp+8]",
            "mov ebp, dword ptr [edx]",
            "mov ebx, dword ptr [edx+4]",
            "mov edi, dword ptr [edx+8]",
            "mov esi, dword ptr [edx+12]",
            "cmp eax, 1",
            "adc eax, 0",
            "mov esp, dword ptr [edx+16]",
            "add esp, 4",
            "jmp dword ptr [edx+20]",
        ]);
        // longjmp(buf, ecx) two calls down if the caller's edx was odd.
        let mut deep = stub_snippet(Vec::new());
        let skip = stub_label_next();
        deep.lines.extend(lines![
            format!("test byte ptr [{}], 1", hb(obs + 12)),
            format!("jz {skip}"),
            "push ecx",
            format!("push {buf}"),
            format!("call {}", lj.name),
            format!("{skip}:"),
            "ret",
        ]);
        let deep = deep.share();
        let mid = stub(lines!["push esi", format!("call {}", deep.name), "pop esi", "ret"]);
        for frame in [true, false] {
            let mut func = stub_snippet(Vec::new());
            let res = stub_label_next();
            if frame {
                func.lines.extend(lines!["push ebp", "mov ebp, esp"]);
            }
            func.lines.extend(lines![
                "push ebx",
                "push esi",
                "push edi",
                format!("mov dword ptr [{}], edx", hb(obs + 12)),
                "mov ebx, 0x1234",
                "mov esi, edx",
                format!("push {buf}"),
                format!("call {}", sj.name),
                "add esp, 4",
                "test eax, eax",
                format!("jnz {res}"),
                "mov ebx, 7",
                "mov esi, 8",
                "mov edi, 9",
                format!("call {}", mid.name),
                "mov eax, 0x55",
                format!("{res}:"),
                "add eax, ebx",
                "add eax, esi",
                "pop edi",
                "pop esi",
                "pop ebx",
            ]);
            if frame {
                func.lines.push("pop ebp".to_owned());
            }
            func.lines.push("ret".to_owned());
            let snip = Self::top(&func.share(), &[sj.clone(), lj.clone(), deep.clone(), mid.clone()], &[]);
            let word = if frame { "with" } else { "without" };
            self.test(snip, "non-local jump", format!("longjmp to setjmp {word} a frame pointer"), StateGen::new(vec![Self::jumper()]));
        }
        // Recursion: every activation calls setjmp, the innermost one
        // longjmps to the one at depth esi.
        let depths = con(|rng, st| {
            st.regs[EDI] = rng.randint(0, 5);
            st.regs[ESI] = rng.randint(0, st.regs[EDI]);
        });
        for frame in [true, false] {
            let mut rec = stub_snippet(Vec::new());
            let (res, out, bottom) = (stub_label_next(), stub_label_next(), stub_label_next());
            if frame {
                rec.lines.extend(lines!["push ebp", "mov ebp, esp"]);
            }
            rec.lines.extend(lines![
                "mov eax, edi",
                "shl eax, 5",
                format!("add eax, {buf}"),
                "push 0",
                "push eax",
                format!("call {}", sj.name),
                "add esp, 8",
                "test eax, eax",
                format!("jnz {res}"),
                "test edi, edi",
                format!("jz {bottom}"),
                "dec edi",
                format!("call {}", rec.name),
                "inc edi",
                "lea eax, [eax+edi+0x100]",
                format!("jmp {out}"),
                format!("{bottom}:"),
                "mov eax, esi",
                "shl eax, 5",
                format!("add eax, {buf}"),
                "push ecx",
                "push eax",
                format!("call {}", lj.name),
                format!("{res}:"),
                format!("mov dword ptr [edi*4+{}], eax", hb(obs)),
                "lea eax, [eax+edi*8]",
                format!("{out}:"),
            ]);
            if frame {
                rec.lines.extend(lines!["mov esp, ebp", "pop ebp"]);
            }
            rec.lines.push("ret".to_owned());
            let snip = Self::top(&rec.share(), &[sj.clone(), lj.clone()], &[]);
            let word = if frame { "with" } else { "without" };
            self.test(
                snip,
                "non-local jump",
                format!("longjmp to an outer activation of a recursive function {word} a frame pointer"),
                StateGen::new(vec![Self::jumper(), depths.clone()]),
            );
        }
        // SEH: a scope table with an __except block (filter and handler) and
        // a nested __finally block (no filter).
        let filt = stub(lines![format!("mov dword ptr [{}], ebp", hb(obs)), "mov eax, 1", "ret"]);
        let fin = stub(lines![format!("add dword ptr [{}], 1", hb(obs + 4)), "ret"]);
        let mut raiser = stub_snippet(Vec::new());
        let skip = stub_label_next();
        raiser.lines.extend(lines![
            "test ecx, ecx",
            format!("jz {skip}"),
            "push ebp",
            "push ebx",
            "push esi",
            "push edi",
            "mov ebx, dword ptr fs:[0]",
            "mov edi, dword ptr [ebx+8]",
            "push ebp",
            "lea ebp, [ebx+16]",
            "call dword ptr [edi+4]",
            "pop ebp",
            "push ebp",
            "lea ebp, [ebx+16]",
            "call dword ptr [edi+20]",
            "pop ebp",
            "lea ebp, [ebx+16]",
            "call dword ptr [edi+8]",
            format!("{skip}:"),
            "ret",
        ]);
        let raiser = raiser.share();
        let mut func = stub_snippet(Vec::new());
        let (handler, done, table) = (stub_label_next(), stub_label_next(), stub_label_next());
        func.lines.extend(lines![
            "push ebp",
            "mov ebp, esp",
            "push -1",
            format!("push offset {table}"),
            format!("push offset {}", fin.name),
            "mov eax, dword ptr fs:[0]",
            "push eax",
            "mov dword ptr fs:[0], esp",
            "sub esp, 8",
            "push ebx",
            "push esi",
            "push edi",
            "mov dword ptr [ebp-0x18], esp",
            "mov dword ptr [ebp-4], 1",
            "mov ebx, 0x77",
            format!("call {}", raiser.name),
            "mov eax, ebx",
            format!("jmp {done}"),
            format!("{handler}:"),
            "mov esp, dword ptr [ebp-0x18]",
            "lea eax, [ebx+2]",
            format!("{done}:"),
            "mov dword ptr [ebp-4], -1",
            "mov ecx, dword ptr [ebp-0x10]",
            "mov dword ptr fs:[0], ecx",
            "pop edi",
            "pop esi",
            "pop ebx",
            "mov esp, ebp",
            "pop ebp",
            "ret",
            ".p2align 2",
            format!("{table}:"),
            format!(".long -1, {}, {handler}", filt.name),
            format!(".long 0, 0, {}", fin.name),
        ]);
        let snip = Self::top(&func.share(), &[raiser.clone(), filt.clone(), fin.clone()], &[]);
        self.test(snip, "non-local jump", "SEH __except block called by the dispatcher", StateGen::new(vec![Self::jumper()]));
        // C++: the catch block returns its continuation, the "dispatcher"
        // jumps there with esp and ebp of the frame.
        let cont = stub_label_next();
        let catch = stub(lines![format!("mov dword ptr [{}], ebp", hb(obs + 8)), format!("mov eax, offset {cont}"), "ret"]);
        let mut thrower = stub_snippet(Vec::new());
        let (skip, handlers) = (stub_label_next(), stub_label_next());
        thrower.lines.extend(lines![
            "test ecx, ecx",
            format!("jz {skip}"),
            "push ebp",
            "push ebx",
            "push esi",
            "push edi",
            "mov ebx, dword ptr fs:[0]",
            "push ebp",
            "lea ebp, [ebx+12]",
            format!("call dword ptr [{handlers}+12]"),
            "pop ebp",
            "mov ecx, dword ptr [ebx]",
            "mov dword ptr fs:[0], ecx",
            "mov esp, dword ptr [ebx-4]",
            "lea ebp, [ebx+12]",
            "jmp eax",
            format!("{skip}:"),
            "ret",
        ]);
        let thrower = thrower.share();
        let mut func = stub_snippet(Vec::new());
        let (done, ehstub, funcinfo, unwind, trymap) =
            (stub_label_next(), stub_label_next(), stub_label_next(), stub_label_next(), stub_label_next());
        func.lines.extend(lines![
            "push ebp",
            "mov ebp, esp",
            "push -1",
            format!("push offset {ehstub}"),
            "mov eax, dword ptr fs:[0]",
            "push eax",
            "mov dword ptr fs:[0], esp",
            "sub esp, 4",
            "push ebx",
            "push esi",
            "push edi",
            "mov dword ptr [ebp-0x10], esp",
            "mov dword ptr [ebp-4], 0",
            "mov ebx, 0x99",
            format!("call {}", thrower.name),
            "mov eax, 1",
            format!("jmp {done}"),
            format!("{cont}:"),
            "lea eax, [ebx+3]",
            format!("{done}:"),
            "mov dword ptr [ebp-4], -1",
            "mov ecx, dword ptr [ebp-0xc]",
            "mov dword ptr fs:[0], ecx",
            "pop edi",
            "pop esi",
            "pop ebx",
            "mov esp, ebp",
            "pop ebp",
            "ret",
            format!("{ehstub}:"),
            format!("mov eax, offset {funcinfo}"),
            format!("jmp {done}"),
            ".p2align 2",
            format!("{funcinfo}:"),
            format!(".long 0x19930520, 1, {unwind}, 1, {trymap}, 0, 0"),
            format!("{unwind}:"),
            ".long -1, 0",
            format!("{trymap}:"),
            format!(".long 0, 0, 1, 1, {handlers}"),
            format!("{handlers}:"),
            format!(".long 0, 0, 0, {}", catch.name),
        ]);
        let snip = Self::top(&func.share(), &[thrower.clone(), catch.clone()], &[]);
        self.test(snip, "non-local jump", "C++ catch continuation", StateGen::new(vec![Self::jumper()]));
    }

    /// Returns that pop another return address than the caller's call
    /// pushed. jgl's CRT exp helper pops its own for huge arguments, so its
    /// ret returns to its caller's caller.
    fn far_returns(&mut self) {
        let odd = || StateGen::new(vec![con(|rng, st| st.regs[ECX] = rng.getrandbits(32))]);
        // Pops its own return address when ecx is odd, like the exp helper.
        let mut helper = stub_snippet(Vec::new());
        let own = stub_label_next();
        helper.lines.extend(lines!["test cl, 1", format!("jz {own}"), "pop eax", "fld1", "mov edx, 0x77", "ret", format!("{own}:"), "mov edx, 0x11", "ret"]);
        let helper = helper.share();
        let caller = stub(lines!["mov ebx, 1", format!("call {}", helper.name), "mov ebx, 2", "add eax, 5", "ret"]);
        self.test(Self::top(&caller, std::slice::from_ref(&helper), &[]), "far return", "ret to the caller's caller", odd());

        // Both paths reach one ret, the popping one found first or second.
        let mut helper = stub_snippet(Vec::new());
        let own = stub_label_next();
        helper.lines.extend(lines!["test cl, 1", format!("jz {own}"), "pop eax", "mov edx, 0x66", format!("{own}:"), "ret"]);
        let helper = helper.share();
        let caller = stub(lines!["mov ebx, 1", format!("call {}", helper.name), "mov ebx, 2", "add eax, 5", "ret"]);
        self.test(Self::top(&caller, std::slice::from_ref(&helper), &[]), "far return", "shared ret, own path first", odd());
        let mut helper = stub_snippet(Vec::new());
        let (own, ret) = (stub_label_next(), stub_label_next());
        helper.lines.extend(lines![
            "test cl, 1",
            format!("jz {own}"),
            "pop eax",
            "mov edx, 0x66",
            format!("jmp {ret}"),
            format!("{own}:"),
            "mov edx, 0x22",
            format!("{ret}:"),
            "ret",
        ]);
        let helper = helper.share();
        let caller = stub(lines!["mov ebx, 1", format!("call {}", helper.name), "mov ebx, 2", "add eax, 5", "ret"]);
        self.test(Self::top(&caller, std::slice::from_ref(&helper), &[]), "far return", "shared ret, popping path first", odd());

        let helper = stub(lines!["pop eax", "pop eax", "mov edx, 0x99", "ret"]);
        let mid = stub(lines!["mov esi, 3", format!("call {}", helper.name), "mov esi, 4", "ret"]);
        let outer = stub(lines!["mov edi, 5", format!("call {}", mid.name), "mov edi, 6", "ret"]);
        self.test(Self::top(&outer, &[mid.clone(), helper.clone()], &[]), "far return", "ret two calls up", odd());

        let helper = stub(lines!["pop eax", "mov edx, 0x55", "ret 4"]);
        let caller = stub(lines![format!("call {}", helper.name), "mov ebx, 2", "ret 4"]);
        self.test(Self::top(&caller, std::slice::from_ref(&helper), &lines!["push 0x1234"]), "far return", "ret 4 to the caller's caller", odd());

        // Also entered by a tail jump, after which its ret leaves the call
        // that called the jumping function.
        let mut helper = stub_snippet(Vec::new());
        let own = stub_label_next();
        helper.lines.extend(lines!["test cl, 1", format!("jz {own}"), "pop eax", "mov edx, 0x44", "ret", format!("{own}:"), "ret"]);
        let helper = helper.share();
        let mid = stub(lines!["mov ebx, 9", format!("jmp {}", helper.name)]);
        let plain = stub(lines!["push ecx", "xor ecx, ecx", format!("call {}", helper.name), "pop ecx", "ret"]);
        let outer = stub(lines![format!("call {}", plain.name), format!("call {}", mid.name), "mov ebx, 10", "ret"]);
        self.test(Self::top(&outer, &[mid.clone(), plain.clone(), helper.clone()], &[]), "far return", "ret after a tail jump to the caller's caller", odd());
    }

    /// Flags passed between functions in c.rflags (civ3_recomp::emit::analyze_flags):
    /// returned by a callee, also through its tail jumps, and read on entry
    /// by a callee, also through tail jumps, conditional tail jumps and
    /// functions that pass them on without writing them.
    fn flag_passing(&mut self) {
        let flag_stub = stub(lines!["cmp eax, ebx", "ret"]); // returns its result in the flags

        // eax and ebx equal (ZF) in half the states, and in a quarter such
        // that `cmp eax, ebx` overflows (OF), which random values rarely do,
        // either way round (CF clear or set).
        let compare_edges = con(|rng, st| {
            let r = rng.random();
            if r < 0.5 {
                let v = rng.choice(&[0, st.regs[EAX]]);
                st.regs[EBX] = v;
                st.regs[EAX] = v;
            } else if r < 0.75 {
                let neg = 0x80000000 | rng.getrandbits(8);
                let pos = 0x40000000 | rng.getrandbits(24);
                let (a, b) = if rng.random() < 0.5 { (neg, pos) } else { (pos, neg) };
                st.regs[EAX] = a;
                st.regs[EBX] = b;
            }
        });

        let call_and_branch = |callee: &Snip, cc: &str| -> Vec<String> {
            let (l, d) = (t::label("t"), t::label("d"));
            let f = hb(SLOT_FLAGS);
            lines![
                "popfd",
                format!("call {}", callee.name),
                format!("j{cc} {l}"),
                format!("mov byte ptr [{f}], 1"),
                format!("jmp {d}"),
                format!("{l}:"),
                format!("mov byte ptr [{f}], 2"),
                format!("{d}:"),
                "ret",
            ]
        };

        for cc in CCS {
            let snip = with_deps(call_and_branch(&flag_stub, cc), vec![flag_stub.clone()]);
            self.test(snip, "flags returned by a callee", format!("call cmp-stub ; j{cc}"), StateGen::new(Vec::new())).nstates = 24;
        }
        // The callee reaches a flag-returning stub through a tail jump, a
        // chain of two, or a conditional tail jump whose other path returns
        // flags of its own: every function on the way must return flags.
        let tail_stub = stub(lines!["cmp eax, ebx", "ret"]);
        let inc_stub = stub(lines!["inc ecx", "ret"]);
        let to_stub = stub(lines![format!("jmp {}", tail_stub.name)]);
        let via = stub(lines!["mov ecx, 5", format!("jmp {}", tail_stub.name)]);
        let chain = stub(lines![format!("jmp {}", to_stub.name)]);
        let cond = stub(lines!["test edx, 1", format!("jnz {}", tail_stub.name), "cmp ebx, eax", "ret"]);
        let partial = stub(lines!["cmp eax, ebx", format!("jmp {}", inc_stub.name)]);
        let list: [(&str, Vec<Snip>); 5] = [
            ("jmp cmp-stub", vec![to_stub.clone(), tail_stub.clone()]),
            ("mov ; jmp cmp-stub", vec![via, tail_stub.clone()]),
            ("jmp (jmp cmp-stub)", vec![chain, to_stub, tail_stub.clone()]),
            ("test ; jnz cmp-stub ; cmp ; ret", vec![cond, tail_stub]),
            ("cmp ; jmp inc-stub", vec![partial, inc_stub]),
        ];
        for (name, deps) in &list {
            for cc in CCS {
                let snip = with_deps(call_and_branch(&deps[0], cc), deps.clone());
                self.test(snip, "flags returned through a tail jump", format!("call ({name}) ; j{cc}"), StateGen::new(vec![compare_edges.clone()])).nstates = 24;
            }
        }

        // Flags set before a call and read at the callee's entry (MSVC's
        // __chkesp after `cmp esi, esp`), and flags returned by one callee
        // and read at the entry of the next.
        let jne_reader = {
            let first = format!("jne {}", stub_label_next());
            stub(lines![first, "mov ecx, 1", "ret", format!("{}:", stub_label_cur()), "mov ecx, 2", "ret"])
        };
        // Reads every modelled flag, so that a conditional tail jump, which
        // is taken only for some values of the flags, leaves others to check.
        let set_reader = stub(lines!["setb cl", "sete ch", "sets dl", "seto dh", "setp bl", "ret"]);
        // These pass the flags on to the reader without writing them, so they
        // read them on entry too (analyze_flags' fixed point). They are laid
        // out before the reader, so analyze_flags visits them before it knows
        // what the reader reads, and has to come back to them.
        let mid_call = stub(lines!["mov esi, 1", format!("call {}", set_reader.name), "ret"]);
        let mid_tail = stub(lines!["lea esi, [esi+1]", format!("jmp {}", set_reader.name)]);
        let mid_cc = stub(lines![format!("jae {}", set_reader.name), "mov ecx, 3", "ret"]);
        let mid_two = stub(lines!["mov edi, esi", format!("call {}", mid_call.name), "ret"]);
        let mids = vec![mid_two.clone(), mid_call.clone(), mid_tail.clone(), mid_cc.clone()];
        let with_reader = |first: &[Snip]| -> Vec<Snip> {
            let mut v = first.to_vec();
            v.extend_from_slice(&mids);
            v.push(set_reader.clone());
            v
        };

        let calls = |code: Vec<String>| -> Vec<String> {
            let mut lines = lines!["popfd"];
            lines.extend(t::save_esp(true));
            lines.extend(code);
            lines.extend(t::restore_esp(true));
            lines.push("ret".to_owned());
            lines
        };

        let add = |e: &mut Self, group: &str, lines: Vec<String>, deps: Vec<Snip>, desc: String| {
            let g = StateGen::new(vec![compare_edges.clone()]);
            e.test(with_deps(lines, deps), group, desc, g).nstates = 32;
        };

        let prods = ["cmp eax, ebx", "test eax, eax", "sub eax, ebx", "stc"];
        for prod in prods {
            add(self, "flags read at callee entry", calls(lines![prod, format!("call {}", jne_reader.name)]), vec![jne_reader.clone()], format!("{prod} ; call jne-stub"));
            add(self, "flags read at callee entry", calls(lines![prod, format!("call {}", set_reader.name)]), with_reader(&[]), format!("{prod} ; call setcc-stub"));
        }
        add(
            self,
            "flags read at callee entry",
            calls(lines![format!("call {}", flag_stub.name), format!("call {}", jne_reader.name)]),
            vec![flag_stub.clone(), jne_reader.clone()],
            "call cmp-stub ; call jne-stub".to_owned(),
        );
        add(
            self,
            "flags read at callee entry",
            calls(lines![format!("call {}", flag_stub.name), format!("call {}", set_reader.name)]),
            with_reader(std::slice::from_ref(&flag_stub)),
            "call cmp-stub ; call setcc-stub".to_owned(),
        );
        // A reader that calls itself with flags set in another block.
        let mut rec = stub_snippet(Vec::new());
        let (done, inner) = (stub_label_next(), stub_label_next());
        let own_call = format!("call {}", rec.name);
        rec.lines.extend(lines![
            format!("jne {done}"),
            "inc ecx",
            "dec edi",
            format!("jz {done}"),
            "cmp ecx, edx",
            format!("jmp {inner}"),
            format!("{inner}:"),
            own_call,
            format!("{done}:"),
            "ret",
        ]);
        let rec = rec.share();

        let depth = con(|rng, st| {
            st.regs[EDI] = rng.randint(1, 6);
            if rng.random() < 0.5 {
                st.regs[EDX] = (st.regs[ECX] + rng.randint(1, 4)) & M32;
            }
        });

        let snip = with_deps(calls(lines!["cmp eax, ebx", format!("call {}", rec.name)]), vec![rec.clone()]);
        self.test(snip, "flags read at callee entry", "cmp eax, ebx ; call recursive jne-stub", StateGen::new(vec![compare_edges.clone(), depth])).nstates = 32;
        // The same through a tail jump, and through conditional tail jumps.
        // Only the setcc stub follows jne and je, which leave it the flags
        // other than ZF to check. After `test`, CF and OF are clear, so jb
        // and jo would never jump.
        for prod in ["cmp eax, ebx", "test eax, eax"] {
            let ccs: &[&str] = if prod.starts_with("cmp") { &["b", "ae", "l", "ge", "o", "no"] } else { &["ae", "l", "ge", "s", "ns", "no"] };
            for (reader, rname, is_jne) in [(&jne_reader, "jne-stub", true), (&set_reader, "setcc-stub", false)] {
                let deps = if is_jne { vec![reader.clone()] } else { with_reader(&[]) };
                add(self, "flags read at tail-jump target", lines!["popfd", prod, format!("jmp {}", reader.name)], deps.clone(), format!("{prod} ; jmp {rname}"));
                let mut all: Vec<&str> = ccs.to_vec();
                if !is_jne {
                    all.extend(["ne", "e"]);
                }
                for cc in all {
                    add(
                        self,
                        "flags read at tail-jump target",
                        lines!["popfd", prod, format!("j{cc} {}", reader.name), "mov ecx, 3", "ret"],
                        deps.clone(),
                        format!("{prod} ; j{cc} {rname}"),
                    );
                }
            }
        }
        // Through functions that do not write the flags they pass on.
        for prod in prods {
            for (mid, name) in [
                (&mid_call, "mov ; call setcc-stub"),
                (&mid_tail, "lea ; jmp setcc-stub"),
                (&mid_cc, "jae setcc-stub"),
                (&mid_two, "mov ; call (mov ; call setcc-stub)"),
            ] {
                add(
                    self,
                    "flags read on entry by a callee's callee",
                    calls(lines![prod, format!("call {}", mid.name)]),
                    with_reader(&[]),
                    format!("{prod} ; call ({name})"),
                );
            }
            add(
                self,
                "flags read on entry by a callee's callee",
                lines!["popfd", prod, format!("jmp {}", mid_call.name)],
                with_reader(&[]),
                format!("{prod} ; jmp (mov ; call setcc-stub)"),
            );
        }
    }

    /// Accesses anywhere in the address space: the driver maps such pages on
    /// demand on both sides, so these states are compared, not trapped. An
    /// access at 0xfffffffe wraps around to page 0.
    fn wild_memory(&mut self) {
        let anywhere = vec![c_reg(EBX, |rng| rng.getrandbits(32)), c_reg(ECX, |rng| rng.getrandbits(32))];
        for code in [
            lines!["mov eax, dword ptr [ebx]"],
            lines!["mov dword ptr [ebx], ecx"],
            lines!["add dword ptr [ebx+0x7ffffff0], ecx"],
            lines!["mov eax, dword ptr [ebx+ecx*4]", "mov dword ptr [ecx], eax"],
            lines!["mov eax, dword ptr [0]"],
            lines!["mov eax, dword ptr [0xfffffffe]"],
            lines!["mov dword ptr [0xfffffffe], ecx"],
            lines!["mov word ptr [0xffffffff], cx"],
            lines!["xor eax, eax", "mov ecx, dword ptr [eax+ebx]"],
        ] {
            self.test(t::t_plain(&code, false).share(), "wild memory", code.join(" ; "), StateGen::new(anywhere.clone()));
        }
    }

    /// EFLAGS beyond the arithmetic flags, as user mode has them: popfd
    /// changes NT, AC and ID but leaves IF set and IOPL 0.
    fn system_flags(&mut self) {
        // pushfd leaves EFLAGS, with the unmodelled AF, in the slot below
        // the shifted stack (templates::save_esp).
        let slot = Masks::from([(ESP0 + 4 - t::ESP_SHIFT - 4, M32 & !AF)]);
        let none = Masks::new();
        for v in [0x2, IF, IOPL, NT, AC, ID, AC | ID, IF | IOPL | NT | AC | ID, M32 & !0x100, M32 & !0x100 & !IF] {
            // TF (0x100) would single-step.
            self.system_flag_test(lines![format!("push {v:#x}"), "popfd"], &slot);
            self.system_flag_test(lines![format!("push {v:#x}"), "popfd", "add eax, ebx"], &slot);
            self.system_flag_test(lines![format!("push {v:#x}"), "popfd", "cmp eax, ebx", "pushfd", "pop ecx"], &slot);
            self.system_flag_test(lines![format!("mov ax, {:#x}", v & 0xFFFF), "push ax", "popf"], &none);
        }
        for bit in [ID, AC] {
            let probe = lines!["pushfd", "pop eax", "mov ecx, eax", format!("xor eax, {bit:#x}"), "push eax", "popfd", "pushfd", "pop eax", "xor eax, ecx"];
            self.system_flag_test(probe.clone(), &slot);
            let mut more = probe;
            more.extend(lines!["push ecx", "popfd"]);
            self.system_flag_test(more, &slot);
        }
    }

    fn system_flag_test(&mut self, code: Vec<String>, masks: &Masks) {
        let (snip, mut m) = t::t_setcc(&code, 0, true);
        m.extend(masks.iter().map(|(a, b)| (*a, *b)));
        // Registers that received EFLAGS hold the initial state's random AF.
        let test = self.test(snip.share(), "system flags", code.join(" ; "), StateGen::new(Vec::new()));
        test.masks = m;
        test.gpr_masks = Masks::from([(EAX as i64, M32 & !AF), (ECX as i64, M32 & !AF)]);
    }
}

/// The flag-passing cases alone, which the self-check plants lifter bugs under.
pub fn flag_passing() -> Vec<Test> {
    let mut e = Edge { tests: Vec::new(), cc_cursor: 0 };
    e.flag_passing();
    e.tests
}

pub fn generate() -> Vec<Test> {
    let mut e = Edge { tests: Vec::new(), cc_cursor: 0 };
    e.shifts();
    e.double_shifts();
    e.muldiv();
    e.bits();
    e.strings();
    e.atomics();
    e.high_bytes();
    e.extensions();
    e.lea();
    e.flag_ops();
    e.lazy_flags();
    e.misc();
    e.control();
    e.flag_passing();
    e.nonlocal_jumps();
    e.far_returns();
    e.wild_memory();
    e.system_flags();
    e.tests
}
