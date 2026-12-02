fn main() {
	cxx_build::bridge("src/bridge.rs")
		.std("c++20")
		.compile("civ3-render2d-bridge");
	println!("cargo:rerun-if-changed=src/bridge.rs");
}
