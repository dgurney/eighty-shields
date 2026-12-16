//! Missing scenario assets never prevent saving a work in progress.
use super::{
	Art, Gallery, ScenarioView, Tag, cp1252, number, pedia_key, race_head, record_name, string,
	with_scenario,
};
use crate::{forms::Preview, roster};
use anyhow::Result;
use civ3_engine::flc::{FlcChunk, FlcHeader};
use civ3_game::biq::building::Building;
use std::path::Path;

fn valid_animation(bytes: &[u8]) -> bool {
	let header = FlcHeader::read(bytes);
	if header.magic != FlcHeader::FLC_MAGIC
		|| header.depth != 8
		|| header.frames == 0
		|| header.width == 0
		|| header.height == 0
		|| (header.creator == FlcHeader::CIV3_CREATOR && header.frames_per_direction == 0)
	{
		return false;
	}
	let mut pos = header.oframe1;
	for _ in 0..header.frames {
		let Some(frame) = FlcChunk::read(bytes, pos) else {
			return false;
		};
		if frame.r#type != FlcChunk::FRAME
			|| frame.size < FlcChunk::FRAME_HEADER
			|| frame.size as usize > bytes.len() - pos as usize
		{
			return false;
		}
		pos += frame.size;
	}
	true
}

pub(super) fn animation_problem(art: &mut Art<'_>, path: &str) -> Option<String> {
	if path.is_empty() {
		return Some("Choose a leader animation.".into());
	}
	match super::art::file(&mut art.cx, &cp1252::from_utf8(path.as_bytes())) {
		Some(data) if valid_animation(&data) => None,
		Some(_) => Some(format!("Cannot read {path}")),
		None => Some(format!("Cannot find {path}")),
	}
}

pub struct Finding {
	pub tag: Tag,
	pub id: usize,
	pub name: String,
	pub field: Preview,
	pub message: String,
}

fn picture_problem(art: &mut Art<'_>, path: Option<&str>, code: &str) -> Option<String> {
	let Some(path) = path else {
		return Some(format!("No picture listed for {code}."));
	};
	let bytes = cp1252::from_utf8(path.as_bytes());
	match super::art::file(&mut art.cx, &bytes) {
		None => Some(format!("Cannot find {path}")),
		Some(data) if super::art::decode(&data).is_err() => Some(format!("Cannot read {path}")),
		_ => None,
	}
}

impl ScenarioView {
	pub fn check_assets(&mut self, root: &Path) -> Result<Vec<Finding>> {
		let data = self.document.data();
		let catalog = self.catalog();
		let (gallery, findings) = with_scenario(root, data, self.document.path(), |cx, _, _| {
			let mut art = Art::new(cx);
			let mut check = Check {
				gallery: Gallery::read(&mut art, data),
				art,
				eras: catalog
					.source(b"ERAS")
					.rows(b"ERAS")
					.iter()
					.enumerate()
					.map(|(i, row)| (record_name(b"ERAS", i, row), string(row, 64, 32)))
					.collect(),
				expanded: data.has(b"XCIV"),
				findings: Vec::new(),
			};
			for tag in [b"RACE", b"PRTO", b"BLDG", b"TECH", b"GOOD"] {
				for (id, row) in catalog.source(tag).rows(tag).iter().enumerate() {
					if tag == b"RACE" && id == 0 || tag == b"PRTO" && number(row, 156) >= 0 {
						continue;
					}
					check.record(tag, id, row);
				}
			}
			Ok((check.gallery, check.findings))
		})?;
		self.gallery = gallery.into();
		Ok(findings)
	}
}

struct Check<'a> {
	art: Art<'a>,
	gallery: Gallery,
	eras: Vec<(String, String)>,
	expanded: bool,
	findings: Vec<Finding>,
}

impl Check<'_> {
	fn record(&mut self, tag: Tag, id: usize, row: &[u8]) {
		let mut report = |field, message| {
			self.findings.push(Finding {
				tag,
				id,
				name: record_name(tag, id, row),
				field,
				message,
			})
		};
		if matches!(tag, b"PRTO" | b"GOOD") {
			let icon = number(row, if tag == b"PRTO" { 88 } else { 68 });
			if self.gallery.icon(tag, icon).is_none() {
				report(
					Preview::Icon(tag),
					format!("Icon {icon} is outside the available sheet. Choose another icon."),
				);
			}
		}
		if tag == b"RACE" {
			let at = race_head(row) + 208;
			for i in 0..8 {
				let path = string(row, at + i * 260, 260);
				let Some(problem) = animation_problem(&mut self.art, &path) else {
					continue;
				};
				let era = &self.eras[i % 4].0;
				let direction = if i < 4 { "forward" } else { "reverse" };
				report(
					Preview::Animation(i),
					format!("{era} · {direction} · {problem}"),
				);
			}
		}
		let key = pedia_key(tag, row);
		if key.is_empty() {
			// A hidden prerequisite can deliberately have no Civilopedia entry.
			if tag == b"TECH" && number(row, 68) < 0 {
				return;
			}
			report(
				Preview::Pedia,
				"Choose a Civilopedia entry for this artwork.".into(),
			);
			return;
		}
		let embedded = |prefix, line| {
			if self.expanded && !self.gallery.installed(&format!("{prefix}{key}")) {
				Preview::Embedded(prefix, line)
			} else {
				Preview::Pedia
			}
		};
		if tag == b"PRTO" {
			super::unit::check(
				&mut self.art,
				&self.gallery,
				&key,
				&self.eras,
				embedded("ANIMNAME_", 0),
				&mut report,
			);
		}
		if tag == b"BLDG" && self.gallery.pedia(&key).is_none() {
			report(Preview::Pedia, format!("No city screen icon for {key}."));
		}
		let mut picture = |label: &str, code: &str, line, field| {
			if let Some(problem) =
				picture_problem(&mut self.art, self.gallery.file(code, line), code)
			{
				report(field, format!("{label} · {problem}"));
			}
		};
		let images: &[(&str, &str, usize)] = match tag {
			b"RACE" => roster::PORTRAITS,
			b"PRTO" | b"GOOD" => &roster::UNIT_ART[1..],
			b"BLDG" => {
				let code = format!("ICON_{key}");
				let count = match self.gallery.file(&code, 0) {
					Some("SINGLE") => 1,
					Some("ERA") => self.eras.len(),
					Some("CULTURE") => 5,
					Some(kind) => {
						report(
							Preview::Pedia,
							format!("Unknown icon type {kind} for {key}."),
						);
						return;
					}
					None => 0,
				};
				let first = 1 + usize::from(
					self.gallery
						.file(&code, 1)
						.is_some_and(|s| s.as_bytes()[0].is_ascii_digit()),
				);
				for i in 0..2 * count {
					let size = if i < count { "Large" } else { "Small" };
					picture(
						&format!("{size} building icon {}", 1 + i % count),
						&code,
						first + i,
						Preview::Pedia,
					);
				}
				if number(row, 236) as u32 & (Building::WONDER | Building::SMALL_WONDER) != 0 {
					picture(
						"Wonder splash",
						&format!("WON_SPLASH_{key}"),
						0,
						Preview::Pedia,
					);
				}
				return;
			}
			b"TECH" => {
				picture("Small advance icon", &key, 0, Preview::Pedia);
				picture(
					"Large advance icon",
					&format!("{key}_LARGE"),
					0,
					Preview::Pedia,
				);
				return;
			}
			_ => unreachable!(),
		};
		for &(label, prefix, line) in images {
			let code = format!("{prefix}{key}");
			let field = if tag == b"GOOD" {
				Preview::Pedia
			} else {
				embedded(prefix, line)
			};
			picture(label, &code, line, field);
		}
	}
}
