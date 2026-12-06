//! What the Civilopedia's entries of the scenario's records share (the
//! resources', governments', buildings' and unit types'): a page's drawing
//! on the form, an entry's pictures, its links to what it requires and its
//! end.
//!
//! An entry's functions take the context and the entry's place among the
//! entries, where the original takes `this`, and look the entry up again
//! after each call that takes the context.

use civ3_base::crt::format::{Arg, sprintf};
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::files::TextReader;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::graphics::drawing_helpers::color_from_rgb;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;
use civ3_game::biq::resource::Resource;
use civ3_game::scenario::Scenario;
use civ3_game::state::scenario;

use crate::art_loader::draw_held;
use crate::civilopedia::civilopedia_entry::civilopedia_entry_read_text;
use crate::civilopedia::{Civilopedia, CivilopediaAllowed, CivilopediaEntry, Entry};
use crate::engine::form::{Form, SurfaceAt};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::state::UiCx;

civ3_base::string!(pub str_label_number = b"%s: %d");
civ3_base::string!(pub str_label_link = b"%s: $LINK<%s=%d>");
civ3_base::string!(pub str_links_limit = b"Maximum hypertext links exceeded!");

pub const black: u32 = 0x80000000;
pub const blue: u32 = 0x8000001f;
// The form's fonts by what the pages draw with them: a title's, a heading's
// and the text's, whose three styles follow it.
pub const title_font: u32 = 1;
pub const heading_font: u32 = 2;
pub const text_font: u32 = 3;

/// The game's one Civilopedia.
pub fn pedia(cx: &UiCx<'_>) -> WindowId {
	cx.ui.civilopedia.id
}

/// The form's part of the game's Civilopedia.
pub fn the_civilopedia<'a>(cx: &'a UiCx<'_>) -> &'a Civilopedia {
	cx.ui.windows.part::<Civilopedia>(pedia(cx))
}
pub fn the_civilopedia_mut<'a>(cx: &'a mut UiCx<'_>) -> &'a mut Civilopedia {
	let id = pedia(cx);
	cx.ui.windows.part_mut::<Civilopedia>(id)
}

/// The entry at `place`, and its part every class has.
pub fn entry_at<'a>(cx: &'a UiCx<'_>, place: i32) -> &'a Entry {
	the_civilopedia(cx).entry(place)
}
pub fn entry<'a>(cx: &'a UiCx<'_>, place: i32) -> &'a CivilopediaEntry {
	entry_at(cx, place).entry()
}
pub fn entry_mut<'a>(cx: &'a mut UiCx<'_>, place: i32) -> &'a mut CivilopediaEntry {
	the_civilopedia_mut(cx).entry_mut(place).entry_mut()
}

/// A record's entry's record: its index in the scenario's table of its
/// kind, which the original keeps as the record's address.
pub fn record_at(cx: &UiCx<'_>, place: i32) -> i32 {
	match entry_at(cx, place).record_at() {
		crate::civilopedia::RecordAt::Scenario(i) => *i,
		_ => entry(cx, place).record,
	}
}

/// A resource's kind, as its entry's: asked of its record, a luxury first.
pub fn resource_kind(r: &Resource) -> i32 {
	if r.is_luxury() {
		return CivilopediaEntry::luxury_resource;
	}
	if r.is_strategic() {
		CivilopediaEntry::strategic_resource
	} else {
		CivilopediaEntry::bonus_resource
	}
}

pub fn resource<'a>(cx: &'a UiCx<'_>, r: i32) -> &'a Resource {
	scenario::resource(cx.gs, r)
}

/// A label's text by its byte offset in the labels' table, or the text
/// buffer's null where the table has none.
pub fn label(cx: &UiCx<'_>, offset: u32) -> Option<Vec<u8>> {
	civ3_game::state::labels::get(cx.gs, cx.es, offset).map(<[u8]>::to_vec)
}

/// The temporary string's text (temp_str), as the drawing calls are given
/// it.
pub fn temp(cx: &UiCx<'_>) -> Vec<u8> {
	cx.es.temp_str.view().to_vec()
}

/// The domestic advisor's icons of a tile's yields, which the pages show
/// beside their numbers: the city screen's icons from its second
/// (domestic_icons).
pub fn domestic_icon(cx: &UiCx<'_>, k: usize) -> SpriteRef {
	cx.ui
		.windows
		.part::<crate::city_form::CityForm>(cx.ui.city_form.id)
		.icons[1 + k]
		.0
}
pub fn commerce_icon(cx: &UiCx<'_>) -> SpriteRef {
	domestic_icon(cx, 1)
}
pub fn shield_icon(cx: &UiCx<'_>) -> SpriteRef {
	domestic_icon(cx, 3)
}
pub fn food_icon(cx: &UiCx<'_>) -> SpriteRef {
	domestic_icon(cx, 5)
}
/// culture_icon, the domestic icons' 17th.
pub fn culture_icon(cx: &UiCx<'_>) -> SpriteRef {
	domestic_icon(cx, 17)
}

/// A page being drawn on the form's surface.
#[derive(Clone, Copy)]
pub struct Page {
	pub pedia: WindowId,
}

impl Page {
	pub fn new(cx: &UiCx<'_>) -> Self {
		Page { pedia: pedia(cx) }
	}

	pub fn surface(&self) -> SurfaceAt {
		SurfaceAt::Form(self.pedia)
	}

	fn form<'a>(&self, cx: &'a UiCx<'_>) -> &'a Civilopedia {
		cx.ui.windows.part::<Civilopedia>(self.pedia)
	}

	pub fn font(&self, cx: &UiCx<'_>, k: u32) -> Option<DrawingFontRef> {
		self.form(cx).fonts[k as usize]
	}
	pub fn baseline(&self, cx: &UiCx<'_>, k: u32) -> i32 {
		let font = self
			.font(cx, k)
			.expect("the Civilopedia's fonts, which it opens with");
		cx.es.fonts[font].baseline_height
	}

	fn own_surface<'a>(&self, cx: &'a mut UiCx<'_>) -> &'a mut Surface {
		&mut cx.ui.windows.part_mut::<Form>(self.pedia).surface
	}

	// The pages' colours are RGB555's: the originals ask jgl's IsRGB565
	// (slot 0xb4) for each, even for black and for one of both formats,
	// which answers 0 (SurfaceFormat in jgl's surface).
	pub fn text_colour(&self, cx: &mut UiCx<'_>, rgb: u32) {
		self.own_surface(cx).set_style0(rgb, !0, 2, 2);
	}
	pub fn link_colour(&self, cx: &mut UiCx<'_>, rgb: u32) {
		self.own_surface(cx).set_style1(rgb, !0, 2, 2);
	}
	/// The text's font and its three styles.
	pub fn text_fonts(&self, cx: &mut UiCx<'_>) {
		let fonts = self.form(cx).fonts;
		let first = text_font as usize;
		let es = &*cx.es;
		cx.ui.windows.part_mut::<Form>(self.pedia).surface.set_font(
			es,
			fonts[first],
			fonts[first + 1],
			fonts[first + 2],
			fonts[first + 3],
		);
	}
	/// Blue links (the colour made from its parts) in the text's fonts.
	pub fn blue_links(&self, cx: &mut UiCx<'_>) {
		self.link_colour(cx, color_from_rgb(0, 0, 0xff));
		self.text_fonts(cx);
	}
	/// The same, the colour as it is.
	pub fn plain_blue_links(&self, cx: &mut UiCx<'_>) {
		self.link_colour(cx, blue);
		self.text_fonts(cx);
	}

	pub fn draw_sprite(&self, cx: &mut UiCx<'_>, sprite: SpriteRef, x: i32, y: i32) {
		crate::art_loader::draw_sprite(cx, sprite, self.surface(), x as u32, y as u32, None);
	}
	/// One of the pages' cover-ups, over what the page has nothing of.
	pub fn cover(&self, cx: &mut UiCx<'_>, k: u32) {
		let sprite = cx.ui.civilopedia_covers[k as usize];
		self.draw_sprite(cx, sprite, -0xac, -0xb);
	}
	/// A text in a font, and in the surface's, where there is one.
	pub fn text_in(
		&self,
		cx: &mut UiCx<'_>,
		font: Option<DrawingFontRef>,
		text: Option<&[u8]>,
		x: i32,
		y: i32,
	) {
		if let Some(text) = text {
			Surface::draw_text_at(
				cx,
				self.surface(),
				font,
				text,
				x as u32,
				y as u32,
				text.len() as i32,
			);
		}
	}
	pub fn text(&self, cx: &mut UiCx<'_>, text: Option<&[u8]>, x: i32, y: i32) {
		if let Some(text) = text {
			Surface::draw_text(
				cx,
				self.surface(),
				text,
				x as u32,
				y as u32,
				text.len() as i32,
			);
		}
	}
	pub fn text_right(&self, cx: &mut UiCx<'_>, text: &[u8], x: i32, y: i32) {
		Surface::draw_text_right(
			cx,
			self.surface(),
			text,
			x as u32,
			y as u32,
			text.len() as i32,
		);
	}
	/// A text on one line of a width from (x, y): the y after it.
	pub fn fitted(&self, cx: &mut UiCx<'_>, text: &[u8], x: i32, y: i32, width: i32) -> i32 {
		Surface::draw_text_fit(cx, self.surface(), Some(text), x, y, width) as i32
	}
	pub fn text_width(&self, cx: &mut UiCx<'_>, text: &[u8]) -> i32 {
		Surface::text_width(cx, self.surface(), Some(text)) as i32
	}
	/// A text wrapped to a width from (x, y): the y after it.
	pub fn wrapped(&self, cx: &mut UiCx<'_>, text: &[u8], x: i32, y: i32, width: i32) -> i32 {
		Surface::draw_wrapped_at(cx, self.surface(), Some(text), x, y, width) as i32
	}
	/// An entry's paragraphs down the page from (x, y): each wrapped, or
	/// fitted where it starts with '^', without it unless `keep_caret`. The
	/// y after them.
	pub fn paragraphs_from(
		&self,
		cx: &mut UiCx<'_>,
		lines: &Option<Vec<Vec<u8>>>,
		count: i32,
		x: i32,
		mut y: i32,
		keep_caret: bool,
	) -> i32 {
		let Some(lines) = lines else {
			return y;
		};
		for line in lines.iter().take(count.max(0) as usize) {
			let caret = line.first() == Some(&b'^');
			let text = if caret && !keep_caret {
				&line[1..]
			} else {
				&line[..]
			};
			y = if caret {
				self.fitted(cx, text, x, y, 0x1a3)
			} else {
				self.wrapped(cx, text, x, y, 0x1a3)
			};
		}
		y
	}
	/// The same from the page's top.
	pub fn paragraphs(
		&self,
		cx: &mut UiCx<'_>,
		lines: &Option<Vec<Vec<u8>>>,
		count: i32,
		keep_caret: bool,
		x: i32,
	) {
		self.paragraphs_from(cx, lines, count, x, 0x77, keep_caret);
	}
	/// The entry's text (#<key>), from the page's top.
	pub fn text_paragraphs(&self, cx: &mut UiCx<'_>, place: i32, keep_caret: bool, x: i32) {
		let e = entry(cx, place);
		let (lines, count) = (e.lines.clone(), e.line_count);
		self.paragraphs(cx, &lines, count, keep_caret, x);
	}
	/// Its second text (#DESC_<key>), from the page's top.
	pub fn more_paragraphs(&self, cx: &mut UiCx<'_>, place: i32, x: i32) {
		let e = entry(cx, place);
		let (lines, count) = (e.more_lines.clone(), e.more_count);
		self.paragraphs(cx, &lines, count, false, x);
	}

	/// "<label>: <number>".
	pub fn format_number(&self, cx: &mut UiCx<'_>, label_offset: u32, v: i32) {
		cx.es.temp_str.chars[0] = 0;
		let name = label(cx, label_offset);
		let text = sprintf(
			str_label_number.get(),
			&[Arg::Text(name.as_deref()), Arg::Int(v as u32)],
		);
		cx.es.temp_str.assign(&text);
	}
	/// "<label>: " and a link named after the entry at `place`.
	pub fn format_link(&self, cx: &mut UiCx<'_>, label_offset: u32, place: i32) {
		cx.es.temp_str.chars[0] = 0;
		let name = label(cx, label_offset);
		let entry_name = entry(cx, place).name.view().to_vec();
		let text = sprintf(
			str_label_link.get(),
			&[
				Arg::Text(name.as_deref()),
				Arg::Text(Some(&entry_name)),
				Arg::Int(place as u32),
			],
		);
		cx.es.temp_str.assign(&text);
	}
	/// An icon after temp_str's text, which starts at `x`, in the middle of
	/// a line of the text's font at `y`.
	pub fn icon_after_text(&self, cx: &mut UiCx<'_>, icon: SpriteRef, x: i32, y: i32) {
		let at = self.baseline(cx, text_font) / 2 - cx.es.sprites[icon].height / 2 + y;
		let text = temp(cx);
		let width = self.text_width(cx, &text);
		self.draw_sprite(cx, icon, width + x, at);
	}

	/// The entry at `place` shown as a link at (x, y), its small picture and
	/// its name, in a style of CivilopediaEntry::draw_link's.
	pub fn draw_link(&self, cx: &mut UiCx<'_>, place: i32, x: i32, y: i32, style: i32) {
		CivilopediaEntry::draw_link(cx, place, x, y, style);
	}
	/// The picture's place made a link to the entry, one more of the
	/// surface's. The original takes a link more than the surface has
	/// targets for (0x28), whose target it writes over the first link's
	/// name; that link is not made here, but counted, as the original
	/// counts it.
	pub fn add_link(&self, cx: &mut UiCx<'_>, place: i32, x: i32, y: i32) {
		let count = self.own_surface(cx).link_count;
		if count as i32 > 0x28 {
			civ3_window::dialog::message(
				str_links_limit.get(),
				civ3_engine::source_literals::str_warning.get(),
				civ3_window::dialog::Buttons::Ok,
				civ3_window::dialog::Icon::Information,
			);
			return;
		}
		if (count as usize) < 0x28 {
			let (es, ui) = (&mut *cx.es, &mut *cx.ui);
			let surface = &mut ui.windows.part_mut::<Form>(self.pedia).surface;
			surface.link_targets[count as usize] = place;
			civ3_engine::ui::map::regions::region_map_add(
				es,
				&mut surface.link_spots,
				count as i32,
				0,
				x,
				y,
				0x24,
				0x24,
				None,
			);
		}
		let surface = self.own_surface(cx);
		surface.link_count = surface.link_count.wrapping_add(1);
	}
	pub fn link_at(&self, cx: &mut UiCx<'_>, place: i32, x: i32, y: i32, style: i32) {
		self.draw_link(cx, place, x, y, style);
		self.add_link(cx, place, x, y);
	}

	/// The bar of the entry's kind, and its name on it at `y` in the
	/// title's colour.
	pub fn bar(&self, cx: &mut UiCx<'_>, place: i32) {
		let kind = entry(cx, place).kind;
		let sprite = self.form(cx).bars[kind as u32 as usize].0;
		self.draw_sprite(cx, sprite, 0x1a, 0x3c);
	}
	pub fn title(&self, cx: &mut UiCx<'_>, place: i32, colour: u32, y: i32) {
		self.text_colour(cx, colour);
		let name = entry(cx, place).name.view().to_vec();
		let font = self.font(cx, title_font);
		self.text_in(cx, font, Some(&name), 0x33, y);
		self.text_colour(cx, black);
	}
	/// The page's head: the bar, the entry's large picture and its name at
	/// `name_y`.
	pub fn head(&self, cx: &mut UiCx<'_>, place: i32, colour: u32, name_y: i32) {
		self.bar(cx, place);
		Entry::draw_picture(cx, place, 0x20a, 0x30);
		self.title(cx, place, colour, name_y);
	}

	/// The entry's two texts read from the texts' file, where either is not
	/// yet (-1): the key's section, without its first line for a kind of 0,
	/// and DESC_<key>'s. The text reader is the frame's, made and ended
	/// here.
	pub fn read_texts(&self, cx: &mut UiCx<'_>, place: i32) {
		let e = entry(cx, place);
		if e.line_count != -1 && e.more_count != -1 {
			return;
		}
		let file = self.form(cx).texts.view().to_vec();
		let mut reader = TextReader::new();
		reader.init(0x400);
		reader.open(cx.es, Some(&file), None);
		let (line_count, more_count, kind) = {
			let e = entry(cx, place);
			(e.line_count, e.more_count, e.kind)
		};
		if line_count == -1 {
			let key = entry(cx, place).key.view().to_vec();
			let (lines, count) =
				civilopedia_entry_read_text(cx, &file, &key, &mut reader, kind == 0);
			let e = entry_mut(cx, place);
			e.lines = lines;
			if let Some(count) = count {
				e.line_count = count;
			}
		}
		if more_count == -1 {
			let mut key = b"DESC_".to_vec();
			key.extend_from_slice(entry(cx, place).key.view());
			let (lines, count) = civilopedia_entry_read_text(cx, &file, &key, &mut reader, false);
			let e = entry_mut(cx, place);
			e.more_lines = lines;
			if let Some(count) = count {
				e.more_count = count;
			}
		}
		reader.destruct();
	}
	/// Whether none of the text's lines has something to show: a printable
	/// character that is no mark of the text's.
	pub fn blank(&self, cx: &UiCx<'_>, place: i32) -> bool {
		let e = entry(cx, place);
		let Some(lines) = &e.lines else {
			return true;
		};
		for line in lines.iter().take(e.line_count.max(0) as usize) {
			for &ch in line {
				if civ3_base::crt::strings::is_print(ch as i8) && !b"^{}[]".contains(&ch) {
					return false;
				}
			}
		}
		true
	}
	/// Whether the page shows the second text rather than the entry's facts.
	pub fn describes(cx: &UiCx<'_>, place: i32) -> bool {
		let e = entry(cx, place);
		e.shown_more != 0 && e.more_count != 0
	}
}

/// The entry at `self_place` put first in the list of what the entry at
/// `place` allows.
pub fn allow(cx: &mut UiCx<'_>, self_place: i32, place: i32) {
	let mine = entry(cx, self_place).place;
	let needed = entry_mut(cx, place);
	let added = Box::new(CivilopediaAllowed {
		entry: mine,
		next: needed.allowed.take(),
		..CivilopediaAllowed::default()
	});
	needed.allowed = Some(added);
	needed.allowed_count += 1;
}
/// The same in the list of a kind's `index`th record's entry, where the
/// record is one (not -1) and has an entry.
pub fn allow_by(cx: &mut UiCx<'_>, self_place: i32, kind: i32, index: i32) {
	if index == -1 {
		return;
	}
	let place = the_civilopedia(cx).link(kind, index);
	if place != -1 {
		allow(cx, self_place, place);
	}
}

/// An entry's lines and their arrays freed, its text's then its second
/// text's.
pub fn free_texts(e: &mut CivilopediaEntry) {
	e.lines = None;
	e.more_lines = None;
}
/// Its list of what it allows freed.
pub fn free_allowed(e: &mut CivilopediaEntry) {
	let mut first = e.allowed.take();
	while let Some(mut node) = first {
		first = node.next.take();
	}
}
/// What most entries' destructors free: its texts and its list of what it
/// allows.
pub fn free_entry(e: &mut CivilopediaEntry) {
	free_texts(e);
	free_allowed(e);
}

/// A picture file read whole into `sprite` through `surface`: its height
/// asked first, none without the surface's jgl surface.
pub fn cut_whole(cx: &mut UiCx<'_>, surface: &mut Surface, sprite: &mut Sprite, name: &[u8]) {
	let path = Scenario::resolve(&mut cx.rules(), name, true).to_vec();
	surface.read_pcx(cx, &path, None, 0, 0x100, 1);
	let (width, height) = match surface.jgl_surface {
		Some(graphics) => {
			let jgl = &cx.es.jgl_state.surfaces[graphics];
			(jgl.get_width(), jgl.get_height())
		}
		None => (0, 0),
	};
	sprite.copy_surface(
		cx.es,
		Some(surface),
		0,
		0,
		width as i32,
		height as i32,
		1,
		1,
	);
}

/// A picture file drawn whole at (x, y) of `target`, read through a
/// surface of `side` pixels square.
pub fn draw_file_sized(
	cx: &mut UiCx<'_>,
	name: &[u8],
	side: u32,
	target: SurfaceAt,
	x: i32,
	y: i32,
) {
	let mut surface = Surface::new(cx);
	let mut sprite = Sprite::new();
	surface.init(cx, side, side, 0, 1, 0, 0);
	cut_whole(cx, &mut surface, &mut sprite, name);
	draw_held(cx, &mut sprite, target, x as u32, y as u32, None);
	surface.release_surface(cx.es);
	sprite.release(cx.es);
	// Then the sprite's destructor (its release again) and the surface's.
	sprite.destruct(cx.es);
	surface.destruct(cx);
}
pub fn draw_file(cx: &mut UiCx<'_>, name: &[u8], target: SurfaceAt, x: i32, y: i32) {
	draw_file_sized(cx, name, 0x80, target, x, y);
}

/// A sprite drawn to a square of `size` at (x, y) of `target`, scaled from
/// the longer of its sides.
pub fn draw_scaled(
	cx: &mut UiCx<'_>,
	sprite: &mut Sprite,
	target: SurfaceAt,
	x: i32,
	y: i32,
	size: u32,
) {
	let (height, width) = (sprite.height, sprite.width);
	let longer = height.max(width) as u32;
	cx.with_surface(target, |calls, s| {
		sprite.draw_scaled(calls, Some(s), x as u32, y as u32, size, size, longer, None)
	});
}
/// The same of a sprite of the engine's arena, lent out of it.
pub fn draw_scaled_ref(
	cx: &mut UiCx<'_>,
	sprite: SpriteRef,
	target: SurfaceAt,
	x: i32,
	y: i32,
	size: u32,
) {
	let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
	draw_scaled(cx, &mut lent, target, x, y, size);
	cx.es.sprites[sprite] = lent;
}

/// The form's surface, where the large pictures go.
pub fn form_surface(cx: &UiCx<'_>) -> SurfaceAt {
	SurfaceAt::Form(pedia(cx))
}
/// A window's surface, where the small pictures go.
pub fn window_surface(window: WindowId) -> SurfaceAt {
	SurfaceAt::Form(window)
}

/// The square behind a small picture, in an RGB555 colour: the originals
/// ask jgl's IsRGB565 (slot 0xb4), which answers 0 (SurfaceFormat in jgl's
/// surface).
pub fn small_ground(cx: &mut UiCx<'_>, window: WindowId, x: i32, y: i32, colour: u32) {
	Form::fill_rect(cx, window, x as u32, y as u32, 0x24, 0x24, colour);
}
