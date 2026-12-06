//! What every class of the Civilopedia's entries uses (their texts'
//! reading, their links' order and drawing, the letter they are listed
//! under), and the classes of the concepts and civilizations and of the
//! invalid entry.

use civ3_base::crt::strings::{same_ignoring_case, to_upper};
use civ3_base::literals::source::str_civilopedia_file;
use civ3_engine::files::TextReader;
use civ3_engine::pcx::Surface;

use crate::civilopedia::{
	CivilopediaAllowed, CivilopediaEntry, CivilopediaRecordEntry, Entry, RecordAt,
};
use crate::civilopedia_page::{
	self as page, Page, draw_file, draw_file_sized, entry, entry_mut, form_surface, free_entry,
	small_ground, window_surface,
};
use crate::engine::form::Form;
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::source_literals::{str_concepts_large, str_concepts_small};
use crate::state::UiCx;

use civ3_engine::regions::WindowId;

// The title's green and the small pictures' red.
const green: u32 = 0x80004000;
const red: u32 = 0x80007c00;

impl CivilopediaEntry {
	/// An entry's name and its small picture's path (0x004cd720, 0x004cd730).
	pub fn get_name(&self) -> &[u8] {
		self.name.view()
	}
	pub fn get_small_picture(&self) -> &[u8] {
		self.small_picture.view()
	}

	/// `text` copied into one of the entry's four texts, cut to it. The
	/// original's strcpy runs a text of 0x40 bytes or more on into the
	/// texts after it and the entry's numbers, and from 0x110 bytes into
	/// its pointers; the callers then cut each at 0x3f, as the original
	/// does.
	pub fn copy_text(field: &mut civ3_base::FixedString<0x40>, text: &[u8]) {
		field.assign_truncated(text);
	}

	/// The fields the Civilopedia's reading sets as it makes an entry inline:
	/// no texts nor links, of `kind`; then its name and key, each copied and
	/// cut to its field.
	fn fill(&mut self, kind: i32, name: &[u8], key: &[u8]) {
		self.allowed = None;
		self.allowed_count = 0;
		self.lines = None;
		self.more_lines = None;
		self.kind = kind;
		self.more_count = -1;
		self.line_count = -1;
		for (field, value) in [(&mut self.name, name), (&mut self.key, key)] {
			CivilopediaEntry::copy_text(field, value);
			field.chars[0x3f] = 0;
		}
	}

	/// A concept's entry (vtable civilopedia_concept_vtable), as the
	/// Civilopedia's reading makes it inline: no texts nor links, its name
	/// and key copied whole and cut to their fields, no record, set last.
	pub fn concept(name: &[u8], key: &[u8]) -> Entry {
		let mut e = CivilopediaEntry {
			vtable: civ3_base::vtable!(civilopedia_concept_vtable),
			..CivilopediaEntry::default()
		};
		e.fill(CivilopediaEntry::concept_kind, name, key);
		e.record = -1;
		Entry::CivilopediaConcept(e)
	}

	/// A civilization's, of the concepts' class: its RACE record, set first.
	pub fn civilization_entry(civilization: i32, name: &[u8], key: &[u8]) -> Entry {
		let mut e = CivilopediaEntry {
			vtable: civ3_base::vtable!(civilopedia_concept_vtable),
			..CivilopediaEntry::default()
		};
		e.record = civilization;
		e.fill(CivilopediaEntry::civilization, name, key);
		Entry::CivilopediaConcept(e)
	}

	/// The entry of what has no text (vtable civilopedia_invalid_vtable),
	/// made inline as a concept's is, of its own kind.
	pub fn invalid_entry(name: &[u8], key: &[u8]) -> Entry {
		let mut e = CivilopediaEntry {
			vtable: civ3_base::vtable!(civilopedia_invalid_vtable),
			..CivilopediaEntry::default()
		};
		e.fill(CivilopediaEntry::invalid, name, key);
		Entry::CivilopediaInvalid(e)
	}
}

impl CivilopediaRecordEntry {
	/// A tech's, unit type's or government's, as the Civilopedia's reading
	/// makes it inline: no texts nor links, of `kind`, its name and key
	/// copied whole and cut to their fields, then record `record` at `at`.
	pub fn new(vtable: civ3_base::Vtable, kind: i32, record: i32, name: &[u8], key: &[u8]) -> Self {
		let mut entry = CivilopediaEntry {
			vtable,
			..CivilopediaEntry::default()
		};
		entry.fill(kind, name, key);
		entry.record = record;
		CivilopediaRecordEntry {
			entry,
			record_at: RecordAt::Scenario(record),
		}
	}
}

/// A byte of a text without its NUL, the NUL past its end.
fn byte(text: &[u8], i: usize) -> u8 {
	text.get(i).copied().unwrap_or(0)
}

/// The paragraphs of the section `key` of the text file `path`, or of
/// Text\Civilopedia.txt where that file has it not (0x004cd740), read
/// through `reader`: its lines up to an empty one or one of '#', but the
/// first where `skip_first` (a concept's name). A line of '^' starts a
/// paragraph, without the '^'; the lines after it are joined to it, a space
/// between. Its lines, none where the section is missing or empty, and
/// their count, which it sets only where they are some. A read past the
/// file's end is an empty line, where the original takes the length of
/// read_line's null.
pub fn civilopedia_entry_read_text(
	cx: &mut UiCx<'_>,
	path: &[u8],
	key: &[u8],
	reader: &mut TextReader,
	skip_first: bool,
) -> (Option<Vec<Vec<u8>>>, Option<i32>) {
	let mut failed = reader.open(cx.es, Some(path), Some(key));
	if failed && !same_ignoring_case(path, str_civilopedia_file.get()) {
		failed = reader.open(cx.es, Some(str_civilopedia_file.get()), Some(key));
	}
	if failed {
		return (None, None);
	}
	// The lines, a list.
	let mut read = Vec::new();
	loop {
		let line = reader.read_line().map(<[u8]>::to_vec).unwrap_or_default();
		if line.is_empty() || line[0] == b'#' {
			break;
		}
		read.push(line);
	}
	let mut first = 0;
	if skip_first {
		if read.is_empty() {
			return (None, None);
		}
		first = 1;
	}
	if read.len() == first {
		return (None, None);
	}
	// Each paragraph's lines joined into its first.
	let mut paragraphs = Vec::new();
	let mut at = first;
	while at < read.len() {
		let mut text = read[at].clone();
		if byte(&text, 0) == b'^' {
			text.remove(0);
		}
		at += 1;
		while at < read.len() && byte(&read[at], 0) != b'^' {
			text.push(b' ');
			text.extend_from_slice(&read[at]);
			at += 1;
		}
		paragraphs.push(text);
	}
	let count = paragraphs.len() as i32;
	(Some(paragraphs), Some(count))
}

/// The letter a name is listed under: its first in upper case, past a
/// leading "THE " (in any case).
pub fn civilopedia_first_letter(name: &[u8]) -> i8 {
	let upper = |i: usize| to_upper(u32::from(byte(name, i)));
	let mut at = 0;
	while at < 4 && upper(at) == u32::from(b"THE "[at]) {
		at += 1;
	}
	upper(if at == 4 { 4 } else { 0 }) as i8
}

impl CivilopediaEntry {
	/// An entry's links put in the order its page shows them, by the linked
	/// entries' kinds (0x004cda00): the techs, governments, small wonders,
	/// great wonders, improvements, units, resources and worker jobs, each
	/// kind's last first; those of other kinds are dropped.
	pub fn sort_allowed(cx: &mut UiCx<'_>, place: i32) {
		const techs: usize = 0;
		const governments: usize = 1;
		const small_wonders: usize = 2;
		const great_wonders: usize = 3;
		const improvements: usize = 4;
		const units: usize = 5;
		const resources: usize = 6;
		const worker_jobs: usize = 7;
		const groups: usize = 8;
		let Some(mut chain) = entry_mut(cx, place).allowed.take() else {
			return;
		};
		// The links in their order; each kind's are put before those found
		// earlier, and its first found is the one the next kind follows.
		let mut grouped: [Vec<Box<CivilopediaAllowed>>; groups] = Default::default();
		loop {
			let next = chain.next.take();
			let group = match entry(cx, chain.entry).kind {
				CivilopediaEntry::bonus_resource
				| CivilopediaEntry::luxury_resource
				| CivilopediaEntry::strategic_resource => Some(resources),
				CivilopediaEntry::government => Some(governments),
				CivilopediaEntry::improvement => Some(improvements),
				CivilopediaEntry::tech => Some(techs),
				CivilopediaEntry::worker_job => Some(worker_jobs),
				CivilopediaEntry::unit => Some(units),
				CivilopediaEntry::great_wonder => Some(great_wonders),
				CivilopediaEntry::small_wonder => Some(small_wonders),
				_ => None,
			};
			if let Some(group) = group {
				grouped[group].push(chain);
			}
			match next {
				Some(node) => chain = node,
				None => break,
			}
		}
		let mut list: Option<Box<CivilopediaAllowed>> = None;
		for group in grouped.into_iter().rev() {
			for mut node in group {
				node.next = list.take();
				list = Some(node);
			}
		}
		entry_mut(cx, place).allowed = list;
	}

	/// An entry as another's page shows it (0x004cdc00): its small picture
	/// at (x, y) of the form, and its name in the form's small font by
	/// `style`: to the picture's right (1, 2), right-aligned under it (3),
	/// left-aligned (4), wrapped in 0x5a pixels (5), centred in them (6), or
	/// centred under it; styles 3, 4 and 6 cut a name too wide and end it
	/// with "...".
	pub fn draw_link(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32, style: i32) {
		let form = page::pedia(cx);
		let surface = form_surface(cx);
		let own = entry(cx, place).name.view().to_vec();
		let mut name = own.clone();
		let width =
			|cx: &mut UiCx<'_>, text: &[u8]| Surface::text_width(cx, surface, Some(text)) as i32;
		// The name in temp_str, cut a byte more each time and "..." after
		// it, until it is no wider than `room`.
		let cut = |cx: &mut UiCx<'_>, room: i32| -> Vec<u8> {
			let mut end = own.len().saturating_sub(1);
			loop {
				cx.es.temp_str.assign(&own);
				cx.es.temp_str.chars[end] = 0;
				end = end.saturating_sub(1);
				cx.es.temp_str.append(b"...");
				let text = cx.es.temp_str.view().to_vec();
				if width(cx, &text) <= room {
					return text;
				}
			}
		};
		Entry::draw_icon(cx, place, x, y, form);
		let font = Page::new(cx).font(cx, 2);
		{
			let es = &*cx.es;
			cx.ui
				.windows
				.part_mut::<Form>(form)
				.surface
				.set_font(es, font, None, None, None);
		}
		match style {
			1 | 2 => {
				let default = cx.ui.windows.part::<Form>(form).surface.fonts[0]
					.expect("a surface has its default font");
				let font_ref = font.expect("the Civilopedia's fonts, which it opens with");
				let spare = 0x21
					- cx.es.fonts[default].baseline_height
					- cx.es.fonts[font_ref].baseline_height;
				Surface::draw_text_at(
					cx,
					surface,
					font,
					&name,
					(x + 0x25) as u32,
					(spare / 2 + y) as u32,
					name.len() as i32,
				);
			}
			3 => {
				if width(cx, &name) > 0x82 {
					name = cut(cx, 0x82);
				}
				Surface::draw_text_right(
					cx,
					surface,
					&name,
					(x + 0x24) as u32,
					(y + 0x26) as u32,
					name.len() as i32,
				);
			}
			4 => {
				if width(cx, &name) >= 0x82 {
					name = cut(cx, 0x82);
				}
				Surface::draw_text(
					cx,
					surface,
					&name,
					x as u32,
					(y + 0x26) as u32,
					name.len() as i32,
				);
			}
			5 => {
				Surface::draw_text_fit(cx, surface, Some(&name), x - 0x2e, y + 0x26, 0x5a);
			}
			6 => {
				if width(cx, &name) >= 0x5a {
					name = cut(cx, 0x5a);
				}
				Surface::draw_text_centered(
					cx,
					surface,
					&name,
					(x - 0x1a) as u32,
					(y + 0x26) as u32,
					0x5a,
					name.len() as i32,
				);
			}
			_ => {
				let w = width(cx, &name);
				Surface::draw_text(
					cx,
					surface,
					&name,
					(x - w / 2 + 0x13) as u32,
					(y + 0x26) as u32,
					name.len() as i32,
				);
			}
		}
	}
}

// The concepts' and civilizations' class, and the invalid entry's.

impl Entry {
	/// A concept's page (0x004ce140): its kind's bar, its large picture and
	/// its name; its texts read where they are not yet; then its text's
	/// paragraphs, or its description's where its second page is shown and
	/// it has one.
	pub fn concept_draw_page(cx: &mut UiCx<'_>, place: i32) {
		let p = Page::new(cx);
		p.head(cx, place, green, 0x43);
		p.plain_blue_links(cx);
		p.read_texts(cx, place);
		if Page::describes(cx, place) {
			p.more_paragraphs(cx, place, 0x36);
		} else {
			p.text_paragraphs(cx, place, false, 0x36);
		}
	}

	/// Its pictures (0x004ce420, 0x004ce570): its own, or the Civilopedia's
	/// icon where it has none, read and drawn at (x, y) of the Civilopedia,
	/// and the small one in a red square of `form`.
	pub fn concept_draw_picture(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32) {
		let e = entry(cx, place);
		let path = if e.large_picture.is_empty() {
			str_concepts_large.get().to_vec()
		} else {
			e.large_picture.view().to_vec()
		};
		let target = form_surface(cx);
		draw_file(cx, &path, target, x + 1, y + 1);
	}
	pub fn concept_draw_icon(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32, form: WindowId) {
		small_ground(cx, form, x, y, red);
		let e = entry(cx, place);
		let path = if e.small_picture.is_empty() {
			str_concepts_small.get().to_vec()
		} else {
			e.small_picture.view().to_vec()
		};
		draw_file_sized(cx, &path, 0x20, window_surface(form), x + 2, y + 2);
	}

	/// The invalid entry's page (0x004d6e50): no picture, its name two
	/// pixels higher, and both its texts, one under the other.
	pub fn invalid_draw_page(cx: &mut UiCx<'_>, place: i32) {
		let p = Page::new(cx);
		p.bar(cx, place);
		p.title(cx, place, green, 0x41);
		p.plain_blue_links(cx);
		p.read_texts(cx, place);
		let (lines, count) = {
			let e = entry(cx, place);
			(e.lines.clone(), e.line_count)
		};
		let mut y = p.paragraphs_from(cx, &lines, count, 0x36, 0x77, false);
		if entry(cx, place).line_count != 0 {
			y += 0x14;
		}
		let (more, more_count) = {
			let e = entry(cx, place);
			(e.more_lines.clone(), e.more_count)
		};
		p.paragraphs_from(cx, &more, more_count, 0x36, y, false);
	}

	/// Its pictures (0x004d7110, 0x004d7150): a black square of the
	/// Civilopedia and a red one of `form`.
	pub fn invalid_draw_picture(cx: &mut UiCx<'_>, x: i32, y: i32) {
		let form = page::pedia(cx);
		Form::fill_rect(cx, form, x as u32, y as u32, 0x82, 0x82, page::black);
	}
	pub fn invalid_draw_icon(cx: &mut UiCx<'_>, x: i32, y: i32, form: WindowId) {
		small_ground(cx, form, x, y, red);
	}
}

/// The concepts' and the invalid entry's destructors (0x004ce060,
/// 0x004d6d70): its texts and links freed.
pub fn concept_destruct(e: &mut CivilopediaEntry) {
	free_entry(e);
}

/// The small picture's name of the Civilopedia's entry `entry`
/// (`CivilopediaEntry::get_small_picture`), empty where it has none.
pub fn get_small_picture(cx: &mut UiCx<'_>, civilopedia: WindowId, entry: i32) -> Vec<u8> {
	cx.ui
		.windows
		.part::<crate::civilopedia::Civilopedia>(civilopedia)
		.entry(entry)
		.entry()
		.get_small_picture()
		.to_vec()
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn names_are_listed_under_their_first_letter_past_the() {
		assert_eq!(civilopedia_first_letter(b"pottery"), b'P' as i8);
		assert_eq!(civilopedia_first_letter(b"The Pyramids"), b'P' as i8);
		assert_eq!(civilopedia_first_letter(b"THE wheel"), b'W' as i8);
		// "THE" without its space, or a name as short, is its own.
		assert_eq!(civilopedia_first_letter(b"Theology"), b'T' as i8);
		assert_eq!(civilopedia_first_letter(b"The"), b'T' as i8);
		assert_eq!(civilopedia_first_letter(b""), 0);
		// Past the article, the NUL of a name of the article alone.
		assert_eq!(civilopedia_first_letter(b"the "), 0);
	}
}
