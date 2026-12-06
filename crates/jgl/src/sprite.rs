//! jgl.dll's sprites (vtable 0x10068440, 0x50 bytes, made by graphsy slot
//! 0x80 and its constructor 0x10007e80): a picture of 8-bit palette indices
//! or 16-bit pixels, drawn onto surfaces but where it has its key colour:
//! its lifecycle, pixel allocation, and accessors. Trimmed sprites
//! (`sprite_flag::trimmed`) never occur and their paths are omitted.

use civ3_base::{Arena, Fields, Handle, Vtable};

use crate::blit::Source;
use crate::graphsy::Graphsy;
use crate::object::{Object, ObjectRef};
use crate::palette::PaletteRef;
use crate::state::JglState;
use crate::surface::{PixelAt, Surface, SurfaceRef};

pub mod sprite_flag {
	/// Trimmed-row flag (0x10070d94 is always 0 in jgl.dll, so no sprite is
	/// ever trimmed).
	pub const trimmed: u32 = 0x1;
}

pub mod sprite_slot {
	/// (pixels, width, height, bits, flag, palette)
	pub const create: u32 = 0x04;
	/// (): its pixels freed
	pub const free: u32 = 0x08;
	/// (sprite): copies its pixels and metadata
	pub const copy: u32 = 0x0c;
	/// (palette or null)
	pub const set_palette: u32 = 0x10;
	/// (): its pixels
	pub const pixels: u32 = 0x20;
	/// (1): after its pixels were used, which does nothing
	pub const written: u32 = 0x24;
	/// (): its bits, 8 or 16
	pub const bits: u32 = 0x28;
	/// (surface, x, y, palette or null)
	pub const draw: u32 = 0x44;
	/// (alpha sprite, under, onto, x, y, palette or null)
	pub const draw_alpha: u32 = 0x50;
	/// (mask sprite, surface, x, y, palette or null)
	pub const draw_masked: u32 = 0x58;
	/// (surface, x, y, palette or null): index 0xfe drawn too
	pub const draw_direct: u32 = 0x5c;
	/// (surface, x, y, colour, palette or null): its shape in one colour
	pub const draw_keyed: u32 = 0x74;
	/// (surface, x, y, table, palette or null)
	pub const draw_shaded: u32 = 0x7c;
	/// (surface, x, y, table, palette or null)
	pub const draw_filtered: u32 = 0x84;
	/// (surface, x, y, level, palette or null, flag): blended with the
	/// surface's pixels
	pub const draw_translucent: u32 = 0x94;
	/// (under, onto, x, y, x and y scale, unit, shades, palette or null)
	pub const draw_blended_scaled: u32 = 0x88;
	/// (under, onto, x, y, shades, palette or null)
	pub const draw_blended: u32 = 0x8c;
}

/// Where a sprite's holder keeps it (`struct Sprite** holder`): the exe's
/// sprite's `jgl_sprite`, which jgl cannot name, by an identity the engine
/// gives.
pub enum SpriteHolderObject {}
pub type SpriteHolderId = Handle<SpriteHolderObject>;

/// A sprite's pixels: its own, from jgl's heap, or, for the sprite that a
/// surface's draw (surface slot 0x84) makes of the surface, that surface's,
/// which the sprite holds locked and does not free.
#[derive(Clone, Debug)]
pub enum SpritePixels {
	Heap(Vec<u8>),
	Surface(SurfaceRef),
}
civ3_base::pointer_layout!(SpritePixels);

#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct Sprite {
	pub vtable: Vtable,
	/// the constructor leaves it
	pub unknown_04: u32,
	pub unknown_08: u32,
	/// Where its holder keeps it, which the destructor clears.
	#[hash(skip)]
	pub holder: Option<SpriteHolderId>,
	/// The palette its 8-bit pixels index, or null for the global palette
	/// holder's (`JglState::global_palette_holder`).
	#[hash(skip)]
	pub palette: Option<PaletteRef>,
	#[hash(skip)]
	pub pixels: Option<SpritePixels>,
	pub flags: u32,
	/// a trimmed sprite's rows' runs
	#[hash(skip)]
	pub runs: Option<Vec<u8>>,
	/// 8 or 16
	pub bits: i32,
	/// of its pixels
	pub bytes: i32,
	/// A 16-bit sprite's key colour, which its draw leaves the surface's
	/// pixels under (its low 16 bits): a palette index where it is 0 or
	/// more, which each draw first turns into that index's pixel, a 16-bit
	/// value that is again an index for the next. Its shaded draw
	/// (`draw_shaded_16`) sets it to the index 0xff and reads it no more.
	pub key: i32,
	/// in pixels
	pub pitch: i32,
	pub width: i32,
	pub height: i32,
	/// a CRITICAL_SECTION
	pub lock: [u8; 0x18],
}
pub type SpriteRef = Handle<Sprite>;

const out_of_memory: u32 = 4;

pub(crate) fn live(jgl: &mut JglState, sprite: SpriteRef) -> &mut Sprite {
	jgl.sprites
		.get_mut(sprite)
		.expect("a sprite in use is live")
}

/// The sprite's pixels made for `width` by `height` of `bits`, `bytes` of
/// them counting `counted` pixels, after its old ones are freed; the pixels
/// copied from `from` (`copied` bytes of them) where it is given.
fn make(
	jgl: &mut JglState,
	sprite: SpriteRef,
	from: Option<&[u8]>,
	width: u32,
	height: u32,
	bits: i32,
	bytes: u32,
	counted: u32,
	copied: u32,
) -> u32 {
	Sprite::release_pixels(jgl, sprite);
	let s = live(jgl, sprite);
	s.width = width as i32;
	s.height = height as i32;
	s.bits = bits;
	s.bytes = bytes as i32;
	let Some(mut pixels) = crate::crt::malloc(bytes) else {
		s.pixels = None;
		return out_of_memory;
	};
	if let Some(from) = from {
		// As much as the caller's pixels hold: the original copies on past
		// them.
		let copied = from.len().min(copied as usize);
		pixels[..copied].copy_from_slice(&from[..copied]);
	}
	s.pixels = Some(SpritePixels::Heap(pixels));
	jgl.sprite_pixels += counted;
	live(jgl, sprite).pitch = width as i32;
	0
}

/// The makes of slot 0x04 (pixels, width, height, bits, unused): an 8-bit
/// sprite's pixels, a byte each, and a 16-bit one's, two bytes each, of
/// which the original counts and copies only a byte each.
pub fn make_8(
	jgl: &mut JglState,
	sprite: SpriteRef,
	pixels: Option<&[u8]>,
	width: u32,
	height: u32,
) -> u32 {
	let size = width * height;
	make(jgl, sprite, pixels, width, height, 8, size, size, size)
}

pub fn make_16(
	jgl: &mut JglState,
	sprite: SpriteRef,
	pixels: Option<&[u8]>,
	width: u32,
	height: u32,
) -> u32 {
	let size = width * height;
	make(jgl, sprite, pixels, width, height, 16, 2 * size, size, size)
}

impl Sprite {
	/// The constructor (0x10007e80) of the sprite at `sprite`, which the
	/// arena holds zeroed: the base's, then its own, of `holder`'s, with no
	/// pixels and the key colour index 0xff.
	pub fn construct(jgl: &mut JglState, sprite: SpriteRef, holder: Option<SpriteHolderId>) {
		Object::construct(jgl, ObjectRef::Sprite(sprite));
		let s = live(jgl, sprite);
		s.vtable = civ3_base::jgl_vtable!(sprite_vtable);
		s.holder = holder;
		s.unknown_08 = 0;
		s.palette = None;
		s.pixels = None;
		s.flags = 0;
		s.runs = None;
		s.bits = 0;
		s.bytes = 0;
		s.key = 0xff;
		s.pitch = 0;
		s.width = 0;
		s.height = 0;
		// The original initializes the critical section `lock` here, which
		// nothing ever enters.
	}

	/// The destructor (0x10007ed0): the holder's pointer to it cleared
	/// (`holder` is that pointer, resolved by the caller), its pixels freed,
	/// then the base's; the deletion of its never-entered lock is left out.
	/// The original stores its abstract base's vtable (0x100684e8) before
	/// the base's destructor, which stores its own over it before anything
	/// reads it.
	pub fn destruct(jgl: &mut JglState, sprite: SpriteRef, holder: Option<&mut Option<SpriteRef>>) {
		if live(jgl, sprite).holder.is_some()
			&& let Some(holder) = holder
		{
			*holder = None;
		}
		Self::release_pixels(jgl, sprite);
		Object::destruct(jgl, ObjectRef::Sprite(sprite));
	}

	/// Slot 0x04: the sprite made of 8 or 16 bits from `pixels` (or none to
	/// copy), and given `palette` where that worked. For other bits, what
	/// the original leaves in eax: the fifth argument, unless it is 0 and
	/// the palette is set.
	pub fn create(
		jgl: &mut JglState,
		sprite: SpriteRef,
		pixels: Option<&[u8]>,
		width: u32,
		height: u32,
		bits: u32,
		flag: u32,
		palette: Option<PaletteRef>,
	) -> u32 {
		let result = match bits {
			8 => make_8(jgl, sprite, pixels, width, height),
			16 => make_16(jgl, sprite, pixels, width, height),
			_ => flag,
		};
		if result != 0 {
			return result;
		}
		live(jgl, sprite).set_palette(palette);
		0
	}

	/// Slot 0x08: its pixels and its rows' runs freed, and the counts taken
	/// back. What the original leaves in eax: the runs' pointer, 0, or what
	/// freeing them returned.
	pub fn release_pixels(jgl: &mut JglState, sprite: SpriteRef) -> u32 {
		let s = live(jgl, sprite);
		let mut freed = 0;
		if let Some(pixels) = s.pixels.take() {
			freed = (s.height as u32) * (s.width as u32);
			crate::crt::free(Some(pixels));
		}
		let mut result = 0;
		if let Some(runs) = s.runs.take() {
			result = crate::crt::free(Some(runs));
		}
		s.pitch = 0;
		s.width = 0;
		s.height = 0;
		s.flags = 0;
		s.bytes = 0;
		jgl.sprite_pixels -= freed;
		result
	}

	/// Slot 0x0c's body (0x10009eb0): `from`'s metadata and pixels copied
	/// into it, without the count of the pixels; returns it.
	pub fn copy(
		jgl: &mut JglState,
		sprite: SpriteRef,
		from: Option<SpriteRef>,
	) -> Option<SpriteRef> {
		Self::release_pixels(jgl, sprite);
		let from = jgl
			.sprites
			.get(from.expect("a sprite copied from is given"))
			.expect("a sprite copied from is live");
		let bytes = from.bytes as u32;
		let mut pixels = crate::crt::malloc(bytes).expect("a copied sprite's pixels are allocated");
		if bytes != 0 {
			let Some(SpritePixels::Heap(source)) = &from.pixels else {
				panic!("a sprite copied from has its own pixels");
			};
			pixels.copy_from_slice(&source[..bytes as usize]);
		}
		let (palette, flags, height, width, pitch, key, bits) = (
			from.palette,
			from.flags,
			from.height,
			from.width,
			from.pitch,
			from.key,
			from.bits,
		);
		let s = live(jgl, sprite);
		s.palette = palette;
		s.flags = flags;
		s.height = height;
		s.width = width;
		s.pitch = pitch;
		s.key = key;
		s.bits = bits;
		s.bytes = bytes as i32;
		s.pixels = Some(SpritePixels::Heap(pixels));
		Some(sprite)
	}

	/// Slot 0x20: its pixels: the address of the first, as the original
	/// gives it, or none.
	pub fn pixel_data(&self) -> Option<PixelAt> {
		self.pixels.as_ref().map(|_| PixelAt(0))
	}

	/// Its own pixels, from jgl's heap, which the exe reads and writes
	/// through slot 0x20's address.
	pub fn heap_pixels(&self) -> Option<&[u8]> {
		match &self.pixels {
			Some(SpritePixels::Heap(pixels)) => Some(pixels),
			_ => None,
		}
	}

	pub fn heap_pixels_mut(&mut self) -> Option<&mut [u8]> {
		match &mut self.pixels {
			Some(SpritePixels::Heap(pixels)) => Some(pixels),
			_ => None,
		}
	}

	pub fn do_bit_depth(&self) -> i32 {
		self.bits
	}

	/// Slot 0x00: destroyed, and freed for bit 0 of `flags`.
	pub fn do_delete_object(
		jgl: &mut JglState,
		sprite: SpriteRef,
		flags: u32,
		holder: Option<&mut Option<SpriteRef>>,
	) -> Option<SpriteRef> {
		Self::destruct(jgl, sprite, holder);
		if flags & 1 != 0 {
			crate::crt::operator_delete(jgl.sprites.remove(sprite));
		}
		Some(sprite)
	}

	pub fn do_get_palette(&self) -> Option<PaletteRef> {
		self.palette
	}

	pub fn do_height(&self) -> i32 {
		self.height
	}

	pub fn do_pitch(&self) -> i32 {
		self.pitch
	}

	pub fn do_set_key(&mut self, key: i32) -> i32 {
		self.key = key;
		key
	}

	pub fn do_set_palette(&mut self, palette: Option<PaletteRef>) -> Option<PaletteRef> {
		self.palette = palette;
		palette
	}

	pub fn do_width(&self) -> i32 {
		self.width
	}
}

/// Where a draw reads the sprite's pixels: its heap's, or the surface's it
/// holds; none without pixels.
pub(crate) fn source<'a>(sprite: &'a Sprite, surfaces: &Arena<Surface>) -> Option<Source<'a>> {
	match sprite.pixels.as_ref()? {
		SpritePixels::Heap(pixels) => Some(Source::Heap(pixels)),
		SpritePixels::Surface(surface) => Some(Source::Surface(
			surfaces
				.get(*surface)
				.expect("a sprite's surface is live")
				.dc,
		)),
	}
}

impl Graphsy {
	/// Graphsy slot 0xa0's body: the sprites' scale
	/// (`JglState::sprite_scale_x`, `_y` and `_unit`) into `x`, `y` and
	/// `unit`. What the original leaves in eax: y.
	pub fn scale_get(jgl: &JglState, x: &mut i32, y: &mut i32, unit: &mut i32) -> i32 {
		*x = jgl.sprite_scale_x;
		*y = jgl.sprite_scale_y;
		*unit = jgl.sprite_scale_unit;
		jgl.sprite_scale_y
	}

	/// Graphsy slot 0x9c's body: the sprites' scale set.
	pub fn scale_set(jgl: &mut JglState, x: i32, y: i32, unit: i32) -> i32 {
		jgl.sprite_scale_x = x;
		jgl.sprite_scale_y = y;
		jgl.sprite_scale_unit = unit;
		x
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layout() {
		assert_eq!(civ3_base::original_offset!(Sprite, "holder"), 0x0c);
		assert_eq!(civ3_base::original_offset!(Sprite, "key"), 0x28);
		assert_eq!(civ3_base::original_offset!(Sprite, "lock"), 0x38);
		assert_eq!(Sprite::LAYOUT.size, 0x50);
	}
}
