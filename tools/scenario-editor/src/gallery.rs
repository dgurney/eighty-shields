//! Resolve paths while the game has the scenario's search folders mounted.
//! Read individual portraits only when they are needed for a choice.
pub mod check;
mod unit;
use crate::{
	art::{self, Art, Picture, picture},
	biq::{Biq, Tag, number},
	catalog::{Catalog, race_head, record_name, string},
	forms::Preview,
	world::{ScenarioView, with_scenario},
};
use civ3_game::scenario::Scenario;
use civ3_io::{cp1252, vfs};
use image::RgbaImage;
use std::{
	cell::OnceCell,
	collections::{HashMap, HashSet},
	fs,
	path::{Path, PathBuf},
};

struct Portrait {
	path: PathBuf,
	image: OnceCell<Option<Picture>>,
}
impl Portrait {
	fn read(&self) -> Option<Picture> {
		self.image
			.get_or_init(|| {
				let bytes = fs::read(&self.path).ok()?;
				Some(picture(art::decode(&bytes).ok()?))
			})
			.clone()
	}
}

#[derive(Default)]
pub struct Gallery {
	pub colors: Vec<u32>,
	units: Vec<Picture>,
	goods: Vec<Picture>,
	buildings: HashMap<String, Picture>,
	portraits: HashMap<String, Portrait>,
	files: HashMap<String, Vec<String>>,
	installed: HashSet<String>,
}

fn icons(sheet: &RgbaImage, stride: u32) -> Vec<Picture> {
	let cols = sheet.width() / stride;
	let count = cols * (sheet.height() / stride);
	(0..count)
		.map(|id| {
			let x = id % cols * stride + 1;
			let y = id / cols * stride + 1;
			picture(image::imageops::crop_imm(sheet, x, y, stride - 1, stride - 1).to_image())
		})
		.collect()
}

impl Gallery {
	fn load(root: &Path, data: &Biq, path: &Path) -> anyhow::Result<Self> {
		with_scenario(root, data, path, |cx, _, _| {
			Ok(Self::read(&mut Art::new(cx), data))
		})
	}
	fn read(art: &mut Art<'_>, data: &Biq) -> Self {
		let mut gallery = Self {
			colors: art.colors(),
			units: art
				.sheet(r"Art\Units\units_32.pcx")
				.map(|s| icons(s, 33))
				.unwrap_or_default(),
			goods: art
				.sheet(r"Art\resources.pcx")
				.map(|s| icons(s, 50))
				.unwrap_or_default(),
			..Self::default()
		};
		let text = art::file(&mut art.cx, br"Text\PediaIcons.txt").unwrap_or_default();
		let mut blocks = HashMap::<Vec<u8>, Vec<&[u8]>>::new();
		let extra = data.has(b"XCIV").then(|| crate::roster::icon_text(data));
		for (i, source) in std::iter::once(&text[..]).chain(extra).enumerate() {
			let mut block = None;
			for line in source.split(|&c| c == b'\n').map(<[u8]>::trim_ascii) {
				if let Some(key) = line.strip_prefix(b"#") {
					if i == 0 {
						gallery
							.installed
							.insert(cp1252::to_utf8(&key.to_ascii_uppercase()));
					}
					block = match blocks.entry(key.to_ascii_uppercase()) {
						std::collections::hash_map::Entry::Vacant(slot) => {
							Some(slot.insert(Vec::new()))
						}
						_ => None,
					};
				} else if let Some(lines) = &mut block {
					lines.push(line);
				}
			}
		}
		for (key, lines) in blocks {
			gallery.files.insert(
				cp1252::to_utf8(&key),
				lines.iter().map(|s| cp1252::to_utf8(s)).collect(),
			);
			if let Some(entry) = key.strip_prefix(b"ICON_BLDG_") {
				let key = format!("BLDG_{}", cp1252::to_utf8(entry));
				// Without a sprite row the first picture follows the type
				// directly and the game uses the building's own index.
				let Some(row) = lines.get(1).and_then(|line| {
					if line.first().is_some_and(u8::is_ascii_digit) {
						std::str::from_utf8(line).ok()?.parse::<u32>().ok()
					} else {
						art.cx
							.gs
							.scenario
							.buildings
							.as_ref()?
							.iter()
							.position(|b| b.civilopedia.view().eq_ignore_ascii_case(key.as_bytes()))
							.map(|i| i as u32)
					}
				}) else {
					continue;
				};
				let Ok(sheet) = art.sheet(r"Art\city screen\buildings-small.pcx") else {
					continue;
				};
				if sheet.width() >= 65 && row + 1 < sheet.height() / 33 {
					gallery.buildings.insert(
						key,
						picture(
							image::imageops::crop_imm(sheet, 33, (row + 1) * 33, 32, 32).to_image(),
						),
					);
				}
			} else {
				let (name, line) = if key.starts_with(b"TECH_") && !key.ends_with(b"_LARGE") {
					(&key[..], 0)
				} else if [b"ICON_RACE_", b"ICON_PRTO_", b"ICON_GOOD_"]
					.iter()
					.any(|prefix| key.starts_with(*prefix))
				{
					(&key[5..], 1)
				} else {
					continue;
				};
				if let Some(path) = lines.get(line)
					&& path.to_ascii_lowercase().ends_with(b".pcx")
					&& let Some(path) = vfs::resolve(Scenario::resolve(&mut art.cx, path, false))
				{
					gallery.portraits.insert(
						cp1252::to_utf8(name),
						Portrait {
							path,
							image: OnceCell::new(),
						},
					);
				}
			}
		}
		gallery
	}
	pub fn for_data(root: &Path, data: &Biq, path: &Path) -> Self {
		Self::load(root, data, path).unwrap_or_else(|e| {
			eprintln!("Could not open scenario artwork: {e:#}");
			Self::default()
		})
	}
	pub fn icons(&self, tag: Tag) -> &[Picture] {
		match tag {
			b"PRTO" => &self.units,
			b"GOOD" => &self.goods,
			_ => &[],
		}
	}
	pub fn icon(&self, tag: Tag, id: i32) -> Option<Picture> {
		self.icons(tag).get(id as usize).cloned()
	}
	pub fn pedia(&self, key: &str) -> Option<Picture> {
		let key = key.trim().to_ascii_uppercase();
		self.buildings
			.get(&key)
			.cloned()
			.or_else(|| self.portraits.get(&key)?.read())
	}
	pub fn record(&self, catalog: &Catalog<'_>, tag: Tag, id: i32) -> Option<Picture> {
		let row = catalog.source(tag).rows(tag).get(id as usize)?;
		let offset = match tag {
			b"PRTO" => return self.icon(tag, number(row, 88)),
			b"GOOD" => return self.icon(tag, number(row, 68)),
			b"BLDG" => 96,
			b"TECH" => 32,
			b"RACE" => crate::catalog::race_head(row) + 56,
			_ => return None,
		};
		self.pedia(&string(row, offset, 32))
	}
	pub fn labels(&self, catalog: &Catalog<'_>, tag: Tag) -> crate::catalog::Choices {
		let mut names: Vec<Vec<String>> = vec![Vec::new(); self.icons(tag).len()];
		for (i, row) in catalog.source(tag).rows(tag).iter().enumerate() {
			if tag == b"PRTO" && number(row, 156) >= 0 {
				continue;
			}
			if let Some(labels) =
				names.get_mut(number(row, if tag == b"PRTO" { 88 } else { 68 }) as usize)
			{
				labels.push(record_name(tag, i, row));
			}
		}
		names
			.into_iter()
			.enumerate()
			.map(|(i, labels)| {
				(
					i as i32,
					if labels.is_empty() {
						format!("Icon {i}")
					} else {
						format!("{i} · {}", labels.join(", "))
					},
				)
			})
			.collect()
	}
}
impl ScenarioView {
	pub fn gallery(&self, root: &Path) -> &Gallery {
		self.gallery
			.get_or_init(|| Gallery::for_data(root, self.document.data(), self.document.path()))
	}
}

pub struct Suggestion {
	pub label: String,
	pub value: String,
	pub picture: String,
}

fn pedia_key(tag: Tag, row: &[u8]) -> String {
	let offset = match tag {
		b"RACE" => race_head(row) + 56,
		b"PRTO" => 36,
		b"GOOD" => 24,
		b"TECH" => 32,
		b"BLDG" => 96,
		_ => unreachable!(),
	};
	string(row, offset, 32)
}

impl Gallery {
	pub fn installed(&self, key: &str) -> bool {
		self.installed.contains(&key.to_ascii_uppercase())
	}
	pub fn file(&self, key: &str, line: usize) -> Option<&str> {
		self.files
			.get(&key.to_ascii_uppercase())?
			.get(line)
			.map(String::as_str)
			.filter(|s| !s.is_empty())
	}
	pub fn picture_for_file(&self, path: &str) -> Option<Picture> {
		let prefix = "ICON_";
		let key = self.files.iter().find_map(|(key, lines)| {
			let name = key.strip_prefix(prefix)?;
			lines
				.get(1)
				.is_some_and(|s| s.eq_ignore_ascii_case(path))
				.then_some(name)
		})?;
		self.pedia(key)
	}
	pub fn files_for(&self, catalog: &Catalog<'_>, tag: Tag, preview: Preview) -> Vec<Suggestion> {
		let mut seen = HashSet::new();
		let mut items = Vec::new();
		for data in [catalog.source(tag), catalog.defaults] {
			for (id, row) in data.rows(tag).iter().enumerate() {
				if tag == b"PRTO" && number(row, 156) >= 0 {
					continue;
				}
				let picture = pedia_key(tag, row);
				let value = match preview {
					Preview::Pedia => picture.clone(),
					Preview::Animation(slot) => string(row, race_head(row) + 208 + 260 * slot, 260),
					Preview::Embedded(prefix, line) => {
						let key = format!("{prefix}{picture}").to_ascii_uppercase();
						let Some(value) = self.files.get(&key).and_then(|v| v.get(line)) else {
							continue;
						};
						value.clone()
					}
					_ => unreachable!(),
				};
				if value.is_empty() || !seen.insert(value.to_ascii_lowercase()) {
					continue;
				}
				let name = record_name(tag, id, row);
				let label = if tag == b"RACE" {
					let leader = string(row, race_head(row), 32);
					format!("{name} · {leader} · {value}")
				} else {
					format!("{name} · {value}")
				};
				items.push(Suggestion {
					label,
					value,
					picture,
				});
			}
		}
		items
	}
}
