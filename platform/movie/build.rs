// FFmpeg's libraries in the order of their calls, each before those it
// calls: ffmpeg-sys-next names them in its own order (avcodec before
// avformat), which a linker that reads static archives once, in order (GNU
// ld), cannot resolve. This crate's libraries come before its dependency's
// on the link line, so its test programs and those of the crates above it
// link with either order. The executable's link takes FFmpeg from CMake.
fn main() {
	println!("cargo:rerun-if-env-changed=FFMPEG_DIR");
	if std::env::var_os("FFMPEG_DIR").is_some() {
		for library in ["avformat", "avcodec", "avutil"] {
			println!("cargo:rustc-link-lib={library}");
		}
		// vcpkg's static FFmpeg calls Windows's system libraries, among them
		// Schannel's TLS (secur32, ncrypt, crypt32), that ffmpeg-sys-next
		// leaves out when given FFMPEG_DIR. These are the ones vcpkg's
		// FindFFMPEG gives CMake for the executable's link.
		if std::env::var("CARGO_CFG_TARGET_OS").as_deref() == Ok("windows") {
			for library in [
				"secur32", "ncrypt", "crypt32", "ws2_32", "mfuuid", "strmiids", "ole32", "user32",
				"bcrypt",
			] {
				println!("cargo:rustc-link-lib=dylib={library}");
			}
		}
	}
}
