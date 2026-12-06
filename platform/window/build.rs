fn main() {
	shader("CIV3_PRESENT_VERT", "present.vert.spv");
	shader("CIV3_PRESENT_FRAG", "present.frag.spv");
}

// CMake compiles the shaders and names them in the environment; a build
// without CMake has none.
fn shader(variable: &str, name: &str) {
	println!("cargo:rerun-if-env-changed={variable}");
	let out = std::path::Path::new(&std::env::var_os("OUT_DIR").unwrap()).join(name);
	match std::env::var_os(variable) {
		Some(path) => {
			println!("cargo:rerun-if-changed={}", path.to_string_lossy());
			std::fs::copy(&path, &out).unwrap();
		}
		None => std::fs::write(&out, []).unwrap(),
	}
}
