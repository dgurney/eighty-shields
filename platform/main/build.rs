// The build's stamps (tools/stamp), which only this crate compiles, so that
// a commit that changes nothing else rebuilds no other crate; and the
// executable's link arguments.
use std::path::{Path, PathBuf};

fn main() {
	stamps();
	link();
}

fn var(name: &str) -> String {
	std::env::var(name).unwrap_or_default()
}

// The stamps of the checkout this crate is in, written where they changed,
// and taken again when what they were taken from changes.
fn stamps() {
	let manifest = PathBuf::from(var("CARGO_MANIFEST_DIR"));
	let source = manifest
		.ancestors()
		.nth(2)
		.expect("platform/main is two levels down");
	let out = PathBuf::from(var("OUT_DIR"));
	let stamps = civ3_stamp::stamps(source);
	if let Err(e) = civ3_stamp::write(&stamps, &out.join("civ3_stamp.rs")) {
		panic!("the build's stamps: {e}");
	}
	match &stamps.inputs_key {
		Ok(_) => {
			for path in &stamps.watched {
				println!("cargo::rerun-if-changed={}", path.display());
			}
		}
		Err(e) => {
			println!("cargo::warning={}", civ3_stamp::unknown_key_warning(e));
			// A path that is never there: the key is tried again on every
			// build until it can be taken.
			println!("cargo::rerun-if-changed={}", out.join("retake").display());
		}
	}
}

fn link() {
	let arg = |arg: &str| println!("cargo::rustc-link-arg-bin=EightyShields={arg}");
	match var("CARGO_CFG_TARGET_OS").as_str() {
		// The dynamic symbol table keeps the functions' names for the
		// backtraces of a stripped executable (tools/install-linux.sh).
		"linux" => arg("-rdynamic"),
		"windows" if var("CARGO_CFG_TARGET_ENV") == "msvc" => {
			// The application manifest: narrow strings are UTF-8.
			let manifest =
				Path::new(&var("CARGO_MANIFEST_DIR")).join("win32/eightyshields.manifest");
			println!("cargo::rerun-if-changed={}", manifest.display());
			arg("/MANIFEST:EMBED");
			arg(&format!("/MANIFESTINPUT:{}", manifest.display()));
			// The game runs on the main thread, whose stack Windows makes
			// 1 MiB, which a debug build's frames overflow on start: 8 MiB,
			// as Linux and macOS give.
			arg("/STACK:8388608");
		}
		"emscripten" => {
			let library = Path::new(&var("CARGO_MANIFEST_DIR")).join("../web/library.js");
			println!("cargo::rerun-if-changed={}", library.display());
			arg("--js-library");
			arg(&library.display().to_string());
			// rustc still passes -sWASM_BIGINT, now the only ABI in emcc.
			arg("-Wno-deprecated");
			arg("-sENVIRONMENT=web");
			arg("-sMODULARIZE");
			arg("-sEXPORT_ES6");
			arg("-sJSPI");
			arg("-sSTACK_SIZE=16MB");
			arg("-sALLOW_MEMORY_GROWTH");
			arg("-sEXPORTED_RUNTIME_METHODS=FS,IDBFS,ENV,callMain");
			// SDL's software framebuffer calls Browser.createContext from
			// inline JavaScript, invisible to the linker.
			arg("-sDEFAULT_LIBRARY_FUNCS_TO_INCLUDE=$Browser");
			arg("-lidbfs.js");
		}
		"ios" => {
			// SDL3's `@available` checks call compiler-rt's
			// __isPlatformVersionAtLeast. Rust's std defines it, but as an
			// internal symbol that fat LTO drops, since nothing in the LTO
			// module uses it; rustc links no compiler-rt of its own, so the
			// release-lto build fails to link without Xcode's.
			let sim = var("CARGO_CFG_TARGET_ABI") == "sim";
			let (sdk, lib) = if sim {
				("iphonesimulator", "libclang_rt.iossim.a")
			} else {
				("iphoneos", "libclang_rt.ios.a")
			};
			let out = std::process::Command::new("xcrun")
				.args(["--sdk", sdk, "clang", &format!("-print-file-name={lib}")])
				.output()
				.expect("xcrun runs");
			let path = String::from_utf8(out.stdout).expect("a UTF-8 path");
			let path = Path::new(path.trim());
			assert!(path.is_absolute(), "Xcode's clang has no {lib}");
			arg(&path.display().to_string());
		}
		_ => {}
	}
}
