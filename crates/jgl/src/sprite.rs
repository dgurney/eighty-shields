//! jgl.dll's sprites (vtable 0x10068440, 0x50 bytes, made by graphsy slot
//! 0x80 and its constructor 0x10007e80): a picture of 8-bit palette indices
//! or 16-bit pixels, drawn onto surfaces but where it has its key colour:
//! its lifecycle, pixel allocation, and accessors. Trimmed sprites
//! (`sprite_flag::trimmed`) never occur and their paths are omitted.

use civ3_base::{Arena, Fields, Handle, Vtable};

use crate::blit::Source;
use crate::graphsy::JglSystem;
use crate::object::{GsObject, ObjectRef};
use crate::palette::JglPaletteRef;
use crate::state::JglState;
use crate::surface::{JglBuffer, JglBufferRef, PixelAt};

pub mod sprite_flag {
	/// Trimmed-row flag (0x10070d94 is always 0 in jgl.dll, so no sprite is
	/// ever trimmed).
	pub const TRIMMED: u32 = 0x1;
}

pub mod sprite_slot {
	/// (pixels, width, height, bits, flag, palette)
	pub const INIT: u32 = 0x04;
	/// (): its pixels freed
	pub const CLOSE: u32 = 0x08;
	/// (sprite): copies its pixels and metadata
	pub const COPY: u32 = 0x0c;
	/// (palette or null)
	pub const SET_PALETTE: u32 = 0x10;
	/// (): its pixels
	pub const GET_DATA: u32 = 0x20;
	/// (1): after its pixels were used, which does nothing
	pub const RELEASE_DATA: u32 = 0x24;
	/// (): its bits, 8 or 16
	pub const COLOR_DEPTH: u32 = 0x28;
	/// (surface, x, y, palette or null)
	pub const DRAW: u32 = 0x44;
	/// (alpha sprite, under, onto, x, y, palette or null)
	pub const DRAW_ANTIALIASED: u32 = 0x50;
	/// (mask sprite, surface, x, y, palette or null)
	pub const DRAW_WITH_ALPHA: u32 = 0x58;
	/// (surface, x, y, palette or null): index 0xfe drawn too
	pub const DRAW_254: u32 = 0x5c;
	/// (surface, x, y, colour, palette or null): its shape in one colour
	pub const DRAW_MONO: u32 = 0x74;
	/// (surface, x, y, table, palette or null)
	pub const DRAW_MULTI_TABLE_DEST: u32 = 0x7c;
	/// (surface, x, y, table, palette or null)
	pub const DRAW_16_SHADOWS: u32 = 0x84;
	/// (surface, x, y, level, palette or null, flag): blended with the
	/// surface's pixels
	pub const DO_DRAW_TRANSLUCENT: u32 = 0x94;
	/// (under, onto, x, y, x and y scale, unit, shades, palette or null)
	pub const DRAW_CIV3_UNITS_SCALED: u32 = 0x88;
	/// (under, onto, x, y, shades, palette or null)
	pub const DRAW_CIV3_UNITS: u32 = 0x8c;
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
	Surface(JglBufferRef),
}
civ3_base::pointer_layout!(SpritePixels);

#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct JglSprite {
	pub vtable: Vtable,
	/// the constructor leaves it
	pub object_reserved: u32,
	// The derived constructor clears 0x08. No GSObject or drawing
	// method uses it.
	/// Where its holder keeps it, which the destructor clears.
	#[hash(skip)]
	#[layout(offset = 0xc)]
	pub holder: Option<SpriteHolderId>,
	/// The palette its 8-bit pixels index, or null for the global palette
	/// holder's (`JglState::global_palette_holder`).
	#[hash(skip)]
	pub palette: Option<JglPaletteRef>,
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
	/// (`draw_multi_table_dest_16`) sets it to the index 0xff and reads it no more.
	pub key: i32,
	/// in pixels
	pub pitch: i32,
	pub width: i32,
	pub height: i32,
	/// a CRITICAL_SECTION
	pub lock: [u8; 0x18],
}
pub type JglSpriteRef = Handle<JglSprite>;

const OUT_OF_MEMORY: u32 = 4;

pub(crate) fn live(jgl: &mut JglState, sprite: JglSpriteRef) -> &mut JglSprite {
	jgl.sprites
		.get_mut(sprite)
		.expect("a sprite in use is live")
}

/// The sprite's pixels made for `width` by `height` of `bits`, `bytes` of
/// them counting `counted` pixels, after its old ones are freed; the pixels
/// copied from `from` (`copied` bytes of them) where it is given.
fn make(
	jgl: &mut JglState,
	sprite: JglSpriteRef,
	from: Option<&[u8]>,
	width: u32,
	height: u32,
	bits: i32,
	bytes: u32,
	counted: u32,
	copied: u32,
) -> u32 {
	JglSprite::close(jgl, sprite);
	let surface_data = live(jgl, sprite);
	surface_data.width = width as i32;
	surface_data.height = height as i32;
	surface_data.bits = bits;
	surface_data.bytes = bytes as i32;
	let mut pixels = Vec::new();
	if pixels.try_reserve_exact(bytes as usize).is_err() {
		surface_data.pixels = None;
		return OUT_OF_MEMORY;
	}
	pixels.resize(bytes as usize, 0);
	if let Some(from) = from {
		// As much as the caller's pixels hold: the original copies on past
		// them.
		let copied = from.len().min(copied as usize);
		pixels[..copied].copy_from_slice(&from[..copied]);
	}
	surface_data.pixels = Some(SpritePixels::Heap(pixels));
	jgl.sprite_footprint += counted;
	live(jgl, sprite).pitch = width as i32;
	0
}

/// The makes of slot 0x04 (pixels, width, height, bits, unused): an 8-bit
/// sprite's pixels, a byte each, and a 16-bit one's, two bytes each, of
/// which the original counts and copies only a byte each.
pub fn make_8(
	jgl: &mut JglState,
	sprite: JglSpriteRef,
	pixels: Option<&[u8]>,
	width: u32,
	height: u32,
) -> u32 {
	let size = width * height;
	make(jgl, sprite, pixels, width, height, 8, size, size, size)
}

pub fn make_16(
	jgl: &mut JglState,
	sprite: JglSpriteRef,
	pixels: Option<&[u8]>,
	width: u32,
	height: u32,
) -> u32 {
	let size = width * height;
	make(jgl, sprite, pixels, width, height, 16, 2 * size, size, size)
}

impl JglSprite {
	/// The constructor (0x10007e80) of the sprite at `sprite`, which the
	/// arena holds zeroed: the base's, then its own, of `holder`'s, with no
	/// pixels and the key colour index 0xff.
	pub fn construct(jgl: &mut JglState, sprite: JglSpriteRef, holder: Option<SpriteHolderId>) {
		GsObject::construct(jgl, ObjectRef::Sprite(sprite));
		let surface_data = live(jgl, sprite);
		surface_data.vtable = civ3_base::jgl_vtable!(JGL_SPRITE_VTABLE);
		surface_data.holder = holder;

		surface_data.palette = None;
		surface_data.pixels = None;
		surface_data.flags = 0;
		surface_data.runs = None;
		surface_data.bits = 0;
		surface_data.bytes = 0;
		surface_data.key = 0xff;
		surface_data.pitch = 0;
		surface_data.width = 0;
		surface_data.height = 0;
		// The original initializes the critical section `lock` here, which
		// nothing ever enters.
	}

	/// The destructor (0x10007ed0): the holder's pointer to it cleared
	/// (`holder` is that pointer, resolved by the caller), its pixels freed,
	/// then the base's; the deletion of its never-entered lock is left out.
	/// The original stores its abstract base's vtable (0x100684e8) before
	/// the base's destructor, which stores its own over it before anything
	/// reads it.
	pub fn destruct(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		holder: Option<&mut Option<JglSpriteRef>>,
	) {
		if live(jgl, sprite).holder.is_some()
			&& let Some(holder) = holder
		{
			*holder = None;
		}
		Self::close(jgl, sprite);
		GsObject::destruct(jgl, ObjectRef::Sprite(sprite));
	}

	/// Slot 0x04: the sprite made of 8 or 16 bits from `pixels` (or none to
	/// copy), and given `palette` where that worked. For other bits, what
	/// the original leaves in eax: the fifth argument, unless it is 0 and
	/// the palette is set.
	pub fn init(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		pixels: Option<&[u8]>,
		width: u32,
		height: u32,
		bits: u32,
		flag: u32,
		palette: Option<JglPaletteRef>,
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
	pub fn close(jgl: &mut JglState, sprite: JglSpriteRef) {
		let surface_data = live(jgl, sprite);
		let freed = if surface_data.pixels.take().is_some() {
			(surface_data.height as u32) * (surface_data.width as u32)
		} else {
			0
		};
		surface_data.runs = None;
		surface_data.pitch = 0;
		surface_data.width = 0;
		surface_data.height = 0;
		surface_data.flags = 0;
		surface_data.bytes = 0;
		jgl.sprite_footprint -= freed;
	}

	/// Slot 0x0c's body (0x10009eb0): `from`'s metadata and pixels copied
	/// into it, without the count of the pixels; returns it.
	pub fn copy(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		from: Option<JglSpriteRef>,
	) -> Option<JglSpriteRef> {
		Self::close(jgl, sprite);
		let from = jgl
			.sprites
			.get(from.expect("a sprite copied from is given"))
			.expect("a sprite copied from is live");
		let bytes = from.bytes as u32;
		let mut pixels = vec![0u8; bytes as usize];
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
		let surface_data = live(jgl, sprite);
		surface_data.palette = palette;
		surface_data.flags = flags;
		surface_data.height = height;
		surface_data.width = width;
		surface_data.pitch = pitch;
		surface_data.key = key;
		surface_data.bits = bits;
		surface_data.bytes = bytes as i32;
		surface_data.pixels = Some(SpritePixels::Heap(pixels));
		Some(sprite)
	}

	/// Slot 0x20: its pixels: the address of the first, as the original
	/// gives it, or none.
	pub fn get_data(&self) -> Option<PixelAt> {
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

	pub fn do_color_depth(&self) -> i32 {
		self.bits
	}

	/// Destroyed and freed (slot 0x00).
	pub fn delete(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		holder: Option<&mut Option<JglSpriteRef>>,
	) {
		Self::destruct(jgl, sprite, holder);
		jgl.sprites.remove(sprite);
	}

	pub fn do_get_palette(&self) -> Option<JglPaletteRef> {
		self.palette
	}

	pub fn do_height(&self) -> i32 {
		self.height
	}

	pub fn do_pitch(&self) -> i32 {
		self.pitch
	}

	pub fn do_set_seethru(&mut self, key: i32) -> i32 {
		self.key = key;
		key
	}

	pub fn do_set_palette(&mut self, palette: Option<JglPaletteRef>) -> Option<JglPaletteRef> {
		self.palette = palette;
		palette
	}

	pub fn do_width(&self) -> i32 {
		self.width
	}
}

/// Where a draw reads the sprite's pixels: its heap's, or the surface's it
/// holds; none without pixels.
pub(crate) fn source<'a>(sprite: &'a JglSprite, surfaces: &Arena<JglBuffer>) -> Option<Source<'a>> {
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

impl JglSystem {
	/// JglSystem slot 0xa0's body: the sprites' scale
	/// (`JglState::sprite_scale_numerator_x`, `_y` and `_unit`).
	pub fn scale(jgl: &JglState) -> (i32, i32, i32) {
		(
			jgl.sprite_scale_numerator_x,
			jgl.sprite_scale_numerator_y,
			jgl.sprite_scale_denominator,
		)
	}

	/// JglSystem slot 0x9c's body: the sprites' scale set.
	pub fn scale_set(jgl: &mut JglState, x: i32, y: i32, unit: i32) -> i32 {
		jgl.sprite_scale_numerator_x = x;
		jgl.sprite_scale_numerator_y = y;
		jgl.sprite_scale_denominator = unit;
		x
	}
}
