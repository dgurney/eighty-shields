use std::collections::HashMap;
use std::fs::File;
use std::io::{BufRead, BufReader, BufWriter, Write};
use std::sync::{LazyLock, Mutex};

use civ3_core::log::{Level, log};

use crate::cp1252::lowercase;
use crate::vfs::{VFS, Vfs};

type AnswerKey = (Vec<u8>, Vec<u8>);

#[derive(Default)]
struct Ini {
	answers: HashMap<AnswerKey, Vec<u8>>,
}

static INI: LazyLock<Mutex<Ini>> = LazyLock::new(|| Mutex::new(Ini::default()));

pub(crate) fn trim(mut bytes: &[u8]) -> &[u8] {
	while matches!(bytes.first(), Some(b' ' | b'\t' | b'\r' | b'\n')) {
		bytes = &bytes[1..];
	}
	while matches!(bytes.last(), Some(b' ' | b'\t' | b'\r' | b'\n')) {
		bytes = &bytes[..bytes.len() - 1];
	}
	bytes
}

fn read_lines(vfs: &mut Vfs, file: &[u8]) -> Vec<Vec<u8>> {
	vfs.host_path(file)
		.and_then(|path| File::open(path).ok())
		.into_iter()
		.flat_map(|file| BufReader::new(file).split(b'\n').map_while(Result::ok))
		.map(|mut line| {
			if line.last() == Some(&b'\r') {
				line.pop();
			}
			line
		})
		.collect()
}

pub(crate) fn section_of(line: &[u8]) -> Option<&[u8]> {
	let name = trim(line).strip_prefix(b"[")?;
	Some(name.split(|&b| b == b']').next().unwrap())
}

fn section_lines(lines: &[Vec<u8>], section: &[u8]) -> Option<std::ops::Range<usize>> {
	let start = lines
		.iter()
		.position(|line| section_of(line).is_some_and(|s| lowercase(s) == section))?
		+ 1;
	let end = lines[start..]
		.iter()
		.position(|line| section_of(line).is_some())
		.map_or(lines.len(), |i| start + i);
	Some(start..end)
}

fn setting(line: &[u8]) -> Option<(&[u8], &[u8])> {
	let line = trim(line);
	if line.starts_with(b";") {
		return None;
	}
	let equal = line.iter().position(|&b| b == b'=')?;
	Some((trim(&line[..equal]), trim(&line[equal + 1..])))
}

impl Ini {
	fn get(&self, vfs: &mut Vfs, file: &[u8], section: &[u8], key: &[u8]) -> Option<Vec<u8>> {
		let pair = (lowercase(section), lowercase(key));
		if let Some(value) = self.answers.get(&pair) {
			return Some(value.clone());
		}
		let (section, key) = pair;
		let lines = read_lines(vfs, file);
		let range = section_lines(&lines, &section)?;
		let value = lines[range]
			.iter()
			.filter_map(|line| setting(line))
			.find_map(|(name, value)| (lowercase(name) == key).then_some(value))?;
		Some(match value {
			[b'"', inner @ .., b'"'] | [b'\'', inner @ .., b'\''] => inner.to_vec(),
			_ => value.to_vec(),
		})
	}

	fn set(&self, vfs: &mut Vfs, file: &[u8], section: &[u8], key: &[u8], value: &[u8]) -> bool {
		let mut lines = read_lines(vfs, file);
		let range = section_lines(&lines, &lowercase(section)).unwrap_or_else(|| {
			lines.push([b"[".as_slice(), section, b"]"].concat());
			lines.len()..lines.len()
		});
		let line = [key, b"=", value].concat();
		let search_key = lowercase(key);
		if let Some(i) = lines[range.clone()]
			.iter()
			.position(|raw| setting(raw).is_some_and(|(name, _)| lowercase(name) == search_key))
		{
			lines[range.start + i] = line;
		} else {
			let at = lines[range.clone()]
				.iter()
				.rposition(|line| !trim(line).is_empty())
				.map_or(range.start, |i| range.start + i + 1);
			lines.insert(at, line);
		}
		let Some(path) = vfs.write_path(file, true) else {
			return false;
		};
		let written = File::create(&path).and_then(|f| {
			let mut out = BufWriter::new(f);
			for line in lines {
				out.write_all(&line)?;
				out.write_all(b"\r\n")?;
			}
			out.flush()
		});
		if written.is_err() {
			log(Level::Warn, format_args!("cannot write {}", path.display()));
			return false;
		}
		vfs.written(file);
		true
	}

	fn answer(&mut self, section: &[u8], key: &[u8], value: &[u8]) {
		self.answers
			.entry((lowercase(section), lowercase(key)))
			.or_insert_with(|| value.to_vec());
	}
}

pub fn get(file: &[u8], section: &[u8], key: &[u8]) -> Option<Vec<u8>> {
	INI.lock()
		.unwrap()
		.get(&mut VFS.lock().unwrap(), file, section, key)
}

pub fn set(file: &[u8], section: &[u8], key: &[u8], value: &[u8]) -> bool {
	crate::effect(c"ini::set");
	// Serialize read-modify-write with other INI operations.
	INI.lock()
		.unwrap()
		.set(&mut VFS.lock().unwrap(), file, section, key, value)
}

pub fn answer(section: &[u8], key: &[u8], value: &[u8]) {
	INI.lock().unwrap().answer(section, key, value);
}

#[cfg(test)]
mod tests {
	use super::*;
	use std::fs;

	#[test]
	fn preserves_guest_bytes_layout_and_overrides() {
		let root = tempfile::tempdir().unwrap();
		let overlay = tempfile::tempdir().unwrap();
		let mut vfs = Vfs::default();
		vfs.init(root.path().to_owned(), b"C:\\Civ3");
		vfs.set_overlay(overlay.path().to_owned());
		let source = b"; comment\n[\x8aave]\nInput = ' Andr\xe9 '\n   \n[Other]\nA=2";
		fs::write(root.path().join("game.ini"), source).unwrap();
		let mut ini = Ini::default();
		assert_eq!(
			ini.get(&mut vfs, b"Game.ini", b"\x9aAVE", b"input"),
			Some(b" Andr\xe9 ".to_vec())
		);
		assert!(ini.set(&mut vfs, b"game.ini", b"\x9aAVE", b"Output", b""));
		assert!(ini.set(&mut vfs, b"game.ini", b"\x9aave", b"INPUT", b"\"next\""));
		assert_eq!(fs::read(root.path().join("game.ini")).unwrap(), source);
		assert_eq!(
			fs::read(overlay.path().join("game.ini")).unwrap(),
			b"; comment\r\n[\x8aave]\r\nINPUT=\"next\"\r\nOutput=\r\n   \r\n[Other]\r\nA=2\r\n"
		);
		assert_eq!(
			ini.get(&mut vfs, b"game.ini", b"\x9aave", b"output"),
			Some(vec![])
		);
		ini.answer(b"\x9aave", b"input", b"override");
		ini.answer(b"\x8aAVE", b"INPUT", b"later");
		assert_eq!(
			ini.get(&mut vfs, b"other.ini", b"\x8aave", b"INPUT"),
			Some(b"override".to_vec())
		);
		assert!(ini.set(&mut vfs, b"new.ini", b"New", b"Key", b"Value"));
		assert_eq!(
			ini.get(&mut vfs, b"NEW.INI", b"new", b"key"),
			Some(b"Value".to_vec())
		);
	}
}
