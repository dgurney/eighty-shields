//! The engine's FLC animations: the files, the object that holds one in
//! memory, and the player base class that decodes its frames into a sprite.
//! Units, leaderheads' backgrounds and other animated art are FLC files,
//! Autodesk's FLIC format with Civ3's fields in the header's reserved bytes:
//! the frames are in rows of `directions`, each `frames_per_direction` long.
//! Also the engine's sprites and palettes, which hold jgl's, and the palette
//! list.

use civ3_base::layout::{OriginalLayout, SaveBytes};
use civ3_base::{Fields, Handle, Vtable};
use civ3_jgl::palette::JglPaletteRef;
use civ3_jgl::sprite::{JglSpriteRef, SpriteHolderId};
use civ3_jgl::state::JglState;

use crate::arena::ArenaRef;
use crate::arena_list::{ArenaList, ArenaListNode, ArenaObjectKind, ListItem};
use crate::files::MappedFileRef;
use crate::state::EngineState;

pub use civ3_jgl::palette::JglPalette;
pub use civ3_jgl::sprite::JglSprite;
pub use civ3_jgl::surface::JglBuffer;

/// A pointer into the bytes an object holds (an FLC's data): the byte's
/// offset from their start.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, PartialOrd, Ord)]
pub struct ByteAt(pub u32);
civ3_base::pointer_layout!(ByteAt);

/// What an FLC's close and a palette's `close` delete through slot 0 of
/// its vtable, or an FLC's close through slot 3. Nothing of the game makes
/// one, so nothing more of its class is known, and no pointer to one is
/// ever set.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum FlcAttachment {}
civ3_base::pointer_layout!(FlcAttachment);

/// The file's header, 128 bytes, as Autodesk's FLC has it up to oframe2 and
/// Civ3 fills the reserved bytes after it.
#[derive(Fields, Clone, Copy, Debug)]
#[layout(pack = 1)]
pub struct FlcHeader {
	/// 0x00, the file's bytes
	pub size: u32,
	/// 0x04, FlcHeader::flc_magic
	pub magic: u16,
	/// 0x06, without the ring frame
	pub frames: u16,
	/// 0x08
	pub width: u16,
	/// 0x0a
	pub height: u16,
	/// 0x0c, bits per pixel: 8
	pub depth: u16,
	/// 0x0e
	pub flags: u16,
	/// 0x10
	pub speed: u32,
	/// 0x14
	pub reserved0: u16,
	/// 0x16
	pub created: u32,
	/// 0x1a, FlcHeader::civ3_creator for Civ3's own files
	pub creator: u32,
	/// 0x1e
	pub updated: u32,
	/// 0x22
	pub updater: u32,
	/// 0x26
	pub aspect_dx: u16,
	/// 0x28
	pub aspect_dy: u16,
	/// 0x2a
	pub ext_flags: u16,
	/// 0x2c
	pub keyframes: u16,
	/// 0x2e
	pub total_frames: u16,
	/// 0x30
	pub req_memory: u32,
	/// 0x34
	pub max_regions: u16,
	/// 0x36
	pub transp_num: u16,
	/// 0x38
	pub reserved1: [u8; 0x50 - 0x38],
	/// 0x50, the first frame's offset in the file
	pub oframe1: u32,
	/// 0x54, the second's
	pub oframe2: u32,
	// Civ3's fields, which the decoder makes up for other FLC files.
	/// 0x58, the length of the Civ3 extension including this word
	pub extension_size: u32,
	/// 0x5c, zero in the shipped animations and in synthesized headers
	pub extension_reserved: u32,
	/// 0x60, the rows of frames: 1 in a made-up header
	pub directions: u16,
	/// 0x62, the frames in each row: all of them in a made-up header
	pub frames_per_direction: u16,
	/// 0x64, where the sprite's picture starts in the frame
	pub left: u16,
	/// 0x66
	pub top: u16,
	/// 0x68, the frame's width and height in a made-up header
	pub sprite_width: u16,
	/// 0x6a
	pub sprite_height: u16,
	/// 0x6c, the milliseconds a direction's frames take: a unit's art's
	/// frame lasts this / frames_per_direction
	pub direction_ms: u32,
	/// 0x70, the directions the file has, by bit; 0 for all
	pub direction_mask: u32,
	/// 0x74
	pub reserved2: [u8; 0x80 - 0x74],
}

impl FlcHeader {
	/// The header at the start of `bytes`, the bytes past a short file's
	/// end as zero.
	pub fn read(bytes: &[u8]) -> Self {
		let mut header = Self {
			size: 0,
			magic: 0,
			frames: 0,
			width: 0,
			height: 0,
			depth: 0,
			flags: 0,
			speed: 0,
			reserved0: 0,
			created: 0,
			creator: 0,
			updated: 0,
			updater: 0,
			aspect_dx: 0,
			aspect_dy: 0,
			ext_flags: 0,
			keyframes: 0,
			total_frames: 0,
			req_memory: 0,
			max_regions: 0,
			transp_num: 0,
			reserved1: [0; 0x50 - 0x38],
			oframe1: 0,
			oframe2: 0,
			extension_size: 0,
			extension_reserved: 0,
			directions: 0,
			frames_per_direction: 0,
			left: 0,
			top: 0,
			sprite_width: 0,
			sprite_height: 0,
			direction_ms: 0,
			direction_mask: 0,
			reserved2: [0; 0x80 - 0x74],
		};
		let mut start = [0u8; 0x80];
		let n = bytes.len().min(start.len());
		start[..n].copy_from_slice(&bytes[..n]);
		header.load_bytes(0, Self::LAYOUT.size, &start);
		header
	}

	/// The header written over the start of `bytes`.
	pub fn write(&self, bytes: &mut [u8]) {
		let size = Self::LAYOUT.size;
		self.save_bytes(0, size, &mut bytes[..size as usize]);
	}

	pub const FLC_MAGIC: u16 = 0xaf12;
	pub const CIV3_CREATOR: u32 = 0xf1f1_f2f2;
	/// The extra fields run from extension_size through direction_mask.
	pub const EXTENSION_SIZE: u32 = 0x74 - 0x58;
}

/// A chunk: its bytes, with the header, and its type. A frame
/// (`FlcChunk::frame`) holds its chunks after a header of 16 bytes; the
/// others' data follow at +6.
#[derive(Fields, Clone, Copy, Debug, Default)]
#[layout(pack = 1)]
pub struct FlcChunk {
	/// 0x00
	pub size: u32,
	/// 0x04
	pub r#type: u16,
	/// 0x06, a frame's chunks, a palette's packets, a delta's lines
	pub count: u16,
}

impl FlcChunk {
	/// The chunk's header at `at` of `bytes`, or none where it runs past
	/// their end.
	pub fn read(bytes: &[u8], at: u32) -> Option<Self> {
		let at = at as usize;
		let header = bytes.get(at..at.checked_add(8)?)?;
		Some(Self {
			size: civ3_base::raw::load(header, 0),
			r#type: civ3_base::raw::load(header, 4),
			count: civ3_base::raw::load(header, 6),
		})
	}

	// The chunk types the decoder knows; it skips the others.
	/// the palette, 8 bits a channel
	pub const COLOR_256: u16 = 4;
	/// lines of word packets
	pub const DELTA_FLC: u16 = 7;
	/// the palette, 6 bits a channel, which the decoder does not scale
	pub const COLOR_64: u16 = 11;
	/// lines of byte packets, which the decoder ignores
	pub const DELTA_FLI: u16 = 12;
	/// the frame cleared
	pub const BLACK: u16 = 13;
	/// the whole frame, run-length encoded
	pub const BYTE_RUN: u16 = 15;
	/// the whole frame, uncompressed
	pub const FLI_COPY: u16 = 16;
	/// a frame, which holds the other chunks
	pub const FRAME: u16 = 0xf1fa;
	/// Where a frame's first chunk starts.
	pub const FRAME_HEADER: u32 = 0x10;
	/// Where the data of the others start, but for decode_ss2's, which follow
	/// its line count.
	pub const DATA: u32 = 0x06;
}

/// A sprite of the engine's, 0x2c bytes, which holds one of jgl's sprites:
/// the decoder writes the frames into it.
#[derive(Fields, Clone, Debug, Default)]
pub struct Sprite {
	pub vtable: Vtable,
	/// 0x04, JglSprite's slots below
	#[hash(skip)]
	pub jgl_sprite: Option<JglSpriteRef>,
	/// 0x08, a deferred PCX file, or null
	#[hash(skip)]
	pub path: Option<Vec<u8>>,
	/// 0x0c, owned, or null
	#[hash(skip)]
	pub palette: Option<Civ3PaletteRef>,
	/// 0x10, without the transparent edges a capture trims (Sprite::extract_8)
	pub trimmed_width: i32,
	/// 0x14
	pub trimmed_height: i32,
	/// 0x18, the rectangle captured
	pub width: i32,
	/// 0x1c
	pub height: i32,
	/// 0x20, added to a draw's destination
	pub origin_x: i32,
	/// 0x24
	pub origin_y: i32,
	/// 0x28, sprite's creation flags
	pub flags: u32,
}
pub type SpriteRef = Handle<Sprite>;

impl Sprite {
	/// The size of one, as the players' caches have them in an array.
	pub const SIZE: u32 = 0x2c;
}

/// The vtable slots of jgl's sprites that the decoder calls, all thiscall.
pub mod jgl_sprite {
	/// (): its jgl palette (Civ3Palette::jgl_get and jgl_set)
	pub const PALETTE: u32 = 0x14;
	/// (): its pixels, a byte each
	pub const PIXELS: u32 = 0x20;
	/// (1), after the decoder has written them
	pub const WRITTEN: u32 = 0x24;
	/// (): the bytes a row of its pixels takes
	pub const PITCH: u32 = 0x2c;
	/// ()
	pub const WIDTH: u32 = 0x30;
	/// ()
	pub const HEIGHT: u32 = 0x34;
}

pub fn drawing_sprite(sprite: &Sprite) -> Option<JglSpriteRef> {
	sprite.jgl_sprite
}

/// The holder that the engine's sprites give jgl's (graphsy slot 0x80's
/// `&sprite->jgl_sprite`): jgl tests only whether a sprite has one, and the
/// engine clears its own `jgl_sprite` as it deletes the jgl sprite, as jgl's
/// destructor clears it through the holder, so every engine sprite gives the
/// same.
pub const SPRITE_HOLDER: SpriteHolderId = Handle::from_parts(0, 0);

/// The pixels of jgl's sprite `sprite` lent to `f`, from the first, whose
/// address its slot 0x20 gives; none where it has none.
pub fn with_sprite_pixels<T>(
	jgl: &mut JglState,
	sprite: JglSpriteRef,
	f: impl FnOnce(&mut [u8]) -> T,
) -> Option<T> {
	jgl.sprites[sprite].heap_pixels_mut().map(f)
}

/// The player of an FLC, 0x44 bytes: the FLC it plays, and the sprite that
/// the direction's frames decode into, one after the other; with the cache,
/// the first frame of each direction is a sprite of its own, which the
/// frame's chunks are copied from instead.
#[derive(Fields, Clone, Debug, Default)]
pub struct FlicSprite {
	pub vtable: Vtable,
	/// 0x04, or null
	#[hash(reference)]
	pub flc: Option<FlicAnimRef>,
	/// 0x08
	#[hash(skip)]
	pub sprite: Sprite,
	/// 0x34, Sprites, one a direction, or null
	#[hash(presence)]
	pub cache: Option<Vec<Sprite>>,
	/// 0x38, the next frame's, in its FLC's data
	#[hash(skip)]
	pub chunk: Option<ByteAt>,
	/// 0x3c, the last frame decoded, in the direction's cycle
	pub frame: i32,
	/// 0x40, -1 for none yet
	pub direction: i32,
}

/// The engine's palette (0x005fbfa0), 0x58 bytes, which holds one of jgl's
/// once its slot 0 has made it: a palette animation.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct PaletteEffect {
	pub index: i32,
	#[hash(skip)]
	pub object: Option<FlcAttachment>,
	pub active: u8,
	pub running: u8,
	pub pad: [u8; 2],
	#[hash(skip)]
	pub buffer: Option<Vec<u8>>,
}

/// The engine's palette. Its vtable's slot 0 makes `jgl_palette`; jgl
/// reaches it through `civ3_jgl::palette::PaletteHolder`.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct Civ3Palette {
	pub vtable: Vtable,
	/// 0x04, or null
	#[hash(skip)]
	pub jgl_palette: Option<JglPaletteRef>,
	/// 0x08, palette animations
	pub effects: [PaletteEffect; 5],
}
pub type Civ3PaletteRef = Handle<Civ3Palette>;

impl Civ3Palette {
	pub const SIZE: u32 = 0x58;
	/// Its vtable's slot 0, and jgl's palette's GetRGB and SetRGB (buffer,
	/// first, count), with three bytes an entry.
	pub const MAKE: u32 = 0x00;
	pub const JGL_GET: u32 = 0x10;
	pub const JGL_SET: u32 = 0x14;
	pub const ENTRIES: u32 = 0x100;
}

pub fn drawing_palette(palette: &Civ3Palette) -> Option<JglPaletteRef> {
	palette.jgl_palette
}

/// The FLC's bytes: the mapped file's view (its `file`'s), or a copy it
/// owns.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum FlcData {
	View,
	Copy(Vec<u8>),
}
civ3_base::pointer_layout!(FlcData);

/// The FLC (vtable 0x0066a634), 0x84 bytes: the file in memory, which
/// plays itself as its player, and the tables of its frames.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct FlicAnim {
	/// The player base: 0x00.
	#[hash(skip)]
	pub player: FlicSprite,
	/// 0x44, the file's bytes, the mapped file's or a copy
	#[hash(skip)]
	pub data: Option<FlcData>,
	/// 0x48, each direction's first frame, as offsets into the data
	#[hash(skip)]
	pub directions: Option<Vec<ByteAt>>,
	/// 0x4c, the other frames, direction by direction
	#[hash(skip)]
	pub frames: Option<Vec<ByteAt>>,
	/// 0x50, which the callers pass to `load`
	pub load_flags: u32,
	/// 0x54, while the data is its view
	#[hash(skip)]
	pub file: Option<MappedFileRef>,
	/// 0x58, the data's
	#[hash(skip)]
	pub header: Option<ByteAt>,
	// Objects that close deletes, which the decoder never makes: through
	// slot 0 of their vtables (0x5c, 0x60), the palette's destructor (0x64,
	// 0x68) or slot 3 (0x6c, 0x70).
	/// 0x5c
	#[hash(skip)]
	pub owned_5c: Option<FlcAttachment>,
	/// 0x60
	#[hash(skip)]
	pub owned_60: Option<FlcAttachment>,
	/// 0x64
	#[hash(skip)]
	pub owned_64: Option<Civ3PaletteRef>,
	/// 0x68
	#[hash(skip)]
	pub owned_68: Option<Civ3PaletteRef>,
	/// 0x6c
	#[hash(skip)]
	pub owned_6c: Option<FlcAttachment>,
	/// 0x70
	#[hash(skip)]
	pub owned_70: Option<FlcAttachment>,
	/// 0x74, that the colour chunks load, or null
	#[hash(skip)]
	pub palette: Option<Civ3PaletteRef>,
	/// 0x78, one the FLC made for itself
	#[hash(skip)]
	pub own_palette: Option<Civ3PaletteRef>,
	/// 0x7c
	pub file_size: u32,
	/// 0x80
	pub pad0: u32,
}
pub type FlicAnimRef = Handle<FlicAnim>;

impl FlicAnim {
	/// Flags for `load` and `confirm_data`: keep a copy of the file rather than its view
	/// (`copy`), and give the player a cache of each direction's first frame
	/// (`cache`).
	pub const COPY: u32 = 4;
	pub const CACHE: u32 = 2;
	/// Palette modes for `load`: a palette of the FLC's own, or a new one added
	/// to the engine's palette list; otherwise the one open is given.
	pub const OWN_PALETTE_MODE: u32 = 1;
	pub const FROM_LIST: u32 = 2;

	// What open, load and index return.
	pub const OK: u32 = 0;
	/// a palette given with own_palette_mode
	pub const HAS_PALETTE: u32 = 3;
	pub const OUT_OF_MEMORY: u32 = 4;
	/// the file did not open
	pub const NOT_FOUND: u32 = 6;
	/// no file, or no data
	pub const NOT_LOADED: u32 = 7;
	/// the magic is not FLC's
	pub const NOT_FLC: u32 = 0x16;
	pub const NOT_8_BITS: u32 = 0x17;
}

/// An item of the palette list: the palette its fill made.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct PaletteListItem {
	pub vtable: Vtable,
	/// Its ArenaObject base's arena.
	#[hash(skip)]
	pub arena: Option<ArenaRef>,
	#[hash(skip)]
	pub palette: Option<Civ3PaletteRef>,
}

impl ArenaObjectKind for PaletteListItem {
	/// palette_item_virtual_vtable, 0x00665414
	const CLASS: Vtable = civ3_base::vtable!(PALETTE_ITEM_VIRTUAL_VTABLE);
	/// The palette list's add's item (0x004017e0).
	const SIZE: u32 = 0x10;
	fn objects(es: &mut EngineState) -> &mut civ3_base::Arena<Self> {
		&mut es.palette_items
	}
	fn base(&mut self) -> (&mut Vtable, &mut Option<ArenaRef>) {
		(&mut self.vtable, &mut self.arena)
	}
}

impl ListItem for PaletteListItem {
	fn nodes(es: &mut EngineState) -> &mut civ3_base::Arena<ArenaListNode<Self>> {
		&mut es.palette_nodes
	}
}

pub type PaletteListNode = ArenaListNode<PaletteListItem>;

/// The engine's palette list (0x00caade8), whose add makes a node and an
/// item and has the list's slot 0 fill the item, which leaves the palette
/// in `made`. The compiler inlined `add` into open.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct PaletteList {
	/// The template's part.
	#[hash(skip)]
	pub list: ArenaList<PaletteListItem>,
	/// the palette the last add made
	#[hash(skip)]
	pub made: Option<Civ3PaletteRef>,
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layouts() {
		assert_eq!(civ3_base::original_offset!(FlcHeader, "magic"), 0x04);
		assert_eq!(civ3_base::original_offset!(FlcHeader, "frames"), 0x06);
		assert_eq!(civ3_base::original_offset!(FlcHeader, "width"), 0x08);
		assert_eq!(civ3_base::original_offset!(FlcHeader, "height"), 0x0a);
		assert_eq!(civ3_base::original_offset!(FlcHeader, "depth"), 0x0c);
		assert_eq!(civ3_base::original_offset!(FlcHeader, "creator"), 0x1a);
		assert_eq!(civ3_base::original_offset!(FlcHeader, "oframe1"), 0x50);
		assert_eq!(
			civ3_base::original_offset!(FlcHeader, "extension_size"),
			0x58
		);
		assert_eq!(
			civ3_base::original_offset!(FlcHeader, "extension_reserved"),
			0x5c
		);
		assert_eq!(civ3_base::original_offset!(FlcHeader, "directions"), 0x60);
		assert_eq!(
			civ3_base::original_offset!(FlcHeader, "frames_per_direction"),
			0x62
		);
		assert_eq!(civ3_base::original_offset!(FlcHeader, "left"), 0x64);
		assert_eq!(civ3_base::original_offset!(FlcHeader, "top"), 0x66);
		assert_eq!(civ3_base::original_offset!(FlcHeader, "sprite_width"), 0x68);
		assert_eq!(
			civ3_base::original_offset!(FlcHeader, "sprite_height"),
			0x6a
		);
		assert_eq!(
			civ3_base::original_offset!(FlcHeader, "direction_mask"),
			0x70
		);
		assert_eq!(FlcHeader::LAYOUT.size, 0x80);
	}
}
