//! The keys of the record of real games' values (ranges.rs, tools/tester/data/
//! ranges.bin): a function by its module and entry, and a global that a function's
//! state sets by the address of the global its overrides.toml key names and the
//! offset in it, so that renaming either keeps what the record holds of it.
//! Everything else that reads or writes the record names them as overrides.toml
//! does today: the sessions' records, the merge, the tester's check and `recomp
//! dump`. A key that no name of today's overrides.toml has prints as its address
//! (`@jgl.dll:0x1004e0a0`, `g:@0x00a1b2c4+0x4`), which reads back as the same key.

use crate::bail;
use crate::module::MODULES;
use crate::overrides;
use crate::util::{FxMap, Res};
use toml::{Table, Value};

/// An input of a function's record: a register or stack dword by its name, or a
/// dword of a global (its own bytes, up to a dword, at offset 0).
#[derive(Clone, Debug, PartialEq, Eq, PartialOrd, Ord, Hash)]
pub enum Input {
    Slot(String),
    Global { address: u32, offset: u32 },
}

#[derive(Default)]
struct Function {
    name: String,
    /// The key of each of its overrides.toml `globals`, by its text, and back.
    keys: FxMap<String, (u32, u32)>,
    texts: FxMap<(u32, u32), String>,
}

/// The names of the record's keys.
pub struct Keys {
    /// Today's functions, by (module, entry).
    functions: FxMap<(usize, u32), Function>,
    /// Each name that resolves to a function: today's, then an older table's.
    entries: FxMap<String, (usize, u32)>,
    /// Each module's global names that resolve to an address, today's then older ones'.
    globals: Vec<FxMap<String, u32>>,
    /// Each module's name of an address today: the least of the names that are no
    /// alias.
    names: Vec<FxMap<u32, String>>,
}

/// The module of a file name, as MODULES lists it.
pub fn module_index(file: &str) -> Option<usize> {
    MODULES.iter().position(|m| m.file.eq_ignore_ascii_case(file))
}

pub fn module_file(module: usize) -> &'static str {
    MODULES[module].file
}

fn hex(text: &str) -> Option<u32> {
    u32::from_str_radix(text.strip_prefix("0x")?, 16).ok()
}

/// Keys without names, which add() gives.
impl Default for Keys {
    fn default() -> Keys {
        Keys {
            functions: FxMap::default(),
            entries: FxMap::default(),
            globals: vec![FxMap::default(); MODULES.len()],
            names: vec![FxMap::default(); MODULES.len()],
        }
    }
}

impl Keys {
    /// The keys of the overrides.toml of each module of the checkout at `root` that
    /// has one.
    pub fn load(root: &std::path::Path) -> Res<Keys> {
        let mut keys = Keys::default();
        for (k, m) in MODULES.iter().enumerate() {
            let path = root.join(m.folder).join("overrides.toml");
            if path.exists() {
                let path = crate::util::path_str(&path);
                keys.add(k, &path, &overrides::read(&path)?)?;
            }
        }
        Ok(keys)
    }

    /// Today's names of a module, from its overrides.toml at `path`.
    pub fn add(&mut self, module: usize, path: &str, table: &Table) -> Res<()> {
        let places = overrides::globals_of(path, table)?;
        let aliases = overrides::aliases_of(table);
        for (name, &(address, _)) in places.iter() {
            self.globals[module].insert(name.clone(), address as u32);
            if !aliases.contains_key(name) {
                let least = self.names[module].entry(address as u32).or_insert_with(|| name.clone());
                if name < least {
                    *least = name.clone();
                }
            }
        }
        for ov in overrides::load_table(path, table)?.values() {
            let mut f = Function { name: ov.name.clone(), ..Function::default() };
            for (text, _) in &ov.globals {
                let (g, offset) = overrides::global_field(path, &ov.name, text)?;
                let key = (places.get(&g).expect("load_table checks its globals").0 as u32, offset as u32);
                if let Some(other) = f.texts.insert(key, text.clone()) {
                    bail!("{path}: [{}] sets {other} and {text}, which are one dword: give it one name", ov.name);
                }
                f.keys.insert(text.clone(), key);
            }
            self.entries.insert(ov.name.clone(), (module, ov.entry));
            self.functions.insert((module, ov.entry), f);
        }
        Ok(())
    }

    /// The names of an older overrides.toml of a module (`git show <commit>:civ3/
    /// overrides.toml`), for a record written then: each function and global that
    /// today's do not name resolves to its address there. Only their addresses are
    /// read, as the keys it had then may be another's than today's.
    pub fn add_older(&mut self, module: usize, path: &str, table: &Table) -> Res<()> {
        let address = |name: &str, spec: &Value| -> Res<u32> {
            match spec.get("address").and_then(Value::as_integer) {
                Some(a) if 0 < a && a < 1 << 32 => Ok(a as u32),
                _ => bail!("{path}: {name} has no address"),
            }
        };
        if let Some(globals) = table.get("globals").and_then(Value::as_table) {
            for (name, spec) in globals {
                let a = address(name, spec)?;
                self.globals[module].entry(name.clone()).or_insert(a);
            }
        }
        for (name, spec) in table {
            if overrides::RESERVED.contains(&name.as_str()) {
                continue;
            }
            let a = address(name, spec)?;
            self.entries.entry(name.clone()).or_insert((module, a));
        }
        Ok(())
    }

    /// The function that a record's text names.
    pub fn function(&self, text: &str) -> Option<(usize, u32)> {
        if let Some(rest) = text.strip_prefix('@') {
            let (file, entry) = rest.split_once(':')?;
            return Some((module_index(file)?, hex(entry)?));
        }
        self.entries.get(text).copied()
    }

    /// Whether today's overrides.toml has the function.
    pub fn has(&self, f: (usize, u32)) -> bool {
        self.functions.contains_key(&f)
    }

    /// A function's text: its name today, or its address.
    pub fn function_text(&self, module: usize, entry: u32) -> String {
        match self.functions.get(&(module, entry)) {
            Some(f) => f.name.clone(),
            None => format!("@{}:{entry:#010x}", module_file(module)),
        }
    }

    /// The input that a record's text names, of the function `(module, entry)`.
    pub fn input(&self, (module, entry): (usize, u32), text: &str) -> Option<Input> {
        let Some(global) = text.strip_prefix("g:") else {
            return Some(Input::Slot(text.to_owned()));
        };
        if let Some(&(address, offset)) = self.functions.get(&(module, entry)).and_then(|f| f.keys.get(global)) {
            return Some(Input::Global { address, offset });
        }
        let (name, offset) = match global.split_once('+') {
            Some((n, o)) => (n, u32::try_from(overrides::parse_int(o)?).ok()?),
            None => (global, 0),
        };
        let address = match name.strip_prefix('@') {
            Some(a) => hex(a)?,
            None => *self.globals[module].get(name)?,
        };
        Some(Input::Global { address, offset })
    }

    /// An input's text: as the function's overrides.toml key names it, else by the
    /// name of its global's address today, else by that address.
    pub fn input_text(&self, (module, entry): (usize, u32), input: &Input) -> String {
        let (address, offset) = match input {
            Input::Slot(name) => return name.clone(),
            Input::Global { address, offset } => (address, offset),
        };
        if let Some(text) = self.functions.get(&(module, entry)).and_then(|f| f.texts.get(&(*address, *offset))) {
            return format!("g:{text}");
        }
        let at = match self.names[module].get(address) {
            Some(name) => name.clone(),
            None => format!("@{address:#010x}"),
        };
        if *offset == 0 { format!("g:{at}") } else { format!("g:{at}+{offset:#x}") }
    }
}
