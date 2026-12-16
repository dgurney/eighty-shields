fn main() {
	// Fedora ships the XKB runtime and the linker symlink separately.
	#[cfg(target_os = "linux")]
	for lib in [
		"/usr/lib64",
		"/usr/lib/x86_64-linux-gnu",
		"/usr/lib/aarch64-linux-gnu",
	] {
		let dir = std::path::Path::new(lib);
		let runtime = dir.join("libxkbcommon-x11.so.0");
		if runtime.exists() && !dir.join("libxkbcommon-x11.so").exists() {
			let out = std::path::PathBuf::from(std::env::var_os("OUT_DIR").unwrap());
			let link = out.join("libxkbcommon-x11.so");
			if !link.exists() {
				std::os::unix::fs::symlink(runtime, link).unwrap();
			}
			println!("cargo:rustc-link-search=native={}", out.display());
			break;
		}
	}
}
