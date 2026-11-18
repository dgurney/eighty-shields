//! The record of real games' values, in the format the tester reads:
//! tools/tester/data/ranges.bin, which `recomp ranges merge` writes
//! (tools/tests/ranges.sh). Only the values of the user's own runs: nothing of the
//! game's files.
//!
//! The file is read at once and parsed in one pass into flat lists: 32000
//! inputs take about a millisecond.
//!
//! In order, `u` a LEB128 number, `s` a zigzag one (LEB128 of
//! `v << 1 ^ v >> 63`), `str` a `u` index into the strings, `dims` a `u` count
//! and that many (`s` stride, `s` count), `values` a `u` that is 0 for more values
//! than the record keeps, else n + 1 then n `s`:
//!
//! ```text
//! "CIV3RNG3", then sections to the file's end, each: u tag, u length, its bytes.
//! A reader leaves out a section whose tag it does not know. Tag 2 is the stamp
//! (civ3_recomp::stamp), 4 the inputs and 3, the last, the seal (civ3_recomp::ranges,
//! civ3_recomp::seal). Tag 1, the record:
//! u strings, each: u length, its UTF-8 bytes
//! str generated, u walks, u calls, u sessions
//! u bases, each:
//!     str name, str parent, byte kind (r, e or h), s addr, u n, s offset,
//!     s size, dims, u fields, each:
//!         str name, byte type (i, u, p or f; I and U for an i and a u that the
//!         walk declares a number, whose values that are addresses it keeps
//!         as values: value_hash.cpp), s size, s offset, u n, dims,
//!         byte flags, then those it says of, in this order:
//!             1 u addresses, 2 u nulls, 4 u nans, 8 lo, 16 hi, 32 values;
//!             lo and hi are `s`, or the 8 little-endian bytes of a double
//!             with flag 64 (lo) or 128 (hi): a float keeps every bit.
//! u functions, each:
//!     str module (its file), u entry, u calls, u inputs, each:
//!         byte 0 and str name (eax, ecx, edx, s<n>), or byte 1 and u address,
//!         u offset (a global's dword: the global's address and the offset in it),
//!         u n, u nulls, u pointers, u scalars, byte flags, then:
//!             1 s lo, 2 s hi, 4 values, 8 u pointees, each: str where, u n
//!         u pointee-source, u pointers-in-source, u historical-sources, each:
//!             u source, u pointers, u pointees, each: str where, u n
//! ```
//!
//! Bases and fields are in order, their names sorted; functions by module and
//! entry, inputs by kind, name, address and offset: what one has not is an absent
//! flag. Functions and globals are by address so that a rename keeps their values:
//! the parse names them as today's overrides.toml does (civ3_recomp::keys), and
//! `print` gives the file as text with those names.

use std::fmt::Write as _;

use civ3_recomp::keys::{self, Input as Key, Keys};

pub const MAGIC: &[u8; 8] = b"CIV3RNG3";
/// The section of the record itself.
const RECORD: u64 = 1;

/// A field's or a limit's bound: an integer or a float, whose texts differ.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Num {
    Int(i64),
    Float(f64),
}

impl Num {
    pub fn as_f64(self) -> f64 {
        match self {
            Num::Int(v) => v as f64,
            Num::Float(v) => v,
        }
    }

    pub fn as_int(self) -> i64 {
        match self {
            Num::Int(v) => v,
            Num::Float(v) => panic!("an integer field's bound is the float {v}"),
        }
    }

    /// As the check's findings show it.
    pub fn text(self) -> String {
        match self {
            Num::Int(v) => v.to_string(),
            Num::Float(v) => civ3_gen::util::float_text(v),
        }
    }
}

/// `values`: absent, null or a list (a range of `Record::values`).
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Values {
    Absent,
    Null,
    List(u32, u32),
}

#[derive(Clone, Debug)]
pub struct Field {
    pub name: u32,
    /// i, u, p or f: a declared number's I or U is its i or u, with `number`.
    pub kind: u8,
    pub number: bool,
    pub size: i64,
    pub offset: i64,
    pub n: u64,
    pub dims: (u32, u32),
    pub addresses: Option<u64>,
    pub nulls: Option<u64>,
    pub nans: Option<u64>,
    pub lo: Option<Num>,
    pub hi: Option<Num>,
    pub values: Values,
}

#[derive(Clone, Debug)]
pub struct Base {
    pub name: u32,
    pub parent: u32,
    pub kind: u8,
    pub addr: i64,
    pub n: u64,
    pub offset: i64,
    pub size: i64,
    pub dims: (u32, u32),
    pub fields: (u32, u32),
}

#[derive(Clone, Debug)]
pub struct Input {
    pub name: u32,
    pub n: u64,
    pub nulls: u64,
    pub pointers: u64,
    pub scalars: u64,
    pub lo: Option<i64>,
    pub hi: Option<i64>,
    pub values: Values,
    /// A range of `Record::pointees`; None for a key the record has not.
    pub pointees: Option<(u32, u32)>,
    /// Version 1 checks allocation identity as well as the object's vtable.
    /// Unversioned recordings cannot establish a pointee's type (#357).
    pub pointee_source: u32,
    pub pointee_pointers: u64,
    pub historical_pointees: u64,
}

#[derive(Clone, Debug)]
pub struct Function {
    pub name: u32,
    pub calls: u64,
    pub inputs: (u32, u32),
}

/// The file's contents as flat lists.
pub struct RawRecord {
    text: Vec<u8>,
    ends: Vec<u32>,
    pub generated: u32,
    pub walks: u64,
    pub calls: u64,
    pub sessions: u64,
    pub bases: Vec<Base>,
    pub fields: Vec<Field>,
    pub dims: Vec<(i64, i64)>,
    pub functions: Vec<Function>,
    pub inputs: Vec<Input>,
    pub values: Vec<i64>,
    pub pointees: Vec<(u32, u64)>,
}

struct Reader<'a> {
    data: &'a [u8],
    at: usize,
}

impl Reader<'_> {
    #[inline]
    fn u(&mut self) -> u64 {
        let (mut v, mut shift) = (0, 0);
        loop {
            let b = self.data[self.at];
            self.at += 1;
            v |= ((b & 0x7F) as u64) << shift;
            if b < 0x80 {
                return v;
            }
            shift += 7;
        }
    }

    #[inline]
    fn s(&mut self) -> i64 {
        let v = self.u();
        (v >> 1) as i64 ^ -((v & 1) as i64)
    }

    #[inline]
    fn byte(&mut self) -> u8 {
        self.at += 1;
        self.data[self.at - 1]
    }

    #[inline]
    fn num(&mut self, float: bool) -> Num {
        if float {
            let b = &self.data[self.at..self.at + 8];
            self.at += 8;
            Num::Float(f64::from_le_bytes(b.try_into().expect("eight bytes")))
        } else {
            Num::Int(self.s())
        }
    }

    fn dims(&mut self, dims: &mut Vec<(i64, i64)>) -> (u32, u32) {
        let from = dims.len() as u32;
        for _ in 0..self.u() {
            let stride = self.s();
            dims.push((stride, self.s()));
        }
        (from, dims.len() as u32)
    }

    fn values(&mut self, values: &mut Vec<i64>) -> Values {
        let n = self.u();
        if n == 0 {
            return Values::Null;
        }
        let from = values.len() as u32;
        for _ in 0..n - 1 {
            values.push(self.s());
        }
        Values::List(from, values.len() as u32)
    }
}

impl RawRecord {
    /// Parses the file, its functions and inputs named as `keys` names them; panics
    /// on another, a file of the repository's own (`recomp ranges convert` writes one
    /// of an older format in this one).
    pub fn parse(data: &[u8], keys: &Keys) -> RawRecord {
        assert!(data.starts_with(MAGIC), "not a ranges.bin of format {}", MAGIC.escape_ascii());
        let mut sections = Reader { data, at: MAGIC.len() };
        let mut record = None;
        while sections.at < data.len() {
            let (tag, n) = (sections.u(), sections.u() as usize);
            if tag == RECORD {
                record = Some(&data[sections.at..sections.at + n]);
            }
            sections.at += n;
        }
        let data = record.expect("ranges.bin has its record's section");
        let mut r = Reader { data, at: 0 };
        let count = r.u() as usize;
        let mut ends = Vec::with_capacity(count);
        let mut text = Vec::new();
        for _ in 0..count {
            let n = r.u() as usize;
            text.extend_from_slice(&data[r.at..r.at + n]);
            r.at += n;
            ends.push(text.len() as u32);
        }
        std::str::from_utf8(&text).expect("ranges.bin's strings are UTF-8");
        let (generated, walks, calls, sessions) = (r.u() as u32, r.u(), r.u(), r.u());
        let mut out = RawRecord {
            text,
            ends,
            generated,
            walks,
            calls,
            sessions,
            bases: Vec::new(),
            fields: Vec::new(),
            dims: Vec::new(),
            functions: Vec::new(),
            inputs: Vec::new(),
            values: Vec::new(),
            pointees: Vec::new(),
        };
        for _ in 0..r.u() {
            let (name, parent, kind) = (r.u() as u32, r.u() as u32, r.byte());
            let (addr, n, offset, size) = (r.s(), r.u(), r.s(), r.s());
            let dims = r.dims(&mut out.dims);
            let from = out.fields.len() as u32;
            for _ in 0..r.u() {
                let (name, kind, size, offset, n) = (r.u() as u32, r.byte(), r.s(), r.s(), r.u());
                let (kind, number) = match kind {
                    b'I' | b'U' => (kind.to_ascii_lowercase(), true),
                    _ => (kind, false),
                };
                let dims = r.dims(&mut out.dims);
                let flags = r.byte();
                let addresses = (flags & 1 != 0).then(|| r.u());
                let nulls = (flags & 2 != 0).then(|| r.u());
                let nans = (flags & 4 != 0).then(|| r.u());
                let lo = (flags & 8 != 0).then(|| r.num(flags & 64 != 0));
                let hi = (flags & 16 != 0).then(|| r.num(flags & 128 != 0));
                let values = if flags & 32 != 0 { r.values(&mut out.values) } else { Values::Absent };
                out.fields.push(Field { name, kind, number, size, offset, n, dims, addresses, nulls, nans, lo, hi, values });
            }
            let fields = (from, out.fields.len() as u32);
            out.bases.push(Base { name, parent, kind, addr, n, offset, size, dims, fields });
        }
        for _ in 0..r.u() {
            let module = keys::module_index(out.str(r.u() as u32)).expect("ranges.bin's modules are the modules");
            let key = (module, r.u() as u32);
            let name = out.add(keys.function_text(key.0, key.1));
            let calls = r.u();
            let from = out.inputs.len() as u32;
            for _ in 0..r.u() {
                let input = match r.byte() {
                    0 => Key::Slot(out.str(r.u() as u32).to_owned()),
                    _ => Key::Global { address: r.u() as u32, offset: r.u() as u32 },
                };
                let name = out.add(keys.input_text(key, &input));
                let (n, nulls, pointers, scalars) = (r.u(), r.u(), r.u(), r.u());
                let flags = r.byte();
                let lo = (flags & 1 != 0).then(|| r.s());
                let hi = (flags & 2 != 0).then(|| r.s());
                let values = if flags & 4 != 0 { r.values(&mut out.values) } else { Values::Absent };
                let pointees = (flags & 8 != 0).then(|| {
                    let at = out.pointees.len() as u32;
                    for _ in 0..r.u() {
                        let where_ = r.u() as u32;
                        out.pointees.push((where_, r.u()));
                    }
                    (at, out.pointees.len() as u32)
                });
                let (pointee_source, pointee_pointers) = (r.u() as u32, r.u());
                let mut historical_pointees = 0;
                for _ in 0..r.u() {
                    let (_source, _pointers) = (r.u(), r.u());
                    for _ in 0..r.u() {
                        let (_place, count) = (r.u(), r.u());
                        historical_pointees += count;
                    }
                }
                out.inputs.push(Input { name, n, nulls, pointers, scalars, lo, hi, values, pointees, pointee_source, pointee_pointers, historical_pointees });
            }
            let inputs = (from, out.inputs.len() as u32);
            out.functions.push(Function { name, calls, inputs });
        }
        assert_eq!(r.at, data.len(), "ranges.bin's record has bytes after its end");
        // By name, as function() looks them up.
        let mut functions = std::mem::take(&mut out.functions);
        functions.sort_by(|a, b| out.str(a.name).cmp(out.str(b.name)));
        out.functions = functions;
        out
    }

    /// A string added to the table, for a name that the file keys by address.
    fn add(&mut self, text: String) -> u32 {
        self.text.extend_from_slice(text.as_bytes());
        self.ends.push(self.text.len() as u32);
        self.ends.len() as u32 - 1
    }

    /// A string of the table.
    #[inline]
    pub fn str(&self, k: u32) -> &str {
        let from = if k == 0 { 0 } else { self.ends[k as usize - 1] as usize };
        // Checked to be UTF-8 at the load; a string ends where a varint's said.
        std::str::from_utf8(&self.text[from..self.ends[k as usize] as usize]).expect("checked at the load")
    }

    pub fn values_of(&self, v: Values) -> Option<&[i64]> {
        match v {
            Values::List(a, b) => Some(&self.values[a as usize..b as usize]),
            _ => None,
        }
    }

    pub fn fields_of(&self, b: &Base) -> &[Field] {
        &self.fields[b.fields.0 as usize..b.fields.1 as usize]
    }

    pub fn dims_of(&self, d: (u32, u32)) -> &[(i64, i64)] {
        &self.dims[d.0 as usize..d.1 as usize]
    }

    pub fn inputs_of(&self, f: &Function) -> &[Input] {
        &self.inputs[f.inputs.0 as usize..f.inputs.1 as usize]
    }

    /// A function by name: the file has them sorted, by bytes.
    pub fn function(&self, name: &str) -> Option<&Function> {
        let at = self.functions.partition_point(|f| self.str(f.name) < name);
        self.functions.get(at).filter(|f| self.str(f.name) == name)
    }

    pub fn input(&self, f: &Function, name: &str) -> Option<&Input> {
        self.inputs_of(f).iter().find(|r| self.str(r.name) == name)
    }

    /// A base by name.
    pub fn base_id(&self, name: &str) -> Option<usize> {
        let at = self.bases.partition_point(|b| self.str(b.name) < name);
        self.bases.get(at).filter(|b| self.str(b.name) == name).map(|_| at)
    }

    pub fn field_of<'a>(&'a self, b: &'a Base, name: &str) -> Option<&'a Field> {
        self.fields_of(b).iter().find(|f| self.str(f.name) == name)
    }

    /// Every value as text.
    pub fn print(&self, out: &mut String) {
        let dims = |d: (u32, u32)| {
            let parts: Vec<String> = self.dims_of(d).iter().map(|(a, b)| format!("{a}:{b}")).collect();
            format!("[{}]", parts.join(","))
        };
        let number = |n: Num| match n {
            Num::Int(v) => v.to_string(),
            Num::Float(v) => format!("f{:016x}", v.to_bits()),
        };
        let values = |v: Values| match v {
            Values::Absent => String::new(),
            Values::Null => " values=null".to_owned(),
            Values::List(..) => {
                let list: Vec<String> = self.values_of(v).expect("a list").iter().map(i64::to_string).collect();
                format!(" values=[{}]", list.join(","))
            }
        };
        let _ = writeln!(out, "generated {}", self.str(self.generated));
        let _ = writeln!(out, "walks {} calls {} sessions {}", self.walks, self.calls, self.sessions);
        for b in &self.bases {
            let key = self.str(b.name);
            let _ = writeln!(
                out,
                "base {key} parent={} kind={} addr={} n={} offset={} size={} dims={}",
                self.str(b.parent),
                b.kind as char,
                b.addr,
                b.n,
                b.offset,
                b.size,
                dims(b.dims)
            );
            for f in self.fields_of(b) {
                let _ = write!(
                    out,
                    "field {key}|{} type={} size={} offset={} n={} dims={}",
                    self.str(f.name),
                    if f.number { f.kind.to_ascii_uppercase() } else { f.kind } as char,
                    f.size,
                    f.offset,
                    f.n,
                    dims(f.dims)
                );
                for (k, v) in [("addresses", f.addresses), ("nulls", f.nulls), ("nans", f.nans)] {
                    if let Some(v) = v {
                        let _ = write!(out, " {k}={v}");
                    }
                }
                for (k, v) in [("lo", f.lo), ("hi", f.hi)] {
                    if let Some(v) = v {
                        let _ = write!(out, " {k}={}", number(v));
                    }
                }
                let _ = writeln!(out, "{}", values(f.values));
            }
        }
        for f in &self.functions {
            let name = self.str(f.name);
            let _ = writeln!(out, "function {name} calls={}", f.calls);
            for r in self.inputs_of(f) {
                let _ = write!(
                    out,
                    "input {name} {} n={} nulls={} pointers={} scalars={}",
                    self.str(r.name),
                    r.n,
                    r.nulls,
                    r.pointers,
                    r.scalars
                );
                for (k, v) in [("lo", r.lo), ("hi", r.hi)] {
                    if let Some(v) = v {
                        let _ = write!(out, " {k}={v}");
                    }
                }
                out.push_str(&values(r.values));
                let _ = write!(out, " pointee_source={} pointee_pointers={} historical_pointees={}", r.pointee_source, r.pointee_pointers, r.historical_pointees);
                if let Some((a, b)) = r.pointees {
                    let list: Vec<String> = self.pointees[a as usize..b as usize]
                        .iter()
                        .map(|(k, n)| format!("{}={n}", self.str(*k)))
                        .collect();
                    let _ = write!(out, " pointees=[{}]", list.join(","));
                }
                out.push('\n');
            }
        }
    }
}
