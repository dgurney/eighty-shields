use crate::terrain::{ALL, BONUS, COORDINATES, GRID};
use std::{
	fs,
	io::{self, Write},
	path::PathBuf,
};
use tempfile::NamedTempFile;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Options {
	pub compress_new: bool,
	pub random_grass: bool,
	pub toolbar: bool,
	pub status: bool,
	pub minimap: bool,
	pub panel: bool,
	pub layers: u16,
}
impl Default for Options {
	fn default() -> Self {
		Self {
			compress_new: true,
			random_grass: true,
			toolbar: true,
			status: true,
			minimap: true,
			panel: true,
			layers: ALL,
		}
	}
}
impl Options {
	pub fn toggle(&mut self, bit: u16) {
		self.layers ^= bit;
		if bit == COORDINATES && self.layers & COORDINATES != 0 {
			self.layers |= GRID;
		}
		if bit == GRID && self.layers & GRID == 0 {
			self.layers &= !COORDINATES;
		}
	}
}
pub const RECENT_LIMIT: usize = 12;

#[derive(Default)]
pub struct Preferences {
	pub recent: Vec<PathBuf>,
	pub options: Options,
}
impl Preferences {
	fn file() -> Option<PathBuf> {
		Some(
			dirs::config_dir()?
				.join("eighty-shields")
				.join("editor.conf"),
		)
	}
	pub fn load() -> Self {
		Self::parse(
			&Self::file()
				.and_then(|path| fs::read_to_string(path).ok())
				.unwrap_or_default(),
		)
	}
	pub fn parse(text: &str) -> Self {
		let mut prefs = Self::default();
		let o = &mut prefs.options;
		for line in text.lines() {
			let Some((name, value)) = line.split_once('=') else {
				continue;
			};
			let on = value == "true";
			match name {
				"recent" if prefs.recent.len() < RECENT_LIMIT => prefs.recent.push(value.into()),
				"random_grass" => o.random_grass = on,
				"compress" => o.compress_new = on,
				"toolbar" => o.toolbar = on,
				"status" => o.status = on,
				"minimap" => o.minimap = on,
				"panel" => o.panel = on,
				"layers" => o.layers = value.parse::<u16>().unwrap_or(ALL) & (BONUS - 1),
				_ => {}
			}
		}
		prefs
	}
	pub fn remember(&mut self, path: PathBuf) {
		self.recent.retain(|p| p != &path);
		self.recent.insert(0, path);
		self.recent.truncate(RECENT_LIMIT);
		if let Err(error) = self.save() {
			eprintln!("Could not save scenario editor preferences: {error}");
		}
	}
	pub fn write(&self, mut file: impl Write) -> io::Result<()> {
		let o = self.options;
		writeln!(file, "compress={}", o.compress_new)?;
		writeln!(file, "random_grass={}", o.random_grass)?;
		writeln!(file, "toolbar={}", o.toolbar)?;
		writeln!(file, "status={}", o.status)?;
		writeln!(file, "panel={}", o.panel)?;
		writeln!(file, "minimap={}", o.minimap)?;
		writeln!(file, "layers={}", o.layers)?;
		for path in &self.recent {
			if let Some(path) = path.to_str().filter(|s| !s.contains(['\n', '\r'])) {
				writeln!(file, "recent={path}")?;
			}
		}
		Ok(())
	}
	pub fn save(&self) -> io::Result<()> {
		let Some(path) = Self::file() else {
			return Ok(());
		};
		let folder = path.parent().unwrap();
		fs::create_dir_all(folder)?;
		let mut file = NamedTempFile::new_in(folder)?;
		self.write(&mut file)?;
		file.persist(path)?;
		Ok(())
	}
}
