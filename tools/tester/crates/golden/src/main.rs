#[cfg(unix)]
fn main() {
	civ3_golden::cli();
}

#[cfg(not(unix))]
fn main() {
	eprintln!("civ3-golden: the golden master needs a Unix host");
	std::process::exit(2);
}
