//! jgl.dll's surface object (vtable 0x10068238, 0x4d4 bytes).

use civ3_base::{Fields, Handle, Vtable};

use crate::blit::{Source, lend, load16, store16};
use crate::font::FontRef;
use crate::object::{Object, ObjectRef};
use crate::palette::{PaletteHolder, PaletteRef, global_jgl_palette, global_palette, rgb555};
use crate::rect::Rect;
use crate::state::JglState;

/// The exe's engine surface (`civ3::Surface`), which holds a jgl surface,
/// as jgl reaches it apart from the game: its +4 keeps the jgl surface,
/// which the jgl surface's destructor clears and graphsy's present reads.
/// The engine's surface implements it. Its slot 0, which makes the jgl
/// surface, and slot 0x08, which releases it, need the game's whole state
/// (making a surface pumps the posted timer ticks), so jgl calls them
/// through the event sink (`EventSink::make_surface`, `release_surface`).
pub trait EngineSurface {
	/// Its +4 (`civ3::Surface::jgl_surface`): its jgl surface, or none.
	fn jgl_surface(&mut self) -> &mut Option<SurfaceRef>;
}

/// The exe's surfaces as jgl names them: an identity the engine gives each
/// engine surface, which jgl cannot name.
pub enum EngineSurfaceObject {}
pub type EngineSurfaceId = Handle<EngineSurfaceObject>;

/// A pointer into a surface's or a sprite's pixels: its byte offset from
/// the pixels' start, which wraps as the original's 32-bit pointers do.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, PartialOrd, Ord)]
pub struct PixelAt(pub u32);
civ3_base::pointer_layout!(PixelAt);

/// Surface pixel format (+0x24). jgl.dll always constructs RGB555 surfaces
/// (IsRGB565 at 0x1003bf10 returns 0), so RGB565 paths are omitted.
#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct SurfaceFormat {
	/// 8 or 16
	pub bits: i32,
	/// 0: RGB555 (1 would be RGB565)
	pub rgb565: i32,
}

/// The slots of a surface's vtable, all thiscall.
pub mod surface_slot {
	/// (): its drawing surface deleted
	pub const destroy: u32 = 0x08;
	/// (x, y): the pixel's address, locked once more, or null
	pub const pixel: u32 = 0x0c;
	/// (): its pixels, locked once more, or null for one without
	pub const lock: u32 = 0x10;
	/// (x, y): the same as pixel, through slot 0x0c
	pub const pixel8: u32 = 0x14;
	/// (): its pixels, locked once more (lock again)
	pub const bits8: u32 = 0x18;
	/// (x, y): as pixel8
	pub const pixel16: u32 = 0x1c;
	/// (): its pixels, locked once more (lock again)
	pub const bits16: u32 = 0x20;
	/// (count): as many locks undone
	pub const unlock: u32 = 0x24;
	/// (): its DC, held once more
	pub const hold_dc: u32 = 0x28;
	/// (count): as many holds undone
	pub const release_dc: u32 = 0x2c;
	/// (RECT): the clip that RECT within its bounds
	pub const set_clip: u32 = 0x34;
	/// (RECT or null, colour)
	pub const fill: u32 = 0x44;
	/// (RECT, 256 palette indices)
	pub const remap: u32 = 0x5c;
	/// (x0, y0, x1, y1, colour, unused)
	pub const line: u32 = 0x64;
	/// (RECT): its clip copied out
	pub const get_clip: u32 = 0xc8;
	/// (): its clip RECT
	pub const clip: u32 = 0xcc;
	/// (): its bounds RECT
	pub const bounds: u32 = 0xd4;
	/// (): its bounds' width
	pub const width: u32 = 0xd8;
	/// (): its bounds' height
	pub const height: u32 = 0xdc;
	/// (): the pixels of a row
	pub const pitch: u32 = 0xe0;
	/// (): its SurfaceFormat
	pub const format: u32 = 0xe4;
	/// (): its palette, or null
	pub const palette: u32 = 0xe8;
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

/// Surface (0x4d4 bytes, ctor 0x100015f0; DIB section allocated by slot
/// 0x04, 0x10001800).
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct Surface {
	pub vtable: Vtable,
	pub unknown_04: u32,
	pub unknown_08: u32,
	/// a CRITICAL_SECTION
	pub lock: [u8; 0x18],
	/// Its pixel format, which slot 0xe4 points to: as SurfaceFormat, then
	/// the channels' shifts and masks of its 16-bit pixels, RGB555's.
	pub pixel_format: SurfaceFormat,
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
	pub unknown_64: [u8; 0x10],
	/// The constructor clears it; nothing of the surface's own code reads
	/// it.
	pub unknown_74: u8,
	pub unknown_75: [u8; 3],
	/// Serial of the palette last applied to the colour table (slot 0xec).
	pub colours_serial: u32,
	/// its Palette, or null
	#[hash(skip)]
	pub palette: Option<PaletteRef>,
	/// Its owner, which graphsy slot 0x7c (0x1003bff0) is given: the exe's
	/// engine surface, whose jgl_surface (its +4) keeps it and which the
	/// destructor clears.
	#[hash(skip)]
	pub holder: Option<EngineSurfaceId>,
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
	/// the constructor picks by graphsy's IsRGB565 (SurfaceFormat). Slot
	/// 0x84 draws the surface with it as its sprite's key.
	pub clear_colour: u32,
}
pub type SurfaceRef = Handle<Surface>;

impl Default for Surface {
	fn default() -> Self {
		Self {
			vtable: Vtable::NONE,
			unknown_04: 0,
			unknown_08: 0,
			lock: [0; 0x18],
			pixel_format: SurfaceFormat::default(),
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
			unknown_64: [0; 0x10],
			unknown_74: 0,
			unknown_75: [0; 3],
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
const failed: u32 = 1;
/// a size below 0, or no surface, rectangle or pixels
const bad_argument: u32 = 3;
/// a DC not held
const not_held: u32 = 7;
/// a surface, rectangle or palette needed but null
const missing: u32 = 0x10;
const bad_bits: u32 = 0x17;

civ3_base::jgl_string!(
	/// What create shows where it makes no DIB section, and its caption.
	str_draw_buffer_failed = b"Unable to allocate draw-buffer; terminating program."
);
civ3_base::jgl_string!(str_fatal_error = b"FATAL ERROR");

/// A colours_serial that no palette's serial number is.
const no_serial: u32 = 0xffff_ffff;

/// RGB555's magenta, with bit 31 set: the colour that clears a surface.
const clear_rgb555: u32 = 0x8000_7c1f;

/// The surface `surface` of the arena, which the caller holds as live.
pub(crate) fn live(jgl: &mut JglState, surface: SurfaceRef) -> &mut Surface {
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
	x: i32,
	y: i32,
	left: i32,
	top: i32,
	right: i32,
	bottom: i32,
}

fn place(
	jgl: &mut JglState,
	surface: SurfaceRef,
	onto: SurfaceRef,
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
	let s = live(jgl, surface);
	let self_width = s.get_width() as i32;
	let self_height = s.get_height() as i32;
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
		left: r.left,
		top: r.top,
		right: r.right,
		bottom: r.bottom,
	})
}

impl Surface {
	/// Of `holder`'s (0x100015f0): the surface at `surface`, which the arena
	/// holds zeroed, constructed: the base's, then its own.
	pub fn construct(jgl: &mut JglState, surface: SurfaceRef, holder: Option<EngineSurfaceId>) {
		Object::construct(jgl, ObjectRef::Surface(surface));
		let s = live(jgl, surface);
		s.vtable = civ3_base::jgl_vtable!(surface_vtable);
		s.unknown_08 = 0;
		s.pixel_format.rgb565 = 0;
		s.width = 0;
		s.height = 0;
		s.pitch = 0;
		s.bounds = Rect::default();
		s.unknown_74 = 0;
		// None yet, so that the first set_palette sets the colours. The
		// original leaves the debug heap's 0xcdcdcdcd, which no palette's
		// serial number equals: its constructor (0x1003cee0) and invalidate
		// (0x1003cfa0) set 0, and renew (0x1003cfb0) a number of 1 to 0xffff.
		s.colours_serial = no_serial;
		s.palette = None;
		s.holder = holder;
		s.info = BitmapInfoHeader {
			size: 0x28,
			width: 0,
			height: 0,
			planes: 1,
			bit_count: 8,
			compression: 0,
			size_image: 0,
			x_pels_per_meter: 0,
			y_pels_per_meter: 0,
			colours_used: 256,
			colours_important: 0,
		};
		s.clipped = 0;
		s.old_bitmap = 0;
		s.bitmap = 0;
		s.dc_held = 0;
		s.dc = 0;
		s.pixels = None;
		s.dc_holds = 0;
		s.locks = 0;
		// The original initializes the critical section `lock` here, which
		// nothing ever enters. It asks graphsy's IsRGB565 (slot 0xb4) to
		// pick RGB565's magenta or this one; it answers 0 (SurfaceFormat).
		s.clear_colour = clear_rgb555;
	}

	/// The destructor (0x10001710): the holder's pointer to it cleared
	/// (`holder` is its holder, resolved by the caller) and its drawing
	/// surface destroyed, then the base's.
	pub fn destruct(
		jgl: &mut JglState,
		surface: SurfaceRef,
		holder: Option<&mut dyn EngineSurface>,
	) {
		let s = live(jgl, surface);
		if s.holder.is_some()
			&& let Some(holder) = holder
		{
			*holder.jgl_surface() = None;
		}
		s.destroy();
		Object::destruct(jgl, ObjectRef::Surface(surface));
	}

	/// Its scalar deleting destructor (0x100015d0): destroyed, and freed for
	/// bit 0 of `flags`.
	pub fn scalar_deleting_destructor(
		jgl: &mut JglState,
		surface: SurfaceRef,
		flags: u32,
		holder: Option<&mut dyn EngineSurface>,
	) -> Option<SurfaceRef> {
		Self::destruct(jgl, surface, holder);
		if flags & 1 != 0 {
			crate::crt::operator_delete(jgl.surfaces.remove(surface));
		}
		Some(surface)
	}

	/// Slot 0x04 (0x10001800): make its drawing surface, top down; the
	/// program ends where there is no memory for it.
	pub fn do_create(
		jgl: &mut JglState,
		surface: SurfaceRef,
		width: i32,
		height: i32,
		bits: i32,
		_flags: u32,
	) -> u32 {
		if width < 0 || height < 0 {
			return bad_argument;
		}
		{
			let s = live(jgl, surface);
			if width == s.width && height == s.height && (s.pixel_format.bits == bits || bits == 0)
			{
				return 0;
			}
			s.destroy();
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
				.screen_bits();
			if display != 0 { display } else { 8 }
		} else {
			bits
		};
		let s = live(jgl, surface);
		s.pixel_format.bits = chosen;
		// The original makes a memory DC, then a DIB section of the
		// BITMAPINFO selected into it.
		s.info.height = -height;
		s.info.bit_count = s.pixel_format.bits as u16;
		s.info.width = width;
		s.info.colours_used = 0;
		let made =
			civ3_render2d::surface::create(width, height, s.pixel_format.bits as u32, &s.colours);
		s.dc = made;
		s.pixels = (made != 0).then_some(PixelAt(0));
		if made == 0 {
			// The original formats the system's message into its frame's
			// 0x400 bytes, which nothing shows; then the program ends.
			civ3_window::dialog::message(
				str_draw_buffer_failed.get(),
				str_fatal_error.get(),
				civ3_window::dialog::Buttons::Ok,
				civ3_window::dialog::Icon::Warning,
			);
			crate::crt::exit(4);
		}
		// The pitch in pixels, of rows of whole dwords but for 24 and 32
		// bits, whose rows the original rounds otherwise.
		let w = width as u32;
		s.pitch = match s.pixel_format.bits {
			8 => ((w + 3) & !3) as i32,
			16 => ((w + 1) & !1) as i32,
			24 => (w + (w & 1)) as i32,
			32 => width,
			_ => return bad_bits,
		};
		s.width = width;
		s.height = height;
		// RGB555, whatever the bits.
		s.pixel_format.rgb565 = 0;
		s.red_shift = 10;
		s.green_shift = 5;
		s.blue_shift = 0;
		s.red_mask = 0x7c00;
		s.green_mask = 0x3e0;
		s.blue_mask = 0x1f;
		s.bounds = Rect {
			left: 0,
			top: 0,
			right: width,
			bottom: height,
		};
		let bounds = s.bounds;
		s.set_clip(Some(&bounds));
		0
	}

	/// Slot 0x08: its drawing surface deleted. 1 where its clip was not its
	/// bounds, as the original returns whether DeleteObject deleted the
	/// clip's region.
	pub fn destroy(&mut self) -> u32 {
		let dc = self.dc;
		if dc != 0 {
			self.dc_holds = 0;
			self.locks = 0;
			civ3_render2d::surface::destroy(dc);
			self.dc_held = 0;
			self.dc = 0;
		}
		if self.clipped == 0 {
			return 0;
		}
		self.clipped = 0;
		1
	}

	/// Slot 0x28: its DC, held once more.
	pub fn hold_dc(&mut self) -> u32 {
		let dc = self.dc;
		self.dc_held = dc;
		self.dc_holds += 1;
		dc
	}

	/// Slot 0x2c's body: `count` holds undone, and at none or fewer, the
	/// count and the held DC cleared. The count, as it went.
	pub fn do_release_dc(&mut self, count: i32) -> i32 {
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
			return bad_argument;
		};
		self.clip = self.bounds.intersect(copy);
		if self.clip.empty() {
			return failed;
		}
		let dc = self.hold_dc();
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
		self.release_dc(1);
		0
	}

	/// Slot 0x40: its rectangle `from` copied onto `onto`'s `to`, each
	/// drawing surface held while it is.
	pub fn copy_rects(
		jgl: &mut JglState,
		surface: SurfaceRef,
		onto: Option<SurfaceRef>,
		from: Option<&Rect>,
		to: Option<&Rect>,
	) -> u32 {
		let (Some(onto), Some(from), Some(to)) = (onto, from, to) else {
			return missing;
		};
		let onto_dc = live(jgl, onto).hold_dc();
		if onto_dc == 0 {
			return not_held;
		}
		let dc = live(jgl, surface).hold_dc();
		if dc == 0 {
			live(jgl, onto).release_dc(1);
			return not_held;
		}
		civ3_render2d::surface::blit(onto_dc, platform_rect(to), dc, platform_rect(from));
		live(jgl, onto).release_dc(1);
		live(jgl, surface).release_dc(1);
		0
	}

	/// Slot 0x38: an 8-bit surface drawn onto `onto` only where `onto`
	/// has `key`. The original asks `onto` for its format before it tests it
	/// for null.
	pub fn draw_behind(
		jgl: &mut JglState,
		surface: SurfaceRef,
		onto: SurfaceRef,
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
			return bad_bits;
		}
		match live(jgl, onto).format().bits {
			8 => Self::draw_behind_8_to_8(jgl, surface, onto, x, y, to_x, to_y, width, height, key),
			16 => Self::draw_behind_8_to_16(
				jgl, surface, onto, x, y, to_x, to_y, width, height, key, global,
			),
			_ => bad_bits,
		}
	}

	/// `draw_behind` onto a 16-bit surface; `global` is graphsy's global
	/// palette holder (`JglState::global_palette_holder`), resolved by the
	/// caller. Where the surface's pixel is null, `onto` is left locked.
	pub fn draw_behind_8_to_16(
		jgl: &mut JglState,
		surface: SurfaceRef,
		onto: SurfaceRef,
		x: i32,
		y: i32,
		to_x: i32,
		to_y: i32,
		width: i32,
		height: i32,
		key: u32,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		let Some(p) = place(jgl, surface, onto, x, y, to_x, to_y, width, height) else {
			return 0;
		};
		// Its own palette, or the global holder's, which the original takes
		// without asking whether there is a holder.
		let palette = live(jgl, surface)
			.palette
			.or_else(|| global_jgl_palette(global_palette(global)));
		let Some(palette) = palette else {
			return missing;
		};
		// The table of `onto`'s format, which is RGB555 (SurfaceFormat).
		let table = rgb555(jgl, palette);
		let Some(PixelAt(mut to)) = live(jgl, onto).pixel16(p.left, p.top) else {
			return bad_argument;
		};
		let Some(PixelAt(mut from)) = live(jgl, surface).pixel8(p.x, p.y) else {
			return bad_argument;
		};
		let to_pitch = live(jgl, onto).get_pitch();
		let from_pitch = live(jgl, surface).get_pitch();
		let onto_dc = live(jgl, onto).dc;
		let dc = live(jgl, surface).dc;
		// IntersectRect left a rectangle that is not empty.
		let rows = (p.bottom - p.top) as u32;
		let columns = (p.right - p.left) as u32;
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
		live(jgl, surface).unlock(1);
		live(jgl, onto).unlock(1);
		0
	}

	/// As draw_behind_8_to_16, with the key's index and the pixels
	/// themselves.
	pub fn draw_behind_8_to_8(
		jgl: &mut JglState,
		surface: SurfaceRef,
		onto: SurfaceRef,
		x: i32,
		y: i32,
		to_x: i32,
		to_y: i32,
		width: i32,
		height: i32,
		key: u32,
	) -> u32 {
		let Some(p) = place(jgl, surface, onto, x, y, to_x, to_y, width, height) else {
			return 0;
		};
		let Some(PixelAt(mut to)) = live(jgl, onto).pixel8(p.left, p.top) else {
			return bad_argument;
		};
		let Some(PixelAt(mut from)) = live(jgl, surface).pixel8(p.x, p.y) else {
			return bad_argument;
		};
		let to_pitch = live(jgl, onto).get_pitch();
		let from_pitch = live(jgl, surface).get_pitch();
		let onto_dc = live(jgl, onto).dc;
		let dc = live(jgl, surface).dc;
		let rows = (p.bottom - p.top) as u32;
		let columns = (p.right - p.left) as u32;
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
		live(jgl, surface).unlock(1);
		live(jgl, onto).unlock(1);
		0
	}

	/// Slot 0xa8's body: the jgl font `font` (what the holder's font
	/// pointer holds) selected; its platform font is its +0x18, which the
	/// original reads after it holds the DC.
	pub fn do_select_font(jgl: &mut JglState, surface: SurfaceRef, font: Option<FontRef>) -> u32 {
		let dc = live(jgl, surface).hold_dc();
		let selected = jgl
			.fonts
			.get(font.expect("a selected font is made"))
			.expect("a selected font is live")
			.font;
		civ3_render2d::surface::set_font(dc, selected);
		live(jgl, surface).release_dc(1);
		0
	}

	/// Slot 0xac's body: the original selects the stock SYSTEM_FONT.
	pub fn do_deselect_font(&mut self) -> u32 {
		let dc = self.hold_dc();
		civ3_render2d::surface::set_font(dc, civ3_render2d::text::system_font());
		self.release_dc(1);
		0
	}

	/// Slot 0xb0's body: the text in a colour of the colour table's index
	/// (the original's DIBINDEX COLORREF).
	pub fn text_index(&mut self, index: u16) -> u32 {
		let dc = self.hold_dc();
		civ3_render2d::surface::set_text_color(
			dc,
			civ3_render2d::surface::Color {
				indexed: true,
				index,
				..Default::default()
			},
		);
		self.release_dc(1);
		0
	}

	/// Slot 0xb4's body.
	pub fn text_rgb(&mut self, red: u8, green: u8, blue: u8) -> u32 {
		let dc = self.hold_dc();
		civ3_render2d::surface::set_text_color(
			dc,
			civ3_render2d::surface::Color {
				red,
				green,
				blue,
				..Default::default()
			},
		);
		self.release_dc(1);
		0
	}

	/// Slot 0xb8's body: `length` bytes of `text`, its baseline at y, over
	/// what is there: create's TA_BASELINE and TRANSPARENT in the original.
	pub fn do_text_out(&mut self, x: i32, y: i32, text: &[u8], length: i32) -> u32 {
		let dc = self.hold_dc();
		// No more than `text` holds: the original reads on past a length
		// longer than the caller's text.
		let length = text.len().min(length as u32 as usize);
		civ3_render2d::surface::draw_text(dc, x, y, &text[..length]);
		self.release_dc(1);
		0
	}

	/// Slot 0xec: its palette, and its colour table made of it where its
	/// serial number is new. The colours go through a buffer where the
	/// original's frame has it (0x400 bytes), and the colour table set
	/// (SetDIBColorTable's) is that of the DC that hold_dc left in dc_held.
	/// Without a palette eax is left as it was; with colours already of its
	/// serial number it is that number, and where the DC is not held 0.
	pub fn set_palette(
		jgl: &mut JglState,
		surface: SurfaceRef,
		palette: Option<PaletteRef>,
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
		let s = live(jgl, surface);
		s.palette = Some(palette);
		if s.colours_serial == serial {
			return serial;
		}
		s.colours_serial = serial;
		if s.hold_dc() == 0 {
			return 0;
		}
		civ3_render2d::surface::set_palette(s.dc_held, &quads);
		s.release_dc(1)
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

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layout() {
		assert_eq!(SurfaceFormat::LAYOUT.size, 8);
		assert_eq!(BitmapInfoHeader::LAYOUT.size, 0x28);
		assert_eq!(civ3_base::original_offset!(Surface, "pixel_format"), 0x24);
		assert_eq!(
			civ3_base::original_offset!(Surface, "pixel_format.rgb565"),
			0x28
		);
		assert_eq!(civ3_base::original_offset!(Surface, "clip"), 0x44);
		assert_eq!(civ3_base::original_offset!(Surface, "holder"), 0x80);
		assert_eq!(civ3_base::original_offset!(Surface, "colours"), 0xac);
		assert_eq!(civ3_base::original_offset!(Surface, "dc"), 0x4bc);
		assert_eq!(Surface::LAYOUT.size, 0x4d4);
	}
}
