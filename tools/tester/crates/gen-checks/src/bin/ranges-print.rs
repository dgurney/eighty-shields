//! Prints tools/tester/data/ranges.bin (or the file named) as text, every value
//! on a line.

use std::io::Write;

fn main() {
    civ3_golden::panics::exit_on_panic();
    let path = std::env::args().nth(1).unwrap_or_else(|| civ3_gen_checks::ranges::data_path());
    let data = std::fs::read(&path).unwrap_or_else(|e| panic!("{path}: {e}"));
    let mut out = String::new();
    civ3_gen_checks::record::RawRecord::parse(&data, &civ3_gen_checks::ranges::keys()).print(&mut out);
    std::io::stdout().write_all(out.as_bytes()).expect("stdout");
}
