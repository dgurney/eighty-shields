//! The explosions' shade tables: for each 16-bit colour, its shades at 15
//! brightnesses, then its blends toward each of up to 16 of a palette's
//! colours.

use crate::flc::Civ3Palette;
use crate::graphics::surface::delete_palette;
use crate::pcx::{Buffer, BufferOwner};

/// The palette's colours that the blends go toward: the first 16 that are
/// not the PCX's transparent blue (0, 0, 255).
const MOST_COLOURS: usize = 16;
/// The shades' tables before the blends'.
const SHADES: i32 = 15;

/// A colour of 8-bit components in the screen's format. The original asks
/// `JGLSys::screen_mask` (slot 0xb4) each time, which answers 0: RGB555.
fn pack(r: u32, g: u32, b: u32) -> u16 {
	((r >> 3) << 10 | (g >> 3) << 5 | b >> 3) as u16
}

#[derive(Clone, Copy, Default)]
struct Colour {
	index: i32,
	r: i32,
	g: i32,
	b: i32,
}

/// The tables' entries for every colour of 8-bit components a multiple of
/// 8: table `table`'s entry of the colour packed at (r, g, b), the value's
/// components `start` and `step` scaled by 256 (the shift's arithmetic as
/// the original's, of signed sums).
fn fill(out: &mut [u16], table: u32, step: i32, start: impl Fn(usize) -> i32) {
	let mut sr = start(0);
	for r in (0..0x100).step_by(8) {
		let mut sg = start(1);
		for g in (0..0x100).step_by(8) {
			let mut sb = start(2);
			for b in (0..0x100).step_by(8) {
				let at = pack(r, g, b);
				let v = pack(
					u32::from((sr >> 8) as u8),
					u32::from((sg >> 8) as u8),
					u32::from((sb >> 8) as u8),
				);
				out[(table + u32::from(at)) as usize] = v;
				sb += step;
			}
			sg += step;
		}
		sr += step;
	}
}

/// The tables of `rgb`'s colours, 0x10000 bytes each.
pub fn make_tables(rgb: Option<&[u8; 0x300]>) -> Vec<u16> {
	// Without a palette (a missing PCX file) the original reads its buffer
	// unset; it is taken to have no colours.
	let mut colours = [Colour::default(); MOST_COLOURS];
	let mut found = 0;
	if let Some(rgb) = rgb {
		for i in 0..0x100 {
			if found >= MOST_COLOURS {
				break;
			}
			let at = 3 * i;
			let (r, g, b) = (
				i32::from(rgb[at]),
				i32::from(rgb[at + 1]),
				i32::from(rgb[at + 2]),
			);
			if r == 0 && g == 0 && b == 0xff {
				continue;
			}
			colours[found] = Colour {
				index: i as i32,
				r,
				g,
				b,
			};
			found += 1;
		}
	}
	let tables = found as i32 + SHADES;
	let mut out = vec![0u16; (tables as usize) << 15];
	for k in 1..=SHADES {
		fill(&mut out, ((k - 1) as u32) << 15, 0x80 * k, |_| 0);
	}
	for t in SHADES..tables {
		let colour = colours[(t - SHADES) as usize];
		let weight = colour.index;
		let from = [colour.r * weight, colour.g * weight, colour.b * weight];
		fill(&mut out, (t as u32) << 15, (0x100 - weight) * 8, |i| {
			from[i]
		});
	}
	out
}

/// make(out, path): where `tables_out` has no tables yet, the tables made
/// from the PCX at `path`'s palette (the explosions'
/// Art\ExplosionPalette.pcx along the search path, the only caller's): 15
/// shades of every colour, from a sixteenth to fifteen sixteenths of it
/// (step k * 128), then for each of the palette's first 16 colours other
/// than (0, 0, 255) the blend from that colour weighted by its index toward
/// every colour weighted by 256 less it. 0x10000 bytes a table, of 16-bit
/// entries. The palette and the surface it is read with are the original's
/// frame's, whose destructors end them; the palette is in the engine
/// state's arena while it lives, as the reader takes it by its handle.
pub fn load_civ3_color_tables(
	owner: &mut dyn BufferOwner,
	tables_out: &mut Option<Vec<u16>>,
	path: &[u8],
) {
	if tables_out.is_some() {
		return;
	}
	let palette = owner.es().palettes.insert(Civ3Palette::new());
	let mut surface = Buffer::new(owner);
	let mut rgb = [0u8; 3 * Civ3Palette::ENTRIES as usize];
	surface.load_pcx(owner, path, Some(palette), 0, Civ3Palette::ENTRIES, 0);
	let es = owner.es();
	let jgl_palette = es.palettes[palette].jgl_palette;
	if let Some(colours) = jgl_palette {
		es.jgl_state.palettes[colours].get_entries(&mut rgb, 0, Civ3Palette::ENTRIES);
	}
	*tables_out = Some(make_tables(jgl_palette.map(|_| &rgb)));
	surface.destruct(owner);
	delete_palette(owner.es(), palette);
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn shades_and_blends() {
		let mut rgb = [0u8; 0x300];
		rgb[..6].copy_from_slice(&[0, 0, 0xff, 0xf8, 0x80, 0x08]);
		// Colour 0 is the transparent blue; 1 to 16 are blended toward.
		let tables = make_tables(Some(&rgb));
		assert_eq!(tables.len(), 31 << 15);
		// White at half brightness (table 7: step 0x400).
		let white = pack(0xf8, 0xf8, 0xf8) as usize;
		assert_eq!(tables[(7 << 15) + white], pack(0x7c, 0x7c, 0x7c));
		// Black blended toward colour 1, weighted 1 of 256.
		assert_eq!(tables[15 << 15], pack(0, 0, 0));
		assert_eq!(make_tables(None).len(), 15 << 15);
	}
}
