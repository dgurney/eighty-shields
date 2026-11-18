//! One name per address and one address per name, in each module: what
//! overrides.toml names a function or a global is named so wherever else the
//! checkout names that address, and no name is two things'.
//!
//! overrides.toml (civ3/, jgl/, and the tester's test-only ones) names each
//! function by its entry and each global by its address: load_table refuses a
//! name that is a function's and a global's, or an entry that is a global's
//! address, and globals_of two globals of one place but for a container's parts
//! and an `alias = { of, why }`, the same bytes' second name (a vtable the linker
//! folded). Here, against those names:
//! - the test-only overrides.toml, whose names of the game's places are the
//!   game's (check_test_only refuses a test-only function the game's has);
//! - the tester's tables that pair an address with a name (`(0x00443300,
//!   "game_building_kinds")`, its stubs' entries) in the generators' crates;
//! - the hand-written code's named constants of an address (`constexpr
//!   uint32_t campaign_entry_vtable = 0x00668d98`) in civ3/ and jgl/: one that
//!   overrides.toml names takes its name, or would be a second one. Their values
//!   can be numbers too (`stealth_attack = 0x10010000`, a flag that is also an
//!   address of jgl.dll), so one that overrides.toml does not name is counted,
//!   not refused, with the image's addresses that are no constant's (the
//!   comments' are left out);
//! - the recompiler's metadata, whose names are Ghidra's symbols (the C
//!   runtime's with the compiler's leading underscore, `_malloc` for malloc):
//!   where overrides.toml names an address its name is the one the generated
//!   code and the reports show (overrides::name_functions), so a metadata name
//!   is refused only where it is overrides.toml's name of another address.
//!
//! check() runs all of it (`recomp names`, a ctest test); load_table's part runs
//! wherever overrides.toml is read, and check_metadata's at every recompile.

use crate::bail;
use crate::metadata::Metadata;
use crate::module::{MODULES, Module};
use crate::overrides;
use crate::pe::Image;
use crate::util::{RecompileError, Res, path_str};
use regex::Regex;
use std::collections::BTreeMap;
use std::path::Path;

/// What a module's overrides.toml files name.
#[derive(Debug, Default)]
pub struct Named {
    /// Each named address's names and where the first is from: a function's
    /// one, a place's globals (a container and its first part, an alias).
    at: BTreeMap<u32, (Vec<String>, String)>,
    /// Each name's address.
    of: BTreeMap<String, u32>,
    /// The names of entries (the rest are globals').
    entries: BTreeMap<u32, String>,
}

impl Named {
    /// The names of the overrides.toml at `path`, checked against those already
    /// added (the game's, for the test-only file).
    pub fn add_file(&mut self, path: &str) -> Res<()> {
        let table = overrides::read(path)?;
        for (name, &(address, _)) in overrides::globals_of(path, &table)?.iter() {
            self.add(path, name, address as u32, false)?;
        }
        for ov in overrides::load_table(path, &table)?.values() {
            self.add(path, &ov.name, ov.entry, true)?;
        }
        Ok(())
    }

    fn add(&mut self, path: &str, name: &str, address: u32, entry: bool) -> Res<()> {
        if let Some(&other) = self.of.get(name).filter(|a| **a != address) {
            bail!("{path}: {name} is {address:#010x}, and {other:#010x} has that name too ({})", self.at[&other].1);
        }
        let place = self.at.entry(address).or_insert_with(|| (Vec::new(), path.to_owned()));
        if place.0.iter().any(|n| n == name) {
            return Ok(());
        }
        // A function's entry has one name, and no global is there; another file's
        // global is one of the place's names in the file that first names it,
        // where globals_of decides what else is there.
        let function = self.entries.get(&address);
        let elsewhere = place.1 != path;
        if let Some(other) = function.or(place.0.first().filter(|_| entry || elsewhere)) {
            bail!("{path}: {name} is {address:#010x}, which is {other} too ({}): give one thing one name", place.1);
        }
        place.0.push(name.to_owned());
        self.of.insert(name.to_owned(), address);
        if entry {
            self.entries.insert(address, name.to_owned());
        }
        Ok(())
    }

    fn names_at(&self, address: u32) -> Option<&[String]> {
        self.at.get(&address).map(|(n, _)| n.as_slice())
    }
}

/// The names of each module's overrides.toml files of the checkout at `root`:
/// the game's and the tester's test-only ones.
pub fn named(root: &Path) -> Res<Vec<Named>> {
    let mut out = Vec::new();
    for m in MODULES {
        let mut named = Named::default();
        for path in overrides_files(root, m) {
            if path.exists() {
                named.add_file(&path_str(&path))?;
            }
        }
        out.push(named);
    }
    Ok(out)
}

fn overrides_files(root: &Path, m: &Module) -> [std::path::PathBuf; 2] {
    let tester = root.join("tools").join("tester").join("overrides");
    let test_only = if m.is_exe() { tester.join("overrides.toml") } else { tester.join(m.folder).join("overrides.toml") };
    [root.join(m.folder).join("overrides.toml"), test_only]
}

/// Refuses a name of the metadata `meta` of the module named `named` that is
/// overrides.toml's name of another address of it.
pub fn check_metadata(path: &str, named: &Named, meta: &Metadata) -> Res<()> {
    let mut bad = Vec::new();
    for f in &meta.functions {
        let Some(name) = &f.name else { continue };
        if named.names_at(f.entry).is_some() {
            continue;
        }
        if let Some(&other) = named.of.get(name) {
            bad.push(format!("{name} at {:#010x} (overrides.toml's at {other:#010x})", f.entry));
        }
    }
    if !bad.is_empty() {
        bail!("{path}: names of other addresses of overrides.toml: {}", bad.join(", "));
    }
    Ok(())
}

/// A name the checkout pairs with an address, and where.
struct Pair {
    name: String,
    address: u32,
    at: String,
}

/// What check() counted of the hand-written code's literal addresses that it
/// does not check.
#[derive(Debug, Default, PartialEq, Eq)]
pub struct Counts {
    /// The names it checked: overrides.toml's, the tester's pairs', the constants'.
    pub checked: usize,
    /// Named constants whose value is an address of an image that overrides.toml
    /// does not name: an address or a number, which the value does not tell.
    pub unnamed: usize,
    /// Literals of an image's addresses in code that no constant names.
    pub bare: usize,
}

/// The pairs `(0x<address>, "<name>")` of a Rust source.
fn rust_pairs(path: &str, text: &str, out: &mut Vec<Pair>) {
    static PAIR: std::sync::OnceLock<Regex> = std::sync::OnceLock::new();
    let pair = PAIR.get_or_init(|| Regex::new(r#"\(\s*0x([0-9a-fA-F_]{6,10})\s*,\s*"([A-Za-z_][A-Za-z0-9_]*)""#).unwrap());
    for c in pair.captures_iter(text) {
        let Ok(address) = u32::from_str_radix(&c[1].replace('_', ""), 16) else { continue };
        let line = text[..c.get(0).unwrap().start()].matches('\n').count() + 1;
        out.push(Pair { name: c[2].to_owned(), address, at: format!("{path}:{line}") });
    }
}

/// A C++ source without its comments and the insides of its strings and
/// characters, which keeps its lines.
fn code_of(text: &str) -> String {
    let b = text.as_bytes();
    let mut out = String::with_capacity(text.len());
    let mut k = 0;
    while k < b.len() {
        let rest = &text[k..];
        if rest.starts_with("//") {
            let end = rest.find('\n').map_or(b.len(), |e| k + e);
            k = end;
        } else if let Some(inside) = rest.strip_prefix("/*") {
            let end = inside.find("*/").map_or(b.len(), |e| k + 2 + e + 2);
            out.extend(text[k..end].chars().filter(|c| *c == '\n'));
            k = end;
        } else if rest.starts_with("R\"") && let Some(open) = rest.find('(') {
            let close = format!("){}\"", &rest[2..open]);
            let end = rest[open..].find(&close).map_or(b.len(), |e| k + open + e + close.len());
            out.extend(text[k..end].chars().filter(|c| *c == '\n'));
            out.push_str("\"\"");
            k = end;
        } else if b[k] == b'"' || (b[k] == b'\'' && !(k > 0 && b[k - 1].is_ascii_alphanumeric())) {
            // A quote after a digit is a separator of it (0x00'40'00).
            let quote = b[k];
            let mut e = k + 1;
            while e < b.len() && b[e] != quote && b[e] != b'\n' {
                e += if b[e] == b'\\' { 2 } else { 1 };
            }
            out.push(quote as char);
            out.push(quote as char);
            k = (e + 1).min(b.len());
        } else {
            let c = rest.chars().next().unwrap();
            out.push(c);
            k += c.len_utf8();
        }
    }
    out
}

/// The named constants of an address of an image in a C++ source, and how many
/// other literals of one it has.
fn cpp_pairs(path: &str, text: &str, images: &[(usize, &Image)], out: &mut Vec<Pair>) -> usize {
    static LITERAL: std::sync::OnceLock<Regex> = std::sync::OnceLock::new();
    let literal = LITERAL.get_or_init(|| {
        Regex::new(r"(?:\b([A-Za-z_][A-Za-z0-9_]*)\s*(?:\[[^\]]*\]\s*)?=\s*\{?\s*)?\b0[xX]([0-9a-fA-F']{6,8})[uU]?\b").unwrap()
    });
    let code = code_of(text);
    let mut bare = 0;
    for c in literal.captures_iter(&code) {
        let Ok(address) = u32::from_str_radix(&c[2].replace('\'', ""), 16) else { continue };
        if !images.iter().any(|(_, img)| img.contains(address as u64)) {
            continue;
        }
        match c.get(1) {
            Some(name) => {
                let line = code[..name.start()].matches('\n').count() + 1;
                out.push(Pair { name: name.as_str().to_owned(), address, at: format!("{path}:{line}") });
            }
            None => bare += 1,
        }
    }
    bare
}

fn files_of(dir: &Path, ext: &[&str], skip: &[&str], out: &mut Vec<std::path::PathBuf>) {
    let Ok(entries) = std::fs::read_dir(dir) else { return };
    for e in entries.flatten() {
        let path = e.path();
        let name = e.file_name().to_string_lossy().into_owned();
        if path.is_dir() {
            if !skip.contains(&name.as_str()) {
                files_of(&path, ext, skip, out);
            }
        } else if ext.iter().any(|x| name.ends_with(x)) {
            out.push(path);
        }
    }
}

/// Checks the pairs against overrides.toml's names, `named` by module of
/// `images`, and against each other: a pair of an address overrides.toml names
/// has one of its names there; a pair's name is no other address's there, and
/// no other pair's; and `strict` pairs (the tester's) give an address one name.
/// The count of the named constants of an address overrides.toml does not name.
fn check_pairs(pairs: &[Pair], named: &[Named], images: &[(usize, &Image)], strict: bool) -> Res<usize> {
    let mut bad = Vec::new();
    let mut unnamed = 0;
    let mut by_name: BTreeMap<(usize, &str), (u32, &str)> = BTreeMap::new();
    let mut by_address: BTreeMap<(usize, u32), (&str, &str)> = BTreeMap::new();
    for p in pairs {
        let Some(&(module, _)) = images.iter().find(|(_, img)| img.contains(p.address as u64)) else { continue };
        let n = &named[module];
        if let Some(names) = n.names_at(p.address) {
            if !names.contains(&p.name) {
                bad.push(format!("{}: {} names {:#010x}, which overrides.toml names {}", p.at, p.name, p.address, names.join(" and ")));
            }
            continue;
        }
        if let Some(&other) = n.of.get(&p.name) {
            bad.push(format!("{}: {} names {:#010x}, but it is overrides.toml's name of {other:#010x}", p.at, p.name, p.address));
            continue;
        }
        if !strict {
            unnamed += 1;
            continue;
        }
        if let Some(&(other, at)) = by_name.get(&(module, p.name.as_str())).filter(|(a, _)| *a != p.address) {
            bad.push(format!("{}: {} names {:#010x}, and {other:#010x} at {at}", p.at, p.name, p.address));
        }
        if let Some(&(other, at)) = by_address.get(&(module, p.address)).filter(|(m, _)| *m != p.name) {
            bad.push(format!("{}: {} names {:#010x}, which {at} names {other}", p.at, p.name, p.address));
        }
        by_name.entry((module, &p.name)).or_insert((p.address, &p.at));
        by_address.entry((module, p.address)).or_insert((&p.name, &p.at));
    }
    if !bad.is_empty() {
        bad.sort();
        bail!("second names of addresses (give one thing one name, or an alias in overrides.toml's [globals]):\n  {}", bad.join("\n  "));
    }
    Ok(unnamed)
}

/// check()'s part of the sources, each as (its path, its text): `rust` the
/// generators' and `cpp` the hand-written code's.
pub fn check_sources(named: &[Named], images: &[(usize, &Image)], rust: &[(String, String)], cpp: &[(String, String)]) -> Res<Counts> {
    let mut pairs = Vec::new();
    for (path, text) in rust {
        rust_pairs(path, text, &mut pairs);
    }
    check_pairs(&pairs, named, images, true)?;
    let (mut constants, mut bare) = (Vec::new(), 0);
    for (path, text) in cpp {
        bare += cpp_pairs(path, text, images, &mut constants);
    }
    let unnamed = check_pairs(&constants, named, images, false)?;
    let checked = named.iter().map(|n| n.of.len()).sum::<usize>() + pairs.len() + constants.len() - unnamed;
    Ok(Counts { checked, unnamed, bare })
}

/// The whole check of the checkout at `root`, with each module's image
/// (`images`, as MODULES orders them) and metadata.
pub fn check(root: &Path, images: &[(usize, &Image)]) -> Res<Counts> {
    let named = named(root)?;
    for &(module, _) in images {
        let path = root.join("tools").join("tester").join("data").join(format!("{}.meta", MODULES[module].file));
        let path = path_str(&path);
        check_metadata(&path, &named[module], &Metadata::load(&path)?)?;
    }
    let read = |files: &[std::path::PathBuf]| -> Res<Vec<(String, String)>> {
        let mut files = files.to_vec();
        files.sort();
        files
            .iter()
            .map(|p| {
                let text = std::fs::read_to_string(p).map_err(|e| RecompileError(format!("{}: {e}", p.display())))?;
                Ok((path_str(p.strip_prefix(root).unwrap_or(p)), text))
            })
            .collect()
    };
    // The generators' crates, whose tables name the game's functions.
    let mut rust = Vec::new();
    let crates = root.join("tools").join("tester").join("crates");
    for e in std::fs::read_dir(&crates).map_err(|e| RecompileError(format!("{}: {e}", crates.display())))?.flatten() {
        if e.file_name().to_string_lossy().starts_with("gen") {
            files_of(&e.path().join("src"), &[".rs"], &[], &mut rust);
        }
    }
    let mut cpp = Vec::new();
    for m in MODULES {
        // Not the views' unit test, whose names are its own made-up places.
        files_of(&root.join(m.folder), &[".cpp", ".h"], &["test"], &mut cpp);
    }
    check_sources(&named, images, &read(&rust)?, &read(&cpp)?)
}

/// `recomp names <exe>`: check() of this checkout, with the exe and the
/// modules beside it.
pub fn main(argv: &[String]) -> i32 {
    let run = || -> Res<Counts> {
        let [exe] = argv else { bail!("usage: recomp names <exe>") };
        let mut images = Vec::new();
        for m in MODULES {
            let path = Path::new(exe).with_file_name(m.file);
            images.push(Image::load(&path_str(&path))?);
        }
        let images: Vec<(usize, &Image)> = images.iter().enumerate().collect();
        check(&crate::util::repo_root(), &images)
    };
    match run() {
        Ok(c) => {
            println!(
                "one name per address: {} names checked; {} named constants of an address overrides.toml does not name and {} literal addresses in the hand-written code, not checked",
                c.checked, c.unnamed, c.bare
            );
            0
        }
        Err(e) => {
            eprintln!("error: {e}");
            1
        }
    }
}
