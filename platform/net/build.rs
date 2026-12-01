fn main() {
	cxx_build::bridge("src/bridge.rs")
		.include("../src/net")
		.include("../include")
		.std("c++20")
		.compile("civ3-net-bridge");
	println!("cargo:rerun-if-changed=src/bridge.rs");
	println!("cargo:rerun-if-changed=../src/net/native.h");
	println!("cargo:rerun-if-changed=../include/platform/net.h");
}
