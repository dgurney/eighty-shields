//! jgl.dll's surface object (vtable 0x10068238, 0x4d4 bytes).

use civ3_base::{Fields, Handle, Vtable};

use crate::blit::{Source, lend, load16, store16};
use crate::font::JglFontRef;
use crate::object::{GsObject, ObjectRef};
use crate::palette::{JglPaletteRef, PaletteHolder, global_jgl_palette, global_palette, rgb555};
use crate::rect::Rect;
use crate::state::JglState;

/// The exe's engine surface (`civ3_engine::pcx::Buffer`), which holds a jgl surface,
/// as jgl reaches it apart from the game: its +4 keeps the jgl surface,
/// which the jgl surface's destructor clears and graphsy's present reads.
/// The engine's surface implements it. Its slot 0, which makes the jgl
/// surface, and slot 0x08, which releases it, need the game's whole state
/// (making a surface pumps the posted timer ticks), so jgl calls them
/// through the event sink (`EventSink::make_surface`, `release_surface`).
pub trait EngineBuffer {
	/// Its +4 (`civ3_engine::pcx::Buffer::jgl_buffer`): its jgl surface, or none.
	fn jgl_buffer(&mut self) -> &mut Option<JglBufferRef>;
}

/// The exe's surfaces as jgl names them: an identity the engine gives each
/// engine surface, which jgl cannot name.
pub enum EngineBufferObject {}
pub type EngineBufferId = Handle<EngineBufferObject>;

/// A pointer into a surface's or a sprite's pixels: its byte offset from
/// the pixels' start, which wraps as the original's 32-bit pointers do.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, PartialOrd, Ord)]
pub struct PixelAt(pub u32);
civ3_base::pointer_layout!(PixelAt);

/// Surface pixel format (+0x24). jgl.dll always constructs RGB555 surfaces
/// (`JGLSys::screen_mask` at 0x1003bf10 returns 0), so RGB565 paths are omitted.
#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct BufferFormat {
	/// 8 or 16
	pub bits: i32,
	/// 0: RGB555 (1 would be RGB565)
	pub rgb565: i32,
}

/// The slots of a surface's vtable, all thiscall.
pub mod surface_slot {
	/// (): its drawing surface deleted
	pub const CLOSE: u32 = 0x08;
	/// (x, y): the pixel's address, locked once more, or null
	pub const GET_DATA_AT: u32 = 0x0c;
	/// (): its pixels, locked once more, or null for one without
	pub const GET_DATA: u32 = 0x10;
	/// (x, y): the same as pixel, through slot 0x0c
	pub const GET_DATA_8_AT: u32 = 0x14;
	/// (): its pixels, locked once more (lock again)
	pub const GET_DATA_8: u32 = 0x18;
	/// (x, y): as pixel8
	pub const GET_DATA_16_AT: u32 = 0x1c;
	/// (): its pixels, locked once more (lock again)
	pub const GET_DATA_16: u32 = 0x20;
	/// (count): as many locks undone
	pub const RELEASE_DATA: u32 = 0x24;
	/// (): its DC, held once more
	pub const GET_HDC: u32 = 0x28;
	/// (count): as many holds undone
	pub const RELEASE_HDC: u32 = 0x2c;
	/// (RECT): the clip that RECT within its bounds
	pub const SET_CLIP: u32 = 0x34;
	/// (RECT or null, colour)
	pub const FILL: u32 = 0x44;
	/// (RECT, 256 palette indices)
	pub const MAP_COLORS: u32 = 0x5c;
	/// (x0, y0, x1, y1, colour, unused)
	pub const LINE: u32 = 0x64;
	/// (RECT): its clip copied out
	pub const GET_CLIP: u32 = 0xc8;
	/// (): its clip RECT
	pub const CLIP: u32 = 0xcc;
	/// (): its bounds RECT
	pub const BOUNDS: u32 = 0xd4;
	/// (): its bounds' width
	pub const WIDTH: u32 = 0xd8;
	/// (): its bounds' height
	pub const HEIGHT: u32 = 0xdc;
	/// (): the pixels of a row
	pub const PITCH: u32 = 0xe0;
	/// (): its BufferFormat
	pub const PIXFORMAT: u32 = 0xe4;
	/// (): its palette, or null
	pub const CURRENT_PALETTE: u32 = 0xe8;
}

/// A BITMAPINFOHEADER.
#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct BitmapInfoHeader {
	pub size: u32,
	pub width: i32,
	/// below 0: rows top down
	pub height: i32,
	pub planes: u16,
	pub bit_count: u16,
	pub compression: u32,
	pub size_image: u32,
	pub x_pels_per_meter: i32,
	pub y_pels_per_meter: i32,
	pub colours_used: u32,
	pub colours_important: u32,
}

/// JGLBuffer (0x4d4 bytes, ctor 0x100015f0; DIB section allocated by slot
/// 0x04, 0x10001800).
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct JglBuffer {
	pub vtable: Vtable,
	pub object_reserved: u32,
	// The derived constructor clears 0x08. No GSObject or drawing
	// method uses it.
	/// a CRITICAL_SECTION
	#[layout(offset = 0xc)]
	pub lock: [u8; 0x18],
	/// Its pixel format, which slot 0xe4 points to: as BufferFormat, then
	/// the channels' shifts and masks of its 16-bit pixels, RGB555's.
	pub pixel_format: BufferFormat,
	pub red_shift: u16,
	pub green_shift: u16,
	pub blue_shift: u16,
	pub red_mask: u16,
	pub green_mask: u16,
	pub blue_mask: u16,
	pub width: i32,
	pub height: i32,
	/// in pixels: the width rounded up to 4 bytes
	pub pitch: i32,
	pub clip: Rect,
	/// (0, 0, width, height)
	pub bounds: Rect,
	// JGLBuffer leaves 0x64..0x74 untouched. It clears the byte at 0x74
	// on construction and never consults it, including on a clip reset.
	/// Serial of the palette last applied to the colour table (slot 0xec).
	#[layout(offset = 0x78)]
	pub colours_serial: u32,
	/// its Palette, or null
	#[hash(skip)]
	pub palette: Option<JglPaletteRef>,
	/// Its owner, which graphsy slot 0x7c (0x1003bff0) is given: the exe's
	/// engine surface, whose jgl_buffer (its +4) keeps it and which the
	/// destructor clears.
	#[hash(skip)]
	pub holder: Option<EngineBufferId>,
	/// The BITMAPINFO of its DIB section in the original: the header and
	/// 256 colours, which its drawing surface is made of.
	pub info: BitmapInfoHeader,
	/// RGBQUADs
	pub colours: [u32; 256],
	/// 1 where its clip is not its bounds: where the original kept the HRGN
	/// selected as its DC's clip.
	pub clipped: u32,
	/// The original's DIB section and the bitmap its DC held before it
	/// (HBITMAPs), which the constructor clears and nothing else writes: the
	/// drawing surface is both.
	pub old_bitmap: u32,
	pub bitmap: u32,
	/// the DC, while slot 0x28 holds it
	pub dc_held: u32,
	/// Its drawing surface (the platform's surface), in the original a
	/// memory DC with its DIB section selected: the exe's blits and line
	/// object draw on it, as they drew through the DC. Of its value, the
	/// game's code only tests whether it is 0 (destroy here, the line
	/// object's init); the rest pass it on to the platform.
	pub dc: u32,
	/// The drawing surface's pixels, which the platform keeps, draws into
	/// and presents: their start, which slots 0x0c to 0x20 give offsets
	/// from (`with_pixels` lends them); none until a drawing surface is
	/// made. Destroying the drawing surface leaves it, as the original
	/// leaves its pointer.
	#[hash(skip)]
	pub pixels: Option<PixelAt>,
	/// slot 0x28's, which slot 0x2c undoes
	pub dc_holds: i32,
	/// slot 0x10's, which slot 0x24 undoes
	pub locks: i32,
	/// the pixels while locked
	#[hash(skip)]
	pub locked: Option<PixelAt>,
	/// What clears it (slot 0xc0): RGB555's magenta with bit 31 set, which
	/// the constructor picks by `JGLSys::screen_mask` (BufferFormat). Slot
	/// 0x84 draws the surface with it as its sprite's key.
	pub clear_colour: u32,
}
pub type JglBufferRef = Handle<JglBuffer>;

impl Default for JglBuffer {
	fn default() -> Self {
		Self {
			vtable: Vtable::NONE,
			object_reserved: 0,

			lock: [0; 0x18],
			pixel_format: BufferFormat::default(),
			red_shift: 0,
			green_shift: 0,
			blue_shift: 0,
			red_mask: 0,
			green_mask: 0,
			blue_mask: 0,
			width: 0,
			height: 0,
			pitch: 0,
			clip: Rect::default(),
			bounds: Rect::default(),

			colours_serial: 0,
			palette: None,
			holder: None,
			info: BitmapInfoHeader::default(),
			colours: [0; 256],
			clipped: 0,
			old_bitmap: 0,
			bitmap: 0,
			dc_held: 0,
			dc: 0,
			pixels: None,
			dc_holds: 0,
			locks: 0,
			locked: None,
			clear_colour: 0,
		}
	}
}

// What the slots return besides 0.
const FAILED: u32 = 1;
/// a size below 0, or no surface, rectangle or pixels
const BAD_ARGUMENT: u32 = 3;
/// a DC not held
const NOT_HELD: u32 = 7;
/// a surface, rectangle or palette needed but null
const MISSING: u32 = 0x10;
const BAD_BITS: u32 = 0x17;

/// What create shows where it makes no DIB section, and its caption.
const STR_DRAW_BUFFER_FAILED: &[u8] = b"Unable to allocate draw-buffer; terminating program.";
civ3_base::jgl_string!(STR_FATAL_ERROR = b"FATAL ERROR");

/// A colours_serial that no palette's serial number is.
const NO_SERIAL: u32 = 0xffff_ffff;

/// RGB555's magenta, with bit 31 set: the colour that clears a surface.
const CLEAR_RGB555: u32 = 0x8000_7c1f;

/// The surface `surface` of the arena, which the caller holds as live.
pub(crate) fn live(jgl: &mut JglState, surface: JglBufferRef) -> &mut JglBuffer {
	jgl.surfaces
		.get_mut(surface)
		.expect("a surface in use is live")
}

pub(crate) fn platform_rect(r: &Rect) -> civ3_render2d::Rect {
	civ3_render2d::Rect {
		left: r.left,
		top: r.top,
		right: r.right,
		bottom: r.bottom,
	}
}

/// What the two draws behind share: the rectangle at (x, y) of the surface
/// moved to its first pixel on it, cut to its width and height, then onto
/// `onto` at (to_x, to_y), cut to its clip, where the originals' frames have
/// it for IntersectRect. None where nothing is left.
struct Placed {
	/// The first pixel drawn of the surface.
	x: i32,
	y: i32,
	/// Where it is drawn on `onto`.
	to: Rect,
}

fn place(
	jgl: &mut JglState,
	surface: JglBufferRef,
	onto: JglBufferRef,
	mut x: i32,
	mut y: i32,
	mut to_x: i32,
	mut to_y: i32,
	mut width: i32,
	mut height: i32,
) -> Option<Placed> {
	if x < 0 {
		width += x;
		to_x -= x;
		x = 0;
	}
	if y < 0 {
		height += y;
		to_y -= y;
		y = 0;
	}
	let surface_data = live(jgl, surface);
	let self_width = surface_data.width() as i32;
	let self_height = surface_data.height() as i32;
	if x > self_width || y > self_height {
		return None;
	}
	if x + width > self_width {
		width = self_width - x;
	}
	if y + height > self_height {
		height = self_height - y;
	}
	let clip = *live(jgl, onto).clip_rect();
	let r = Rect {
		left: to_x,
		top: to_y,
		right: to_x + width,
		bottom: to_y + height,
	}
	.intersect(clip);
	if r.empty() {
		return None;
	}
	Some(Placed {
		x: x + r.left - to_x,
		y: y + r.top - to_y,
		to: r,
	})
}

impl JglBuffer {
	/// Of `holder`'s (0x100015f0): the surface at `surface`, which the arena
	/// holds zeroed, constructed: the base's, then its own.
	pub fn construct(jgl: &mut JglState, surface: JglBufferRef, holder: Option<EngineBufferId>) {
		GsObject::construct(jgl, ObjectRef::Surface(surface));
		let surface_data = live(jgl, surface);
		surface_data.vtable = civ3_base::jgl_vtable!(JGL_BUFFER_VTABLE);

		surface_data.pixel_format.rgb565 = 0;
		surface_data.width = 0;
		surface_data.height = 0;
		surface_data.pitch = 0;
		surface_data.bounds = Rect::default();

		// None yet, so that the first set_palette sets the colours. The
		// original leaves the debug heap's 0xcdcdcdcd, which no palette's
		// serial number equals: its constructor (0x1003cee0) and invalidate
		// (0x1003cfa0) set 0, and renew (0x1003cfb0) a number of 1 to 0xffff.
		surface_data.colours_serial = NO_SERIAL;
		surface_data.palette = None;
		surface_data.holder = holder;
		surface_data.info = BitmapInfoHeader {
			size: 0x28,
			planes: 1,
			bit_count: 8,
			colours_used: 256,
			..BitmapInfoHeader::default()
		};
		surface_data.clipped = 0;
		surface_data.old_bitmap = 0;
		surface_data.bitmap = 0;
		surface_data.dc_held = 0;
		surface_data.dc = 0;
		surface_data.pixels = None;
		surface_data.dc_holds = 0;
		surface_data.locks = 0;
		// The original initializes the critical section `lock` here, which
		// nothing ever enters. It asks `JGLSys::screen_mask` (slot 0xb4) to
		// pick RGB565's magenta or this one; it answers 0 (BufferFormat).
		surface_data.clear_colour = CLEAR_RGB555;
	}

	/// The destructor (0x10001710): the holder's pointer to it cleared
	/// (`holder` is its holder, resolved by the caller) and its drawing
	/// surface destroyed, then the base's.
	pub fn destruct(
		jgl: &mut JglState,
		surface: JglBufferRef,
		holder: Option<&mut dyn EngineBuffer>,
	) {
		let surface_data = live(jgl, surface);
		if surface_data.holder.is_some()
			&& let Some(holder) = holder
		{
			*holder.jgl_buffer() = None;
		}
		surface_data.close();
		GsObject::destruct(jgl, ObjectRef::Surface(surface));
	}

	/// Destroyed and freed (its scalar deleting destructor, 0x100015d0).
	pub fn delete(
		jgl: &mut JglState,
		surface: JglBufferRef,
		holder: Option<&mut dyn EngineBuffer>,
	) {
		Self::destruct(jgl, surface, holder);
		jgl.surfaces.remove(surface);
	}

	/// Slot 0x04 (0x10001800): make its drawing surface, top down; the
	/// program ends where there is no memory for it.
	pub fn do_init(
		jgl: &mut JglState,
		surface: JglBufferRef,
		width: i32,
		height: i32,
		bits: i32,
	) -> u32 {
		if width < 0 || height < 0 {
			return BAD_ARGUMENT;
		}
		{
			let surface_data = live(jgl, surface);
			if width == surface_data.width
				&& height == surface_data.height
				&& (surface_data.pixel_format.bits == bits || bits == 0)
			{
				return 0;
			}
			surface_data.close();
		}
		let chosen = if bits == 0 {
			// The display's bits, which the original asks graphsy for
			// (0x10001868).
			let graphsy = jgl
				.graphsy
				.expect("graphsy is open before surfaces are made");
			let display = jgl
				.graphsy_objects
				.get(graphsy)
				.expect("graphsy is live")
				.screen_bpp();
			if display != 0 { display } else { 8 }
		} else {
			bits
		};
		let surface_data = live(jgl, surface);
		surface_data.pixel_format.bits = chosen;
		// The original makes a memory DC, then a DIB section of the
		// BITMAPINFO selected into it.
		surface_data.info.height = -height;
		surface_data.info.bit_count = surface_data.pixel_format.bits as u16;
		surface_data.info.width = width;
		surface_data.info.colours_used = 0;
		let made = civ3_render2d::surface::create(
			width,
			height,
			surface_data.pixel_format.bits as u32,
			&surface_data.colours,
		);
		surface_data.dc = made;
		surface_data.pixels = (made != 0).then_some(PixelAt(0));
		if made == 0 {
			// The original formats the system's message into its frame's
			// 0x400 bytes, which nothing shows; then the program ends.
			civ3_window::dialog::message(
				STR_DRAW_BUFFER_FAILED,
				STR_FATAL_ERROR.get(),
				civ3_window::dialog::Buttons::Ok,
				civ3_window::dialog::Icon::Warning,
			);
			civ3_core::lifetime::terminate(4);
		}
		// The pitch in pixels, of rows of whole dwords but for 24 and 32
		// bits, whose rows the original rounds otherwise.
		let w = width as u32;
		surface_data.pitch = match surface_data.pixel_format.bits {
			8 => w.next_multiple_of(4) as i32,
			16 | 24 => w.next_multiple_of(2) as i32,
			32 => width,
			_ => return BAD_BITS,
		};
		surface_data.width = width;
		surface_data.height = height;
		// RGB555, whatever the bits.
		surface_data.pixel_format.rgb565 = 0;
		surface_data.red_shift = 10;
		surface_data.green_shift = 5;
		surface_data.blue_shift = 0;
		surface_data.red_mask = 0x7c00;
		surface_data.green_mask = 0x3e0;
		surface_data.blue_mask = 0x1f;
		surface_data.bounds = Rect {
			left: 0,
			top: 0,
			right: width,
			bottom: height,
		};
		let bounds = surface_data.bounds;
		surface_data.set_clip(Some(&bounds));
		0
	}

	/// Slot 0x08: its drawing surface deleted, and with it its clip's
	/// region.
	pub fn close(&mut self) {
		let dc = self.dc;
		if dc != 0 {
			self.dc_holds = 0;
			self.locks = 0;
			civ3_render2d::surface::destroy(dc);
			self.dc_held = 0;
			self.dc = 0;
		}
		self.clipped = 0;
	}

	/// Slot 0x28: its DC, held once more.
	pub fn get_hdc(&mut self) -> u32 {
		let dc = self.dc;
		self.dc_held = dc;
		self.dc_holds += 1;
		dc
	}

	/// Slot 0x2c's body: `count` holds undone, and at none or fewer, the
	/// count and the held DC cleared. The count, as it went.
	pub fn do_release_hdc(&mut self, count: i32) -> i32 {
		let left = self.dc_holds - count;
		self.dc_holds = left;
		if left <= 0 {
			self.dc_held = 0;
			self.dc_holds = 0;
		}
		left
	}

	/// Slot 0x34: the clip that `rect` within its bounds, and the drawing
	/// surface clipped to it. The original copies `rect` where its frame has
	/// it first, as it may be the clip itself, which IntersectRect writes.
	pub fn set_clip(&mut self, rect: Option<&Rect>) -> u32 {
		let Some(&copy) = rect else {
			return BAD_ARGUMENT;
		};
		self.clip = self.bounds.intersect(copy);
		if self.clip.empty() {
			return FAILED;
		}
		let dc = self.get_hdc();
		if dc != 0 {
			// The original deletes the old clip region and selects a new
			// one, or none where the clip is the bounds.
			if self.clip == self.bounds {
				self.clipped = 0;
				civ3_render2d::surface::reset_clip(dc);
			} else {
				self.clipped = 1;
				civ3_render2d::surface::set_clip(dc, platform_rect(&self.clip));
			}
		}
		self.release_hdc(1);
		0
	}

	/// Slot 0x40: its rectangle `from` copied onto `onto`'s `to`, each
	/// drawing surface held while it is.
	pub fn copy_rects(
		jgl: &mut JglState,
		surface: JglBufferRef,
		onto: Option<JglBufferRef>,
		from: Option<&Rect>,
		to: Option<&Rect>,
	) -> u32 {
		let (Some(onto), Some(from), Some(to)) = (onto, from, to) else {
			return MISSING;
		};
		let onto_dc = live(jgl, onto).get_hdc();
		if onto_dc == 0 {
			return NOT_HELD;
		}
		let dc = live(jgl, surface).get_hdc();
		if dc == 0 {
			live(jgl, onto).release_hdc(1);
			return NOT_HELD;
		}
		civ3_render2d::surface::blit(onto_dc, platform_rect(to), dc, platform_rect(from));
		live(jgl, onto).release_hdc(1);
		live(jgl, surface).release_hdc(1);
		0
	}

	/// Slot 0x38: an 8-bit surface drawn onto `onto` only where `onto`
	/// has `key`. The original asks `onto` for its format before it tests it
	/// for null.
	pub fn draw_behind(
		jgl: &mut JglState,
		surface: JglBufferRef,
		onto: JglBufferRef,
		x: i32,
		y: i32,
		to_x: i32,
		to_y: i32,
		width: i32,
		height: i32,
		key: u32,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		if live(jgl, surface).format().bits != 8 {
			return BAD_BITS;
		}
		let onto_bits = live(jgl, onto).format().bits;
		if onto_bits != 8 && onto_bits != 16 {
			return BAD_BITS;
		}
		let Some(p) = place(jgl, surface, onto, x, y, to_x, to_y, width, height) else {
			return 0;
		};
		if onto_bits == 8 {
			Self::draw_behind_8_to_8(jgl, surface, onto, &p, key)
		} else {
			Self::draw_behind_8_to_16(jgl, surface, onto, &p, key, global)
		}
	}

	/// `draw_behind` onto a 16-bit surface; `global` is graphsy's global
	/// palette holder (`JglState::global_palette_holder`), resolved by the
	/// caller. Where the surface's pixel is null, `onto` is left locked.
	fn draw_behind_8_to_16(
		jgl: &mut JglState,
		surface: JglBufferRef,
		onto: JglBufferRef,
		p: &Placed,
		key: u32,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		// Its own palette, or the global holder's, which the original takes
		// without asking whether there is a holder.
		let palette = live(jgl, surface)
			.palette
			.or_else(|| global_jgl_palette(global_palette(global)));
		let Some(palette) = palette else {
			return MISSING;
		};
		// The table of `onto`'s format, which is RGB555 (BufferFormat).
		let table = rgb555(jgl, palette);
		let Some(PixelAt(mut to)) = live(jgl, onto).get_data_16_at(p.to.left, p.to.top) else {
			return BAD_ARGUMENT;
		};
		let Some(PixelAt(mut from)) = live(jgl, surface).get_data_8_at(p.x, p.y) else {
			return BAD_ARGUMENT;
		};
		let to_pitch = live(jgl, onto).pitch();
		let from_pitch = live(jgl, surface).pitch();
		let onto_dc = live(jgl, onto).dc;
		let dc = live(jgl, surface).dc;
		// IntersectRect left a rectangle that is not empty.
		let rows = (p.to.bottom - p.to.top) as u32;
		let columns = (p.to.right - p.to.left) as u32;
		let keyed = table[(key & 0xff) as usize];
		lend(onto_dc, Source::Surface(dc), |pixels, reads| {
			for _ in 0..rows {
				for _ in 0..columns {
					if load16(pixels, to) == keyed {
						let index = reads
							.byte(pixels, from)
							.expect("a draw behind reads within its surface");
						store16(pixels, to, table[usize::from(index)]);
					}
					from += 1;
					to += 2;
				}
				from += from_pitch - columns;
				to += 2 * (to_pitch - columns);
			}
		});
		live(jgl, surface).release_data(1);
		live(jgl, onto).release_data(1);
		0
	}

	/// As draw_behind_8_to_16, with the key's index and the pixels
	/// themselves.
	fn draw_behind_8_to_8(
		jgl: &mut JglState,
		surface: JglBufferRef,
		onto: JglBufferRef,
		p: &Placed,
		key: u32,
	) -> u32 {
		let Some(PixelAt(mut to)) = live(jgl, onto).get_data_8_at(p.to.left, p.to.top) else {
			return BAD_ARGUMENT;
		};
		let Some(PixelAt(mut from)) = live(jgl, surface).get_data_8_at(p.x, p.y) else {
			return BAD_ARGUMENT;
		};
		let to_pitch = live(jgl, onto).pitch();
		let from_pitch = live(jgl, surface).pitch();
		let onto_dc = live(jgl, onto).dc;
		let dc = live(jgl, surface).dc;
		let rows = (p.to.bottom - p.to.top) as u32;
		let columns = (p.to.right - p.to.left) as u32;
		let keyed = key as u8;
		lend(onto_dc, Source::Surface(dc), |pixels, reads| {
			for _ in 0..rows {
				for _ in 0..columns {
					if pixels[to as usize] == keyed {
						pixels[to as usize] = reads
							.byte(pixels, from)
							.expect("a draw behind reads within its surface");
					}
					from += 1;
					to += 1;
				}
				from += from_pitch - columns;
				to += to_pitch - columns;
			}
		});
		live(jgl, surface).release_data(1);
		live(jgl, onto).release_data(1);
		0
	}

	/// Slot 0xa8's body: the jgl font `font` (what the holder's font
	/// pointer holds) selected; its platform font is its +0x18, which the
	/// original reads after it holds the DC.
	pub fn do_select_font(jgl: &mut JglState, surface: JglBufferRef, font: Option<JglFontRef>) {
		let dc = live(jgl, surface).get_hdc();
		let selected = jgl
			.fonts
			.get(font.expect("a selected font is made"))
			.expect("a selected font is live")
			.font;
		civ3_render2d::surface::set_font(dc, selected);
		live(jgl, surface).release_hdc(1);
	}

	/// Slot 0xac's body: the original selects the stock SYSTEM_FONT.
	pub fn do_deselect_font(&mut self) {
		let dc = self.get_hdc();
		civ3_render2d::surface::set_font(dc, civ3_render2d::text::system_font());
		self.release_hdc(1);
	}

	/// Slot 0xb0's body: the text in a colour of the colour table's index
	/// (the original's DIBINDEX COLORREF).
	pub fn text_index(&mut self, index: u16) {
		let dc = self.get_hdc();
		civ3_render2d::surface::set_text_color(
			dc,
			civ3_render2d::surface::Color {
				indexed: true,
				index,
				..Default::default()
			},
		);
		self.release_hdc(1);
	}

	/// Slot 0xb4's body.
	pub fn text_rgb(&mut self, red: u8, green: u8, blue: u8) {
		let dc = self.get_hdc();
		civ3_render2d::surface::set_text_color(
			dc,
			civ3_render2d::surface::Color {
				red,
				green,
				blue,
				..Default::default()
			},
		);
		self.release_hdc(1);
	}

	/// Slot 0xb8's body: `length` bytes of `text`, its baseline at y, over
	/// what is there: create's TA_BASELINE and TRANSPARENT in the original.
	pub fn do_write_text(&mut self, x: i32, y: i32, text: &[u8], length: i32) {
		let dc = self.get_hdc();
		// No more than `text` holds: the original reads on past a length
		// longer than the caller's text.
		let length = text.len().min(length as u32 as usize);
		civ3_render2d::surface::draw_text(dc, x, y, &text[..length]);
		self.release_hdc(1);
	}

	/// Slot 0xec: its palette, and its colour table made of it where its
	/// serial number is new. The colours go through a buffer where the
	/// original's frame has it (0x400 bytes), and the colour table set
	/// (SetDIBColorTable's) is that of the DC that get_hdc left in dc_held.
	/// Without a palette eax is left as it was; with colours already of its
	/// serial number it is that number, and where the DC is not held 0.
	pub fn set_current_palette(
		jgl: &mut JglState,
		surface: JglBufferRef,
		palette: Option<JglPaletteRef>,
	) -> u32 {
		let Some(palette) = palette else {
			return 0;
		};
		let mut quads = [0u32; 256];
		let serial = {
			let p = jgl.palettes.get(palette).expect("a palette set is live");
			p.colour_table(&mut quads);
			p.serial
		};
		let surface_data = live(jgl, surface);
		surface_data.palette = Some(palette);
		if surface_data.colours_serial == serial {
			return serial;
		}
		surface_data.colours_serial = serial;
		if surface_data.get_hdc() == 0 {
			return 0;
		}
		civ3_render2d::surface::set_palette(surface_data.dc_held, &quads);
		surface_data.release_hdc(1)
	}

	/// The drawing surface's pixels lent to `draw`, as the exe's own drawing
	/// reaches them through the addresses slots 0x0c to 0x20 give (offsets
	/// into these); none where it has none.
	pub fn with_pixels<T>(
		&self,
		draw: impl FnOnce(&mut [u8], civ3_render2d::surface::PixelLayout) -> T,
	) -> Option<T> {
		self.pixels?;
		civ3_render2d::surface::with_pixels(self.dc, draw)
	}
}
