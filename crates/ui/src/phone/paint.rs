//! Touch artwork lives outside the game's surfaces. A retained list lets
//! the map animate under the controls without re-rasterizing any type.
use std::collections::HashMap;
use std::io::{self, BufReader};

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

#[derive(Clone, Copy, PartialEq, Eq)]
pub struct TextStyle {
	pub size: i32,
	pub bold: bool,
	pub color: u32,
	pub align: Align,
}

#[derive(PartialEq, Eq)]
pub enum Paint {
	Cutout,
	Fill(u32),
	Image(Art, Rect),
	Snapshot(std::sync::Arc<Picture>),
	Label(String, TextStyle),
}

#[derive(PartialEq, Eq)]
pub struct Element {
	pub area: Rect,
	pub clip: Rect,
	pub paint: Paint,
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
		.map(|e| e.area.intersect(e.clip))
		.reduce(Rect::union)
}

#[derive(Default)]
pub struct Assets {
	images: HashMap<Art, Picture>,
	fonts: HashMap<(i32, bool), Font>,
}

impl Drop for Assets {
	fn drop(&mut self) {
		for font in self.fonts.values() {
			text::destroy(*font);
		}
	}
}

impl Assets {
	pub fn wrap(&mut self, label: &str, width: i32, size: i32, bold: bool) -> Vec<String> {
		let mut lines = Vec::new();
		for line in label.split('\n') {
			let mut part = String::new();
			for word in line.split_whitespace() {
				let at = part.len();
				if at != 0 {
					part.push(' ');
				}
				part.push_str(word);
				if self.measure(&part, size, bold) > width {
					if at != 0 {
						part.truncate(at);
						lines.push(std::mem::take(&mut part));
						part.push_str(word);
					}
					if self.measure(&part, size, bold) > width {
						part.clear();
						for ch in word.chars() {
							part.push(ch);
							if self.measure(&part, size, bold) > width && part.len() > ch.len_utf8()
							{
								part.pop();
								lines.push(std::mem::take(&mut part));
								part.push(ch);
							}
						}
					}
				}
			}
			lines.push(part);
		}
		lines
	}
}

impl Assets {
	// Measure the two lines in the game font. A long player or city
	// name can be a single word, sometimes followed by a short count.
	fn word_break(&mut self, label: &str, size: i32, bold: bool) -> Option<(usize, i32)> {
		label
			.match_indices(' ')
			.filter(|&(i, _)| i > 0 && !label[i + 1..].trim().is_empty())
			.map(|(i, _)| {
				let first = self.measure(&label[..i], size, bold);
				let second = self.measure(label[i..].trim_start(), size, bold);
				(i, first.max(second))
			})
			.min_by_key(|&(_, w)| w)
	}

	pub fn two_line_width(&mut self, label: &str, size: i32, bold: bool) -> i32 {
		self.word_break(label, size, bold)
			.map_or_else(|| self.measure(label, size, bold), |(_, w)| w)
	}

	fn line_break(&mut self, label: &str, width: i32, bold: bool) -> Option<usize> {
		if let Some((at, w)) = self.word_break(label, 14, bold) {
			if w <= width {
				return Some(at);
			}
			if let Some((at, w)) = self.word_break(label, 12, bold)
				&& w <= width
			{
				return Some(at);
			}
		} else if self.measure(label, 12, bold) <= width {
			return None;
		}
		let half = self.measure(label, 14, bold) / 2;
		label
			.char_indices()
			.skip(1)
			.map(|(i, _)| i)
			.min_by_key(|&i| self.measure(&label[..i], 14, bold).abs_diff(half))
	}

	fn label(&mut self, canvas: &mut Canvas<'_>, area: Rect, label: &str, style: TextStyle) {
		let TextStyle {
			size,
			bold,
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
		let mut bytes = cp1252::from_utf8(label.as_bytes());
		let mut height = size;
		let mut font = self.font(height, bold);
		let mut width = text::measure(font, &bytes);
		while width > area.width() && height > 12 {
			height -= 1;
			font = self.font(height, bold);
			width = text::measure(font, &bytes);
		}
		if width > area.width() {
			let dots = text::measure(font, b"\x85");
			while !bytes.is_empty() && width + dots > area.width() {
				width -= text::measure(font, &[bytes.pop().unwrap()]);
			}
			bytes.push(0x85);
			width += dots;
		}
		let metrics = text::metrics(font);
		let baseline = (area.top + area.bottom + metrics.ascent - metrics.descent) / 2;
		let x = match align {
			Align::Left => area.left,
			Align::Center => (area.left + area.right - width) / 2,
			Align::Right => area.right - width,
		};
		text::coverage(font, &bytes, |dx, dy, stride, coverage| {
			canvas.glyph(x + dx, baseline + dy, stride, coverage, color);
		});
	}

	fn font(&mut self, size: i32, bold: bool) -> Font {
		*self.fonts.entry((size, bold)).or_insert_with(|| {
			let font = text::create(b"Lucida Sans", size * SCALE, bold, false, false);
			text::complete_cp1252(font);
			font
		})
	}

	// EditBox offsets are bytes in the original code page. Round
	// cumulative advances so a tap at the end of a long line stays
	// aligned with the last glyph.
	pub fn caret_positions(&mut self, value: &str, size: i32) -> Vec<i32> {
		let font = self.font(size, false);
		let mut pen = 0;
		let mut stops = vec![0];
		for byte in cp1252::from_utf8(value.as_bytes()) {
			pen += text::measure(font, &[byte]);
			stops.push((pen + SCALE - 1) / SCALE);
		}
		stops
	}

	pub fn measure(&mut self, label: &str, size: i32, bold: bool) -> i32 {
		let width = text::measure(self.font(size, bold), &cp1252::from_utf8(label.as_bytes()));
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
			let visible = scaled(element.clip).intersect(size.rect()).intersect(area);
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
				Paint::Label(label, style) => {
					let height = style.size.min(area.height() / (2 * SCALE) - 2).min(16);
					if height >= 14 && self.measure(label, 14, style.bold) * SCALE > area.width() {
						// Long orders, scenario filenames and diplomatic
						// replies often fit a second line at normal size.
						if let Some(at) = self.line_break(label, area.width() / SCALE, style.bold) {
							let h = area.height() / 2;
							let first = Rect::sized(area.left, area.top, area.width(), h);
							let second = Rect::sized(area.left, first.bottom, area.width(), h);
							let two_lines = TextStyle {
								size: height,
								..*style
							};
							self.label(&mut canvas, first, label[..at].trim_end(), two_lines);
							self.label(&mut canvas, second, label[at..].trim_start(), two_lines);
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
		let cut = es.jgl_state.sprites.get(sprite.jgl_sprite?)?;
		if cut.bits != 8 || cut.pitch <= 0 || sprite.width <= 0 || sprite.height <= 0 {
			return None;
		}
		let palette = es.jgl_state.palettes.get(cut.palette?)?.rgb555_table();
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
