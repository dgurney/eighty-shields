//! Drawing surfaces: the game's pictures of 8 or 16 bits a pixel, which its
//! own code draws into, copied between surfaces and to the game's window, and
//! written on in the fonts of `text`.
//!
//! A surface is a number, as the game keeps it in a 32-bit field: 0 for none.
//! Each surface made has a number of its own, never given again, so a
//! destroyed one stays unknown.

use std::sync::Mutex;

use civ3_core::log::fatal;

use crate::Rect;
use crate::present::{Screen, charge_window_blit as charge};
use crate::renderer::{lending, renderer};
use crate::surfaces::{Surface, order};
use crate::text::Font;

pub type Handle = u32;

// A text colour: red, green and blue, or (`indexed`) an entry of an 8-bit
// surface's colour table, entry 0 for an index past the table's end. On a
// 16-bit surface an indexed colour is black, whatever the index, as Windows
// draws a DIBINDEX colour on a surface without a colour table.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Color {
	pub red: u8,
	pub green: u8,
	pub blue: u8,
	pub indexed: bool,
	pub index: u16,
}

// The shape of a surface's pixels: rows from the top, `stride` bytes each (a
// whole number of 4-byte words), of `bpp` bits a pixel; 16-bit pixels are
// little-endian RGB555.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct PixelLayout {
	pub width: i32,
	pub height: i32,
	pub bpp: u32,
	pub stride: usize,
}

// Where a present lands: `area` of the game's window (its place on the
// screen `frame`) copied from the source at (`source_x`, `source_y`), within
// `painting` while the window is painted; `visible` where a presenter shows
// the screen (otherwise 16-bit rows wait for a reader, converted only when
// something reads the screen).
#[derive(Clone, Copy, Debug, Default)]
pub struct Placement {
	pub area: Rect,
	pub frame: Rect,
	pub painting: Rect,
	pub painting_active: bool,
	pub source_x: i32,
	pub source_y: i32,
	pub visible: bool,
}

// What a present did: whether the source exists, the part of the screen it
// changed, and the area of the window's blit, which its modelled cost is
// charged by.
#[derive(Clone, Copy, Debug, Default)]
pub struct Presentation {
	pub found: bool,
	pub damage: Rect,
	pub charged_area: u64,
}

fn layout_of(surface: &Surface) -> PixelLayout {
	PixelLayout {
		width: surface.layout.size.right,
		height: surface.layout.size.bottom,
		bpp: if surface.layout.palette.is_some() {
			8
		} else {
			16
		},
		stride: surface.layout.stride,
	}
}

// A surface of `width` x `height` pixels of `bpp` (8 or 16) bits, all 0. An
// 8-bit one has the colour table `colors` (0x00RRGGBB, as many as it gives up
// to 256). Drawing reaches all of it, and its text is black in the system
// font. 0 where there is no memory for it.
pub fn create(width: i32, height: i32, bpp: u32, colors: &[u32]) -> Handle {
	let Some(mut surface) = Surface::new(width, height, bpp, colors) else {
		return 0;
	};
	let mut renderer = renderer();
	surface.font = renderer.fonts.system();
	renderer.surfaces.insert(surface)
}

pub fn destroy(surface: Handle) {
	renderer().surfaces.entries.remove(&surface);
}

// Drawing on the surface (copies to it, text) limited to `clip` within it.
pub fn set_clip(surface: Handle, clip: Rect) {
	if let Some(surface) = renderer().surfaces.entries.get_mut(&surface) {
		surface.layout.clip = surface.layout.size.intersect(clip);
	}
}

pub fn reset_clip(surface: Handle) {
	if let Some(surface) = renderer().surfaces.entries.get_mut(&surface) {
		surface.layout.clip = surface.layout.size;
	}
}

// An 8-bit surface's colour table from its first entry; a 16-bit surface has
// none.
pub fn set_palette(surface: Handle, colors: &[u32]) {
	if let Some(surface) = renderer().surfaces.entries.get_mut(&surface) {
		surface.set_palette(colors);
	}
}

// `from` of `source` copied to `to` of `destination`, as far as its clip
// allows, stretched where the sizes differ: shrinking keeps the bitwise AND
// of the pixels it drops (Windows' BLACKONWHITE), growing repeats them. A
// surface copied onto itself copies as if through a copy of the source.
pub fn blit(destination: Handle, mut to: Rect, source: Handle, mut from: Rect) {
	let mut renderer = renderer();
	let surfaces = &mut renderer.surfaces.entries;
	if destination == source {
		if let Some(surface) = surfaces.get_mut(&source) {
			order(&mut to, &mut from);
			surface.blit_self(to, from);
		}
	} else if let [Some(dst), Some(src)] = surfaces.get_disjoint_mut([&destination, &source]) {
		order(&mut to, &mut from);
		dst.blit(to, src, from);
	}
}

// The surface's text in `font`; a font that does not exist leaves the
// surface's font as it was.
pub fn set_font(surface: Handle, font: Font) {
	let mut renderer = renderer();
	if renderer.fonts.handles.entries.contains_key(&font)
		&& let Some(surface) = renderer.surfaces.entries.get_mut(&surface)
	{
		surface.font = font;
	}
}

pub fn set_text_color(surface: Handle, color: Color) {
	if let Some(surface) = renderer().surfaces.entries.get_mut(&surface) {
		surface.color = color;
	}
}

// `text` (code page 1252) drawn over what is there, its baseline's left end
// at (x, y). Nothing where the surface's font no longer exists.
pub fn draw_text(surface: Handle, x: i32, y: i32, text: &[u8]) {
	let mut renderer = renderer();
	let renderer = &mut *renderer;
	if let Some(surface) = renderer.surfaces.entries.get_mut(&surface)
		&& let Some(font) = renderer.fonts.instance(surface.font)
	{
		font.draw(surface, x, y, text);
	}
}

// The surface's pixels lent to `draw` for as long as it runs, as the game's
// own drawing code reaches them; None where there is no such surface. `draw`
// must not call the renderer, which is the game's end.
pub fn with_pixels<T>(
	surface: Handle,
	draw: impl FnOnce(&mut [u8], PixelLayout) -> T,
) -> Option<T> {
	lending(|renderer| {
		let surface = renderer.surfaces.entries.get_mut(&surface)?;
		let layout = layout_of(surface);
		Some(draw(&mut surface.pixels, layout))
	})
}

// Two surfaces' pixels lent at once, the first to write and the second to
// read, for the game's copies between them; None where either is missing.
// The same surface twice is the game's end: with_pixels lends one.
pub fn with_two_pixels<T>(
	destination: Handle,
	source: Handle,
	draw: impl FnOnce(&mut [u8], PixelLayout, &[u8], PixelLayout) -> T,
) -> Option<T> {
	if destination == source {
		fatal(format_args!(
			"surface::with_two_pixels({destination:08x}): the same surface twice"
		));
	}
	lending(|renderer| {
		let [Some(dst), Some(src)] = renderer
			.surfaces
			.entries
			.get_disjoint_mut([&destination, &source])
		else {
			return None;
		};
		let (dst_layout, src_layout) = (layout_of(dst), layout_of(src));
		Some(draw(&mut dst.pixels, dst_layout, &src.pixels, src_layout))
	})
}

// The renderer's part of a present of `source` into the screen buffer
// (`width` x `height`, 0x00RRGGBB): the copy, and what it changed. The window
// presents the frame and charges the blit.
pub fn present(
	source: Handle,
	placement: Placement,
	screen: &mut [u32],
	width: usize,
	height: usize,
) -> Presentation {
	let mut renderer = renderer();
	let renderer = &mut *renderer;
	let Some(surface) = renderer.surfaces.entries.get(&source) else {
		return Presentation::default();
	};
	renderer.waiting.present(
		surface,
		placement,
		Screen {
			pixels: screen,
			width,
			height,
		},
	)
}

// The 16-bit rows that headless presents queued, resolved before a screen
// read.
pub fn convert_waiting(screen: &mut [u32], width: usize, height: usize) {
	renderer().waiting.convert(&mut Screen {
		pixels: screen,
		width,
		height,
	});
}

// A mode change cleared the screen and discarded its queued rows.
pub fn forget_waiting() {
	renderer().waiting.forget();
}

// The modelled cost of a blit of `area` pixels to the window, against the
// screen's `screen_area`, at `update_rate` full-window blits a second: the
// microseconds the game thread spends in it.
pub fn charge_window_blit(area: u64, screen_area: u64, update_rate: u32) -> u64 {
	static DEADLINE: Mutex<u64> = Mutex::new(0);
	charge(
		&mut DEADLINE.lock().unwrap(),
		area,
		screen_area,
		update_rate,
	)
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn pixels_are_lent_with_their_layout() {
		let surface = create(3, 2, 8, &[0x112233]);
		assert_ne!(surface, 0);
		let layout = with_pixels(surface, |pixels, layout| {
			pixels[1] = 7;
			assert_eq!(pixels.len(), layout.stride * 2);
			layout
		})
		.unwrap();
		assert_eq!(
			layout,
			PixelLayout {
				width: 3,
				height: 2,
				bpp: 8,
				stride: 4,
			}
		);
		let other = create(3, 2, 8, &[]);
		with_two_pixels(other, surface, |dst, _, src, _| dst[0] = src[1]).unwrap();
		assert_eq!(with_pixels(other, |pixels, _| pixels[0]), Some(7));
		destroy(surface);
		assert!(with_pixels(surface, |_, _| ()).is_none());
		destroy(other);
	}
}
