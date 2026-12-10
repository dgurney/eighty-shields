use std::ffi::OsStr;

pub fn is_unix_root(path: &[u8]) -> bool {
	cfg!(unix) && path.starts_with(b"/")
}

fn has_drive(path: &[u8]) -> bool {
	matches!(path, [_, b':', ..])
}

pub fn absolute(path: &[u8], from: &[u8]) -> Vec<u8> {
	if is_unix_root(path) || (!has_drive(path) && is_unix_root(from)) {
		let parent = if matches!(path.first(), Some(b'/' | b'\\')) {
			b"".as_slice()
		} else {
			from
		};
		let mut parts = Vec::new();
		for component in [parent, path]
			.into_iter()
			.flat_map(|p| p.split(|&b| matches!(b, b'/' | b'\\')))
		{
			match component {
				b"" | b"." => {}
				b".." => {
					parts.pop();
				}
				name => parts.push(name),
			}
		}
		let mut out = vec![b'/'];
		out.extend(parts.join(&b'/'));
		return out;
	}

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

pub(crate) fn os_bytes(path: &OsStr) -> std::borrow::Cow<'_, [u8]> {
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

	#[cfg(unix)]
	#[test]
	fn unix_normalisation() {
		for (path, from, expected) in [
			(
				b"/tmp/a/../b/c.sav".as_slice(),
				b"C:\\Civ3\\Conquests".as_slice(),
				b"/tmp/b/c.sav".as_slice(),
			),
			(
				b"/tmp/dir\\file.sav",
				b"C:\\Civ3\\Conquests",
				b"/tmp/dir/file.sav",
			),
			(b"/../../foo", b"C:\\Civ3\\Conquests", b"/foo"),
			(b"/", b"C:\\Civ3\\Conquests", b"/"),
			(b"sub\\file.sav", b"/tmp/dir", b"/tmp/dir/sub/file.sav"),
			(b"..", b"/tmp/dir", b"/tmp"),
			(b"..", b"/", b"/"),
			(b"\\root.sav", b"/tmp/dir", b"/root.sav"),
			(
				b"C:\\Civ3\\Conquests\\foo",
				b"/tmp/dir",
				b"C:\\Civ3\\Conquests\\foo",
			),
			(b"", b"/tmp/dir", b"/tmp/dir"),
		] {
			assert_eq!(absolute(path, from), expected);
		}
	}
}
