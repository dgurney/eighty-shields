//! civ3/overrides.toml and the tester's own (overrides.py): the hand-written
//! functions and the recompiled ones they call, by name, with the function's
//! entry and what the overrides suite needs to call it.
//!
//! An entry with `recompiled = true` is a recompiled function that hand-written
//! code calls. A function that never returns (`noreturn = true`), hand-written
//! or recompiled, ends what counts as the code of the functions that call it.
//! Each hand-written function has a `level`, how far it is from a transcription
//! of the original. [globals] names game globals, with their address (and the
//! size of a table, for the tester), and [imports] names the Win32 functions
//! that hand-written code calls through the import table, by DLL. [strays] is
//! the report's.

use crate::kept::Kept;
use crate::registers;
use civ3_gen::program::{Function, Image, Kind, Program};
use civ3_gen::toml::{self, Table, Value};
use civ3_gen::util::{OrdMap, py_repr};
use iced_x86::{FlowControl as F, OpKind};
use std::collections::{HashMap, HashSet};
use std::fmt::Write as _;
use std::path::{Path, PathBuf};

/// Results visible to the caller besides esp and the callee-saved registers:
/// eax, a bool in al, a word in ax, none, edx:eax for 64-bit results, or the
/// x87 stack's top.
pub const RETURNS: [&str; 6] = ["eax", "al", "ax", "none", "edx:eax", "st0"];
/// The x87 precision controls the tester's states can start with, in bits.
pub const PRECISIONS: [i64; 3] = [24, 53, 64];
/// Tables of overrides.toml that are not functions.
pub const RESERVED: [&str; 3] = ["globals", "imports", "strays"];
/// The tester's dedicated tests, which test an override with `test = "<name>"`
/// instead of states made from its args.
pub const TESTS: [&str; 5] = ["dcl", "flc", "heap", "pcx", "text"];
/// How far a hand-written function has got: it keeps the original's frame,
/// scratch registers and return addresses; it keeps only what is known to be
/// read; or it has a C++ signature that hand-written callers call directly.
pub const LEVELS: [&str; 3] = ["faithful", "readable", "native"];

/// (offset from the entry esp, length).
pub type Ranges = Vec<(i64, i64)>;

#[derive(Clone, Debug)]
pub struct Override {
    pub name: String,
    pub entry: u32,
    /// The tester's argument kinds.
    pub args: Vec<String>,
    pub returns: String,
    /// Called by hand-written code, not hand-written.
    pub recompiled: bool,
    /// The named globals the tester sets in its states, with their kinds, in
    /// the order overrides.toml lists them; a global can be
    /// `<global>+<offset>`, a dword in it (global_field).
    pub globals: Vec<(String, String)>,
    /// Fields of the C runtime's per-thread data block that the tester sets,
    /// by byte offset, with their kinds.
    pub thread: Vec<(i64, String)>,
    /// Whether the tester compares the frame the function leaves below its
    /// esp, but for return addresses (civ3::push in override.h).
    pub frame: bool,
    /// Without the frame: the bytes of it that the function keeps, and the
    /// parts of ecx and edx it keeps, which the tester compares (kept.toml
    /// lists what later code reads).
    pub keeps_frame: Ranges,
    pub keeps_registers: Vec<String>,
    /// The x87 precision controls the tester's states start with, a test each.
    pub precision: Vec<i64>,
    /// A function that never returns to its caller.
    pub noreturn: bool,
    /// The tester's dedicated test of it (TESTS), or "" for states of its args.
    pub test: String,
    /// Its level (LEVELS), or "" for a recompiled function.
    pub level: String,
    /// An entry of a library that is dropped rather than rewritten: it does
    /// what the original does on Windows without the library's work, which the
    /// tester does not compare.
    pub dropped: bool,
    /// The places in it that the scan for code pointers takes for entries of
    /// their own from data that holds no pointer.
    pub strays: Vec<i64>,
    /// A cdecl function whose stack arguments no caller reads after it returns,
    /// so that the tester does not compare what the original leaves in them.
    pub dead_args: bool,
    /// Immediates of the function's own code that are numbers, not addresses in
    /// the image's data, which the tester's copy of it keeps as they are, in
    /// the tests of whichever function calls it.
    pub constants: Vec<i64>,
    /// The tester's random states of it, where its paths are rare in them, or
    /// 0 for the suite's number.
    pub states: i64,
    /// The bytes of the tester's heap in its states, for a function that
    /// allocates more than the suite's heap holds, or 0 for that.
    pub heap: i64,
}

/// `overrides.load`'s dict: `items` in its order, with the lookup and
/// `sorted(t.items())`'s order.
pub struct Overrides {
    pub items: Vec<Override>,
    index: HashMap<u32, u32>,
    by_va: Vec<u32>,
}

impl Overrides {
    pub fn get(&self, va: u32) -> Option<&Override> {
        self.index.get(&va).map(|k| &self.items[*k as usize])
    }

    pub fn contains(&self, va: u32) -> bool {
        self.index.contains_key(&va)
    }

    /// In the entries' order.
    pub fn sorted(&self) -> impl Iterator<Item = &Override> {
        self.by_va.iter().map(|k| &self.items[*k as usize])
    }
}

/// The named globals and imports: their addresses, and for an import its IAT
/// slot's.
#[derive(Default)]
pub struct Names {
    pub globals: OrdMap<String, i64>,
    /// name -> (DLL as the image names it, IAT slot)
    pub imports: OrdMap<String, (String, i64)>,
    /// The bytes of the globals that are more than a dword (tables).
    pub sizes: OrdMap<String, i64>,
    /// The entries of the functions overrides.toml names, hand-written and
    /// recompiled: the hand-written ones compute the original's return
    /// addresses from theirs, and push the others' as the original does.
    pub entries: OrdMap<String, u32>,
}

/// civ3/overrides.toml (`TOML` in Python), under the repository's root.
pub fn game_toml(root: &Path) -> PathBuf {
    root.join("civ3").join("overrides.toml")
}

/// The test-only overrides (`TEST_TOML`).
pub fn test_toml(root: &Path) -> PathBuf {
    root.join("tools").join("recomp").join("tests").join("overrides").join("overrides.toml")
}

fn is_identifier(s: &str) -> bool {
    let b = s.as_bytes();
    !b.is_empty() && !b[0].is_ascii_digit() && b.iter().all(|c| c.is_ascii_alphanumeric() || *c == b'_')
}

fn py_str(s: &str) -> String {
    // repr(): single quotes, unless the text has them and no double ones.
    let q = if s.contains('\'') && !s.contains('"') { '"' } else { '\'' };
    let mut out = String::with_capacity(s.len() + 2);
    out.push(q);
    for c in s.chars() {
        match c {
            '\\' => out.push_str("\\\\"),
            '\n' => out.push_str("\\n"),
            '\t' => out.push_str("\\t"),
            '\r' => out.push_str("\\r"),
            c if c == q => {
                out.push('\\');
                out.push(c);
            }
            c => out.push(c),
        }
    }
    out.push(q);
    out
}

/// `{v!r}` of what tomllib reads, as the errors show it.
fn repr(v: &Value) -> String {
    match v {
        Value::Int(v) => v.to_string(),
        Value::Float(v) => py_repr(*v),
        Value::Bool(v) => (if *v { "True" } else { "False" }).to_owned(),
        Value::Str(s) => py_str(s),
        Value::Array(a) => format!("[{}]", a.iter().map(repr).collect::<Vec<_>>().join(", ")),
        Value::Table(t) => {
            format!("{{{}}}", t.items.iter().map(|(k, v)| format!("{}: {}", py_str(k), repr(v))).collect::<Vec<_>>().join(", "))
        }
    }
}

/// `int(text, 0)`.
fn py_int(text: &str) -> Option<i64> {
    let t = text.trim();
    let (negative, t) = match t.strip_prefix('-') {
        Some(d) => (true, d),
        None => (false, t.strip_prefix('+').unwrap_or(t)),
    };
    let lower = t.to_ascii_lowercase();
    let (radix, digits) = if let Some(d) = lower.strip_prefix("0x") {
        (16, d.strip_prefix('_').unwrap_or(d))
    } else if let Some(d) = lower.strip_prefix("0o") {
        (8, d.strip_prefix('_').unwrap_or(d))
    } else if let Some(d) = lower.strip_prefix("0b") {
        (2, d.strip_prefix('_').unwrap_or(d))
    } else {
        // Base 0 refuses a decimal with leading zeros, but for zero itself.
        if lower.starts_with('0') && lower.bytes().any(|c| c != b'0' && c != b'_') {
            return None;
        }
        (10, lower.as_str())
    };
    if digits.is_empty() || digits.starts_with('_') || digits.ends_with('_') || digits.contains("__") {
        return None;
    }
    let v = i64::from_str_radix(&digits.replace('_', ""), radix).ok()?;
    Some(if negative { -v } else { v })
}

struct NamedGlobal {
    address: i64,
    size: i64,
}

/// [globals]: name -> address and bytes, checked.
fn globals_of(path: &str, table: &Table) -> Result<OrdMap<String, NamedGlobal>, String> {
    let mut out = OrdMap::default();
    let Some(spec) = table.get("globals") else { return Ok(out) };
    let Value::Table(spec) = spec else { return Err(format!("{path}: [globals] is not a table")) };
    for (name, place) in &spec.items {
        let (true, Value::Table(place)) = (is_identifier(name), place) else {
            return Err(format!("{path}: global {name} is not a C identifier with a table of its address"));
        };
        let mut unknown: Vec<&str> = place.items.iter().map(|(k, _)| k.as_str()).filter(|k| !matches!(*k, "address" | "size")).collect();
        if !unknown.is_empty() {
            unknown.sort_unstable();
            return Err(format!("{path}: global {name} has unknown keys {}", unknown.join(", ")));
        }
        if place.get("address").is_none() {
            return Err(format!("{path}: global {name} has no address"));
        }
        for (key, a) in &place.items {
            if !matches!(a, Value::Int(v) if 0 < *v && *v < 1 << 32) {
                let what = if key == "size" { "a size" } else { "an address" };
                return Err(format!("{path}: global {name} has {key} = {}, not {what}", repr(a)));
            }
        }
        let int = |key: &str| place.get(key).and_then(Value::as_int);
        out.insert(name.clone(), NamedGlobal { address: int("address").unwrap(), size: int("size").unwrap_or(4) });
    }
    Ok(out)
}

/// [imports]: C++ identifier -> (DLL, exported name). Ordinary imports are
/// strings. A decorated export uses { name = "_BinkOpen@8", as = "BinkOpen" }
/// so the header keeps a valid C++ identifier while resolution still checks
/// the exact PE import.
fn imports_of(path: &str, table: &Table) -> Result<OrdMap<String, (String, String)>, String> {
    let mut out = OrdMap::default();
    let Some(spec) = table.get("imports") else { return Ok(out) };
    let Value::Table(spec) = spec else { return Err(format!("{path}: [imports] is not a table")) };
    for (dll, names) in &spec.items {
        let Value::Array(names) = names else { return Err(format!("{path}: imports from {dll} are not a list of names")) };
        for entry in names {
            let (name, alias) = match entry {
                Value::Str(s) => (s.as_str(), s.as_str()),
                Value::Table(t) if t.items.len() == 2 => match (t.get("name"), t.get("as")) {
                    (Some(Value::Str(n)), Some(Value::Str(a))) if !n.is_empty() => (n.as_str(), a.as_str()),
                    _ => return Err(format!("{path}: import from {dll} is not a name or a table of name and as")),
                },
                _ => return Err(format!("{path}: import from {dll} is not a name or a table of name and as")),
            };
            if !is_identifier(alias) {
                return Err(format!("{path}: import {dll}!{alias} is not a C identifier"));
            }
            if out.contains(&alias.to_owned()) {
                return Err(format!("{path}: import {alias} is listed twice"));
            }
            let lower = dll.to_lowercase();
            let short = lower.strip_suffix(".dll").unwrap_or(&lower);
            out.insert(alias.to_owned(), (short.to_owned(), name.to_owned()));
        }
    }
    Ok(out)
}

fn try_global_field(path: &str, name: &str, text: &str) -> Result<(String, i64), String> {
    let (g, offset) = match text.split_once('+') {
        Some((g, off)) => (g, py_int(off).unwrap_or(-1)),
        None => (text, 0),
    };
    if !is_identifier(g) || offset < 0 {
        return Err(format!("{path}: [{name}] sets {}, not a global or <global>+<offset>", py_str(text)));
    }
    Ok((g.to_owned(), offset))
}

/// A key of an override's `globals`: a global, or `<global>+<offset>`, the
/// dword at that byte offset in it (an entry of a table).
pub fn global_field(path: &str, name: &str, text: &str) -> (String, i64) {
    try_global_field(path, name, text).unwrap_or_else(|e| panic!("{e}"))
}

/// An override's `keeps`, { frame = [[offset, length], ...], registers =
/// [parts] }, checked.
fn keeps_of(path: &str, name: &str, keeps: Option<&Value>) -> Result<(Ranges, Vec<String>), String> {
    let Some(keeps) = keeps else { return Ok((Vec::new(), Vec::new())) };
    let t = match keeps {
        Value::Table(t) if t.items.iter().all(|(k, _)| k == "frame" || k == "registers") => t,
        _ => return Err(format!("{path}: [{name}] has keeps = {}, not a table of frame and registers", repr(keeps))),
    };
    let mut frame = Vec::new();
    if let Some(v) = t.get("frame") {
        let bad = || format!("{path}: [{name}] keeps frame = {}, not a list of [offset, length]", repr(v));
        for r in v.as_array().ok_or_else(bad)? {
            match r.as_array() {
                Some([Value::Int(o), Value::Int(n)]) if *n > 0 => frame.push((*o, *n)),
                _ => return Err(bad()),
            }
        }
    }
    let mut regs = Vec::new();
    if let Some(v) = t.get("registers") {
        let bad = || format!("{path}: [{name}] keeps registers = {}, not parts of ecx and edx", repr(v));
        for n in v.as_array().ok_or_else(bad)? {
            regs.push(n.as_str().ok_or_else(bad)?.to_owned());
        }
        match registers::try_parse(&regs) {
            Some(parts) if parts & !registers::ECX_EDX == 0 => {}
            _ => return Err(bad()),
        }
    }
    Ok((frame, regs))
}

/// How many of an override's args (its kinds in overrides.toml) are on the
/// stack: those not in a register or the x87 stack.
pub fn stack_args(args: &[String]) -> i64 {
    args.iter().filter(|a| !a.contains('=')).count() as i64
}

fn truthy(v: &Value) -> bool {
    match v {
        Value::Int(v) => *v != 0,
        Value::Float(v) => *v != 0.0,
        Value::Bool(v) => *v,
        Value::Str(s) => !s.is_empty(),
        Value::Array(a) => !a.is_empty(),
        Value::Table(t) => !t.items.is_empty(),
    }
}

fn flag(path: &str, name: &str, spec: &Table, key: &str) -> Result<bool, String> {
    match spec.get(key) {
        None => Ok(false),
        Some(Value::Bool(b)) => Ok(*b),
        Some(v) => Err(format!("{path}: [{name}] has {key} = {}, not true or false", repr(v))),
    }
}

/// A key's list of numbers, or `what` in the error.
fn numbers(path: &str, name: &str, spec: &Table, key: &str, what: &str) -> Result<Vec<i64>, String> {
    let Some(v) = spec.get(key) else { return Ok(Vec::new()) };
    let bad = || format!("{path}: [{name}] has {key} = {}, not a list of {what}", repr(v));
    v.as_array().ok_or_else(bad)?.iter().map(|x| x.as_int().ok_or_else(bad)).collect()
}

/// A non-negative count, 0 by default.
fn count(path: &str, name: &str, spec: &Table, key: &str, what: &str) -> Result<i64, String> {
    match spec.get(key) {
        None => Ok(0),
        Some(Value::Int(v)) if *v >= 0 => Ok(*v),
        Some(v) => Err(format!("{path}: [{name}] has {key} = {}, not {what}", repr(v))),
    }
}

/// The table's kinds, as (key, kind) in order, or None if one is no string.
fn kinds(t: &Table) -> Option<Vec<(String, String)>> {
    t.items.iter().map(|(k, v)| Some((k.clone(), v.as_str()?.to_owned()))).collect()
}

const COMMON: [&str; 2] = ["address", "recompiled"];
const WHEN_RECOMPILED: [&str; 1] = ["noreturn"];
const WHEN_DROPPED: [&str; 2] = ["dropped", "level"];
const WHEN_TESTED: [&str; 5] = ["test", "frame", "keeps", "level", "stray"];
const OTHERWISE: [&str; 15] = [
    "args", "returns", "globals", "thread", "frame", "keeps", "precision", "test", "noreturn", "level", "stray", "dead_args", "constants",
    "states", "heap",
];

fn one(path: &str, name: &str, value: &Value, globals: &OrdMap<String, NamedGlobal>, out: &Overrides) -> Result<Override, String> {
    // A name like `0066b520` would be the generated name of a function.
    let hex_name = name.len() == 8 && name.bytes().all(|c| c.is_ascii_digit() || (b'a'..=b'f').contains(&c));
    let spec = match value {
        Value::Table(t) if is_identifier(name) && !hex_name => t,
        _ => return Err(format!("{path}: [{name}] is not a C identifier with a table of keys")),
    };
    let recompiled = flag(path, name, spec, "recompiled")?;
    // A recompiled function is not called by the tester, and one that a
    // dedicated test covers gets no states of its own. The tester calls no
    // entry of a dropped library either.
    let test = spec.get("test");
    let tested = test.is_some_and(truthy);
    let dropped = flag(path, name, spec, "dropped")?;
    let allowed: &[&str] = if recompiled {
        &WHEN_RECOMPILED
    } else if dropped {
        &WHEN_DROPPED
    } else if tested {
        &WHEN_TESTED
    } else {
        &OTHERWISE
    };
    let mut unknown: Vec<&str> = spec.items.iter().map(|(k, _)| k.as_str()).filter(|k| !COMMON.contains(k) && !allowed.contains(k)).collect();
    if !unknown.is_empty() {
        unknown.sort_unstable();
        return Err(format!("{path}: [{name}] has unknown keys {}", unknown.join(", ")));
    }
    if let Some(t) = test.filter(|_| tested) {
        if !t.as_str().is_some_and(|s| TESTS.contains(&s)) {
            return Err(format!("{path}: [{name}] has test = {}, not one of {}", repr(t), TESTS.join(", ")));
        }
    }
    let level = spec.get("level");
    if !recompiled && !level.is_some_and(|l| l.as_str().is_some_and(|s| LEVELS.contains(&s))) {
        let what = level.map_or("no level".to_owned(), |l| format!("level = {}", repr(l)));
        return Err(format!("{path}: [{name}] has {what}, not one of {}", LEVELS.join(", ")));
    }
    let frame = flag(path, name, spec, "frame")?;
    let keeps = spec.get("keeps");
    let (keeps_frame, keeps_registers) = keeps_of(path, name, keeps)?;
    if keeps.is_some_and(truthy) && frame {
        return Err(format!("{path}: [{name}] keeps parts of its frame, but frame = true keeps all of it"));
    }
    let noreturn = flag(path, name, spec, "noreturn")?;
    let dead_args = flag(path, name, spec, "dead_args")?;
    let args: Vec<String> = match spec.get("args") {
        None => Vec::new(),
        Some(v) => {
            let list = v.as_array().unwrap_or_else(|| panic!("{path}: [{name}]'s args are no list"));
            list.iter().map(|a| a.as_str().unwrap_or_else(|| panic!("{path}: [{name}]'s args are no strings")).to_owned()).collect()
        }
    };
    if dead_args && stack_args(&args) == 0 {
        return Err(format!("{path}: [{name}] has dead_args, but no stack arguments"));
    }
    let returns = spec.get("returns");
    if returns.is_some_and(|r| !r.as_str().is_some_and(|s| RETURNS.contains(&s))) {
        return Err(format!("{path}: [{name}] returns {}, not one of {}", repr(returns.unwrap()), RETURNS.join(", ")));
    }
    let returns = returns.and_then(Value::as_str).unwrap_or("eax");
    let precision = match spec.get("precision") {
        None => vec![53],
        Some(v) => {
            let list = v.as_array().and_then(|a| a.iter().map(Value::as_int).collect::<Option<Vec<i64>>>());
            let good = list.as_ref().is_some_and(|l| {
                !l.is_empty() && l.iter().all(|p| PRECISIONS.contains(p)) && l.iter().enumerate().all(|(k, p)| !l[..k].contains(p))
            });
            if !good {
                return Err(format!(
                    "{path}: [{name}] has precision = {}, not a list of distinct precision controls of 24, 53, 64 bits",
                    repr(v)
                ));
            }
            list.unwrap()
        }
    };
    let sets = match spec.get("globals") {
        None => Vec::new(),
        Some(v) => v
            .as_table()
            .and_then(kinds)
            .ok_or_else(|| format!("{path}: [{name}] has globals = {}, not a table of kinds", repr(v)))?,
    };
    let fields = match spec.get("thread") {
        None => Vec::new(),
        Some(v) => v
            .as_table()
            .and_then(kinds)
            .ok_or_else(|| format!("{path}: [{name}] has thread = {}, not a table of kinds", repr(v)))?,
    };
    let mut thread = Vec::with_capacity(fields.len());
    for (off, kind) in fields {
        match py_int(&off) {
            Some(v) => thread.push((v, kind)),
            None => return Err(format!("{path}: [{name}] sets thread field {}, not a byte offset", py_str(&off))),
        }
    }
    let strays = numbers(path, name, spec, "stray", "addresses")?;
    let constants = numbers(path, name, spec, "constants", "numbers")?;
    let states = count(path, name, spec, "states", "a number of states")?;
    let heap = count(path, name, spec, "heap", "a number of bytes")?;
    let entry = match spec.get("address") {
        Some(Value::Int(v)) if 0 < *v && *v < 1 << 32 => *v as u32,
        v => return Err(format!("{path}: [{name}] has address = {}, not an address", v.map_or("None".to_owned(), repr))),
    };
    for (field, _) in &sets {
        let (g, offset) = try_global_field(path, name, field)?;
        let Some(place) = globals.get(&g) else {
            return Err(format!("{path}: [{name}] sets global {g}, which [globals] does not list"));
        };
        if offset != 0 && offset + 4 > place.size {
            return Err(format!("{path}: [{name}] sets {field}, past the end of {g}"));
        }
    }
    if let Some(other) = out.get(entry) {
        return Err(format!("{path}: [{name}] and [{}] are both {entry:08x}", other.name));
    }
    Ok(Override {
        name: name.to_owned(),
        entry,
        args,
        returns: returns.to_owned(),
        recompiled,
        globals: sets,
        thread,
        frame,
        keeps_frame,
        keeps_registers,
        precision,
        noreturn,
        test: test.and_then(Value::as_str).unwrap_or("").to_owned(),
        level: level.and_then(Value::as_str).unwrap_or("").to_owned(),
        dropped,
        strays,
        dead_args,
        constants,
        states,
        heap,
    })
}

fn load_table(path: &str, table: &Table) -> Result<Overrides, String> {
    let globals = globals_of(path, table)?;
    imports_of(path, table)?;
    let mut out = Overrides { items: Vec::with_capacity(table.items.len()), index: HashMap::with_capacity(table.items.len()), by_va: Vec::new() };
    for (name, spec) in &table.items {
        if RESERVED.contains(&name.as_str()) {
            continue;
        }
        let ov = one(path, name, spec, &globals, &out)?;
        out.index.insert(ov.entry, out.items.len() as u32);
        out.items.push(ov);
    }
    out.by_va = (0..out.items.len() as u32).collect();
    out.by_va.sort_unstable_by_key(|k| out.items[*k as usize].entry);
    Ok(out)
}

/// `load` of a document, its error for what Python raises RecompileError for.
pub fn load_text(path: &str, text: &str) -> Result<Overrides, String> {
    load_table(path, &toml::parse(text))
}

fn read_table(path: &Path) -> Table {
    let text = std::fs::read_to_string(path).unwrap_or_else(|e| panic!("{}: {e}", path.display()));
    toml::parse(&text)
}

/// The overrides, by entry. Panics with Python's RecompileError's text.
pub fn load(path: &Path) -> Overrides {
    load_table(&path.to_string_lossy(), &read_table(path)).unwrap_or_else(|e| panic!("{e}"))
}

/// `img.section_of`, as an index in `img.sections`.
fn section_of(img: &Image, va: i64) -> Option<usize> {
    img.sections.iter().position(|s| s.va as i64 <= va && va < s.va as i64 + s.vsize as i64)
}

/// The named globals and imports of `img`. Each global must be data of the
/// image, and every import must be in its import table: a missing one is a
/// mistake in overrides.toml (a misspelt name or another DLL).
pub fn names(path: &Path, img: &Image) -> Names {
    let table = read_table(path);
    let path = path.to_string_lossy();
    let named = globals_of(&path, &table).unwrap_or_else(|e| panic!("{e}"));
    for (n, place) in named.iter() {
        let sec = section_of(img, place.address);
        if sec.is_none_or(|s| img.sections[s].executable) || section_of(img, place.address + place.size - 1) != sec {
            panic!("{path}: global {n} at {:08x} is not data of the image", place.address);
        }
    }
    let mut slots: HashMap<(String, &str), &civ3_gen::program::Import> = HashMap::new();
    for imp in &img.imports {
        let lower = imp.dll.to_lowercase();
        let short = lower.strip_suffix(".dll").unwrap_or(&lower).to_owned();
        slots.entry((short, imp.name.as_str())).or_insert(imp);
    }
    let mut out = Names::default();
    for (n, (dll, exported)) in imports_of(&path, &table).unwrap_or_else(|e| panic!("{e}")).iter() {
        let Some(imp) = slots.get(&(dll.clone(), exported.as_str())) else {
            panic!("{path}: import {dll}!{exported} is not in the image's import table");
        };
        out.imports.insert(n.clone(), (imp.dll.clone(), imp.iat as i64));
    }
    for ov in &load_table(&path, &table).unwrap_or_else(|e| panic!("{e}")).items {
        out.entries.insert(ov.name.clone(), ov.entry);
    }
    for (n, place) in named.iter() {
        out.globals.insert(n.clone(), place.address);
        if place.size != 4 {
            out.sizes.insert(n.clone(), place.size);
        }
    }
    out
}

/// The named globals and imports of both overrides.toml files, and the entries
/// of their hand-written functions.
pub fn game_names(root: &Path, img: &Image) -> Names {
    let mut out = Names::default();
    let mut sizes: OrdMap<String, i64> = OrdMap::default();
    for path in [game_toml(root), test_toml(root)] {
        let n = names(&path, img);
        for (name, a) in n.globals.iter() {
            let size = n.sizes.get(name).copied().unwrap_or(4);
            if !out.globals.contains(name) {
                out.globals.insert(name.clone(), *a);
                sizes.insert(name.clone(), size);
            }
            if (out.globals.get(name), sizes.get(name)) != (Some(a), Some(&size)) {
                panic!("{}: global {name} has another address or size than in the other overrides.toml", path.display());
            }
        }
        for (name, v) in n.imports.items {
            out.imports.insert(name, v);
        }
        for (name, v) in n.entries.items {
            out.entries.insert(name, v);
        }
    }
    for (name, size) in sizes.items {
        if size != 4 {
            out.sizes.insert(name, size);
        }
    }
    out
}

/// Refuses a test-only override of a function that civ3/overrides.toml lists:
/// hand-written there, or recompiled there for hand-written code to call, whose
/// name would then be both the lifted copy's and the test-only function's.
pub fn check_test_only(root: &Path, game: &Overrides, test_only: &Overrides) {
    for t in test_only.sorted() {
        let Some(g) = game.get(t.entry) else { continue };
        if t.recompiled {
            continue;
        }
        let (tt, gt) = (test_toml(root), game_toml(root));
        if g.recompiled {
            panic!(
                "{}: [{}] is [{}], a recompiled function that hand-written code calls ({}); make it hand-written there instead",
                tt.display(),
                t.name,
                g.name,
                gt.display()
            );
        }
        panic!("{}: [{}] is the hand-written game function [{}] too; remove its test-only override", tt.display(), t.name, g.name);
    }
}

/// Checks that the `keeps` of an override without its frame hold what later
/// code reads of its frame and registers (kept.toml, `read`).
pub fn check_keeps(path: &Path, ov: &Override, kept: &Kept) {
    let Some(read) = kept.hand_written.get(&ov.name) else {
        panic!(
            "{}: [{}] has frame = false, but tools/recomp/data/kept.toml, which says what later code reads of it, predates it: \
             rerun the stack audit (docs/re/stack.md)",
            path.display(),
            ov.name
        );
    };
    let covered = |x: i64| ov.keeps_frame.iter().any(|(o, n)| *o <= x && x < o + n);
    let missing: Vec<&(i64, i64)> = read.frame.iter().filter(|(o, n)| !(*o..o + n).all(covered)).collect();
    let lacking = registers::parse(&read.registers) & !registers::parse(&ov.keeps_registers);
    if !missing.is_empty() || lacking != 0 {
        panic!(
            "{}: [{}] has frame = false, but its keeps lack what later code reads (tools/recomp/data/kept.toml): frame {missing:?}, registers {:?}",
            path.display(),
            ov.name,
            registers::names(lacking)
        );
    }
}

/// The C++ header with `names`' constants (civ3/include/civ3/override.h
/// includes it as civ3_names.h). `what` says where they come from.
pub fn header(names: &Names, what: &str) -> String {
    let mut out = format!("// Generated by tools/recomp: {what}. Do not edit.\n#pragma once\n\n#include <cstdint>\n\nnamespace civ3::globals {{\n");
    let mut globals: Vec<&(String, i64)> = names.globals.iter().collect();
    globals.sort_unstable_by(|a, b| a.0.cmp(&b.0));
    for (n, a) in globals {
        writeln!(out, "inline constexpr uint32_t {n} = 0x{a:08x}u;").unwrap();
    }
    out.push_str("} // namespace civ3::globals\n\n// The IAT slots of the imports.\nnamespace civ3::imports {\n");
    let mut imports: Vec<&(String, (String, i64))> = names.imports.iter().collect();
    imports.sort_unstable_by(|a, b| a.0.cmp(&b.0));
    for (n, (dll, a)) in imports {
        writeln!(out, "inline constexpr uint32_t {n} = 0x{a:08x}u; // {dll}").unwrap();
    }
    out.push_str("} // namespace civ3::imports\n\n// The entries of the functions.\nnamespace civ3::entries {\n");
    let mut entries: Vec<&(String, u32)> = names.entries.iter().collect();
    entries.sort_unstable_by(|a, b| a.0.cmp(&b.0));
    for (n, a) in entries {
        writeln!(out, "inline constexpr uint32_t {n} = 0x{a:08x}u;").unwrap();
    }
    out.push_str("} // namespace civ3::entries\n");
    out
}

/// The addresses of `runs()`: the instructions of `func` that can run, those
/// its entry and resume points reach, but not past a call to a function of
/// `noreturn`. Sorted.
fn runs(prog: &Program, func: &Function, noreturn: &HashSet<u32>) -> Vec<u32> {
    let mut out = Vec::new();
    let mut seen = vec![false; func.blocks.len()];
    let mut work = vec![func.entry];
    work.extend(&func.resumes);
    while let Some(va) = work.pop() {
        let Ok(k) = func.blocks.binary_search_by_key(&va, |b| b.start) else { continue };
        if std::mem::replace(&mut seen[k], true) {
            continue;
        }
        let b = &func.blocks[k];
        let mut ended = false;
        for i in prog.block_insns(b) {
            out.push(i.ip32());
            if i.flow_control() == F::Call && i.op0_kind() == OpKind::NearBranch32 && noreturn.contains(&i.near_branch32()) {
                ended = true;
                break;
            }
        }
        if !ended {
            work.extend(&b.succs);
        }
    }
    out.sort_unstable();
    out
}

fn ret_pops(prog: &Program, b: &civ3_gen::program::Block) -> i64 {
    let last = prog.last(b);
    if last.op_count() != 0 { last.immediate(0) as i64 } else { 0 }
}

/// The argument bytes the function's `ret` pops, of the rets it can reach with
/// `noreturn` the functions that do not return; for a function that reaches
/// none (the C runtime's entry, which ends in exit), of all of them; none for
/// one that has none (fast_error_exit, which ends in ExitProcess). The error
/// is the RecompileError of one whose rets differ.
pub fn popped(prog: &Program, func: &Function, noreturn: &HashSet<u32>) -> Result<i64, String> {
    let reached = runs(prog, func, noreturn);
    popped_of(prog, func, &reached)
}

fn popped_of(prog: &Program, func: &Function, reached: &[u32]) -> Result<i64, String> {
    let mut ns: Vec<i64> = func
        .blocks
        .iter()
        .filter(|b| b.kind == Kind::Ret && reached.binary_search(&prog.last(b).ip32()).is_ok())
        .map(|b| ret_pops(prog, b))
        .collect();
    if ns.is_empty() {
        ns = func.blocks.iter().filter(|b| b.kind == Kind::Ret).map(|b| ret_pops(prog, b)).collect();
        if ns.is_empty() {
            return Ok(0);
        }
    }
    ns.sort_unstable();
    ns.dedup();
    if ns.len() != 1 {
        let list: Vec<String> = ns.iter().map(i64::to_string).collect();
        return Err(format!("{:08x} returns with ret {}", func.entry, list.join(", ")));
    }
    Ok(ns[0])
}

/// popped(), or for a function without a ret that it reaches, what the
/// functions it tail-jumps to pop, where they agree.
pub fn tail_popped(prog: &Program, func: &Function, noreturn: &HashSet<u32>) -> Result<i64, String> {
    let reached = runs(prog, func, noreturn);
    let at = |b: &civ3_gen::program::Block| reached.binary_search(&prog.last(b).ip32()).is_ok();
    if func.blocks.iter().any(|b| b.kind == Kind::Ret && at(b)) {
        return popped_of(prog, func, &reached);
    }
    let mut tails: Vec<u32> = func.blocks.iter().filter(|b| b.kind == Kind::Tail && at(b)).map(|b| b.target).collect();
    tails.sort_unstable();
    tails.dedup();
    let mut ns = Vec::new();
    let mut known = 0;
    for t in &tails {
        if let Some(g) = prog.function(*t) {
            known += 1;
            ns.push(popped(prog, g, noreturn)?);
        }
    }
    ns.sort_unstable();
    ns.dedup();
    if ns.len() == 1 && tails.len() == known { Ok(ns[0]) } else { popped_of(prog, func, &reached) }
}

/// Where the function's frame ends, by offset from its entry esp: past its
/// return address and the arguments its ret pops, and those of a function with
/// dead_args, which its callers never read. One that returns only through tail
/// jumps (map_reveal) pops what their targets pop, as a tail call leaves its
/// caller's arguments where the target's are.
pub fn frame_end(prog: &Program, func: &Function, ov: &Override, noreturn: &HashSet<u32>) -> i64 {
    let pops = tail_popped(prog, func, noreturn).unwrap_or_else(|e| panic!("{e}"));
    4 + pops + if ov.dead_args { 4 * stack_args(&ov.args) } else { 0 }
}

/// The hand-written functions of `tables` that do not keep their whole frame,
/// by entry, with the bytes of it that they keep (keeps_frame).
pub fn frame_keeps(tables: &[&Overrides]) -> OrdMap<u32, Ranges> {
    let mut out = OrdMap::default();
    for t in tables {
        for ov in t.items.iter().filter(|ov| !ov.recompiled && !ov.frame) {
            out.insert(ov.entry, ov.keeps_frame.clone());
        }
    }
    out
}

/// generate's `by_entry`: both tables' overrides, the test-only ones' over the
/// game's.
pub fn by_entry<'a>(game: &'a Overrides, test_only: &'a Overrides) -> HashMap<u32, &'a Override> {
    game.items.iter().chain(&test_only.items).map(|ov| (ov.entry, ov)).collect()
}

/// generate's `noreturn`.
pub fn noreturn_of(by_entry: &HashMap<u32, &Override>) -> HashSet<u32> {
    by_entry.iter().filter(|(_, ov)| ov.noreturn).map(|(va, _)| *va).collect()
}

/// What generate works out of the functions' frames.
pub struct FrameTables {
    /// Each function's frame end and the bytes of it that are kept. A function
    /// not here has rets that pop different sizes, and keeps all of it.
    pub keeps: OrdMap<u32, (i64, Ranges)>,
    /// What the stack audit found read of each function's frame, for
    /// frame::Exposure.
    pub read: HashMap<u32, Ranges>,
}

/// generate's `keeps` and `read`. Each frame-less function's kept bytes, and
/// where its frame ends: above the arguments its ret pops is its callers'
/// memory, which they read, a cdecl function's arguments among it (which it may
/// use as variables), but for those of one with dead_args. A recompiled
/// function's copy keeps what later code reads of its frame (kept's
/// `recompiled`, from the stack audit), nothing for one whose frames the runs
/// never read, as a hand-written function keeps its `keeps`.
pub fn frame_tables(prog: &Program, game: &Overrides, test_only: &Overrides, kept: &Kept) -> FrameTables {
    let by_entry = by_entry(game, test_only);
    let noreturn = noreturn_of(&by_entry);
    let mut keeps: OrdMap<u32, (i64, Ranges)> = OrdMap::default();
    for (va, ranges) in frame_keeps(&[game, test_only]).items {
        let func = prog.function(va).unwrap_or_else(|| panic!("{va:08x} is no function"));
        keeps.insert(va, (frame_end(prog, func, by_entry[&va], &noreturn), ranges));
    }
    for func in &prog.functions {
        let va = func.entry;
        if keeps.contains(&va) || by_entry.get(&va).is_some_and(|ov| !ov.recompiled) {
            continue;
        }
        if let Ok(n) = popped(prog, func, &noreturn) {
            keeps.insert(va, (4 + n, kept.recompiled.get(&va).cloned().unwrap_or_default()));
        }
    }
    // Whether later code reads the frames of the functions that the game stubs
    // stand for, or of their callees, and the callee-saved registers they save
    // there: in what the stack audit found read.
    let mut read: HashMap<u32, Ranges> = HashMap::new();
    for (va, (_, ranges)) in keeps.iter() {
        if by_entry.get(va).is_none_or(|ov| ov.recompiled) {
            read.insert(*va, ranges.clone());
        }
    }
    for ov in game.items.iter().filter(|ov| !ov.recompiled) {
        if let Some(k) = kept.hand_written.get(&ov.name) {
            read.insert(ov.entry, k.frame.clone());
        }
    }
    // The test-only overrides are recompiled in the game: what the runs read of
    // their frames is the recompiled function's.
    for ov in test_only.items.iter().filter(|ov| !ov.recompiled) {
        read.insert(ov.entry, kept.recompiled.get(&ov.entry).cloned().unwrap_or_default());
    }
    FrameTables { keeps, read }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::kept::KeptEntry;

    fn table(text: &str) -> Overrides {
        load_text("t.toml", text).unwrap()
    }

    #[test]
    fn int_with_base_zero() {
        assert_eq!(py_int("0x10"), Some(16));
        assert_eq!(py_int("1_0"), Some(10));
        assert_eq!(py_int("-4"), Some(-4));
        assert_eq!(py_int("0"), Some(0));
        assert_eq!(py_int("00"), Some(0));
        assert_eq!(py_int("010"), None);
        assert_eq!(py_int("_1"), None);
        assert_eq!(py_int("x"), None);
    }

    #[test]
    #[should_panic(expected = "its keeps lack what later code reads")]
    fn keeps_must_hold_what_is_read() {
        let t = table("[f]\naddress = 0x1000\nlevel = \"readable\"\nkeeps = { frame = [[-8, 4]] }\n");
        let entry = KeptEntry { frame: vec![(-8, 8)], registers: Vec::new() };
        let kept = Kept { hand_written: HashMap::from([("f".to_owned(), entry)]), recompiled: HashMap::new() };
        check_keeps(Path::new("t.toml"), &t.items[0], &kept);
    }

    #[test]
    #[should_panic(expected = "is the hand-written game function [g] too")]
    fn test_only_of_a_hand_written_function() {
        let game = table("[g]\naddress = 0x1000\nlevel = \"readable\"\n");
        let test_only = table("[t]\naddress = 0x1000\nlevel = \"readable\"\n");
        check_test_only(Path::new("."), &game, &test_only);
    }
}
