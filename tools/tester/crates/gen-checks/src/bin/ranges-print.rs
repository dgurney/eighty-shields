//! Prints tools/recomp/data/ranges.bin (or the file named) as text, every value
//! on a line: the same lines as `ranges_pack.py --text` of ranges.json.

use std::io::Write;

fn main() {
    let path = std::env::args().nth(1).unwrap_or_else(|| civ3_gen_checks::ranges::data_path());
    let data = std::fs::read(&path).unwrap_or_else(|e| panic!("{path}: {e}"));
    let mut out = String::new();
    civ3_gen_checks::record::RawRecord::parse(&data).print(&mut out);
    std::io::stdout().write_all(out.as_bytes()).expect("stdout");
}
