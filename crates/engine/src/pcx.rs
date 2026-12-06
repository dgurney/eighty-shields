//! The engine's PCX decoders and its surface: the file's header, and the
//! engine's surface that the pixels are decoded into and the PCX reader
//! reads files into, which holds one of jgl's surfaces.

use civ3_base::hash::{Hasher, Visit};
use civ3_base::layout::{Layout, OriginalLayout, SaveBytes};
use civ3_base::{Fields, Handle, Vtable};
use civ3_jgl::state::JglState;
use civ3_jgl::surface::{EngineSurfaceId, SurfaceRef as JglSurfaceRef};

use crate::drawing::DrawingFontRef;
use crate::flc::{PaletteRef, SpriteRef};
use crate::regions::{RegionMap, WindowId};
use crate::state::EngineState;
use crate::timer::TimerSink;

/// jgl's objects as the engine calls them: the graphics system, its
/// surfaces, palettes, sprites and fonts, and their rectangles and pixel
/// formats.
pub type JglObject = civ3_jgl::graphsy::Graphsy;
pub type JglSurface = civ3_jgl::surface::Surface;
pub type JglPalette = civ3_jgl::palette::Palette;
pub type JglSprite = civ3_jgl::sprite::Sprite;
pub type JglFont = civ3_jgl::font::Font;
pub type Clip = civ3_jgl::rect::Rect;
pub type PixelFormat = civ3_jgl::surface::SurfaceFormat;

/// ZSoft's PCX header, 128 bytes, as far as the decoders read it.
#[derive(Fields, Clone, Copy, Debug)]
#[layout(pack = 1)]
pub struct PcxHeader {
	/// 0x00, PcxHeader::zsoft
	pub manufacturer: u8,
	/// 0x01, 5 for a 256-colour palette at the end
	pub version: u8,
	/// 0x02, PcxHeader::rle
	pub encoding: u8,
	/// 0x03, 8 for the decoders' files
	pub bits_per_pixel: u8,
	/// 0x04
	pub xmin: u16,
	/// 0x06
	pub ymin: u16,
	/// 0x08
	pub xmax: u16,
	/// 0x0a
	pub ymax: u16,
	/// 0x0c, resolution and the 16-colour palette
	pub pad0: [u8; 0x41 - 0x0c],
	/// 0x41
	pub planes: u8,
	/// 0x42, of a plane, even
	pub bytes_per_line: u16,
	/// 0x44
	pub pad1: [u8; 0x80 - 0x44],
}

impl PcxHeader {
	/// The header at the start of `bytes`, as the decoders copy it, the
	/// bytes past a short file's end as zero.
	pub fn read(bytes: &[u8]) -> Self {
		let mut header = Self {
			manufacturer: 0,
			version: 0,
			encoding: 0,
			bits_per_pixel: 0,
			xmin: 0,
			ymin: 0,
			xmax: 0,
			ymax: 0,
			pad0: [0; 0x41 - 0x0c],
			planes: 0,
			bytes_per_line: 0,
			pad1: [0; 0x80 - 0x44],
		};
		let mut start = [0u8; Self::size as usize];
		let n = bytes.len().min(start.len());
		start[..n].copy_from_slice(&bytes[..n]);
		header.load_bytes(0, Self::size, &start);
		header
	}

	pub const size: u32 = 0x80;
	pub const zsoft: u8 = 0x0a;
	pub const rle: u8 = 1;
	/// The versions from which a file has the palette of 256 colours, which
	/// the decoders read from the file's last 0x300 bytes.
	pub const palette_version: u8 = 4;
	pub const palette_bytes: u32 = 0x300;
	/// A byte with both top bits is a run of its low six bits' count of the
	/// byte after it.
	pub const run: u8 = 0xc0;
	pub const run_count: u8 = 0x3f;
}

/// A surface's class: its vtable (0x006711d0 for the standalone surface;
/// the forms' and other windows' surfaces have their own), which a hash and
/// a layout see as the vtable word, and the window that holds the surface
/// as its member, which the vtable's slot 4 (delegate_window) answers in the
/// original: the standalone surface (0x005f9930) none, a form's thunk
/// (0x00416080) its form. The interface's window arena issues the window's
/// handle.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct SurfaceClass {
	pub vtable: Vtable,
	pub owner_window: Option<WindowId>,
}

impl OriginalLayout for SurfaceClass {
	const LAYOUT: Layout = <Vtable as OriginalLayout>::LAYOUT;
}

impl SaveBytes for SurfaceClass {
	fn save_bytes(&self, _: u32, _: u32, _: &mut [u8]) {
		civ3_base::layout::not_saved()
	}
	fn load_bytes(&mut self, _: u32, _: u32, _: &[u8]) {
		civ3_base::layout::not_saved()
	}
}

impl Visit for SurfaceClass {
	fn visit(&self, h: &mut Hasher<'_>) {
		self.vtable.visit(h);
	}
}

/// The text drawing's hook, cdecl, which the surface's own code never sets:
/// called with (text, x, y, length), its result, if not 0, returned instead
/// of drawing. No callback can be one.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum DrawTextHook {}
civ3_base::pointer_layout!(DrawTextHook);

/// The paragraph drawing's hook, called with each paragraph's (node id,
/// kind) before it draws it, which the surface's own code never sets either.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ParagraphHook {}
civ3_base::pointer_layout!(ParagraphHook);

/// The game's context as the engine's calls that can pump take it: making
/// or ending a surface resets its link and drop-down tables, whose timers'
/// resets flush the ticks already posted (`TimerSink`), whose handlers run
/// on the whole game; and a surface that a window holds is made again by
/// that window's resize (`Window::resize`). The interface implements it on
/// its context. The engine's state is the context's, so the calls reach it
/// through `es` between the ticks they pump; a surface that the context
/// holds (in the engine's arenas, or a form's) is lent to the call.
pub trait SurfaceOwner: TimerSink {
	/// The engine's state.
	fn es(&mut self) -> &mut EngineState;
	/// `Window::resize(width, height, client, bits)` of `window`, whose
	/// surface `surface` is, lent to the call.
	fn resize(
		&mut self,
		window: WindowId,
		surface: &mut Surface,
		width: i32,
		height: i32,
		client: u32,
		bits: u32,
	) -> u32;
}

/// The engine's surface (vtable 0x006711d0), 0x2b8 bytes, which holds one
/// of jgl's surfaces and is what the decoders and the dotted lines draw
/// into, and what the PCX reader reads a file into; its methods are
/// thiscall. jgl's surface keeps it as its owner, and jgl's destructor
/// clears its `jgl_surface`.
#[derive(Fields, Clone, Debug)]
pub struct Surface {
	pub surface_vtable: SurfaceClass,
	/// 0x04, or null; jgl_surface's slots below
	#[hash(skip)]
	pub jgl_surface: Option<JglSurfaceRef>,
	/// 0x08, which the jgl surface is made with; 1 once one is made
	pub jgl_flags: u32,
	/// 0x0c
	#[hash(skip)]
	pub draw_text_hook: Option<DrawTextHook>,
	/// 0x10
	#[hash(skip)]
	pub paragraph_hook: Option<ParagraphHook>,
	/// 0x14: wrapped text: the indent of the lines after the first, which
	/// the surface's own code never sets
	pub indent: i32,
	/// 0x18: what is left of it to apply, taken from `indent` as a text
	/// starts and cleared after its first line
	pub pending_indent: i32,
	/// 0x1c: the count of lines that the last wrapped text took
	pub lines: u32,
	/// 0x20, Surface::init's fifth argument
	pub kind: u32,
	/// 0x24, cleared by the constructor and release; nothing in the engine
	/// reads it
	pub unused_24: u32,
	/// 0x28: whether the OpenGL renderer (0x0062b1a0) has set the pixel
	/// format of the window's DC that the jgl surface gives it, which it
	/// does once.
	pub pixel_format_set: u8,
	/// 0x29
	pub pad0: [u8; 3],
	/// 0x2c, -1 from the constructor and release; nothing in the engine
	/// reads it
	pub unused_2c: i32,
	// The markup that text is read with if `markup` is set, by drawing,
	// finding where a line wraps and measuring, each with a style of its
	// own: 1 after `{` and 2 after `[` (`}` and `]` back to 0), 3 in a link
	// (`$LINK<`, `$DROPLINK`), and doubled brackets for themselves. The tag
	// being read, which they share: 1 in `$LINK<`, 2 in its target, up to
	// `>`. The index of the drop-down being drawn, the digit after
	// `$DROPDOWN` or `$DROPLINK` (-1 from the constructor and release), and
	// the state of one that each of the three is in: 1 in it, 2 at its
	// closing `~`.
	/// 0x30
	pub draw_style: u32,
	/// 0x34
	pub wrap_style: u32,
	/// 0x38
	pub measure_style: u32,
	/// 0x3c
	pub tag: u32,
	/// 0x40, surface_markup from the constructor and release
	pub markup: u32,
	/// 0x44
	pub dropdown: i32,
	/// 0x48
	pub wrap_dropdown: u32,
	/// 0x4c
	pub measure_dropdown: u32,
	/// 0x50
	pub draw_dropdown: u32,
	/// 0x54: the sprite that the end of a drop-down is drawn with, or null,
	/// which the surface's own code never sets; the constructor clears it
	/// and the next field, which nothing in the engine reads.
	#[hash(skip)]
	pub dropdown_arrow: Option<SpriteRef>,
	/// 0x58
	pub unused_58: u32,
	/// 0x5c: a font for each style (Surface::set_font), the first the
	/// default font, and for each style, which the constructor and release
	/// set: the text's colour (0, and -1 for the others, which use the first
	/// style's), its shadow's (-1, none) and the shadow's offset (2, 2). A
	/// colour is an index into the palette, or with bit 31 an RGB colour.
	#[hash(skip)]
	pub fonts: [Option<DrawingFontRef>; 4],
	/// 0x6c
	pub text_colors: [i32; 4],
	/// 0x7c
	pub shadow_colors: [i32; 4],
	/// 0x8c
	pub shadow_dx: [i32; 4],
	/// 0x9c
	pub shadow_dy: [i32; 4],
	/// 0xac, that the reader made, or null
	#[hash(skip)]
	pub own_palette: Option<PaletteRef>,
	/// 0xb0: the hypertext links of the text drawn last, of at most 0x28,
	/// which Surface::reset_links forgets: their count, the spots where
	/// they were drawn (a table, table_construct, of entries of 0x20 bytes:
	/// the link's index and its rectangle), and each one's target: a number,
	/// or -1 for a name, which is copied into a block of the heap (-2 for
	/// none).
	pub link_count: u32,
	/// 0xb4
	#[hash(skip)]
	pub link_spots: RegionMap,
	/// 0x114
	pub link_targets: [i32; 0x28],
	/// 0x1b4, which release frees
	#[hash(skip)]
	pub link_names: [Option<Vec<u8>>; 0x28],
	/// 0x254: the drop-downs' spots, of their text and of their arrows, of
	/// at most 20 (Surface::reset_dropdowns), and their count.
	#[hash(skip)]
	pub dropdown_spots: RegionMap,
	/// 0x2b4
	pub dropdown_count: u32,
}
pub type SurfaceRef = Handle<Surface>;

impl Default for Surface {
	fn default() -> Self {
		Self {
			surface_vtable: SurfaceClass::default(),
			jgl_surface: None,
			jgl_flags: 0,
			draw_text_hook: None,
			paragraph_hook: None,
			indent: 0,
			pending_indent: 0,
			lines: 0,
			kind: 0,
			unused_24: 0,
			pixel_format_set: 0,
			pad0: [0; 3],
			unused_2c: 0,
			draw_style: 0,
			wrap_style: 0,
			measure_style: 0,
			tag: 0,
			markup: 0,
			dropdown: 0,
			wrap_dropdown: 0,
			measure_dropdown: 0,
			draw_dropdown: 0,
			dropdown_arrow: None,
			unused_58: 0,
			fonts: [None; 4],
			text_colors: [0; 4],
			shadow_colors: [0; 4],
			shadow_dx: [0; 4],
			shadow_dy: [0; 4],
			own_palette: None,
			link_count: 0,
			link_spots: RegionMap::default(),
			link_targets: [0; 0x28],
			link_names: std::array::from_fn(|_| None),
			dropdown_spots: RegionMap::default(),
			dropdown_count: 0,
		}
	}
}

impl Surface {
	pub const size: u32 = 0x2b8;
	/// The vtable's slots: 0 (width, height, bits, flags), which is
	/// Surface::init's with a kind of 0; 1 Surface::create (width, height,
	/// bits); 2 release (); 3 the scalar deleting destructor (flags); and 4
	/// (): the window containing this surface, which Surface::create
	/// delegates to (the owner window of its class).
	pub const delegate_slot: u32 = 0x10;
	/// The reader's flags: the palette is the surface's own (`own_palette`;
	/// it must be given none), or a new one of the engine's palette list;
	/// otherwise the palette it is given, or none. With either, the jgl
	/// surface takes the palette's jgl palette once the file is decoded.
	pub const own_palette_mode: u32 = 1;
	pub const from_list: u32 = 2;

	// What Surface::init and the reader return, besides jgl's and the
	// decoders' errors.
	pub const ok: u32 = 0;
	/// no path, or a palette given with own_palette_mode
	pub const bad_argument: u32 = 3;
	/// the own palette not made
	pub const out_of_memory: u32 = 4;
	/// the file not mapped
	pub const not_found: u32 = 6;

	/// Its class's vtable (`surface_class`).
	pub fn surface_vtable(&self) -> Vtable {
		self.surface_vtable.vtable
	}
}

/// Vtable slots of jgl's global object. IsRGB565 always returns 0 (all
/// surfaces are RGB555).
pub mod jgl_object {
	/// (): the game's window, none where it is not open
	pub const window: u32 = 0x20;
	/// (): the game's module
	pub const instance: u32 = 0x24;
	pub const new_surface: u32 = 0x7c;
	pub const destroy_surface: u32 = 0x8c;
	/// (): 1 for RGB565, 0 for RGB555
	pub const is_rgb565: u32 = 0xb4;
}

/// The vtable slots of jgl's surfaces that the decoders and the lines call,
/// all thiscall.
pub mod jgl_surface {
	/// (width, height, bits, flags, which jgl ignores): 0, or an error
	pub const create: u32 = 0x04;
	/// (): the pixels, locked once more, or null for a surface without them
	pub const lock: u32 = 0x10;
	/// (x, y): the pixel's address
	pub const pixel8: u32 = 0x14;
	/// (): the pixels, locked
	pub const bits8: u32 = 0x18;
	/// (x, y), as pixel8
	pub const pixel16: u32 = 0x1c;
	/// (), as bits8
	pub const bits16: u32 = 0x20;
	/// (1), after the caller has written them
	pub const unlock: u32 = 0x24;
	/// (RECT or null, colour, percent): the pixels mixed with the colour
	pub const tint: u32 = 0x48;
	// The text's slots: the font that TextOutA draws with (a font's jgl
	// font, or null), the system font back, the colour as a palette index
	// (DIBINDEX) or as RGB bytes, and the text drawn with its baseline's
	// left end at (x, y).
	/// (jgl font)
	pub const select_font: u32 = 0xa8;
	/// ()
	pub const deselect_font: u32 = 0xac;
	/// (index)
	pub const text_index: u32 = 0xb0;
	/// (red, green, blue)
	pub const text_rgb: u32 = 0xb4;
	/// (x, y, text, length)
	pub const text_out: u32 = 0xb8;
	/// (): the colour that Form::clear, Surface::clear and Form::fill_area
	/// fill with
	pub const clear_colour: u32 = 0xc0;
	/// (): the clip its whole size
	pub const reset_clip: u32 = 0xc4;
	/// (RECT): the clip copied out
	pub const get_clip: u32 = 0xc8;
	/// (): the clip RECT
	pub const clip: u32 = 0xcc;
	// Its rectangle, as the callers use it: copied out to a RECT (a form's
	// whole surface put on the screen, a list's row's frame), and its
	// RECT, whose right less its left the production queue's title is
	// centred in.
	/// (RECT)
	pub const get_bounds: u32 = 0xd0;
	/// (): the RECT
	pub const bounds: u32 = 0xd4;
	/// ()
	pub const width: u32 = 0xd8;
	/// ()
	pub const height: u32 = 0xdc;
	/// (): in pixels
	pub const pitch: u32 = 0xe0;
	/// (): its pixel format, the bits at +0 and the colour format at +4
	pub const format: u32 = 0xe4;
	/// (jgl palette)
	pub const set_palette: u32 = 0xec;
}

pub fn drawing_surface(surface: &Surface) -> Option<JglSurfaceRef> {
	surface.jgl_surface
}

/// The holder that the engine's surfaces give jgl's (graphsy slot 0x7c's
/// first argument, the surface as jgl's `EngineSurface`): jgl tests only
/// whether a surface has one, and the engine clears its own `jgl_surface`
/// as it deletes the jgl surface, as jgl's destructor clears it through the
/// holder, so every engine surface gives the same.
pub const surface_holder: EngineSurfaceId = Handle::from_parts(0, 0);

/// The pixels of jgl's surface `graphics` lent to `f`: the bytes that its
/// pixel addresses (`PixelAt`, from bits8, pixel8 and the rest) are offsets
/// into, as the original's pointers point into them. None where it has no
/// pixels.
pub fn with_surface_pixels<T>(
	jgl: &mut JglState,
	graphics: JglSurfaceRef,
	f: impl FnOnce(&mut [u8]) -> T,
) -> Option<T> {
	jgl.surfaces[graphics].with_pixels(|pixels, _| f(pixels))
}

/// jgl's palette's lookup tables of 256 pixels, which the 16-bit decoder
/// and lines convert palette indices through.
pub mod jgl_palette {
	/// ()
	pub const lut555: u32 = 0x18;
	/// (): RGB565's, which no surface takes
	pub const lut565: u32 = 0x1c;
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layouts() {
		assert_eq!(civ3_base::original_offset!(PcxHeader, "version"), 0x01);
		assert_eq!(civ3_base::original_offset!(PcxHeader, "encoding"), 0x02);
		assert_eq!(
			civ3_base::original_offset!(PcxHeader, "bits_per_pixel"),
			0x03
		);
		assert_eq!(civ3_base::original_offset!(PcxHeader, "xmin"), 0x04);
		assert_eq!(civ3_base::original_offset!(PcxHeader, "ymin"), 0x06);
		assert_eq!(civ3_base::original_offset!(PcxHeader, "xmax"), 0x08);
		assert_eq!(civ3_base::original_offset!(PcxHeader, "ymax"), 0x0a);
		assert_eq!(civ3_base::original_offset!(PcxHeader, "planes"), 0x41);
		assert_eq!(
			civ3_base::original_offset!(PcxHeader, "bytes_per_line"),
			0x42
		);
		assert_eq!(PcxHeader::LAYOUT.size, PcxHeader::size);

		assert_eq!(civ3_base::original_offset!(Surface, "jgl_surface"), 0x04);
		assert_eq!(civ3_base::original_offset!(Surface, "draw_text_hook"), 0x0c);
		assert_eq!(
			civ3_base::original_offset!(Surface, "pixel_format_set"),
			0x28
		);
		assert_eq!(civ3_base::original_offset!(Surface, "draw_style"), 0x30);
		assert_eq!(civ3_base::original_offset!(Surface, "dropdown_arrow"), 0x54);
		assert_eq!(civ3_base::original_offset!(Surface, "fonts"), 0x5c);
		assert_eq!(civ3_base::original_offset!(Surface, "own_palette"), 0xac);
		assert_eq!(civ3_base::original_offset!(Surface, "link_spots"), 0xb4);
		assert_eq!(civ3_base::original_offset!(Surface, "link_targets"), 0x114);
		assert_eq!(civ3_base::original_offset!(Surface, "link_names"), 0x1b4);
		assert_eq!(
			civ3_base::original_offset!(Surface, "dropdown_spots"),
			0x254
		);
		assert_eq!(
			civ3_base::original_offset!(Surface, "dropdown_count"),
			0x2b4
		);
		assert_eq!(Surface::LAYOUT.size, Surface::size);
		assert_eq!(Clip::LAYOUT.size, 0x10);
		assert_eq!(civ3_base::original_offset!(PixelFormat, "rgb565"), 0x04);
	}
}
