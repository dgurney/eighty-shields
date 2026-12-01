fn main() {
	cxx_build::bridge("src/bridge.rs")
		.include("../src")
		.include("../include")
		.std("c++20")
		.compile("civ3-audio-bridge");
	println!("cargo:rerun-if-changed=src/bridge.rs");
	println!("cargo:rerun-if-changed=../src/audio/native.h");
	println!("cargo:rerun-if-changed=../include/platform/audio.h");
}
