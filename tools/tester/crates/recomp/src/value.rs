//! The binary format of the recompiler's structured files: its generated
//! `<prefix>_registers.bin`, `kept.bin`, and what the reports' `--out` writes.
//! A file says what it holds, so `recomp dump` prints any of them.
//!
//! The layout is `C3RV`, a version byte, a table of the strings, then one
//! value. Numbers are LEB128: a string a table index and its length, a list
//! and a map their counts. Each value starts with its tag (`TAG_*`); the keys
//! of a map are table indexes, in the map's order.

use crate::bail;
use crate::util::{FxMap, RecompileError, Res};
use std::ops::Index;

pub const MAGIC: &[u8; 4] = b"C3RV";
const VERSION: u8 = 1;
const TAG_NULL: u8 = 0;
const TAG_FALSE: u8 = 1;
const TAG_TRUE: u8 = 2;
const TAG_INT: u8 = 3;
const TAG_NEGATIVE: u8 = 4;
const TAG_STR: u8 = 5;
const TAG_LIST: u8 = 6;
const TAG_MAP: u8 = 7;

/// A tree in the order it was built: a map keeps its keys in that order.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Value {
    Null,
    Bool(bool),
    Int(i64),
    Str(String),
    List(Vec<Value>),
    Map(Vec<(String, Value)>),
}

impl From<bool> for Value {
    fn from(v: bool) -> Self {
        Value::Bool(v)
    }
}
impl From<i64> for Value {
    fn from(v: i64) -> Self {
        Value::Int(v)
    }
}
impl From<u32> for Value {
    fn from(v: u32) -> Self {
        Value::Int(v as i64)
    }
}
impl From<usize> for Value {
    fn from(v: usize) -> Self {
        Value::Int(v as i64)
    }
}
impl From<&str> for Value {
    fn from(v: &str) -> Self {
        Value::Str(v.to_string())
    }
}
impl From<String> for Value {
    fn from(v: String) -> Self {
        Value::Str(v)
    }
}
impl<T: Into<Value>> From<Vec<T>> for Value {
    fn from(v: Vec<T>) -> Self {
        Value::List(v.into_iter().map(Into::into).collect())
    }
}
impl<T: Into<Value>> From<Option<T>> for Value {
    fn from(v: Option<T>) -> Self {
        v.map_or(Value::Null, Into::into)
    }
}

/// A map from `(key, value)` pairs, each value any `Into<Value>`.
#[macro_export]
macro_rules! map {
    ($($k:expr => $v:expr),* $(,)?) => {
        $crate::value::Value::Map(vec![$(($k.to_string(), $crate::value::Value::from($v))),*])
    };
}

static NULL: Value = Value::Null;

impl Index<&str> for Value {
    type Output = Value;

    /// `v["key"]`, or null for a key it lacks.
    fn index(&self, k: &str) -> &Value {
        self.get(k).unwrap_or(&NULL)
    }
}

impl Value {
    pub fn get(&self, k: &str) -> Option<&Value> {
        match self {
            Value::Map(m) => m.iter().find(|(n, _)| n == k).map(|(_, v)| v),
            _ => None,
        }
    }

    pub fn set(&mut self, k: &str, v: impl Into<Value>) {
        if let Value::Map(m) = self {
            let v = v.into();
            match m.iter_mut().find(|(n, _)| n == k) {
                Some(e) => e.1 = v,
                None => m.push((k.to_string(), v)),
            }
        }
    }

    pub fn int(&self) -> i64 {
        match self {
            Value::Int(v) => *v,
            _ => panic!("not an integer: {self:?}"),
        }
    }

    pub fn str(&self) -> &str {
        match self {
            Value::Str(v) => v,
            _ => panic!("not a string: {self:?}"),
        }
    }

    pub fn bool(&self) -> bool {
        match self {
            Value::Bool(v) => *v,
            _ => panic!("not a bool: {self:?}"),
        }
    }

    pub fn list(&self) -> &[Value] {
        match self {
            Value::List(v) => v,
            _ => panic!("not a list: {self:?}"),
        }
    }

    pub fn entries(&self) -> &[(String, Value)] {
        match self {
            Value::Map(v) => v,
            _ => panic!("not a map: {self:?}"),
        }
    }

    pub fn is_null(&self) -> bool {
        matches!(self, Value::Null)
    }

    /// An empty container, zero, "" and null are false.
    pub fn truthy(&self) -> bool {
        match self {
            Value::Null => false,
            Value::Bool(v) => *v,
            Value::Int(v) => *v != 0,
            Value::Str(v) => !v.is_empty(),
            Value::List(v) => !v.is_empty(),
            Value::Map(v) => !v.is_empty(),
        }
    }

    pub fn strs(&self) -> Vec<String> {
        self.list().iter().map(|v| v.str().to_string()).collect()
    }

    fn collect_strings<'a>(&'a self, table: &mut Vec<&'a str>, seen: &mut FxMap<&'a str, u64>) {
        let mut add = |s: &'a str| {
            seen.entry(s).or_insert_with(|| {
                table.push(s);
                table.len() as u64 - 1
            });
        };
        match self {
            Value::Str(s) => add(s),
            Value::List(items) => items.iter().for_each(|v| v.collect_strings(table, seen)),
            Value::Map(items) => {
                for (k, v) in items {
                    seen.entry(k).or_insert_with(|| {
                        table.push(k);
                        table.len() as u64 - 1
                    });
                    v.collect_strings(table, seen);
                }
            }
            _ => {}
        }
    }

    fn encode_into(&self, out: &mut Vec<u8>, seen: &FxMap<&str, u64>) {
        match self {
            Value::Null => out.push(TAG_NULL),
            Value::Bool(false) => out.push(TAG_FALSE),
            Value::Bool(true) => out.push(TAG_TRUE),
            Value::Int(v) if *v >= 0 => {
                out.push(TAG_INT);
                put_uleb(out, *v as u64);
            }
            Value::Int(v) => {
                out.push(TAG_NEGATIVE);
                put_uleb(out, !*v as u64);
            }
            Value::Str(s) => {
                out.push(TAG_STR);
                put_uleb(out, seen[s.as_str()]);
            }
            Value::List(items) => {
                out.push(TAG_LIST);
                put_uleb(out, items.len() as u64);
                items.iter().for_each(|v| v.encode_into(out, seen));
            }
            Value::Map(items) => {
                out.push(TAG_MAP);
                put_uleb(out, items.len() as u64);
                for (k, v) in items {
                    put_uleb(out, seen[k.as_str()]);
                    v.encode_into(out, seen);
                }
            }
        }
    }

    pub fn encode(&self) -> Vec<u8> {
        let (mut table, mut seen) = (Vec::new(), FxMap::default());
        self.collect_strings(&mut table, &mut seen);
        let mut out = Vec::with_capacity(1 << 16);
        out.extend_from_slice(MAGIC);
        out.push(VERSION);
        put_uleb(&mut out, table.len() as u64);
        for s in &table {
            put_uleb(&mut out, s.len() as u64);
            out.extend_from_slice(s.as_bytes());
        }
        self.encode_into(&mut out, &seen);
        out
    }

    pub fn decode(data: &[u8]) -> Res<Value> {
        if data.len() < 5 || &data[..4] != MAGIC {
            bail!("not a file of the recompiler's value format");
        }
        if data[4] != VERSION {
            bail!(
                "version {} of the value format, which this recompiler does not read",
                data[4]
            );
        }
        let mut r = Reader::new(&data[5..]);
        let n = r.uleb()? as usize;
        let mut table = Vec::with_capacity(n);
        for _ in 0..n {
            table.push(r.text()?);
        }
        read_value(&mut r, &table)
    }
}

fn read_value(r: &mut Reader, table: &[String]) -> Res<Value> {
    let lookup = |n: u64| {
        table
            .get(n as usize)
            .cloned()
            .ok_or_else(|| RecompileError("a string past the table".into()))
    };
    Ok(match r.byte()? {
        TAG_NULL => Value::Null,
        TAG_FALSE => Value::Bool(false),
        TAG_TRUE => Value::Bool(true),
        TAG_INT => Value::Int(r.uleb()? as i64),
        TAG_NEGATIVE => Value::Int(!(r.uleb()? as i64)),
        TAG_STR => Value::Str(lookup(r.uleb()?)?),
        TAG_LIST => {
            let n = r.uleb()? as usize;
            let mut items = Vec::with_capacity(n);
            for _ in 0..n {
                items.push(read_value(r, table)?);
            }
            Value::List(items)
        }
        TAG_MAP => {
            let n = r.uleb()? as usize;
            let mut items = Vec::with_capacity(n);
            for _ in 0..n {
                let k = lookup(r.uleb()?)?;
                items.push((k, read_value(r, table)?));
            }
            Value::Map(items)
        }
        t => bail!("value tag {t}"),
    })
}

pub fn put_uleb(out: &mut Vec<u8>, mut v: u64) {
    while v >= 0x80 {
        out.push(v as u8 | 0x80);
        v >>= 7;
    }
    out.push(v as u8);
}

pub struct Reader<'a> {
    data: &'a [u8],
    at: usize,
}

impl<'a> Reader<'a> {
    pub fn new(data: &'a [u8]) -> Self {
        Reader { data, at: 0 }
    }

    /// How many bytes it has read.
    pub fn position(&self) -> usize {
        self.at
    }

    /// Passes over `n` bytes, which the caller has checked are there.
    pub fn skip(&mut self, n: usize) {
        self.at += n;
    }

    pub fn byte(&mut self) -> Res<u8> {
        let b = *self
            .data
            .get(self.at)
            .ok_or_else(|| RecompileError("the file ends early".into()))?;
        self.at += 1;
        Ok(b)
    }

    pub fn uleb(&mut self) -> Res<u64> {
        let (mut v, mut shift) = (0u64, 0);
        loop {
            let b = self.byte()?;
            v |= ((b & 0x7F) as u64) << shift;
            if b & 0x80 == 0 {
                return Ok(v);
            }
            shift += 7;
        }
    }

    pub fn text(&mut self) -> Res<String> {
        let n = self.uleb()? as usize;
        let end = self.at + n;
        let bytes = self
            .data
            .get(self.at..end)
            .ok_or_else(|| RecompileError("the file ends early".into()))?;
        self.at = end;
        String::from_utf8(bytes.to_vec())
            .map_err(|_| RecompileError("a string that is not UTF-8".into()))
    }
}

fn scalar(v: &Value) -> Option<String> {
    Some(match v {
        Value::Null => "null".into(),
        Value::Bool(b) => b.to_string(),
        Value::Int(n) => n.to_string(),
        Value::Str(s) => s.clone(),
        Value::List(items) if items.is_empty() => "[]".into(),
        Value::Map(items) if items.is_empty() => "{}".into(),
        _ => return None,
    })
}

fn print(v: &Value, indent: usize, out: &mut String) {
    let pad = " ".repeat(indent);
    match v {
        Value::Map(items) => {
            for (k, item) in items {
                match inline(item) {
                    Some(text) => out.push_str(&format!("{pad}{k}: {text}\n")),
                    None => {
                        out.push_str(&format!("{pad}{k}:\n"));
                        print(item, indent + 2, out);
                    }
                }
            }
        }
        Value::List(items) => {
            for item in items {
                match inline(item) {
                    Some(text) => out.push_str(&format!("{pad}- {text}\n")),
                    None => {
                        out.push_str(&format!("{pad}-\n"));
                        print(item, indent + 2, out);
                    }
                }
            }
        }
        _ => out.push_str(&format!("{pad}{}\n", scalar(v).unwrap_or_default())),
    }
}

/// A scalar, or a list of them on one line.
fn inline(v: &Value) -> Option<String> {
    if let Some(text) = scalar(v) {
        return Some(text);
    }
    if let Value::List(items) = v {
        let parts: Option<Vec<String>> = items.iter().map(|i| inline(i)).collect();
        return parts.map(|p| format!("[{}]", p.join(", ")));
    }
    None
}

/// The tree as indented text, a line per leaf, so that two files' dumps diff.
pub fn to_text(v: &Value) -> String {
    let mut out = String::new();
    print(v, 0, &mut out);
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn round_trip() {
        let v = map! {
            "name" => "x", "n" => -5i64, "big" => 0xFFFF_FFFFu32, "ok" => true,
            "none" => Value::Null, "items" => vec![1i64, 2], "nested" => map! {"name" => "x"},
            "empty" => Value::List(vec![]),
        };
        assert_eq!(Value::decode(&v.encode()).unwrap(), v);
    }

    #[test]
    fn refuses_other_files() {
        assert!(Value::decode(b"{\"a\":1}").is_err());
    }

    #[test]
    fn text_has_a_line_per_leaf() {
        let v = map! {"a" => 1i64, "b" => map! {"c" => vec!["x", "y"]}};
        assert_eq!(to_text(&v), "a: 1\nb:\n  c: [x, y]\n");
    }
}
