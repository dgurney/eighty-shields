fn main() {
	cxx_build::bridge("src/bridge.rs")
		.include("../src")
		.std("c++20")
		.compile("civ3-movie-bridge");
	println!("cargo:rerun-if-changed=src/bridge.rs");
	println!("cargo:rerun-if-changed=../src/video/movie_native.h");
}
