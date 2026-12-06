// The launcher's tests reach the window crate's calls of SDL, which that
// crate leaves the program to link: they link SDL3 themselves (link_sdl3).
// The link arguments apply to this crate's own test programs alone, not to
// the executable that links it.
//
// The rule tests reach the scripted input's engine, whose Linux prefix
// snapshots take the shared pool's slots (tools/slot/civ3_slot.c), which
// the CMake build links into the executable: the test programs link it
// themselves.
fn main() {
	link_sdl3();
	if std::env::var("CARGO_CFG_TARGET_OS").as_deref() == Ok("linux") {
		let slot = "../../tools/slot";
		println!("cargo:rerun-if-changed={slot}/civ3_slot.c");
		println!("cargo:rerun-if-changed={slot}/civ3_slot.h");
		let objects = cc::Build::new()
			.file(format!("{slot}/civ3_slot.c"))
			.define("CIV3_SLOT_LIBRARY", None)
			.compile_intermediates();
		for object in objects {
			println!("cargo:rustc-link-arg-tests={}", object.display());
		}
	}
}

// The game's SDL3, which a CMake build names in CIV3_SDL3 (the one it built
// where the host has none), else the host's, as pkg-config finds it, or by
// its name.
fn link_sdl3() {
	println!("cargo:rerun-if-env-changed=CIV3_SDL3");
	if let Some(library) = std::env::var_os("CIV3_SDL3") {
		// Cargo links again only for the inputs it is told of.
		println!("cargo:rerun-if-changed={}", library.to_string_lossy());
		println!("cargo:rustc-link-arg={}", library.to_string_lossy());
		// The system libraries that a static SDL3 calls (Windows's).
		println!("cargo:rerun-if-env-changed=CIV3_SDL3_SYSTEM_LIBS");
		let system = std::env::var("CIV3_SDL3_SYSTEM_LIBS").unwrap_or_default();
		for name in system.split_whitespace() {
			println!("cargo:rustc-link-lib=dylib={name}");
		}
		return;
	}
	println!("cargo:rerun-if-env-changed=PKG_CONFIG_PATH");
	let found = std::process::Command::new("pkg-config")
		.args(["--libs", "sdl3"])
		.output()
		.ok()
		.filter(|output| output.status.success())
		.map(|output| String::from_utf8_lossy(&output.stdout).into_owned());
	let args = found.unwrap_or_else(|| {
		if std::env::var("CARGO_CFG_TARGET_ENV").as_deref() == Ok("msvc") {
			"SDL3.lib".into()
		} else {
			"-lSDL3".into()
		}
	});
	for arg in args.split_whitespace() {
		println!("cargo:rustc-link-arg={arg}");
	}
}
