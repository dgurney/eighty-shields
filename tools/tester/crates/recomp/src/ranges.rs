//! The record of real games' values (the tester's README, "Real values"):
//! tools/tests/ranges.sh plays the golden master's sessions on a shadow build with
//! CIV3R_RANGES, each of which writes what it saw (civ3/state/value_hash.cpp), and
//! `recomp ranges merge` sums them into tools/tester/data/ranges.bin, whose format
//! crates/gen-checks/src/record.rs says and reads. `recomp ranges probes` lists the
//! globals each session records beside a function's arguments.

use crate::overrides;
use crate::pe::Image;
use crate::util::{RecompileError, Res, data_dir, repo_root};
use std::collections::BTreeMap;

const MAGIC: &[u8; 8] = b"CIV3RNG1";
const GENERATED: &str = "tools/tests/ranges.sh (recomp ranges merge): the golden master's sessions' values of the hand-written functions' inputs";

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
struct Input {
    n: u64,
    nulls: u64,
    pointers: u64,
    scalars: u64,
    lo: Option<i64>,
    hi: Option<i64>,
    values: Option<Values>,
    pointees: BTreeMap<String, u64>,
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

impl Record {
    /// Adds a session's record, line by line as value_hash.cpp writes it: the walks
    /// and calls; each base, with its fields after it; each function, with its inputs
    /// and an input's pointees after it.
    fn add(&mut self, text: &str) -> Res<()> {
        self.sessions += 1;
        let (mut base, mut function, mut input) = (String::new(), String::new(), String::new());
        for line in text.lines() {
            let f: Vec<&str> = line.split('\t').collect();
            match f.as_slice() {
                ["record", walks, calls] => {
                    self.walks += number::<u64>(walks)?;
                    self.calls += number::<u64>(calls)?;
                }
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
                    let of = self.bases.get_mut(&base).ok_or_else(|| RecompileError("a field before its base".into()))?.fields.entry((*name).to_owned()).or_insert_with(|| Field {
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
                    input = (*name).to_owned();
                    let i = self.functions.get_mut(&function).ok_or_else(|| RecompileError("an input before its function".into()))?.inputs.entry(input.clone()).or_default();
                    i.n += number::<u64>(n)?;
                    i.nulls += number::<u64>(nulls)?;
                    i.pointers += number::<u64>(pointers)?;
                    add_input_range(i, number(scalars)?, rest)?;
                }
                ["pointee", place, n] => {
                    let i = self.functions.get_mut(&function).and_then(|o| o.inputs.get_mut(&input)).ok_or_else(|| RecompileError("a pointee before its input".into()))?;
                    *i.pointees.entry((*place).to_owned()).or_default() += number::<u64>(n)?;
                }
                _ => return Err(RecompileError(format!("what is {line}?"))),
            }
        }
        Ok(())
    }

    fn pack(&self) -> Vec<u8> {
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
        w.u(self.functions.len() as u64);
        for (name, fs) in &self.functions {
            w.string(name);
            w.u(fs.calls);
            w.u(fs.inputs.len() as u64);
            for (input, r) in &fs.inputs {
                w.string(input);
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
            }
        }
        let mut out = MAGIC.to_vec();
        let mut head = Writer::default();
        head.u(w.strings.len() as u64);
        for s in &w.strings {
            head.u(s.len() as u64);
            head.body.extend_from_slice(s.as_bytes());
        }
        out.extend_from_slice(&head.body);
        out.extend_from_slice(&w.body);
        out
    }
}

/// Reads a record that `pack` wrote back as the lines of one session (`Record::add`), so
/// that a new recording adds to it, and how many sessions it sums.
fn unpack(data: &[u8]) -> Res<(String, u64)> {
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
    let body = data.strip_prefix(MAGIC).ok_or_else(|| RecompileError("that is no record".into()))?;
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
    for _ in 0..r.u()? {
        let name = r.string()?;
        let calls = r.u()?;
        writeln!(out, "function\t{name}\t{calls}").unwrap();
        for _ in 0..r.u()? {
            let input = r.string()?;
            let (n, nulls, pointers, scalars) = (r.u()?, r.u()?, r.u()?, r.u()?);
            let flags = r.byte()?;
            let lo = if flags & 1 != 0 { r.s()? } else { 0 };
            let hi = if flags & 2 != 0 { r.s()? } else { 0 };
            let values = if flags & 4 != 0 { r.values()? } else { "-".to_owned() };
            if scalars > 0 {
                writeln!(out, "input\t{input}\t{n}\t{nulls}\t{pointers}\t{scalars}\t{lo}\t{hi}\t{values}").unwrap();
            } else {
                writeln!(out, "input\t{input}\t{n}\t{nulls}\t{pointers}\t{scalars}").unwrap();
            }
            if flags & 8 != 0 {
                for _ in 0..r.u()? {
                    let place = r.string()?;
                    writeln!(out, "pointee\t{place}\t{}", r.u()?).unwrap();
                }
            }
        }
    }
    Ok((out, sessions))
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

/// CIV3R_RANGES_PROBES's lines: `<function> <global> <address> <size>` for each global
/// that overrides.toml has the tester set for a hand-written function, a dword or the
/// global's own bytes where it is narrower (the tester's value is the global's, the
/// bytes after it other globals'), but for the image's data, which every state has as
/// the image does.
fn probes(exe: &str) -> Res<()> {
    let toml = repo_root().join("civ3/overrides.toml").to_string_lossy().into_owned();
    let img = Image::load(exe)?;
    let names = overrides::names(&toml, &img)?;
    let table = overrides::load(&toml)?;
    let mut listed: Vec<_> = table.values().filter(|ov| !ov.recompiled).collect();
    listed.sort_by(|a, b| a.name.cmp(&b.name));
    for ov in listed {
        for (g, kind) in &ov.globals {
            let family = kind.split(':').next().unwrap_or("");
            if ["image", "table", "vtable", "cfltcvt-table", "onexit", "stdio-world"].contains(&family) {
                continue;
            }
            let (name, offset) = overrides::global_field(&toml, &ov.name, g)?;
            let size = if offset == 0 { names.sizes.get(&name).copied().unwrap_or(4).min(4) } else { 4 };
            let at = names.globals.get(&name).ok_or_else(|| RecompileError(format!("no global {name}")))?;
            println!("{} {g} {:x} {size}", ov.name, i64::from(*at) + offset);
        }
    }
    Ok(())
}

/// The (base, field) pairs a session's record names.
fn field_names(text: &str) -> Vec<(String, String)> {
    let mut base = String::new();
    let mut out = Vec::new();
    for line in text.lines() {
        let f: Vec<&str> = line.split('\t').collect();
        match f.as_slice() {
            ["base", key, ..] => base = (*key).to_owned(),
            ["field", name, ..] => out.push((base.clone(), (*name).to_owned())),
            _ => {}
        }
    }
    out
}

impl Record {
    /// The arrays in place of the fields that drop_renamed found renamed, bases of
    /// their own (`<base>.<field>[]`): where the new name's base is there, the older
    /// name's goes and its count and fields join the new one's, and the inputs'
    /// pointees into it take the new name.
    fn join_renamed_arrays(&mut self, renamed: &[(String, String, String)]) {
        for (base, old, new) in renamed {
            let (old, new) = (format!("{base}.{old}[]"), format!("{base}.{new}[]"));
            if !self.bases.contains_key(&new) {
                continue;
            }
            for i in self.functions.values_mut().flat_map(|f| f.inputs.values_mut()) {
                let moved: Vec<String> = i.pointees.keys().filter(|k| k.strip_prefix(old.as_str()).is_some_and(|r| r.starts_with('+'))).cloned().collect();
                for k in moved {
                    let n = i.pointees.remove(&k).expect("the pointee");
                    *i.pointees.entry(format!("{new}{}", &k[old.len()..])).or_default() += n;
                }
            }
            let Some(from) = self.bases.remove(&old) else { continue };
            let into = self.bases.get_mut(&new).expect("its new name");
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
    }

    /// The fields of the record merged onto that the code has renamed since: where
    /// a session given now names a field of the same base, offset, size and
    /// dimensions otherwise, the older name goes, and its values join the new
    /// name's. The check lays a base's fields out by offset, and a field under its
    /// old name would stand for the renamed one with the older sessions' values
    /// alone; joined, a rename keeps what the older sessions saw.
    fn drop_renamed(&mut self, current: &std::collections::BTreeSet<(String, String)>) -> Vec<(String, String, String)> {
        let mut done = Vec::new();
        for (key, b) in &mut self.bases {
            let is_current = |name: &String| current.contains(&(key.clone(), name.clone()));
            let renamed: Vec<(String, String)> = b
                .fields
                .iter()
                .filter(|(name, _)| !is_current(name))
                .filter_map(|(old, f)| {
                    b.fields
                        .iter()
                        .find(|(name, g)| is_current(name) && g.offset == f.offset && g.size == f.size && g.dims == f.dims)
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
    /// names every field of a view it visits, so a field of a base that the
    /// sessions given now walk, which none of them names and drop_renamed did not
    /// join, was removed, or renamed into one that the walk does not record (a
    /// text, which it hashes whole). Kept, the check would go on reading its bytes
    /// as the old field's.
    fn drop_gone(&mut self, current: &std::collections::BTreeSet<(String, String)>) -> usize {
        let walked: std::collections::BTreeSet<&String> = current.iter().map(|(base, _)| base).collect();
        let mut gone = 0;
        for (key, b) in &mut self.bases {
            if !walked.contains(key) {
                continue;
            }
            let before = b.fields.len();
            b.fields.retain(|name, _| current.contains(&(key.clone(), name.clone())));
            gone += before - b.fields.len();
        }
        gone
    }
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

fn merge(argv: &[String]) -> Res<()> {
    let mut out = data_dir().join("ranges.bin").to_string_lossy().into_owned();
    let mut record = Record::default();
    // The fields the sessions given now name, by base: those of the code as it is.
    let mut current = std::collections::BTreeSet::new();
    let mut k = 0;
    while k < argv.len() {
        if argv[k] == "--out" {
            k += 1;
            out = argv.get(k).ok_or_else(|| RecompileError("--out needs a file".into()))?.clone();
        } else if argv[k] == "--onto" {
            k += 1;
            let path = argv.get(k).ok_or_else(|| RecompileError("--onto needs a record".into()))?;
            let data = std::fs::read(path).map_err(|e| RecompileError(format!("{path}: {e}")))?;
            let (text, sessions) = unpack(&data).map_err(|e| RecompileError(format!("{path}: {}", e.0)))?;
            record.add(&text).map_err(|e| RecompileError(format!("{path}: {}", e.0)))?;
            record.sessions += sessions - 1;
        } else {
            let text = std::fs::read_to_string(&argv[k]).map_err(|e| RecompileError(format!("{}: {e}", argv[k])))?;
            record.add(&text).map_err(|e| RecompileError(format!("{}: {}", argv[k], e.0)))?;
            current.extend(field_names(&text));
        }
        k += 1;
    }
    let renamed = record.drop_renamed(&current);
    record.join_renamed_arrays(&renamed);
    let gone = record.drop_gone(&current);
    if gone > 0 {
        eprintln!("{out}: {gone} fields the code no longer has dropped");
    }
    std::fs::write(&out, record.pack()).map_err(|e| RecompileError(format!("{out}: {e}")))?;
    eprintln!("{out}: {} sessions, {} walks, {} calls, {} functions, {} bases", record.sessions, record.walks, record.calls, record.functions.len(), record.bases.len());
    Ok(())
}

pub fn main(argv: &[String]) -> i32 {
    let done = match argv {
        [c, exe] if c == "probes" => probes(exe),
        [c, rest @ ..] if c == "merge" => merge(rest),
        _ => Err(RecompileError("usage: recomp ranges probes <exe>\n       recomp ranges merge [--out <file>] [--onto <record>] <session>...".into())),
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

    // A field the code renamed keeps the older record's values under its new name.
    #[test]
    fn a_renamed_field_keeps_its_values() {
        let field = |name: &str, at: i64, n: u64, lo: i64, hi: i64| format!("field\t{name}\ti\t4\t{at}\t-\t{n}\t0\t{lo}\t{hi}\t{lo},{hi}");
        let old = format!("record\t1\t10\nbase\tgame\ts\t-\t0\t4096\t0\t1\t-\n{}\n{}\n", field("per_building_1", 0x4F8, 5, 1, 9), field("turn", 0x54, 1, 2, 2));
        let new = format!("record\t1\t10\nbase\tgame\ts\t-\t0\t4096\t0\t1\t-\n{}\n", field("wonder_cities", 0x4F8, 2, 3, 20));
        let mut r = Record::default();
        r.add(&old).unwrap();
        r.add(&new).unwrap();
        r.drop_renamed(&field_names(&new).into_iter().collect());
        let fields = &r.bases["game"].fields;
        assert!(!fields.contains_key("per_building_1"));
        let f = &fields["wonder_cities"];
        assert_eq!(f.n, 7);
        assert!(matches!(f.lo, Some(Num::Int(1))) && matches!(f.hi, Some(Num::Int(20))));
        assert_eq!(f.values, Some(Some(vec![1, 3, 9, 20])));
        // A field of another offset that the new sessions do not name is gone from the code.
        assert_eq!(r.drop_gone(&field_names(&new).into_iter().collect()), 1);
        assert!(!r.bases["game"].fields.contains_key("turn"));
    }

    // A field renamed into a text, which the walk does not record, goes; the fields of a
    // base that the new sessions do not walk stay as they were.
    #[test]
    fn a_field_gone_from_the_code_goes() {
        let field = |name: &str, at: i64| format!("field\t{name}\tu\t1\t{at}\t-\t3\t0\t0\t0\t0");
        let old = format!("record\t1\t10\nbase\tgame\tr\t\t0\t1304\t0\t1\t-\n{}\n{}\nbase\tmap\tr\t\t0\t64\t0\t1\t-\n{}\n", field("unknown_15d", 349), field("is_pbem", 348), field("unknown_04", 4));
        let new = format!("record\t1\t10\nbase\tgame\tr\t\t0\t1304\t0\t1\t-\n{}\n", field("is_pbem", 348));
        let mut r = Record::default();
        r.add(&old).unwrap();
        r.add(&new).unwrap();
        let current = field_names(&new).into_iter().collect();
        r.drop_renamed(&current);
        assert_eq!(r.drop_gone(&current), 1);
        assert!(!r.bases["game"].fields.contains_key("unknown_15d"));
        assert_eq!(r.bases["game"].fields["is_pbem"].n, 6);
        assert_eq!(r.bases["map"].fields["unknown_04"].n, 3);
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
        let mut r = Record::default();
        r.add(&old).unwrap();
        r.add(&new).unwrap();
        let renamed = r.drop_renamed(&field_names(&new).into_iter().collect());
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
}
