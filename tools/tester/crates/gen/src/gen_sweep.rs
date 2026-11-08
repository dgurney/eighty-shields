//! gen_sweep.py: every integer instruction the lifter translates, in every
//! operand size and kind, with register operands that repeat or share a
//! register. Most of these encodings never occur in the game.

use crate::harness::*;
use crate::isa::{undefined_flags, MemOp};
use crate::pyrandom::Random;
use crate::templates as t;
use crate::values::{c_div, c_ptr, c_reg_part};

const R8: [&str; 8] = ["al", "cl", "dl", "bl", "ah", "ch", "dh", "bh"];
const R16: [&str; 7] = ["ax", "cx", "dx", "bx", "bp", "si", "di"];
const R32: [&str; 7] = ["eax", "ecx", "edx", "ebx", "ebp", "esi", "edi"];

fn regs(bits: i64) -> &'static [&'static str] {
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

fn full(r: &str) -> usize {
    match r {
        "al" | "ah" | "ax" | "eax" => 0,
        "cl" | "ch" | "cx" | "ecx" => 1,
        "dl" | "dh" | "dx" | "edx" => 2,
        "bl" | "bh" | "bx" | "ebx" => 3,
        "bp" | "ebp" => 5,
        "si" | "esi" => 6,
        "di" | "edi" => 7,
        _ => panic!("no register {r}"),
    }
}

fn full_name(r: &str) -> &'static str {
    REG_NAMES[full(r)]
}

fn mem() -> MemOp {
    MemOp::new(Some(ESI), None, 1, 0x10, 4, "ds")
}

/// Register pairs: identical, sharing a full register, and random.
fn pairs(rng: &mut Random, bits: i64, n: usize) -> Vec<(&'static str, &'static str)> {
    let rs = regs(bits);
    let mut out = vec![(rs[0], rs[0]), (rs[1], rs[2])];
    if bits == 8 {
        out.push(("al", "ah"));
        out.push(("ch", "cl"));
    } else {
        out.push((rs[3], rs[3]));
    }
    while out.len() < n + 2 {
        let a = rng.choice(rs);
        let b = rng.choice(rs);
        out.push((a, b));
    }
    out
}

struct Sweep {
    tests: Vec<Test>,
    cursor: usize,
}

impl Sweep {
    fn add(&mut self, group: String, code: String, cons: Vec<Con>, undef: FlagSet, mem_: bool, traps: bool) {
        let (code, cons) = if mem_ {
            let mut all = vec![c_ptr(mem())];
            all.extend(cons);
            (code.replace("MEM", "[esi+0x10]"), all)
        } else {
            (code, cons)
        };
        let g = StateGen::new(cons);
        let lines = [code.clone()];
        let (snip, masks) = t::t_setcc(&lines, undef, false);
        self.tests.push(
            Test::new(snip.share(), "sweep", group.clone(), format!("{code} | setcc"), g.clone()).masks(masks).traps(traps),
        );
        let (snip, masks) = t::t_successor(&lines, undef, false);
        self.tests.push(
            Test::new(snip.share(), "sweep", group.clone(), format!("{code} | successor"), g.clone()).masks(masks).traps(traps),
        );
        if undef & U_CF == 0 {
            for s in t::t_carry(&lines, false) {
                self.tests.push(Test::new(s.share(), "sweep", group.clone(), format!("{code} | carry"), g.clone()).traps(traps));
            }
        }
        for _ in 0..2 {
            let cc = CCS[self.cursor % 16];
            self.cursor += 1;
            if cc_flags(cc) & undef == 0 {
                self.tests.push(
                    Test::new(t::t_branch(&lines, cc, false).share(), "sweep", group.clone(), format!("{code} | j{cc}"), g.clone())
                        .nstates(24)
                        .traps(traps),
                );
            }
        }
    }

    fn plain(&mut self, group: String, code: String) {
        self.add(group, code, Vec::new(), 0, false, false);
    }

    fn undef(&mut self, group: String, code: String, undef: FlagSet) {
        self.add(group, code, Vec::new(), undef, false, false);
    }

    fn generate(&mut self, rng: &mut Random) {
        const BINOPS: [&str; 13] = ["add", "or", "adc", "sbb", "and", "sub", "xor", "cmp", "test", "mov", "xchg", "xadd", "cmpxchg"];
        for bits in [8i64, 16, 32] {
            let p = ptr(bits);
            let rs = regs(bits);
            for op in BINOPS {
                for (a, b) in pairs(rng, bits, 4) {
                    self.plain(format!("{op} r{bits}, r{bits}"), format!("{op} {a}, {b}"));
                }
                self.add(format!("{op} m{bits}, r{bits}"), format!("{op} {p} ptr MEM, {}", rs[1]), Vec::new(), 0, true, false);
                if !matches!(op, "xchg" | "xadd" | "cmpxchg") {
                    self.add(format!("{op} r{bits}, m{bits}"), format!("{op} {}, {p} ptr MEM", rs[2]), Vec::new(), 0, true, false);
                    for imm in [0, 1, -1, 0x7F, -0x80, (1i64 << (bits - 1)) - 1] {
                        let r = rng.choice(rs);
                        self.plain(format!("{op} r{bits}, imm"), format!("{op} {r}, {imm}"));
                    }
                    let imm = rng.choice(&[1, -1, 0x55]);
                    self.add(format!("{op} m{bits}, imm"), format!("{op} {p} ptr MEM, {imm}"), Vec::new(), 0, true, false);
                }
            }
            for op in ["inc", "dec", "neg", "not"] {
                for r in rs {
                    self.plain(format!("{op} r{bits}"), format!("{op} {r}"));
                }
                self.add(format!("{op} m{bits}"), format!("{op} {p} ptr MEM"), Vec::new(), 0, true, false);
            }
            for op in ["mul", "imul"] {
                for r in rs {
                    self.undef(format!("{op} r{bits}"), format!("{op} {r}"), U_SF | U_ZF | U_PF);
                }
                self.add(format!("{op} m{bits}"), format!("{op} {p} ptr MEM"), Vec::new(), U_SF | U_ZF | U_PF, true, false);
            }
            for op in ["div", "idiv"] {
                for r in rs {
                    let fr = full(r);
                    // Unsigned division by the dividend's high half always overflows.
                    let shift = if r.as_bytes()[1] == b'h' { 8 } else { 0 };
                    self.add(
                        format!("{op} r{bits}"),
                        format!("{op} {r}"),
                        vec![c_div(bits, op == "idiv", Some(fr), shift, None)],
                        U_CF | U_OF | U_SF | U_ZF | U_PF,
                        false,
                        op == "div" && matches!(*r, "ah" | "dx" | "edx"),
                    );
                }
            }
            for op in ["rol", "ror", "rcl", "rcr", "shl", "shr", "sar"] {
                for r in rng.sample(rs, 3) {
                    for n in [1, 3, bits - 1, bits, bits + 1] {
                        self.undef(format!("{op} r{bits}, imm"), format!("{op} {r}, {n}"), undefined_flags(op, bits, Some(n & 31)));
                    }
                    if !matches!(r, "cl" | "ch" | "cx" | "ecx") {
                        for (lo, hi) in [(1, 1), (2, 40)] {
                            let mut u = 0;
                            for c in lo..=hi {
                                u |= undefined_flags(op, bits, Some(c & 31));
                            }
                            self.add(format!("{op} r{bits}, cl"), format!("{op} {r}, cl"), vec![c_reg_part(ECX, lo, hi)], u, false, false);
                        }
                    } else {
                        let mut u = 0;
                        for c in 0..256 {
                            u |= undefined_flags(op, bits, Some(c & 31));
                        }
                        self.undef(format!("{op} r{bits}, cl"), format!("{op} {r}, cl"), u);
                    }
                }
            }
            if bits > 8 {
                for op in ["shld", "shrd"] {
                    for (a, b) in pairs(rng, bits, 2) {
                        for n in [1, 4, bits - 1] {
                            if bits == 16 && n > 16 {
                                continue;
                            }
                            self.undef(format!("{op} r{bits}, r{bits}, imm"), format!("{op} {a}, {b}, {n}"), undefined_flags(op, bits, Some(n)));
                        }
                    }
                }
                for op in ["bt", "bts", "btr", "btc"] {
                    for (a, b) in pairs(rng, bits, 4) {
                        self.undef(format!("{op} r{bits}, r{bits}"), format!("{op} {a}, {b}"), U_OF | U_SF | U_PF);
                    }
                    let n = rng.randrange_to(64);
                    self.undef(format!("{op} r{bits}, imm"), format!("{op} {}, {n}", rs[0]), U_OF | U_SF | U_PF);
                }
                for op in ["bsf", "bsr"] {
                    for (a, b) in pairs(rng, bits, 4) {
                        self.undef(format!("{op} r{bits}, r{bits}"), format!("{op} {a}, {b}"), U_CF | U_OF | U_SF | U_PF);
                    }
                }
                for (a, b) in pairs(rng, bits, 4) {
                    self.undef(format!("imul r{bits}, r{bits}"), format!("imul {a}, {b}"), U_SF | U_ZF | U_PF);
                    let imm = rng.choice(&[3, -7, 0x7F, -1]);
                    self.undef(format!("imul r{bits}, r{bits}, imm"), format!("imul {a}, {b}, {imm}"), U_SF | U_ZF | U_PF);
                    for cc in ["e", "l", "b"] {
                        self.plain(format!("cmov r{bits}, r{bits}"), format!("cmov{cc} {a}, {b}"));
                    }
                }
                for src in R8 {
                    for dst in &rs[..4] {
                        self.plain(format!("movzx/movsx r{bits}, r8"), format!("movzx {dst}, {src}"));
                        self.plain(format!("movzx/movsx r{bits}, r8"), format!("movsx {dst}, {src}"));
                    }
                }
                for (a, b) in pairs(rng, bits, 4) {
                    self.plain(format!("lea r{bits}"), format!("lea {a}, [{}+{}*2+0x7ffffff0]", full_name(b), full_name(a)));
                }
            }
            for r in R8 {
                let cc = rng.choice(&CCS);
                self.plain("setcc r8".to_owned(), format!("set{cc} {r}"));
            }
        }
        for src in R16 {
            for dst in &R32[..4] {
                self.plain("movzx/movsx r32, r16".to_owned(), format!("movzx {dst}, {src}"));
                self.plain("movzx/movsx r32, r16".to_owned(), format!("movsx {dst}, {src}"));
            }
        }
        for r in R32 {
            self.plain("bswap".to_owned(), format!("bswap {r}"));
        }
    }
}

pub fn generate(rng: &mut Random) -> Vec<Test> {
    let mut s = Sweep { tests: Vec::new(), cursor: 0 };
    s.generate(rng);
    s.tests
}
