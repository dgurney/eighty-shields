fn main() {
	if std::env::var_os("CARGO_FEATURE_BRIDGE").is_none() {
		return;
	}
	cxx_build::bridge("src/bridge.rs")
		.include("../src")
		.std("c++20")
		.compile("civ3-window-bridge");
	println!("cargo:rerun-if-changed=src/bridge.rs");
	println!("cargo:rerun-if-changed=../src/window/native.h");
}
