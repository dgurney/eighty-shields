//! Hand-written functions that take the place of recompiled ones
//! (docs/ARCHITECTURE.md, "Hand-written functions").
//!
//! civ3/overrides.toml lists them by name, with the function's entry
//! (`address`) and what the tester's overrides suite needs to call it. For an
//! overridden function the recompiler emits no body: its name is
//! `<prefix>_<name>`, which direct calls, tail jumps and the dispatch table (and
//! so rc::call_indirect) reach, and civ3/ defines it. An entry with `recompiled
//! = true` is a recompiled function that tools know by name or that the tester's
//! layer of the platform calls: the builds that compile it give its body the
//! name `<prefix>_<name>`. A function that never returns
//! (`noreturn = true`, the C runtime's exit), hand-written or recompiled, ends
//! what check() takes for the code of the functions that call it. Each
//! hand-written function has a `level`, how far it is from a transcription of
//! the original (LEVELS, docs/ARCHITECTURE.md, "Levels of hand-written code");
//! report.rs counts them.
//!
//! Three tables are not functions: [globals] names game globals, with their
//! address (and the size of a table, for the tester), one name per thing
//! (globals_of: overlaps only as a container's parts or a marked alias), and
//! [imports] names the
//! Win32 functions that hand-written code calls through the import table, by
//! DLL. names() resolves both in the image, and header() writes them as the
//! constants of `civ3::globals` and `civ3::imports`
//! (civ3/include/civ3/override.h). [strays] lists the strays of functions that
//! are not hand-written (load_strays()), as a hand-written function's `stray`
//! does its own.
//!
//! sources() lists the hand-written code's files, for the game's build (`recomp
//! handwritten-sources`, CMakeLists.txt) and the tester's.

use crate::bail;
use crate::cfg::{Function, Insn, Kind, Program, full32, is_write_access, with_info};
use crate::frame;
use crate::pe::Image;
use crate::registers::{self, Analysis, How};
use crate::stack::StackDepths;
use crate::util::{
    FxMap, FxSet, OrdMap, RecompileError, Res, data_dir, path_str, read_file, read_text,
};
use iced_x86::{FlowControl as F, Mnemonic as M, OpKind as OK, Register as R};
use toml::{Table, Value};

/// Results visible to the caller besides esp and the callee-saved registers:
/// eax, a bool in al, a word in ax, none, edx:eax for 64-bit results, or the x87
/// stack's top. Callers may read no more of eax than al, ax or none gives
/// (check_returns).
pub const RETURNS: [&str; 6] = ["eax", "al", "ax", "none", "edx:eax", "st0"];
/// The x87 precision controls the tester's states can start with, in bits.
pub const PRECISIONS: [i64; 3] = [24, 53, 64];
/// Tables of overrides.toml that are not functions.
pub const RESERVED: [&str; 3] = ["globals", "imports", "strays"];
/// The tester's dedicated tests, which test an override with `test = "<name>"`
/// instead of states made from its args.
pub const TESTS: [&str; 4] = ["dcl", "flc", "pcx", "text"];
/// How far a hand-written function has got (docs/ARCHITECTURE.md, "Levels of
/// hand-written code"): it keeps the original's frame, scratch registers and
/// return addresses; it keeps only what is known to be read; or it has a C++
/// signature that hand-written callers call directly.
pub const LEVELS: [&str; 3] = ["faithful", "readable", "native"];
/// The directories of civ3/ that are not hand-written game code: the views'
/// unit test, which ctest builds, and the golden master's value hash, which the
/// HLE runs.
pub const APART: [&str; 2] = ["test", "state"];

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Override {
    pub name: String,
    pub entry: u32,
    /// The tester's argument kinds.
    pub args: Vec<String>,
    /// The argument kinds of a second test, of states on which the original crashes (a bug the
    /// rewrite keeps): every one of them must trap the same way on both sides; empty for none.
    pub crash_args: Vec<String>,
    pub returns: String,
    /// Called by hand-written code, not hand-written.
    pub recompiled: bool,
    /// The named globals the tester sets in its states, with their kinds, in
    /// the order overrides.toml lists them; a global can be
    /// `<global>+<offset>`, a dword in it (global_field).
    pub globals: Vec<(String, String)>,
    /// Fields of the C runtime's per-thread data block that the tester sets, by
    /// byte offset, with their kinds.
    pub thread: Vec<(i64, String)>,
    /// Kinds whose worlds the tester makes in its states as an argument of
    /// theirs would, but passes nowhere: the worlds of a callee's own tests,
    /// for a function that finds their objects itself (a network message's
    /// handler, which looks its units up by id).
    pub world: Vec<String>,
    /// Whether the tester compares the frame the function leaves below its esp,
    /// but for return addresses (civ3::push in override.h).
    pub frame: bool,
    /// Without the frame: the bytes of it that the function keeps, as (offset
    /// from its entry esp, length), and the parts of ecx and edx it keeps
    /// (registers.rs's names), which the tester compares.
    pub keeps_frame: Vec<(i64, i64)>,
    pub keeps_registers: Vec<String>,
    /// The x87 precision controls the tester's states start with, a test each.
    pub precision: Vec<i64>,
    /// A function that never returns to its caller.
    pub noreturn: bool,
    /// The tester's dedicated test of it (TESTS), or "" for states of its args.
    pub test: String,
    /// Why the tester has no world of it yet, which the overrides suite then lists
    /// instead of testing it; "" for one it tests.
    pub untested: String,
    /// Its level (LEVELS), or "" for a recompiled function.
    pub level: String,
    /// An entry of a library that is dropped rather than rewritten
    /// (libraries.rs): it does what the original does on Windows without the
    /// library's work, which the tester does not compare.
    pub dropped: bool,
    /// The platform's in the game: a C runtime function on the host's
    /// (civ3/crt/streams.cpp), hand-written there, and in the tester the
    /// original's, as for a `recompiled = true` function.
    /// The golden master checks it.
    pub platform: bool,
    /// The places in it that the scan for code pointers takes for entries of
    /// their own from data that holds no pointer.
    pub strays: Vec<i64>,
    /// A cdecl function whose stack arguments no caller reads after it returns
    /// (check_dead_args), so that the tester does not compare what the original
    /// leaves in them.
    pub dead_args: bool,
    /// Immediates of the function's own code that are numbers, not addresses in
    /// the image's data, which the tester's copy of it keeps as they are, in
    /// the tests of whichever function calls it.
    pub constants: Vec<i64>,
    /// The tester's random states of it, where its paths are rare in them, or 0
    /// for the suite's number.
    pub states: i64,
    /// The bytes of the tester's heap in its states, for a function that
    /// allocates more than the suite's heap holds, or 0 for that.
    pub heap: i64,
    /// Where the original's code bounds each input that a narrowing kind gives
    /// (evidence.rs), by the record's name of the input (`s0`, `ecx`,
    /// `g:<global>`), as addresses of the original binary.
    pub evidence: Vec<(String, Vec<u32>)>,
    /// For a hand-written function of the C runtime, what needs it
    /// (report::check_needed_by).
    pub needed_by: NeededBy,
    /// The spins and repeated rounds of the original that it waits out
    /// (check_waits), by name.
    pub waits: Vec<Wait>,
}

/// A cycle of the original that a hand-written function waits out, by name:
/// a spin on the clock (platform::timer::wait_until; docs/ARCHITECTURE.md,
/// "Spins waited out"), `waits.<name> = { spin = [<block>, ...], clock =
/// "<import>", why = "..." }`, or a round that redraws and may repeat the one
/// before it (platform::window::frame_wait; "Repeated rounds waited out"),
/// `waits.<name> = { round = [<block>, ...], why = "..." }`.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Wait {
    pub name: String,
    /// The cycle's blocks, in its order: each has an edge to the next, the last
    /// to the first.
    pub blocks: Vec<u32>,
    pub kind: WaitKind,
    /// A spin's: what can change the memory that the cycle reads while it
    /// spins. A round's: what can end a still, the time and the input, with the
    /// addresses of the code that reads them.
    pub why: String,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub enum WaitKind {
    /// A spin, which polls the import `clock` (by its exported name).
    Spin { clock: String },
    /// A round, which redraws.
    Round,
}

impl Wait {
    /// Its token's name in `<prefix>::spins::Proven` or `<prefix>::rounds::Proven`.
    pub fn token(&self, function: &str) -> String {
        format!("{function}_{}", self.name)
    }

    pub fn is_round(&self) -> bool {
        self.kind == WaitKind::Round
    }
}

/// The tokens of the proven waits (check_waits), by name, with the address of
/// each cycle's first block: the spins' and the rounds'.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Tokens {
    pub spins: Vec<(String, u32)>,
    pub rounds: Vec<(String, u32)>,
}

/// What needs a hand-written function of the C runtime, which AGENTS.md allows
/// only where the platform or a hand-written caller needs one: `needed_by = {
/// platform = "<what of the host it bridges to>" }`, or `needed_by =
/// ["<hand-written caller>", ...]`.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum NeededBy {
    /// No `needed_by`, as for a function outside the C runtime.
    Nothing,
    Platform(String),
    Callers(Vec<String>),
}

impl Override {
    pub fn new(name: &str, entry: u32, returns: &str) -> Override {
        Override {
            name: name.to_string(),
            entry,
            args: Vec::new(),
            crash_args: Vec::new(),
            returns: returns.to_string(),
            recompiled: false,
            globals: Vec::new(),
            thread: Vec::new(),
            world: Vec::new(),
            frame: false,
            keeps_frame: Vec::new(),
            keeps_registers: Vec::new(),
            precision: vec![53],
            noreturn: false,
            test: String::new(),
            untested: String::new(),
            level: String::new(),
            dropped: false,
            platform: false,
            strays: Vec::new(),
            dead_args: false,
            constants: Vec::new(),
            states: 0,
            heap: 0,
            evidence: Vec::new(),
            needed_by: NeededBy::Nothing,
            waits: Vec::new(),
        }
    }
}

pub type Overrides = OrdMap<u32, Override>;

/// The named globals and imports: their addresses, and for an import its IAT slot's.
#[derive(Clone, Debug, Default)]
pub struct Names {
    pub globals: OrdMap<String, u32>,
    /// Name -> (DLL as the image names it, IAT slot).
    pub imports: OrdMap<String, (String, u32)>,
    /// The bytes of the globals that are more than a dword (tables).
    pub sizes: OrdMap<String, u32>,
    /// The entries of the functions overrides.toml names, hand-written and
    /// recompiled: the hand-written ones compute the original's return
    /// addresses from theirs, and push the others' as the original does.
    pub entries: OrdMap<String, u32>,
    /// The tokens of the proven waits (check_waits).
    pub tokens: Tokens,
}

/// A TOML value as the recompiler's messages print it.
pub fn toml_text(v: &Value) -> String {
    match v {
        Value::String(s) => quoted(s),
        Value::Integer(n) => n.to_string(),
        Value::Boolean(true) => "True".into(),
        Value::Boolean(false) => "False".into(),
        Value::Float(x) => x.to_string(),
        Value::Datetime(d) => d.to_string(),
        Value::Array(a) => format!(
            "[{}]",
            a.iter().map(toml_text).collect::<Vec<_>>().join(", ")
        ),
        Value::Table(t) => format!(
            "{{{}}}",
            t.iter()
                .map(|(k, x)| format!("{}: {}", quoted(k), toml_text(x)))
                .collect::<Vec<_>>()
                .join(", ")
        ),
    }
}

pub fn quoted(s: &str) -> String {
    let quote = if s.contains('\'') && !s.contains('"') {
        '"'
    } else {
        '\''
    };
    let mut out = String::with_capacity(s.len() + 2);
    out.push(quote);
    for c in s.chars() {
        match c {
            '\\' => out.push_str("\\\\"),
            '\n' => out.push_str("\\n"),
            '\t' => out.push_str("\\t"),
            '\r' => out.push_str("\\r"),
            c if c == quote => {
                out.push('\\');
                out.push(c);
            }
            c => out.push(c),
        }
    }
    out.push(quote);
    out
}

fn is_c_name(s: &str) -> bool {
    let mut c = s.chars();
    c.next()
        .is_some_and(|f| f.is_ascii_alphabetic() || f == '_')
        && c.all(|k| k.is_ascii_alphanumeric() || k == '_')
}

fn is_int(v: Option<&Value>) -> Option<i64> {
    v.and_then(|x| x.as_integer())
}

/// A decimal or a prefixed number (0x, 0o, 0b).
pub fn parse_int(text: &str) -> Option<i64> {
    let t = text.trim();
    let (neg, t) = t
        .strip_prefix('-')
        .map_or((false, t.strip_prefix('+').unwrap_or(t)), |r| (true, r));
    let lower = t.to_lowercase();
    let clean = lower.replace('_', "");
    let v = if let Some(h) = clean.strip_prefix("0x") {
        i64::from_str_radix(h, 16).ok()?
    } else if let Some(o) = clean.strip_prefix("0o") {
        i64::from_str_radix(o, 8).ok()?
    } else if let Some(b) = clean.strip_prefix("0b") {
        i64::from_str_radix(b, 2).ok()?
    } else {
        if clean.len() > 1 && clean.starts_with('0') && clean.bytes().any(|c| c != b'0') {
            return None;
        }
        clean.parse().ok()?
    };
    Some(if neg { -v } else { v })
}

/// The hand-written code's .cpp files under the repository's civ3/, sorted.
pub fn sources(root: &str) -> Vec<String> {
    sources_of(root, "civ3")
}

/// sources() of a module's folder of hand-written code (module.rs: `civ3`,
/// `jgl`), but for what APART names in it.
pub fn sources_of(root: &str, folder: &str) -> Vec<String> {
    let civ3 = std::path::Path::new(root).join(folder);
    let apart: Vec<std::path::PathBuf> = APART.iter().map(|d| civ3.join(d)).collect();
    let mut out = Vec::new();
    fn walk(dir: &std::path::Path, apart: &[std::path::PathBuf], out: &mut Vec<String>) {
        let Ok(entries) = std::fs::read_dir(dir) else {
            return;
        };
        for e in entries.flatten() {
            let path = e.path();
            let Ok(t) = e.file_type() else { continue };
            if t.is_dir() {
                if !apart.contains(&path) {
                    walk(&path, apart, out);
                }
            } else if !path.is_dir() && e.file_name().to_string_lossy().ends_with(".cpp") {
                out.push(path_str(&path));
            }
        }
    }
    walk(&civ3, &apart, &mut out);
    out.sort();
    out
}

pub fn read(path: &str) -> Res<Table> {
    parse_table(&read_text(path)?).map_err(|e| RecompileError(format!("{path}: {e}")))
}

pub fn parse_table(text: &str) -> Result<Table, String> {
    text.parse::<Table>().map_err(|e| e.to_string())
}

/// The `globals` of a table, checked: name -> (address, size). Two globals'
/// bytes overlap only where one holds the other and says it is a container
/// (`container = true`: a table or object whose parts are named too), or where
/// both are at one address and one names the other as what it is the same
/// bytes as, with why (`alias = { of = "<name>", why = "..." }`: a vtable or
/// string the linker folded). A new overlap is an error: one thing with two
/// names, or a size that runs into the next.
pub fn globals_of(path: &str, table: &Table) -> Res<OrdMap<String, (i64, i64)>> {
    let mut out = OrdMap::new();
    let Some(spec) = table.get("globals") else {
        return Ok(out);
    };
    let Some(spec) = spec.as_table() else {
        bail!("{path}: [globals] is not a table")
    };
    let mut containers: Vec<String> = Vec::new();
    let mut aliases: OrdMap<String, String> = OrdMap::new();
    for (name, where_) in spec {
        let Some(w) = where_.as_table().filter(|_| is_c_name(name)) else {
            bail!("{path}: global {name} is not a C identifier with a table of its address");
        };
        let mut unknown: Vec<&str> = w
            .keys()
            .map(|k| k.as_str())
            .filter(|k| !matches!(*k, "address" | "size" | "container" | "alias"))
            .collect();
        if !unknown.is_empty() {
            unknown.sort();
            bail!(
                "{path}: global {name} has unknown keys {}",
                unknown.join(", ")
            );
        }
        if !w.contains_key("address") {
            bail!("{path}: global {name} has no address");
        }
        for key in ["address", "size"] {
            let Some(a) = w.get(key) else { continue };
            if !a.as_integer().is_some_and(|n| 0 < n && n < 1 << 32) {
                let what = if key == "size" {
                    "a size"
                } else {
                    "an address"
                };
                bail!(
                    "{path}: global {name} has {key} = {}, not {what}",
                    toml_text(a)
                );
            }
        }
        match w.get("container") {
            None => {}
            Some(Value::Boolean(true)) => containers.push(name.clone()),
            Some(Value::Table(t)) if layout_of(t).is_some() => containers.push(name.clone()),
            Some(v) => bail!(
                "{path}: global {name} has container = {}, not true or {{ type = \"<C++ layout>\", header = \"<its header>\", prefix = \"<its parts' names' start>\" }}",
                toml_text(v)
            ),
        }
        if let Some(v) = w.get("alias") {
            let of = v.as_table().and_then(|t| {
                let ok = t.keys().all(|k| k == "of" || k == "why");
                let of = t.get("of").and_then(|v| v.as_str());
                let why = t.get("why").and_then(|v| v.as_str()).filter(|s| !s.is_empty());
                (ok && why.is_some()).then_some(of).flatten()
            });
            let Some(of) = of else {
                bail!(
                    "{path}: global {name} has alias = {}, not {{ of = \"<global>\", why = \"<reason>\" }}",
                    toml_text(v)
                );
            };
            aliases.insert(name.clone(), of.to_string());
        }
        out.insert(
            name.clone(),
            (
                is_int(w.get("address")).unwrap(),
                is_int(w.get("size")).unwrap_or(4),
            ),
        );
    }
    for (name, of) in aliases.iter() {
        let Some(&(at, _)) = out.get(of) else {
            bail!("{path}: global {name} is an alias of {of}, which [globals] does not list");
        };
        if Some(at) != out.get(name).map(|g| g.0) {
            bail!("{path}: global {name} is an alias of {of}, which is at another address");
        }
    }
    let mut by_address: Vec<(i64, i64, &String)> = out.iter().map(|(n, &(a, s))| (a, s, n)).collect();
    by_address.sort();
    for (i, &(a, s, n)) in by_address.iter().enumerate() {
        for &(b, z, m) in &by_address[i + 1..] {
            if b >= a + s {
                break;
            }
            let holds = |outer: &String, oa: i64, os: i64, ia: i64, is: i64| {
                containers.contains(outer) && oa <= ia && ia + is <= oa + os
            };
            let alias = a == b
                && (aliases.get(n) == Some(m) || aliases.get(m) == Some(n));
            if holds(n, a, s, b, z) || holds(m, b, z, a, s) || alias {
                continue;
            }
            bail!(
                "{path}: globals {n} ({a:#x}, {s:#x} bytes) and {m} ({b:#x}, {z:#x} bytes) overlap: \
                 give one name to one thing, mark the one that holds the other container = true, \
                 or the same bytes' second name alias = {{ of, why }}"
            );
        }
    }
    Ok(out)
}

/// The globals of a table (checked by globals_of) that are another's second
/// name, with the name of the one they are the same bytes as.
pub fn aliases_of(table: &Table) -> OrdMap<String, String> {
    let mut out = OrdMap::new();
    for (name, w) in table.get("globals").and_then(Value::as_table).into_iter().flatten() {
        if let Some(of) = w.get("alias").and_then(|a| a.get("of")).and_then(Value::as_str) {
            out.insert(name.clone(), of.to_string());
        }
    }
    out
}

/// A container's C++ layout: its type, the header that declares it, and the
/// start of its parts' names, which the rest of each is the field of.
pub struct Layout {
    pub ty: String,
    pub header: String,
    pub prefix: String,
}

fn layout_of(t: &Table) -> Option<Layout> {
    let text = |k: &str| t.get(k).and_then(|v| v.as_str()).map(str::to_string);
    if !t.keys().all(|k| matches!(k.as_str(), "type" | "header" | "prefix")) {
        return None;
    }
    Some(Layout { ty: text("type")?, header: text("header")?, prefix: text("prefix").unwrap_or_default() })
}

/// A named global that is a field of the container that holds it, where the
/// container gives its layout: the global's name is the container's prefix
/// and the field's, at the field's offset and of its size.
#[derive(Debug)]
pub struct Tie {
    pub global: String,
    pub container: String,
    pub ty: String,
    pub field: String,
    pub offset: i64,
    pub size: i64,
}

/// The ties of the globals, and the headers of their containers' layouts.
/// Each global ties to the innermost container that holds it; where that one
/// gives no layout, nothing ties it.
pub fn ties(path: &str) -> Res<(Vec<Tie>, Vec<String>)> {
    let table = read(path)?;
    let named = globals_of(path, &table)?;
    let spec = table.get("globals").and_then(|v| v.as_table()).cloned().unwrap_or_default();
    let mut layouts: Vec<(String, i64, i64, Option<Layout>)> = Vec::new();
    for (name, w) in &spec {
        let Some(c) = w.get("container") else { continue };
        let (a, s) = *named.get(name).unwrap();
        layouts.push((name.clone(), a, s, c.as_table().and_then(layout_of)));
    }
    let mut headers: Vec<String> = layouts.iter().filter_map(|(_, _, _, l)| l.as_ref().map(|l| l.header.clone())).collect();
    headers.sort();
    headers.dedup();
    let mut out = Vec::new();
    for (name, &(a, s)) in named.iter() {
        let inner = layouts
            .iter()
            .filter(|(c, ca, cs, _)| c != name && *ca <= a && a + s <= ca + cs)
            .min_by_key(|(_, _, cs, _)| *cs);
        let Some((c, ca, _, Some(l))) = inner else { continue };
        let Some(field) = name.strip_prefix(l.prefix.as_str()).filter(|f| !f.is_empty()) else {
            bail!(
                "{path}: global {name} is in {c}, whose parts' names start with {}: name it for its field of {}",
                quoted(&l.prefix),
                l.ty
            );
        };
        out.push(Tie {
            global: name.clone(),
            container: c.clone(),
            ty: l.ty.clone(),
            field: field.to_string(),
            offset: a - ca,
            size: s,
        });
    }
    Ok((out, headers))
}

/// The C++ checks of the ties: each global's field is where the global is,
/// and as large (written as civ3_layout_ties.h, which civ3/engine/layout_ties.cpp
/// compiles).
pub fn ties_header(ties: &[Tie], headers: &[String], what: &str) -> String {
    let mut out = vec![
        format!("// Generated by the recompiler: {what}. Do not edit."),
        "#pragma once".into(),
        String::new(),
        "#include <cstddef>".into(),
        "#include <utility>".into(),
        String::new(),
    ];
    out.extend(headers.iter().map(|h| format!("#include \"{h}\"")));
    out.push(String::new());
    for t in ties {
        out.push(format!(
            "static_assert(offsetof({ty}, {f}) == {o:#x}, \"{g}: {c}+{o:#x} is {ty}::{f}\");",
            ty = t.ty,
            f = t.field,
            o = t.offset,
            g = t.global,
            c = t.container
        ));
        out.push(format!(
            "static_assert(sizeof(std::declval<{ty}&>().{f}) == {z:#x}, \"{g}: {z:#x} bytes, as {ty}::{f}\");",
            ty = t.ty,
            f = t.field,
            z = t.size,
            g = t.global
        ));
    }
    out.push(String::new());
    out.join("\n")
}

/// [imports]: C++ identifier -> (DLL, exported name). Ordinary imports are
/// strings. A decorated export uses `{ name = "_BinkOpen@8", as = "BinkOpen" }`
/// so the header keeps a valid C++ identifier while resolution still checks the
/// exact PE import.
pub fn imports_of(path: &str, table: &Table) -> Res<OrdMap<String, (String, String)>> {
    let mut out: OrdMap<String, (String, String)> = OrdMap::new();
    let Some(spec) = table.get("imports") else {
        return Ok(out);
    };
    let Some(spec) = spec.as_table() else {
        bail!("{path}: [imports] is not a table")
    };
    for (dll, names) in spec {
        let Some(names) = names.as_array() else {
            bail!("{path}: imports from {dll} are not a list of names")
        };
        for entry in names {
            let (name, alias) = match entry {
                Value::String(s) => (s.as_str(), s.as_str()),
                Value::Table(t) if t.len() == 2 => match (
                    t.get("name").and_then(Value::as_str),
                    t.get("as").and_then(Value::as_str),
                ) {
                    (Some(n), Some(a)) if !n.is_empty() => (n, a),
                    _ => bail!("{path}: import from {dll} is not a name or a table of name and as"),
                },
                _ => bail!("{path}: import from {dll} is not a name or a table of name and as"),
            };
            if !is_c_name(alias) {
                bail!("{path}: import {dll}!{alias} is not a C identifier");
            }
            if out.contains_key(&alias.to_string()) {
                bail!("{path}: import {alias} is listed twice");
            }
            let lower = dll.to_lowercase();
            out.insert(
                alias.to_string(),
                (
                    lower.strip_suffix(".dll").unwrap_or(&lower).to_string(),
                    name.to_string(),
                ),
            );
        }
    }
    Ok(out)
}

/// A key of an override's `globals`: a global, or `<global>+<offset>`, the dword
/// at that byte offset in it (an entry of a table).
pub fn global_field(path: &str, name: &str, text: &str) -> Res<(String, i64)> {
    let (g, offset) = match text.split_once('+') {
        Some((g, off)) => (g, parse_int(off).unwrap_or(-1)),
        None => (text, 0),
    };
    if !is_c_name(g) || offset < 0 {
        bail!(
            "{path}: [{name}] sets {}, not a global or <global>+<offset>",
            quoted(text)
        );
    }
    Ok((g.to_string(), offset))
}

/// An override's `keeps`, `{ frame = [[offset, length], ...], registers = [parts] }`, checked.
#[allow(clippy::type_complexity)]
fn keeps_of(path: &str, name: &str, keeps: &Value) -> Res<(Vec<(i64, i64)>, Vec<String>)> {
    let table = keeps
        .as_table()
        .filter(|t| t.keys().all(|k| k == "frame" || k == "registers"));
    let Some(table) = table else {
        bail!(
            "{path}: [{name}] has keeps = {}, not a table of frame and registers",
            toml_text(keeps)
        );
    };
    let empty = Value::Array(Vec::new());
    let frame = table.get("frame").unwrap_or(&empty);
    let ranges: Option<Vec<(i64, i64)>> = frame.as_array().and_then(|a| {
        a.iter()
            .map(|r| {
                let r = r.as_array()?;
                match r.as_slice() {
                    [Value::Integer(o), Value::Integer(n)] if *n > 0 => Some((*o, *n)),
                    _ => None,
                }
            })
            .collect()
    });
    let Some(ranges) = ranges else {
        bail!(
            "{path}: [{name}] keeps frame = {}, not a list of [offset, length]",
            toml_text(frame)
        );
    };
    let regs = table.get("registers").unwrap_or(&empty);
    let parts: Option<Vec<String>> = regs
        .as_array()
        .and_then(|a| a.iter().map(|r| r.as_str().map(str::to_string)).collect());
    let valid = parts
        .as_ref()
        .and_then(|p| registers::parse(p).ok())
        .is_some_and(|m| m & !registers::ECX_EDX == 0);
    if !valid {
        bail!(
            "{path}: [{name}] keeps registers = {}, not parts of ecx and edx",
            toml_text(regs)
        );
    }
    Ok((ranges, parts.unwrap()))
}

fn needed_by_of(path: &str, name: &str, v: Option<&Value>) -> Res<NeededBy> {
    let Some(v) = v else {
        return Ok(NeededBy::Nothing);
    };
    match v {
        Value::Table(t) if t.len() == 1 => {
            if let Some(why) = t.get("platform").and_then(Value::as_str).filter(|w| !w.trim().is_empty()) {
                return Ok(NeededBy::Platform(why.to_string()));
            }
        }
        Value::Array(a) if !a.is_empty() => {
            let callers: Option<Vec<String>> =
                a.iter().map(|c| c.as_str().map(str::to_string)).collect();
            if let Some(callers) = callers {
                if let Some(k) = (1..callers.len()).find(|k| callers[..*k].contains(&callers[*k])) {
                    bail!("{path}: [{name}]'s needed_by names {} twice", callers[k]);
                }
                return Ok(NeededBy::Callers(callers));
            }
        }
        _ => {}
    }
    bail!(
        "{path}: [{name}] has needed_by = {}, not {{ platform = \"<why>\" }} or a list of the hand-written functions that need it",
        toml_text(v)
    )
}

/// An override's `waits`: `{ <name> = { spin = [<block>, ...], clock = "<import>", why = "..." } }`
/// for a spin, `{ <name> = { round = [<block>, ...], why = "..." } }` for a round.
fn waits_of(path: &str, name: &str, v: Option<&Value>) -> Res<Vec<Wait>> {
    let Some(v) = v else {
        return Ok(Vec::new());
    };
    let Some(table) = v.as_table() else {
        bail!("{path}: [{name}] has waits = {}, not a table of waits by name", toml_text(v));
    };
    let blocks_of = |v: Option<&Value>| -> Option<Vec<u32>> {
        v.and_then(Value::as_array).filter(|a| !a.is_empty()).and_then(|a| {
            a.iter().map(|v| v.as_integer().filter(|n| 0 < *n && *n < 1 << 32).map(|n| n as u32)).collect()
        })
    };
    let mut out = Vec::new();
    for (wait, spec) in table {
        let shape = "not { spin = [<block>, ...], clock = \"<import>\", why = \"<what can change what it reads>\" } \
                     or { round = [<block>, ...], why = \"<what can end a still>\" }";
        let Some(t) = spec.as_table().filter(|t| is_c_name(wait) && t.keys().all(|k| matches!(k.as_str(), "spin" | "clock" | "round" | "why"))) else {
            bail!("{path}: [{name}] has waits.{wait} = {}, {shape}", toml_text(spec));
        };
        let why = t.get("why").and_then(Value::as_str).filter(|s| !s.trim().is_empty());
        let clock = t.get("clock").and_then(Value::as_str).filter(|s| !s.is_empty());
        let (blocks, kind) = match (t.contains_key("spin"), t.contains_key("round")) {
            (true, false) => (blocks_of(t.get("spin")), clock.map(|c| WaitKind::Spin { clock: c.to_string() })),
            (false, true) if !t.contains_key("clock") => (blocks_of(t.get("round")), Some(WaitKind::Round)),
            (true, true) => bail!("{path}: [{name}] has waits.{wait} = {}, both a spin and a round", toml_text(spec)),
            _ => (None, None),
        };
        let (Some(blocks), Some(kind), Some(why)) = (blocks, kind, why) else {
            bail!("{path}: [{name}] has waits.{wait} = {}, {shape}", toml_text(spec));
        };
        out.push(Wait { name: wait.clone(), blocks, kind, why: why.to_string() });
    }
    Ok(out)
}

fn flag_of(path: &str, name: &str, spec: &Table, key: &str) -> Res<bool> {
    match spec.get(key) {
        None => Ok(false),
        Some(Value::Boolean(b)) => Ok(*b),
        Some(v) => bail!(
            "{path}: [{name}] has {key} = {}, not true or false",
            toml_text(v)
        ),
    }
}

/// The overrides, by entry, in the file's order.
pub fn load(path: &str) -> Res<Overrides> {
    load_table(path, &read(path)?)
}

pub fn load_table(path: &str, table: &Table) -> Res<Overrides> {
    let named_globals = globals_of(path, table)?;
    let global_at: FxMap<i64, &String> = named_globals.iter().map(|(n, &(a, _))| (a, n)).collect();
    imports_of(path, table)?;
    let mut out: Overrides = OrdMap::new();
    for (name, spec) in table {
        if RESERVED.contains(&name.as_str()) {
            continue;
        }
        // A name like `0066b520` would be the generated name of a function.
        let is_address = name.len() == 8
            && name
                .bytes()
                .all(|c| c.is_ascii_digit() || (b'a'..=b'f').contains(&c));
        let Some(spec) = spec.as_table().filter(|_| is_c_name(name) && !is_address) else {
            bail!("{path}: [{name}] is not a C identifier with a table of keys");
        };
        let recompiled = flag_of(path, name, spec, "recompiled")?;
        // A recompiled function is not called by the tester, and one that a
        // dedicated test covers gets no states of its own.
        let test = spec.get("test");
        // The tester calls no entry of a dropped library either, and runs the
        // original in place of the platform's.
        let dropped = flag_of(path, name, spec, "dropped")?;
        let platform = flag_of(path, name, spec, "platform")?;
        let truthy = |v: Option<&Value>| match v {
            None => false,
            Some(Value::String(s)) => !s.is_empty(),
            Some(Value::Boolean(b)) => *b,
            Some(Value::Integer(n)) => *n != 0,
            Some(Value::Array(a)) => !a.is_empty(),
            Some(Value::Table(t)) => !t.is_empty(),
            Some(_) => true,
        };
        let allowed: &[&str] = if recompiled {
            &["noreturn"]
        } else if dropped {
            &["dropped", "level"]
        } else if platform {
            &["platform", "level", "noreturn", "needed_by"]
        } else if truthy(test) {
            &["test", "returns", "frame", "keeps", "level", "stray", "needed_by"]
        } else {
            &[
                "args",
                "crash_args",
                "returns",
                "globals",
                "thread",
                "world",
                "frame",
                "keeps",
                "precision",
                "test",
                "untested",
                "noreturn",
                "level",
                "stray",
                "dead_args",
                "constants",
                "states",
                "heap",
                "evidence",
                "needed_by",
                "waits",
            ]
        };
        let mut unknown: Vec<&str> = spec
            .keys()
            .map(|k| k.as_str())
            .filter(|k| *k != "address" && *k != "recompiled" && !allowed.contains(k))
            .collect();
        if !unknown.is_empty() {
            unknown.sort();
            bail!("{path}: [{name}] has unknown keys {}", unknown.join(", "));
        }
        if truthy(test)
            && !test
                .and_then(Value::as_str)
                .is_some_and(|t| TESTS.contains(&t))
        {
            bail!(
                "{path}: [{name}] has test = {}, not one of {}",
                toml_text(test.unwrap()),
                TESTS.join(", ")
            );
        }
        let untested = spec.get("untested");
        if untested.is_some_and(|u| u.as_str().is_none_or(str::is_empty)) {
            bail!("{path}: [{name}] has untested = {}, not why the tester has no world of it", toml_text(untested.unwrap()));
        }
        let level = spec.get("level");
        let level_text = level.and_then(Value::as_str).unwrap_or("");
        if !recompiled && !LEVELS.contains(&level_text) {
            let what = match level {
                None => "no level".to_string(),
                Some(v) => format!("level = {}", toml_text(v)),
            };
            bail!(
                "{path}: [{name}] has {what}, not one of {}",
                LEVELS.join(", ")
            );
        }
        let frame = flag_of(path, name, spec, "frame")?;
        let no_keeps = Value::Table(Table::new());
        let keeps = spec.get("keeps").unwrap_or(&no_keeps);
        let (keeps_frame, keeps_registers) = keeps_of(path, name, keeps)?;
        if truthy(Some(keeps)) && frame {
            bail!("{path}: [{name}] keeps parts of its frame, but frame = true keeps all of it");
        }
        let noreturn = flag_of(path, name, spec, "noreturn")?;
        let dead_args = flag_of(path, name, spec, "dead_args")?;
        let args: Vec<String> = spec
            .get("args")
            .and_then(Value::as_array)
            .map(|a| {
                a.iter()
                    .filter_map(|x| x.as_str().map(str::to_string))
                    .collect()
            })
            .unwrap_or_default();
        let crash_args: Vec<String> = spec
            .get("crash_args")
            .and_then(Value::as_array)
            .map(|a| a.iter().filter_map(|x| x.as_str().map(str::to_string)).collect())
            .unwrap_or_default();
        let world: Vec<String> = spec
            .get("world")
            .and_then(Value::as_array)
            .map(|a| a.iter().filter_map(|x| x.as_str().map(str::to_string)).collect())
            .unwrap_or_default();
        if !crash_args.is_empty() && crash_args.len() != args.len() {
            bail!("{path}: [{name}] has {} crash_args for its {} args", crash_args.len(), args.len());
        }
        if dead_args && stack_args(&args) == 0 {
            bail!("{path}: [{name}] has dead_args, but no stack arguments");
        }
        let returns = match spec.get("returns") {
            None => "eax",
            Some(Value::String(s)) if RETURNS.contains(&s.as_str()) => s.as_str(),
            Some(v) => bail!(
                "{path}: [{name}] returns {}, not one of {}",
                toml_text(v),
                RETURNS.join(", ")
            ),
        };
        let default_precision = Value::Array(vec![Value::Integer(53)]);
        let precision_value = spec.get("precision").unwrap_or(&default_precision);
        let precision: Option<Vec<i64>> = precision_value
            .as_array()
            .and_then(|a| a.iter().map(Value::as_integer).collect());
        let valid = precision.as_ref().is_some_and(|p| {
            !p.is_empty()
                && p.iter().all(|x| PRECISIONS.contains(x))
                && (0..p.len()).all(|k| !p[..k].contains(&p[k]))
        });
        if !valid {
            bail!(
                "{path}: [{name}] has precision = {}, not a list of distinct precision controls of {} bits",
                toml_text(precision_value),
                PRECISIONS.map(|p| p.to_string()).join(", ")
            );
        }
        let no_table = Value::Table(Table::new());
        let sets_value = spec.get("globals").unwrap_or(&no_table);
        let sets = sets_value
            .as_table()
            .filter(|t| t.values().all(Value::is_str));
        let Some(sets) = sets else {
            bail!(
                "{path}: [{name}] has globals = {}, not a table of kinds",
                toml_text(sets_value)
            );
        };
        let fields_value = spec.get("thread").unwrap_or(&no_table);
        let fields = fields_value
            .as_table()
            .filter(|t| t.values().all(Value::is_str));
        let Some(fields) = fields else {
            bail!(
                "{path}: [{name}] has thread = {}, not a table of kinds",
                toml_text(fields_value)
            );
        };
        let mut thread = Vec::new();
        for (off, kind) in fields {
            let Some(n) = parse_int(off) else {
                bail!(
                    "{path}: [{name}] sets thread field {}, not a byte offset",
                    quoted(off)
                );
            };
            thread.push((n, kind.as_str().unwrap().to_string()));
        }
        let int_list = |key: &str, what: &str| -> Res<Vec<i64>> {
            let empty = Value::Array(Vec::new());
            let v = spec.get(key).unwrap_or(&empty);
            let list: Option<Vec<i64>> = v
                .as_array()
                .and_then(|a| a.iter().map(Value::as_integer).collect());
            match list {
                Some(l) => Ok(l),
                None => bail!(
                    "{path}: [{name}] has {key} = {}, not a list of {what}",
                    toml_text(v)
                ),
            }
        };
        let strays = int_list("stray", "addresses")?;
        let constants = int_list("constants", "numbers")?;
        let count = |key: &str, what: &str| -> Res<i64> {
            match spec.get(key) {
                None => Ok(0),
                Some(Value::Integer(n)) if *n >= 0 => Ok(*n),
                Some(v) => bail!(
                    "{path}: [{name}] has {key} = {}, not a number of {what}",
                    toml_text(v)
                ),
            }
        };
        let needed_by = needed_by_of(path, name, spec.get("needed_by"))?;
        let waits = waits_of(path, name, spec.get("waits"))?;
        let states = count("states", "states")?;
        let heap = count("heap", "bytes")?;
        let evidence_value = spec.get("evidence").unwrap_or(&no_table);
        let Some(evidence_table) = evidence_value.as_table() else {
            bail!("{path}: [{name}] has evidence = {}, not a table of inputs' addresses", toml_text(evidence_value));
        };
        let mut evidence = Vec::new();
        for (input, list) in evidence_table {
            let addresses: Option<Vec<u32>> = list.as_array().filter(|a| !a.is_empty()).and_then(|a| {
                a.iter().map(|v| v.as_integer().filter(|n| 0 < *n && *n < 1 << 32).map(|n| n as u32)).collect()
            });
            let Some(addresses) = addresses else {
                bail!("{path}: [{name}] has evidence {} = {}, not a list of addresses", quoted(input), toml_text(list));
            };
            evidence.push((input.clone(), addresses));
        }
        let entry = match spec.get("address") {
            Some(Value::Integer(n)) if 0 < *n && *n < 1 << 32 => *n as u32,
            Some(v) => bail!(
                "{path}: [{name}] has address = {}, not an address",
                toml_text(v)
            ),
            None => bail!("{path}: [{name}] has address = None, not an address"),
        };
        // One name for one thing (unique.rs).
        if named_globals.contains_key(name) {
            bail!("{path}: [{name}] is a function's name and a global's: give each its own");
        }
        if let Some(g) = global_at.get(&i64::from(entry)) {
            bail!("{path}: [{name}] is at {entry:08x}, which is global {g}'s address");
        }
        for field in sets.keys() {
            let (g, offset) = global_field(path, name, field)?;
            let Some((_, size)) = named_globals.get(&g) else {
                bail!("{path}: [{name}] sets global {g}, which [globals] does not list");
            };
            if offset != 0 && offset + 4 > *size {
                bail!("{path}: [{name}] sets {field}, past the end of {g}");
            }
        }
        if let Some(other) = out.get(&entry) {
            bail!("{path}: [{name}] and [{}] are both {entry:08x}", other.name);
        }
        out.insert(
            entry,
            Override {
                name: name.clone(),
                entry,
                args,
                crash_args,
                returns: returns.to_string(),
                recompiled,
                globals: sets
                    .iter()
                    .map(|(k, v)| (k.clone(), v.as_str().unwrap().to_string()))
                    .collect(),
                thread,
                world,
                frame,
                keeps_frame,
                keeps_registers,
                precision: precision.unwrap(),
                noreturn,
                test: test.and_then(Value::as_str).unwrap_or("").to_string(),
                untested: untested.and_then(Value::as_str).unwrap_or("").to_string(),
                level: level_text.to_string(),
                dropped,
                platform,
                strays,
                dead_args,
                constants,
                states,
                heap,
                evidence,
                needed_by,
                waits,
            },
        );
    }
    Ok(out)
}

/// [strays]: the places in functions that are not hand-written which the scan
/// for code pointers takes for entries of their own from data that holds no
/// pointer, as `0x<function> = [addresses]`. The report leaves them out.
/// Refuses a function of `ovr` (the overrides at `path`) whose name the
/// overrides at `other`, another module's, has too: CIV3R_SHADOW and the data
/// files name functions without their module.
pub fn check_unique(path: &str, other: &str, ovr: &Overrides) -> Res<()> {
    if !std::path::Path::new(other).exists() {
        return Ok(());
    }
    let theirs: FxSet<String> = load(other)?.values().map(|ov| ov.name.clone()).collect();
    let mut both: Vec<&str> = ovr
        .values()
        .map(|ov| ov.name.as_str())
        .filter(|n| theirs.contains(*n))
        .collect();
    both.sort_unstable();
    if !both.is_empty() {
        bail!("{path}: {} are names of {other} too", both.join(", "));
    }
    Ok(())
}

pub fn load_strays(path: &str) -> Res<OrdMap<u32, Vec<i64>>> {
    let table = read(path)?;
    let mut out = OrdMap::new();
    let Some(spec) = table.get("strays") else {
        return Ok(out);
    };
    let Some(spec) = spec.as_table() else {
        bail!("{path}: [strays] is not a table")
    };
    for (key, places) in spec {
        let va = key
            .strip_prefix("0x")
            .and_then(|h| i64::from_str_radix(h, 16).ok())
            .unwrap_or(-1);
        if !(0 < va && va < 1 << 32) {
            bail!("{path}: [strays] has {key}, not the address of a function");
        }
        let list: Option<Vec<i64>> = places
            .as_array()
            .filter(|a| !a.is_empty())
            .and_then(|a| a.iter().map(Value::as_integer).collect());
        let Some(list) = list else {
            bail!(
                "{path}: [strays] has {key} = {}, not a list of addresses",
                toml_text(places)
            );
        };
        out.insert(va as u32, list);
    }
    Ok(out)
}

/// How many of an override's args (its kinds in overrides.toml) are on the
/// stack: those not in a register or the x87 stack.
pub fn stack_args(args: &[String]) -> i64 {
    args.iter().filter(|a| !a.contains('=')).count() as i64
}

/// The named globals and imports of `img`. Each global must be data of the
/// image, and every import must be in its import table: a missing one is a
/// mistake in overrides.toml (a misspelt name or another DLL).
pub fn names(path: &str, img: &Image) -> Res<Names> {
    let table = read(path)?;
    let named = globals_of(path, &table)?;
    for (n, (a, size)) in named.iter() {
        let sec = img.section_of(*a as u64);
        let same = sec.is_some_and(|s| {
            !s.executable
                && img
                    .section_of((*a + *size - 1) as u64)
                    .is_some_and(|e| std::ptr::eq(e, s))
        });
        if !same {
            bail!("{path}: global {n} at {a:08x} is not data of the image");
        }
    }
    let mut slots: FxMap<(String, String), &crate::pe::Import> = FxMap::default();
    for imp in &img.imports {
        let lower = imp.dll.to_lowercase();
        slots
            .entry((
                lower.strip_suffix(".dll").unwrap_or(&lower).to_string(),
                imp.name.clone(),
            ))
            .or_insert(imp);
    }
    let mut imports = OrdMap::new();
    for (n, (dll, exported)) in imports_of(path, &table)?.iter() {
        let Some(imp) = slots.get(&(dll.clone(), exported.clone())) else {
            bail!("{path}: import {dll}!{exported} is not in the image's import table");
        };
        imports.insert(n.clone(), (imp.dll.clone(), imp.iat));
    }
    let entries = load_table(path, &table)?
        .values()
        .map(|ov| (ov.name.clone(), ov.entry))
        .collect();
    Ok(Names {
        globals: named
            .iter()
            .map(|(n, (a, _))| (n.clone(), *a as u32))
            .collect(),
        imports,
        sizes: named
            .iter()
            .filter(|(_, (_, s))| *s != 4)
            .map(|(n, (_, s))| (n.clone(), *s as u32))
            .collect(),
        entries,
        tokens: Tokens::default(),
    })
}

/// The C++ header with `names`' constants (civ3/include/civ3/override.h includes
/// it as civ3_names.h). `what` says where they come from.
pub fn header(names: &Names, what: &str) -> String {
    header_in(names, what, "civ3")
}

/// header() of a module whose names are in namespace `ns` (`jgl::globals`, as
/// jgl/include/jgl/override.h includes jgl_names.h).
pub fn header_in(names: &Names, what: &str, ns: &str) -> String {
    fn sorted<'a, V>(m: &'a OrdMap<String, V>) -> Vec<(&'a String, &'a V)> {
        let mut v: Vec<_> = m.iter().collect();
        v.sort_by_key(|(n, _)| n.as_str());
        v
    }
    let mut out: Vec<String> = vec![
        format!("// Generated by the recompiler: {what}. Do not edit."),
        "#pragma once".into(),
        String::new(),
        "#include <cstdint>".into(),
        String::new(),
    ];
    // The waits' tokens' types (tokens_section), of the exe's code alone.
    if ns == "civ3" {
        out.extend(["#include \"platform/timer.h\"".into(), "#include \"platform/window.h\"".into(), String::new()]);
    }
    out.push(format!("namespace {ns}::globals {{"));
    out.extend(
        sorted(&names.globals)
            .iter()
            .map(|(n, a)| format!("inline constexpr uint32_t {n} = 0x{a:08x}u;")),
    );
    out.extend([
        format!("}} // namespace {ns}::globals"),
        String::new(),
        "// The IAT slots of the imports.".into(),
        format!("namespace {ns}::imports {{"),
    ]);
    out.extend(
        sorted(&names.imports)
            .iter()
            .map(|(n, (dll, a))| format!("inline constexpr uint32_t {n} = 0x{a:08x}u; // {dll}")),
    );
    out.extend([
        format!("}} // namespace {ns}::imports"),
        String::new(),
        "// The entries of the functions.".into(),
        format!("namespace {ns}::entries {{"),
    ]);
    out.extend(
        sorted(&names.entries)
            .iter()
            .map(|(n, a)| format!("inline constexpr uint32_t {n} = 0x{a:08x}u;")),
    );
    out.extend([format!("}} // namespace {ns}::entries"), String::new()]);
    if ns == "civ3" {
        out.push(tokens_section(&names.tokens, ns));
    }
    out.join("\n")
}

/// The proven waits' tokens (check_waits), for names.h: the spins', which only
/// `<ns>::spins::Proven` can make (platform::timer::Spin), and the rounds',
/// which only `<ns>::rounds::Proven` can make (platform::window::Round).
pub fn tokens_section(tokens: &Tokens, ns: &str) -> String {
    let mut out = vec![
        "// The tokens of the spins of the original that hand-written code waits out".to_string(),
        "// (platform::timer::wait_until), each proven against the original's code.".to_string(),
        format!("namespace {ns}::spins {{"),
        "struct Proven {".to_string(),
    ];
    out.extend(tokens.spins.iter().map(|(n, a)| format!("\tstatic constexpr platform::timer::Spin {n}{{0x{a:08x}u}};")));
    out.extend(["};".to_string(), format!("}} // namespace {ns}::spins"), String::new()]);
    out.extend([
        "// The tokens of the rounds of the original that hand-written code may wait".to_string(),
        "// out where they repeat (platform::window::frame_wait), each proven against".to_string(),
        "// the original's code.".to_string(),
        format!("namespace {ns}::rounds {{"),
        "struct Proven {".to_string(),
    ]);
    out.extend(tokens.rounds.iter().map(|(n, a)| format!("\tstatic constexpr platform::window::Round {n}{{0x{a:08x}u}};")));
    out.extend(["};".to_string(), format!("}} // namespace {ns}::rounds"), String::new()]);
    out.join("\n")
}

/// Names the functions that overrides.toml names as it does, in place of the
/// metadata's names, Ghidra's symbols: the generated code's comments and
/// registers.bin then show one name of each (unique.rs).
pub fn name_functions(prog: &mut Program, ovr: &Overrides) {
    for ov in ovr.values() {
        if let Some(f) = prog.functions.get_mut(&ov.entry) {
            f.name = ov.name.clone();
        }
    }
}

/// The instructions of `f` that can run: those its entry and resume points
/// reach, but not past a call to a function of `noreturn`.
pub fn runs<'f>(f: &'f Function, noreturn: &FxSet<u32>) -> Vec<&'f Insn> {
    let mut out = Vec::new();
    let mut seen = FxSet::default();
    let mut work: Vec<u32> = vec![f.entry];
    work.extend_from_slice(&f.resumes);
    while let Some(va) = work.pop() {
        let Some(b) = f.block(va) else { continue };
        if !seen.insert(b.start) {
            continue;
        }
        let mut ended = false;
        for ins in &b.insns {
            out.push(ins);
            if ins.i.flow_control() == F::Call
                && ins.i.op0_kind() == OK::NearBranch32
                && noreturn.contains(&(ins.i.near_branch_target() as u32))
            {
                ended = true;
                break;
            }
        }
        if !ended {
            work.extend_from_slice(&b.succs);
        }
    }
    out
}

/// Where the function's frame ends, by offset from its entry esp: past its
/// return address and the arguments its ret pops, and those of a function with
/// dead_args, which its callers never read. One that returns only through tail
/// jumps (map_reveal) pops what their targets pop, as a tail call leaves its
/// caller's arguments where the target's are.
pub fn frame_end(
    f: &Function,
    ov: &Override,
    noreturn: &FxSet<u32>,
    functions: &FxMap<u32, Function>,
) -> Res<i64> {
    Ok(4 + tail_popped(f, noreturn, functions)?
        + if ov.dead_args {
            4 * stack_args(&ov.args)
        } else {
            0
        })
}

/// popped(), or for a function without a ret that it reaches, what the functions
/// it tail-jumps to pop, where they agree.
pub fn tail_popped(
    f: &Function,
    noreturn: &FxSet<u32>,
    functions: &FxMap<u32, Function>,
) -> Res<i64> {
    let reached: FxSet<u32> = runs(f, noreturn).iter().map(|ins| ins.ip()).collect();
    if f.blocks
        .iter()
        .any(|b| b.kind == Kind::Ret && reached.contains(&b.last().ip()))
    {
        return popped(f, noreturn);
    }
    let tails: FxSet<u32> = f
        .blocks
        .iter()
        .filter(|b| b.kind == Kind::Tail && reached.contains(&b.last().ip()))
        .map(|b| b.target.unwrap())
        .collect();
    let known: Vec<u32> = tails
        .iter()
        .copied()
        .filter(|t| functions.contains_key(t))
        .collect();
    let mut ns: Vec<i64> = known
        .iter()
        .map(|t| popped(&functions[t], noreturn))
        .collect::<Res<_>>()?;
    ns.sort_unstable();
    ns.dedup();
    if ns.len() == 1 && tails.len() == known.len() {
        Ok(ns[0])
    } else {
        popped(f, noreturn)
    }
}

/// Refuses `dead_args` for a function whose callers might read its stack
/// arguments after it returns: one that pops them (`ret n`), whose address is
/// taken (a relocation to its entry) or that a tail jump reaches, or one with a
/// direct call after which the caller does not pop them in a straight line of
/// code (pushes, pops, `add`/`sub esp`) without reading them (a pop of one into
/// a register reads it). A call on that line, before the pop, may only be to a
/// function whose own stack arguments the caller pushed since: a hand-written
/// one's by its args, a recompiled one's those it addresses
/// (frame::arguments_end; the multiplayer start's initialize_map_music after
/// game_start_players). It reads no further.
pub fn check_dead_args(prog: &Program, overrides: &Overrides) -> Res<()> {
    let noreturn: FxSet<u32> = overrides
        .values()
        .filter(|ov| ov.noreturn)
        .map(|ov| ov.entry)
        .collect();
    let mut depths: Option<StackDepths> = None;
    let taken: FxSet<u32> = prog
        .img
        .relocs
        .iter()
        .map(|r| prog.img.u32(*r as u64))
        .collect();
    let mut sorted: Vec<&Override> = overrides.values().collect();
    sorted.sort_by_key(|ov| ov.entry);
    for ov in sorted {
        if !ov.dead_args {
            continue;
        }
        let va = ov.entry;
        let refuse = |why: String| {
            RecompileError(format!(
                "override {}: {va:08x} has dead_args, but {why}",
                ov.name
            ))
        };
        let size = 4 * stack_args(&ov.args);
        if popped(&prog.functions[&va], &noreturn)? != 0 {
            return Err(refuse("pops its arguments".into()));
        }
        if taken.contains(&va) {
            return Err(refuse("its address is taken".into()));
        }
        for caller in prog.funcs() {
            for b in &caller.blocks {
                if b.tails() && b.target == Some(va) {
                    return Err(refuse(format!("{:08x} jumps to it", b.last().ip())));
                }
                for (k, ins) in b.insns.iter().enumerate() {
                    if ins.mn() == M::Call
                        && ins.i.op0_kind() == OK::NearBranch32
                        && ins.i.near_branch_target() == va as u64
                    {
                        let why = pops_unread(
                            prog,
                            overrides,
                            &mut depths,
                            &noreturn,
                            caller,
                            b,
                            k + 1,
                            size,
                        )?;
                        if !why.is_empty() {
                            return Err(refuse(format!(
                                "after its call at {:08x} {why}",
                                ins.ip()
                            )));
                        }
                    }
                }
            }
        }
    }
    Ok(())
}

/// The bytes of stack arguments that a call of `target` may read, None if not known.
fn reads_of<'a>(
    prog: &'a Program,
    overrides: &Overrides,
    depths: &mut Option<StackDepths<'a>>,
    target: u32,
) -> Option<i64> {
    if let Some(ov) = overrides.get(&target) {
        if !ov.recompiled {
            return Some(4 * stack_args(&ov.args));
        }
    }
    let f = prog.functions.get(&target)?;
    let d = depths.get_or_insert_with(|| StackDepths::new(prog));
    frame::arguments_end(f, d).map(|end| end - 4)
}

/// Why the code from instruction k of block b on might read the `size` bytes of
/// arguments at esp before it pops them; "" if it cannot.
#[allow(clippy::too_many_arguments)]
fn pops_unread<'a>(
    prog: &'a Program,
    overrides: &Overrides,
    depths: &mut Option<StackDepths<'a>>,
    noreturn: &FxSet<u32>,
    caller: &Function,
    b: &crate::cfg::Block,
    k: usize,
    size: i64,
) -> Res<String> {
    let mut depth = 0i64; // bytes pushed since the call returned
    let mut seen = FxSet::default();
    let (mut b, mut k) = (b, k);
    loop {
        for ins in &b.insns[k..] {
            let i = &ins.i;
            for n in 0..i.op_count() {
                if i.op_kind(n) == OK::Memory
                    && (i.memory_base() == R::ESP || i.memory_index() == R::ESP)
                {
                    let disp = (i.memory_displacement64() as i64 ^ 0x80000000) - 0x80000000;
                    if i.memory_index() == R::ESP || (0 <= disp - depth && disp - depth < size) {
                        return Ok(format!("{:08x} reads them", ins.ip()));
                    }
                } else if i.op_kind(n) == OK::Register
                    && i.op_register(n) == R::ESP
                    && !(n == 0
                        && matches!(i.mnemonic(), M::Add | M::Sub)
                        && matches!(i.op1_kind(), OK::Immediate8to32 | OK::Immediate32))
                {
                    return Ok(format!("{:08x} uses esp", ins.ip()));
                }
            }
            let mn = i.mnemonic();
            if mn == M::Push {
                depth += 4;
            } else if mn == M::Pop {
                if 0 <= -depth && -depth < size {
                    return Ok(format!("{:08x} reads them", ins.ip()));
                }
                depth -= 4;
            } else if matches!(mn, M::Add | M::Sub) && i.op0_register() == R::ESP {
                let imm = (i.immediate(1) as i64 & 0xFFFFFFFF ^ 0x80000000) - 0x80000000;
                depth += if mn == M::Add { -imm } else { imm };
            } else if mn == M::Call {
                let n = if i.op0_kind() == OK::NearBranch32 {
                    reads_of(prog, overrides, depths, i.near_branch_target() as u32)
                } else {
                    None
                };
                if n.is_none_or(|n| n > depth) {
                    return Ok(format!("{:08x} calls code that may reach them", ins.ip()));
                }
                depth -= popped(&prog.functions[&(i.near_branch_target() as u32)], noreturn)?;
            }
            if depth <= -size {
                return Ok(String::new());
            }
            if depth < 0 {
                return Ok(format!("{:08x} pops them in part", ins.ip()));
            }
        }
        if !matches!(b.kind, Kind::Fall | Kind::Jmp)
            || b.succs.len() != 1
            || seen.contains(&b.succs[0])
        {
            return Ok(format!(
                "{:08x} branches before it pops them",
                b.last().ip()
            ));
        }
        seen.insert(b.start);
        b = caller.block(b.succs[0]).unwrap();
        k = 0;
    }
}

/// The hand-written functions of `tables` that do not keep their whole frame, by
/// entry, with the bytes of it that they keep (keeps_frame).
pub fn frame_keeps(tables: &[&Overrides]) -> FxMap<u32, Vec<(i64, i64)>> {
    let mut out = FxMap::default();
    for t in tables {
        for ov in t.values() {
            if !ov.recompiled && !ov.frame {
                out.insert(ov.entry, ov.keeps_frame.clone());
            }
        }
    }
    out
}

/// The argument bytes the function's `ret` pops, of the rets it can reach with
/// `noreturn` the functions that do not return (runs()); for a function that
/// reaches none (the C runtime's entry, which ends in exit), of all of them;
/// none for one that has none (fast_error_exit, which ends in ExitProcess).
pub fn popped(f: &Function, noreturn: &FxSet<u32>) -> Res<i64> {
    let reached: FxSet<u32> = runs(f, noreturn).iter().map(|ins| ins.ip()).collect();
    let rets: Vec<&crate::cfg::Block> = f.blocks.iter().filter(|b| b.kind == Kind::Ret).collect();
    if rets.is_empty() {
        return Ok(0);
    }
    let live: Vec<&&crate::cfg::Block> = rets
        .iter()
        .filter(|b| reached.contains(&b.last().ip()))
        .collect();
    let from: Vec<&&crate::cfg::Block> = if live.is_empty() {
        rets.iter().collect()
    } else {
        live
    };
    let mut ns: Vec<i64> = from
        .iter()
        .map(|b| {
            let i = &b.last().i;
            if i.op_count() != 0 {
                i.immediate(0) as i64
            } else {
                0
            }
        })
        .collect();
    ns.sort_unstable();
    ns.dedup();
    if ns.len() != 1 {
        bail!(
            "{:08x} returns with ret {}",
            f.entry,
            ns.iter().map(i64::to_string).collect::<Vec<_>>().join(", ")
        );
    }
    Ok(ns[0])
}

/// The functions that can run: those whose code the image's entry, an export, a
/// code pointer (in data or an immediate) or a switch table points into, and
/// those that they call or tail-jump to, and so on. The others only the function
/// discovery's metadata knows of, such as the C runtime's math entries that
/// nothing calls.
pub fn reachable(prog: &Program, owners: &FxMap<u32, Vec<u32>>) -> FxSet<u32> {
    let mut roots: FxSet<u32> = prog.code_pointers.clone();
    roots.extend(prog.img.export_addresses());
    roots.insert(prog.img.entry);
    for f in prog.functions.values() {
        for b in &f.blocks {
            if b.kind == Kind::Jmpi {
                if let Some(sw) = &b.switch {
                    roots.extend(sw.iter().copied());
                }
            }
        }
    }
    let mut work: Vec<u32> = Vec::new();
    for a in &roots {
        if let Some(fs) = owners.get(a) {
            work.extend_from_slice(fs);
        }
        if prog.functions.contains_key(a) {
            work.push(*a);
        }
    }
    let mut live = FxSet::default();
    while let Some(va) = work.pop() {
        let Some(f) = prog.functions.get(&va) else {
            continue;
        };
        if !live.insert(va) {
            continue;
        }
        work.extend_from_slice(&f.calls);
        work.extend(
            f.blocks
                .iter()
                .filter(|b| b.tails())
                .map(|b| b.target.unwrap()),
        );
    }
    live
}

/// Whether `f` is an entry that the scan for code pointers takes from within
/// `code`, the instructions of `fn` past its entry: at one of them, or inside
/// one, where the bytes it takes for a pointer happen to fall.
pub fn stray_of(prog: &Program, entry: u32, code: &[&Insn], f: i64) -> bool {
    let Ok(place) = u32::try_from(f) else {
        return false;
    };
    place != entry
        && prog.scanned.contains(&place)
        && code
            .iter()
            .any(|ins| ins.ip() <= place && (place as u64) < ins.ip() as u64 + ins.len() as u64)
}

/// Refuses a stray of [strays] (load_strays()) that is no entry the scan for code
/// pointers takes from its function's code, and one of a hand-written function,
/// whose `stray` has it.
pub fn check_strays(
    prog: &Program,
    strays: &OrdMap<u32, Vec<i64>>,
    overrides: &Overrides,
) -> Res<()> {
    let noreturn: FxSet<u32> = overrides
        .values()
        .filter(|ov| ov.noreturn)
        .map(|ov| ov.entry)
        .collect();
    let mut sorted: Vec<(&u32, &Vec<i64>)> = strays.iter().collect();
    sorted.sort_by_key(|(va, _)| **va);
    for (va, places) in sorted {
        let Some(f) = prog.functions.get(va) else {
            bail!("[strays] has {va:08x}, which is not the entry of a function");
        };
        if overrides.get(va).is_some_and(|ov| !ov.recompiled) {
            bail!("[strays] has {va:08x}, which is hand-written: its `stray` lists them");
        }
        let code = runs(f, &noreturn);
        for place in places {
            if !stray_of(prog, f.entry, &code, *place) {
                bail!(
                    "[strays]: {place:08x} is no entry that the scan for code pointers takes from {va:08x}'s code"
                );
            }
        }
    }
    Ok(())
}

/// Refuses overrides whose calling convention a hand-written function cannot
/// keep: it reads and writes the Cpu at its entry and return only. A `recompiled
/// = true` function, which the tester's layer of the platform may call, must
/// likewise take and return nothing in the flags and return to its caller. Runs after emit::analyze_flags and
/// emit::analyze_returns.
///
/// A function whose only resume points are __except blocks and catch
/// continuations is accepted, without them: only exception dispatch enters
/// those, and guest exceptions are never dispatched (the HLE traps in
/// RaiseException and RtlUnwind, and a fault traps; docs/ARCHITECTURE.md,
/// "Calls"), so no filter or handler of its __try blocks can run. The
/// hand-written function leaves its __try blocks out, and the recompiled copies
/// of its filters, which _except_handler3 alone calls, stay unreachable. A setjmp
/// return is still refused: longjmp reaches it.
///
/// Code past a call to a function that never returns (exit) is not the
/// function's either: its CFG runs on into what follows, which can be the next
/// function (arena_alloc), but the original never gets there. Nor is it another
/// function's whose CFG runs on into a hand-written one past such a call
/// (error_message's into save_read_magic): that copy never runs.
///
/// Code shared with a function that is hand-written too keeps no recompiled
/// copy, and one that nothing can reach (reachable()) keeps one that never runs.
pub fn check(prog: &Program, overrides: &Overrides) -> Res<()> {
    let noreturn: FxSet<u32> = overrides
        .values()
        .filter(|ov| ov.noreturn)
        .map(|ov| ov.entry)
        .collect();
    // Instruction -> functions whose CFG has it.
    let mut owners: FxMap<u32, Vec<u32>> = FxMap::default();
    if overrides.values().any(|ov| !ov.recompiled) {
        for f in prog.functions.values() {
            for ins in f.insns() {
                let at = owners.entry(ins.ip()).or_default();
                if !at.contains(&f.entry) {
                    at.push(f.entry);
                }
            }
        }
    }
    let hand_written: FxSet<u32> = overrides
        .values()
        .filter(|ov| !ov.recompiled)
        .map(|ov| ov.entry)
        .collect();
    let live = reachable(prog, &owners);
    // Instruction -> functions that can run it, short of what follows their
    // calls of a function that never returns.
    let mut running: FxMap<u32, Vec<u32>> = FxMap::default();
    if overrides.values().any(|ov| !ov.recompiled) {
        for f in prog.functions.values() {
            for ins in runs(f, &noreturn) {
                let at = running.entry(ins.ip()).or_default();
                if !at.contains(&f.entry) {
                    at.push(f.entry);
                }
            }
        }
    }
    let join_flags = |va: u32| crate::lift::flag_names(prog.flag_entry_funcs[&va]).join(", ");
    let mut sorted: Vec<&Override> = overrides.values().collect();
    sorted.sort_by_key(|ov| ov.entry);
    for ov in sorted {
        let va = ov.entry;
        let Some(f) = prog.functions.get(&va) else {
            bail!(
                "override {}: {va:08x} is not the entry of a function",
                ov.name
            );
        };
        let far = prog.far_rets.iter().any(|(fun, _)| *fun == va);
        if ov.recompiled {
            let why = if prog.flag_entry_funcs.contains_key(&va) {
                Some(format!("reads {} on entry", join_flags(va)))
            } else if prog.flag_return_funcs.contains(&va) {
                Some("returns a result in the flags".to_string())
            } else if far || prog.return_frames.contains(&va) {
                Some("does not always return to its caller".to_string())
            } else {
                None
            };
            if let Some(why) = why {
                bail!(
                    "recompiled {}: {va:08x} {why}, which a hand-written caller cannot handle",
                    ov.name
                );
            }
            continue;
        }
        let eh: FxSet<u32> = f.eh_resumes.iter().copied().collect();
        let mut why = if prog.flag_entry_funcs.contains_key(&va) {
            Some(format!("reads {} on entry", join_flags(va)))
        } else if prog.flag_return_funcs.contains(&va) {
            Some("returns a result in the flags".to_string())
        } else if far {
            Some("returns through another stack slot than its caller's".to_string())
        } else if prog.return_frames.contains(&va) {
            Some("can be left by a callee's return through another stack slot".to_string())
        } else if f.resumes.iter().any(|r| !eh.contains(r)) {
            Some("has resume points that non-local jumps enter".to_string())
        } else {
            None
        };
        if why.is_none() {
            // Code of the function that another function's CFG also holds:
            // that copy would be recompiled. The filters of its own scope
            // table may share it (the CRT entry's falls through from its
            // code), as they stay unreachable, below, and so may functions
            // that are hand-written too or that nothing reaches. So may the
            // entries of its `stray`: data that the scan for code pointers
            // takes for pointers into it, whose copies never run.
            let insns = runs(f, &noreturn);
            for place in &ov.strays {
                if !stray_of(prog, va, &insns, *place) {
                    bail!(
                        "override {}: its stray {place:08x} is no entry that the scan for code pointers takes from its code",
                        ov.name
                    );
                }
            }
            let mut shared: FxSet<u32> = FxSet::default();
            for ins in &insns {
                shared.extend(running.get(&ins.ip()).into_iter().flatten().copied());
            }
            let mut shared: Vec<u32> = shared
                .into_iter()
                .filter(|o| {
                    *o != va
                        && !f.eh_filters.contains(o)
                        && !hand_written.contains(o)
                        && !ov.strays.contains(&(*o as i64))
                        && live.contains(o)
                })
                .collect();
            shared.sort_unstable();
            if !shared.is_empty() {
                let listed: Vec<String> =
                    shared.iter().take(4).map(|o| format!("{o:08x}")).collect();
                why = Some(format!("shares code with {}", listed.join(", ")));
            }
        }
        if let Some(why) = why {
            bail!(
                "override {}: {va:08x} {why}, which a hand-written function cannot do",
                ov.name
            );
        }
    }
    Ok(())
}

/// data/reads.toml's list of the merges that change the game.
fn game_reads() -> Res<FxSet<i64>> {
    let path = data_dir().join("reads.toml");
    let path = path_str(&path);
    let bytes = read_file(&path)?;
    let table = parse_table(&String::from_utf8_lossy(&bytes))
        .map_err(|e| RecompileError(format!("{path}: {e}")))?;
    Ok(table
        .get("game")
        .and_then(Value::as_array)
        .map(|a| a.iter().filter_map(Value::as_integer).collect())
        .unwrap_or_default())
}

/// Refuses a hand-written function whose result is a bool in al, a word in ax or
/// none when its callers read more of eax as a value (registers.rs's known
/// reads): what they read after an indirect call that might reach it is any
/// function's (maybe), and a push that only reserves a slot does not read it.
/// Nor does a merge of an upper part with a lower one the code wrote since (`mov
/// al, [m]; mov ecx, eax; and ecx, 0FFh`), unless data/reads.toml has it among
/// the merges that change the game (docs/re/stack.md).
pub fn check_returns(overrides: &Overrides, res: &Analysis) -> Res<()> {
    let eax = registers::mask(R::EAX);
    let game = game_reads()?;
    let mut sorted: Vec<&Override> = overrides.values().collect();
    sorted.sort_by_key(|ov| ov.entry);
    for ov in sorted {
        let va = ov.entry;
        let returned = match ov.returns.as_str() {
            "al" => registers::mask(R::AL),
            "ax" => registers::mask(R::AX),
            "none" => 0,
            _ => continue,
        };
        if ov.recompiled || !res.ret.contains_key(&va) {
            continue;
        }
        let mut read =
            ((res.ret[&va] >> registers::VALUE_KNOWN) as u32) & registers::ALL & eax & !returned;
        if read != 0 {
            let (mut merged, mut other) = (0, 0);
            for ((_, ip, how), parts) in res.trace(va, read, &FxSet::default(), true) {
                if how == How::Merge && !game.contains(&(ip as i64)) {
                    merged |= parts;
                } else {
                    other |= parts;
                }
            }
            read &= !(merged & !other);
        }
        if read != 0 {
            bail!(
                "override {}: {va:08x} returns {}, but its callers read {} after it",
                ov.name,
                ov.returns,
                registers::names(read).join(", ")
            );
        }
    }
    Ok(())
}

/// The tokens of the waits that `overrides` declare (Wait), each proven against the
/// original's code: (`<function>_<wait>`, the address of its cycle's first block),
/// the spins' and the rounds', each sorted by name. The build refuses a wait that
/// is not proven (docs/ARCHITECTURE.md, "Spins waited out" and "Repeated rounds
/// waited out"). Of both kinds, its function is hand-written, each of its
/// addresses starts a block of the function, no block is named twice, and each
/// block has an edge to the next, the last to the first. Then a spin's cycle is
/// check_spin's and a round's check_round's, and neither carries anything from
/// round to round in the registers or the flags (carried); a round's loops, the
/// ways the original may go round between two of its rounds, are
/// check_loops'.
pub fn check_waits<'a>(prog: &Program, overrides: impl IntoIterator<Item = &'a Override>) -> Res<Tokens> {
    let mut out = Tokens::default();
    for ov in overrides {
        for w in &ov.waits {
            let refuse = |why: String| RecompileError(format!("override {}: its wait {} {why}", ov.name, w.name));
            if ov.recompiled {
                return Err(refuse("is of a recompiled function: only a hand-written one waits".into()));
            }
            let Some(f) = prog.functions.get(&ov.entry) else {
                return Err(refuse(format!("is of {:08x}, which is not the entry of a function", ov.entry)));
            };
            let mut blocks = Vec::new();
            for (k, va) in w.blocks.iter().enumerate() {
                if w.blocks[..k].contains(va) {
                    return Err(refuse(format!("names {va:08x} twice")));
                }
                let Some(b) = f.block(*va) else {
                    return Err(refuse(format!("names {va:08x}, which starts no block of {:08x}", ov.entry)));
                };
                blocks.push(b);
            }
            for (k, b) in blocks.iter().enumerate() {
                let next = w.blocks[(k + 1) % w.blocks.len()];
                if !matches!(b.kind, Kind::Fall | Kind::Jmp | Kind::Jcc) || !b.succs.contains(&next) {
                    return Err(refuse(format!("has no edge from {:08x} to {next:08x}", b.start)));
                }
            }
            match &w.kind {
                WaitKind::Spin { clock } => check_spin(prog, f, &blocks, clock).map_err(refuse)?,
                WaitKind::Round => check_round(prog, &blocks).map_err(refuse)?,
            }
            if let Some(why) = carried(&blocks, w.is_round()) {
                return Err(refuse(why));
            }
            if w.is_round() {
                check_loops(prog, f, &blocks).map_err(refuse)?;
            }
            let token = (w.token(&ov.name), w.blocks[0]);
            if w.is_round() { out.rounds.push(token) } else { out.spins.push(token) }
        }
    }
    out.spins.sort();
    out.rounds.sort();
    Ok(out)
}

/// A string, I/O or x87 store instruction, which no cycle has: why, if `ins` is one.
fn string_io_or_x87_store(ins: &Insn) -> Option<String> {
    let i = &ins.i;
    let name = ins.mn_name();
    let x87_store = ["fst", "fist", "fbstp", "fnst", "fsave", "fnsave", "fxsave"].iter().any(|p| name.starts_with(p));
    let io = matches!(i.mnemonic(), M::In | M::Out | M::Insb | M::Insw | M::Insd | M::Outsb | M::Outsw | M::Outsd);
    (i.is_string_instruction() || io || x87_store).then(|| format!("has {:08x} {name}, a string, I/O or x87 store instruction", ins.ip()))
}

/// A spin's cycle (docs/ARCHITECTURE.md, "Spins waited out"), strict on purpose:
///
/// - it queries the clock once a round: its one call is of the `clock` import's IAT
///   slot, `call [slot]` or `call r` with every write of r that reaches the call a
///   `mov r, [slot]` (a call between them writes eax, ecx and edx), and it calls
///   nothing else;
/// - nothing in it writes memory but that call's push of its return address, and
///   none of it is a string, I/O, interrupt or x87 store instruction, or jumps
///   through a pointer or out of the function;
/// - nothing but the call writes esp (carried), which a call of a stdcall import
///   without arguments leaves where it was.
///
/// One rotation is enough (carried): every round starts from the same registers
/// and flags as the one before, and reads the same memory, as the cycle writes
/// none. So each round is a function of the clock's answer alone, and a wait that
/// moves the clock on to where the cycle's last round reads it skips only rounds
/// that do nothing.
fn check_spin(prog: &Program, f: &Function, blocks: &[&crate::cfg::Block], clock: &str) -> Result<(), String> {
    let slots: Vec<u32> = prog.img.imports.iter().filter(|i| i.name == clock).map(|i| i.iat).collect();
    let [slot] = slots[..] else {
        return Err(format!("polls {clock}, which the image imports {} times, not once", slots.len()));
    };
    let mut queries = 0;
    for b in blocks {
        for (k, ins) in b.insns.iter().enumerate() {
            let i = &ins.i;
            let at = ins.ip();
            let name = ins.mn_name();
            if let Some(why) = string_io_or_x87_store(ins) {
                return Err(why);
            }
            let call = match i.flow_control() {
                F::Next | F::ConditionalBranch | F::UnconditionalBranch => false,
                F::IndirectCall => true,
                _ => return Err(format!("has {at:08x} {name}, which calls or jumps away")),
            };
            if call {
                let polls = absolute(i, slot)
                    || (i.op0_kind() == OK::Register
                        && i.op0_register().size() == 4
                        && loads_only(f, b, k, i.op0_register(), &|d| {
                            d.mnemonic() == M::Mov
                                && d.op0_kind() == OK::Register
                                && d.op0_register() == i.op0_register()
                                && d.op1_kind() == OK::Memory
                                && absolute(d, slot)
                        }));
                if !polls {
                    return Err(format!("has {at:08x} {name}, a call of other than {clock}'s slot {slot:08x}"));
                }
                queries += 1;
            }
            let writes = with_info(i, |info| {
                info.used_memory().iter().filter(|m| is_write_access(m.access())).any(|m| !(call && top_of_stack(m, 4)))
            });
            if writes {
                return Err(format!("has {at:08x} {name}, which writes memory"));
            }
        }
    }
    if queries != 1 {
        return Err(format!("queries {clock} {queries} times a round, not once"));
    }
    Ok(())
}

/// Whether the memory operand `m` is the `size` bytes just below esp, which a
/// push or a call's return address takes.
fn top_of_stack(m: &iced_x86::UsedMemory, size: u64) -> bool {
    m.base() == R::ESP && m.index() == R::None && m.displacement() as u32 == (size as u32).wrapping_neg() && m.memory_size().size() as u64 == size
}

/// A round's cycle (docs/ARCHITECTURE.md, "Repeated rounds waited out"), which
/// redraws: it calls what it likes, but keeps nothing of its own between rounds.
/// Strict on purpose, refusing anything else:
///
/// - no instruction in it writes memory but a push at the new top of the stack and
///   a call's return address, nor is a string, I/O, interrupt or x87 store
///   instruction, nor reads memory below esp (dead stack); nothing jumps away but a
///   call that returns (a direct one of a function that returns, an indirect one,
///   which the CFG takes to return, as the original's run does);
/// - esp at the end of a round is where it was at its start, and never above it:
///   walked in the declared order, a push takes its operand's size, a direct call
///   pops what all of its callee's returns pop (StackDepths::callee_pops) and a
///   call of an import what the import pops (StackDepths::call_pops), refused where
///   either is not known; an indirect call of other than an import is taken where
///   no argument was pushed for it since the round's start or the last call, and
///   pops none (a callee that pops any is given arguments it does not take, and
///   the hand-written code's calls trap at it: civ3/include/civ3/hand_written.h,
///   detail::check_pops); `add esp, <n>` pops n; nothing else writes esp (no pop,
///   no `sub esp`, no `mov` or `lea` of it).
///
/// With carried, which takes every call to write eax, ecx, edx and the flags and
/// nothing else (callee-saved registers survive a call, the calling convention
/// the proof relies on, as the spins' does), and check_loops, which holds every
/// other way round between two rounds to the same, each round starts from the
/// same registers, flags and esp as the one before, and the cycle's own
/// instructions write no memory that a later round reads but what each round
/// writes anew below esp. So a round is a function of memory, the clock and the
/// input alone, which is what makes "the next round repeats this one" a question
/// of memory, the screen and the effects (platform::window::frame_wait's repeat
/// check).
fn check_round(prog: &Program, blocks: &[&crate::cfg::Block]) -> Result<(), String> {
    let mut depths = StackDepths::new(prog);
    // esp from the round's start, and the bytes pushed since the round's start or
    // the last call: the arguments of the next call.
    let (mut depth, mut pushed) = (0i64, 0i64);
    for b in blocks {
        for ins in &b.insns {
            let i = &ins.i;
            let at = ins.ip();
            let name = ins.mn_name();
            if let Some(why) = string_io_or_x87_store(ins) {
                return Err(why);
            }
            let call = returning_call(prog, ins)?;
            let push = i.mnemonic() == M::Push;
            let size = if push { stack_bytes(i) } else { 4 };
            let (writes, below) = with_info(i, |info| {
                let writes = info.used_memory().iter().filter(|m| is_write_access(m.access())).any(|m| !((call || push) && top_of_stack(m, size as u64)));
                let below = info.used_memory().iter().any(|m| {
                    !is_write_access(m.access()) && (m.index() == R::ESP || (m.base() == R::ESP && (m.displacement() as u32 as i32) < 0))
                });
                (writes, below)
            });
            if writes {
                return Err(format!("has {at:08x} {name}, which writes memory"));
            }
            if below {
                return Err(format!("has {at:08x} {name}, which reads below esp"));
            }
            (depth, pushed) = esp_step(prog, &mut depths, ins, depth, pushed, false)?;
            if depth > 0 {
                return Err(format!("has {at:08x} {name}, which leaves esp {depth} bytes above where the round started"));
            }
        }
    }
    if depth != 0 {
        return Err(format!("leaves esp {} bytes below where the round started", -depth));
    }
    Ok(())
}

/// Whether `ins` is a call, refusing what jumps away: nothing but the next
/// instruction, a branch, a direct call of a function that returns and a call
/// through a pointer (which the CFG takes to return, as the original's run does).
fn returning_call(prog: &Program, ins: &Insn) -> Result<bool, String> {
    match ins.i.flow_control() {
        F::Next | F::ConditionalBranch | F::UnconditionalBranch => Ok(false),
        F::Call if prog.call_target_is_noreturn(ins) => Err(format!("has {:08x} {}, a call that does not return", ins.ip(), ins.mn_name())),
        F::Call | F::IndirectCall => Ok(true),
        _ => Err(format!("has {:08x} {}, which calls or jumps away", ins.ip(), ins.mn_name())),
    }
}

/// esp and the bytes pushed since the last call after `ins`, from `depth` and
/// `pushed` before it (check_round's rules): a push takes its operand's size, a
/// direct call or an import's pops what its returns pop (refused where that is
/// not known), a call through a pointer pops none and is taken only with no
/// arguments pushed for it, `add esp, <n>` pops n. Of a block outside the
/// declared cycle (`outer`), a pop of a register and `sub esp, <n>` too.
/// Anything else that writes esp is refused.
fn esp_step(prog: &Program, depths: &mut StackDepths, ins: &Insn, depth: i64, pushed: i64, outer: bool) -> Result<(i64, i64), String> {
    let i = &ins.i;
    let (at, name) = (ins.ip(), ins.mn_name());
    if matches!(i.flow_control(), F::Call | F::IndirectCall) {
        let pops = match depths.call_pops(i) {
            Some(n) => n,
            None => {
                let of_import = i.op0_kind() == OK::Memory
                    && i.memory_base() == R::None
                    && i.memory_index() == R::None
                    && prog.import_at(i.memory_displacement64()).is_some();
                if i.flow_control() != F::IndirectCall || of_import {
                    return Err(format!("has {at:08x} {name}, a call whose callee's pops are not known"));
                }
                if pushed != 0 {
                    return Err(format!("has {at:08x} {name}, a call through a pointer with {pushed} bytes of arguments, whose pops are not known"));
                }
                0
            }
        };
        return Ok((depth + pops, 0));
    }
    if i.mnemonic() == M::Push {
        let size = stack_bytes(i);
        return Ok((depth - size, pushed + size));
    }
    if !with_info(i, |info| info.used_registers().iter().any(|u| full32(u.register()) == R::ESP && is_write_access(u.access()))) {
        return Ok((depth, pushed));
    }
    let imm = |m: M| {
        i.mnemonic() == m && i.op0_kind() == OK::Register && i.op0_register() == R::ESP && matches!(i.op1_kind(), OK::Immediate8to32 | OK::Immediate32)
    };
    if imm(M::Add) {
        return Ok((depth + crate::stack::signed32(i.immediate(1)), 0));
    }
    if outer && imm(M::Sub) {
        return Ok((depth - crate::stack::signed32(i.immediate(1)), pushed));
    }
    if outer && i.mnemonic() == M::Pop && i.op0_kind() == OK::Register && full32(i.op0_register()) != R::ESP {
        return Ok((depth + stack_bytes(i), (pushed - stack_bytes(i)).max(0)));
    }
    Err(format!("has {at:08x} {name}, which writes esp other than by a push, a call or add esp"))
}

/// The loops that a round's cycle is in: the blocks of `f` that are reachable
/// from the cycle and from which it is reachable (its strongly connected
/// component in the function's CFG), which the original may take between two
/// of its rounds, as the ranking's run takes its phases' loop (0x005896b9,
/// 0x0058966b, 0x00589673) back to its cycle. The repeat check compares memory,
/// the screen and the effects, not the registers, so between two consecutive
/// waits every way round must leave nothing else live as it found it:
///
/// - the blocks of the loops outside the cycle may write memory, which the
///   check sees, and call, but have no string, I/O or interrupt instruction, no
///   x87 instruction that moves the x87 stack or stores, no register but the
///   general-purpose ones and the flags (a memory operand's default segment, ds
///   or ss, read), and nothing that jumps away but calls that return;
/// - esp at the cycle's first block is where the round started on every way
///   round, followed through the loops from that block as check_round follows
///   it (and a pop of a register and `sub esp` outside the cycle); a block
///   reached at two depths is refused;
/// - with W every part of a register and every flag that an instruction of the
///   loops writes (a call writes eax, ecx, edx and the arithmetic flags), nothing
///   of W is live at the cycle's first block along the ways that stay in the
///   loops: a liveness to its fixed point over the loops' blocks and the edges
///   between them. An edge out of the loops does not count: what the code after
///   the loop reads is not carried from one round to the next.
///
/// So at two consecutive waits with the same memory, the registers outside W
/// hold what they held, as the loops never write them, and those in W are dead,
/// so that whichever way the original went round, the next pass repeats the
/// last.
fn check_loops(prog: &Program, f: &Function, cycle: &[&crate::cfg::Block]) -> Result<(), String> {
    let head = cycle[0].start;
    let in_cycle: FxSet<u32> = cycle.iter().map(|b| b.start).collect();
    let mut preds: FxMap<u32, Vec<u32>> = FxMap::default();
    for b in &f.blocks {
        for s in &b.succs {
            preds.entry(*s).or_default().push(b.start);
        }
    }
    let reach = |next: &dyn Fn(u32) -> Vec<u32>| -> FxSet<u32> {
        let mut seen: FxSet<u32> = FxSet::default();
        let mut work: Vec<u32> = in_cycle.iter().copied().collect();
        while let Some(va) = work.pop() {
            if seen.insert(va) {
                work.extend(next(va));
            }
        }
        seen
    };
    let forward = reach(&|va| f.block(va).map(|b| b.succs.iter().copied().filter(|s| f.has_block(*s)).collect()).unwrap_or_default());
    let backward = reach(&|va| preds.get(&va).cloned().unwrap_or_default());
    let mut loops: Vec<u32> = forward.intersection(&backward).copied().collect();
    loops.sort_unstable();
    let in_loops: FxSet<u32> = loops.iter().copied().collect();
    // The blocks outside the cycle.
    for va in loops.iter().filter(|va| !in_cycle.contains(va)) {
        for ins in &f.block(*va).unwrap().insns {
            let i = &ins.i;
            let (at, name) = (ins.ip(), ins.mn_name());
            if let Some(why) = string_io_or_x87_store(ins) {
                return Err(why);
            }
            if i.fpu_stack_increment_info().increment() != 0 || i.fpu_stack_increment_info().conditional() {
                return Err(format!("has {at:08x} {name}, which moves the x87 stack"));
            }
            returning_call(prog, ins)?;
            if let Some(why) = other_register(ins) {
                return Err(why);
            }
        }
    }
    // esp on every way round.
    let mut depths = StackDepths::new(prog);
    let mut at: FxMap<u32, (i64, i64)> = FxMap::default();
    at.insert(head, (0, 0));
    let mut work = vec![head];
    while let Some(va) = work.pop() {
        let b = f.block(va).unwrap();
        let (mut depth, mut pushed) = at[&va];
        for ins in &b.insns {
            (depth, pushed) = esp_step(prog, &mut depths, ins, depth, pushed, !in_cycle.contains(&va))?;
        }
        for s in b.succs.iter().filter(|s| in_loops.contains(s)) {
            if *s == head {
                if depth != 0 {
                    return Err(format!("comes back to {head:08x} from {va:08x} with esp {} bytes from where the round started", -depth));
                }
                continue;
            }
            match at.get(s) {
                Some(&(d, _)) if d != depth => {
                    return Err(format!("reaches {s:08x} with esp at two depths, {} and {} bytes below where the round started", -d, -depth));
                }
                Some(_) => {}
                None => {
                    at.insert(*s, (depth, pushed));
                    work.push(*s);
                }
            }
        }
    }
    // What the loops write, and what is live at the cycle's first block.
    let effect = |ins: &Insn| -> (u64, u64, u64) {
        let i = &ins.i;
        let (mut reads, mut kills, mut writes) = (0u64, 0u64, 0u64);
        with_info(i, |info| {
            for u in info.used_registers().iter().filter(|u| u.register().is_gpr()) {
                let bits = part_bits(u.register());
                if full32(u.register()) == R::ESP {
                    continue;
                }
                if matches!(u.access(), iced_x86::OpAccess::Read | iced_x86::OpAccess::CondRead | iced_x86::OpAccess::ReadWrite | iced_x86::OpAccess::ReadCondWrite) {
                    reads |= bits;
                }
                if matches!(u.access(), iced_x86::OpAccess::Write | iced_x86::OpAccess::ReadWrite) {
                    kills |= bits;
                }
                if is_write_access(u.access()) {
                    writes |= bits;
                }
            }
        });
        reads |= flag_bits(i.rflags_read());
        kills |= flag_bits(i.rflags_written() | i.rflags_cleared() | i.rflags_set() | i.rflags_undefined());
        writes |= flag_bits(i.rflags_modified());
        if matches!(i.flow_control(), F::Call | F::IndirectCall) {
            let scratch = part_bits(R::EAX) | part_bits(R::ECX) | part_bits(R::EDX) | flag_bits(CALL_FLAGS);
            kills |= scratch;
            writes |= scratch;
        }
        (reads, kills, writes)
    };
    let mut written = 0u64;
    for va in &loops {
        for ins in &f.block(*va).unwrap().insns {
            written |= effect(ins).2;
        }
    }
    // Each block's live parts at its start, with an instruction that reads each.
    let mut live_in: FxMap<u32, (u64, [u32; 64])> = FxMap::default();
    loop {
        let mut changed = false;
        for va in loops.iter().rev() {
            let b = f.block(*va).unwrap();
            let (mut live, mut why) = (0u64, [0u32; 64]);
            for s in b.succs.iter().filter(|s| in_loops.contains(s)) {
                if let Some((l, w)) = live_in.get(s) {
                    for bit in 0..64 {
                        if l >> bit & 1 != 0 && live >> bit & 1 == 0 {
                            why[bit] = w[bit];
                        }
                    }
                    live |= l;
                }
            }
            for ins in b.insns.iter().rev() {
                let (reads, kills, _) = effect(ins);
                live &= !kills;
                for bit in 0..64 {
                    if reads >> bit & 1 != 0 {
                        why[bit] = ins.ip();
                    }
                }
                live |= reads;
            }
            if live_in.get(va).is_none_or(|(l, _)| *l != live) {
                live_in.insert(*va, (live, why));
                changed = true;
            }
        }
        if !changed {
            break;
        }
    }
    let (live, why) = live_in.get(&head).copied().unwrap_or((0, [0; 64]));
    let carried = live & written;
    if carried != 0 {
        let bit = carried.trailing_zeros() as usize;
        let reader = why[bit];
        let name = prog.decode(reader as u64).map_or("?", |ins| ins.mn_name());
        return Err(format!(
            "has {reader:08x} {name}, which reads {} that a way round through the loops the cycle is in ({}) carries from one round to the next",
            part_name(bit),
            loops.iter().map(|va| format!("{va:08x}")).collect::<Vec<_>>().join(", ")
        ));
    }
    Ok(())
}

/// The general-purpose registers in check_loops' bit sets, in the order of their
/// parts' bits: three a register (its low byte, its second byte, its upper
/// half), then the flags.
const GPRS: [R; 8] = [R::EAX, R::ECX, R::EDX, R::EBX, R::ESP, R::EBP, R::ESI, R::EDI];
const FLAGS: [(u32, &str); 7] = {
    use iced_x86::RflagsBits as B;
    [(B::CF, "cf"), (B::PF, "pf"), (B::AF, "af"), (B::ZF, "zf"), (B::SF, "sf"), (B::OF, "of"), (B::DF, "df")]
};

fn part_bits(r: R) -> u64 {
    let (full, mask) = gpr_part(r);
    let k = GPRS.iter().position(|g| *g == full).unwrap_or(0) as u64;
    u64::from(mask) << (3 * k)
}

fn flag_bits(flags: u32) -> u64 {
    FLAGS.iter().enumerate().filter(|(_, (f, _))| flags & f != 0).fold(0, |a, (k, _)| a | 1 << (24 + k))
}

fn part_name(bit: usize) -> String {
    if bit >= 24 {
        return FLAGS[bit - 24].1.to_string();
    }
    let r = crate::cfg::register_name(GPRS[bit / 3]);
    match bit % 3 {
        0 => format!("{r}[0:7]"),
        1 => format!("{r}[8:15]"),
        _ => format!("{r}[16:31]"),
    }
}

/// Why `ins` uses a register but the general-purpose ones and the flags (a
/// memory operand's default segment, ds or ss, read): None if it does not.
fn other_register(ins: &Insn) -> Option<String> {
    use iced_x86::OpAccess as A;
    let (at, name) = (ins.ip(), ins.mn_name());
    with_info(&ins.i, |info| {
        for u in info.used_registers() {
            let r = u.register();
            if r.is_gpr() {
                continue;
            }
            let segment = matches!(r, R::DS | R::SS) && u.access() == A::Read && info.used_memory().iter().any(|m| m.segment() == r);
            if !segment {
                return Some(format!("has {at:08x} {name}, which uses {}", crate::cfg::register_name(r)));
            }
        }
        None
    })
}

/// Bytes a push moves esp by (segment registers take 4), as stack.rs counts them.
fn stack_bytes(i: &iced_x86::Instruction) -> i64 {
    match i.op0_kind() {
        OK::Register => {
            let r = i.op0_register();
            if r.is_segment_register() { 4 } else { r.size() as i64 }
        }
        OK::Memory => i.memory_size().size() as i64,
        OK::Immediate16 | OK::Immediate8to16 => 2,
        _ => 4,
    }
}

/// The flags that a round's call writes, as the game's callees do: the
/// arithmetic ones (a callee leaves the direction flag clear, as it finds it).
const CALL_FLAGS: u32 = {
    use iced_x86::RflagsBits as B;
    B::CF | B::PF | B::AF | B::ZF | B::SF | B::OF
};

/// The parts of a general-purpose register that `r` is: its full 32-bit
/// register and a mask of its low byte (1), its second byte (2) and its upper
/// half (4).
fn gpr_part(r: R) -> (R, u8) {
    let mask = if r.is_gpr32() {
        7
    } else if r.is_gpr16() {
        3
    } else if matches!(r, R::AH | R::CH | R::DH | R::BH) {
        2
    } else {
        1
    };
    (full32(r), mask)
}

/// Why a round of the cycle `blocks` (the declared order) would see what an
/// earlier round left in the registers or the flags, or uses what check_waits
/// does not reason about; None if it cannot. Walking one round in the declared
/// order from its first block, no part of a register that the cycle writes
/// anywhere is read before the round has written that part, and no flag that it
/// writes before the round has written it. Every call, direct or indirect (a
/// spin has only its clock's), writes eax, ecx and edx and nothing else:
/// callee-saved registers survive a call, the calling convention that the proof
/// relies on, and a callee is taken to read nothing of the round's registers but
/// what its own convention passes (`this` in ecx, which the round sets before
/// its calls of methods). A round's calls, of the game's code, write the
/// arithmetic flags too, as the lifter takes every call to (lift::flag_rw); a
/// spin's, of an import whose host code may leave the flags as it found them,
/// write none, so that a spin that reads a flag after its clock's call is
/// refused as before. It uses no register but the
/// general-purpose ones and the flags (a memory operand's default segment, ds or
/// ss, read only) and leaves the x87 stack alone. Of a spin (`round` false)
/// nothing but the call writes esp; of a round, check_round has followed esp
/// through its pushes, calls and `add esp`.
///
/// One rotation is enough: what the cycle writes is not live into its first
/// block, so every round starts from the same registers and flags as the one
/// before, and a loop that counts its rounds (`inc ebx; cmp ebx, 400`) is
/// refused.
fn carried(blocks: &[&crate::cfg::Block], round: bool) -> Option<String> {
    use iced_x86::OpAccess as A;
    let reads = |a: A| matches!(a, A::Read | A::CondRead | A::ReadWrite | A::ReadCondWrite);
    let covers = |a: A| matches!(a, A::Write | A::ReadWrite);
    let scratch = [R::EAX, R::ECX, R::EDX];
    // What the cycle writes anywhere, and the other checks first.
    let mut written: FxMap<R, u8> = FxMap::default();
    let mut flags_written = 0u32;
    for b in blocks {
        for ins in &b.insns {
            let i = &ins.i;
            let (at, name) = (ins.ip(), ins.mn_name());
            let call = matches!(i.flow_control(), F::Call | F::IndirectCall);
            if i.fpu_stack_increment_info().increment() != 0 || i.fpu_stack_increment_info().conditional() {
                return Some(format!("has {at:08x} {name}, which moves the x87 stack"));
            }
            let problem = with_info(i, |info| {
                for u in info.used_registers() {
                    let r = u.register();
                    if r.is_gpr() {
                        let (full, mask) = gpr_part(r);
                        if full == R::ESP {
                            if is_write_access(u.access()) && !call && !round {
                                return Some(format!("has {at:08x} {name}, which writes esp"));
                            }
                            continue;
                        }
                        if is_write_access(u.access()) {
                            *written.entry(full).or_default() |= mask;
                        }
                        continue;
                    }
                    // A memory operand's or the stack's default segment, read: the
                    // flat model's, which nothing here writes.
                    let segment = matches!(r, R::DS | R::SS)
                        && u.access() == A::Read
                        && info.used_memory().iter().any(|m| m.segment() == r);
                    if !segment {
                        return Some(format!("has {at:08x} {name}, which uses {}", crate::cfg::register_name(r)));
                    }
                }
                None
            });
            if problem.is_some() {
                return problem;
            }
            if call {
                for r in scratch {
                    *written.entry(r).or_default() |= 7;
                }
                if round {
                    flags_written |= CALL_FLAGS;
                }
            }
            flags_written |= i.rflags_modified();
        }
    }
    // One round, in order: a read of what the cycle writes must follow the round's
    // own write of it.
    let mut covered: FxMap<R, u8> = FxMap::default();
    let mut flags_covered = 0u32;
    for b in blocks {
        for ins in &b.insns {
            let i = &ins.i;
            let (at, name) = (ins.ip(), ins.mn_name());
            let early = i.rflags_read() & flags_written & !flags_covered;
            if early != 0 {
                use iced_x86::RflagsBits as B;
                let names: Vec<&str> = [(B::CF, "cf"), (B::PF, "pf"), (B::AF, "af"), (B::ZF, "zf"), (B::SF, "sf"), (B::OF, "of"), (B::DF, "df")]
                    .iter()
                    .filter(|(bit, _)| early & bit != 0)
                    .map(|(_, n)| *n)
                    .collect();
                return Some(format!("has {at:08x} {name}, which reads {} before the round writes it", names.join(", ")));
            }
            let read = with_info(i, |info| {
                info.used_registers()
                    .iter()
                    .filter(|u| u.register().is_gpr() && reads(u.access()))
                    .map(|u| gpr_part(u.register()))
                    .find(|(full, mask)| *full != R::ESP && written.get(full).copied().unwrap_or(0) & mask & !covered.get(full).copied().unwrap_or(0) != 0)
            });
            if let Some((full, _)) = read {
                return Some(format!(
                    "has {at:08x} {name}, which reads {} before the round writes it",
                    crate::cfg::register_name(full)
                ));
            }
            with_info(i, |info| {
                for u in info.used_registers().iter().filter(|u| u.register().is_gpr() && covers(u.access())) {
                    let (full, mask) = gpr_part(u.register());
                    *covered.entry(full).or_default() |= mask;
                }
            });
            if matches!(i.flow_control(), F::Call | F::IndirectCall) {
                for r in scratch {
                    *covered.entry(r).or_default() |= 7;
                }
                if round {
                    flags_covered |= CALL_FLAGS;
                }
            }
            flags_covered |= i.rflags_written() | i.rflags_cleared() | i.rflags_set() | i.rflags_undefined();
        }
    }
    None
}

/// Whether the memory operand of `i` is the dword at `slot`, absolute.
fn absolute(i: &iced_x86::Instruction, slot: u32) -> bool {
    (0..i.op_count()).any(|n| i.op_kind(n) == OK::Memory)
        && i.memory_base() == R::None
        && i.memory_index() == R::None
        && i.memory_displacement64() == u64::from(slot)
        && i.memory_size().size() == 4
}

/// Whether every write of `r` that reaches instruction `k` of block `b` of `f` is one
/// that `load` accepts: none reaches it from the function's entry or a resume point,
/// and a call on the way writes eax, ecx and edx, as callees do.
fn loads_only(f: &Function, b: &crate::cfg::Block, k: usize, r: R, load: &dyn Fn(&iced_x86::Instruction) -> bool) -> bool {
    let mut preds: FxMap<u32, Vec<u32>> = FxMap::default();
    for x in &f.blocks {
        for s in &x.succs {
            preds.entry(*s).or_default().push(x.start);
        }
    }
    let scratch = matches!(r, R::EAX | R::ECX | R::EDX);
    // The write of r that a backward walk over these instructions finds first, if any.
    let first_write = |insns: &[Insn]| -> Option<iced_x86::Instruction> {
        insns.iter().rev().map(|ins| ins.i).find(|i| {
            (scratch && matches!(i.flow_control(), F::Call | F::IndirectCall))
                || with_info(i, |info| info.used_registers().iter().any(|u| is_write_access(u.access()) && full32(u.register()) == r))
        })
    };
    if let Some(i) = first_write(&b.insns[..k]) {
        return load(&i);
    }
    let mut seen: FxSet<u32> = FxSet::default();
    let mut work: Vec<u32> = vec![b.start];
    while let Some(start) = work.pop() {
        if !seen.insert(start) {
            continue;
        }
        if start == f.entry || f.resumes.contains(&start) {
            return false;
        }
        let Some(ps) = preds.get(&start) else { return false };
        for p in ps {
            let pb = f.block(*p).unwrap();
            match first_write(&pb.insns) {
                Some(i) if !load(&i) => return false,
                Some(_) => {}
                None => work.push(pb.start),
            }
        }
    }
    true
}
