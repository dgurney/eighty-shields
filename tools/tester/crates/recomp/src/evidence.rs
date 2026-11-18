//! The evidence of what the tester takes the game to allow (#391): the limits of
//! tools/tester/data/limits.toml, and the inputs that overrides.toml narrows with a
//! kind such as `only-of` or `span`, cite the original's code that bounds them, as
//! addresses of its binary. The check holds each address against the program: it is
//! an instruction of a function, or a data slot that holds a function's address, and
//! at least one of a claim's is in code that touches what the claim is about.
//! Claims from before the check stay in a baseline (`evidence-baseline.txt`), which
//! only shrinks. A limit's reason that rests on the record of real games, the
//! sessions or the install's files fails too: those are samples, not bounds
//! (AGENTS.md, "Evidence, not samples").
//!
//! The marks of tools/tester/data/reached.toml, the values outside the record that
//! the game reaches, cite the code that reaches them in the same way, with no
//! baseline (#393).
//!
//! `recomp evidence <exe> <jgl>` runs the check, and `--prune` drops the baseline's
//! lines that no longer hold; the tester runs it before every overrides run.

use crate::bail;
use crate::cfg::Program;
use crate::libraries::{edges, taken};
use crate::overrides::{self, Override, Overrides};
use crate::util::{FxMap, FxSet, OrdMap, Res, data_dir, path_str, read_file, read_text};
use iced_x86::{FlowControl as F, OpKind as OK, Register as R};
use regex::Regex;
use std::collections::{BTreeMap, BTreeSet};
use std::sync::OnceLock;

/// What one image's code says about claims: which addresses start an instruction of
/// which functions, what refers to each function, and the operands each function's
/// instructions have.
pub struct Code {
    base: u32,
    end: u32,
    /// Each instruction's address with a function it is in, sorted: code that
    /// functions share is each one's.
    places: Vec<(u32, u32)>,
    /// The functions that call or tail-jump to each function, and those that take
    /// its address.
    callers: FxMap<u32, FxSet<u32>>,
    takers: FxMap<u32, FxSet<u32>>,
    /// Each function's ways in from other functions: the instructions that call
    /// or tail-jump to it or take its address, sorted.
    sites: FxMap<u32, Vec<u32>>,
    /// The data slots that hold a function's address, with that function, and
    /// each function's slots.
    slots: FxMap<u32, u32>,
    held: FxMap<u32, Vec<u32>>,
    /// Each function's operands that are addresses of the image (immediates,
    /// memory displacements), its displacements from a register, and the
    /// displacements of its calls and jumps through a register (`call [eax+0xd4]`,
    /// a virtual call), sorted.
    absolute: FxMap<u32, Vec<u32>>,
    displacements: FxMap<u32, Vec<u32>>,
    virtual_calls: FxMap<u32, Vec<u32>>,
    /// The addresses that some instruction has as an operand: where a vtable
    /// starts, which its constructors store.
    referenced: FxSet<u32>,
}

impl Code {
    /// `strays` are the functions the scan for code pointers makes of data
    /// (overrides.toml's `stray`), which are no functions.
    pub fn new(prog: &Program, strays: &FxSet<u32>) -> Code {
        let (base, end) = (prog.img.base, prog.img.base + prog.img.size);
        let in_image = |v: u32| base <= v && v < end;
        let mut code = Code {
            base,
            end,
            places: Vec::new(),
            callers: FxMap::default(),
            takers: FxMap::default(),
            sites: FxMap::default(),
            slots: FxMap::default(),
            held: FxMap::default(),
            absolute: FxMap::default(),
            displacements: FxMap::default(),
            virtual_calls: FxMap::default(),
            referenced: FxSet::default(),
        };
        for f in prog.funcs().filter(|f| !strays.contains(&f.entry)) {
            let (mut absolute, mut displacements, mut virtual_calls) = (Vec::new(), Vec::new(), Vec::new());
            for b in &f.blocks {
                virtual_calls.extend(b.insns.iter().enumerate().filter_map(|(k, ins)| virtual_call(&b.insns[..k], &ins.i)));
            }
            for ins in f.insns() {
                code.places.push((ins.ip(), f.entry));
                let i = &ins.i;
                for k in 0..i.op_count() {
                    match i.op_kind(k) {
                        OK::Immediate32 if in_image(i.immediate32()) => absolute.push(i.immediate32()),
                        OK::Memory => {
                            let d = i.memory_displacement32();
                            if in_image(d) {
                                absolute.push(d);
                            }
                            if i.memory_base() != R::None && d != 0 {
                                displacements.push(d);
                            }
                        }
                        _ => {}
                    }
                }
            }
            for list in [&mut absolute, &mut displacements, &mut virtual_calls] {
                list.sort_unstable();
                list.dedup();
            }
            code.referenced.extend(absolute.iter().copied());
            code.absolute.insert(f.entry, absolute);
            code.displacements.insert(f.entry, displacements);
            code.virtual_calls.insert(f.entry, virtual_calls);
            for t in edges(f) {
                code.callers.entry(t).or_default().insert(f.entry);
            }
            let mut site = |target: u32, ip: u32| {
                if target != f.entry && prog.functions.contains_key(&target) {
                    code.sites.entry(target).or_default().push(ip);
                }
            };
            for b in &f.blocks {
                if b.tails()
                    && let (Some(t), Some(last)) = (b.target, b.insns.last())
                {
                    site(t, last.ip());
                }
            }
            for ins in f.insns() {
                if ins.i.flow_control() == F::Call && ins.i.op0_kind() == OK::NearBranch32 {
                    site(ins.i.near_branch32(), ins.ip());
                }
                for k in 0..ins.i.op_count() {
                    if ins.i.op_kind(k) == OK::Immediate32 {
                        site(ins.i.immediate32(), ins.ip());
                    }
                }
            }
            for t in taken(f).into_iter().filter(|t| prog.functions.contains_key(t)) {
                code.takers.entry(t).or_default().insert(f.entry);
            }
        }
        code.places.sort_unstable();
        code.places.dedup();
        for list in code.sites.values_mut() {
            list.sort_unstable();
            list.dedup();
        }
        for s in prog.img.data_sections() {
            let data = prog.img.read(s.va as u64, s.vsize.min(s.raw_size) as u64);
            for (k, w) in data.as_chunks::<4>().0.iter().enumerate() {
                let v = u32::from_le_bytes(*w);
                if prog.functions.contains_key(&v) && !strays.contains(&v) {
                    code.slots.insert(s.va + 4 * k as u32, v);
                    code.held.entry(v).or_default().push(s.va + 4 * k as u32);
                }
            }
        }
        code
    }

    fn contains(&self, va: u32) -> bool {
        self.base <= va && va < self.end
    }

    /// The offsets at which a vtable holds `f`: from a slot that holds it back to
    /// a start that code refers to, over slots that all hold functions.
    fn vtable_offsets(&self, f: u32) -> Vec<u32> {
        let mut out = Vec::new();
        for &slot in self.held.get(&f).into_iter().flatten() {
            let mut d = 0;
            while d < VTABLE_SPAN && slot >= d && self.slots.contains_key(&(slot - d)) {
                if self.referenced.contains(&(slot - d)) {
                    out.push(d);
                }
                d += 4;
            }
        }
        out
    }

    /// Whether `g` calls `f`: directly, by a tail jump, or through a vtable that
    /// holds it, at its offset there.
    fn calls(&self, g: u32, f: u32, offsets: &[u32]) -> bool {
        self.callers.get(&f).is_some_and(|s| s.contains(&g))
            || self.virtual_calls.get(&g).is_some_and(|l| offsets.iter().any(|o| l.binary_search(o).is_ok()))
    }

    /// The functions whose instruction starts at `va`.
    fn functions_at(&self, va: u32) -> impl Iterator<Item = u32> + '_ {
        let from = self.places.partition_point(|p| p.0 < va);
        self.places[from..].iter().take_while(move |p| p.0 == va).map(|p| p.1)
    }

}

/// The vtable offset that `i` calls or jumps through, `before` it in its block:
/// `call [eax+0xd4]`, or `call eax` after `mov eax, [edx+0xd4]`.
fn virtual_call(before: &[crate::cfg::Insn], i: &iced_x86::Instruction) -> Option<u32> {
    if !matches!(i.flow_control(), F::IndirectCall | F::IndirectBranch) {
        return None;
    }
    let slot = |i: &iced_x86::Instruction| (i.memory_base() != R::None && i.memory_index() == R::None).then(|| i.memory_displacement32());
    match i.op0_kind() {
        OK::Memory => slot(i),
        OK::Register => {
            let reg = i.op0_register();
            let load = before.iter().rev().find(|p| p.i.op_count() > 0 && p.i.op0_kind() == OK::Register && p.i.op0_register() == reg)?;
            (load.i.mnemonic() == iced_x86::Mnemonic::Mov && load.i.op1_kind() == OK::Memory).then(|| slot(&load.i)).flatten()
        }
        _ => None,
    }
}

/// The most bytes from a vtable's start to a slot of it: kinds.rs's VTABLE_MAX.
const VTABLE_SPAN: u32 = 0x1000;

/// Where a static record puts a field: its first byte, the arrays it is in as
/// (stride, count), outermost first, and its size.
#[derive(Clone, Debug, PartialEq)]
pub struct Place {
    pub start: u32,
    pub dims: Vec<(u32, u32)>,
    pub size: u32,
}

impl Place {
    fn holds(&self, d: u32) -> bool {
        fn within(d: u32, lo: u32, dims: &[(u32, u32)], size: u32) -> bool {
            let Some(rel) = d.checked_sub(lo) else { return false };
            match dims.split_first() {
                None => rel < size,
                Some((&(stride, count), rest)) => {
                    let k = rel / stride.max(1);
                    k < count && within(d, lo + k * stride, rest, size)
                }
            }
        }
        within(d, self.start, &self.dims, self.size)
    }
}

/// What a claim is about, which decides the addresses that bear on it.
#[derive(Clone, Debug)]
pub enum Claim {
    /// An argument or register input of the function `name` at `entry`: an address
    /// in it, in a function that calls it (also through a vtable that holds it, at
    /// its offset there) or takes its address, or a slot that holds it.
    Input { name: String, entry: u32 },
    /// A global's bytes [at, at + size), or a dword at `offset` in it: an address
    /// in a function with an operand in those bytes, or with a displacement from
    /// a register of `offset` or of the dword's offset in a static object that
    /// holds the global (`within`, their starts), which the function reaches
    /// through a pointer (a method of the scenario, through `this`).
    Global { name: String, at: u32, size: u32, offset: u32, within: Vec<u32> },
    /// A field of a record, at `offsets` from the starts of the parts it is in (0s
    /// left out) and, in a static record, at `places`: an address in a function
    /// with such a displacement, or an operand at the place. A field at offset 0
    /// of a record reached through a pointer cannot be told from the record
    /// itself, nor one the record of real games gives no layout of: any valid
    /// address does.
    Field { offsets: Vec<u32>, places: Vec<Place> },
    /// A kind's limit, which holds for every input of the kind: any valid address.
    Any,
    /// That nothing the sessions play enters the function `name` at `entry`
    /// (tools/tester/data/unrecorded.toml), a claim about every way in: the
    /// evidence has each instruction of another function that calls or tail-jumps
    /// to it or takes its address, and each data slot that holds it, and as for
    /// Input, an address that bears on it.
    Unreached { name: String, entry: u32 },
}

impl Claim {
    /// What the claim is about, as messages name it.
    fn name(&self) -> &str {
        match self {
            Claim::Input { name, .. } | Claim::Global { name, .. } | Claim::Unreached { name, .. } => name,
            Claim::Field { .. } => "a field",
            Claim::Any => "anything",
        }
    }
}

/// Checks `evidence` for `claim` against the images' code: every address valid, and
/// one that bears on the claim (Claim's cases).
pub fn check(codes: &[Code], claim: &Claim, evidence: &[u32]) -> Result<(), String> {
    if evidence.is_empty() {
        return Err("no evidence".into());
    }
    let code_of = |va: u32| codes.iter().find(|c| c.contains(va));
    let invalid: Vec<String> = evidence
        .iter()
        .filter(|va| !code_of(**va).is_some_and(|c| c.functions_at(**va).next().is_some() || c.slots.contains_key(va)))
        .map(|va| format!("{va:#010x}"))
        .collect();
    if !invalid.is_empty() {
        return Err(format!(
            "{} {} no instruction's start in a function of the images, nor a data slot that holds a function's address",
            invalid.join(", "),
            if invalid.len() == 1 { "is" } else { "are" }
        ));
    }
    let bears = |va: u32| -> bool {
        let c = code_of(va).unwrap();
        let mut fs = c.functions_at(va);
        let has = |list: Option<&Vec<u32>>, f: &dyn Fn(u32) -> bool| list.is_some_and(|l| l.iter().any(|v| f(*v)));
        match claim {
            Claim::Input { entry: f, .. } | Claim::Unreached { entry: f, .. } => {
                let offsets = c.vtable_offsets(*f);
                c.slots.get(&va) == Some(f) || fs.any(|g| g == *f || c.calls(g, *f, &offsets) || c.takers.get(f).is_some_and(|s| s.contains(&g)))
            }
            Claim::Global { at, size, offset, within, .. } => fs.any(|g| {
                let displaced = |d: u32| c.displacements.get(&g).is_some_and(|l| l.binary_search(&d).is_ok());
                has(c.absolute.get(&g), &|v| *at <= v && v < at + size)
                    || *offset != 0 && displaced(*offset)
                    || within.iter().any(|w| displaced(at + offset - w))
            }),
            Claim::Field { offsets, places } => fs.any(|g| {
                c.displacements.get(&g).is_some_and(|l| offsets.iter().any(|o| l.binary_search(o).is_ok()))
                    || has(c.absolute.get(&g), &|v| places.iter().any(|p| p.holds(v)))
            }),
            Claim::Any => true,
        }
    };
    let open = match claim {
        Claim::Field { offsets, places } => offsets.is_empty() && places.is_empty(),
        Claim::Any => true,
        _ => false,
    };
    if let Claim::Unreached { name, entry } = claim {
        let c = code_of(*entry).ok_or_else(|| format!("{name} ({entry:#010x}) is in no image"))?;
        let cited: BTreeSet<u32> = evidence.iter().copied().collect();
        let mut missing: Vec<String> = c
            .sites
            .get(entry)
            .into_iter()
            .flatten()
            .filter(|va| !cited.contains(va))
            .map(|va| format!("{va:#010x} (in {})", c.functions_at(*va).map(|g| format!("{g:#010x}")).collect::<Vec<_>>().join(", ")))
            .collect();
        missing.extend(c.held.get(entry).into_iter().flatten().filter(|va| !cited.contains(va)).map(|va| format!("{va:#010x} (a slot that holds it)")));
        if !missing.is_empty() {
            return Err(format!("the evidence leaves out ways into {name} ({entry:#010x}) that the call graph has: {}", missing.join(", ")));
        }
    }
    if open || evidence.iter().any(|va| bears(*va)) {
        return Ok(());
    }
    Err(match claim {
        Claim::Input { name, entry } | Claim::Unreached { name, entry } => {
            format!("no address is in {name} ({entry:#010x}) itself, in a function that calls it (or through a vtable that holds it) or takes its address, or a slot that holds it")
        }
        Claim::Global { name, at, size, offset, .. } => {
            let through = if *offset != 0 { format!(", a displacement of {offset:#x} from a register") } else { String::new() };
            format!("no address is in a function with an operand in {name}'s bytes ({at:#010x} to {:#010x}){through} or its offset in a static object that holds it", at + size - 1)
        }
        Claim::Field { offsets, .. } => {
            let offsets: Vec<String> = offsets.iter().map(|o| format!("{o:#x}")).collect();
            format!("no address is in a function with a displacement of the field's offset ({}) or an operand at its static place", offsets.join(" or "))
        }
        Claim::Any => unreachable!(),
    })
}

/// The kinds whose parameter keeps the tester from values that the input's type
/// allows, which make a claim about the game: the values (`one-of`, `only-of`), the
/// range (`span`, the jgl coordinates', extents', colours', keys' and sizes'
/// `<kind>:lo,hi`) or the count (`enum`, `records`) the game gives. A table of
/// them is one too. The kinds without a parameter (`bool`, `player-id`, `map-x`)
/// are the kinds' own ranges, which kinds.rs and limits.toml's `kind:` entries
/// give.
pub const NARROWING: [&str; 11] = ["only-of", "one-of", "span", "enum", "records", "jgl-x", "jgl-y", "jgl-extent", "jgl-colour", "jgl-key", "jgl-create-size"];

/// Whether the kind `text` (overrides.toml's, without a register) narrows.
pub fn narrowing(text: &str) -> bool {
    let (base, param) = text.split_once(':').unwrap_or((text, ""));
    if base == "table" {
        return param.split_once(':').is_some_and(|(_, entry)| narrowing(entry));
    }
    !param.is_empty() && NARROWING.contains(&base)
}

/// An override's inputs by the record's names, with their kinds: a register
/// argument by its register, a stack argument by its first dword (`s0`; a double
/// takes two), a global as `g:<global>` and a thread field as `t:<offset>`.
pub fn inputs(ov: &Override) -> Vec<(String, String)> {
    let mut out = Vec::new();
    let mut slot = 0;
    for a in &ov.args {
        match a.rsplit_once('=') {
            Some((reg, kind)) => out.push((reg.to_owned(), kind.to_owned())),
            None => {
                out.push((format!("s{slot}"), a.clone()));
                slot += if a.split(':').next() == Some("double") { 2 } else { 1 };
            }
        }
    }
    out.extend(ov.globals.iter().map(|(g, k)| (format!("g:{g}"), k.clone())));
    out.extend(ov.thread.iter().map(|(off, k)| (format!("t:{off:#x}"), k.clone())));
    out
}

/// The part of a reason that rests on a sample, if any: a clause (between `;`,
/// parentheses and sentences) that names the record of real games, the sessions,
/// the replay or the install's files and does not call them a sample. A reason may
/// say what a sample holds, as long as it says that it is one and the code carries
/// the claim.
pub fn sample_clause(why: &str) -> Option<&str> {
    sample_clause_but(why, |_| false)
}

/// sample_clause for unrecorded.toml's reasons, whose subject is what the sessions
/// do not play: a clause that says only that (`no session plays a network game`,
/// `the sessions never load a scenario`) is no sample, but one that rests a claim
/// on the record or the install still is.
pub fn sample_clause_beyond_absence(why: &str) -> Option<&str> {
    static ABSENCE: OnceLock<Regex> = OnceLock::new();
    let absence = ABSENCE.get_or_init(|| {
        Regex::new(concat!(
            r"(?i-u)^\s*(but |and |so |as |since |while |which )?(no (golden )?session (of the golden master )?(plays|reaches|loads|starts|opens|runs|enters|ends|makes|uses|has|sets|chooses|takes)\b",
            r"|(the|golden master's|its) sessions? (do not|don't|never|play no|reach no|load no|have no)\b)"
        ))
        .unwrap()
    });
    sample_clause_but(why, |c| absence.is_match(c) && !c.to_lowercase().contains("record"))
}

fn sample_clause_but(why: &str, allowed: impl Fn(&str) -> bool) -> Option<&str> {
    static SAMPLES: OnceLock<Regex> = OnceLock::new();
    let samples = SAMPLES.get_or_init(|| {
        Regex::new(concat!(
            r"(?i-u)\b(record of real games|real games|recorded (games?|sessions?|values?|callers?)|ranges\.bin",
            r"|the record (has|holds|gives|passes)|(the|golden master's|its|their) sessions?\b|no session\b|the replay|install's|the install\b)"
        ))
        .unwrap()
    });
    why.split([';', '(', ')'])
        .flat_map(|c| c.split(". "))
        .find(|c| samples.is_match(c) && !c.to_lowercase().contains("sample") && !allowed(c))
        .map(str::trim)
}

/// The layouts that the record of real games gives (ranges.bin): each base's kind
/// (`r` a static object, `e` an array in its parent, `h` an object elsewhere),
/// parent, address, offset in its parent and its arrays' (stride, count), and its
/// fields' offsets and sizes.
#[derive(Default)]
pub struct Layouts {
    bases: BTreeMap<String, BaseLayout>,
}

#[derive(Default)]
struct BaseLayout {
    kind: u8,
    parent: String,
    addr: u32,
    size: u32,
    offset: u32,
    dims: Vec<(u32, u32)>,
    fields: BTreeMap<String, (u32, u32)>,
}

impl Layouts {
    /// From the record's text (ranges::record_text): its `base` and `field` lines.
    pub fn parse(text: &str) -> Layouts {
        let mut out = Layouts::default();
        let mut base = None;
        for line in text.lines() {
            let f: Vec<&str> = line.split('\t').collect();
            let int = |s: &str| s.parse::<i64>().unwrap_or(0) as u32;
            match f.as_slice() {
                ["base", key, kind, parent, addr, size, offset, _, dims] => {
                    let dims = dims
                        .split(',')
                        .filter_map(|d| d.split_once(':'))
                        .map(|(s, c)| (int(s), int(c)))
                        .collect();
                    let b = BaseLayout { kind: kind.as_bytes()[0], parent: (*parent).to_owned(), addr: int(addr), size: int(size), offset: int(offset), dims, ..BaseLayout::default() };
                    out.bases.insert((*key).to_owned(), b);
                    base = Some((*key).to_owned());
                }
                ["field", name, _, size, offset, ..] => {
                    if let Some(b) = base.as_ref().and_then(|b| out.bases.get_mut(b)) {
                        b.fields.insert((*name).to_owned(), (int(offset), int(size)));
                    }
                }
                _ => {}
            }
        }
        out
    }

    /// The static objects' starts and sizes.
    fn statics(&self) -> impl Iterator<Item = (u32, u32)> + '_ {
        self.bases.values().filter(|b| b.kind == b'r' && b.addr != 0).map(|b| (b.addr, b.size))
    }

    /// The static place of a base's start and its arrays, None for an object
    /// elsewhere.
    fn place(&self, base: &str) -> Option<(u32, Vec<(u32, u32)>)> {
        let b = self.bases.get(base)?;
        match b.kind {
            b'r' if b.addr != 0 => Some((b.addr, Vec::new())),
            b'e' => {
                let (start, mut dims) = self.place(&b.parent)?;
                dims.extend(b.dims.iter().copied());
                Some((start + b.offset, dims))
            }
            _ => None,
        }
    }

    /// The claim about `field` of `base`: its offsets from the starts of the parts
    /// its path goes through (`map.width`: from the record's and from `map`'s,
    /// which starts at its lowest field), and its static place. None where the
    /// record has no layout of it.
    pub fn claim(&self, base: &str, field: &str) -> Option<Claim> {
        let b = self.bases.get(base)?;
        let &(offset, size) = b.fields.get(field)?;
        let mut offsets = vec![offset];
        for (k, _) in field.match_indices(['.', '[']) {
            let part = &field[..k];
            let inside = |name: &str| name.strip_prefix(part).is_some_and(|rest| rest.starts_with(['.', '[']));
            if let Some(start) = b.fields.iter().filter(|(n, _)| inside(n)).map(|(_, (o, _))| *o).min() {
                offsets.push(offset - start);
            }
        }
        offsets.retain(|o| *o != 0);
        offsets.sort_unstable();
        offsets.dedup();
        let places = self.place(base).map(|(start, dims)| Place { start: start + offset, dims, size: size.max(1) }).into_iter().collect();
        Some(Claim::Field { offsets, places })
    }
}

/// One module's overrides.toml, as the check reads it.
pub struct ModuleTable<'a> {
    /// Its index in module.rs's MODULES.
    pub module: usize,
    /// The path as messages and the baseline name it (`civ3/overrides.toml`).
    pub label: &'a str,
    pub overrides: &'a Overrides,
    /// [globals]: name -> (address, size).
    pub globals: &'a OrdMap<String, (i64, i64)>,
}

/// The tables the check reads.
pub struct Tables<'a> {
    /// limits.toml as parsed, and as messages and the baseline name it.
    pub limits: &'a toml::Table,
    pub limits_label: &'a str,
    pub modules: Vec<ModuleTable<'a>>,
    /// evidence-baseline.txt's text.
    pub baseline: &'a str,
    pub layouts: &'a Layouts,
    /// unrecorded.toml as parsed, and as messages and the baseline name it.
    pub unrecorded: &'a toml::Table,
    pub unrecorded_label: &'a str,
    /// The functions the record of real games has values of.
    pub recorded: &'a BTreeSet<(usize, u32)>,
    /// reached.toml's marks, and as messages name it.
    pub reached: &'a BTreeMap<String, crate::reached::Mark>,
    pub reached_label: &'a str,
}

/// The kind of unrecorded.toml's claims in the baseline.
const UNREACHED: &str = "unreached";

/// What the check found: its errors, the baseline's lines that no longer hold
/// (which `--prune` drops), and for limits.toml and each overrides.toml the claims
/// with checked evidence and those the baseline keeps.
#[derive(Default, Debug)]
pub struct Outcome {
    pub errors: Vec<String>,
    pub stale: BTreeSet<String>,
    pub counts: BTreeMap<String, (usize, usize)>,
    /// The fields whose evidence only has to be valid, as the record has no layout
    /// of them.
    pub unlaid: Vec<String>,
}

/// A limit's values, as the baseline keeps them: `lo=<lo> hi=<hi>`, with ` even`,
/// `mask=<mask>` or `values=<v>,...`.
fn limit_text(t: &toml::Table) -> String {
    let int = |k: &str| t.get(k).and_then(toml::Value::as_integer);
    if let Some(m) = int("mask") {
        return format!("mask={m:#x}");
    }
    if let Some(vs) = t.get("values").and_then(toml::Value::as_array) {
        let vs: Vec<String> = vs.iter().map(|v| v.as_integer().map_or_else(|| "?".into(), |n| n.to_string())).collect();
        return format!("values={}", vs.join(","));
    }
    let even = if t.get("even").and_then(toml::Value::as_bool) == Some(true) { " even" } else { "" };
    format!("lo={} hi={}{even}", int("lo").unwrap_or(0), int("hi").unwrap_or(0))
}

fn addresses(v: &toml::Value) -> Option<Vec<u32>> {
    v.as_array().filter(|a| !a.is_empty())?.iter().map(|x| x.as_integer().filter(|n| 0 < *n && *n < 1 << 32).map(|n| n as u32)).collect()
}

/// The global `text` (`<global>` or `<global>+<offset>`) of the modules' [globals],
/// with the static objects that hold it: other globals, and the record's static
/// bases.
fn global_claim(modules: &[ModuleTable], layouts: &Layouts, text: &str) -> Option<Claim> {
    let (name, offset) = match text.split_once('+') {
        Some((g, off)) => (g, overrides::parse_int(off)?),
        None => (text, 0),
    };
    modules.iter().find_map(|m| {
        let &(at, size) = m.globals.get(&name.to_owned())?;
        let mut within: Vec<u32> = m.globals.values().filter(|(a, s)| *a < at && at < a + s).map(|(a, _)| *a as u32).collect();
        within.extend(layouts.statics().filter(|(a, s)| *a < at as u32 && (at as u32) < a + s).map(|(a, _)| a));
        Some(Claim::Global { name: name.to_owned(), at: at as u32, size: size as u32, offset: offset as u32, within })
    })
}

/// Checks the tables' claims: each limit, and each narrowed input of a function the
/// modules' overrides.toml list, has evidence that holds, or the baseline keeps it
/// as it is; a limit's reason rests on no sample; the baseline names only claims
/// without evidence, as they are.
pub fn check_tables(codes: &[Code], t: &Tables) -> Outcome {
    let mut out = Outcome::default();
    // The baseline's claims: (file, key) -> (values, its line).
    let mut kept: BTreeMap<(String, String), (String, String)> = BTreeMap::new();
    for line in t.baseline.lines().filter(|l| !l.trim().is_empty() && !l.starts_with('#')) {
        let f: Vec<&str> = line.split('\t').collect();
        let [file, key, values] = f.as_slice() else {
            out.errors.push(format!("evidence-baseline.txt: {line:?} is not <file>\\t<claim>\\t<values>"));
            continue;
        };
        if kept.insert(((*file).to_owned(), (*key).to_owned()), ((*values).to_owned(), line.to_owned())).is_some() {
            out.errors.push(format!("evidence-baseline.txt: {file} {key} is there twice"));
            out.stale.insert(line.to_owned());
        }
    }
    let mut seen: BTreeSet<(String, String)> = BTreeSet::new();
    // One claim: `evidence` checked if given, else the baseline's line of it.
    let mut judge = |out: &mut Outcome, file: &str, key: &str, values: &str, claim: Option<Claim>, evidence: Option<Vec<u32>>| {
        let id = (file.to_owned(), key.to_owned());
        seen.insert(id.clone());
        let line = kept.get(&id);
        let counts = out.counts.entry(file.to_owned()).or_default();
        match (evidence, line) {
            (Some(ev), line) => {
                counts.0 += 1;
                if let Some((_, l)) = line {
                    out.errors.push(format!("{file}: [{key}] has evidence now: drop its line of evidence-baseline.txt (--prune)"));
                    out.stale.insert(l.clone());
                }
                match claim {
                    None => out.errors.push(format!("{file}: [{key}] names no function, global or field of the tables")),
                    Some(c) => {
                        if let Err(e) = check(codes, &c, &ev) {
                            out.errors.push(format!("{file}: [{key}]'s evidence: {e}"));
                        }
                    }
                }
            }
            (None, Some((v, _))) if v == values => counts.1 += 1,
            (None, Some((v, l))) => {
                out.errors.push(format!("{file}: [{key}] is {values} now, {v} in evidence-baseline.txt: a changed claim needs its evidence (drop the line, --prune)"));
                out.stale.insert(l.clone());
            }
            (None, None) => out.errors.push(format!("{file}: [{key}] ({values}) has no evidence: the addresses of the game's code that bound it")),
        }
    };
    let file = t.limits_label;
    for (key, entry) in t.limits {
        let Some(e) = entry.as_table() else { continue };
        if let Some(why) = e.get("why").and_then(toml::Value::as_str)
            && let Some(clause) = sample_clause(why)
        {
            out.errors.push(format!("{file}: [{key}]'s why rests on a sample, not on the game's code: {clause:?}"));
        }
        let evidence = match e.get("evidence") {
            None => None,
            Some(v) => match addresses(v) {
                Some(a) => Some(a),
                None => {
                    out.errors.push(format!("{file}: [{key}]'s evidence is not a list of addresses"));
                    continue;
                }
            },
        };
        let claim = if key.starts_with("kind:") {
            Some(Claim::Any)
        } else if let Some(g) = key.strip_prefix("input:g:").or_else(|| key.strip_prefix("g:")) {
            global_claim(&t.modules, t.layouts, g)
        } else if let Some((base, field)) = key.split_once('|') {
            let c = t.layouts.claim(base, field);
            if c.is_none() && evidence.is_some() {
                out.unlaid.push(key.clone());
            }
            Some(c.unwrap_or(Claim::Field { offsets: Vec::new(), places: Vec::new() }))
        } else {
            key.split_once(':')
                .and_then(|(f, _)| t.modules.iter().find_map(|m| m.overrides.values().find(|ov| ov.name == f)))
                .map(|ov| Claim::Input { name: ov.name.clone(), entry: ov.entry })
        };
        judge(&mut out, file, key, &limit_text(e), claim, evidence);
    }
    for m in &t.modules {
        for ov in m.overrides.values() {
            let names = inputs(ov);
            for (input, _) in &ov.evidence {
                if !names.iter().any(|(n, k)| n == input && narrowing(k)) {
                    out.errors.push(format!("{}: [{}] has evidence of {input}, which is no input it narrows", m.label, ov.name));
                }
            }
            for (input, kind) in names.iter().filter(|(_, k)| narrowing(k)) {
                let claim = match input.strip_prefix("g:") {
                    Some(g) => global_claim(std::slice::from_ref(m), t.layouts, g),
                    None => Some(Claim::Input { name: ov.name.clone(), entry: ov.entry }),
                };
                let evidence = ov.evidence.iter().find(|(n, _)| n == input).map(|(_, a)| a.clone());
                judge(&mut out, m.label, &format!("{}:{input}", ov.name), kind, claim, evidence);
            }
        }
    }
    // unrecorded.toml's functions, with those the baseline keeps without an entry:
    // each is hand-written and has no values in the record, else the entry or line
    // goes (the baseline's, below).
    let file = t.unrecorded_label;
    let mut named: BTreeSet<&String> = t.unrecorded.keys().collect();
    named.extend(kept.keys().filter(|(f, _)| f == file).map(|(_, k)| k));
    for name in named {
        let entry = t.unrecorded.get(name);
        let found = t.modules.iter().find_map(|m| m.overrides.values().find(|ov| ov.name == *name && !ov.recompiled).map(|ov| (m.module, ov)));
        let Some((module, ov)) = found else {
            if entry.is_some() {
                out.errors.push(format!("{file}: [{name}] is no hand-written function of overrides.toml: drop the entry"));
            }
            continue;
        };
        if t.recorded.contains(&(module, ov.entry)) {
            if entry.is_some() {
                out.errors.push(format!("{file}: [{name}] has values in the record of real games now, so a session calls it: drop the entry"));
            }
            continue;
        }
        let claim = Some(Claim::Unreached { name: name.clone(), entry: ov.entry });
        let Some(e) = entry else {
            judge(&mut out, file, name, UNREACHED, claim, None);
            continue;
        };
        let Some(e) = e.as_table() else {
            out.errors.push(format!("{file}: {name} is not a table"));
            continue;
        };
        if let Some(k) = e.keys().find(|k| !matches!(k.as_str(), "why" | "evidence")) {
            out.errors.push(format!("{file}: [{name}] has {k}: an entry has only why and evidence"));
        }
        match e.get("why").and_then(toml::Value::as_str).filter(|w| !w.trim().is_empty()) {
            None => out.errors.push(format!("{file}: [{name}] has no why: the state of the game its callers need that the sessions do not play")),
            Some(why) => {
                if let Some(clause) = sample_clause_beyond_absence(why) {
                    out.errors.push(format!("{file}: [{name}]'s why rests on a sample, not on the game's code: {clause:?}"));
                }
            }
        }
        let evidence = match e.get("evidence") {
            None => None,
            Some(v) => match addresses(v) {
                Some(a) => Some(a),
                None => {
                    out.errors.push(format!("{file}: [{name}]'s evidence is not a list of addresses"));
                    continue;
                }
            },
        };
        judge(&mut out, file, name, UNREACHED, claim, evidence);
    }
    check_marks(codes, t, &mut out);
    for ((file, key), (_, line)) in &kept {
        if !seen.contains(&(file.clone(), key.clone())) {
            out.errors.push(format!("evidence-baseline.txt: {file} has no claim {key}: drop the line (--prune)"));
            out.stale.insert(line.clone());
        }
    }
    out
}

/// The claim of a key of limits.toml's forms that a mark names: `<function>:<input>`
/// (an input of the function, or with `g:<global>` the global's bytes), `g:<global>`
/// or `<base>|<field>`. A field the record has no layout of is any valid address's.
fn mark_claim(t: &Tables, key: &str) -> Option<Claim> {
    if let Some(g) = key.strip_prefix("g:") {
        return global_claim(&t.modules, t.layouts, g);
    }
    if let Some((base, field)) = key.split_once('|') {
        return Some(t.layouts.claim(base, field).unwrap_or(Claim::Field { offsets: Vec::new(), places: Vec::new() }));
    }
    let (f, input) = key.split_once(':')?;
    if let Some(g) = input.strip_prefix("g:") {
        return global_claim(&t.modules, t.layouts, g);
    }
    t.modules.iter().find_map(|m| m.overrides.values().find(|ov| ov.name == f)).map(|ov| Claim::Input { name: ov.name.clone(), entry: ov.entry })
}

/// Checks reached.toml's marks: each has evidence that bears on what it is about (a
/// kind's, any valid address), and a why that rests on no sample. A mark exists
/// because the record lacks its values, so its why may say what the record
/// holds, as a sample: the claim that the game reaches them is the evidence's.
fn check_marks(codes: &[Code], t: &Tables, out: &mut Outcome) {
    let file = t.reached_label;
    for (key, m) in t.reached {
        out.counts.entry(file.to_owned()).or_default().0 += 1;
        if let Some(clause) = sample_clause(&m.why) {
            out.errors.push(format!("{file}: [{key}]'s why rests on a sample, not on the game's code: {clause:?}"));
        }
        if let Some((f, input)) = m.arg()
            && let Some(ov) = t.modules.iter().find_map(|md| md.overrides.values().find(|ov| ov.name == f))
            && !inputs(ov).iter().any(|(n, _)| n == input)
        {
            out.errors.push(format!("{file}: [{key}] names an input that {f} does not have in its overrides.toml"));
        }
        let about: Vec<&str> = match m.form {
            crate::reached::Form::Placed => m.about.iter().map(String::as_str).collect(),
            crate::reached::Form::Kind => Vec::new(),
            _ => vec![key.as_str()],
        };
        if about.is_empty()
            && let Err(e) = check(codes, &Claim::Any, &m.evidence)
        {
            out.errors.push(format!("{file}: [{key}]'s evidence: {e}"));
        }
        for a in about {
            if a.split_once('|').is_some_and(|(b, f)| t.layouts.claim(b, f).is_none()) {
                out.unlaid.push(format!("{key} ({a})"));
            }
            let claims: Vec<Claim> = match a.strip_prefix("kind:") {
                Some(kind) => kind_claims(t, kind),
                None => mark_claim(t, a).into_iter().collect(),
            };
            if claims.is_empty() {
                out.errors.push(format!("{file}: [{key}]'s {a} names no function, global, field or kind of the tables"));
                continue;
            }
            // A kind's inputs are its functions': one that the evidence bears on is enough.
            let failed: Vec<String> = claims.iter().filter_map(|c| check(codes, c, &m.evidence).err()).collect();
            if failed.len() == claims.len() {
                let of = if a == key { String::new() } else { format!(" of {a}") };
                let e = match failed.as_slice() {
                    [one] => one.clone(),
                    _ => format!("no address bears on an input of the kind ({})", claims.iter().map(Claim::name).collect::<Vec<_>>().join(", ")),
                };
                out.errors.push(format!("{file}: [{key}]'s evidence{of}: {e}"));
            }
        }
    }
}

/// The functions with an input of the kind `kind` (its base, `sink-host`), as
/// claims of their inputs.
fn kind_claims(t: &Tables, kind: &str) -> Vec<Claim> {
    let mut out = Vec::new();
    for m in &t.modules {
        for ov in m.overrides.values() {
            if inputs(ov).iter().any(|(_, k)| k.split(':').next() == Some(kind) || k.strip_prefix("table:").is_some_and(|r| r.split(':').nth(1) == Some(kind))) {
                out.push(Claim::Input { name: ov.name.clone(), entry: ov.entry });
            }
        }
    }
    out
}

/// The baseline's text without its `stale` lines.
pub fn pruned(baseline: &str, stale: &BTreeSet<String>) -> String {
    let mut out = String::new();
    for line in baseline.lines().filter(|l| !stale.contains(*l)) {
        out.push_str(line);
        out.push('\n');
    }
    out
}

pub fn baseline_path() -> String {
    path_str(&data_dir().join("evidence-baseline.txt"))
}

/// The modules' code, for `check_repo`: each program with the strays of its
/// overrides.toml.
pub fn code_of(prog: &Program, module: &crate::module::Module) -> Res<Code> {
    let path = module.overrides();
    let mut strays: FxSet<u32> = FxSet::default();
    if std::path::Path::new(&path).exists() {
        strays.extend(overrides::load(&path)?.values().flat_map(|ov| ov.strays.iter().map(|s| *s as u32)));
        strays.extend(overrides::load_strays(&path)?.values().flatten().map(|s| *s as u32));
    }
    Ok(Code::new(prog, &strays))
}

/// The check of the repository's tables: limits.toml, civ3/ and jgl/overrides.toml,
/// reached.toml, the baseline and the record's layouts.
pub fn check_repo(codes: &[Code]) -> Res<Outcome> {
    let limits_path = path_str(&data_dir().join("limits.toml"));
    let limits = overrides::parse_table(&read_text(&limits_path)?).map_err(|e| crate::util::RecompileError(format!("{limits_path}: {e}")))?;
    let mut tables = Vec::new();
    for (k, m) in crate::module::MODULES.iter().enumerate() {
        let path = m.overrides();
        if std::path::Path::new(&path).exists() {
            let table = overrides::read(&path)?;
            tables.push((k, format!("{}/overrides.toml", m.folder), overrides::load_table(&path, &table)?, overrides::globals_of(&path, &table)?));
        }
    }
    let baseline = read_text(&baseline_path())?;
    let record = read_file(&path_str(&data_dir().join("ranges.bin")))?;
    let layouts = Layouts::parse(&crate::ranges::record_text(&record)?);
    let recorded = crate::ranges::functions_of(&record)?;
    let unrecorded_path = unrecorded_path();
    let unrecorded = overrides::parse_table(&read_text(&unrecorded_path)?).map_err(|e| crate::util::RecompileError(format!("{unrecorded_path}: {e}")))?;
    let reached = crate::reached::load()?;
    let t = Tables {
        limits: &limits,
        limits_label: "tools/tester/data/limits.toml",
        modules: tables.iter().map(|(module, label, overrides, globals)| ModuleTable { module: *module, label, overrides, globals }).collect(),
        baseline: &baseline,
        layouts: &layouts,
        unrecorded: &unrecorded,
        unrecorded_label: UNRECORDED_LABEL,
        recorded: &recorded,
        reached: &reached,
        reached_label: "tools/tester/data/reached.toml",
    };
    Ok(check_tables(codes, &t))
}

/// unrecorded.toml, the reviewed table of the hand-written functions that no
/// session calls (#392): its path, and its name in messages and the baseline.
pub fn unrecorded_path() -> String {
    path_str(&data_dir().join("unrecorded.toml"))
}
pub const UNRECORDED_LABEL: &str = "tools/tester/data/unrecorded.toml";

/// The functions that unrecorded.toml explains: its entries, and the baseline's
/// lines of it.
pub fn unrecorded_names() -> Res<BTreeSet<String>> {
    let path = unrecorded_path();
    let table = overrides::parse_table(&read_text(&path)?).map_err(|e| crate::util::RecompileError(format!("{path}: {e}")))?;
    let mut out: BTreeSet<String> = table.keys().cloned().collect();
    for line in read_text(&baseline_path())?.lines() {
        if let Some(rest) = line.strip_prefix(UNRECORDED_LABEL).and_then(|r| r.strip_prefix('\t')) {
            out.extend(rest.split('\t').next().map(str::to_owned));
        }
    }
    Ok(out)
}

/// The counts as `recomp evidence` prints them.
pub fn summary(o: &Outcome) -> String {
    let mut lines: Vec<String> = o
        .counts
        .iter()
        .map(|(file, (checked, kept))| format!("{file}: {checked} claims with checked evidence, {kept} in the baseline"))
        .collect();
    if !o.unlaid.is_empty() {
        lines.push(format!("{} fields without a layout in the record, whose evidence only has to be valid: {}", o.unlaid.len(), o.unlaid.join(", ")));
    }
    lines.join("\n")
}

/// `recomp evidence <exe> <jgl> [--prune]`.
pub fn main(argv: &[String]) -> i32 {
    let prune = argv.iter().any(|a| a == "--prune");
    let images: Vec<&String> = argv.iter().filter(|a| *a != "--prune").collect();
    let run = || -> Res<Outcome> {
        if images.len() != crate::module::MODULES.len() {
            bail!("usage: recomp evidence <Civ3Conquests.exe> <jgl.dll> [--prune]");
        }
        let mut codes = Vec::new();
        for path in &images {
            let module = crate::module::Module::of(path)?;
            let img = crate::pe::Image::load(path)?;
            let meta = crate::metadata::metadata_for(&img)?;
            let mut prog = Program::new(img, &meta)?;
            prog.discover()?;
            codes.push(code_of(&prog, module)?);
        }
        let o = check_repo(&codes)?;
        if !prune || o.stale.is_empty() {
            return Ok(o);
        }
        let path = baseline_path();
        let text = read_text(&path)?;
        std::fs::write(&path, pruned(&text, &o.stale)).map_err(|e| crate::util::os_error(&e, &path))?;
        println!("dropped {} lines of {path}", o.stale.len());
        check_repo(&codes)
    };
    let o = match run() {
        Ok(o) => o,
        Err(e) => {
            eprintln!("error: {e}");
            return 1;
        }
    };
    println!("{}", summary(&o));
    for e in &o.errors {
        eprintln!("error: {e}");
    }
    i32::from(!o.errors.is_empty())
}
