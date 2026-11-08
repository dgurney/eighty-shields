//! The tester's patterns, as `re.search` asks of them.

pub struct Regex(regex::Regex);

impl Regex {
    pub fn new(pattern: &str) -> Regex {
        Regex(regex::Regex::new(pattern).unwrap_or_else(|e| panic!("{e}")))
    }

    /// `re.search(pattern, text) is not None`.
    pub fn search(&self, text: &str) -> bool {
        self.0.is_match(text)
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
