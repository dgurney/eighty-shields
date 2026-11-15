//! Which registers a lifted function stores back to the context.
//!
//! A lifted function loads the registers into locals on entry (RC_LOCALS) and
//! after each call (RC_SYNC_IN), and stores them where control leaves it (the
//! lifter's `RC_SYNC_OUT;`, which `resolve` replaces). A register the function
//! never changes still holds what the context does there, so its store is left
//! out. The compiler cannot drop it itself: a store to guest memory, through a
//! `uint8_t*`, could be to the context as far as it knows.
//!
//! The registers changed are read from the function's C++: those assigned,
//! incremented, decremented or whose address is taken, and those passed to a
//! call other than guest memory's accessors and the integer casts, which take
//! them by value (the runtime's string and division helpers take them by
//! reference).

pub const REGISTERS: [&str; 8] = ["eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"];

/// The lifter's placeholder for the stores, which `resolve` replaces.
pub const SYNC_OUT: &str = "RC_SYNC_OUT;";

/// Calls that take registers by value: guest memory's reads and writes, and the
/// functional casts of the integer types.
const BY_VALUE: [&str; 32] = [
    "rd8", "rd16", "rd32", "rd64", "rdf32", "rdf64", "wr8", "wr16", "wr32", "wr64", "wrf32",
    "wrf64", "rd8_at", "rd16_at", "rd32_at", "rd64_at", "rdf32_at", "rdf64_at", "wr8_at",
    "wr16_at", "wr32_at", "wr64_at", "wrf32_at", "wrf64_at", "uint8_t", "uint16_t", "uint32_t",
    "uint64_t", "int8_t", "int16_t", "int32_t", "int64_t",
];

/// Words that a parenthesis follows without being a call.
const KEYWORDS: [&str; 6] = ["if", "while", "for", "switch", "return", "sizeof"];

enum Tok<'a> {
    Ident(&'a str),
    Punct(&'a str),
    Other,
}

const PUNCTS: [&str; 24] = [
    "<<=", ">>=", "==", "!=", "<=", ">=", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "++",
    "--", "&&", "||", "<<", ">>", "->", "::", "(", ")",
];

fn tokens(text: &str) -> Vec<Tok<'_>> {
    let b = text.as_bytes();
    let mut out = Vec::new();
    let mut i = 0;
    while i < b.len() {
        let ch = b[i];
        if ch == b'/' && b.get(i + 1) == Some(&b'/') {
            while i < b.len() && b[i] != b'\n' {
                i += 1;
            }
            continue;
        }
        if ch == b'/' && b.get(i + 1) == Some(&b'*') {
            i += 2;
            while i + 1 < b.len() && !(b[i] == b'*' && b[i + 1] == b'/') {
                i += 1;
            }
            i += 2;
            continue;
        }
        if ch == b'"' || ch == b'\'' {
            i += 1;
            while i < b.len() && b[i] != ch {
                i += if b[i] == b'\\' { 2 } else { 1 };
            }
            i += 1;
            out.push(Tok::Other);
            continue;
        }
        if ch.is_ascii_whitespace() {
            i += 1;
            continue;
        }
        if ch.is_ascii_alphabetic() || ch == b'_' {
            let start = i;
            while i < b.len() && (b[i].is_ascii_alphanumeric() || b[i] == b'_') {
                i += 1;
            }
            out.push(Tok::Ident(&text[start..i]));
            continue;
        }
        if ch.is_ascii_digit() {
            while i < b.len() && (b[i].is_ascii_alphanumeric() || b[i] == b'.') {
                i += 1;
            }
            out.push(Tok::Other);
            continue;
        }
        if let Some(p) = PUNCTS.iter().find(|p| text[i..].starts_with(*p)) {
            out.push(Tok::Punct(p));
            i += p.len();
            continue;
        }
        out.push(Tok::Punct(&text[i..i + 1]));
        i += 1;
    }
    out
}

fn is_assignment(t: Option<&Tok>) -> bool {
    matches!(t, Some(Tok::Punct(p)) if matches!(*p, "=" | "+=" | "-=" | "*=" | "/=" | "%=" | "&=" | "|=" | "^=" | "<<=" | ">>=" | "++" | "--"))
}

/// Whether a `&` at `k` is the address-of operator: it follows no operand.
fn unary_amp(toks: &[Tok], k: usize) -> bool {
    match k.checked_sub(1).map(|j| &toks[j]) {
        None => true,
        Some(Tok::Ident(_)) | Some(Tok::Other) => false,
        Some(Tok::Punct(p)) => !matches!(*p, ")" | "]"),
    }
}

/// The registers of `REGISTERS` that `body` may change, by index.
pub fn written(body: &str) -> [bool; 8] {
    let toks = tokens(body);
    let mut out = [false; 8];
    // For each open parenthesis, whether it is the argument list of a call that
    // may write what it is given.
    let mut parens: Vec<bool> = Vec::new();
    let mut writing = 0usize;
    for (k, t) in toks.iter().enumerate() {
        let prev = k.checked_sub(1).map(|j| &toks[j]);
        match t {
            Tok::Punct("(") => {
                let call = match prev {
                    Some(Tok::Ident(name)) => !BY_VALUE.contains(name) && !KEYWORDS.contains(name),
                    // A template's arguments: rc::sgn<uint32_t>(...).
                    Some(Tok::Punct(">")) => true,
                    _ => false,
                };
                parens.push(call);
                writing += call as usize;
            }
            Tok::Punct(")") => {
                if parens.pop() == Some(true) {
                    writing -= 1;
                }
            }
            Tok::Ident(name) => {
                let Some(r) = REGISTERS.iter().position(|n| n == name) else {
                    continue;
                };
                let before = matches!(prev, Some(Tok::Punct("++" | "--")))
                    || (matches!(prev, Some(Tok::Punct("&"))) && unary_amp(&toks, k - 1));
                if writing > 0 || before || is_assignment(toks.get(k + 1)) {
                    out[r] = true;
                }
            }
            _ => {}
        }
    }
    out
}

/// `body` with each `SYNC_OUT` replaced by the stores of the registers it writes.
pub fn resolve(body: &str) -> String {
    if !body.contains(SYNC_OUT) {
        return body.to_string();
    }
    let w = written(body);
    let stores: Vec<String> = REGISTERS
        .iter()
        .zip(w)
        .filter(|(_, w)| *w)
        .map(|(r, _)| format!("c.{r} = {r};"))
        .collect();
    if stores.is_empty() {
        return body
            .replace(&format!("{SYNC_OUT} "), "")
            .replace(SYNC_OUT, "");
    }
    body.replace(SYNC_OUT, &stores.join(" "))
}

#[cfg(test)]
mod tests {
    use super::*;

    fn names(w: [bool; 8]) -> Vec<&'static str> {
        REGISTERS
            .iter()
            .zip(w)
            .filter(|(_, w)| *w)
            .map(|(r, _)| *r)
            .collect()
    }

    #[test]
    fn assignments_and_helpers_write() {
        let body = "eax = (uint32_t)(rd32(m, esp + 4u));\n\
                    esp -= 4u; wr32(m, esp, ebx);\n\
                    if (!rc::div32(edx, ecx, (uint32_t)(esi))) {}\n\
                    const uint32_t a = (uint32_t)(edi + ebp);";
        assert_eq!(names(written(body)), ["eax", "ecx", "edx", "esp", "esi"]);
    }

    #[test]
    fn reads_compares_and_comments_do_not() {
        let body = "// 00402100 mov ebx,[ecx-18h]\n\
                    if ((ebx == ecx)) goto L_1;\n\
                    wr16(m, edi, (uint16_t)((uint16_t)esi));\n\
                    const uint32_t r = (uint32_t)(ebp & eax);\n\
                    rc::trap(c, 0x1u, \"esp = 0\");";
        // rc::trap is a call, but it is given no register.
        assert_eq!(names(written(body)), Vec::<&str>::new());
    }

    #[test]
    fn increments_and_addresses_write() {
        assert_eq!(
            names(written("++eax; ecx--; f(x, &edx); y = &esi;")),
            ["eax", "ecx", "edx", "esi"]
        );
    }

    #[test]
    fn templated_helpers_may_write() {
        assert_eq!(
            names(written("const bool o = rc::ofs<uint32_t>(eax, ebx, r);")),
            ["eax", "ebx"]
        );
    }

    #[test]
    fn resolve_stores_what_is_written() {
        assert_eq!(
            resolve("esp -= 4u; RC_SYNC_OUT; f(c); RC_SYNC_IN;\nRC_SYNC_OUT;\nreturn;"),
            "esp -= 4u; c.esp = esp; f(c); RC_SYNC_IN;\nc.esp = esp;\nreturn;"
        );
        assert_eq!(
            resolve("RC_SYNC_OUT; f(c); RC_SYNC_IN;\nRC_SYNC_OUT;\n"),
            "f(c); RC_SYNC_IN;\n\n"
        );
    }
}
