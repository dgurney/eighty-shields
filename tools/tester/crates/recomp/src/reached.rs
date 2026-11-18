//! tools/tester/data/reached.toml: the values outside the record of real games that
//! the game reaches all the same, which the overrides suite's check of real values
//! passes (#393). Its header says what an entry holds; `recomp evidence` checks
//! each entry's evidence (evidence.rs), and the generators read the table through
//! gen-core's reached.rs and `State::mark_reached`.

use crate::util::{Res, RecompileError, data_dir, path_str, read_text};
use std::collections::BTreeMap;
use std::sync::OnceLock;

/// Which values of an input a mark passes. A value is the input's as the
/// generator made it, a dword's unsigned value (0xffffffff), or with `signed` the
/// signed 32-bit number the code reads (-1), and with `mask` only its bits under
/// the mask. It passes where it is none of `except` and either is one of `values`
/// or meets every range condition given (`lo`, `hi`, `multiple_of`, `only_bits`);
/// with neither `values` nor a range condition, every value but `except` passes.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Test {
    pub any: bool,
    pub signed: bool,
    pub values: Vec<i64>,
    pub except: Vec<i64>,
    pub lo: Option<i64>,
    pub hi: Option<i64>,
    pub multiple_of: Option<i64>,
    pub mask: Option<i64>,
    /// v has no bits but these.
    pub only_bits: Option<i64>,
}

impl Test {
    pub fn passes(&self, v: i64) -> bool {
        let x = if self.signed { v as u32 as i32 as i64 } else { v };
        let x = self.mask.map_or(x, |m| x & m);
        if self.except.contains(&x) {
            return false;
        }
        if self.any || self.values.contains(&x) {
            return true;
        }
        if !self.ranged() {
            return self.values.is_empty();
        }
        self.lo.is_none_or(|lo| lo <= x)
            && self.hi.is_none_or(|hi| x <= hi)
            && self.multiple_of.is_none_or(|m| x % m == 0)
            && self.only_bits.is_none_or(|b| x & !b == 0)
    }

    fn ranged(&self) -> bool {
        self.lo.is_some() || self.hi.is_some() || self.multiple_of.is_some() || self.only_bits.is_some()
    }

    fn is_empty(&self) -> bool {
        !self.any && self.values.is_empty() && self.except.is_empty() && !self.ranged()
    }
}

/// What a mark is about, by its key.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Form {
    /// `<function>:<input>`: an argument (`s0`, `ecx`) or a global (`g:<global>`)
    /// of one function, of the values its test passes.
    Arg,
    /// `g:<global>`: a global, whichever function reads it, of any value.
    Global,
    /// `kind:<kind>`: an input of overrides.toml's kind, whichever function's, of
    /// the values its test passes.
    Kind,
    /// `placed:<name>`: what a generator places where it makes a state the game
    /// reaches (`State::mark_reached`), the generator's own condition deciding
    /// when; `about` names what that is.
    Placed,
}

#[derive(Clone, Debug)]
pub struct Mark {
    pub key: String,
    pub form: Form,
    pub test: Test,
    pub why: String,
    pub evidence: Vec<u32>,
    /// A placed mark's claims: `<function>:<input>`, `g:<global>` or `<base>|<field>`
    /// (limits.toml's keys), each of which the evidence bears on.
    pub about: Vec<String>,
}

impl Mark {
    /// The function and the input of an `Arg` mark.
    pub fn arg(&self) -> Option<(&str, &str)> {
        (self.form == Form::Arg).then(|| self.key.split_once(':')).flatten()
    }
}

const FIELDS: [&str; 12] = ["any", "signed", "values", "except", "lo", "hi", "multiple_of", "mask", "only_bits", "why", "evidence", "about"];

fn ints(key: &str, name: &str, v: &toml::Value) -> Result<Vec<i64>, String> {
    v.as_array()
        .ok_or_else(|| format!("[{key}]'s {name} is not a list"))?
        .iter()
        .map(|x| x.as_integer().ok_or_else(|| format!("[{key}]'s {name} holds {x:?}, not an integer")))
        .collect()
}

fn mark(key: &str, v: &toml::Value) -> Result<Mark, String> {
    let t = v.as_table().ok_or_else(|| format!("[{key}] is not a table"))?;
    if let Some(k) = t.keys().find(|k| !FIELDS.contains(&k.as_str())) {
        return Err(format!("[{key}] has {k}, which no mark has"));
    }
    let int = |name: &str| -> Result<Option<i64>, String> {
        t.get(name).map(|x| x.as_integer().ok_or_else(|| format!("[{key}]'s {name} is not an integer"))).transpose()
    };
    let flag = |name: &str| -> Result<bool, String> {
        t.get(name).map_or(Ok(false), |x| x.as_bool().ok_or_else(|| format!("[{key}]'s {name} is not true or false")))
    };
    let list = |name: &str| t.get(name).map_or(Ok(Vec::new()), |x| ints(key, name, x));
    let test = Test {
        any: flag("any")?,
        signed: flag("signed")?,
        values: list("values")?,
        except: list("except")?,
        lo: int("lo")?,
        hi: int("hi")?,
        multiple_of: int("multiple_of")?,
        mask: int("mask")?,
        only_bits: int("only_bits")?,
    };
    let why = t.get("why").and_then(toml::Value::as_str).filter(|w| !w.trim().is_empty());
    let why = why.ok_or_else(|| format!("[{key}] has no why: how the game reaches its values"))?.to_owned();
    let evidence = list("evidence")?
        .into_iter()
        .map(|a| u32::try_from(a).ok().filter(|a| *a != 0).ok_or_else(|| format!("[{key}]'s evidence holds {a:#x}, not an address")))
        .collect::<Result<Vec<u32>, String>>()?;
    let about: Vec<String> = match t.get("about") {
        None => Vec::new(),
        Some(a) => a
            .as_array()
            .ok_or_else(|| format!("[{key}]'s about is not a list"))?
            .iter()
            .map(|x| x.as_str().map(str::to_owned).ok_or_else(|| format!("[{key}]'s about holds {x:?}, not a key")))
            .collect::<Result<_, _>>()?,
    };
    let form = if key.starts_with("placed:") {
        Form::Placed
    } else if key.starts_with("kind:") {
        Form::Kind
    } else if key.starts_with("g:") {
        Form::Global
    } else if key.split_once(':').is_some_and(|(f, i)| !f.is_empty() && !i.is_empty()) {
        Form::Arg
    } else {
        return Err(format!("[{key}] is no <function>:<input>, g:<global>, kind:<kind> or placed:<name>"));
    };
    match form {
        Form::Placed if !test.is_empty() => return Err(format!("[{key}] is placed: its generator decides its values, not a test")),
        Form::Placed if about.is_empty() => return Err(format!("[{key}] is placed and says what about it is")),
        Form::Global if test != (Test { any: true, ..Test::default() }) => {
            return Err(format!("[{key}] is a global of any function, of any value: any = true and no other test"));
        }
        Form::Arg | Form::Kind if test.is_empty() => return Err(format!("[{key}] has no test of its values")),
        _ => {}
    }
    if form != Form::Placed && !about.is_empty() {
        return Err(format!("[{key}] has about, which only a placed mark has"));
    }
    if test.multiple_of == Some(0) {
        return Err(format!("[{key}]'s multiple_of is 0"));
    }
    Ok(Mark { key: key.to_owned(), form, test, why, evidence, about })
}

/// The marks of reached.toml's text, by key.
pub fn parse(text: &str) -> Result<BTreeMap<String, Mark>, String> {
    let table = crate::overrides::parse_table(text)?;
    table.iter().map(|(k, v)| mark(k, v).map(|m| (k.clone(), m))).collect()
}

pub fn path() -> String {
    path_str(&data_dir().join("reached.toml"))
}

pub fn load() -> Res<BTreeMap<String, Mark>> {
    let path = path();
    parse(&read_text(&path)?).map_err(|e| RecompileError(format!("{path}: {e}")))
}

/// The repository's marks, read once; a table that does not read stops the
/// generators, whose marks it holds.
pub fn marks() -> &'static BTreeMap<String, Mark> {
    static MARKS: OnceLock<BTreeMap<String, Mark>> = OnceLock::new();
    MARKS.get_or_init(|| load().unwrap_or_else(|e| panic!("{}", e.0)))
}

/// The why of the placed mark `name` (`placed:<name>`).
pub fn placed(name: &str) -> &'static str {
    match marks().get(&format!("placed:{name}")) {
        Some(m) => &m.why,
        None => panic!("reached.toml has no [\"placed:{name}\"]"),
    }
}
