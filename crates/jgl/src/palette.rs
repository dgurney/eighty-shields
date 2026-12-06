//! jgl.dll's palette object (vtable 0x10068938, 0x820 bytes, made by
//! graphsy slot 0x78, 0x1003bf80, and its constructor 0x1003cee0): a
//! LOGPALETTE of 256 entries, and the tables that turn an entry's index
//! into the pixel of a 16-bit surface, rebuilt when the palette's serial
//! number changes.

use civ3_base::{Fields, Handle, Vtable};

use crate::object::{Object, ObjectRef};
use crate::state::JglState;

/// A PALETTEENTRY.
#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct PaletteEntry {
	pub red: u8,
	pub green: u8,
	pub blue: u8,
	pub flags: u8,
}

/// The exe's palette (`civ3::Palette`), which holds a jgl palette, as jgl
/// calls it: its slot 0 creates the jgl palette, and its +4 keeps it, which
/// the jgl palette's destructor clears. The engine's palette implements it.
pub trait PaletteHolder {
	/// Its vtable's slot 0 (`civ3::Palette::make_palette`): its jgl palette
	/// made, through graphsy's slot 0x78.
	fn make_palette(&mut self, jgl: &mut JglState) -> u32;
	/// Its +4 (`civ3::Palette::jgl_palette`): its jgl palette, or none.
	fn jgl_palette(&mut self) -> &mut Option<PaletteRef>;
}

/// What jgl's draws read of graphsy's global palette holder
/// (`JglState::global_palette_holder`): none, or its jgl palette, which may
/// be none.
pub type Global = Option<Option<PaletteRef>>;

/// The global palette holder as the draws read it.
pub fn global_palette(holder: Option<&mut dyn PaletteHolder>) -> Global {
	holder.map(|holder| *holder.jgl_palette())
}

/// The jgl palette of the global holder, which the original takes without
/// asking whether there is a holder: none is the null pointer it reads
/// through, which ends the game.
pub(crate) fn global_jgl_palette(global: Global) -> Option<PaletteRef> {
	global.expect("graphsy's global palette is made before any draw")
}

/// The RGB555 table of the palette `palette`, as the draws index it.
pub(crate) fn rgb555(jgl: &JglState, palette: PaletteRef) -> [u16; 256] {
	*jgl.palettes
		.get(palette)
		.expect("a palette drawn with is live")
		.rgb555_table()
}

/// The exe's palettes as jgl names them: an engine palette, which jgl
/// cannot name, by its handle in the engine's arena.
pub enum PaletteHolderObject {}
pub type PaletteHolderId = Handle<PaletteHolderObject>;

/// The slots of a palette's vtable that the exe calls.
pub mod palette_slot {
	/// (): no serial number
	pub const invalidate: u32 = 0x08;
	/// (): the address of its rgb555 table
	pub const rgb555: u32 = 0x18;
	/// (): the address of its rgb565 table
	pub const rgb565: u32 = 0x1c;
	/// (index): the address of jgl's triple of its red, green and blue
	pub const entry_rgb: u32 = 0x20;
}

#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct Palette {
	pub vtable: Vtable,
	/// The constructor leaves it.
	pub unknown_04: u32,
	/// The LOGPALETTE that CreatePalette is given (0x1003d220).
	pub version: u16,
	pub count: u16,
	pub entries: [PaletteEntry; 256],
	/// Each entry as an RGB555 and as an RGB565 pixel.
	pub rgb555: [u16; 256],
	pub rgb565: [u16; 256],
	/// What the constructor is given (graphsy slot 0x78's argument).
	#[hash(skip)]
	pub holder: Option<PaletteHolderId>,
	/// A new number whenever the entries change (0x1003cfb0), and the number
	/// the tables were built for.
	pub serial: u32,
	pub tables_serial: u32,
	/// The QueryPerformanceCounter value the serial number is made from.
	pub counter_low: u32,
	pub counter_high: u32,
}
pub type PaletteRef = Handle<Palette>;

impl Default for Palette {
	fn default() -> Self {
		Self {
			vtable: Vtable::NONE,
			unknown_04: 0,
			version: 0,
			count: 0,
			entries: [PaletteEntry::default(); 256],
			rgb555: [0; 256],
			rgb565: [0; 256],
			holder: None,
			serial: 0,
			tables_serial: 0,
			counter_low: 0,
			counter_high: 0,
		}
	}
}

/// An RGBQUAD: blue first, as the system palette gives its colours.
#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Rgbquad {
	pub blue: u8,
	pub green: u8,
	pub red: u8,
	pub reserved: u8,
}

const fn quad(blue: u8, green: u8, red: u8) -> Rgbquad {
	Rgbquad {
		blue,
		green,
		red,
		reserved: 0,
	}
}

civ3_base::jgl_literal!(
	/// The Windows system palette's first ten colours, which with the last
	/// ten bracket the default palette (palette slot 0x04, 0x1003d090) and,
	/// in the original, graphsy's global palette (0x1003d220).
	pub system_colours_first: [Rgbquad; 10] = [
		quad(0x00, 0x00, 0x00),
		quad(0x00, 0x00, 0x80),
		quad(0x00, 0x80, 0x00),
		quad(0x00, 0x80, 0x80),
		quad(0x80, 0x00, 0x00),
		quad(0x80, 0x00, 0x80),
		quad(0x80, 0x80, 0x00),
		quad(0xc0, 0xc0, 0xc0),
		quad(0xc0, 0xdc, 0xc0),
		quad(0xf0, 0xca, 0xa6),
	]
);
civ3_base::jgl_literal!(
	/// The system palette's last ten colours.
	pub system_colours_last: [Rgbquad; 10] = [
		quad(0xf0, 0xfb, 0xff),
		quad(0xa4, 0xa0, 0xa0),
		quad(0x80, 0x80, 0x80),
		quad(0x00, 0x00, 0xff),
		quad(0x00, 0xff, 0x00),
		quad(0x00, 0xff, 0xff),
		quad(0xff, 0x00, 0x00),
		quad(0xff, 0x00, 0xff),
		quad(0xff, 0xff, 0x00),
		quad(0xff, 0xff, 0xff),
	]
);

// An entry's flags: the system palette's colours are not collapsed, nor the
// rest, which can also be animated; the two pairs of explicit entries name
// the system palette's indices in their red.
const no_collapse: u8 = 4;
const reserved_no_collapse: u8 = 5;
const explicit_index: u8 = 2;

fn set(e: &mut PaletteEntry, red: u8, green: u8, blue: u8, flags: u8) {
	e.red = red;
	e.green = green;
	e.blue = blue;
	e.flags = flags;
}

/// Rebuilds the tables of 16-bit pixels from the entries, unless they were
/// built for the palette's serial number already: the top five bits of
/// red, green and blue (the top six of green for RGB565).
pub fn update_tables(palette: &mut Palette) -> u32 {
	let serial = palette.serial;
	if palette.tables_serial == serial {
		return 0;
	}
	palette.tables_serial = serial;
	for i in 0..256 {
		let e = palette.entries[i];
		let (red, green, blue) = (u32::from(e.red), u32::from(e.green), u32::from(e.blue));
		palette.rgb555[i] = ((red >> 3) << 10 | (green >> 3) << 5 | blue >> 3) as u16;
		palette.rgb565[i] = ((red >> 3) << 11 | (green >> 2) << 5 | blue >> 3) as u16;
	}
	0
}

civ3_base::jgl_literal!(
	/// 1/32768, the scale of the draws' fractions.
	random_scale: f64 = 1.0 / 32768.0
);

/// The C runtime's rand() as jgl.dll has it on a seed of its own
/// (0x10001580): the seed stepped, and its bits 16 to 30 as a fraction, on
/// the x87; then that fraction of `n` (its low 16 bits), cut by _ftol
/// (0x100015b0, which the serial number's draw calls).
pub fn random_below(seed: &mut u32, n: u32) -> u32 {
	let s = *seed * 0x41c6_4e6d + 0x3039;
	*seed = s;
	let scale = *random_scale.get();
	let v = (f64::from(((s >> 16) & 0x7fff) as i32) * scale) * f64::from((n & 0xffff) as i32);
	civ3_base::x86::ftol(v) as u32
}

impl Palette {
	/// The constructor (0x1003cee0, of graphsy slot 0x78) of the palette at
	/// `palette`, which the arena holds zeroed: the base's, then its own,
	/// of `holder`'s, with no entries and no serial number.
	pub fn construct(jgl: &mut JglState, palette: PaletteRef, holder: Option<PaletteHolderId>) {
		Object::construct(jgl, ObjectRef::Palette(palette));
		let p = live(jgl, palette);
		p.vtable = civ3_base::jgl_vtable!(palette_vtable);
		p.holder = holder;
		p.version = 0;
		p.count = 0;
		p.serial = 0;
		p.tables_serial = 0;
	}

	/// The destructor (0x1003cf30): the holder's pointer to it cleared
	/// (`holder` is the palette's holder, resolved by the caller), its
	/// serial number dropped, then the base's. The original stores its
	/// abstract base's vtable (0x1006895c) before the base's destructor,
	/// which stores its own over it before anything reads it.
	pub fn destruct(
		jgl: &mut JglState,
		palette: PaletteRef,
		holder: Option<&mut dyn PaletteHolder>,
	) {
		let p = live(jgl, palette);
		if p.holder.is_some()
			&& let Some(holder) = holder
		{
			*holder.jgl_palette() = None;
		}
		p.invalidate();
		Object::destruct(jgl, ObjectRef::Palette(palette));
	}

	/// A new serial number for the palette, after a change of its entries
	/// (0x1003cfb0), and its tables rebuilt: drawn from the performance
	/// counter, whose query advances the deterministic mode's virtual
	/// clock, so it is called as the original calls it, once for each
	/// change. Never 0.
	pub fn renew(&mut self) -> u32 {
		// The seed is the original's local, which the draw steps in place.
		self.serial = 0;
		let ticks = civ3_core::timer::counter() as u64;
		self.counter_low = ticks as u32;
		self.counter_high = (ticks >> 32) as u32;
		let mut seed = self.counter_low;
		if self.serial == 0 {
			loop {
				let serial = random_below(&mut seed, 0xffff) & 0xffff;
				self.serial = serial;
				if serial != 0 {
					break;
				}
			}
		}
		update_tables(self)
	}

	/// Its entries as a DIB section's colour table (0x1003d3a0): 256
	/// RGBQUADs into `quads`, each reserved byte 0.
	pub fn colour_table(&self, quads: &mut [u32; 256]) {
		for (quad, e) in quads.iter_mut().zip(&self.entries) {
			*quad = u32::from(e.blue) | u32::from(e.green) << 8 | u32::from(e.red) << 16;
		}
	}

	/// Slot 0x0c: the global Windows palette's entries 10 to 245 animated
	/// to these, where there is one (graphsy's, 0x1003d220): 1,
	/// AnimatePalette's success, or 0 for none. Windows palettes change no
	/// pixel of the game's 16-bit display.
	pub fn do_animate(jgl: &mut JglState, _palette: PaletteRef) -> u32 {
		jgl.global_palette_made
	}

	/// Slot 0x00: the palette destroyed, and freed for bit 0 of `flags`.
	pub fn do_delete_object(
		jgl: &mut JglState,
		palette: PaletteRef,
		flags: u32,
		holder: Option<&mut dyn PaletteHolder>,
	) -> Option<PaletteRef> {
		Self::destruct(jgl, palette, holder);
		if flags & 1 != 0 {
			crate::crt::operator_delete(jgl.palettes.remove(palette));
		}
		Some(palette)
	}

	/// Slot 0x10: `count` entries from `first` copied out as RGB triples, as
	/// many as `out` holds (those past the 256 black).
	pub fn do_get_entries(&self, out: &mut [u8], first: u32, count: i32) -> u32 {
		let mut at = 0;
		let mut k = 0u32;
		let mut n = count;
		while n > 0 {
			let Some(triple) = out.get_mut(at..at + 3) else {
				break;
			};
			let e = entry(&self.entries, first + k);
			triple.copy_from_slice(&[e.red, e.green, e.blue]);
			n -= 1;
			k += 1;
			at += 3;
		}
		0
	}

	/// Slot 0x04: the default palette, as a Windows palette that the
	/// system's twenty colours bracket: those (the first and last ten,
	/// swapped from the system's RGBQUADs), a grey ramp in between, and in
	/// entries 8, 9, 246 and 247 the explicit system indices that the
	/// original writes over them.
	pub fn do_reset(&mut self) -> u32 {
		self.invalidate();
		for k in 0..10 {
			let first = system_colours_first.get()[k];
			let last = system_colours_last.get()[k];
			set(
				&mut self.entries[k],
				first.red,
				first.green,
				first.blue,
				no_collapse,
			);
			set(
				&mut self.entries[246 + k],
				last.red,
				last.green,
				last.blue,
				no_collapse,
			);
		}
		for i in 10..246 {
			let v = i as u8;
			set(&mut self.entries[i], v, v, v, reserved_no_collapse);
		}
		for k in 0..2u8 {
			set(
				&mut self.entries[usize::from(8 + k)],
				8 + k,
				0,
				0,
				explicit_index,
			);
			set(
				&mut self.entries[usize::from(246 + k)],
				k.wrapping_sub(0xb),
				0,
				0,
				explicit_index,
			);
		}
		self.renew();
		0
	}

	/// Slot 0x14: `count` entries from `first` set from RGB triples, as many
	/// as `input` holds (none past the 256), and a new serial number.
	pub fn do_set_entries(&mut self, input: &[u8], first: u32, count: i32) -> u32 {
		let mut at = 0;
		let mut k = 0u32;
		let mut n = count;
		while n > 0 {
			let Some(triple) = input.get(at..at + 3) else {
				break;
			};
			if let Some(e) = self.entries.get_mut((first + k) as i32 as usize) {
				e.red = triple[0];
				e.green = triple[1];
				e.blue = triple[2];
			}
			n -= 1;
			k += 1;
			at += 3;
		}
		self.renew();
		0
	}

	/// Slot 0x20: an entry's red, green and blue, in jgl's static triple
	/// (`JglState::entry_rgb`), which the caller reads through the address
	/// it returns.
	pub fn entry_colour(jgl: &mut JglState, palette: PaletteRef, index: u32) -> [u8; 3] {
		let e = entry(&live(jgl, palette).entries, index);
		jgl.entry_rgb = [e.red, e.green, e.blue];
		jgl.entry_rgb
	}

	/// Slot 0x08: no serial number, so that the next tables are built
	/// afresh.
	pub fn invalidate(&mut self) -> u32 {
		self.serial = 0;
		self.tables_serial = 0;
		0
	}

	/// Slot 0x18: its table of RGB555 pixels.
	pub fn rgb555_table(&self) -> &[u16; 256] {
		&self.rgb555
	}

	/// Slot 0x1c: its table of RGB565 pixels.
	pub fn rgb565_table(&self) -> &[u16; 256] {
		&self.rgb565
	}
}

/// Entry `index` of 256, as the slots take it (a signed index); past them,
/// where the original reads the palette's tables and the fields after them,
/// and past the object, black.
fn entry(entries: &[PaletteEntry; 256], index: u32) -> PaletteEntry {
	entries
		.get(index as i32 as usize)
		.copied()
		.unwrap_or_default()
}

fn live(jgl: &mut JglState, palette: PaletteRef) -> &mut Palette {
	jgl.palettes
		.get_mut(palette)
		.expect("a palette in use is live")
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layout() {
		assert_eq!(PaletteEntry::LAYOUT.size, 4);
		assert_eq!(Rgbquad::LAYOUT.size, 4);
		assert_eq!(Palette::LAYOUT.size, 0x820);
		assert_eq!(civ3_base::original_offset!(Palette, "entries"), 0x0c);
		assert_eq!(civ3_base::original_offset!(Palette, "holder"), 0x80c);
		assert_eq!(system_colours_last.address, 0x1006_8910);
	}
}
