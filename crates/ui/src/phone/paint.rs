//! Touch artwork lives outside the game's surfaces. A retained list lets
//! the map animate under the controls without re-rasterizing any type.
use std::collections::HashMap;
use std::io::{self, BufReader};

use crate::city::city_form_methods::{player_palette, unit_icon};
use crate::state::UiCx;
use civ3_engine::files::TextReader;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::state::scenario;
use civ3_game::unit::{Unit, unit_screens::icon_for_era};
use civ3_io::{cp1252, vfs};
use civ3_render2d::text::{self, Font};
use civ3_window::Rect;
use civ3_window::phone::{Device, SCALE};

pub const INK: u32 = 0xff24170d;
pub const UMBER: u32 = 0xff5e3515;
pub const IVORY: u32 = 0xfffff5cd;
pub const GOLD: u32 = 0xffffd477;
pub const WHITE: u32 = 0xffffffff;
pub const BLACK: u32 = 0xff000000;
// Desktop messages use shade level 40, which selects 11/16 brightness
// after the game's floating-point truncation. Keep the terrain live.
pub const MESSAGE_SHADE: u32 = 0x50000000;

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Align {
	Left,
	Center,
	Right,
}

#[derive(Clone, Copy, PartialEq, Eq, Hash)]
pub struct Art(pub &'static str, pub &'static str);

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Hash)]
pub enum Face {
	#[default]
	Regular,
	Bold,
	Italic,
}

impl From<bool> for Face {
	fn from(bold: bool) -> Self {
		if bold { Self::Bold } else { Self::Regular }
	}
}

#[derive(Clone, Copy, PartialEq, Eq)]
pub struct TextStyle {
	pub size: i32,
	pub face: Face,
	pub color: u32,
	pub align: Align,
}

// The game measures text in Windows-1252. A script specifies a face
// for each character, including ordinary words on a bold phone control.
// Literal labels take the control's own font.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Caption {
	pub text: String,
	faces: Vec<Face>,
}

impl<T: Into<String>> From<T> for Caption {
	fn from(text: T) -> Self {
		Self {
			text: text.into(),
			faces: Vec::new(),
		}
	}
}

impl Caption {
	pub fn script(source: &str) -> Self {
		let mut caption = Self::default();
		caption.push_script(source);
		caption
	}

	pub fn push_script(&mut self, source: &str) {
		let mut face = Face::Regular;
		for (part, face, _) in super::prose::fragments(source, &mut face) {
			self.push(part, face);
		}
	}

	pub fn push_plain(&mut self, tail: &str) {
		if self.faces.is_empty() {
			self.text.push_str(tail);
		} else {
			self.push(tail, Face::Regular);
		}
	}

	pub(super) fn push(&mut self, part: &str, face: Face) {
		if self.faces.is_empty() {
			self.faces.resize(self.text.chars().count(), Face::Regular);
		}
		self.faces
			.extend(std::iter::repeat_n(face, part.chars().count()));
		self.text.push_str(part);
	}

	pub fn split_column(&mut self) -> Self {
		let Some(i) = self.text.find('|') else {
			return Self::default();
		};
		let text = self.text.split_off(i + 1);
		self.text.pop();
		let mut faces = Vec::new();
		if !self.faces.is_empty() {
			faces = self.faces.split_off(self.text.chars().count() + 1);
			self.faces.pop();
		}
		Self { text, faces }
	}

	pub fn measure(&self, assets: &mut Assets, size: i32, face: impl Into<Face>) -> i32 {
		self.line(&cp1252::from_utf8(self.text.as_bytes()), face.into())
			.points(assets, size)
	}

	pub fn wrap(&self, assets: &mut Assets, width: i32, size: i32) -> Vec<Self> {
		let bytes = cp1252::from_utf8(self.text.as_bytes());
		self.line(&bytes, Face::Regular).wrap(assets, width, size)
	}

	fn line<'a>(&'a self, bytes: &'a [u8], face: Face) -> Line<'a> {
		debug_assert!(self.faces.is_empty() || bytes.len() == self.faces.len());
		Line {
			bytes,
			faces: &self.faces,
			face,
		}
	}
}

#[derive(Clone, Copy)]
struct Line<'a> {
	bytes: &'a [u8],
	faces: &'a [Face],
	face: Face,
}

impl<'a> Line<'a> {
	fn slice(self, range: std::ops::Range<usize>) -> Self {
		Self {
			bytes: &self.bytes[range.clone()],
			faces: if self.faces.is_empty() {
				&[]
			} else {
				&self.faces[range]
			},
			face: self.face,
		}
	}

	fn split(self, i: usize) -> (Self, Self) {
		let first = self.bytes[..i].trim_ascii_end().len();
		let last = self.bytes[i..].trim_ascii_start().len();
		(
			self.slice(0..first),
			self.slice(self.bytes.len() - last..self.bytes.len()),
		)
	}

	fn runs(self) -> impl Iterator<Item = (Face, &'a [u8])> {
		let mut bytes = self.bytes;
		let single = self.faces.is_empty().then_some((self.face, bytes));
		let mixed = self.faces.chunk_by(|a, b| a == b).map(move |run| {
			let (word, rest) = bytes.split_at(run.len());
			bytes = rest;
			(run[0], word)
		});
		single.into_iter().chain(mixed)
	}

	// The engine advances each glyph independently. Fit whole words
	// first, splitting only names that cannot fit on an empty line.
	fn wrap(self, assets: &mut Assets, width: i32, size: i32) -> Vec<Caption> {
		let limit = width * SCALE;
		let space = text::measure(assets.font(size, self.face), b" ");
		let mut lines = Vec::new();
		let mut at = 0;
		for paragraph in self.bytes.split(|&b| b == b'\n') {
			let mut row = Caption::default();
			let mut used = 0;
			for bytes in paragraph.split(|&b| cp1252::to_unicode(b).is_whitespace()) {
				let word = self.slice(at..at + bytes.len());
				at += bytes.len() + 1;
				if bytes.is_empty() {
					continue;
				}
				let advance = word.width(assets, size);
				if !row.text.is_empty() {
					if used + space + advance > limit {
						lines.push(std::mem::take(&mut row));
						used = 0;
					} else {
						row.push_plain(" ");
						used += space;
					}
				}
				if advance <= limit {
					row.text
						.extend(bytes.iter().copied().map(cp1252::to_unicode));
					row.faces.extend_from_slice(word.faces);
					used += advance;
					continue;
				}
				for (i, &b) in bytes.iter().enumerate() {
					let glyph = word.slice(i..i + 1);
					let w = glyph.width(assets, size);
					if used + w > limit && !row.text.is_empty() {
						lines.push(std::mem::take(&mut row));
						used = 0;
					}
					row.text.push(cp1252::to_unicode(b));
					row.faces.extend_from_slice(glyph.faces);
					used += w;
				}
			}
			lines.push(row);
		}
		lines
	}

	fn width(self, assets: &mut Assets, size: i32) -> i32 {
		self.runs()
			.map(|(face, bytes)| text::measure(assets.font(size, face), bytes))
			.sum()
	}

	fn points(self, assets: &mut Assets, size: i32) -> i32 {
		(self.width(assets, size) + SCALE - 1) / SCALE
	}
}

#[derive(PartialEq, Eq)]
pub enum Paint {
	Cutout,
	Fill(u32),
	Image(Art, Rect),
	Snapshot(std::sync::Arc<Picture>),
	Label(Caption, TextStyle),
}

#[derive(PartialEq, Eq)]
pub struct Element {
	pub area: Rect,
	pub clip: Rect,
	pub paint: Paint,
}

impl Element {
	fn visible(&self) -> Rect {
		let mut ink = self.area;
		// The slant of an italic f or j can extend beyond its advance.
		// Include that ink in both clipping and damage, without moving
		// the next word or enlarging a link's tap target.
		if let Paint::Label(caption, style) = &self.paint
			&& (style.face == Face::Italic || caption.faces.contains(&Face::Italic))
		{
			let overhang = (style.size + 3) / 4;
			ink.left -= overhang;
			ink.right += overhang;
		}
		ink.intersect(self.clip)
	}
}

// Button feedback and scrolling a column often leave all the art
// before and after the change intact. Include the old extents as well
// as the new ones so removing a pressed state restores its background.
pub fn damage(old: &[Element], new: &[Element]) -> Option<Rect> {
	let start = old.iter().zip(new).take_while(|(a, b)| a == b).count();
	let (old, new) = (&old[start..], &new[start..]);
	let end = old
		.iter()
		.rev()
		.zip(new.iter().rev())
		.take_while(|(a, b)| a == b)
		.count();
	old[..old.len() - end]
		.iter()
		.chain(&new[..new.len() - end])
		.map(Element::visible)
		.reduce(Rect::union)
}

#[derive(Default)]
pub struct Assets {
	images: HashMap<Art, Picture>,
	fonts: HashMap<(i32, Face), Font>,
	unit_icons: Vec<Vec<[i32; 2]>>,
}

impl super::Phone {
	// A phone list can show different rows than the desktop list, including
	// units it hasn't drawn. Resolve the scenario's icon overrides once
	// with the sheet, without disturbing an open text file during a redraw.
	pub(crate) fn load_unit_icons(cx: &mut UiCx<'_>) {
		let file =
			crate::art_loader::Art::resolve(cx, civ3_base::literals::source::STR_PEDIA_ICONS);
		let mut reader = TextReader::with_size(0x200);
		let mut lookup = |key: &[u8]| {
			if reader.open(cx.es, Some(&file), Some(key)) {
				return None;
			}
			reader.read_line();
			Some(reader.read_number() as i32)
		};
		let icons = &mut cx.ui.phone.get_or_insert_default().assets.unit_icons;
		icons.clear();
		for era in 0..cx.gs.scenario.era_count {
			let mut row = Vec::new();
			for kind in 0..cx.gs.scenario.unit_type_count {
				let normal = icon_for_era(cx.gs, kind, era, 0, &mut lookup);
				let scientific = if scenario::unit_type(cx.gs, kind)
					.has_ability(UnitPrototype::GREAT_LEADER as i32)
				{
					icon_for_era(
						cx.gs,
						kind,
						era,
						Unit::SCIENTIFIC_LEADER as u32,
						&mut lookup,
					)
				} else {
					normal
				};
				row.push([normal, scientific]);
			}
			icons.push(row);
		}
		reader.destruct();
	}
}

impl Drop for Assets {
	fn drop(&mut self) {
		for font in self.fonts.values() {
			text::destroy(*font);
		}
	}
}

impl Assets {
	pub fn unit_icon(&self, cx: &UiCx<'_>, kind: i32, owner: i32, leader: i32) -> Option<Picture> {
		let player = &cx.gs.players[owner as usize];
		let pair = self.unit_icons[player.era as usize][kind as usize];
		let index = pair[usize::from(leader & Unit::SCIENTIFIC_LEADER != 0)];
		let sprite = unit_icon(cx, index)?;
		Picture::player_icon(cx, sprite, owner)
	}

	pub fn wrap(&mut self, label: &str, width: i32, size: i32, bold: bool) -> Vec<String> {
		let bytes = cp1252::from_utf8(label.as_bytes());
		Line {
			bytes: &bytes,
			faces: &[],
			face: bold.into(),
		}
		.wrap(self, width, size)
		.into_iter()
		.map(|line| line.text)
		.collect()
	}
}

impl Assets {
	// Measure the two lines in the game font. A long player or city
	// name can be a single word, sometimes followed by a short count.
	fn word_break(&mut self, label: Line<'_>, size: i32) -> Option<(usize, i32)> {
		label
			.bytes
			.iter()
			.enumerate()
			.filter(|&(i, &c)| c == b' ' && i > 0 && !label.bytes[i + 1..].trim_ascii().is_empty())
			.map(|(i, _)| {
				let (first, second) = label.split(i);
				(i, first.points(self, size).max(second.points(self, size)))
			})
			.min_by_key(|&(_, w)| w)
	}

	pub fn two_line_width(&mut self, label: &str, size: i32, bold: bool) -> i32 {
		let bytes = cp1252::from_utf8(label.as_bytes());
		let line = Line {
			bytes: &bytes,
			faces: &[],
			face: bold.into(),
		};
		self.word_break(line, size)
			.map_or_else(|| line.points(self, size), |(_, w)| w)
	}

	fn line_break(&mut self, label: Line<'_>, width: i32) -> Option<usize> {
		if let Some((at, w)) = self.word_break(label, 14) {
			if w <= width {
				return Some(at);
			}
			if let Some((at, w)) = self.word_break(label, 12)
				&& w <= width
			{
				return Some(at);
			}
		} else if label.points(self, 12) <= width {
			return None;
		}
		let half = label.points(self, 14) / 2;
		(1..label.bytes.len()).min_by_key(|&i| label.slice(0..i).points(self, 14).abs_diff(half))
	}

	fn label(&mut self, canvas: &mut Canvas<'_>, area: Rect, mut line: Line<'_>, style: TextStyle) {
		let TextStyle {
			size,
			face,
			color,
			align,
		} = style;
		// Leave partially visible lines to the next page. The scroll
		// increment retains a line of context on each page.
		let middle = (area.top + area.bottom) / 2;
		let half = (size * SCALE).min(area.height()) / 2;
		if middle - half < canvas.visible.top || middle + half > canvas.visible.bottom {
			return;
		}
		let mut height = size;
		let mut width = line.width(self, height);
		while width > area.width() && height > 12 {
			height -= 1;
			width = line.width(self, height);
		}
		let ellipsis = width > area.width();
		if ellipsis {
			width += text::measure(self.font(height, face), b"\x85");
			while !line.bytes.is_empty() && width > area.width() {
				let end = line.bytes.len() - 1;
				width -= line.slice(end..end + 1).width(self, height);
				line = line.slice(0..end);
			}
		}
		let metrics = text::metrics(self.font(height, face));
		let baseline = (area.top + area.bottom + metrics.ascent - metrics.descent) / 2;
		let mut x = match align {
			Align::Left => area.left,
			Align::Center => (area.left + area.right - width) / 2,
			Align::Right => area.right - width,
		};
		let tail = ellipsis.then_some((face, b"\x85".as_slice()));
		let mut runs = line.runs().chain(tail).peekable();
		while let Some((face, bytes)) = runs.next() {
			let font = self.font(height, face);
			text::coverage(font, bytes, |dx, dy, stride, coverage| {
				canvas.glyph(x + dx, baseline + dy, stride, coverage, color);
			});
			if runs.peek().is_some() {
				x += text::measure(font, bytes);
			}
		}
	}

	fn font(&mut self, size: i32, face: Face) -> Font {
		*self.fonts.entry((size, face)).or_insert_with(|| {
			let font = text::create(
				b"Lucida Sans",
				size * SCALE,
				face == Face::Bold,
				face == Face::Italic,
				false,
			);
			text::complete_cp1252(font);
			font
		})
	}

	// EditBox offsets are bytes in the original code page. Round
	// cumulative advances so a tap at the end of a long line stays
	// aligned with the last glyph.
	pub fn caret_positions(&mut self, value: &str, size: i32) -> Vec<i32> {
		let font = self.font(size, Face::Regular);
		let mut pen = 0;
		let mut stops = vec![0];
		for byte in cp1252::from_utf8(value.as_bytes()) {
			pen += text::measure(font, &[byte]);
			stops.push((pen + SCALE - 1) / SCALE);
		}
		stops
	}

	pub fn measure(&mut self, label: &str, size: i32, face: impl Into<Face>) -> i32 {
		let width = text::measure(
			self.font(size, face.into()),
			&cp1252::from_utf8(label.as_bytes()),
		);
		(width + SCALE - 1) / SCALE
	}

	pub fn render(
		&mut self,
		device: Device,
		elements: &[Element],
		damage: Rect,
		pixels: &mut [u32],
	) {
		let size = device.output();
		let stride = size.width as usize;
		let dirty = scaled(damage).intersect(size.rect());
		for y in dirty.top..dirty.bottom {
			let row = &mut pixels[y as usize * stride..];
			row[dirty.left as usize..dirty.right as usize].fill(0);
		}
		for element in elements {
			let area = scaled(element.area);
			let visible = scaled(element.visible()).intersect(size.rect());
			let clip = visible.intersect(dirty);
			if clip.empty() {
				continue;
			}
			let mut canvas = Canvas {
				pixels,
				stride,
				clip,
				visible,
			};
			match &element.paint {
				Paint::Cutout => canvas.fill(0),
				Paint::Fill(color) => canvas.fill(*color),
				Paint::Snapshot(pic) => {
					canvas.draw(pic, Rect::sized(0, 0, pic.width, pic.height), area)
				}
				Paint::Image(art, source) => {
					let picture = self
						.images
						.entry(*art)
						.or_insert_with(|| Picture::load(*art));
					canvas.draw(picture, *source, area);
				}
				Paint::Label(caption, style) => {
					let bytes = cp1252::from_utf8(caption.text.as_bytes());
					let label = caption.line(&bytes, style.face);
					let height = style.size.min(area.height() / (2 * SCALE) - 2).min(16);
					if height >= 14 && label.points(self, 14) * SCALE > area.width() {
						// Long orders, scenario filenames and diplomatic
						// replies often fit a second line at normal size.
						if let Some(at) = self.line_break(label, area.width() / SCALE) {
							let h = area.height() / 2;
							let first = Rect::sized(area.left, area.top, area.width(), h);
							let second = Rect::sized(area.left, first.bottom, area.width(), h);
							let two_lines = TextStyle {
								size: height,
								..*style
							};
							let (a, b) = label.split(at);
							self.label(&mut canvas, first, a, two_lines);
							self.label(&mut canvas, second, b, two_lines);
							continue;
						}
					}
					self.label(&mut canvas, area, label, *style);
				}
			}
		}
	}
}

fn scaled(r: Rect) -> Rect {
	Rect::sized(
		r.left * SCALE,
		r.top * SCALE,
		r.width() * SCALE,
		r.height() * SCALE,
	)
}

#[derive(Default, PartialEq, Eq)]
pub struct Picture {
	width: i32,
	height: i32,
	pixels: Vec<u32>,
}

impl Picture {
	// The status panel has already applied the player's colours and shadows.
	// Use the original sprite as a mask so the desktop frame stays behind.
	pub fn unit(
		es: &civ3_engine::state::EngineState,
		surface: &civ3_engine::pcx::Buffer,
		sprite: &civ3_engine::flc::Sprite,
		x: i32,
		y: i32,
	) -> Option<Self> {
		let cut = es.jgl_state.sprites.get(sprite.jgl_sprite?)?;
		let indices = cut.heap_pixels()?;
		let mut bounds = Rect::default();
		for (row, line) in indices.chunks_exact(cut.pitch as usize).enumerate() {
			let line = &line[..cut.width as usize];
			if let Some(left) = line.iter().position(|&i| i != 255) {
				let right = line.iter().rposition(|&i| i != 255).unwrap() + 1;
				bounds = bounds.union(Rect::sized(
					left as i32,
					row as i32,
					(right - left) as i32,
					1,
				));
			}
		}
		if bounds.empty() {
			return None;
		}
		let buffer = es.jgl_state.surfaces.get(surface.jgl_buffer?)?;
		let area = Rect::sized(
			x + bounds.left,
			y + bounds.top,
			bounds.width(),
			bounds.height(),
		);
		let mut pic = Self::capture(buffer, area)?;
		for (row, line) in pic
			.pixels
			.chunks_exact_mut(bounds.width() as usize)
			.enumerate()
		{
			let start = (bounds.top as usize + row) * cut.pitch as usize + bounds.left as usize;
			for (pixel, &index) in line.iter_mut().zip(&indices[start..]) {
				if index == 255 {
					*pixel &= 0xffffff;
				}
			}
		}
		Some(pic)
	}

	pub fn fit(&self, area: Rect) -> Rect {
		let w = area.width().min(self.width * area.height() / self.height);
		let h = area.height().min(self.height * area.width() / self.width);
		super::pieces::centered(area, w, h)
	}

	// The replay sheet has a striped, opaque surround matched to its
	// original backing. Keep just the rounded face on the phone's paper.
	pub fn replay_button_height(&mut self, width: i32) -> i32 {
		let radius = (self.height.min(self.width) / 2).max(1);
		for y in 0..self.height {
			let dy = radius - 1 - y.min(self.height - 1 - y);
			for x in 0..radius {
				let dx = radius - 1 - x;
				if dx * dx + dy * dy > radius * radius {
					self.pixels[(y * self.width + x) as usize] = 0;
					self.pixels[((y + 1) * self.width - 1 - x) as usize] = 0;
				}
			}
		}
		(width * self.height / self.width).min(44)
	}

	pub fn backdrop(device: Device) -> Option<Self> {
		let size = device.output();
		Some(Self {
			width: size.width as i32,
			height: size.height as i32,
			pixels: civ3_window::display::phone_backdrop(device)?,
		})
	}
	pub fn sprite(
		es: &civ3_engine::state::EngineState,
		id: civ3_engine::flc::SpriteRef,
	) -> Option<Self> {
		Self::from_sprite(es, es.sprites.get(id)?)
	}

	pub fn from_sprite(
		es: &civ3_engine::state::EngineState,
		sprite: &civ3_engine::flc::Sprite,
	) -> Option<Self> {
		Self::indexed(es, sprite, None)
	}

	pub fn player_icon(
		cx: &UiCx<'_>,
		sprite: civ3_engine::flc::SpriteRef,
		owner: i32,
	) -> Option<Self> {
		let palette = player_palette(cx, cx.gs.players[owner as usize].colour)
			.and_then(|p| cx.es.palettes[p].jgl_palette)
			.map(|p| cx.es.jgl_state.palettes[p].rgb555_table());
		Self::indexed(cx.es, &cx.es.sprites[sprite], palette)
	}

	fn indexed(
		es: &civ3_engine::state::EngineState,
		sprite: &civ3_engine::flc::Sprite,
		player: Option<&[u16; 256]>,
	) -> Option<Self> {
		let cut = es.jgl_state.sprites.get(sprite.jgl_sprite?)?;
		if cut.bits != 8 || cut.pitch <= 0 || sprite.width <= 0 || sprite.height <= 0 {
			return None;
		}
		let mut palette = *es.jgl_state.palettes.get(cut.palette?)?.rgb555_table();
		// Desktop rows recolour the shared palette in place. The last row
		// painted there need not belong to the owner of this icon.
		if let Some(colours) = player {
			palette[..64].copy_from_slice(&colours[..64]);
		}
		let mut pixels = vec![0; (sprite.width * sprite.height) as usize];
		// JGL trims empty margins when it cuts the sheet. Keep those
		// margins and its two transparent indices when scaling the sprite.
		for (y, row) in cut
			.heap_pixels()?
			.chunks_exact(cut.pitch as usize)
			.enumerate()
		{
			let dy = y as i32 + sprite.origin_y;
			if !(0..sprite.height).contains(&dy) {
				continue;
			}
			for (x, &index) in row.iter().take(cut.width as usize).enumerate() {
				let dx = x as i32 + sprite.origin_x;
				if index < 254 && (0..sprite.width).contains(&dx) {
					pixels[(dy * sprite.width + dx) as usize] =
						0xff000000 | civ3_render2d::rgb555_to_rgb(palette[index as usize]);
				}
			}
		}
		Some(Self {
			width: sprite.width,
			height: sprite.height,
			pixels,
		})
	}

	// Terrain and units live on separate surfaces. The composed
	// framebuffer already has the desktop popup covering the map.
	pub fn map(cx: &UiCx<'_>, area: Rect) -> Option<Self> {
		let mut map = Self::window(cx, cx.ui.console.id, Some(area), false)?;
		let units = Self::window(cx, cx.ui.turn_window(), Some(area), true)?;
		for (tile, unit) in map.pixels.iter_mut().zip(units.pixels) {
			if unit >> 24 != 0 {
				*tile = unit;
			}
		}
		Some(map)
	}

	pub fn window(
		cx: &crate::state::UiCx<'_>,
		id: civ3_engine::regions::WindowId,
		crop: Option<Rect>,
		key: bool,
	) -> Option<Self> {
		let window = cx.ui.windows.part::<crate::engine::form::GraphicWindow>(id);
		let buffer = cx.es.jgl_state.surfaces.get(window.surface.jgl_buffer?)?;
		let area = crop
			.unwrap_or_else(|| Rect::sized(0, 0, buffer.width() as i32, buffer.height() as i32));
		let mut pic = Self::capture(buffer, area)?;
		if key {
			let transparent =
				0xff000000 | civ3_render2d::rgb555_to_rgb(buffer.clear_colour() as u16);
			for p in &mut pic.pixels {
				if *p == transparent {
					*p = 0;
				}
			}
		}
		Some(pic)
	}

	pub fn capture(surface: &civ3_jgl::surface::JglBuffer, area: Rect) -> Option<Self> {
		let mut pixels = Vec::with_capacity((area.width() * area.height()) as usize);
		surface.with_pixels(|data, layout| {
			if layout.bpp != 16
				|| area.intersect(Rect::sized(0, 0, layout.width, layout.height)) != area
			{
				return None;
			}
			for y in area.top..area.bottom {
				let at = y as usize * layout.stride + area.left as usize * 2;
				for &pair in data[at..][..area.width() as usize * 2].as_chunks::<2>().0 {
					let color = u16::from_le_bytes(pair);
					pixels.push(0xff000000 | civ3_render2d::rgb555_to_rgb(color));
				}
			}
			Some(Self {
				width: area.width(),
				height: area.height(),
				pixels,
			})
		})?
	}

	// The up and down states share the same printed parchment. Only
	// clear matches reachable from outside, or the eye loses its pupil.
	fn clear_city_button_paper(&mut self) {
		const STATE_HEIGHT: i32 = 48;
		if self.height < 3 * STATE_HEIGHT {
			return;
		}
		let mut pending: Vec<_> = (0..self.width)
			.flat_map(|x| [(x, 1), (x, STATE_HEIGHT - 1)])
			.collect();
		while let Some((x, y)) = pending.pop() {
			if !(0..self.width).contains(&x) || !(1..STATE_HEIGHT).contains(&y) {
				continue;
			}
			let up = (y * self.width + x) as usize;
			let down = ((y + 2 * STATE_HEIGHT) * self.width + x) as usize;
			// The faintest edges of the glow shift the paper by one
			// RGB555 step (8 or 9 when expanded to a byte).
			let a = self.pixels[up].to_be_bytes();
			let b = self.pixels[down].to_be_bytes();
			if a[0] == 0 || a.into_iter().zip(b).any(|(u, v)| u.abs_diff(v) > 9) {
				continue;
			}
			self.pixels[up] &= 0xffffff;
			self.pixels[down] &= 0xffffff;
			pending.extend([(x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1)]);
		}
	}

	fn load(art: Art) -> Self {
		let Art(file, alpha) = art;
		let Ok(mut picture) = Self::pcx(file) else {
			return Self::default();
		};
		if art == super::pieces::CITY_BUTTONS {
			picture.clear_city_button_paper();
		}
		if !alpha.is_empty()
			&& let Ok(mask) = Self::pcx(alpha)
		{
			for (i, pixel) in picture.pixels.iter_mut().enumerate() {
				let x = i as i32 % picture.width % mask.width;
				let y = i as i32 / picture.width % mask.height;
				let a = mask.pixels[(y * mask.width + x) as usize] & 255;
				*pixel = (*pixel & 0xffffff) | (a << 24);
			}
		}
		picture
	}

	pub(super) fn pcx(file: &str) -> io::Result<Self> {
		let path = format!("C:\\Civ3\\{}", file.replace('/', "\\"));
		let path = vfs::resolve(path.as_bytes()).ok_or(io::ErrorKind::NotFound)?;
		let mut reader = pcx::Reader::new(BufReader::new(std::fs::File::open(path)?))?;
		let (w, h) = reader.dimensions();
		let mut indices = vec![0; usize::from(w) * usize::from(h)];
		for row in indices.chunks_exact_mut(w as usize) {
			reader.next_row_paletted(row)?;
		}
		let mut palette = [0; 768];
		reader.read_palette(&mut palette)?;
		let pixels = indices
			.into_iter()
			.map(|index| {
				let i = index as usize * 3;
				let rgb = u32::from_be_bytes([255, palette[i], palette[i + 1], palette[i + 2]]);
				match rgb {
					0xffff00ff | 0xff00ff00 => 0,
					_ => rgb,
				}
			})
			.collect();
		Ok(Self {
			width: w.into(),
			height: h.into(),
			pixels,
		})
	}
}

struct Canvas<'a> {
	visible: Rect,
	pixels: &'a mut [u32],
	stride: usize,
	clip: Rect,
}

impl Canvas<'_> {
	fn fill(&mut self, color: u32) {
		for y in self.clip.top..self.clip.bottom {
			let start = y as usize * self.stride + self.clip.left as usize;
			let row = &mut self.pixels[start..][..self.clip.width() as usize];
			if color == 0 || color >> 24 == 255 {
				row.fill(color);
			} else {
				for p in row {
					over(p, color);
				}
			}
		}
	}

	fn glyph(&mut self, x: i32, y: i32, width: i32, data: &[u8], color: u32) {
		for (dy, row) in data.chunks_exact(width as usize).enumerate() {
			let y = y + dy as i32;
			if y < self.clip.top || y >= self.clip.bottom {
				continue;
			}
			for (dx, &a) in row.iter().enumerate() {
				let x = x + dx as i32;
				if a != 0 && x >= self.clip.left && x < self.clip.right {
					over(
						&mut self.pixels[y as usize * self.stride + x as usize],
						(color & 0xffffff) | ((a as u32) << 24),
					);
				}
			}
		}
	}

	fn draw(&mut self, pic: &Picture, source: Rect, area: Rect) {
		let s = source.intersect(Rect::sized(0, 0, pic.width, pic.height));
		if s.empty() {
			return;
		}
		let axis = |pos, total, start, len| {
			let v = (((pos as i64 * 2 + 1) * len as i64 * 128 / total as i64) - 128)
				.clamp(0, (len as i64 - 1) * 256) as usize;
			let a = start as usize + (v >> 8);
			(a, (a + 1).min((start + len - 1) as usize), (v & 255) as u32)
		};
		let xs: Vec<_> = (self.clip.left..self.clip.right)
			.map(|x| axis(x - area.left, area.width(), s.left, s.width()))
			.collect();
		for y in self.clip.top..self.clip.bottom {
			let (a, b, fy) = axis(y - area.top, area.height(), s.top, s.height());
			let t = &pic.pixels[a * pic.width as usize..];
			let u = &pic.pixels[b * pic.width as usize..];
			let start = y as usize * self.stride + self.clip.left as usize;
			for (p, &(x, right, fx)) in self.pixels[start..].iter_mut().zip(&xs) {
				let color = mix(mix(t[x], t[right], fx), mix(u[x], u[right], fx), fy);
				over(p, color);
			}
		}
	}
}

fn mix(a: u32, b: u32, amount: u32) -> u32 {
	let pair = |x: u32, y: u32| {
		(((x & 0xff00ff) * (256 - amount) + (y & 0xff00ff) * amount) >> 8) & 0xff00ff
	};
	pair(a, b) | (pair(a >> 8, b >> 8) << 8)
}

fn over(dst: &mut u32, color: u32) {
	let a = color >> 24;
	if a == 0 {
		return;
	}
	if a == 255 || *dst >> 24 == 0 {
		*dst = color;
		return;
	}
	let alpha = a + ((*dst >> 24) * (255 - a) + 127) / 255;
	*dst = (alpha << 24) | (mix(*dst, color, a * 256 / alpha) & 0xffffff);
}

#[cfg(test)]
mod tests {
	use super::*;
	use Face::{Bold, Italic, Regular};

	#[test]
	fn script_choices_only_emphasize_the_marked_text() {
		let choices = ["They [are] wrong", "No"];
		let faces = choices.map(|source| {
			let caption = Caption::script(source);
			let bytes = cp1252::from_utf8(caption.text.as_bytes());
			caption
				.line(&bytes, Bold)
				.runs()
				.map(|(face, _)| face)
				.collect::<Vec<_>>()
		});
		assert_eq!(faces, [vec![Regular, Italic, Regular], vec![Regular]]);
	}

	#[test]
	fn splitting_a_caption_keeps_accents_and_emphasis_on_the_right_letters() {
		let mut title = Caption::script("Häme [one two]|{ten}");
		let mut extra = title.split_column();
		extra.push_plain("  ×2");
		let bytes = cp1252::from_utf8(title.text.as_bytes());
		let (first, second) = title.line(&bytes, Bold).split(8);
		assert_eq!(
			first.runs().collect::<Vec<_>>(),
			[
				(Regular, b"H\xe4me ".as_slice()),
				(Italic, b"one".as_slice())
			]
		);
		assert_eq!(
			second.runs().collect::<Vec<_>>(),
			[(Italic, b"two".as_slice())]
		);
		let bytes = cp1252::from_utf8(extra.text.as_bytes());
		assert_eq!(
			extra.line(&bytes, Regular).runs().collect::<Vec<_>>(),
			[(Bold, b"ten".as_slice()), (Regular, b"  \xd72".as_slice())]
		);
	}
}
