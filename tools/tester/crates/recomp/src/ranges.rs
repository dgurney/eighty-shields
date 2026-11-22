//! The record of real games' values (the tester's README, "Real values"):
//! tools/tests/ranges.sh plays the golden master's sessions on a shadow build with
//! CIV3R_RANGES, each of which writes what it saw (civ3/state/value_hash.cpp), and
//! `recomp ranges merge` sums them into tools/tester/data/ranges.bin, whose format
//! crates/gen-checks/src/record.rs says and reads. `recomp ranges probes` lists the
//! globals each session records beside a function's arguments.
//!
//! The file keys a function and a global input by address (keys.rs), and everything
//! here reads it as text with today's names: a session's record names them, as the
//! game knows them, and the merge resolves those names at once through the same
//! checkout's overrides.toml. `recomp ranges convert` writes a record of an older
//! format, which named them, in this one.
//!
//! The file ends in its seal (seal.rs), before which a section of its inputs: the
//! game's binaries it was recorded on and each session's definition then (Inputs).
//! A merge takes only records that their generator wrote: sealed, of before the seal
//! (seal::UNSEALED), or of the formats before this one. `recomp merge3`, git's merge
//! of two branches' records (tools/hooks/merge-driver), is three.rs.

mod three;

use crate::keys::{self, Input as Key, Keys};
use crate::overrides;
use crate::pe::Image;
use crate::seal::{Kind, Seal, Verdict};
use crate::stamp::{self, Stamp};
use crate::util::{RecompileError, Res, data_dir, repo_root};
use crate::value::{Reader, put_uleb};
use std::collections::{BTreeMap, BTreeSet};

pub use three::merge3;

const MAGIC: &[u8; 8] = b"CIV3RNG3";
/// The formats before, which keyed functions and inputs by name: CIV3RNG1 without
/// the pointees' provenance.
const NAMED_MAGIC: &[u8; 8] = b"CIV3RNG2";
const LEGACY_MAGIC: &[u8; 8] = b"CIV3RNG1";
/// The section of the record itself (record.rs); the stamp's is stamp::TAG.
const RECORD: u64 = 1;
/// The seal's section, the file's last.
const SEAL: u64 = 3;
/// The inputs' section.
const INPUTS: u64 = 4;
pub const GENERATOR: &str = "recomp ranges merge";
/// 2: a field's type may be I or U, a number that the walk declares (value_hash.cpp),
/// whose values that are addresses are values.
pub const VERSION: u64 = 2;
const GENERATED: &str = "tools/tests/ranges.sh (recomp ranges merge): the golden master's sessions' values of the hand-written functions' inputs";

pub fn dump(data: &[u8]) -> Option<Res<String>> {
    [MAGIC, NAMED_MAGIC, LEGACY_MAGIC].iter().any(|m| data.starts_with(*m)).then(|| {
        let keys = Keys::load(&repo_root())?;
        let (text, sessions) = unpack(data, &keys)?;
        let stamp = stamp_of(data)?.summary(&stamp::session_list(&repo_root())?);
        let inputs = inputs_of(data)?.map_or_else(|| "# inputs: none recorded\n".to_owned(), |i| i.summary());
        let seal = crate::seal_text(crate::seal::split(Kind::Ranges, data)?.1);
        Ok(format!("# {sessions} sessions\n# {seal}{inputs}{stamp}{text}"))
    })
}

/// The record's stamp: none in a record of a format before.
pub fn stamp_of(data: &[u8]) -> Res<Stamp> {
    match data.strip_prefix(MAGIC) {
        Some(body) => sections(body)?.get(&stamp::TAG).map_or_else(|| Ok(Stamp::default()), |s| Stamp::parse(s)),
        None => Ok(Stamp::default()),
    }
}

/// The functions the record has values of.
pub fn functions_of(data: &[u8]) -> Res<BTreeSet<stamp::Function>> {
    let keys = Keys::default();
    let text = unpack(data, &keys)?.0;
    Ok(text.lines().filter_map(|l| l.strip_prefix("function\t")).filter_map(|rest| keys.function(rest.split('\t').next()?)).collect())
}

/// A record's file: the magic, then each section's tag, length and bytes, and last
/// the seal of those.
fn file(sections: &[(u64, Vec<u8>)]) -> Vec<u8> {
    let mut out = Writer { body: MAGIC.to_vec(), ..Writer::default() };
    for (tag, body) in sections {
        out.u(*tag);
        out.u(body.len() as u64);
        out.body.extend_from_slice(body);
    }
    let seal = Seal::of(Kind::Ranges, &out.body).block();
    out.u(SEAL);
    out.u(seal.len() as u64);
    out.body.extend(seal);
    out.body
}

/// The file's bytes before its seal, and the seal's, none in a record of before it.
pub fn split_seal(data: &[u8]) -> Res<(&[u8], Option<&[u8]>)> {
    let Some(body) = data.strip_prefix(MAGIC) else {
        return Ok((data, None));
    };
    let spans = section_spans(body)?;
    match spans.iter().position(|s| s.0 == SEAL) {
        None => Ok((data, None)),
        Some(k) if k + 1 == spans.len() => {
            let (_, head, start, end) = spans[k];
            Ok((&data[..MAGIC.len() + head], Some(&body[start..end])))
        }
        Some(_) => Err(RecompileError("the record has sections after its seal".into())),
    }
}

/// What the record was made from, as far as the check can tell without recording: each
/// game binary's MD5, by its file, from the metadata the shadow build was held to
/// (metadata.rs), and each session's definition when it was recorded, as the
/// stack audit's key has it (civ3_golden::key::definition). A session of the stamp
/// without one is of a record converted at the seal; an empty one is unknown, as both
/// sides of a merge recorded the session again under other definitions.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Inputs {
    pub games: BTreeMap<String, String>,
    pub sessions: BTreeMap<String, String>,
}

impl Inputs {
    fn pack(&self) -> Vec<u8> {
        let mut out = Vec::new();
        for map in [&self.games, &self.sessions] {
            put_uleb(&mut out, map.len() as u64);
            for (k, v) in map {
                for text in [k, v] {
                    put_uleb(&mut out, text.len() as u64);
                    out.extend_from_slice(text.as_bytes());
                }
            }
        }
        out
    }

    fn parse(data: &[u8]) -> Res<Inputs> {
        let mut r = Reader::new(data);
        let mut maps = [BTreeMap::new(), BTreeMap::new()];
        for map in &mut maps {
            for _ in 0..r.uleb()? {
                let k = r.text()?;
                map.insert(k, r.text()?);
            }
        }
        if r.position() != data.len() {
            return Err(RecompileError("the record's inputs have bytes after their end".into()));
        }
        let [games, sessions] = maps;
        Ok(Inputs { games, sessions })
    }

    fn summary(&self) -> String {
        let games: Vec<String> = self.games.iter().map(|(f, m)| format!("{f} {m}")).collect();
        format!("# inputs: {}; {} sessions' definitions\n", games.join(", "), self.sessions.len())
    }

    /// Today's games, from the metadata.
    fn games_today(root: &std::path::Path) -> Res<BTreeMap<String, String>> {
        crate::module::MODULES.iter().map(|m| Ok((m.file.to_owned(), crate::kept::game_md5(root, m.file)?))).collect()
    }
}

/// The record's inputs: none in a record of before them.
pub fn inputs_of(data: &[u8]) -> Res<Option<Inputs>> {
    match data.strip_prefix(MAGIC) {
        Some(body) => sections(body)?.get(&INPUTS).map(|s| Inputs::parse(s)).transpose(),
        None => Ok(None),
    }
}

/// The golden master's sessions' definitions today, by name.
fn definitions(root: &std::path::Path) -> Res<BTreeMap<String, String>> {
    let sessions = civ3_golden::sessions::load(root).map_err(RecompileError)?;
    sessions.iter().map(|s| Ok((s.name.clone(), civ3_golden::key::definition(s, root).map_err(RecompileError)?))).collect()
}

/// What the record says of its inputs against the repository's: an error for other
/// game binaries; a note for the sessions recorded under a definition other than
/// today's, or one it does not record, whose values are real values all the same.
pub fn check_inputs(data: &[u8], root: &std::path::Path) -> Res<Verdict> {
    let mut v = Verdict::default();
    let inputs = inputs_of(data)?.unwrap_or_default();
    let today = Inputs::games_today(root)?;
    if inputs.games != today {
        v.errors.push(format!("it was recorded on the game binaries {:?}, not the metadata's {today:?}: {}", inputs.games, Kind::Ranges.remake()));
    }
    // Of the sessions recorded that today's list has.
    let definitions = definitions(root)?;
    let stamp = stamp_of(data)?;
    let recorded: BTreeMap<String, String> = stamp.session_names().filter_map(|s| definitions.get(s).map(|d| (s.clone(), d.clone()))).collect();
    let mut held = inputs.sessions.clone();
    held.retain(|s, _| recorded.contains_key(s));
    let stale = crate::kept::stale_sessions(&held, &recorded, false);
    if !stale.is_empty() {
        v.notes.push(format!("of the sessions recorded, {stale} (their values stay real values; tools/tests/ranges.sh records them again)"));
    }
    Ok(v)
}

/// Whether a merge takes the record as one its generator wrote (seal.rs): sealed, of
/// before the seal, or of a format before this one, which no seal had.
fn intact(path: &str, data: &[u8]) -> Res<()> {
    if !data.starts_with(MAGIC) {
        return Ok(());
    }
    match crate::seal::state(Kind::Ranges, data) {
        crate::seal::State::Sealed | crate::seal::State::Unsealed | crate::seal::State::Older(_) => Ok(()),
        crate::seal::State::Broken(why) => Err(RecompileError(format!("{path}: {why}: a merge takes only records that recomp ranges merge wrote"))),
    }
}

/// The one-time conversion (seal.rs): the record of before the seal, its sections'
/// bytes as they were, then the inputs (the metadata's games, no sessions'
/// definitions, which it did not record) and the seal.
pub fn convert_unsealed(data: &[u8]) -> Res<Vec<u8>> {
    let body = data.strip_prefix(MAGIC).ok_or_else(|| RecompileError("ranges.bin is not of this format".into()))?;
    let mut sections: Vec<(u64, Vec<u8>)> = sections(body)?.into_iter().map(|(t, s)| (t, s.to_vec())).collect();
    if sections.iter().any(|s| s.0 == INPUTS || s.0 == SEAL) {
        return Err(RecompileError("ranges.bin has inputs or a seal already".into()));
    }
    sections.push((INPUTS, Inputs { games: Inputs::games_today(&repo_root())?, sessions: BTreeMap::new() }.pack()));
    let out = file(&sections);
    if !out.starts_with(data) {
        return Err(RecompileError("ranges.bin would change in more than its inputs and seal: not the writer's".into()));
    }
    Ok(out)
}

/// A bound of a field: as a session wrote it, an integer or a float. A float that
/// prints as an integer stays one, as the record has always held it.
#[derive(Clone, Copy, Debug, PartialEq)]
enum Num {
    Int(i64),
    Float(f64),
}

impl Num {
    fn parse(text: &str) -> Res<Num> {
        if let Ok(v) = text.parse::<i64>() {
            return Ok(Num::Int(v));
        }
        text.parse::<f64>().map(Num::Float).map_err(|_| RecompileError(format!("{text} is no number")))
    }

    fn value(self) -> f64 {
        match self {
            Num::Int(v) => v as f64,
            Num::Float(v) => v,
        }
    }

    // On a tie the one already held stays.
    fn min(self, other: Num) -> Num {
        if other.value() < self.value() { other } else { self }
    }

    fn max(self, other: Num) -> Num {
        if other.value() > self.value() { other } else { self }
    }
}

/// None is more of them than the record keeps.
type Values = Option<Vec<i64>>;

fn merge_values(a: &Values, b: &Values) -> Values {
    let (a, b) = (a.as_ref()?, b.as_ref()?);
    let mut v: Vec<i64> = a.iter().chain(b).copied().collect();
    v.sort_unstable();
    v.dedup();
    (v.len() <= 16).then_some(v)
}

type Dims = Vec<(i64, i64)>;

fn merge_dims(into: &mut Dims, b: &Dims) {
    for (k, (stride, count)) in b.iter().enumerate() {
        match into.get_mut(k) {
            Some(d) => d.1 = d.1.max(*count),
            None => into.push((*stride, *count)),
        }
    }
}

#[derive(Default)]
struct Field {
    kind: u8,
    size: i64,
    offset: i64,
    dims: Dims,
    n: u64,
    addresses: Option<u64>,
    nulls: Option<u64>,
    nans: Option<u64>,
    lo: Option<Num>,
    hi: Option<Num>,
    values: Option<Values>,
}

#[derive(Default)]
struct Base {
    kind: u8,
    parent: String,
    addr: i64,
    size: i64,
    offset: i64,
    n: u64,
    dims: Dims,
    fields: BTreeMap<String, Field>,
}

#[derive(Default)]
struct Pointees {
    pointers: u64,
    places: BTreeMap<String, u64>,
}

impl Pointees {
    fn add(&mut self, pointers: u64, places: BTreeMap<String, u64>) {
        self.pointers += pointers;
        for (place, n) in places {
            *self.places.entry(place).or_default() += n;
        }
    }
}

#[derive(Default)]
struct Input {
    n: u64,
    nulls: u64,
    pointers: u64,
    scalars: u64,
    lo: Option<i64>,
    hi: Option<i64>,
    values: Option<Values>,
    pointees: BTreeMap<String, u64>,
    pointee_source: u32,
    pointee_pointers: u64,
    historical: BTreeMap<u32, Pointees>,
}

impl Input {
    fn add_pointees(&mut self, source: u32, pointers: u64, places: BTreeMap<String, u64>) {
        if source < self.pointee_source {
            self.historical.entry(source).or_default().add(pointers, places);
            return;
        }
        if source > self.pointee_source {
            if self.pointee_pointers != 0 || !self.pointees.is_empty() {
                self.historical.entry(self.pointee_source).or_default()
                    .add(self.pointee_pointers, std::mem::take(&mut self.pointees));
            }
            self.pointee_source = source;
            self.pointee_pointers = 0;
        }
        self.pointee_pointers += pointers;
        for (place, n) in places {
            *self.pointees.entry(place).or_default() += n;
        }
    }
}

#[derive(Default)]
struct Function {
    calls: u64,
    inputs: BTreeMap<String, Input>,
}

#[derive(Default)]
struct Record {
    walks: u64,
    calls: u64,
    sessions: u64,
    bases: BTreeMap<String, Base>,
    functions: BTreeMap<String, Function>,
}

fn number<T: std::str::FromStr>(text: &str) -> Res<T> {
    text.parse().map_err(|_| RecompileError(format!("{text} is no number")))
}

fn dims_of(text: &str) -> Res<Dims> {
    if text == "-" {
        return Ok(Dims::new());
    }
    text.split(',')
        .map(|d| {
            let (s, c) = d.split_once(':').ok_or_else(|| RecompileError(format!("{d} is no dimension")))?;
            Ok((number(s)?, number(c)?))
        })
        .collect()
}

fn values_of(text: &str) -> Res<Values> {
    match text {
        "*" => Ok(None),
        "-" => Ok(Some(Vec::new())),
        _ => text.split(',').map(number).collect::<Res<Vec<i64>>>().map(Some),
    }
}

/// What the sessions given now say of the code as it is: the fields they name and
/// their layouts (kind, size, offset), the fields their walks walk apart (`declare`,
/// named only under a condition), and the bases they walk, with their kind, parent,
/// size, offset and dimensions' strides.
#[derive(Default)]
struct Current {
    fields: std::collections::BTreeMap<(String, String), (u8, i64, i64)>,
    declared: std::collections::BTreeSet<(String, String)>,
    bases: std::collections::BTreeMap<String, (u8, String, i64, i64, Vec<i64>)>,
}

impl Current {
    fn add(&mut self, text: &str) {
        let mut base = String::new();
        for line in text.lines() {
            let f: Vec<&str> = line.split('\t').collect();
            match f.as_slice() {
                ["base", key, kind, parent, _, size, offset, _, dims] => {
                    base = (*key).to_owned();
                    let strides = dims_of(dims).unwrap_or_default().iter().map(|d| d.0).collect();
                    self.bases.insert(base.clone(), (kind.as_bytes()[0], (*parent).to_owned(), size.parse().unwrap_or(0), offset.parse().unwrap_or(0), strides));
                }
                ["field", name, kind, size, offset, ..] => {
                    let layout = (kind.as_bytes()[0], size.parse().unwrap_or(0), offset.parse().unwrap_or(0));
                    self.fields.insert((base.clone(), (*name).to_owned()), layout);
                }
                ["declare", name] => {
                    self.declared.insert((base.clone(), (*name).to_owned()));
                }
                _ => {}
            }
        }
    }

    /// Whether the code has the field: a session names it, a walk of its base walks
    /// it apart (the declared name of a field or a group, or an element or field of
    /// it), or it is the base's element itself (`""`, `[]`...), which a walk names
    /// where an element is no object (a map's null tile).
    fn has(&self, base: &str, name: &str) -> bool {
        if name.is_empty() || name.starts_with('[') || self.fields.contains_key(&(base.to_owned(), name.to_owned())) {
            return true;
        }
        self.declared.range((base.to_owned(), String::new())..).take_while(|(b, _)| b == base).any(|(_, d)| {
            name.strip_prefix(d.as_str()).is_some_and(|rest| rest.is_empty() || rest.starts_with('[') || rest.starts_with('.'))
        })
    }

    fn walks(&self, base: &str) -> bool {
        self.bases.contains_key(base)
    }
}

impl Record {
    /// Adds a session's record, line by line as value_hash.cpp writes it: the walks
    /// and calls; each base, with its fields after it; each function, with its inputs
    /// and an input's pointees after it. A field whose layout differs from the one the
    /// sessions given now have (`current`, its offset, size or type corrected, or now
    /// declared a number, I or U) is the old layout's, whose values are of other bytes
    /// or left addresses out: it is left out, and counted in `stale`.
    fn add(&mut self, text: &str, current: &Current, stale: &mut std::collections::BTreeSet<(String, String)>) -> Res<()> {
        self.sessions += 1;
        let (mut base, mut function) = (String::new(), String::new());
        let mut recorder = 0;
        let mut lines = text.lines().peekable();
        while let Some(line) = lines.next() {
            let f: Vec<&str> = line.split('\t').collect();
            match f.as_slice() {
                ["record", walks, calls] => {
                    self.walks += number::<u64>(walks)?;
                    self.calls += number::<u64>(calls)?;
                }
                ["recorder", version] => recorder = number(version)?,
                ["base", key, kind, parent, addr, size, offset, n, dims] => {
                    base = (*key).to_owned();
                    let o = self.bases.entry(base.clone()).or_insert_with(|| Base {
                        kind: kind.as_bytes()[0],
                        parent: (*parent).to_owned(),
                        addr: addr.parse().unwrap_or(0),
                        size: size.parse().unwrap_or(0),
                        offset: offset.parse().unwrap_or(0),
                        ..Base::default()
                    });
                    o.n += number::<u64>(n)?;
                    merge_dims(&mut o.dims, &dims_of(dims)?);
                }
                ["field", name, kind, size, offset, dims, n, rest @ ..] => {
                    let layout = (kind.as_bytes()[0], size.parse().unwrap_or(0), offset.parse().unwrap_or(0));
                    let key = (base.clone(), (*name).to_owned());
                    if current.fields.get(&key).is_some_and(|l| *l != layout) {
                        stale.insert(key);
                        continue;
                    }
                    let b = self.bases.get_mut(&base).ok_or_else(|| RecompileError("a field before its base".into()))?;
                    if b.fields.get(*name).is_some_and(|f| (f.kind, f.size, f.offset) != layout) {
                        // An older record's field of the old layout, which a session given now corrects.
                        b.fields.remove(*name);
                        stale.insert(key);
                    }
                    let of = b.fields.entry((*name).to_owned()).or_insert_with(|| Field {
                        kind: kind.as_bytes()[0],
                        size: size.parse().unwrap_or(0),
                        offset: offset.parse().unwrap_or(0),
                        ..Field::default()
                    });
                    merge_dims(&mut of.dims, &dims_of(dims)?);
                    add_field(of, kind.as_bytes()[0], number(n)?, rest)?;
                }
                ["function", name, calls] => {
                    function = (*name).to_owned();
                    self.functions.entry(function.clone()).or_default().calls += number::<u64>(calls)?;
                }
                ["input", name, n, nulls, pointers, scalars, rest @ ..] => {
                    let i = self.functions.get_mut(&function).ok_or_else(|| RecompileError("an input before its function".into()))?.inputs.entry((*name).to_owned()).or_default();
                    i.n += number::<u64>(n)?;
                    i.nulls += number::<u64>(nulls)?;
                    i.pointers += number::<u64>(pointers)?;
                    add_input_range(i, number(scalars)?, rest)?;
                    let mut source = recorder;
                    let mut pointer_calls = number(pointers)?;
                    let mut places = BTreeMap::new();
                    let mut explicit = false;
                    while lines.peek().is_some_and(|l| l.starts_with("pointee\t") || l.starts_with("pointee-source\t")) {
                        let line = lines.next().unwrap();
                        let parts: Vec<&str> = line.split('\t').collect();
                        match parts.as_slice() {
                            ["pointee-source", version, calls] => {
                                if explicit || !places.is_empty() {
                                    i.add_pointees(source, pointer_calls, std::mem::take(&mut places));
                                }
                                source = number(version)?;
                                pointer_calls = number(calls)?;
                                explicit = true;
                            }
                            ["pointee", place, n] => *places.entry((*place).to_owned()).or_default() += number::<u64>(n)?,
                            _ => return Err(RecompileError(format!("what is {line}?"))),
                        }
                    }
                    i.add_pointees(source, pointer_calls, places);
                }
                ["declare", _] => {}
                _ => return Err(RecompileError(format!("what is {line}?"))),
            }
        }
        Ok(())
    }

    /// The record in ranges.bin's format without a stamp.
    #[cfg(test)]
    fn pack(&self, keys: &Keys) -> Res<Vec<u8>> {
        Ok(file(&[(RECORD, self.section(keys)?)]))
    }

    /// The record's section of ranges.bin, its functions and inputs keyed by what
    /// `keys` resolves their names to.
    fn section(&self, keys: &Keys) -> Res<Vec<u8>> {
        let mut w = Writer::default();
        w.string(GENERATED);
        w.u(self.walks);
        w.u(self.calls);
        w.u(self.sessions);
        w.u(self.bases.len() as u64);
        for (key, b) in &self.bases {
            w.string(key);
            w.string(&b.parent);
            w.body.push(b.kind);
            w.s(b.addr);
            w.u(b.n);
            w.s(b.offset);
            w.s(b.size);
            w.dims(&b.dims);
            w.u(b.fields.len() as u64);
            for (name, f) in &b.fields {
                w.string(name);
                w.body.push(f.kind);
                w.s(f.size);
                w.s(f.offset);
                w.u(f.n);
                w.dims(&f.dims);
                let flag = |on: bool, bit: u8| if on { bit } else { 0 };
                let float = |v: Option<Num>| matches!(v, Some(Num::Float(_)));
                w.body.push(
                    flag(f.addresses.is_some(), 1)
                        | flag(f.nulls.is_some(), 2)
                        | flag(f.nans.is_some(), 4)
                        | flag(f.lo.is_some(), 8)
                        | flag(f.hi.is_some(), 16)
                        | flag(f.values.is_some(), 32)
                        | flag(float(f.lo), 64)
                        | flag(float(f.hi), 128),
                );
                for v in [f.addresses, f.nulls, f.nans].into_iter().flatten() {
                    w.u(v);
                }
                for v in [f.lo, f.hi].into_iter().flatten() {
                    match v {
                        Num::Int(i) => w.s(i),
                        Num::Float(x) => w.body.extend_from_slice(&x.to_le_bytes()),
                    }
                }
                if let Some(v) = &f.values {
                    w.values(v);
                }
            }
        }
        let unknown = |what: String| RecompileError(format!("{what}, which no overrides.toml names"));
        let mut functions = BTreeMap::new();
        for (name, fs) in &self.functions {
            let key = keys.function(name).ok_or_else(|| unknown(format!("function {name}")))?;
            let mut inputs = BTreeMap::new();
            for (input, r) in &fs.inputs {
                let k = keys.input(key, input).ok_or_else(|| unknown(format!("{name}'s input {input}")))?;
                if inputs.insert(k, r).is_some() {
                    return Err(RecompileError(format!("{name}'s input {input} is another of its inputs too")));
                }
            }
            if functions.insert(key, (fs.calls, inputs)).is_some() {
                return Err(RecompileError(format!("function {name} is another function of the record too")));
            }
        }
        w.u(functions.len() as u64);
        for (&(module, entry), (calls, inputs)) in &functions {
            w.string(keys::module_file(module));
            w.u(entry as u64);
            w.u(*calls);
            w.u(inputs.len() as u64);
            for (input, r) in inputs {
                match input {
                    Key::Slot(name) => {
                        w.body.push(0);
                        w.string(name);
                    }
                    Key::Global { address, offset } => {
                        w.body.push(1);
                        w.u(*address as u64);
                        w.u(*offset as u64);
                    }
                }
                for v in [r.n, r.nulls, r.pointers, r.scalars] {
                    w.u(v);
                }
                let flag = |on: bool, bit: u8| if on { bit } else { 0 };
                w.body.push(flag(r.lo.is_some(), 1) | flag(r.hi.is_some(), 2) | flag(r.values.is_some(), 4) | flag(!r.pointees.is_empty(), 8));
                for v in [r.lo, r.hi].into_iter().flatten() {
                    w.s(v);
                }
                if let Some(v) = &r.values {
                    w.values(v);
                }
                if !r.pointees.is_empty() {
                    w.u(r.pointees.len() as u64);
                    for (place, n) in &r.pointees {
                        w.string(place);
                        w.u(*n);
                    }
                }
                w.u(r.pointee_source as u64);
                w.u(r.pointee_pointers);
                w.u(r.historical.len() as u64);
                for (source, historical) in &r.historical {
                    w.u(*source as u64);
                    w.u(historical.pointers);
                    w.u(historical.places.len() as u64);
                    for (place, n) in &historical.places {
                        w.string(place);
                        w.u(*n);
                    }
                }
            }
        }
        let mut head = Writer::default();
        head.u(w.strings.len() as u64);
        for s in &w.strings {
            head.u(s.len() as u64);
            head.body.extend_from_slice(s.as_bytes());
        }
        head.body.extend_from_slice(&w.body);
        Ok(head.body)
    }
}

/// The record as text, as `recomp dump` prints it without its count of sessions:
/// its bases and their fields with their layouts, and the functions' inputs, the
/// functions and inputs by their addresses.
pub fn record_text(data: &[u8]) -> Res<String> {
    unpack(data, &Keys::default()).map(|(text, _)| text)
}

/// Reads a record that `pack` wrote back as the lines of one session (`Record::add`), so
/// that a new recording adds to it, and how many sessions it sums: its functions and
/// inputs by their names in `keys`, in their names' order, or for a record of a format
/// before, by the names it holds.
fn unpack(data: &[u8], keys: &Keys) -> Res<(String, u64)> {
    use std::fmt::Write;
    struct Reader<'a> {
        data: &'a [u8],
        at: usize,
        strings: Vec<String>,
    }
    impl Reader<'_> {
        fn byte(&mut self) -> Res<u8> {
            let b = *self.data.get(self.at).ok_or_else(|| RecompileError("the record ends early".into()))?;
            self.at += 1;
            Ok(b)
        }
        fn u(&mut self) -> Res<u64> {
            let (mut v, mut shift) = (0u64, 0);
            loop {
                let b = self.byte()?;
                v |= u64::from(b & 0x7f) << shift;
                if b < 0x80 {
                    return Ok(v);
                }
                shift += 7;
            }
        }
        fn s(&mut self) -> Res<i64> {
            let v = self.u()?;
            Ok((v >> 1) as i64 ^ -((v & 1) as i64))
        }
        fn string(&mut self) -> Res<String> {
            let k = self.u()? as usize;
            self.strings.get(k).cloned().ok_or_else(|| RecompileError(format!("no string {k} in the record")))
        }
        fn dims(&mut self) -> Res<String> {
            let n = self.u()?;
            let mut out = Vec::new();
            for _ in 0..n {
                let (stride, count) = (self.s()?, self.s()?);
                out.push(format!("{stride}:{count}"));
            }
            Ok(if out.is_empty() { "-".to_owned() } else { out.join(",") })
        }
        fn values(&mut self) -> Res<String> {
            let n = self.u()?;
            if n == 0 {
                return Ok("*".to_owned());
            }
            let mut out = Vec::new();
            for _ in 1..n {
                out.push(self.s()?.to_string());
            }
            Ok(if out.is_empty() { "-".to_owned() } else { out.join(",") })
        }
        fn bound(&mut self, float: bool) -> Res<String> {
            if !float {
                return Ok(self.s()?.to_string());
            }
            let mut b = [0; 8];
            for x in &mut b {
                *x = self.byte()?;
            }
            Ok(f64::from_le_bytes(b).to_string())
        }
    }
    let keyed = data.starts_with(MAGIC);
    let versioned = keyed || data.starts_with(NAMED_MAGIC);
    let mut body = [MAGIC, NAMED_MAGIC, LEGACY_MAGIC].iter().find_map(|m| data.strip_prefix(*m))
        .ok_or_else(|| RecompileError("that is no record".into()))?;
    if keyed {
        body = sections(body)?.remove(&RECORD).ok_or_else(|| RecompileError("the record has no section of its values".into()))?;
    }
    let mut r = Reader { data: body, at: 0, strings: Vec::new() };
    for _ in 0..r.u()? {
        let n = r.u()? as usize;
        let text = r.data.get(r.at..r.at + n).ok_or_else(|| RecompileError("the record ends early".into()))?;
        r.strings.push(String::from_utf8_lossy(text).into_owned());
        r.at += n;
    }
    let mut out = String::new();
    let _generated = r.string()?;
    let (walks, calls, sessions) = (r.u()?, r.u()?, r.u()?);
    writeln!(out, "record\t{walks}\t{calls}").unwrap();
    for _ in 0..r.u()? {
        let (key, parent) = (r.string()?, r.string()?);
        let kind = r.byte()? as char;
        let (addr, n, offset, size) = (r.s()?, r.u()?, r.s()?, r.s()?);
        let dims = r.dims()?;
        writeln!(out, "base\t{key}\t{kind}\t{parent}\t{addr}\t{size}\t{offset}\t{n}\t{dims}").unwrap();
        for _ in 0..r.u()? {
            let name = r.string()?;
            let kind = r.byte()?;
            let (size, offset, n) = (r.s()?, r.s()?, r.u()?);
            let dims = r.dims()?;
            let flags = r.byte()?;
            let addresses = if flags & 1 != 0 { r.u()? } else { 0 };
            let nulls = if flags & 2 != 0 { r.u()? } else { 0 };
            let nans = if flags & 4 != 0 { r.u()? } else { 0 };
            let lo = if flags & 8 != 0 { r.bound(flags & 64 != 0)? } else { "0".to_owned() };
            let hi = if flags & 16 != 0 { r.bound(flags & 128 != 0)? } else { "0".to_owned() };
            let values = if flags & 32 != 0 { r.values()? } else { "-".to_owned() };
            let rest = match kind {
                b'p' => nulls.to_string(),
                b'f' => format!("{lo}\t{hi}\t{nans}"),
                _ => format!("{addresses}\t{lo}\t{hi}\t{values}"),
            };
            writeln!(out, "field\t{name}\t{}\t{size}\t{offset}\t{dims}\t{n}\t{rest}", kind as char).unwrap();
        }
    }
    let mut functions: Vec<(String, String)> = Vec::new();
    for _ in 0..r.u()? {
        let (name, key) = if keyed {
            let file = r.string()?;
            let module = keys::module_index(&file).ok_or_else(|| RecompileError(format!("{file} is no module")))?;
            let key = (module, r.u()? as u32);
            (keys.function_text(key.0, key.1), Some(key))
        } else {
            (r.string()?, None)
        };
        let calls = r.u()?;
        let mut inputs: Vec<(String, String)> = Vec::new();
        for _ in 0..r.u()? {
            let input = match key {
                Some(key) => {
                    let input = match r.byte()? {
                        0 => Key::Slot(r.string()?),
                        1 => Key::Global { address: r.u()? as u32, offset: r.u()? as u32 },
                        k => return Err(RecompileError(format!("an input of key kind {k}"))),
                    };
                    keys.input_text(key, &input)
                }
                None => r.string()?,
            };
            let mut block = String::new();
            let (n, nulls, pointers, scalars) = (r.u()?, r.u()?, r.u()?, r.u()?);
            let flags = r.byte()?;
            let lo = if flags & 1 != 0 { r.s()? } else { 0 };
            let hi = if flags & 2 != 0 { r.s()? } else { 0 };
            let values = if flags & 4 != 0 { r.values()? } else { "-".to_owned() };
            if scalars > 0 {
                writeln!(block, "input\t{input}\t{n}\t{nulls}\t{pointers}\t{scalars}\t{lo}\t{hi}\t{values}").unwrap();
            } else {
                writeln!(block, "input\t{input}\t{n}\t{nulls}\t{pointers}\t{scalars}").unwrap();
            }
            let mut places = Vec::new();
            if flags & 8 != 0 {
                for _ in 0..r.u()? {
                    let place = r.string()?;
                    places.push((place, r.u()?));
                }
            }
            let (source, calls) = if versioned { (r.u()?, r.u()?) } else { (0, pointers) };
            writeln!(block, "pointee-source\t{source}\t{calls}").unwrap();
            for (place, n) in places {
                writeln!(block, "pointee\t{place}\t{n}").unwrap();
            }
            if versioned {
                for _ in 0..r.u()? {
                    let (source, calls) = (r.u()?, r.u()?);
                    writeln!(block, "pointee-source\t{source}\t{calls}").unwrap();
                    for _ in 0..r.u()? {
                        let place = r.string()?;
                        writeln!(block, "pointee\t{place}\t{}", r.u()?).unwrap();
                    }
                }
            }
            inputs.push((input, block));
        }
        inputs.sort();
        let mut block = format!("function\t{name}\t{calls}\n");
        block.extend(inputs.into_iter().map(|(_, b)| b));
        functions.push((name, block));
    }
    functions.sort();
    out.extend(functions.into_iter().map(|(_, b)| b));
    Ok((out, sessions))
}

/// A record's sections after its magic, by tag: each a LEB128 tag and length, then
/// that many bytes. A reader leaves out the sections it does not know, so a later
/// format adds one without a conversion.
fn sections(data: &[u8]) -> Res<BTreeMap<u64, &[u8]>> {
    let mut out = BTreeMap::new();
    for (tag, _, start, end) in section_spans(data)? {
        if out.insert(tag, &data[start..end]).is_some() {
            return Err(RecompileError(format!("the record has two sections {tag}")));
        }
    }
    Ok(out)
}

/// The sections in their order: each one's tag, where its tag starts, and where its
/// bytes start and end.
fn section_spans(data: &[u8]) -> Res<Vec<(u64, usize, usize, usize)>> {
    let mut r = Reader::new(data);
    let mut out = Vec::new();
    while r.position() < data.len() {
        let head = r.position();
        let short = |_| RecompileError("the record ends early".into());
        let (tag, n) = (r.uleb().map_err(short)?, r.uleb().map_err(short)? as usize);
        let start = r.position();
        if n > data.len() - start {
            return Err(RecompileError(format!("the record's section {tag} ends early")));
        }
        out.push((tag, head, start, start + n));
        r.skip(n);
    }
    Ok(out)
}

/// A record's text with each function and input by its name today in `keys`: a
/// session's, whose names are the checkout's, or an older record's, whose names were
/// those of its time. Two names of one input (a global since renamed, and its new
/// name) are then one input, which Record::add sums as it sums sessions.
fn canonical(text: &str, keys: &Keys) -> Res<String> {
    let mut out = String::with_capacity(text.len());
    let mut unknown = Vec::new();
    let mut function = None;
    for line in text.lines() {
        let named = |prefix: &str| line.strip_prefix(prefix).map(|rest| rest.split_once('\t').unwrap_or((rest, "")));
        if let Some((name, rest)) = named("function\t") {
            function = keys.function(name).map(|key| (name, key));
            match function {
                Some((_, key)) => out.push_str(&format!("function\t{}\t{rest}", keys.function_text(key.0, key.1))),
                None => {
                    unknown.push(format!("function {name}"));
                    out.push_str(line);
                }
            }
        } else if let Some((input, rest)) = named("input\t") {
            match function.and_then(|(name, key)| keys.input(key, input).map(|i| (name, key, i))) {
                Some((_, key, i)) => out.push_str(&format!("input\t{}\t{rest}", keys.input_text(key, &i))),
                None => {
                    if let Some((name, _)) = function {
                        unknown.push(format!("{name}'s input {input}"));
                    }
                    out.push_str(line);
                }
            }
        } else {
            out.push_str(line);
        }
        out.push('\n');
    }
    if !unknown.is_empty() {
        return Err(RecompileError(format!(
            "{} names that no overrides.toml has (an older one's: --older <module>=<its overrides.toml>): {}",
            unknown.len(),
            unknown.join(", ")
        )));
    }
    Ok(out)
}

fn add_field(of: &mut Field, kind: u8, n: u64, rest: &[&str]) -> Res<()> {
    match (kind, rest) {
        (b'p', [nulls]) => {
            of.n += n;
            of.nulls = Some(of.nulls.unwrap_or(0) + number::<u64>(nulls)?);
        }
        (b'f', [lo, hi, nans]) => {
            if n > 0 {
                let (lo, hi) = (Num::parse(lo)?, Num::parse(hi)?);
                of.lo = Some(of.lo.unwrap_or(lo).min(lo));
                of.hi = Some(of.hi.unwrap_or(hi).max(hi));
            }
            of.n += n;
            of.nans = Some(of.nans.unwrap_or(0) + number::<u64>(nans)?);
        }
        (_, [addresses, lo, hi, values]) => {
            of.addresses = Some(of.addresses.unwrap_or(0) + number::<u64>(addresses)?);
            if n > 0 {
                let (lo, hi) = (Num::Int(number(lo)?), Num::Int(number(hi)?));
                let values = values_of(values)?;
                if of.n == 0 {
                    of.lo = Some(lo);
                    of.hi = Some(hi);
                    of.values = Some(values);
                } else {
                    of.lo = of.lo.map(|l| l.min(lo));
                    of.hi = of.hi.map(|h| h.max(hi));
                    of.values = Some(merge_values(of.values.as_ref().unwrap_or(&None), &values));
                }
                of.n += n;
            }
        }
        _ => return Err(RecompileError(format!("a field of kind {} with {rest:?}", kind as char))),
    }
    Ok(())
}

fn add_input_range(i: &mut Input, scalars: u64, rest: &[&str]) -> Res<()> {
    let [lo, hi, values] = rest else {
        if scalars > 0 {
            return Err(RecompileError("scalars without their range".into()));
        }
        return Ok(());
    };
    if scalars == 0 {
        return Ok(());
    }
    let (lo, hi): (i64, i64) = (number(lo)?, number(hi)?);
    let values = values_of(values)?;
    if i.scalars == 0 {
        i.lo = Some(lo);
        i.hi = Some(hi);
        i.values = Some(values);
    } else {
        i.lo = i.lo.map(|l| l.min(lo));
        i.hi = i.hi.map(|h| h.max(hi));
        i.values = Some(merge_values(i.values.as_ref().unwrap_or(&None), &values));
    }
    i.scalars += scalars;
    Ok(())
}

#[derive(Default)]
struct Writer {
    body: Vec<u8>,
    index: BTreeMap<String, u64>,
    strings: Vec<String>,
}

impl Writer {
    fn u(&mut self, mut v: u64) {
        while v >= 0x80 {
            self.body.push((v & 0x7f) as u8 | 0x80);
            v >>= 7;
        }
        self.body.push(v as u8);
    }

    fn s(&mut self, v: i64) {
        self.u(((v << 1) ^ (v >> 63)) as u64);
    }

    fn string(&mut self, v: &str) {
        let k = match self.index.get(v) {
            Some(k) => *k,
            None => {
                let k = self.strings.len() as u64;
                self.index.insert(v.to_owned(), k);
                self.strings.push(v.to_owned());
                k
            }
        };
        self.u(k);
    }

    fn dims(&mut self, dims: &Dims) {
        self.u(dims.len() as u64);
        for (stride, count) in dims {
            self.s(*stride);
            self.s(*count);
        }
    }

    fn values(&mut self, v: &Values) {
        match v {
            None => self.u(0),
            Some(list) => {
                self.u(list.len() as u64 + 1);
                for x in list {
                    self.s(*x);
                }
            }
        }
    }
}

/// The overrides.toml of each module that has one (module.rs), with the module's image:
/// the exe at `exe`, jgl.dll beside it.
fn module_tables(exe: &str) -> Res<Vec<(String, Image)>> {
    let mut out = Vec::new();
    for m in crate::module::MODULES {
        let toml = m.overrides();
        if !std::path::Path::new(&toml).exists() {
            continue;
        }
        let path = std::path::Path::new(exe).with_file_name(m.file);
        out.push((toml, Image::load(&path.to_string_lossy())?));
    }
    Ok(out)
}

/// CIV3R_RANGES_PROBES's lines: `<function> <global> <address> <size>` for each global
/// that an overrides.toml has the tester set for a hand-written function, a dword or the
/// global's own bytes where it is narrower (the tester's value is the global's, the
/// bytes after it other globals'), but for the image's data, which every state has as
/// the image does.
fn probes(exe: &str) -> Res<()> {
    for (toml, img) in module_tables(exe)? {
        module_probes(&toml, &img)?;
    }
    Ok(())
}

fn module_probes(toml: &str, img: &Image) -> Res<()> {
    let names = overrides::names(toml, img)?;
    let table = overrides::load(toml)?;
    let mut listed: Vec<_> = table.values().filter(|ov| !ov.recompiled).collect();
    listed.sort_by(|a, b| a.name.cmp(&b.name));
    for ov in listed {
        for (g, kind) in &ov.globals {
            let family = kind.split(':').next().unwrap_or("");
            if ["image", "table", "vtable", "cfltcvt-table", "onexit", "stdio-world"].contains(&family) {
                continue;
            }
            let (name, offset) = overrides::global_field(toml, &ov.name, g)?;
            let size = if offset == 0 { names.sizes.get(&name).copied().unwrap_or(4).min(4) } else { 4 };
            let at = names.globals.get(&name).ok_or_else(|| RecompileError(format!("no global {name}")))?;
            println!("{} {g} {:x} {size}", ov.name, i64::from(*at) + offset);
        }
    }
    Ok(())
}

impl Record {
    /// The arrays in place of the fields that drop_renamed found renamed, bases of
    /// their own (`<base>.<field>[]`), and their elements' bases: where the new name's
    /// base is there, the older name's goes and its count and fields join the new one's;
    /// where it is not, the older one takes the new name. The inputs' pointees into it
    /// take the new name.
    fn join_renamed_arrays(&mut self, renamed: &[(String, String, String)]) {
        for (base, old, new) in renamed {
            let (old, new) = (format!("{base}.{old}"), format!("{base}.{new}"));
            let keys: Vec<String> = self.bases.keys().filter(|k| k.strip_prefix(old.as_str()).is_some_and(|r| r.starts_with('['))).cloned().collect();
            for key in keys {
                let to = format!("{new}{}", &key[old.len()..]);
                self.rename_base(&key, &to);
            }
        }
    }

    /// The base `old` joined into `new`, or renamed `new` where there is none, with
    /// the bases whose parent it is and the inputs' pointees into it.
    fn rename_base(&mut self, old: &str, new: &str) {
        for i in self.functions.values_mut().flat_map(|f| f.inputs.values_mut()) {
            for places in std::iter::once(&mut i.pointees).chain(i.historical.values_mut().map(|p| &mut p.places)) {
                let moved: Vec<String> = places.keys().filter(|k| k.strip_prefix(old).is_some_and(|r| r.starts_with('+'))).cloned().collect();
                for k in moved {
                    let n = places.remove(&k).expect("the pointee");
                    *places.entry(format!("{new}{}", &k[old.len()..])).or_default() += n;
                }
            }
        }
        for b in self.bases.values_mut() {
            if b.parent == old {
                b.parent = new.to_owned();
            }
        }
        let Some(from) = self.bases.remove(old) else { return };
        let Some(into) = self.bases.get_mut(new) else {
            self.bases.insert(new.to_owned(), from);
            return;
        };
        into.n += from.n;
        merge_dims(&mut into.dims, &from.dims);
        for (name, f) in from.fields {
            match into.fields.get_mut(&name) {
                Some(g) => join_field(g, &f),
                None => {
                    into.fields.insert(name, f);
                }
            }
        }
    }

    /// The bases of the record merged onto that the code has renamed since and that
    /// no field names (an array in place walked apart, a group of a view's objects): a
    /// base the sessions given now do not walk, whose name the code does not have in
    /// its parent, which they walk, of the kind, size, offset and strides of the one
    /// base of that parent that they walk and that the record has no other base like.
    /// A base whose field the code still has is not renamed, only not walked now (a
    /// list's items where the sessions given now have none: a unit type's telepads,
    /// beside its stealth targets, which they walk), and keeps its name.
    fn join_renamed_bases(&mut self, current: &Current) -> Vec<(String, String)> {
        let strides = |d: &Dims| d.iter().map(|x| x.0).collect::<Vec<i64>>();
        let mut pairs = Vec::new();
        for (key, b) in &self.bases {
            let name = relative(key, &b.parent);
            let field = name.split('[').next().unwrap_or("");
            if current.walks(key) || !current.walks(&b.parent) || current.has(&b.parent, name) || current.has(&b.parent, field) {
                continue;
            }
            let like: Vec<&String> = current
                .bases
                .iter()
                .filter(|(_, (kind, parent, size, offset, s))| *parent == b.parent && *kind == b.kind && *size == b.size && *offset == b.offset && *s == strides(&b.dims))
                .map(|(k, _)| k)
                .collect();
            if let [new] = like.as_slice() {
                pairs.push((key.clone(), (*new).clone()));
            }
        }
        for (old, new) in &pairs {
            self.rename_base(old, new);
        }
        pairs
    }

    /// The bases of the record merged onto whose name the code no longer has: of a
    /// parent that the sessions given now walk, and that they do not walk, which an
    /// array of a field `had` holds of the parent before drop_gone went over it and the
    /// code no longer has (renamed and not joined, or removed). The names dropped.
    fn drop_dead_bases(&mut self, current: &Current, had: &std::collections::BTreeSet<(String, String)>) -> Vec<String> {
        let dead: Vec<String> = self
            .bases
            .iter()
            .filter(|(key, b)| {
                let head = relative(key, &b.parent).split('[').next().unwrap_or("");
                !current.walks(key) && current.walks(&b.parent) && had.contains(&(b.parent.clone(), head.to_owned())) && !current.has(&b.parent, head)
            })
            .map(|(k, _)| k.clone())
            .collect();
        for key in &dead {
            self.bases.remove(key);
        }
        // And the bases under them.
        let mut under: Vec<String> = Vec::new();
        loop {
            let more: Vec<String> = self.bases.iter().filter(|(_, b)| dead.contains(&b.parent) || under.contains(&b.parent)).map(|(k, _)| k.clone()).collect();
            if more.is_empty() {
                break;
            }
            for k in &more {
                self.bases.remove(k);
            }
            under.extend(more);
        }
        dead.into_iter().chain(under).collect()
    }

    /// The fields of the record merged onto that the code has renamed since: where
    /// a session given now names a field of the same base, type, offset, size and
    /// dimensions' strides (their counts are the largest index a run saw, which differ
    /// from walk to walk), the older name goes, and its values join the new name's.
    /// The check lays a base's fields out by offset, and a field under its old name
    /// would stand for the renamed one with the older sessions' values alone; joined,
    /// a rename keeps what the older sessions saw.
    fn drop_renamed(&mut self, current: &Current) -> Vec<(String, String, String)> {
        let strides = |d: &Dims| d.iter().map(|x| x.0).collect::<Vec<i64>>();
        let mut done = Vec::new();
        for (key, b) in &mut self.bases {
            let renamed: Vec<(String, String)> = b
                .fields
                .iter()
                .filter(|(name, _)| !current.has(key, name))
                .filter_map(|(old, f)| {
                    b.fields
                        .iter()
                        .find(|(name, g)| {
                            current.fields.contains_key(&(key.clone(), (*name).clone()))
                                && g.kind == f.kind
                                && g.offset == f.offset
                                && g.size == f.size
                                && strides(&g.dims) == strides(&f.dims)
                        })
                        .map(|(name, _)| (old.clone(), name.clone()))
                })
                .collect();
            for (old, name) in renamed {
                let from = b.fields.remove(&old).expect("the renamed field");
                join_field(b.fields.get_mut(&name).expect("its new name"), &from);
                done.push((key.clone(), old, name));
            }
        }
        done
    }

    /// The fields of the record merged onto that the code no longer has: the walk
    /// names every field of a view it visits but those it walks apart, which it
    /// declares, so a field of a base that the sessions given now walk, which none of
    /// them names or declares and drop_renamed did not join, was removed, or renamed
    /// into one that the walk does not record (a text, which it hashes whole). Kept,
    /// the check would go on reading its bytes as the old field's. The names dropped,
    /// as `<base>|<field>`.
    fn drop_gone(&mut self, current: &Current) -> Vec<String> {
        let mut gone = Vec::new();
        for (key, b) in &mut self.bases {
            if !current.walks(key) {
                continue;
            }
            b.fields.retain(|name, _| {
                let keep = current.has(key, name);
                if !keep {
                    gone.push(format!("{key}|{name}"));
                }
                keep
            });
        }
        gone
    }

    /// The functions of the record merged onto that overrides.toml no longer has
    /// (renamed or no longer hand-written), whose inputs no check reads.
    fn drop_dead_functions(&mut self, names: &std::collections::BTreeSet<String>) -> Vec<String> {
        let dead: Vec<String> = self.functions.keys().filter(|f| !names.contains(*f)).cloned().collect();
        for f in &dead {
            self.functions.remove(f);
        }
        dead
    }
}

/// A base's name below its parent's: `cities[].citizen_objects[]` of `cities[]` is
/// `citizen_objects[]`.
fn relative<'a>(key: &'a str, parent: &str) -> &'a str {
    key.strip_prefix(parent).map_or(key, |r| r.strip_prefix('.').unwrap_or(r))
}

/// Another record's values of a field joined to `into`'s, as add_field adds a
/// session's.
fn join_field(into: &mut Field, from: &Field) {
    let sum = |a: Option<u64>, b: Option<u64>| if a.is_none() && b.is_none() { None } else { Some(a.unwrap_or(0) + b.unwrap_or(0)) };
    into.addresses = sum(into.addresses, from.addresses);
    into.nulls = sum(into.nulls, from.nulls);
    into.nans = sum(into.nans, from.nans);
    if from.n > 0 {
        if into.n == 0 {
            into.lo = from.lo;
            into.hi = from.hi;
            into.values = from.values.clone();
        } else {
            into.lo = match (into.lo, from.lo) {
                (Some(a), Some(b)) => Some(a.min(b)),
                (a, b) => a.or(b),
            };
            into.hi = match (into.hi, from.hi) {
                (Some(a), Some(b)) => Some(a.max(b)),
                (a, b) => a.or(b),
            };
            if into.values.is_some() || from.values.is_some() {
                into.values = Some(merge_values(into.values.as_ref().unwrap_or(&None), from.values.as_ref().unwrap_or(&None)));
            }
        }
    }
    into.n += from.n;
    merge_dims(&mut into.dims, &from.dims);
}

/// `--older <module>=<overrides.toml>`: an older overrides.toml of a module, whose
/// names resolve those of a record written then that today's do not have.
fn older(keys: &mut Keys, arg: Option<&String>) -> Res<()> {
    let spec = arg.ok_or_else(|| RecompileError("--older needs <module>=<overrides.toml>".into()))?;
    let (file, path) = spec.split_once('=').ok_or_else(|| RecompileError(format!("{spec} is not <module>=<overrides.toml>")))?;
    let module = keys::module_index(file).ok_or_else(|| RecompileError(format!("{file} is no module")))?;
    keys.add_older(module, path, &overrides::read(path)?)
}

/// A record's file as text with today's names (canonical), how many sessions it
/// sums, its stamp and its inputs: of a record that its generator wrote (`intact`).
fn read_record(path: &str, keys: &Keys) -> Res<(String, u64, Stamp, Option<Inputs>)> {
    let located = |e: RecompileError| RecompileError(format!("{path}: {}", e.0));
    let data = std::fs::read(path).map_err(|e| RecompileError(format!("{path}: {e}")))?;
    intact(path, &data)?;
    let (text, n) = unpack(&data, keys).map_err(located)?;
    Ok((canonical(&text, keys).map_err(located)?, n, stamp_of(&data).map_err(located)?, inputs_of(&data).map_err(located)?))
}

/// A session's record without its `stamp` lines, and the functions they name: the
/// hand-written functions of the build that recorded it.
fn session_stamp(text: &str, keys: &Keys) -> Res<(String, BTreeSet<stamp::Function>)> {
    let (mut rest, mut set, mut unknown) = (String::with_capacity(text.len()), BTreeSet::new(), Vec::new());
    for line in text.lines() {
        match line.strip_prefix("stamp\t") {
            Some(name) => match keys.function(name) {
                Some(f) => {
                    set.insert(f);
                }
                None => unknown.push(name),
            },
            None => {
                rest.push_str(line);
                rest.push('\n');
            }
        }
    }
    if !unknown.is_empty() {
        return Err(RecompileError(format!("its stamp names {} functions that no overrides.toml has: {}", unknown.len(), unknown.join(", "))));
    }
    if set.is_empty() {
        return Err(RecompileError("it has no stamp: a shadow build from before #392 recorded it, so rebuild the shadow build".into()));
    }
    Ok((rest, set))
}

/// A session's name: its record's file name without `.ranges`.
fn session_name(path: &str) -> String {
    std::path::Path::new(path).file_stem().map_or_else(|| path.to_owned(), |s| s.to_string_lossy().into_owned())
}

fn merge(argv: &[String]) -> Res<()> {
    let mut out = data_dir().join("ranges.bin").to_string_lossy().into_owned();
    let mut keys = Keys::load(&repo_root())?;
    // The record merged onto and the sessions given now, read first: what the
    // sessions say of the code as it is decides what of the older record stays.
    let (mut onto, mut sessions) = (Vec::new(), Vec::new());
    let mut k = 0;
    while k < argv.len() {
        match argv[k].as_str() {
            "--out" => {
                k += 1;
                out = argv.get(k).ok_or_else(|| RecompileError("--out needs a file".into()))?.clone();
            }
            "--onto" => {
                k += 1;
                onto.push(argv.get(k).ok_or_else(|| RecompileError("--onto needs a record".into()))?.clone());
            }
            "--older" => {
                k += 1;
                older(&mut keys, argv.get(k))?;
            }
            path => sessions.push(path.to_owned()),
        }
        k += 1;
    }
    // The sessions' stamps and definitions replace those the records merged onto have
    // of them; those are of the game binaries the metadata has today.
    let mut stamp = Stamp::default();
    let root = repo_root();
    let mut inputs = Inputs { games: Inputs::games_today(&root)?, sessions: BTreeMap::new() };
    let onto: Vec<(String, String, u64)> = onto
        .into_iter()
        .map(|path| {
            let (text, n, s, i) = read_record(&path, &keys)?;
            stamp.join(s);
            if let Some(i) = i {
                if i.games != inputs.games {
                    return Err(RecompileError(format!("{path}: recorded on the game binaries {:?}, not the metadata's {:?}", i.games, inputs.games)));
                }
                inputs.sessions.extend(i.sessions);
            }
            Ok((path, text, n))
        })
        .collect::<Res<_>>()?;
    let definitions = definitions(&root)?;
    let sessions: Vec<(String, String)> = sessions
        .into_iter()
        .map(|path| {
            let located = |e: RecompileError| RecompileError(format!("{path}: {}", e.0));
            let text = std::fs::read_to_string(&path).map_err(|e| RecompileError(format!("{path}: {e}")))?;
            let (text, set) = session_stamp(&text, &keys).map_err(located)?;
            let name = session_name(&path);
            match definitions.get(&name) {
                Some(d) => inputs.sessions.insert(name.clone(), d.clone()),
                None => inputs.sessions.remove(&name),
            };
            stamp.set(&name, set);
            let text = canonical(&text, &keys).map_err(located)?;
            Ok((path, text))
        })
        .collect::<Res<_>>()?;
    let mut current = Current::default();
    for (_, text) in &sessions {
        current.add(text);
    }
    let mut record = Record::default();
    let mut stale = std::collections::BTreeSet::new();
    for (path, text, n) in &onto {
        record.add(text, &current, &mut stale).map_err(|e| RecompileError(format!("{path}: {}", e.0)))?;
        record.sessions += n - 1;
    }
    for (path, text) in &sessions {
        record.add(text, &current, &mut stale).map_err(|e| RecompileError(format!("{path}: {}", e.0)))?;
    }
    let say = |what: &str, names: &[String]| {
        if !names.is_empty() {
            eprintln!("{out}: {} {what}: {}", names.len(), names.join(" "));
        }
    };
    for (base, field) in &stale {
        eprintln!("{out}: {base}|{field}: the older layout's values dropped, as the code's layout of it differs");
    }
    // Renamed fields, the arrays that go with them, and renamed bases, until no more
    // are found: a joined base's own fields may have been renamed too.
    loop {
        let renamed = record.drop_renamed(&current);
        record.join_renamed_arrays(&renamed);
        let bases = record.join_renamed_bases(&current);
        let names: Vec<String> = renamed.iter().map(|(b, o, n)| format!("{b}|{o}={n}")).chain(bases.iter().map(|(o, n)| format!("{o}={n}"))).collect();
        say("renamed fields and bases joined", &names);
        if renamed.is_empty() && bases.is_empty() {
            break;
        }
    }
    let had: std::collections::BTreeSet<(String, String)> = record.bases.iter().flat_map(|(k, b)| b.fields.keys().map(move |f| (k.clone(), f.clone()))).collect();
    say("fields the code no longer has dropped", &record.drop_gone(&current));
    say("bases of arrays the code no longer has dropped", &record.drop_dead_bases(&current, &had));
    if !sessions.is_empty() {
        // Of each module's overrides.toml (module.rs): a name is one function's in all.
        let mut names: std::collections::BTreeSet<String> = std::collections::BTreeSet::new();
        for m in crate::module::MODULES {
            let toml = m.overrides();
            if std::path::Path::new(&toml).exists() {
                names.extend(overrides::load(&toml)?.values().map(|o| o.name.clone()));
            }
        }
        say("functions overrides.toml no longer has dropped", &record.drop_dead_functions(&names));
        // A function that comes back later is one that no session has been
        // recorded against since.
        stamp.retain_functions(|f| keys.has(f));
    }
    let list: BTreeSet<String> = stamp::session_list(&repo_root())?.into_iter().collect();
    say("sessions golden-sessions.txt no longer has dropped from the stamp", &stamp.retain_sessions(&list));
    inputs.sessions.retain(|s, _| stamp.has_session(s));
    let mut sections = vec![(RECORD, record.section(&keys)?)];
    if !stamp.is_empty() {
        sections.push((stamp::TAG, stamp.pack()));
    }
    sections.push((INPUTS, inputs.pack()));
    std::fs::write(&out, file(&sections)).map_err(|e| RecompileError(format!("{out}: {e}")))?;
    eprintln!("{out}: {} sessions, {} walks, {} calls, {} functions, {} bases", record.sessions, record.walks, record.calls, record.functions.len(), record.bases.len());
    eprint!("{}", stamp.summary(&list.into_iter().collect::<Vec<_>>()));
    Ok(())
}

/// `recomp ranges convert <record> <out> [--older <module>=<overrides.toml>]...`: a
/// record of an earlier format in this one, which keys its functions and globals by
/// address, its names resolved through today's overrides.toml and then the older ones
/// given (the checkout's of the commit that last wrote the record, where names have
/// changed since). It is the merge of that record alone.
fn convert(argv: &[String]) -> Res<()> {
    let [record, out, rest @ ..] = argv else {
        return Err(RecompileError("usage: recomp ranges convert <record> <out> [--older <module>=<overrides.toml>]...".into()));
    };
    let mut args = vec!["--onto".to_owned(), record.clone(), "--out".to_owned(), out.clone()];
    for pair in rest.chunks(2) {
        match pair {
            [flag, spec] if flag == "--older" => args.extend([flag.clone(), spec.clone()]),
            _ => return Err(RecompileError(format!("{}: not --older <module>=<overrides.toml>", pair.join(" ")))),
        }
    }
    merge(&args)
}

/// A record's text, as the sessions write theirs, with its count of sessions first: to
/// compare two records.
fn text(path: &str) -> Res<()> {
    let (text, sessions, _, _) = read_record(path, &Keys::load(&repo_root())?)?;
    println!("sessions\t{sessions}");
    print!("{text}");
    Ok(())
}

/// `recomp ranges unrecorded`: the overrides suite's verdict on the record without
/// running it (#392), of every hand-written function with a world (no `untested`):
/// those the record is stale for, those no session calls that unrecorded.toml does
/// not explain, and with `--all` those it does. Fails if any of the first two.
fn unrecorded(all: bool) -> Res<bool> {
    let root = repo_root();
    let keys = Keys::load(&root)?;
    let data = crate::util::read_file(&crate::util::path_str(&data_dir().join("ranges.bin")))?;
    let recorded = functions_of(&data)?;
    let stamp = stamp_of(&data)?;
    let list = stamp::session_list(&root)?;
    let table = crate::evidence::unrecorded_names()?;
    let mut tested: Vec<String> = Vec::new();
    for m in crate::module::MODULES {
        let toml = m.overrides();
        if std::path::Path::new(&toml).exists() {
            tested.extend(overrides::load(&toml)?.values().filter(|ov| !ov.recompiled && ov.untested.is_empty()).map(|ov| ov.name.clone()));
        }
    }
    let functions: Vec<(&str, stamp::Function)> = tested.iter().filter_map(|n| keys.function(n).map(|f| (n.as_str(), f))).collect();
    let u = stamp::judge(&functions, |f| recorded.contains(&f), &stamp, &list, &table);
    for (name, lacking) in &u.stale {
        println!("stale\t{name}\t{} of {} sessions lack it", lacking.len(), list.len());
    }
    for name in &u.unexplained {
        println!("unexplained\t{name}");
    }
    if all {
        for name in &u.explained {
            println!("explained\t{name}");
        }
    }
    eprintln!("{} hand-written functions with a world: {} the record is stale for, {} that no session calls without an entry in unrecorded.toml, {} explained there", functions.len(), u.stale.len(), u.unexplained.len(), u.explained.len());
    Ok(u.stale.is_empty() && u.unexplained.is_empty())
}

pub fn main(argv: &[String]) -> i32 {
    if let [c, rest @ ..] = argv
        && c == "unrecorded"
        && rest.iter().all(|a| a == "--all")
    {
        return match unrecorded(!rest.is_empty()) {
            Ok(good) => i32::from(!good),
            Err(e) => {
                eprintln!("error: {e}");
                1
            }
        };
    }
    let done = match argv {
        [c, exe] if c == "probes" => probes(exe),
        [c, rest @ ..] if c == "merge" => merge(rest),
        [c, rest @ ..] if c == "convert" => convert(rest),
        [c, record] if c == "text" => text(record),
        _ => Err(RecompileError(
            "usage: recomp ranges probes <exe>\n       recomp ranges merge [--out <file>] [--onto <record>] [--older <module>=<overrides.toml>] <session>...\n       recomp ranges convert <record> <out> [--older <module>=<overrides.toml>]...\n       recomp ranges text <record>\n       recomp ranges unrecorded [--all]".into(),
        )),
    };
    match done {
        Ok(()) => 0,
        Err(e) => {
            eprintln!("error: {e}");
            1
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// Keys of a function `function` at 0x401000, whose state sets the global `global`
    /// at 0x500100 and the dword 4 into it, as an overrides.toml gives them.
    fn keys_named(function: &str, global: &str) -> Keys {
        let text = format!(
            "[globals]\n{global} = {{ address = 0x500100, size = 8 }}\n[{function}]\naddress = 0x401000\nlevel = \"native\"\nglobals = {{ {global} = \"int\", \"{global}+4\" = \"int\" }}\n"
        );
        let mut keys = Keys::default();
        keys.add(0, "test.toml", &overrides::parse_table(&text).unwrap()).unwrap();
        keys
    }

    // A function and a global renamed in overrides.toml keep the record's values: the
    // record keys them by address, and reads back with the new names, which a session
    // of the new names adds to.
    #[test]
    fn a_rename_keeps_the_values() {
        let session = |f: &str, g: &str, n: u64, v: i64| {
            format!("record\t1\t{n}\nrecorder\t1\nfunction\t{f}\t{n}\ninput\tecx\t{n}\t0\t0\t{n}\t{v}\t{v}\t{v}\ninput\tg:{g}+4\t{n}\t0\t0\t{n}\t{v}\t{v}\t{v}\n")
        };
        let (old, new) = (keys_named("city_grow", "growth_cap"), keys_named("city_grow_food", "food_cap"));
        let mut r = Record::default();
        r.add(&canonical(&session("city_grow", "growth_cap", 3, 7), &old).unwrap(), &Current::default(), &mut Default::default()).unwrap();
        let packed = r.pack(&old).unwrap();
        let (text, _) = unpack(&packed, &new).unwrap();
        assert!(!text.contains("city_grow\t") && !text.contains("growth_cap"), "{text}");
        let mut r = Record::default();
        for t in [text, session("city_grow_food", "food_cap", 2, 9)] {
            r.add(&canonical(&t, &new).unwrap(), &Current::default(), &mut Default::default()).unwrap();
        }
        let i = &r.functions["city_grow_food"].inputs["g:food_cap+4"];
        assert_eq!((i.n, i.lo, i.hi, i.values.clone()), (5, Some(7), Some(9), Some(Some(vec![7, 9]))));
        // A name that the checkout's overrides.toml does not have is refused; an older
        // one's resolves it.
        let err = canonical(&session("city_grow", "growth_cap", 1, 1), &new).unwrap_err();
        assert!(err.0.contains("function city_grow"), "{}", err.0);
        let mut both = keys_named("city_grow_food", "food_cap");
        let older = "[globals]\ngrowth_cap = { address = 0x500100 }\n[city_grow]\naddress = 0x401000\n";
        both.add_older(0, "older.toml", &overrides::parse_table(older).unwrap()).unwrap();
        let text = canonical(&session("city_grow", "growth_cap", 1, 1), &both).unwrap();
        assert!(text.contains("function\tcity_grow_food\t") && text.contains("input\tg:food_cap+4\t"), "{text}");
    }

    // Keys that today's overrides.toml has no name of read back as their addresses,
    // which resolve to the same keys.
    #[test]
    fn unnamed_keys_keep_their_addresses() {
        let keys = keys_named("f", "guard");
        let text = "record\t1\t1\nfunction\tf\t1\ninput\tg:guard+0x8\t1\t0\t0\t1\t2\t2\t2\n";
        let mut r = Record::default();
        r.add(&canonical(text, &keys).unwrap(), &Current::default(), &mut Default::default()).unwrap();
        let packed = r.pack(&keys).unwrap();
        let (text, _) = unpack(&packed, &keys_named("g", "other")).unwrap();
        assert!(text.contains("function\tg\t1\ninput\tg:other+0x8\t"), "{text}");
        let (text, _) = unpack(&packed, &Keys::default()).unwrap();
        assert!(text.contains("function\t@Civ3Conquests.exe:0x00401000\t1\ninput\tg:@0x00500100+0x8\t"), "{text}");
        let mut again = Record::default();
        again.add(&canonical(&text, &Keys::default()).unwrap(), &Current::default(), &mut Default::default()).unwrap();
        assert_eq!(again.pack(&Keys::default()).unwrap(), packed);
    }

    // A session's stamp lines name the build's hand-written functions, which the
    // file keeps in a section of its own beside the record.
    #[test]
    fn a_session_stamp_goes_to_its_section() {
        let keys = keys_named("draw", "counter");
        let (rest, set) = session_stamp("record\t0\t1\nstamp\tdraw\nfunction\tdraw\t1\n", &keys).unwrap();
        assert_eq!(rest, "record\t0\t1\nfunction\tdraw\t1\n");
        assert_eq!(set, [(0, 0x401000)].into_iter().collect());
        assert!(session_stamp("record\t0\t1\n", &keys).unwrap_err().0.contains("it has no stamp"));
        assert!(session_stamp("stamp\tpaint\n", &keys).unwrap_err().0.contains("no overrides.toml has: paint"));
        let mut record = Record::default();
        record.add(&canonical(&rest, &keys).unwrap(), &Current::default(), &mut Default::default()).unwrap();
        let mut stamp = Stamp::default();
        stamp.set(&session_name("out/benchmark.ranges"), set);
        let data = file(&[(RECORD, record.section(&keys).unwrap()), (stamp::TAG, stamp.pack())]);
        assert_eq!(stamp_of(&data).unwrap(), stamp);
        assert_eq!(stamp.lacking(&["benchmark".to_owned()], (0, 0x401000)), Vec::<&str>::new());
        assert_eq!(functions_of(&data).unwrap(), [(0, 0x401000)].into_iter().collect());
        assert!(stamp_of(&record.pack(&keys).unwrap()).unwrap().is_empty());
    }

    // A section that this reader does not know is left out: a later format adds one.
    #[test]
    fn unknown_sections_are_left_out() {
        let keys = keys_named("f", "guard");
        let mut r = Record::default();
        r.add("record\t1\t1\nfunction\tf\t1\ninput\tecx\t1\t0\t0\t1\t2\t2\t2\n", &Current::default(), &mut Default::default()).unwrap();
        let packed = r.pack(&keys).unwrap();
        let mut later = packed.clone();
        later.extend([9, 3, 1, 2, 3]);
        assert_eq!(unpack(&later, &keys).unwrap(), unpack(&packed, &keys).unwrap());
        assert!(unpack(&packed[..packed.len() - 1], &keys).is_err());
    }

    /// The record of `old` merged onto, then `new`, the session given now, as merge does it.
    fn merged(old: &str, new: &str) -> (Record, Current, Vec<String>) {
        let mut current = Current::default();
        current.add(new);
        let mut r = Record::default();
        let mut stale = std::collections::BTreeSet::new();
        r.add(old, &current, &mut stale).unwrap();
        r.add(new, &current, &mut stale).unwrap();
        (r, current, stale.into_iter().map(|(b, f)| format!("{b}|{f}")).collect())
    }

    #[test]
    fn pointee_sources_preserve_history_without_downgrading_evidence() {
        let old = "record\t1\t100\nfunction\tf\t100\ninput\tecx\t105\t0\t100\t5\t-9\t99\t-9,99\npointee\tunits[]+0x0\t100\n";
        let new = "record\t1\t4\nrecorder\t1\nfunction\tf\t4\ninput\tecx\t4\t0\t4\t0\npointee\teffects[]+0x0\t3\n";
        for (first, second) in [(old, new), (new, old)] {
            let (r, _, _) = merged(first, second);
            let input = &r.functions["f"].inputs["ecx"];
            assert_eq!((input.n, input.lo, input.hi), (109, Some(-9), Some(99)));
            assert_eq!((input.pointee_source, input.pointee_pointers), (1, 4));
            assert_eq!(input.pointees.len(), 1);
            assert_eq!(input.pointees["effects[]+0x0"], 3);
            assert_eq!(input.historical[&0].pointers, 100);
            assert_eq!(input.historical[&0].places["units[]+0x0"], 100);
            let keys = keys_named("f", "guard");
            let packed = r.pack(&keys).unwrap();
            let (text, sessions) = unpack(&packed, &keys).unwrap();
            let mut roundtrip = Record::default();
            roundtrip.add(&text, &Current::default(), &mut Default::default()).unwrap();
            roundtrip.sessions = sessions;
            assert_eq!(roundtrip.pack(&keys).unwrap(), packed);
        }
    }

    #[test]
    fn trusted_unknown_pointees_replace_legacy_guesses() {
        let old = "record\t1\t1\nfunction\tf\t1\ninput\tecx\t1\t0\t1\t0\npointee\tunits[]+0x0\t1\n";
        let new = "record\t1\t1\nrecorder\t1\nfunction\tf\t1\ninput\tecx\t1\t0\t1\t0\n";
        let (r, _, _) = merged(old, new);
        let i = &r.functions["f"].inputs["ecx"];
        assert!(i.pointees.is_empty());
        assert_eq!((i.pointee_source, i.pointee_pointers), (1, 1));
        assert_eq!(i.historical[&0].places.len(), 1);
    }

    #[test]
    fn legacy_binary_keeps_its_bounds_and_unverified_pointees() {
        let mut w = Writer::default();
        w.string("legacy fixture");
        for n in [1, 2, 3, 0, 1] { w.u(n); }
        w.string("f"); w.u(2); w.u(1);
        w.string("ecx");
        for n in [2, 0, 1, 1] { w.u(n); }
        w.body.push(1 | 2 | 8);
        w.s(-9); w.s(99);
        w.u(1); w.string("units[]+0x0"); w.u(1);
        let mut legacy = LEGACY_MAGIC.to_vec();
        let mut head = Writer::default();
        head.u(w.strings.len() as u64);
        for s in &w.strings { head.u(s.len() as u64); head.body.extend_from_slice(s.as_bytes()); }
        legacy.extend(head.body); legacy.extend(w.body);
        let (text, sessions) = unpack(&legacy, &Keys::default()).unwrap();
        assert_eq!(sessions, 3);
        let mut r = Record::default();
        r.add(&text, &Current::default(), &mut Default::default()).unwrap();
        let i = &r.functions["f"].inputs["ecx"];
        assert_eq!((i.n, i.lo, i.hi), (2, Some(-9), Some(99)));
        assert_eq!((i.pointee_source, i.pointee_pointers), (0, 1));
        assert_eq!(i.pointees["units[]+0x0"], 1);
    }

    // A field the code renamed keeps the older record's values under its new name.
    #[test]
    fn a_renamed_field_keeps_its_values() {
        let field = |name: &str, at: i64, n: u64, lo: i64, hi: i64| format!("field\t{name}\ti\t4\t{at}\t-\t{n}\t0\t{lo}\t{hi}\t{lo},{hi}");
        let old = format!("record\t1\t10\nbase\tgame\ts\t-\t0\t4096\t0\t1\t-\n{}\n{}\n", field("per_building_1", 0x4F8, 5, 1, 9), field("turn", 0x54, 1, 2, 2));
        let new = format!("record\t1\t10\nbase\tgame\ts\t-\t0\t4096\t0\t1\t-\n{}\n", field("wonder_cities", 0x4F8, 2, 3, 20));
        let (mut r, current, _) = merged(&old, &new);
        r.drop_renamed(&current);
        let fields = &r.bases["game"].fields;
        assert!(!fields.contains_key("per_building_1"));
        let f = &fields["wonder_cities"];
        assert_eq!(f.n, 7);
        assert!(matches!(f.lo, Some(Num::Int(1))) && matches!(f.hi, Some(Num::Int(20))));
        assert_eq!(f.values, Some(Some(vec![1, 3, 9, 20])));
        // A field of another offset that the new sessions do not name is gone from the code.
        assert_eq!(r.drop_gone(&current), vec!["game|turn".to_owned()]);
        assert!(!r.bases["game"].fields.contains_key("turn"));
    }

    // A field renamed into a text, which the walk does not record, goes; the fields of a
    // base that the new sessions do not walk stay as they were.
    #[test]
    fn a_field_gone_from_the_code_goes() {
        let field = |name: &str, at: i64| format!("field\t{name}\tu\t1\t{at}\t-\t3\t0\t0\t0\t0");
        let old = format!("record\t1\t10\nbase\tgame\tr\t\t0\t1304\t0\t1\t-\n{}\n{}\nbase\tmap\tr\t\t0\t64\t0\t1\t-\n{}\n", field("unknown_15d", 349), field("is_pbem", 348), field("unknown_04", 4));
        let new = format!("record\t1\t10\nbase\tgame\tr\t\t0\t1304\t0\t1\t-\n{}\n", field("is_pbem", 348));
        let (mut r, current, _) = merged(&old, &new);
        r.drop_renamed(&current);
        assert_eq!(r.drop_gone(&current).len(), 1);
        assert!(!r.bases["game"].fields.contains_key("unknown_15d"));
        assert_eq!(r.bases["game"].fields["is_pbem"].n, 6);
        assert_eq!(r.bases["map"].fields["unknown_04"].n, 3);
    }

    // A field that the walk walks apart and names only under a condition (a go-to's path,
    // a player's arrays) stays where the sessions given now named none of it.
    #[test]
    fn a_field_walked_under_a_condition_stays() {
        let unit = |extra: &str| format!("record\t1\t10\nbase\tunits[]\th\t\t0\t1028\t0\t1\t-\nfield\tx\ti\t4\t36\t-\t1\t0\t3\t3\t3\n{extra}");
        let old = unit("field\tpath[]\tu\t1\t0x20c\t1:256\t5\t0\t0\t7\t0,7\n");
        let new = unit("declare\tpath\n");
        let (mut r, current, _) = merged(&old, &new);
        r.drop_renamed(&current);
        assert!(r.drop_gone(&current).is_empty());
        assert_eq!(r.bases["units[]"].fields["path[]"].n, 5);
        // Without the declaration it would have gone.
        let (mut r, current, _) = merged(&old, &unit(""));
        r.drop_renamed(&current);
        assert_eq!(r.drop_gone(&current), vec!["units[]|path[]".to_owned()]);
    }

    // A base's element itself, which a walk names only where it is no object, stays.
    #[test]
    fn an_element_named_under_a_condition_stays() {
        let tiles = |extra: &str| format!("record\t1\t10\nbase\tscenario.map.tiles[]\th\tscenario\t0\t220\t0\t9\t-\nfield\tart\ti\t4\t16\t-\t9\t0\t1\t1\t1\n{extra}");
        let (mut r, current, _) = merged(&tiles("field\t\tp\t4\t0\t-\t2\t2\n"), &tiles(""));
        r.drop_renamed(&current);
        assert!(r.drop_gone(&current).is_empty());
        assert_eq!(r.bases["scenario.map.tiles[]"].fields[""].n, 2);
    }

    // A renamed array in place, walked to a run-time bound, is joined though its count
    // differs; a field renamed and retyped at once is not joined.
    #[test]
    fn a_rename_matches_strides_and_type() {
        let base = "record\t1\t10\nbase\tp\tr\t\t0\t256\t0\t1\t-\n";
        let old = format!("{base}field\tunknown_10[]\ti\t2\t16\t2:5\t3\t0\t0\t4\t0,4\nfield\tunknown_40\ti\t4\t64\t-\t1\t0\t9\t9\t9\n");
        let new = format!("{base}field\tcounts[]\ti\t2\t16\t2:9\t1\t0\t8\t8\t8\nfield\tweight\tf\t4\t64\t-\t1\t1.5\t1.5\t0\n");
        let (mut r, current, _) = merged(&old, &new);
        let renamed = r.drop_renamed(&current);
        assert_eq!(renamed, vec![("p".to_owned(), "unknown_10[]".to_owned(), "counts[]".to_owned())]);
        assert_eq!(r.bases["p"].fields["counts[]"].n, 4);
        assert_eq!(r.drop_gone(&current), vec!["p|unknown_40".to_owned()]);
        assert_eq!(r.bases["p"].fields["weight"].n, 1);
    }

    // A field that keeps its name while its offset is corrected keeps the new layout,
    // without the older layout's values.
    #[test]
    fn a_corrected_layout_replaces_the_old() {
        let base = "record\t1\t10\nbase\tp\tr\t\t0\t256\t0\t1\t-\n";
        let old = format!("{base}field\tscore\ti\t4\t20\t-\t4\t0\t1\t5\t1,5\n");
        let new = format!("{base}field\tscore\ti\t4\t24\t-\t1\t0\t9\t9\t9\n");
        let (r, _, stale) = merged(&old, &new);
        assert_eq!(stale, vec!["p|score".to_owned()]);
        let f = &r.bases["p"].fields["score"];
        assert_eq!((f.offset, f.n), (24, 1));
        assert!(matches!(f.lo, Some(Num::Int(9))));
    }

    // A field that the walk now declares a number loses the addresses that the older
    // records counted, with their values.
    #[test]
    fn a_declared_number_drops_the_addresses() {
        let base = "record\t1\t10\nbase\tscenario\tr\t\t0\t256\t0\t1\t-\n";
        let old = format!("{base}field\tio.fourcc\tu\t4\t8\t-\t0\t7\t0\t0\t-\n");
        let new = format!("{base}field\tio.fourcc\tU\t4\t8\t-\t2\t0\t541346114\t541346114\t541346114\n");
        let (r, _, stale) = merged(&old, &new);
        assert_eq!(stale, vec!["scenario|io.fourcc".to_owned()]);
        let f = &r.bases["scenario"].fields["io.fourcc"];
        assert_eq!((f.kind, f.n, f.addresses), (b'U', 2, Some(0)));
        assert!(matches!(f.lo, Some(Num::Int(541346114))));
    }

    // An array in place that the code renamed, a base of its own, keeps the older record's values; the
    // others of its kind, parent and size stay apart.
    #[test]
    fn a_renamed_array_keeps_its_values() {
        let game = |field: &str| format!("base\tgame\tr\t\t0\t1304\t0\t1\t-\nfield\t{field}\tp\t4\t1272\t-\t1\t0\nfield\tper_building_3\tp\t4\t1280\t-\t1\t0");
        let array = |name: &str, n: u64, lo: i64, hi: i64| format!("base\tgame.{name}[]\th\tgame\t0\t4\t0\t{n}\t-\nfield\t\ti\t4\t0\t-\t{n}\t0\t{lo}\t{hi}\t{lo},{hi}");
        let pointee = |place: &str| format!("function\tcity_tourism\t1\ninput\ts0\t1\t0\t1\t0\npointee\t{place}\t1");
        let old = format!("record\t1\t10\n{}\n{}\n{}\n{}\n", game("per_building_1"), array("per_building_1", 3, -1, 7), array("per_building_3", 4, 0, 1), pointee("game.per_building_1[]+0x4"));
        let new = format!("record\t1\t10\n{}\n{}\n{}\n{}\n", game("wonder_cities"), array("wonder_cities", 2, 0, 30), array("per_building_3", 1, 0, 0), pointee("game.wonder_cities[]+0x4"));
        let (mut r, current, _) = merged(&old, &new);
        let renamed = r.drop_renamed(&current);
        r.join_renamed_arrays(&renamed);
        assert!(!r.bases.contains_key("game.per_building_1[]"));
        let b = &r.bases["game.wonder_cities[]"];
        assert_eq!(b.n, 5);
        let f = &b.fields[""];
        assert!(matches!(f.lo, Some(Num::Int(-1))) && matches!(f.hi, Some(Num::Int(30))));
        assert_eq!(f.values, Some(Some(vec![-1, 0, 7, 30])));
        assert_eq!(r.bases["game.per_building_3[]"].n, 5);
        assert_eq!(r.bases.len(), 3);
        let pointees = &r.functions["city_tourism"].inputs["s0"].pointees;
        assert_eq!(pointees.len(), 1);
        assert_eq!(pointees["game.wonder_cities[]+0x4"], 2);
    }

    // A renamed array whose new name the sessions given now did not walk takes the new name;
    // a renamed group, which no field names, joins the one base of its parent like it; an
    // element's field renamed in the same recording joins its new name.
    #[test]
    fn renamed_bases_join() {
        let p = |field: &str| format!("base\tplayers[]\te\tplayers\t0\t8420\t0\t1\t-\nfield\t{field}\tp\t4\t5600\t-\t1\t0");
        let old = format!(
            "record\t1\t10\n{}\nbase\tplayers[].unknown_15e0[]\th\tplayers[]\t0\t2\t0\t5\t-\nfield\t\ti\t2\t0\t-\t5\t0\t0\t3\t0,3\nbase\tcities[]\th\t\t0\t1348\t0\t1\t-\nbase\tcities[].people[]\th\tcities[]\t0\t300\t0\t2\t-\nfield\tunknown_8\ti\t4\t8\t-\t2\t0\t1\t2\t1,2\n",
            p("unknown_15e0")
        );
        let new = format!(
            "record\t1\t10\n{}\nbase\tcities[]\th\t\t0\t1348\t0\t1\t-\nbase\tcities[].citizen_objects[]\th\tcities[]\t0\t300\t0\t1\t-\nfield\tmood\ti\t4\t8\t-\t1\t0\t2\t2\t2\n",
            p("improvements_ordered")
        );
        let (mut r, current, _) = merged(&old, &new);
        let renamed = r.drop_renamed(&current);
        r.join_renamed_arrays(&renamed);
        assert!(!r.bases.contains_key("players[].unknown_15e0[]"));
        assert_eq!(r.bases["players[].improvements_ordered[]"].n, 5);
        assert_eq!(r.join_renamed_bases(&current), vec![("cities[].people[]".to_owned(), "cities[].citizen_objects[]".to_owned())]);
        assert_eq!(r.drop_renamed(&current), vec![("cities[].citizen_objects[]".to_owned(), "unknown_8".to_owned(), "mood".to_owned())]);
        assert_eq!(r.bases["cities[].citizen_objects[]"].fields["mood"].n, 3);
    }

    // A list's items that the sessions given now do not walk, whose field they still name,
    // keep their name though they walk one base like it: the unit types' telepads, of no
    // unit type outside the telepads session, are not their stealth targets.
    #[test]
    fn an_unwalked_list_keeps_its_name() {
        let ty = "base\tunit_types[]\th\t\t0\t312\t0\t2\t-\nfield\tunit_telepads.items.items\tp\t4\t232\t-\t2\t1\nfield\tstealth_targets.items.items\tp\t4\t260\t-\t2\t0";
        let items = |list: &str, v: i64| format!("base\tunit_types[].{list}.items.items[]\th\tunit_types[]\t0\t4\t0\t1\t-\nfield\t\ti\t4\t0\t-\t1\t0\t{v}\t{v}\t{v}");
        let old = format!("record\t1\t10\n{ty}\n{}\n{}\n", items("unit_telepads", 2), items("stealth_targets", 7));
        let new = format!("record\t1\t10\n{ty}\n{}\n", items("stealth_targets", 9));
        let (mut r, current, _) = merged(&old, &new);
        let renamed = r.drop_renamed(&current);
        r.join_renamed_arrays(&renamed);
        assert_eq!(r.join_renamed_bases(&current), Vec::<(String, String)>::new());
        let telepads = &r.bases["unit_types[].unit_telepads.items.items[]"];
        assert_eq!((telepads.n, telepads.fields[""].lo, telepads.fields[""].hi), (1, Some(Num::Int(2)), Some(Num::Int(2))));
        let targets = &r.bases["unit_types[].stealth_targets.items.items[]"];
        assert_eq!((targets.n, targets.fields[""].lo, targets.fields[""].hi), (2, Some(Num::Int(7)), Some(Num::Int(9))));
    }

    // An array whose field the code no longer has goes with it, where its parent is walked.
    #[test]
    fn a_dead_array_goes() {
        let old = "record\t1\t10\nbase\tp\tr\t\t0\t64\t0\t1\t-\nfield\tlist\tp\t4\t8\t-\t1\t0\nfield\tname\tp\t4\t12\t-\t1\t0\nbase\tp.list[]\th\tp\t0\t4\t0\t2\t-\nfield\t\ti\t4\t0\t-\t2\t0\t1\t2\t1,2\n";
        let new = "record\t1\t10\nbase\tp\tr\t\t0\t64\t0\t1\t-\nfield\tname\tp\t4\t12\t-\t1\t0\n";
        let (mut r, current, _) = merged(old, new);
        let had: std::collections::BTreeSet<(String, String)> = r.bases.iter().flat_map(|(k, b)| b.fields.keys().map(move |f| (k.clone(), f.clone()))).collect();
        r.drop_renamed(&current);
        assert_eq!(r.drop_gone(&current), vec!["p|list".to_owned()]);
        assert_eq!(r.drop_dead_bases(&current, &had), vec!["p.list[]".to_owned()]);
    }

    // The functions overrides.toml no longer names go.
    #[test]
    fn a_dead_function_goes() {
        let mut r = Record::default();
        r.add("record\t1\t10\nfunction\tmain_screen_auto_40002000\t3\nfunction\tcity_grow\t2\n", &Current::default(), &mut Default::default()).unwrap();
        let names = ["city_grow".to_owned()].into_iter().collect();
        assert_eq!(r.drop_dead_functions(&names), vec!["main_screen_auto_40002000".to_owned()]);
        assert!(r.functions.contains_key("city_grow"));
    }
}
