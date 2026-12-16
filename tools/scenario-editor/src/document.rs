use crate::biq::{Biq, CityId, CityProperties, compress};
use anyhow::{Context, Result, ensure};
use std::{
	fs,
	io::Write,
	path::{Path, PathBuf},
};
use tempfile::NamedTempFile;

pub fn is_biq(path: &Path) -> bool {
	path.extension()
		.is_some_and(|ext| ext.eq_ignore_ascii_case("biq"))
}
pub fn supported(path: &Path) -> bool {
	is_biq(path)
		|| path
			.extension()
			.is_some_and(|ext| ext.eq_ignore_ascii_case("bic") || ext.eq_ignore_ascii_case("bix"))
}

pub struct Document {
	path: PathBuf,
	data: Biq,
	saved_file: Vec<u8>,
	saved_expanded: bool,
	history: Vec<Biq>,
	cursor: usize,
	saved: Option<usize>,
}
impl Document {
	pub fn new(data: Biq) -> Self {
		Self {
			data,
			path: "Untitled.biq".into(),
			saved_file: Vec::new(),
			saved_expanded: false,
			history: Vec::new(),
			cursor: 0,
			saved: Some(0),
		}
	}
	pub fn set_preview_path(&mut self, path: &Path) {
		self.path = path.to_owned();
	}
	pub fn history_position(&self) -> usize {
		self.cursor
	}
	pub fn history_state(&self, position: usize) -> &Biq {
		// The current revision lives in data, so later revisions are one
		// slot earlier in the history vector.
		match position.cmp(&self.cursor) {
			std::cmp::Ordering::Less => &self.history[position],
			std::cmp::Ordering::Equal => &self.data,
			std::cmp::Ordering::Greater => &self.history[position - 1],
		}
	}
	pub fn untitled(&self) -> bool {
		self.saved_file.is_empty()
	}

	pub fn read_source(root: &Path, path: &Path) -> Result<Self> {
		let mut doc =
			Self::open(path).with_context(|| format!("Cannot open {}", path.display()))?;
		let version = doc
			.data
			.rows(b"VER#")
			.first()
			.context("Missing scenario version.")?;
		if crate::biq::number(version, 8) < 12 {
			let data =
				std::panic::catch_unwind(|| crate::legacy::convert(root, &doc.data, &doc.path))
					.map_err(|_| {
					anyhow::anyhow!("Could not convert this scenario to Conquests format.")
				})??;
			let path = doc.path.with_extension("biq");
			doc = Self::new(data);
			doc.path = path;
		}
		Ok(doc)
	}
	pub fn format_changed(&self) -> bool {
		!self.untitled() && self.saved_expanded != self.data.extended_format()
	}
	pub fn save_name(&self) -> String {
		if self.untitled() {
			self.path
				.file_name()
				.unwrap_or_default()
				.to_string_lossy()
				.into_owned()
		} else {
			format!(
				"{} - {}.biq",
				self.path.file_stem().unwrap_or_default().to_string_lossy(),
				if !self.format_changed() {
					"Copy"
				} else if self.saved_expanded {
					"Conquests"
				} else {
					"Expanded"
				}
			)
		}
	}

	pub fn open(path: &Path) -> Result<Self> {
		let path = path.canonicalize()?;
		ensure!(
			supported(&path),
			"Choose a Civilization III scenario (.biq, .bix, or .bic)."
		);
		let saved_file = fs::read(&path)?;
		let data = Biq::read(&saved_file)?;
		Ok(Self {
			path,
			saved_expanded: data.extended_format(),
			data,
			saved_file,
			history: Vec::new(),
			cursor: 0,
			saved: Some(0),
		})
	}
	pub fn path(&self) -> &Path {
		&self.path
	}
	pub fn data(&self) -> &Biq {
		&self.data
	}
	pub fn city_label(&self, city: CityId) -> String {
		let name = self.data.name(city);
		if name.automatic() {
			return "Automatic name".into();
		}
		let text = name.text();
		if text.is_empty() {
			"Unnamed city".into()
		} else {
			text
		}
	}
	pub fn edit_cities(&mut self, cities: impl IntoIterator<Item = (CityId, CityProperties)>) {
		let mut draft = self.data.clone();
		for (city, properties) in cities {
			*draft.edit(b"CITY", city.0) = properties.encode(self.data.record(city));
		}
		crate::layout::refresh_territory(&self.data, &mut draft);
		self.commit(draft);
	}
	pub fn commit(&mut self, draft: Biq) {
		if draft == self.data {
			return;
		}
		if self.saved.is_some_and(|s| s > self.cursor) {
			self.saved = None;
		}
		self.history.truncate(self.cursor);
		self.history.push(std::mem::replace(&mut self.data, draft));
		self.cursor += 1;
	}
	pub fn dirty(&self) -> bool {
		self.saved != Some(self.cursor)
	}
	pub fn can_undo(&self) -> bool {
		self.cursor > 0
	}
	pub fn can_redo(&self) -> bool {
		self.cursor < self.history.len()
	}
	pub fn undo(&mut self) {
		if self.can_undo() {
			self.cursor -= 1;
			std::mem::swap(&mut self.data, &mut self.history[self.cursor]);
		}
	}
	pub fn redo(&mut self) {
		if self.can_redo() {
			std::mem::swap(&mut self.data, &mut self.history[self.cursor]);
			self.cursor += 1;
		}
	}
	pub fn destination(&self, requested: &Path) -> Result<PathBuf> {
		ensure!(is_biq(requested), "Use a .biq file name.");
		// Check symlinks to both existing files and new files' parents.
		let path = if requested.try_exists()? || requested.is_symlink() {
			requested.canonicalize()?
		} else {
			let path = std::path::absolute(requested)?;
			path.parent()
				.context("Missing scenario folder")?
				.canonicalize()?
				.join(path.file_name().context("Missing scenario name")?)
		};
		ensure!(
			self.untitled() || requested != self.path || path == self.path,
			"The location of this scenario changed on disk. Save a copy under another name."
		);
		ensure!(is_biq(&path), "Choose a .biq destination.");
		// Changing a bundled scenario would invalidate the application's signature.
		ensure!(
			!crate::inside_bundle(&path),
			"Save a copy outside the Scenario Editor app."
		);
		Ok(path)
	}
	pub fn save_to(&mut self, path: PathBuf) -> Result<()> {
		let mut file = NamedTempFile::new_in(path.parent().context("Missing scenario folder")?)?;
		let bytes = if !self.untitled() && !self.dirty() {
			self.saved_file.clone()
		} else if !self.data.compressed {
			self.data.bytes()
		} else {
			compress(&self.data.bytes())?
		};
		file.write_all(&bytes)?;
		if path == self.path && !self.untitled() {
			ensure!(
				fs::read(&path)? == self.saved_file,
				"This scenario changed on disk. Save a copy under another name."
			);
		}
		if let Ok(metadata) = path.metadata() {
			file.as_file().set_permissions(metadata.permissions())?;
		}
		file.as_file().sync_all()?;
		file.persist(&path)?;
		self.path = path;
		self.saved_file = bytes;
		self.saved_expanded = self.data.extended_format();
		self.saved = Some(self.cursor);
		Ok(())
	}
}
