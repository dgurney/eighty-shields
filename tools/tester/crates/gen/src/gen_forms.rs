//! gen_forms.py: tests for every distinct instruction form the recompiler
//! finds in the game, grouped by isa.form_key. For each form a few real
//! instances (the game's own bytes) run from random states inside the
//! observation templates.

use crate::harness::*;
use crate::isa::*;
use crate::program::Program;
use crate::pyrandom::Random;
use crate::state::State;
use crate::templates as t;
use crate::values::*;
use iced_x86::{ConditionCode, Decoder, DecoderOptions, Encoder, FlowControl as F, Instruction, InstructionInfoFactory, OpAccess, OpKind, Register as R};
use std::collections::{BTreeMap, HashMap};

/// lift.TRAP_MNEMONICS, and what gen_forms.EXCLUDED adds to them: not
/// translated on purpose, or only in CPU-feature probes.
pub fn excluded(mn: &str) -> bool {
    crate::lift::is_trap_mnemonic(mn)
        || matches!(
            mn,
            "cpuid" | "rdtsc" | "xorps" | "xorpd" | "orps" | "orpd" | "andps" | "andpd" | "andnps" | "andnpd" | "punpckhdq" | "fxsave" | "fxrstor" | "emms"
        )
}

fn x87_cc(mn: &str) -> i64 {
    match mn {
        "fcom" | "fcomp" | "fcompp" | "fucom" | "fucomp" | "fucompp" | "ficom" | "ficomp" | "ftst" => SW_CC,
        "fxam" | "fprem" | "fprem1" => SW_ALL_CC,
        "fsin" | "fcos" | "fptan" | "fsincos" => SW_C2,
        _ => 0,
    }
}

fn x87_no_native(mn: &str) -> bool {
    matches!(
        mn,
        "fnstsw" | "fstsw" | "fninit" | "finit" | "fnclex" | "fclex" | "wait" | "fwait" | "fcmovb" | "fcmove" | "fcmovbe" | "fcmovu"
            | "fcmovnb" | "fcmovne" | "fcmovnbe" | "fcmovnu" | "fcomi" | "fcomip" | "fucomi" | "fucomip"
    )
}

fn esp_implicit(mn: &str) -> bool {
    matches!(mn, "push" | "pop" | "pushad" | "popad" | "pushfd" | "popfd" | "pushf" | "popf" | "call" | "ret" | "enter")
}

pub struct Form {
    pub key: FormKey,
    pub count: usize,
    /// Distinct encodings, at most MAX_KEEP.
    pub instances: Vec<Vec<u8>>,
}

const MAX_KEEP: usize = 64;

/// Decodes every function the recompiler discovers in both binaries, in the
/// order Python's dict of forms has them.
pub fn collect_forms(programs: &[Program]) -> Vec<Form> {
    let mut forms: Vec<Form> = Vec::new();
    let mut index: HashMap<FormKey, u32> = HashMap::new();
    for prog in programs {
        let mut seen = vec![false; prog.img.size as usize];
        for func in &prog.functions {
            for b in &func.blocks {
                for i in prog.block_insns(b) {
                    let off = (i.ip32() as i64 - prog.img.base) as usize;
                    if std::mem::replace(&mut seen[off], true) {
                        continue;
                    }
                    let k = form_key(i);
                    let at = *index.entry(k).or_insert_with(|| {
                        forms.push(Form { key: k, count: 0, instances: Vec::new() });
                        forms.len() as u32 - 1
                    });
                    let fm = &mut forms[at as usize];
                    fm.count += 1;
                    let raw = prog.img.read(i.ip32() as i64, i.len() as i64);
                    if !fm.instances.iter().any(|x| x == raw) && fm.instances.len() < MAX_KEEP {
                        fm.instances.push(raw.to_vec());
                    }
                }
            }
        }
    }
    forms
}

pub fn decode(raw: &[u8]) -> Instruction {
    Decoder::with_ip(32, raw, 0, DecoderOptions::NONE).decode()
}

fn encode(i: &Instruction) -> Vec<u8> {
    let mut enc = Encoder::new(32);
    enc.encode(i, 0).unwrap();
    enc.take_buffer()
}

/// Moves an absolute memory operand (a global) into the ABS region.
pub fn relocate_absolute(raw: &[u8]) -> Vec<u8> {
    let mut i = decode(raw);
    let Some(mo) = mem_op(&i) else { return raw.to_vec() };
    if mo.base.is_some() || mo.index.is_some() || mo.seg == "fs" || mnemonic(&i) == "lea" {
        return raw.to_vec();
    }
    i.set_memory_displacement64(game_place(mo.disp) as u64);
    encode(&i)
}

fn pick<'a>(rng: &mut Random, items: &'a [Vec<u8>], k: usize) -> Vec<&'a Vec<u8>> {
    if items.len() <= k {
        return items.iter().collect();
    }
    rng.sample_indices(items.len(), k).into_iter().map(|j| &items[j]).collect()
}

/// Kind of value an x87 instruction reads from memory, None if it writes.
pub fn x87_mem_kind(mn: &str, size: i64) -> Option<Kind> {
    if matches!(
        mn,
        "fst" | "fstp" | "fist" | "fistp" | "fisttp" | "fnstsw" | "fstsw" | "fnstcw" | "fstcw" | "fnsave" | "fsave" | "fnstenv" | "fstenv" | "fbstp"
    ) {
        return None;
    }
    if mn == "fldcw" {
        return Some(Kind::Cw);
    }
    if mn.starts_with("fi") {
        // fild m64 beyond 2^53 is a known difference with its own x87 test.
        return match size {
            8 => Some(Kind::I64s),
            2 => Some(Kind::I16),
            4 => Some(Kind::I32),
            _ => None,
        };
    }
    match size {
        4 => Some(Kind::F32),
        8 => Some(Kind::F64),
        10 => Some(Kind::F80),
        _ => None,
    }
}

fn scale_st1(rng: &mut Random, st: &mut State) {
    let a = rng.randint(-40, 40) as f64;
    let v = dbits(a + rng.choice(&[0.0, 0.0, 0.5, -0.75]));
    let x = st.x87.as_mut().unwrap();
    x.regs[(((x.sw >> 11) & 7) as usize + 1) & 7] = v;
}

fn cw_value(rng: &mut Random) -> Le {
    Le::new((0x027F | rng.randrange_to(4) << 10) as u128, 2)
}

fn is_high(r: R) -> bool {
    matches!(r, R::AH | R::CH | R::DH | R::BH)
}

fn cmpxchg_match(i: Instruction, bits: i64, mo: Option<MemOp>) -> Con {
    con(move |rng, st| {
        if rng.random() < 0.5 {
            return;
        }
        let acc = st.regs[EAX] & ((1i64 << bits) - 1);
        if let Some(mo) = &mo {
            let a = ea(st, mo);
            st.write_le(a, acc, (bits / 8) as usize);
        } else {
            let r = i.op_register(0);
            let fr = full_reg(r).unwrap();
            let sh = if is_high(r) { 8 } else { 0 };
            let m = ((1i64 << bits) - 1) << sh;
            st.regs[fr] = (st.regs[fr] & !m) | (acc << sh);
        }
    })
}

fn is_write(a: OpAccess) -> bool {
    matches!(a, OpAccess::Write | OpAccess::ReadWrite | OpAccess::CondWrite | OpAccess::ReadCondWrite)
}

struct FormTests<'a> {
    rng: &'a mut Random,
    k: usize,
    kb: u32,
    tests: Vec<Test>,
    branch_tests: HashMap<String, u32>,
    info: InstructionInfoFactory,
    skipped: BTreeMap<&'static str, Vec<(String, usize)>>,
    /// Whether the form in hand has tests of its own.
    tested: bool,
}

impl FormTests<'_> {
    fn skip(&mut self, reason: &'static str, group: &str, count: usize) {
        let list = self.skipped.entry(reason).or_default();
        // dict(lst): the last count, at the first place.
        match list.iter_mut().find(|(g, _)| g == group) {
            Some(e) => e.1 = count,
            None => list.push((group.to_owned(), count)),
        }
    }

    fn add(&mut self, snip: Snippet, group: &str, desc: String, g: &std::sync::Arc<StateGen>, masks: Masks, opts: i64, gpr: &Masks, nstates: usize) {
        self.tests.push(Test::new(snip.share(), "forms", group, desc, g.clone()).masks(masks).opts(opts).gpr(gpr.clone()).nstates(nstates));
    }

    fn form(&mut self, fm: &Form) {
        let group = form_str(&fm.key);
        let i0 = decode(&fm.instances[0]);
        let mn = mnemonic(&i0);
        if excluded(mn) {
            self.skip("excluded (traps or HLE by design)", &group, fm.count);
            return;
        }
        if matches!(
            i0.flow_control(),
            F::ConditionalBranch | F::UnconditionalBranch | F::Call | F::IndirectBranch | F::IndirectCall | F::Return
        ) {
            self.skip("control flow: covered by the edge-case and template tests", &group, fm.count);
            return;
        }
        if i0.segment_prefix() == R::GS {
            self.skip("gs segment", &group, fm.count);
            return;
        }
        if mn.starts_with('f') {
            return self.x87_form(fm, &group);
        }
        if i0.is_string_instruction() {
            return self.string_form(fm, &group);
        }
        for raw in pick(self.rng, &fm.instances, self.k) {
            self.instance(&group, raw);
        }
        self.tested = true;
    }

    fn instance(&mut self, group: &str, raw: &[u8]) {
        let raw = relocate_absolute(raw);
        let i = decode(&raw);
        let mn = mnemonic(&i);
        let bits = op_bits(&i, 0);
        let mut mo = mem_op(&i);
        let code = vec![format!("{}  # {i}", byte_line(&raw))];
        // Instructions that load esp, or move it or write esp-relative memory,
        // run on a stack below the snippet's frame (templates.ESP_SHIFT).
        let esp_write = mn == "leave" || (!esp_implicit(mn) && {
            let info = self.info.info(&i);
            (0..i.op_count()).any(|k| {
                i.op_kind(k) == OpKind::Register && full_reg(i.op_register(k)) == Some(ESP) && is_write(info.op_access(k))
            })
        });
        // The closures below read `mo` when a state is made, by when Python's
        // has this esp_delta: it goes in first here, as they copy it.
        let wrap = esp_write || esp_implicit(mn) || mo.is_some_and(|m| m.base == Some(ESP));
        if wrap && let Some(m) = &mut mo {
            m.esp_delta = 4 - t::ESP_SHIFT;
        }
        let mut cons: Vec<Con> = Vec::new();
        if esp_write {
            cons.push(c_stack_regs());
            if let Some(m) = mo
                && mn != "lea"
            {
                cons.push(c_ptr_stack(m));
                cons.push(c_membytes(m, |rng| Le::new(stack_ptr(rng) as u128, 4)));
            }
        } else if let Some(m) = mo
            && mn != "lea"
        {
            cons.push(c_ptr(m));
        }
        if mn == "div" || mn == "idiv" {
            let r = (i.op_kind(0) == OpKind::Register).then(|| i.op_register(0));
            let dreg = r.and_then(full_reg);
            let shift = if r.is_some_and(is_high) { 8 } else { 0 };
            cons.push(c_div(bits, mn == "idiv", dreg, shift, if r.is_none() { mo } else { None }));
        }
        if matches!(mn, "bt" | "bts" | "btr" | "btc") && mo.is_some() && i.op_kind(1) == OpKind::Register {
            cons.push(c_reg(full_reg(i.op_register(1)).unwrap(), |rng| rng.randint(-300, 300)));
        }
        if mn == "cmpxchg" {
            cons.push(cmpxchg_match(i, bits, mo));
        } else if i.op_count() >= 2
            && i.rflags_modified() != 0
            && !is_shift(mn)
            && !is_rotate(mn)
            && !esp_write
            && op_bits(&i, 1) == bits
            && !matches!(mn, "div" | "idiv" | "shld" | "shrd")
        {
            cons.push(c_correlate(i, mo, bits));
        }
        if mn == "xlat" || mn == "xlatb" {
            cons.push(c_ptr(mo.unwrap()));
        }
        if mn == "leave" {
            cons.push(c_reg(EBP, stack_ptr));
        }
        if mn == "popfd" || mn == "popf" {
            // The popped value: random flags, never TF.
            cons.push(con(|rng, st| st.write_le(ESP0 + 4 - t::ESP_SHIFT, rand_eflags(rng, true), 4)));
        }
        let masks_extra = if mn == "pushfd" || mn == "pushf" {
            // The pushed EFLAGS include AF, which is not modelled.
            Masks::from([(ESP0 + 4 - t::ESP_SHIFT - 4, !(0x10i64 << if mn == "pushf" { 16 } else { 0 }) & M32)])
        } else {
            Masks::new()
        };

        let mut variants: Vec<(Vec<Con>, FlagSet)> = Vec::new();
        if is_shift(mn) || is_rotate(mn) || mn == "shld" || mn == "shrd" {
            match shift_count(&i) {
                None => {
                    for (lo, hi) in count_ranges(mn, bits) {
                        variants.push((vec![c_reg_part(ECX, lo, hi)], undefined_for_range(mn, bits, lo, hi)));
                    }
                }
                Some(cnt) => variants.push((Vec::new(), undefined_flags(mn, bits, Some(cnt)))),
            }
        } else {
            variants.push((Vec::new(), undefined_flags(mn, bits, None)));
        }

        let writes = i.rflags_modified() != 0;
        let count = self.branch_tests.entry(group.to_owned()).or_insert(0);
        let branches = writes && *count < self.kb;
        *count += 1;
        let none = Masks::new();
        for (extra, undef) in variants {
            let mut all = cons.clone();
            all.extend(extra);
            let g = StateGen::new(all);
            let desc = i.to_string();
            let with_extra = |mut m: Masks| {
                m.extend(masks_extra.iter().map(|(a, b)| (*a, *b)));
                m
            };
            let (snip, masks) = t::t_setcc(&code, undef, wrap);
            self.add(snip, group, format!("{desc} | setcc"), &g, with_extra(masks), 0, &none, 0);
            if !writes {
                continue;
            }
            let (snip, masks) = t::t_successor(&code, undef, wrap);
            self.add(snip, group, format!("{desc} | successor"), &g, with_extra(masks), 0, &none, 0);
            if undef & U_CF == 0 {
                for snip in t::t_carry(&code, wrap) {
                    self.add(snip, group, format!("{desc} | carry"), &g, masks_extra.clone(), 0, &none, 0);
                }
            }
            if branches {
                for cc in CCS {
                    if cc_flags(cc) & undef != 0 {
                        continue;
                    }
                    self.add(t::t_branch(&code, cc, wrap), group, format!("{desc} | j{cc}"), &g, masks_extra.clone(), 0, &none, 24);
                }
            }
        }
    }

    /// Compares clear C1 too, but QEMU leaves it alone: C1 is compared only
    /// when the host CPU is the reference.
    fn sw_mask(mn: &str, native: bool) -> i64 {
        let mask = x87_cc(mn);
        if native && mask == SW_CC { mask | 0x0200 } else { mask }
    }

    fn string_form(&mut self, fm: &Form, group: &str) {
        let none = Masks::new();
        for raw in pick(self.rng, &fm.instances, self.k) {
            let i = decode(raw);
            let mn = mnemonic(&i);
            let size = match mn.as_bytes()[4] {
                b'b' => 1,
                b'w' => 2,
                b'd' => 4,
                _ => panic!("no string instruction's size in {mn}"),
            };
            let rep = i.has_rep_prefix() || i.has_repne_prefix();
            let code = vec![format!("{}  # {i}", byte_line(raw))];
            let g = StateGen::with(vec![c_string(mn, size, rep)], None, true);
            let (snip, masks) = t::t_setcc(&code, 0, false);
            self.add(snip, group, format!("{i} | setcc"), &g, masks, 0, &none, 0);
            if i.rflags_modified() != 0 {
                for cc in ["e", "ne", "b", "a", "l", "g"] {
                    self.add(t::t_branch(&code, cc, false), group, format!("{i} | j{cc}"), &g, Masks::new(), 0, &none, 24);
                }
            }
        }
        self.tested = true;
    }

    fn x87_form(&mut self, fm: &Form, group: &str) {
        for raw in pick(self.rng, &fm.instances, self.k) {
            let mut raw = relocate_absolute(raw);
            let mut i = decode(&raw);
            let mn = mnemonic(&i);
            if matches!(mn, "frstor" | "fldenv" | "fnsave" | "fnstenv") {
                self.skip("x87 environment: covered by gen_x87 round trips", group, fm.count);
                return;
            }
            let mut gpr = Masks::new();
            let mut masks = Masks::new();
            if matches!(mn, "fnstsw" | "fstsw" | "fnstcw" | "fstcw") && mem_op(&i).is_some() {
                // Stored to a fixed slot so that the status word bits that
                // are not modelled (exception flags, C1) can be masked.
                i.set_memory_base(R::None);
                i.set_memory_index(R::None);
                i.set_memory_displacement64(SLOT_AX as u64);
                raw = encode(&i);
                i = decode(&raw);
                if mn == "fnstsw" || mn == "fstsw" {
                    masks.insert(SLOT_AX, 0xFFFF7D00);
                }
            } else if mn == "fnstsw" || mn == "fstsw" {
                gpr.insert(EAX as i64, 0xFFFF7D00);
            }
            let (need, push) = x87_info(&i);
            let mut mo = mem_op(&i);
            let wrap = mo.is_some_and(|m| m.base == Some(ESP));
            if wrap {
                mo.as_mut().unwrap().esp_delta = 4 - t::ESP_SHIFT;
            }
            let mut cons: Vec<Con> = Vec::new();
            if let Some(m) = mo {
                cons.push(c_ptr(m));
                match x87_mem_kind(mn, m.size) {
                    Some(Kind::Cw) => cons.push(c_membytes(m, cw_value)),
                    Some(kind) => cons.push(c_memval(m, kind)),
                    None => {}
                }
            }
            let rounding = if matches!(mn, "fist" | "fistp" | "frndint" | "fldcw") { None } else { Some(0) };
            if mn == "fscale" {
                // Scale factors the game's exp() produces; huge ones only
                // test the exponent range (gen_x87).
                cons.push(con(scale_st1));
            } else if mn == "fprem" || mn == "fprem1" {
                // Quotients below 2^50: larger ones are known differences
                // with their own x87 tests.
                cons.push(con(|rng, st| fprem_operands(rng, st, None)));
            } else if matches!(mn, "fsin" | "fcos" | "fptan" | "fsincos" | "fpatan" | "fyl2x" | "fyl2xp1" | "f2xm1") {
                cons.push(con(move |rng, st| {
                    let v = dbits(x87_operand(mn, rng));
                    let x = st.x87.as_mut().unwrap();
                    x.regs[((x.sw >> 11) & 7) as usize] = v;
                }));
            }
            let g = StateGen::with(cons, Some(x87_state(need, 8 - push, X87Opts { rc: rounding, ..X87Opts::default() })), false);
            let code = vec![format!("{}  # {i}", byte_line(&raw))];
            let mut opts = OPT_X87;
            let mut native = Vec::new();
            if mo.is_none() && !x87_no_native(mn) {
                opts |= OPT_NATIVE;
                native = raw.clone();
            }
            let sw = Self::sw_mask(mn, !native.is_empty());
            self.tests.push(
                Test::new(t::t_plain(&code, wrap).share(), "forms", group, i.to_string(), g.clone())
                    .masks(masks)
                    .gpr(gpr)
                    .opts(opts)
                    .native(native)
                    .sw_mask(sw),
            );
            if matches!(mn, "fcom" | "fcomp" | "fcompp" | "fucom" | "fucomp" | "fucompp" | "ficom" | "ficomp" | "ftst" | "fxam") {
                // fnstsw ax + sahf / test ah: the compiled comparison idioms.
                let gpr = Masks::from([(EAX as i64, 0xFFFF7D00)]);
                let tail = |more: &[String]| {
                    let mut all = code.clone();
                    all.extend_from_slice(more);
                    all
                };
                let (snip, masks) = t::t_setcc(&tail(&["fnstsw ax".to_owned(), "sahf".to_owned()]), 0, wrap);
                self.add(snip, group, format!("{i} | fnstsw+sahf"), &g, masks, OPT_X87, &gpr, 0);
                for m in [0x01, 0x05, 0x40, 0x41, 0x44, 0x45] {
                    let test = tail(&["fnstsw ax".to_owned(), format!("test ah, {m:#x}")]);
                    let (snip, masks) = t::t_setcc(&test, 0, wrap);
                    self.add(snip, group, format!("{i} | fnstsw+test ah,{m:#x}"), &g, masks, OPT_X87, &gpr, 0);
                    for cc in ["e", "ne", "p", "np"] {
                        self.add(t::t_branch(&test, cc, wrap), group, format!("{i} | test ah,{m:#x} j{cc}"), &g, Masks::new(), OPT_X87, &gpr, 24);
                    }
                }
            }
        }
        self.tested = true;
    }
}

/// What the report says of the game's instruction forms.
#[derive(Default)]
pub struct FormsInfo {
    pub forms: usize,
    pub instructions: usize,
    pub tested: usize,
    pub tested_instructions: usize,
    /// Reason -> (form, instructions), each form once, in the order they came.
    pub skipped: BTreeMap<&'static str, Vec<(String, usize)>>,
}

pub fn generate(programs: &[Program], rng: &mut Random, instances: usize) -> (Vec<Test>, FormsInfo) {
    let mut forms = collect_forms(programs);
    // sorted(forms, key=-count): a stable sort, ties in the dict's order.
    forms.sort_by_key(|f| std::cmp::Reverse(f.count));
    let mut ft = FormTests { rng, k: instances, kb: 2, tests: Vec::new(), branch_tests: HashMap::new(), info: InstructionInfoFactory::new(), skipped: BTreeMap::new(), tested: false };
    let mut info = FormsInfo { forms: forms.len(), ..Default::default() };
    for f in &forms {
        ft.tested = false;
        ft.form(f);
        info.instructions += f.count;
        if ft.tested {
            info.tested += 1;
            info.tested_instructions += f.count;
        }
    }
    info.skipped = std::mem::take(&mut ft.skipped);
    (ft.tests, info)
}

/// gen_blocks.JCC_CC.
pub fn jcc_name(c: ConditionCode) -> Option<&'static str> {
    Some(match c {
        ConditionCode::o => "o",
        ConditionCode::no => "no",
        ConditionCode::b => "b",
        ConditionCode::ae => "ae",
        ConditionCode::e => "e",
        ConditionCode::ne => "ne",
        ConditionCode::be => "be",
        ConditionCode::a => "a",
        ConditionCode::s => "s",
        ConditionCode::ns => "ns",
        ConditionCode::p => "p",
        ConditionCode::np => "np",
        ConditionCode::l => "l",
        ConditionCode::ge => "ge",
        ConditionCode::le => "le",
        ConditionCode::g => "g",
        _ => return None,
    })
}
