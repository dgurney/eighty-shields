use std::ffi::OsStr;
use std::path::PathBuf;

pub fn absolute(path: &[u8], from: &[u8]) -> Vec<u8> {
	let path: Vec<_> = path
		.iter()
		.map(|&b| if b == b'/' { b'\\' } else { b })
		.collect();
	let (drive, parent, rest) = if let [drive, b':', rest @ ..] = path.as_slice() {
		let drive = [drive.to_ascii_uppercase(), b':'];
		let parent = if from.starts_with(&drive) && !rest.starts_with(b"\\") {
			&from[2..]
		} else {
			b""
		};
		(drive.to_vec(), parent, rest)
	} else {
		let (drive, cwd) = from.split_at(from.len().min(2));
		let parent = if path.starts_with(b"\\") {
			b"".as_slice()
		} else {
			cwd
		};
		(drive.to_vec(), parent, path.as_slice())
	};

	let mut parts = Vec::new();
	for mut component in [parent, rest]
		.into_iter()
		.flat_map(|p| p.split(|&b| b == b'\\'))
	{
		while !matches!(component, b"." | b"..") && matches!(component.last(), Some(b'.' | b' ')) {
			component = &component[..component.len() - 1];
		}
		match component {
			b"" | b"." => {}
			b".." => {
				parts.pop();
			}
			name => parts.push(name),
		}
	}
	let mut out = drive;
	out.push(b'\\');
	out.extend(parts.join(&b'\\'));
	out
}

pub(crate) fn host_bytes(path: &OsStr) -> std::borrow::Cow<'_, [u8]> {
	#[cfg(unix)]
	{
		use std::os::unix::ffi::OsStrExt;
		path.as_bytes().into()
	}
	#[cfg(windows)]
	{
		match path.to_string_lossy() {
			std::borrow::Cow::Borrowed(s) => s.as_bytes().into(),
			std::borrow::Cow::Owned(s) => s.into_bytes().into(),
		}
	}
}

pub(crate) fn host_path(bytes: &[u8]) -> PathBuf {
	#[cfg(unix)]
	{
		use std::os::unix::ffi::OsStrExt;
		OsStr::from_bytes(bytes).into()
	}
	#[cfg(windows)]
	{
		String::from_utf8_lossy(bytes).as_ref().into()
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn windows_normalisation() {
		let from = b"C:\\Civ3\\Conquests";
		for (path, expected) in [
			(
				b"../Art. /./units ".as_slice(),
				b"C:\\Civ3\\Art\\units".as_slice(),
			),
			(b"c:foo", b"C:\\Civ3\\Conquests\\foo"),
			(b"d:foo", b"D:\\foo"),
			(b"\\../../foo", b"C:\\foo"),
			(b"C:/", b"C:\\"),
			(b"\x9f.dat", b"C:\\Civ3\\Conquests\\\x9f.dat"),
			(b"", from),
		] {
			assert_eq!(absolute(path, from), expected);
		}
	}
}
