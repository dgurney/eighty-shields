//! gen_x87.py: loads and stores of every format, arithmetic in all operand
//! forms, compares feeding fnstsw/sahf/test ah, fist/frndint under every
//! rounding mode, constants, transcendentals and the control/environment
//! instructions.

use crate::harness::*;
use crate::lines;
use crate::pyrandom::Random;
use crate::templates as t;
use crate::util::{ldexp, py_repr};
use crate::values::*;
use std::collections::HashMap;
use std::sync::atomic::{AtomicU32, Ordering};
use std::sync::Arc;

pub const M1: i64 = ABS + 0x200;
pub const M2: i64 = ABS + 0x240;
/// fnstsw ax: TOP, C0, C2, C3 (exception flags and C1 are not modelled).
const AX_MASK: i64 = 0xFFFF7D00;
const SPECIALS: [(Option<Special>, &str); 2] =
    [(Some(Special::Class), " special values (NaN, infinity, zero)"), (Some(Special::Range), " special values (ends of the double range)")];
const TWO63: f64 = 9223372036854775808.0;
const TWO64: f64 = 18446744073709551616.0;

/// Machine code of a register-only x87 instruction (for the native oracle).
pub fn assemble_one(line: &str) -> Vec<u8> {
    static NEXT: AtomicU32 = AtomicU32::new(0);
    let dir = std::env::temp_dir().join(format!("civ3-gen-{}-{}", std::process::id(), NEXT.fetch_add(1, Ordering::Relaxed)));
    std::fs::create_dir_all(&dir).unwrap();
    let (src, obj, out) = (dir.join("a.s"), dir.join("a.o"), dir.join("a.bin"));
    std::fs::write(&src, format!(".intel_syntax noprefix\n.text\n{line}\n")).unwrap();
    let run = |cmd: &mut std::process::Command| assert!(cmd.status().unwrap().success(), "{cmd:?}");
    run(std::process::Command::new(crate::build::tool("as")).arg("--32").arg("-o").arg(&obj).arg(&src));
    run(std::process::Command::new(crate::build::tool("objcopy")).args(["-O", "binary", "-j", ".text"]).arg(&obj).arg(&out));
    let code = std::fs::read(&out).unwrap();
    std::fs::remove_dir_all(&dir).unwrap();
    code
}

type Gen = Arc<dyn Fn(&mut Random) -> Le + Send + Sync>;

fn c_mem(addr: i64, kind: Kind, special: Option<Special>) -> Con {
    con(move |rng, st| {
        let v = mem_value(rng, kind, special);
        st.write(addr, &v);
    })
}

fn c_mem_gen<F: Fn(&mut Random) -> Le + Send + Sync + 'static>(addr: i64, g: F) -> Con {
    let g: Gen = Arc::new(g);
    con(move |rng, st| {
        let v = g(rng);
        st.write(addr, &v);
    })
}

const QUIET: u64 = 1 << 51;

/// A quiet double NaN: either sign, real indefinite's significand or a random
/// payload (small ones often, so two operands tie).
fn nan_bits(rng: &mut Random) -> u64 {
    let sign = (rng.getrandbits(1) as u64) << 63;
    let frac = if rng.random() < 0.25 {
        0
    } else if rng.random() < 0.5 {
        rng.getrandbits_u64(51)
    } else {
        rng.getrandbits_u64(3)
    };
    sign | (0x7FF << 52) | QUIET | frac
}

/// Mostly NaNs, plus the values invalid operations need (infinities, zeros)
/// and small integers, whose arithmetic is exact.
fn nan_operand(rng: &mut Random) -> u64 {
    let r = rng.random();
    if r < 0.55 {
        return nan_bits(rng);
    }
    if r < 0.75 {
        return dbits(rng.choice(&[f64::INFINITY, f64::NEG_INFINITY]));
    }
    if r < 0.85 {
        return dbits(rng.choice(&[0.0, -0.0]));
    }
    dbits(rng.randint(-9, 9) as f64)
}

/// Values that exercise rounding: ties, near-ties, integer range limits.
fn half_values(rng: &mut Random) -> f64 {
    let r = rng.random();
    if r < 0.4 {
        let a = rng.randint(-100000, 100000) as f64;
        return a + rng.choice(&[0.5, -0.5, 0.25, 0.75, 0.4999999999999999, 0.5000000000000001]);
    }
    if r < 0.7 {
        let lim = rng.choice(&[32768.0, 2147483648.0, TWO63]);
        let s = rng.choice(&[1.0, -1.0]);
        return s * (lim + rng.choice(&[-1.5, -1.0, -0.5, 0.0, 0.5, -0.25]));
    }
    rand_double(rng, None)
}

/// fsin/fcos operands except exactly +-2^63, for which Unicorn computes the
/// function (the host CPU, like the lifter, reports out of range).
fn trig_operand(rng: &mut Random) -> f64 {
    loop {
        let v = if rng.random() < 0.7 { rand_double(rng, None) } else { rng.uniform(-1e6, 1e6) };
        if v.abs() != TWO63 {
            return v;
        }
    }
}

#[derive(Clone)]
struct A {
    cons: Vec<Con>,
    depth: (i64, i64),
    rc: Option<i64>,
    special: Option<Special>,
    sw_mask: i64,
    gpr: Masks,
    masks: Masks,
    native: Option<String>,
    nan_any: bool,
    pc: i64,
    x87gen: Option<Con>,
    nstates: usize,
    desc: Option<String>,
}

impl Default for A {
    fn default() -> Self {
        A {
            cons: Vec::new(),
            depth: (0, 8),
            rc: Some(0),
            special: None,
            sw_mask: 0,
            gpr: Masks::new(),
            masks: Masks::new(),
            native: None,
            nan_any: false,
            pc: 2,
            x87gen: None,
            nstates: 0,
            desc: None,
        }
    }
}

fn depth(lo: i64, hi: i64) -> A {
    A { depth: (lo, hi), ..A::default() }
}


/// x87 state whose ST(0) comes from `valuegen`.
fn tos<F: Fn(&mut Random) -> f64 + Send + Sync + 'static>(valuegen: F, rc: i64, d: (i64, i64)) -> Con {
    let o = X87Opts { rc: Some(rc), ..X87Opts::default() };
    con(move |rng, st| {
        make_x87(rng, st, d.0, d.1, o);
        let v = dbits(valuegen(rng));
        let x = st.x87.as_mut().unwrap();
        x.regs[((x.sw >> 11) & 7) as usize] = v;
    })
}

/// Compares need equal operands now and then.
fn equalish(need: i64, special: Option<Special>) -> Con {
    let o = X87Opts { special, ..X87Opts::default() };
    con(move |rng, st| {
        make_x87(rng, st, need, 8, o);
        if need >= 2 && rng.random() < 0.3 {
            let x = st.x87.as_mut().unwrap();
            let top = ((x.sw >> 11) & 7) as usize;
            x.regs[(top + 1) & 7] = x.regs[top];
            if need >= 3 && rng.random() < 0.5 {
                x.regs[(top + 2) & 7] = x.regs[top];
            }
        }
    })
}

fn fprem_args(diff: Option<(i64, i64)>) -> Con {
    con(move |rng, st| {
        make_x87(rng, st, 2, 8, X87Opts::default());
        fprem_operands(rng, st, diff);
    })
}

fn trig_args(need: i64, push: i64, op: &'static str) -> Con {
    con(move |rng, st| {
        make_x87(rng, st, need, 8 - push, X87Opts::default());
        let v = dbits(x87_operand(op, rng));
        let x = st.x87.as_mut().unwrap();
        x.regs[((x.sw >> 11) & 7) as usize] = v;
    })
}

/// x87 state whose ST(0), ST(1), ... are `values`.
fn operands(values: Vec<f64>, d: (i64, i64)) -> Con {
    con(move |rng, st| {
        make_x87(rng, st, d.0, d.1, X87Opts::default());
        let x = st.x87.as_mut().unwrap();
        for (k, v) in values.iter().enumerate() {
            x.regs[(((x.sw >> 11) + k as i64) & 7) as usize] = dbits(*v);
        }
    })
}

/// A stack of need..8-push registers, ST(0)..ST(need-1) from `values`; ST(1)
/// is now and then ST(0) with the other sign (equal significands). one_nan:
/// at least one operand is a NaN, so the result is a propagated NaN, not a
/// libm value. Register NaNs are quiet.
fn nan_stack(need: i64, one_nan: bool, values: fn(&mut Random) -> u64, push: i64) -> Con {
    con(move |rng, st| {
        make_x87(rng, st, need, 8 - push, X87Opts::default());
        let top = ((st.x87.unwrap().sw >> 11) & 7) as i64;
        let reg = |k: i64| ((top + k) & 7) as usize;
        for k in 0..need {
            let v = values(rng);
            st.x87.as_mut().unwrap().regs[reg(k)] = v;
        }
        if need >= 2 && rng.random() < 0.2 {
            let x = st.x87.as_mut().unwrap();
            x.regs[reg(1)] = x.regs[reg(0)] ^ (1 << 63);
        }
        if one_nan {
            // An assignment's value comes before its subscript.
            let v = nan_bits(rng);
            let k = rng.randrange_to(need);
            st.x87.as_mut().unwrap().regs[reg(k)] = v;
        }
    })
}

fn env_masks(addr: i64) -> Masks {
    // The stored environment: control word, status word (TOP, C0-C3) and tag
    // word; instruction/operand pointers are not modelled.
    let mut m = Masks::from([(addr, 0x0000FFFF), (addr + 4, AX_MASK & 0xFFFF), (addr + 8, 0)]);
    for k in (12..28).step_by(4) {
        m.insert(addr + k, 0);
    }
    m
}

struct X87Tests {
    tests: Vec<Test>,
    native_cache: HashMap<String, Vec<u8>>,
}

fn gpr_eax(m: i64) -> Masks {
    Masks::from([(EAX as i64, m)])
}

impl X87Tests {
    fn native(&mut self, line: &str) -> Vec<u8> {
        if let Some(b) = self.native_cache.get(line) {
            return b.clone();
        }
        let b = assemble_one(line);
        self.native_cache.insert(line.to_owned(), b.clone());
        b
    }

    fn add(&mut self, group: impl Into<String>, code: Vec<String>, a: A) {
        let mut opts = OPT_X87 | if a.nan_any { OPT_NAN_ANY } else { 0 };
        let mut nat = Vec::new();
        if let Some(n) = &a.native {
            opts |= OPT_NATIVE;
            nat = self.native(n);
        }
        let x87 = a.x87gen.unwrap_or_else(|| {
            x87_state(a.depth.0, a.depth.1, X87Opts { rc: a.rc, special: a.special, pc: a.pc, ..X87Opts::default() })
        });
        let g = StateGen::with(a.cons, Some(x87), false);
        let desc = a.desc.unwrap_or_else(|| code.join(" ; "));
        self.tests.push(
            Test::new(t::t_plain(&code, false).share(), "x87", group, desc, g)
                .masks(a.masks)
                .gpr(a.gpr)
                .opts(opts)
                .nstates(a.nstates)
                .native(nat)
                .sw_mask(a.sw_mask),
        );
    }

    /// Comparison idioms: the result reaches EFLAGS through fnstsw/sahf.
    /// `x87`, where given, replaces the generator of all these tests, as
    /// Python's assignment to the one they share does.
    fn flags_add(&mut self, group: &str, code: &[String], cons: Vec<Con>, d: (i64, i64), special: Option<Special>, all_cc: bool, x87: Option<Con>) {
        let x = x87.unwrap_or_else(|| x87_state(d.0, d.1, X87Opts { special, ..X87Opts::default() }));
        let g = StateGen::with(cons, Some(x), false);
        let desc = code.join(" ; ");
        let (snip, masks) = t::t_setcc(code, 0, false);
        self.tests.push(
            Test::new(snip.share(), "x87", group, format!("{desc} | setcc"), g.clone()).masks(masks).gpr(gpr_eax(AX_MASK)).opts(OPT_X87),
        );
        let ccs: &[&str] = if all_cc { &CCS } else { &["e", "ne", "p", "np", "b", "a"] };
        for cc in ccs {
            self.tests.push(
                Test::new(t::t_branch(code, cc, false).share(), "x87", group, format!("{desc} | j{cc}"), g.clone())
                    .gpr(gpr_eax(AX_MASK))
                    .opts(OPT_X87)
                    .nstates(24),
            );
        }
    }

    fn loads_stores(&mut self) {
        let m1 = hb(M1);
        for (kind, name, ptr) in [(Kind::F32, "32", "dword"), (Kind::F64, "64", "qword"), (Kind::F80, "80", "tbyte")] {
            let all = [(None, "")].into_iter().chain(SPECIALS);
            for (special, suffix) in all {
                self.add(
                    format!("fld m{name}{suffix}"),
                    lines![format!("fld {ptr} ptr [{m1}]")],
                    A { cons: vec![c_mem(M1, kind, special)], special, nan_any: special == Some(Special::Class), ..depth(0, 7) },
                );
            }
        }
        for (ptr, bits) in [("dword", 32), ("qword", 64), ("tbyte", 80)] {
            for op in ["fst", "fstp"] {
                if op == "fst" && bits == 80 {
                    continue;
                }
                let all = [(None, "")].into_iter().chain(SPECIALS);
                for (special, suffix) in all {
                    self.add(
                        format!("{op} m{bits}{suffix}"),
                        lines![format!("{op} {ptr} ptr [{m1}]")],
                        A { special, nan_any: special == Some(Special::Class), ..depth(1, 8) },
                    );
                }
            }
        }
        // Stores round to the destination format by the rounding control.
        for rc in 0..4 {
            self.add(format!("fst m32 rounding mode {rc}"), lines![format!("fst dword ptr [{m1}]")], A { rc: Some(rc), ..depth(1, 8) });
        }
        for (ptr, bits) in [("word", 16), ("dword", 32), ("qword", 64)] {
            if bits == 64 {
                self.add("fild m64", lines![format!("fild {ptr} ptr [{m1}]")], A { cons: vec![c_mem(M1, Kind::I64s, None)], ..depth(0, 7) });
                self.add("fild m64 above 2^53", lines![format!("fild {ptr} ptr [{m1}]")], A { cons: vec![c_mem(M1, Kind::I64l, None)], ..depth(0, 7) });
            } else {
                let kind = if bits == 16 { Kind::I16 } else { Kind::I32 };
                self.add(format!("fild m{bits}"), lines![format!("fild {ptr} ptr [{m1}]")], A { cons: vec![c_mem(M1, kind, None)], ..depth(0, 7) });
            }
            for op in ["fist", "fistp"] {
                if op == "fist" && bits == 64 {
                    continue;
                }
                for rc in 0..4 {
                    self.add(
                        format!("{op} m{bits} rounding mode {rc}"),
                        lines![format!("{op} {ptr} ptr [{m1}]")],
                        A { rc: Some(rc), x87gen: Some(tos(half_values, rc, (1, 8))), ..depth(1, 8) },
                    );
                }
            }
        }
        for rc in 0..4 {
            self.add(
                format!("frndint rounding mode {rc}"),
                lines!["frndint"],
                A { x87gen: Some(tos(half_values, rc, (1, 8))), native: Some("frndint".into()), ..depth(1, 8) },
            );
        }
    }

    fn arithmetic(&mut self) {
        let m1 = hb(M1);
        let ops = ["fadd", "fsub", "fsubr", "fmul", "fdiv", "fdivr"];
        for op in ops {
            for (kind, name, ptr) in [(Kind::F32, "32", "dword"), (Kind::F64, "64", "qword")] {
                self.add(format!("{op} m{name}"), lines![format!("{op} {ptr} ptr [{m1}]")], A { cons: vec![c_mem(M1, kind, None)], ..depth(1, 8) });
            }
            for k in [0, 1, 3, 7] {
                let n = format!("{op} st, st({k})");
                self.add(format!("{op} st, st(i)"), lines![n.clone()], A { native: Some(n), ..depth(k + 1, 8) });
                if k != 0 {
                    let n = format!("{op} st({k}), st");
                    self.add(format!("{op} st(i), st"), lines![n.clone()], A { native: Some(n), ..depth(k + 1, 8) });
                    let n = format!("{op}p st({k}), st");
                    self.add(format!("{op}p st(i), st"), lines![n.clone()], A { native: Some(n), ..depth(k + 1, 8) });
                }
            }
            let n = format!("{op}p");
            self.add(format!("{op}p"), lines![n.clone()], A { native: Some(n), ..depth(2, 8) });
            for (ptr, bits, kind) in [("word", 16, Kind::I16), ("dword", 32, Kind::I32)] {
                self.add(
                    format!("fi{} m{bits}", &op[1..]),
                    lines![format!("fi{} {ptr} ptr [{m1}]", &op[1..])],
                    A { cons: vec![c_mem(M1, kind, None)], ..depth(1, 8) },
                );
            }
        }
        // The double model rounds every result to nearest; the x87 honours
        // the rounding and precision controls (and has a wider exponent).
        for op in ops {
            let n = format!("{op} st, st(1)");
            for rc in [1, 2, 3] {
                self.add(format!("arithmetic under rounding mode {rc}"), lines![n.clone()], A { rc: Some(rc), native: Some(n.clone()), ..depth(2, 8) });
            }
            self.add("arithmetic with precision control 24", lines![n.clone()], A { pc: 0, native: Some(n.clone()), ..depth(2, 8) });
            self.add("arithmetic with precision control 64", lines![n.clone()], A { pc: 3, native: Some(n.clone()), ..depth(2, 8) });
            self.add(
                "arithmetic on NaN, infinity and zero",
                lines![n.clone()],
                A { special: Some(Special::Class), native: Some(n.clone()), nan_any: true, ..depth(2, 8) },
            );
            self.add(
                "arithmetic beyond the double exponent range",
                lines![n.clone()],
                A { special: Some(Special::Range), native: Some(n.clone()), ..depth(2, 8) },
            );
        }
        self.add("fsqrt", lines!["fsqrt"], A { native: Some("fsqrt".into()), nan_any: true, ..depth(1, 8) });
        self.add("fsqrt with precision control 24", lines!["fsqrt"], A { pc: 0, native: Some("fsqrt".into()), nan_any: true, ..depth(1, 8) });
        for op in ["fchs", "fabs", "fld1", "fldz"] {
            let d = if op.starts_with("fld") { depth(0, 7) } else { depth(1, 8) };
            self.add(op, lines![op], A { native: Some(op.into()), ..d });
        }
        for op in ["fldpi", "fldl2e", "fldl2t", "fldlg2", "fldln2"] {
            self.add("x87 constants", lines![op], A { native: Some(op.into()), ..depth(0, 7) });
            // Stored to a double, the constants round like the double model.
            self.add("x87 constants stored as double", lines![op, format!("fstp qword ptr [{m1}]")], depth(0, 7));
        }
        for k in [1, 2, 7] {
            let n = format!("fxch st({k})");
            self.add("fxch", lines![n.clone()], A { native: Some(n), ..depth(k + 1, 8) });
            if k < 7 {
                let n = format!("fld st({k})");
                self.add("fld st(i)", lines![n.clone()], A { native: Some(n), ..depth(k + 1, 7) });
            }
            let n = format!("fstp st({k})");
            self.add("fst/fstp st(i)", lines![n.clone()], A { native: Some(n), ..depth(k + 1, 8) });
            let n = format!("fst st({k})");
            self.add("fst/fstp st(i)", lines![n.clone()], A { native: Some(n), ..depth(k + 1, 8) });
        }
        self.add("fxch", lines!["fxch"], A { native: Some("fxch".into()), ..depth(2, 8) });
    }

    fn compares(&mut self) {
        let m1 = hb(M1);
        let cmps = [
            ("fcom", "fcom st(1)", 2),
            ("fcomp", "fcomp st(2)", 3),
            ("fcompp", "fcompp", 2),
            ("fucom", "fucom st(1)", 2),
            ("fucomp", "fucomp st(1)", 2),
            ("fucompp", "fucompp", 2),
            ("ftst", "ftst", 1),
            ("fxam", "fxam", 1),
        ];
        for (name, ins, need) in cmps {
            // Compares also clear C1, which QEMU leaves alone; the host CPU
            // is the reference for these.
            for (special, suffix) in [(None, "")].into_iter().chain(SPECIALS) {
                self.add(
                    format!("{name}{suffix}"),
                    lines![ins],
                    A {
                        sw_mask: SW_ALL_CC,
                        special,
                        native: Some(ins.into()),
                        nan_any: special == Some(Special::Class),
                        x87gen: Some(equalish(need, special)),
                        ..depth(need, 8)
                    },
                );
            }
        }
        for (name, ptr, kind, size) in [
            ("fcom", "dword", Kind::F32, "32"),
            ("fcom", "qword", Kind::F64, "64"),
            ("fcomp", "dword", Kind::F32, "32"),
            ("fcomp", "qword", Kind::F64, "64"),
            ("ficom", "word", Kind::I16, "16"),
            ("ficom", "dword", Kind::I32, "32"),
            ("ficomp", "word", Kind::I16, "16"),
            ("ficomp", "dword", Kind::I32, "32"),
        ] {
            self.add(
                format!("{name} m{size}"),
                lines![format!("{name} {ptr} ptr [{m1}]")],
                A { cons: vec![c_mem(M1, kind, None)], sw_mask: SW_CC, ..depth(1, 8) },
            );
        }
        // The idioms compiled code uses after a compare.
        let mut tails = vec![lines!["fnstsw ax", "sahf"]];
        for m in [0x01, 0x05, 0x40, 0x41, 0x44, 0x45] {
            tails.push(lines!["fnstsw ax", format!("test ah, {m:#x}")]);
        }
        tails.push(lines!["fnstsw ax", "and ah, 0x45", "cmp ah, 0x40"]);
        tails.push(lines!["fnstsw ax", "and ah, 0x41", "cmp ah, 1"]);
        for (name, ins, need) in &cmps[..cmps.len() - 1] {
            for tail in &tails {
                for (special, suffix) in [(None, "")].into_iter().chain(SPECIALS) {
                    let mut code = lines![*ins];
                    code.extend_from_slice(tail);
                    self.flags_add(&format!("{name} + {}{suffix}", tail.join(" ; ")), &code, Vec::new(), (*need, 8), special, special.is_none(), None);
                }
            }
        }
        for tail in &tails {
            let mut code = lines![format!("fcomp qword ptr [{m1}]")];
            code.extend_from_slice(tail);
            let near_tos = c_mem_gen(M1, |rng| {
                let last = rand_double(rng, None);
                Le::new(dbits(rng.choice(&[0.0, 1.0, -1.0, 0.5, last])) as u128, 8)
            });
            self.flags_add(&format!("fcomp m64 + {}", tail.join(" ; ")), &code, vec![near_tos], (1, 8), None, true, None);
        }
    }

    /// Approximated with libm; the host CPU is the reference.
    fn transcendental(&mut self) {
        for (op, need, push) in [
            ("fsin", 1, 0),
            ("fcos", 1, 0),
            ("fptan", 1, 1),
            ("fsincos", 1, 1),
            ("fpatan", 2, 0),
            ("fyl2x", 2, 0),
            ("fyl2xp1", 2, 0),
            ("f2xm1", 1, 0),
            ("fxtract", 1, 1),
        ] {
            let mask = if matches!(op, "fsin" | "fcos" | "fptan" | "fsincos") { SW_C2 } else { 0 };
            self.add(
                op,
                lines![op],
                A { sw_mask: mask, native: Some(op.into()), nan_any: true, x87gen: Some(trig_args(need, push, op)), ..depth(need, 8 - push) },
            );
        }
        // Quotients from 2^52 have inexact quotient bits; exponents 64 and
        // more apart take the x87 several steps.
        for op in ["fprem", "fprem1"] {
            for (group, diff) in [("large quotients", (53, 62)), ("partial remainders", (64, 200))] {
                self.add(
                    format!("{op} {group}"),
                    lines![op],
                    A { sw_mask: SW_ALL_CC, native: Some(op.into()), x87gen: Some(fprem_args(Some(diff))), ..depth(2, 8) },
                );
            }
        }
        let scale_args = con(|rng, st| {
            make_x87(rng, st, 2, 8, X87Opts::default());
            let a = rng.randint(-60, 60) as f64;
            let v = dbits(a + rng.choice(&[0.0, 0.5, -0.5]));
            let x = st.x87.as_mut().unwrap();
            x.regs[(((x.sw >> 11) + 1) & 7) as usize] = v;
        });
        self.add("fscale", lines!["fscale"], A { native: Some("fscale".into()), x87gen: Some(scale_args), ..depth(2, 8) });
        self.add("fscale exponent range", lines!["fscale"], A { native: Some("fscale".into()), special: Some(Special::Range), ..depth(2, 8) });
        // Every pairing of special operands, one test each. Only a NaN from
        // two NaN operands may differ: which one propagates is the double
        // model's choice. 2^-1070 is a double subnormal that stays exact
        // scaled by 2^-2.
        let specials = [0.0, -0.0, f64::INFINITY, f64::NEG_INFINITY, NAN, NEG_NAN];
        for x in specials.into_iter().chain([1.5, -3.0, ldexp(1.0, -1070)]) {
            for s in specials.into_iter().chain([2.5, -2.5, 1e300, -1e300]) {
                self.add(
                    "fscale",
                    lines!["fscale"],
                    A {
                        native: Some("fscale".into()),
                        nstates: 4,
                        nan_any: x.is_nan() && s.is_nan(),
                        x87gen: Some(operands(vec![x, s], (2, 8))),
                        desc: Some(format!("fscale with st0={}, st1={}", py_repr(x), py_repr(s))),
                        ..A::default()
                    },
                );
            }
        }
        for x in specials.into_iter().chain([-3.0, 5e-324, 1e300]) {
            self.add(
                "fxtract",
                lines!["fxtract"],
                A {
                    native: Some("fxtract".into()),
                    nstates: 4,
                    x87gen: Some(operands(vec![x], (1, 7))),
                    desc: Some(format!("fxtract with st0={}", py_repr(x))),
                    ..A::default()
                },
            );
        }
        // The CRT's exp(): fld st; frndint; fsubr st(1),st; fxch; fchs; f2xm1; fld1; faddp; fscale; fstp st(1)
        let seq = lines!["fld st(0)", "frndint", "fsubr st(1), st", "fxch", "fchs", "f2xm1", "fld1", "faddp", "fscale", "fstp st(1)"];
        let mut stored = seq.clone();
        stored.push(format!("fstp qword ptr [{}]", hb(M1)));
        self.add("CRT exp() core", stored, A { x87gen: Some(tos(|rng| rng.uniform(-60.0, 60.0), 0, (1, 6))), ..A::default() });
        self.add(
            "CRT exp() core on the host CPU",
            seq.clone(),
            A { native: Some(seq.join("\n")), x87gen: Some(tos(|rng| rng.uniform(-60.0, 60.0), 0, (1, 6))), nstates: 2000, ..A::default() },
        );
        // The CRT's sin()/cos() argument check: f<op>; fnstsw ax; sahf; jp reduce
        for op in ["fsin", "fcos"] {
            let code = lines![op, "fnstsw ax", "sahf"];
            self.flags_add(&format!("{op} + fnstsw ax ; sahf"), &code, Vec::new(), (1, 8), None, false, Some(tos(trig_operand, 0, (1, 8))));
            // (Unicorn computes the function for exactly +-2^63, which the
            // host CPU treats as out of range like any larger operand.)
            self.flags_add(
                &format!("{op} + fnstsw ax ; sahf (|x| > 2^63)"),
                &code,
                Vec::new(),
                (1, 8),
                None,
                false,
                Some(tos(|rng| rng.choice(&[1e19, -3e20, TWO64, 1e300]), 0, (1, 8))),
            );
            self.add(
                format!("{op} out of range"),
                lines![op],
                A {
                    sw_mask: SW_C2,
                    native: Some(op.into()),
                    x87gen: Some(tos(|rng| rng.choice(&[TWO63, -TWO63, TWO63 - 1024.0, 1e19, -1e300]), 0, (1, 8))),
                    ..depth(1, 8)
                },
            );
        }
        // A C2 left set by an earlier instruction must not leak through.
        for op in ["fsin", "fcos"] {
            let code = lines!["fxam", op, "fnstsw ax", "sahf"];
            self.flags_add(&format!("fxam ; {op} + fnstsw ax ; sahf"), &code, Vec::new(), (1, 8), None, false, Some(tos(trig_operand, 0, (1, 8))));
        }
        // fprem/fprem1 reduce at most 63 bits of exponent per step; the CRT
        // repeats them until C2 clears.
        for op in ["fprem", "fprem1"] {
            // The quotient bits (C0, C3, C1) are exact for quotients below
            // 2^52; the CRT only tests C2.
            let looped = format!("1: {op}\nfnstsw ax\nsahf\njp 1b");
            self.add(
                format!("{op} loop"),
                lines![format!("1: {op}"), "fnstsw ax", "sahf", "jp 1b"],
                A { sw_mask: SW_C2, native: Some(looped), gpr: gpr_eax(0), ..depth(2, 8) },
            );
            self.add(
                format!("{op} quotient bits"),
                lines![op],
                A { sw_mask: SW_ALL_CC, native: Some(op.into()), x87gen: Some(fprem_args(None)), ..A::default() },
            );
        }
    }

    fn control(&mut self) {
        let (m1, m2) = (hb(M1), hb(M2));
        for v in [0x027Fu128, 0x067F, 0x0A7F, 0x0E7F, 0x007F] {
            self.add(
                "fldcw",
                lines![format!("fldcw word ptr [{m1}]"), "fld1", "fadd st, st(1)", format!("fistp dword ptr [{m2}]")],
                A { cons: vec![c_mem_gen(M1, move |_| Le::new(v, 2))], ..depth(1, 6) },
            );
        }
        self.add("fnstcw", lines![format!("fnstcw word ptr [{m1}]")], A { rc: None, ..A::default() });
        self.add("fnstsw m16", lines![format!("fnstsw word ptr [{}]", hb(SLOT_AX))], A { masks: Masks::from([(SLOT_AX, AX_MASK)]), ..A::default() });
        self.add("fnstsw ax", lines!["fnstsw ax"], A { gpr: gpr_eax(AX_MASK), ..A::default() });
        self.add("fnclex", lines!["fnclex", "fnstsw ax"], A { gpr: gpr_eax(AX_MASK), sw_mask: SW_ALL_CC, ..A::default() });
        self.add("fninit", lines!["fninit", "fnstsw ax", format!("fnstcw word ptr [{m1}]")], A { gpr: gpr_eax(AX_MASK), sw_mask: SW_ALL_CC, ..A::default() });
        self.add("ffree", lines!["ffree st(1)"], depth(2, 8));
        self.add("fincstp/fdecstp", lines!["fincstp"], depth(1, 8));
        self.add("fincstp/fdecstp", lines!["fdecstp"], depth(0, 7));
        self.add(
            "fnstenv/fldenv round trip",
            lines![format!("fnstenv [{m1}]"), "fld1", "fld1", format!("fldenv [{m1}]")],
            A { sw_mask: SW_ALL_CC, masks: env_masks(M1), ..depth(0, 6) },
        );
        self.add(
            "fnsave/frstor round trip",
            lines![format!("fnsave [{m1}]"), "fld1", "fldpi", format!("frstor [{m1}]")],
            A { sw_mask: SW_ALL_CC, masks: env_masks(M1), ..depth(0, 8) },
        );
    }

    /// Compiled-code patterns.
    fn sequences(&mut self) {
        let (a, b, c) = (ABS + 0x300, ABS + 0x308, ABS + 0x310);
        let vals = || vec![c_mem(a, Kind::F64, None), c_mem(b, Kind::F64, None), c_mem(c, Kind::F32, None)];
        self.add(
            "expression",
            lines![
                format!("fld qword ptr [{}]", hb(a)),
                format!("fmul qword ptr [{}]", hb(b)),
                format!("fadd dword ptr [{}]", hb(c)),
                format!("fstp qword ptr [{}]", hb(a + 0x40))
            ],
            A { cons: vals(), ..depth(0, 6) },
        );
        self.add(
            "expression",
            lines![
                format!("fld qword ptr [{}]", hb(a)),
                format!("fld qword ptr [{}]", hb(b)),
                "fld st(1)",
                "fmul st, st(1)",
                "fsubrp st(2), st",
                "fdivp st(1), st",
                format!("fstp dword ptr [{}]", hb(a + 0x40))
            ],
            A { cons: vals(), ..depth(0, 5) },
        );
        self.add(
            "expression",
            lines![format!("fild dword ptr [{}]", hb(a)), format!("fidiv dword ptr [{}]", hb(b)), format!("fistp dword ptr [{}]", hb(a + 0x40))],
            A { cons: vec![c_mem(a, Kind::I32, None), c_mem_gen(b, |rng| Le::new(((rand_int(rng, 32) | 1) & M32) as u128, 4))], ..depth(0, 7) },
        );
        // MSVC's _ftol: truncating conversion through the control word.
        let ftol = lines![
            "fnstcw word ptr [esp-4]",
            "mov ax, word ptr [esp-4]",
            "or ah, 0x0c",
            "mov word ptr [esp-8], ax",
            "fldcw word ptr [esp-8]",
            "fistp qword ptr [esp-16]",
            "fldcw word ptr [esp-4]",
            "mov eax, dword ptr [esp-16]",
            "mov edx, dword ptr [esp-12]"
        ];
        self.add("_ftol", ftol, A { x87gen: Some(tos(half_values, 0, (1, 8))), ..depth(1, 8) });
        // 80-bit spills of x87 temporaries.
        self.add("80-bit spill", lines![format!("fstp tbyte ptr [{}]", hb(a)), "fld1", format!("fld tbyte ptr [{}]", hb(a)), "fmulp"], depth(1, 7));
    }

    /// NaN bit patterns, compared exactly.
    fn nans(&mut self) {
        let (m1, m2) = (hb(M1), hb(M2));
        for op in ["fadd", "fsub", "fsubr", "fmul", "fdiv", "fdivr"] {
            let n = format!("{op} st, st(1)");
            self.add("NaN propagation: arithmetic", lines![n.clone()], A { native: Some(n), x87gen: Some(nan_stack(2, false, nan_operand, 0)), ..A::default() });
            let n = format!("{op}p st(1), st");
            self.add("NaN propagation: arithmetic", lines![n.clone()], A { native: Some(n), x87gen: Some(nan_stack(2, false, nan_operand, 0)), ..A::default() });
            for (ptr, double) in [("qword", true), ("dword", false)] {
                let mem = move |rng: &mut Random| {
                    let v = nan_operand(rng);
                    if double { Le::new(v as u128, 8) } else { Le::new(f32_bits(f64::from_bits(v)) as u128, 4) }
                };
                self.add(
                    "NaN propagation: arithmetic with memory",
                    lines![format!("{op} {ptr} ptr [{m1}]")],
                    A { cons: vec![c_mem_gen(M1, mem)], x87gen: Some(nan_stack(1, false, nan_operand, 0)), ..A::default() },
                );
            }
        }
        for op in ["fsqrt", "fchs", "fabs", "frndint", "fxtract"] {
            let push = (op == "fxtract") as i64;
            self.add("NaN propagation: one operand", lines![op], A { native: Some(op.into()), x87gen: Some(nan_stack(1, false, nan_operand, push)), ..A::default() });
        }
        for op in ["f2xm1", "fsin", "fcos", "fptan", "fsincos"] {
            let push = matches!(op, "fptan" | "fsincos") as i64;
            self.add("NaN propagation: one operand", lines![op], A { native: Some(op.into()), x87gen: Some(nan_stack(1, true, nan_operand, push)), ..A::default() });
        }
        self.add(
            "NaN propagation: fxam sign",
            lines!["fxam"],
            A { native: Some("fxam".into()), sw_mask: SW_ALL_CC, x87gen: Some(nan_stack(1, false, nan_operand, 0)), ..A::default() },
        );
        for op in ["fscale", "fprem", "fprem1", "fpatan", "fyl2x", "fyl2xp1"] {
            self.add("NaN propagation: two operands", lines![op], A { native: Some(op.into()), x87gen: Some(nan_stack(2, true, nan_operand, 0)), ..A::default() });
        }
        // Invalid operations whose operands are not NaNs.
        fn neg(rng: &mut Random) -> u64 {
            dbits(rng.choice(&[-1.0, -2.5, f64::NEG_INFINITY]))
        }
        fn inf(rng: &mut Random) -> u64 {
            dbits(rng.choice(&[f64::INFINITY, f64::NEG_INFINITY]))
        }
        for op in ["fsqrt", "fyl2x"] {
            self.add("NaN propagation: invalid operation", lines![op], A { native: Some(op.into()), x87gen: Some(nan_stack(2, false, neg, 0)), ..A::default() });
        }
        for op in ["fsin", "fcos", "fptan", "fsincos", "fprem", "fprem1"] {
            self.add("NaN propagation: invalid operation", lines![op], A { native: Some(op.into()), x87gen: Some(nan_stack(2, false, inf, 1)), ..A::default() });
        }
        // Stores and loads keep the sign and the payload; 80-bit stores only
        // sign, exponent and the top two significand bits (the model's
        // registers hold double payloads).
        self.add("NaN propagation: stores", lines![format!("fst qword ptr [{m1}]")], A { x87gen: Some(nan_stack(1, false, nan_operand, 0)), ..A::default() });
        self.add("NaN propagation: stores", lines![format!("fst dword ptr [{m1}]")], A { x87gen: Some(nan_stack(1, false, nan_operand, 0)), ..A::default() });
        self.add(
            "NaN propagation: stores",
            lines![format!("fstp tbyte ptr [{m1}]")],
            A { x87gen: Some(nan_stack(1, false, nan_operand, 0)), masks: Masks::from([(M1, 0), (M1 + 4, 0xC0000000)]), ..A::default() },
        );
        self.add(
            "NaN propagation: loads",
            lines![format!("fld qword ptr [{m1}]"), format!("fstp qword ptr [{m2}]")],
            A { cons: vec![c_mem_gen(M1, |rng| Le::new(nan_bits(rng) as u128, 8))], ..depth(0, 7) },
        );
        self.add(
            "NaN propagation: loads",
            lines![format!("fld dword ptr [{m1}]")],
            A { cons: vec![c_mem_gen(M1, |rng| {
                let sign = rng.getrandbits(1) << 31;
                Le::new((0x7FC00000 | sign | rng.getrandbits(22)) as u128, 4)
            })], ..depth(0, 7) },
        );
        self.add(
            "NaN propagation: loads",
            lines![format!("fld tbyte ptr [{m1}]")],
            A { cons: vec![c_mem_gen(M1, |rng| {
                let se = 0x7FFF | rng.getrandbits(1) << 15;
                Le::new(0xC000000000000000u128 | (se as u128) << 64, 10)
            })], ..depth(0, 7) },
        );
    }
}

pub fn generate() -> Vec<Test> {
    let mut x = X87Tests { tests: Vec::new(), native_cache: HashMap::new() };
    x.loads_stores();
    x.arithmetic();
    x.compares();
    x.transcendental();
    x.control();
    x.sequences();
    x.nans();
    x.tests
}
