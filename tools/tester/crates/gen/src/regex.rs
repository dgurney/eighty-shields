//! The subset of Python's `re` that the tester's patterns use, as `re.search`
//! does it: no crate for it here, and a backtracking matcher is what Python's
//! is. Patterns are ASCII, and so is what they match.

enum Node {
    Char(u8),
    Any,
    Set(Box<[bool; 256]>),
    Start,
    End,
    WordBoundary,
    Group(Box<Node>),
    Alt(Vec<Node>),
    Seq(Vec<Node>),
    Repeat(Box<Node>, u32, u32),
}

pub struct Regex {
    root: Node,
    anchored: bool,
}

struct Parser<'a> {
    p: &'a [u8],
    at: usize,
}

fn word(b: u8) -> bool {
    b.is_ascii_alphanumeric() || b == b'_'
}

fn class(c: u8, set: &mut [bool; 256]) -> bool {
    let test: fn(u8) -> bool = match c {
        b'd' => |b| b.is_ascii_digit(),
        b'w' => word,
        b's' => |b| matches!(b, b' ' | b'\t' | b'\n' | b'\r' | 0xB | 0xC),
        _ => return false,
    };
    for b in 0..=255u8 {
        if test(b) {
            set[b as usize] = true;
        }
    }
    true
}

impl Parser<'_> {
    fn peek(&self) -> Option<u8> {
        self.p.get(self.at).copied()
    }

    fn alternatives(&mut self) -> Node {
        let mut alts = vec![self.sequence()];
        while self.peek() == Some(b'|') {
            self.at += 1;
            alts.push(self.sequence());
        }
        if alts.len() == 1 { alts.pop().unwrap() } else { Node::Alt(alts) }
    }

    fn sequence(&mut self) -> Node {
        let mut items = Vec::new();
        while let Some(c) = self.peek() {
            if c == b'|' || c == b')' {
                break;
            }
            let atom = self.atom();
            items.push(self.quantified(atom));
        }
        Node::Seq(items)
    }

    fn atom(&mut self) -> Node {
        let c = self.peek().unwrap();
        self.at += 1;
        match c {
            b'^' => Node::Start,
            b'$' => Node::End,
            b'.' => Node::Any,
            b'(' => {
                if self.p[self.at..].starts_with(b"?:") {
                    self.at += 2;
                }
                let inner = self.alternatives();
                assert_eq!(self.peek(), Some(b')'), "regex: unbalanced group");
                self.at += 1;
                Node::Group(Box::new(inner))
            }
            b'[' => self.set(),
            b'\\' => {
                let e = self.peek().expect("regex: trailing backslash");
                self.at += 1;
                if e == b'b' {
                    return Node::WordBoundary;
                }
                let mut set = Box::new([false; 256]);
                if class(e, &mut set) {
                    return Node::Set(set);
                }
                assert!(!e.is_ascii_alphanumeric(), "regex: unsupported escape \\{}", e as char);
                Node::Char(e)
            }
            _ => Node::Char(c),
        }
    }

    fn set(&mut self) -> Node {
        let mut set = Box::new([false; 256]);
        let negate = self.peek() == Some(b'^');
        if negate {
            self.at += 1;
        }
        let mut first = true;
        loop {
            let c = self.peek().expect("regex: unterminated set");
            self.at += 1;
            if c == b']' && !first {
                break;
            }
            first = false;
            let lo = if c == b'\\' {
                let e = self.peek().unwrap();
                self.at += 1;
                if class(e, &mut set) {
                    continue;
                }
                e
            } else {
                c
            };
            if self.peek() == Some(b'-') && self.p.get(self.at + 1) != Some(&b']') {
                let hi = self.p[self.at + 1];
                self.at += 2;
                for b in lo..=hi {
                    set[b as usize] = true;
                }
            } else {
                set[lo as usize] = true;
            }
        }
        if negate {
            for b in set.iter_mut() {
                *b = !*b;
            }
        }
        Node::Set(set)
    }

    fn quantified(&mut self, atom: Node) -> Node {
        let (lo, hi) = match self.peek() {
            Some(b'*') => (0, u32::MAX),
            Some(b'+') => (1, u32::MAX),
            Some(b'?') => (0, 1),
            Some(b'{') => {
                let close = self.at + self.p[self.at..].iter().position(|b| *b == b'}').expect("regex: unterminated {");
                let text = std::str::from_utf8(&self.p[self.at + 1..close]).unwrap();
                let (a, b) = text.split_once(',').unwrap_or((text, text));
                let lo = if a.is_empty() { 0 } else { a.parse().unwrap() };
                let hi = if b.is_empty() { u32::MAX } else { b.parse().unwrap() };
                self.at = close;
                (lo, hi)
            }
            _ => return atom,
        };
        self.at += 1;
        assert!(self.peek() != Some(b'?'), "regex: lazy quantifiers are not supported");
        Node::Repeat(Box::new(atom), lo, hi)
    }
}

// Continuation-passing: `k` is what must match after the node.
fn step(n: &Node, s: &[u8], at: usize, k: &mut dyn FnMut(usize) -> bool) -> bool {
    match n {
        Node::Char(c) => s.get(at) == Some(c) && k(at + 1),
        Node::Any => s.get(at).is_some_and(|b| *b != b'\n') && k(at + 1),
        Node::Set(set) => s.get(at).is_some_and(|b| set[*b as usize]) && k(at + 1),
        Node::Start => at == 0 && k(at),
        Node::End => (at == s.len() || (at + 1 == s.len() && s[at] == b'\n')) && k(at),
        Node::WordBoundary => {
            let before = at > 0 && word(s[at - 1]);
            let after = at < s.len() && word(s[at]);
            before != after && k(at)
        }
        Node::Group(inner) => step(inner, s, at, k),
        Node::Alt(alts) => alts.iter().any(|a| step(a, s, at, k)),
        Node::Seq(items) => seq(items, s, at, k),
        Node::Repeat(inner, lo, hi) => repeat(inner, *lo, *hi, s, at, k),
    }
}

fn seq(items: &[Node], s: &[u8], at: usize, k: &mut dyn FnMut(usize) -> bool) -> bool {
    match items.split_first() {
        None => k(at),
        Some((first, rest)) => step(first, s, at, &mut |next| seq(rest, s, next, k)),
    }
}

fn repeat(inner: &Node, lo: u32, hi: u32, s: &[u8], at: usize, k: &mut dyn FnMut(usize) -> bool) -> bool {
    if hi > 0 {
        let matched = step(inner, s, at, &mut |next| {
            // An empty match ends the loop, as Python's does.
            next != at && repeat(inner, lo.saturating_sub(1), hi.saturating_sub(1), s, next, k)
        });
        if matched {
            return true;
        }
    }
    lo == 0 && k(at)
}

impl Regex {
    pub fn new(pattern: &str) -> Regex {
        let mut p = Parser { p: pattern.as_bytes(), at: 0 };
        let root = p.alternatives();
        assert_eq!(p.at, pattern.len(), "regex: unbalanced ) in {pattern}");
        Regex { anchored: pattern.starts_with('^') && !pattern.contains('|'), root }
    }

    /// `re.search(pattern, text) is not None`.
    pub fn search(&self, text: &str) -> bool {
        let s = text.as_bytes();
        let last = if self.anchored { 0 } else { s.len() };
        (0..=last).any(|at| step(&self.root, s, at, &mut |_| true))
    }
}

#[cfg(test)]
mod tests {
    use super::Regex;

    #[test]
    fn python_cases() {
        let cases: &[(&str, &str, bool)] = &[
            (r"^(shld|shrd) r16, r16, imm \|", "shrd r16, r16, imm | x", true),
            (r"^(shld|shrd) r16, r16, imm \|", " shrd r16, r16, imm | x", false),
            (r"^block .*\bfld(pi|l2e|l2t|lg2|ln2)\b", "block 1 ; fldpi ; x", true),
            (r"^block .*\bfld(pi|l2e|l2t|lg2|ln2)\b", "block 1 ; fldpix", false),
            (r"^block .*\bf(i?(add|sub|subr|mul|div|divr)p?|scale)\b", "block 1 ; fiaddp", true),
            (r"^block .*\bf(i?(add|sub|subr|mul|div|divr)p?|scale)\b", "block 1 ; faddq", false),
            (r"^fild m64 above 2\^53 \|", "fild m64 above 2^53 | x", true),
            (r"^fprem1? large quotients \|", "fprem large quotients | x", true),
            (r"^(fsin|fcos)( out of range)? \|", "fcos out of range | x", true),
            (r"^arithmetic under rounding mode [123] \|", "arithmetic under rounding mode 0 | x", false),
            (r"^CRT exp\(\) core on the host CPU \|", "CRT exp() core on the host CPU | y", true),
            ("add", "x add y", true),
            ("^add$", "add", true),
            ("^add$", "add\n", true),
            ("a{2,3}b", "caaab", true),
            ("a{2,3}b", "ab", false),
            (r"[^a-c]\d+", "ab7", false),
            (r"[^a-c]\d+", "ad7", true),
        ];
        for (p, s, want) in cases {
            assert_eq!(Regex::new(p).search(s), *want, "{p} on {s}");
        }
    }
}
