fn main() {
	#[cfg(feature = "bridge")]
	{
		cxx_build::bridge("src/bridge.rs")
			.include("../src")
			.std("c++20")
			.compile("civ3-overlay-bridge");
		println!("cargo:rerun-if-changed=src/bridge.rs");
		println!("cargo:rerun-if-changed=../src/video/overlay_native.h");
	}
}
