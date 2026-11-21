//! The golden master's commands without the differential tester's generators, for the
//! scripts that call them (tools/tests/tool.sh): `civ3-tester` has them all too.

fn main() {
    civ3_golden::panics::exit_on_panic();
    let argv: Vec<String> = std::env::args().skip(1).collect();
    match civ3_golden::command(&argv) {
        Some(code) => std::process::exit(code),
        None => {
            eprintln!("{}", civ3_golden::USAGE);
            std::process::exit(2)
        }
    }
}
