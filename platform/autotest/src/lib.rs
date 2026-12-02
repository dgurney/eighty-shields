#![deny(unsafe_code)]

#[cfg(feature = "bridge")]
#[allow(unsafe_code)]
mod bridge;
#[cfg(all(unix, any(feature = "bridge", test)))]
mod control;
#[cfg(feature = "bridge")]
mod engine;
#[cfg(all(target_os = "linux", feature = "bridge"))]
#[allow(unsafe_code)]
mod prefix;
#[cfg(any(feature = "bridge", test))]
mod screen;
#[cfg(any(feature = "bridge", test))]
mod script;
#[cfg(any(feature = "bridge", test))]
mod wait;

#[cfg(feature = "bridge")]
fn path_from_bytes(bytes: &[u8]) -> &std::path::Path {
	#[cfg(unix)]
	{
		use std::os::unix::ffi::OsStrExt;
		std::path::Path::new(std::ffi::OsStr::from_bytes(bytes))
	}
	#[cfg(not(unix))]
	std::path::Path::new(std::str::from_utf8(bytes).unwrap_or_default())
}
