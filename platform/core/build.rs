fn main() {
	#[cfg(feature = "bridge")]
	{
		cxx_build::bridge("src/bridge.rs")
			.include("../src")
			.include("../include")
			.std("c++20")
			.compile("civ3-core-bridge");
		println!("cargo:rerun-if-changed=src/bridge.rs");
		println!("cargo:rerun-if-changed=../src/core/native.h");
		println!("cargo:rerun-if-changed=../include/platform/log.h");
		println!("cargo:rerun-if-changed=../include/platform/timer.h");
		println!("cargo:rerun-if-changed=../include/platform/clock.h");
	}
}
