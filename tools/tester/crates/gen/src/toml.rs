//! The TOML the repository's data files use: tables, dotted keys, inline
//! tables, arrays, strings, integers and booleans, in document order as
//! tomllib's dicts keep it. No crate: this much takes less than its build.

#[derive(Clone, Debug, PartialEq)]
pub enum Value {
    Int(i64),
    Float(f64),
    Bool(bool),
    Str(String),
    Array(Vec<Value>),
    Table(Table),
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Table {
    pub items: Vec<(String, Value)>,
}

impl Table {
    pub fn get(&self, key: &str) -> Option<&Value> {
        self.items.iter().find(|(k, _)| k == key).map(|(_, v)| v)
    }

    fn entry(&mut self, key: &str) -> &mut Value {
        let at = match self.items.iter().position(|(k, _)| k == key) {
            Some(at) => at,
            None => {
                self.items.push((key.to_owned(), Value::Table(Table::default())));
                self.items.len() - 1
            }
        };
        &mut self.items[at].1
    }

    fn table_at(&mut self, path: &[String]) -> &mut Table {
        let mut t = self;
        for key in path {
            t = match t.entry(key) {
                Value::Table(next) => next,
                Value::Array(list) => match list.last_mut() {
                    Some(Value::Table(next)) => next,
                    other => panic!("{key} is no table: {other:?}"),
                },
                other => panic!("{key} is no table: {other:?}"),
            };
        }
        t
    }
}

impl Value {
    pub fn as_table(&self) -> Option<&Table> {
        if let Value::Table(t) = self { Some(t) } else { None }
    }
    pub fn as_str(&self) -> Option<&str> {
        if let Value::Str(s) = self { Some(s) } else { None }
    }
    pub fn as_int(&self) -> Option<i64> {
        if let Value::Int(v) = self { Some(*v) } else { None }
    }
    pub fn as_bool(&self) -> Option<bool> {
        if let Value::Bool(v) = self { Some(*v) } else { None }
    }
    pub fn as_array(&self) -> Option<&[Value]> {
        if let Value::Array(a) = self { Some(a) } else { None }
    }
}

struct Parser<'a> {
    s: &'a [u8],
    at: usize,
}

/// Parses a document; panics naming the line on what it doesn't take: the
/// files are the repository's own.
pub fn parse(text: &str) -> Table {
    let mut p = Parser { s: text.as_bytes(), at: 0 };
    let mut root = Table::default();
    let mut path: Vec<String> = Vec::new();
    loop {
        p.skip_space_lines();
        if p.at >= p.s.len() {
            return root;
        }
        if p.s[p.at] == b'[' {
            let array = p.s.get(p.at + 1) == Some(&b'[');
            p.at += if array { 2 } else { 1 };
            path = p.key_path();
            p.expect(b']');
            if array {
                p.expect(b']');
                let (last, parents) = path.split_last().unwrap();
                let t = root.table_at(parents);
                if t.get(last).is_none() {
                    t.items.push((last.clone(), Value::Array(Vec::new())));
                }
                match t.entry(last) {
                    Value::Array(list) => list.push(Value::Table(Table::default())),
                    other => panic!("{last} is no array of tables: {other:?}"),
                }
            } else {
                root.table_at(&path);
            }
        } else {
            let keys = p.key_path();
            p.expect(b'=');
            let v = p.value();
            let (last, parents) = keys.split_last().unwrap();
            let t = root.table_at(&path).table_at(parents);
            assert!(t.get(last).is_none(), "line {}: {last} set twice", p.line());
            t.items.push((last.clone(), v));
        }
    }
}

impl Parser<'_> {
    fn line(&self) -> usize {
        1 + self.s[..self.at].iter().filter(|b| **b == b'\n').count()
    }

    fn skip_space(&mut self) {
        while matches!(self.s.get(self.at), Some(b' ' | b'\t')) {
            self.at += 1;
        }
    }

    fn skip_space_lines(&mut self) {
        loop {
            match self.s.get(self.at) {
                Some(b' ' | b'\t' | b'\r' | b'\n') => self.at += 1,
                Some(b'#') => {
                    while !matches!(self.s.get(self.at), None | Some(b'\n')) {
                        self.at += 1;
                    }
                }
                _ => return,
            }
        }
    }

    fn expect(&mut self, c: u8) {
        self.skip_space();
        assert_eq!(self.s.get(self.at), Some(&c), "line {}: expected {:?}", self.line(), c as char);
        self.at += 1;
    }

    fn key_path(&mut self) -> Vec<String> {
        let mut out = Vec::new();
        loop {
            self.skip_space();
            out.push(match self.s.get(self.at) {
                Some(b'"') => self.basic_string(),
                Some(b'\'') => self.literal_string(),
                _ => {
                    let from = self.at;
                    while matches!(self.s.get(self.at), Some(c) if c.is_ascii_alphanumeric() || *c == b'_' || *c == b'-') {
                        self.at += 1;
                    }
                    assert!(self.at > from, "line {}: no key", self.line());
                    String::from_utf8(self.s[from..self.at].to_vec()).unwrap()
                }
            });
            self.skip_space();
            if self.s.get(self.at) != Some(&b'.') {
                return out;
            }
            self.at += 1;
        }
    }

    fn basic_string(&mut self) -> String {
        self.at += 1;
        let mut out = Vec::new();
        loop {
            let c = self.s[self.at];
            self.at += 1;
            match c {
                b'"' => return String::from_utf8(out).unwrap(),
                b'\\' => {
                    let e = self.s[self.at];
                    self.at += 1;
                    match e {
                        b'n' => out.push(b'\n'),
                        b't' => out.push(b'\t'),
                        b'r' => out.push(b'\r'),
                        b'\\' => out.push(b'\\'),
                        b'"' => out.push(b'"'),
                        _ => panic!("line {}: escape \\{}", self.line(), e as char),
                    }
                }
                _ => out.push(c),
            }
        }
    }

    fn literal_string(&mut self) -> String {
        self.at += 1;
        let from = self.at;
        while self.s[self.at] != b'\'' {
            self.at += 1;
        }
        self.at += 1;
        String::from_utf8(self.s[from..self.at - 1].to_vec()).unwrap()
    }

    fn value(&mut self) -> Value {
        self.skip_space();
        match self.s[self.at] {
            b'"' => Value::Str(self.basic_string()),
            b'\'' => Value::Str(self.literal_string()),
            b'[' => {
                self.at += 1;
                let mut out = Vec::new();
                loop {
                    self.skip_space_lines();
                    if self.s[self.at] == b']' {
                        self.at += 1;
                        return Value::Array(out);
                    }
                    out.push(self.value());
                    self.skip_space_lines();
                    if self.s[self.at] == b',' {
                        self.at += 1;
                    }
                }
            }
            b'{' => {
                self.at += 1;
                let mut t = Table::default();
                loop {
                    self.skip_space();
                    if self.s[self.at] == b'}' {
                        self.at += 1;
                        return Value::Table(t);
                    }
                    let keys = self.key_path();
                    self.expect(b'=');
                    let v = self.value();
                    let (last, parents) = keys.split_last().unwrap();
                    t.table_at(parents).items.push((last.clone(), v));
                    self.skip_space();
                    if self.s[self.at] == b',' {
                        self.at += 1;
                    }
                }
            }
            _ => self.scalar(),
        }
    }

    fn scalar(&mut self) -> Value {
        let from = self.at;
        while !matches!(self.s.get(self.at), None | Some(b' ' | b'\t' | b'\r' | b'\n' | b',' | b']' | b'}' | b'#')) {
            self.at += 1;
        }
        let word = std::str::from_utf8(&self.s[from..self.at]).unwrap();
        match word {
            "true" => return Value::Bool(true),
            "false" => return Value::Bool(false),
            _ => {}
        }
        let clean = word.replace('_', "");
        let (negative, digits) = match clean.strip_prefix('-') {
            Some(d) => (true, d),
            None => (false, clean.strip_prefix('+').unwrap_or(&clean)),
        };
        let int = if let Some(h) = digits.strip_prefix("0x") {
            i64::from_str_radix(h, 16).ok()
        } else if let Some(b) = digits.strip_prefix("0b") {
            i64::from_str_radix(b, 2).ok()
        } else if let Some(o) = digits.strip_prefix("0o") {
            i64::from_str_radix(o, 8).ok()
        } else {
            digits.parse::<i64>().ok()
        };
        if let Some(v) = int {
            return Value::Int(if negative { -v } else { v });
        }
        Value::Float(clean.parse().unwrap_or_else(|_| panic!("line {}: value {word}", self.line())))
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reads_what_the_files_hold() {
        let t = parse(
            "# head\n[a.b]\nx = 0x10 # c\ny = \"s\\n\"\nz = [1, 2,\n  3,]\n['q|r']\nk = { p = [[1, 2]], r = true }\n[[l]]\nm = -5\n[[l]]\nm = 1_000\n",
        );
        let ab = t.get("a").unwrap().as_table().unwrap().get("b").unwrap().as_table().unwrap();
        assert_eq!(ab.get("x"), Some(&Value::Int(16)));
        assert_eq!(ab.get("y").unwrap().as_str(), Some("s\n"));
        assert_eq!(ab.get("z").unwrap().as_array().unwrap().len(), 3);
        assert!(t.get("q|r").is_some());
        assert_eq!(t.get("l").unwrap().as_array().unwrap()[1].as_table().unwrap().get("m"), Some(&Value::Int(1000)));
    }
}
