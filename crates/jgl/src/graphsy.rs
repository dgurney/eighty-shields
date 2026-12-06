//! jgl.dll's graphics library object (vtable 0x100685f8, 86 slots, 0x14c
//! bytes): the window's lifecycle, the display's modes, Present, the
//! factories of jgl's objects, the fonts' measuring context, and the global
//! palette. Its message pumps are `graphsy_pump`'s.

use civ3_base::{Fields, Handle, Vtable};
use civ3_window::Game;
use civ3_window::display::{self, Mode as Mode_};

use crate::font::{Font, FontHolderId, FontRef};
use crate::object::{self, Holders, Object, ObjectRef};
use crate::palette::{
	Palette, PaletteHolder, PaletteHolderId, PaletteRef, global_jgl_palette, global_palette,
};
use crate::rect::Rect;
use crate::sprite::{Sprite, SpriteHolderId, SpriteRef};
use crate::state::JglState;
use crate::surface::{self, EngineSurface, EngineSurfaceId, Surface, SurfaceRef};

/// A display mode that a change of mode saves, in the 0x94 bytes where the
/// original keeps it as a DEVMODEA: whether one is saved, and its width,
/// height, bits and refresh rate.
#[derive(Fields, Clone, Copy, Debug)]
pub struct SavedMode {
	pub saved: u32,
	pub width: u32,
	pub height: u32,
	pub bits: u32,
	pub frequency: u32,
	/// the rest of the original's DEVMODEA
	pub unused_14: [u8; 0x80],
}

impl Default for SavedMode {
	fn default() -> Self {
		Self {
			saved: 0,
			width: 0,
			height: 0,
			bits: 0,
			frequency: 0,
			unused_14: [0; 0x80],
		}
	}
}

/// The display's modes as slot 0x68 lists them: each one's width, height,
/// bits and refresh rate (the width once more at +0x08, which nothing
/// reads).
#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Mode {
	pub width: i32,
	pub height: i32,
	pub width_again: i32,
	pub bits: i32,
	pub frequency: i32,
}

/// A growing array, of which jgl's static initializers make three
/// (0x10070ef4, 0x10070f08 and 0x10070f1c): its elements, how many it has
/// room for and holds, and by how many its room grows when full. Its first
/// word is its vtable, which nothing calls through.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct GrowingArray<T> {
	#[hash(skip)]
	pub elements: Option<Vec<T>>,
	pub capacity: i32,
	pub count: i32,
	pub growth: i32,
}

impl<T> Default for GrowingArray<T> {
	fn default() -> Self {
		Self {
			elements: None,
			capacity: 0,
			count: 0,
			growth: 0,
		}
	}
}

pub mod graphsy_slot {
	/// (flags): destroyed, and freed for bit 0
	pub const release: u32 = 0x00;
	/// (width, height, bits): the best refresh rate up to 75 Hz
	pub const set_mode: u32 = 0x58;
	/// (width, height, bits, keep)
	pub const keep_mode: u32 = 0x60;
	/// (index): the mode of that index of the list, 0x1003b9e0
	pub const change_mode: u32 = 0x64;
	/// (): the list of the display's modes, 0x1003b560
	pub const modes: u32 = 0x68;
	/// (): a character's message taken off the queue and handled, 1, or 0
	/// for none
	pub const pump_char: u32 = 0x138;
	/// (): a message taken off the queue and handled, 1, or 0 for none
	pub const pump_message: u32 = 0x128;
}

/// The graphics object: its base (graphsy_base_vtable, whose slots are
/// pure or traps) and the graphsy (graphsy_vtable), one class, whose slots
/// the base's vtable answers while it is constructed or destroyed.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct Graphsy {
	pub vtable: Vtable,
	/// The mode the display was in when slot 0x64 (0x1003b9e0) changed it,
	/// which only that slot writes; Shutdown changes back to it, or to the
	/// desktop's where none is saved.
	pub desktop_mode: SavedMode,
	/// The mode slot 0x6c saved before its change, which slot 0x70 restores
	/// (the desktop's where none is saved).
	pub saved_mode: SavedMode,
	/// The screen's, as the slots 0xa8, 0xac and 0xb0 report them.
	pub width: i32,
	pub height: i32,
	pub bits: i32,
	/// The window's own DC (CS_OWNDC), which the original's Present copies
	/// the screen into. The platform presents in the window itself, so it
	/// is left as the constructor sets it, 0: only Present read it, and the
	/// exe sees graphsy through its vtable alone.
	pub window_dc: u32,
	/// nothing sets it
	pub unknown_13c: u32,
	/// the exe's module (GetModuleHandleA(NULL))
	pub instance: u32,
	pub window: u32,
	/// The exe's screen surface (window_screen_surface, vtable 0x006711d0),
	/// which Init's third argument gives: its slot 0x00 makes its jgl
	/// surface (width, height, bits, 1), slot 0x08 releases it, and +0x04
	/// holds it. The calls that reach it take it resolved.
	#[hash(skip)]
	pub screen: Option<EngineSurfaceId>,
}
pub type GraphsyRef = Handle<Graphsy>;

/// The display's modes (`JglState::display_modes`), which slot 0x68 lists
/// and returns, an array of Modes, and slot 0x64 changes the display to.
/// The original also keeps their DEVMODEA records, as EnumDisplaySettingsA
/// gave them, in a second array (0x10070f1c), which slot 0x64 reads.
pub fn mode_at(modes: &GrowingArray<Mode>, i: u32) -> &Mode {
	&modes
		.elements
		.as_ref()
		.expect("the display's modes are listed")[i as usize]
}

/// The exe's event sink as jgl declares it, which the window procedure
/// calls: the exe's window event sink (vtable 0x0067138c) is its one class,
/// which the interface implements. It is the game as the window's pump
/// reaches it (`civ3_window::Game`, whose `window_event` gives the window's
/// events to `graphsy_window::handle`), and jgl's calls that take in events
/// take it in the original's place of the sink that graphsy's Init kept.
/// The handlers draw, so the exe owns jgl's state, which those calls reach
/// through it.
pub trait EventSink: Game {
	/// jgl's state.
	fn jgl(&mut self) -> &mut JglState;
	/// Slot 0 of the exe's surface `surface` (`civ3::Surface::make`): its
	/// jgl surface made of the size and bits. graphsy makes the screen's so
	/// (Init, the mode's changes); making it resets its tables, whose timers'
	/// resets run the game's handlers of the ticks already posted, so the
	/// game reaches it with its whole state.
	fn make_surface(
		&mut self,
		surface: EngineSurfaceId,
		width: i32,
		height: i32,
		bits: i32,
		flags: u32,
	) -> u32;
	/// Slot 0x08 of the exe's surface `surface` (`civ3::Surface::release`):
	/// its jgl surface released, which graphsy's Shutdown asks of the
	/// screen's.
	fn release_surface(&mut self, surface: EngineSurfaceId) -> u32;

	fn size(&mut self, width: u32, height: u32) -> u32;
	/// the area to paint
	fn paint(&mut self, area: &mut Rect) -> u32;
	/// (x, y): the part of the window frame at the screen point.
	fn hit_test(&mut self, x: i32, y: i32) -> u32;
	fn key(&mut self, key: u32, down: u32) -> u32;
	fn character(&mut self, character: u32) -> u32;
	fn mouse_move(&mut self, x: i32, y: i32) -> u32;
	fn wheel(&mut self, delta: i32, x: i32, y: i32) -> u32;
	fn left_down(&mut self, twice: u32, x: i32, y: i32) -> u32;
	fn left_up(&mut self, x: i32, y: i32) -> u32;
	fn right_down(&mut self, twice: u32, x: i32, y: i32) -> u32;
	fn right_up(&mut self, x: i32, y: i32) -> u32;
	/// (state, minimized): the window's activation.
	fn activate(&mut self, state: u32, minimized: u32) -> u32;
	/// An engine timer's tick: the host's tick object that the timer
	/// posted.
	fn timer(&mut self, timer: usize) -> u32;
	/// The old network layer's message, 0x402.
	fn network(&mut self) -> u32;
}

/// The exe's module handle (GetModuleHandleA(NULL)'s), its image base.
const exe_image_base: u32 = 0x40_0000;

/// What Graphsy keeps in the place of the original's window handle while
/// the window is open, which the engine only tests for none.
const window_open: u32 = 1;

/// The bits of the screen surface that Init makes (its third argument's).
const screen_bits: i32 = 8;

const failed: u32 = 1;
const mode_failed: u32 = 2;
const bad_index: u32 = 3;

/// Refresh-rate cap for slot 0x58 when a lower rate is already available.
const highest_frequency: i32 = 75;

fn save(saved: &mut SavedMode, mode: Mode_) {
	saved.saved = 1;
	saved.width = mode.width;
	saved.height = mode.height;
	saved.bits = mode.bpp;
	saved.frequency = mode.hz;
}

/// The display changed back to the saved mode, or to the desktop's where
/// none is saved (where the original gives ChangeDisplaySettingsA a
/// DEVMODEA that nothing filled in). Whether it changed.
fn restore(saved: &SavedMode) -> bool {
	if saved.saved == 0 {
		display::restore_desktop_mode();
		return true;
	}
	display::set_mode(Mode_ {
		width: saved.width,
		height: saved.height,
		bpp: saved.bits,
		hz: saved.frequency,
	})
}

fn window_rect(r: &Rect) -> civ3_window::Rect {
	civ3_window::Rect {
		left: r.left,
		top: r.top,
		right: r.right,
		bottom: r.bottom,
	}
}

fn live(jgl: &mut JglState, graphsy: GraphsyRef) -> &mut Graphsy {
	jgl.graphsy_objects
		.get_mut(graphsy)
		.expect("graphsy is live")
}

/// The export (0x1003b290): the library object, made once, which both
/// globals hold; the engine obtains it once jgl's display lists are ready.
pub fn open_graphics(jgl: &mut JglState) -> Option<GraphsyRef> {
	crate::start::initialize_display_lists(jgl);
	get_object(jgl)
}

/// The library object made, and kept in `JglState::graphsy_owned` and
/// `JglState::graphsy`.
pub fn get_object(jgl: &mut JglState) -> Option<GraphsyRef> {
	let object = jgl.graphsy_objects.insert(Graphsy::default());
	GraphsyBase::construct(jgl, object);
	live(jgl, object).vtable = civ3_base::jgl_vtable!(graphsy_vtable);
	jgl.graphsy_owned = Some(object);
	jgl.graphsy = Some(object);
	Some(object)
}

/// The constructor of its member at +0x04 (0x1003c720): the window's
/// copy-data callback (which slot 0x154 sets, and nothing calls) cleared.
pub fn clear_copy_data(jgl: &mut JglState) {
	jgl.copy_data_callback = None;
}

/// The vtable stubs that are actually called: 0x1003be40, the surface's
/// slots 0x88, 0x90, 0xa0 and 0xa4, which take four arguments and return
/// 0x18.
pub fn unimplemented_4(_a0: u32, _a1: u32, _a2: u32, _a3: u32) -> u32 {
	0x18
}

/// 0x1003be50, the sprite's slot 0x24 and the surface's 0x30, which take
/// one argument and leave eax as the caller had it.
pub fn ignored_1(_a0: u32) {}

/// Slot 0xb4, IsRGB565 (0x1003bf10), and slot 0x48, and the slots of the
/// surface's and the library's base vtables that hold it: 0, as jgl.dll's
/// 16-bit surfaces are RGB555 (0x1000198c).
pub fn is_rgb565() -> u32 {
	0
}

/// Slot 0xbc (0x1003c140), and slot 0xb8 first (0x1003c680): the measuring
/// context closed, where there is one: whether there was.
pub fn close_measuring_context(jgl: &mut JglState) -> u32 {
	if jgl.fonts_measuring == 0 {
		return 0;
	}
	jgl.fonts_measuring = 0;
	1
}

/// Global palette creation (0x1003d220): both holders' palettes made. The
/// original first makes a Windows palette of the system colours (ten at
/// each end, explicit indices at 8, 9, 246 and 247, the middle 236 reserved
/// for animation), which changes no pixel of the game's 16-bit display: the
/// platform makes none, and keeps only that there is one.
pub fn set_global_palette(
	jgl: &mut JglState,
	first_id: Option<PaletteHolderId>,
	first: Option<&mut dyn PaletteHolder>,
	second_id: Option<PaletteHolderId>,
	second: Option<&mut dyn PaletteHolder>,
) -> u32 {
	release_global_palette(jgl);
	jgl.global_palette_made = 1;
	first
		.expect("the global palette's first holder is given")
		.make_palette(jgl);
	second
		.expect("the global palette's second holder is given")
		.make_palette(jgl);
	jgl.global_palette_second_holder = second_id;
	jgl.global_palette_holder = first_id;
	0
}

/// The global palette deleted (0x1003d350), where there is one: whether
/// there was.
pub fn release_global_palette(jgl: &mut JglState) -> u32 {
	if jgl.global_palette_made == 0 {
		return 0;
	}
	jgl.global_palette_made = 0;
	1
}

/// Where a growing array's next element goes: its count grown by one, and
/// its room by its growth where it is full, the elements moved to a new
/// block of jgl's heap (zero-filled, as its operator new gives).
fn append(a: &mut GrowingArray<Mode>) -> usize {
	let count = a.count;
	if count < a.capacity {
		a.count = count + 1;
		return count as usize;
	}
	let growth = a.growth;
	let mut grown = vec![Mode::default(); (growth + a.capacity) as u32 as usize];
	a.capacity += growth;
	if let Some(old) = &a.elements {
		grown[..count as usize].copy_from_slice(&old[..count as usize]);
	}
	a.count = count + 1;
	a.elements = Some(grown);
	count as usize
}

/// The graphics object's base, whose functions are those of its own
/// vtable (graphsy_base_vtable): its constructor, and the slots it holds
/// while the object is constructed or destroyed (`jgl_classes`).
pub struct GraphsyBase;

impl GraphsyBase {
	/// The constructor (0x1003b2e0): no window and no screen yet, and no
	/// copy-data callback. +0x13c it leaves. The library object's own part
	/// of it is its vtable alone.
	pub fn construct(jgl: &mut JglState, graphsy: GraphsyRef) {
		live(jgl, graphsy).vtable = civ3_base::jgl_vtable!(graphsy_base_vtable);
		clear_copy_data(jgl);
		let g = live(jgl, graphsy);
		// The original's debug heap fills both DEVMODEAs with 0xcd
		// (0x1004e1c0), whose dmSize declares no DEVMODEA's size until
		// EnumDisplaySettingsA fills one in.
		g.desktop_mode.saved = 0;
		g.saved_mode.saved = 0;
		g.width = 0;
		g.height = 0;
		g.bits = 0;
		g.window_dc = 0;
		g.instance = 0;
		g.window = 0;
		g.screen = None;
	}
}

impl Graphsy {
	/// Slot 0x00 (0x1003b360): the destructor (0x1003b380), which only puts
	/// the vtables back, and the object freed for bit 0 of `flags`.
	pub fn do_delete_object(
		jgl: &mut JglState,
		graphsy: GraphsyRef,
		flags: u32,
	) -> Option<GraphsyRef> {
		live(jgl, graphsy).vtable = civ3_base::jgl_vtable!(graphsy_base_vtable);
		if flags & 1 != 0 {
			crate::crt::operator_delete(jgl.graphsy_objects.remove(graphsy));
		}
		Some(graphsy)
	}

	/// Slot 0x0c, Release (0x1003b2c0): every jgl object still made deleted
	/// (their holders, which their destructors clear, found through
	/// `holders`), then the library object.
	pub fn release(jgl: &mut JglState, holders: &mut dyn Holders) {
		object::list_delete_all(jgl, holders);
		if let Some(g) = jgl.graphsy_owned {
			Self::delete_object(jgl, g, 1);
		}
	}

	/// Slot 0x04, Init (0x1003b400): the window, of the exe's event sink,
	/// titled `title` (the original's shows the exe's icon resource too);
	/// then the exe's screen surface (`screen`, made its jgl surface by its
	/// slot 0x00) made the window's size: 0. The sink, which the original
	/// keeps for the window procedure, is the game the window's events go
	/// to.
	pub fn initialize(
		sink: &mut dyn EventSink,
		graphsy: GraphsyRef,
		title: &[u8],
		screen: Option<EngineSurfaceId>,
		_icon: u32,
	) -> u32 {
		{
			let g = live(sink.jgl(), graphsy);
			g.instance = exe_image_base;
			g.screen = screen;
		}
		let opened = civ3_window::open(sink, title);
		let (width, height, bits) = {
			let g = live(sink.jgl(), graphsy);
			g.window = window_open;
			g.width = opened.width;
			g.height = opened.height;
			g.bits = screen_bits;
			(g.width, g.height, g.bits)
		};
		sink.make_surface(
			screen.expect("Init is given the screen"),
			width,
			height,
			bits,
			1,
		);
		0
	}

	/// Slot 0x08, Shutdown (0x1003b390): the desktop's mode back, the window
	/// closed and the screen's jgl surface released (its slot 0x08, through
	/// `sink`): 1.
	pub fn do_shutdown(sink: &mut dyn EventSink, graphsy: GraphsyRef) -> u32 {
		restore(&live(sink.jgl(), graphsy).desktop_mode);
		if live(sink.jgl(), graphsy).window != 0 {
			civ3_window::close();
			live(sink.jgl(), graphsy).window = 0;
		}
		if let Some(screen) = live(sink.jgl(), graphsy).screen {
			sink.release_surface(screen);
			live(sink.jgl(), graphsy).screen = None;
		}
		live(sink.jgl(), graphsy).instance = 0;
		1
	}

	/// Slot 0x10 (0x1003bea0): the window shown; whether it was.
	pub fn start(sink: &mut dyn EventSink) -> u32 {
		u32::from(civ3_window::show(sink))
	}

	/// Slot 0x20 (0x1003be80): the window.
	pub fn window_handle(&self) -> u32 {
		self.window
	}

	/// Slot 0x24 (0x1003be90): the exe's module.
	pub fn instance_handle(&self) -> u32 {
		self.instance
	}

	/// Slot 0x28 (0x1003bc10): the window moved to (x, y) and sized.
	pub fn do_place_window(
		sink: &mut dyn EventSink,
		x: i32,
		y: i32,
		width: i32,
		height: i32,
	) -> u32 {
		u32::from(civ3_window::set_bounds(
			sink,
			civ3_window::Rect {
				left: x,
				top: y,
				right: x + width,
				bottom: y + height,
			},
		))
	}

	/// Slot 0x2c (0x1003bbd0): the pointer in the window's coordinates,
	/// written to `x` and `y`; the original leaves y in eax.
	pub fn pointer(sink: &mut dyn EventSink, x: &mut i32, y: &mut i32) -> i32 {
		let (px, py) = civ3_window::pointer(sink);
		*x = px;
		*y = py;
		py
	}

	/// Slot 0x30 (0x1003bbb0): the RECT of the window (all of it for none)
	/// to be painted, not erased.
	pub fn invalidate_window(rect: Option<&Rect>) -> u32 {
		civ3_window::invalidate(rect.map(window_rect));
		1
	}

	/// Slot 0x38's body (0x1003bb70): the window's rectangle in screen
	/// coordinates, written to `rect`; 0 for no window.
	pub fn do_window_rect(rect: &mut Rect) -> u32 {
		let Some(frame) = civ3_window::bounds() else {
			return 0;
		};
		*rect = Rect {
			left: frame.left,
			top: frame.top,
			right: frame.right,
			bottom: frame.bottom,
		};
		1
	}

	/// Slot 0x58 (0x1003b870): the display in the listed mode of the size
	/// and bits with the highest refresh rate, but the first one found where
	/// a higher one is above 75 Hz; 1 where none is listed.
	pub fn set_mode(
		sink: &mut dyn EventSink,
		graphsy: GraphsyRef,
		width: i32,
		height: i32,
		bits: i32,
	) -> u32 {
		let list = Self::modes(sink.jgl());
		let mut best = -1i32;
		let mut best_frequency = -1i32;
		for i in 0..list.count {
			let m = mode_at(list, i as u32);
			if m.width != width || m.height != height || m.bits != bits {
				continue;
			}
			let frequency = m.frequency;
			if frequency <= best_frequency {
				continue;
			}
			if frequency > highest_frequency && best > -1 {
				break;
			}
			best_frequency = frequency;
			best = i;
		}
		if best < 0 {
			return failed;
		}
		Self::change_mode(sink, graphsy, best)
	}

	/// Slot 0x5c's body (0x1003b900): where `keep`, slot 0x60's; else the
	/// display in the listed mode of the size and bits at the refresh rate,
	/// or the highest one listed where that is not; 1 where none is listed.
	pub fn do_set_mode_refresh(
		sink: &mut dyn EventSink,
		graphsy: GraphsyRef,
		width: i32,
		height: i32,
		bits: i32,
		keep: u32,
		wanted: i32,
	) -> u32 {
		if keep & 0xff != 0 {
			return Self::keep_mode(sink, graphsy, width, height, bits, keep);
		}
		let list = Self::modes(sink.jgl());
		let mut best = -1i32;
		let mut best_frequency = -1i32;
		for i in 0..list.count {
			let m = mode_at(list, i as u32);
			if m.width != width || m.height != height || m.bits != bits {
				continue;
			}
			let frequency = m.frequency;
			if frequency == wanted {
				best = i;
				break;
			}
			if frequency <= best_frequency {
				continue;
			}
			best_frequency = frequency;
			best = i;
		}
		if best < 0 {
			return failed;
		}
		Self::change_mode(sink, graphsy, best)
	}

	/// Slot 0x60 (0x1003b810): where `keep`, the display kept as it is and
	/// the screen surface made of the size and bits given; else slot 0x58's
	/// mode of the size, at the screen's bits.
	pub fn keep_mode(
		sink: &mut dyn EventSink,
		graphsy: GraphsyRef,
		width: i32,
		height: i32,
		bits: i32,
		keep: u32,
	) -> u32 {
		if keep & 0xff == 0 {
			let own_bits = live(sink.jgl(), graphsy).bits;
			return Self::set_mode(sink, graphsy, width, height, own_bits);
		}
		let g = live(sink.jgl(), graphsy);
		g.width = width;
		g.height = height;
		g.bits = bits;
		let screen = g.screen.expect("graphsy's screen is made at Init");
		sink.make_surface(screen, width, height, bits, 1)
	}

	/// Slot 0x68's body (0x1003b560): the display's modes listed afresh.
	pub fn do_modes(jgl: &mut JglState) -> &GrowingArray<Mode> {
		let modes = &mut jgl.display_modes;
		modes.count = 0;
		for m in display::modes() {
			let at = append(modes);
			modes
				.elements
				.as_mut()
				.expect("an appended array has elements")[at] = Mode {
				width: m.width as i32,
				height: m.height as i32,
				width_again: m.width as i32,
				bits: m.bpp as i32,
				frequency: m.hz as i32,
			};
		}
		modes
	}

	/// Slot 0x64 (0x1003b9e0): the current mode saved as the desktop's, the
	/// display changed to listed mode `index`, and the screen made again.
	pub fn change_mode(sink: &mut dyn EventSink, graphsy: GraphsyRef, index: i32) -> u32 {
		let jgl = sink.jgl();
		save(
			&mut live(jgl, graphsy).desktop_mode,
			display::current_mode(),
		);
		let list = &jgl.display_modes;
		// Below 0 too: the original reads the list's elements before its
		// first then, which nothing of the exe asks for.
		if index >= list.count || index < 0 {
			return bad_index;
		}
		let m = *mode_at(list, index as u32);
		let mode = Mode_ {
			width: m.width as u32,
			height: m.height as u32,
			bpp: m.bits as u32,
			hz: m.frequency as u32,
		};
		if !display::set_mode(mode) {
			return mode_failed;
		}
		let g = live(jgl, graphsy);
		g.width = mode.width as i32;
		g.height = mode.height as i32;
		g.bits = mode.bpp as i32;
		let (width, height, bits) = (g.width, g.height, g.bits);
		let screen = g.screen.expect("graphsy's screen is made at Init");
		sink.make_surface(screen, width, height, bits, 1)
	}

	/// Slot 0x6c's body (0x1003bc40): the current mode saved at +0x98, and
	/// the display changed to (width, height) at its bits and refresh rate.
	pub fn do_switch_mode(&mut self, width: u32, height: u32) -> u32 {
		let current = display::current_mode();
		save(&mut self.saved_mode, current);
		if display::set_mode(Mode_ {
			width,
			height,
			bpp: current.bpp,
			hz: current.hz,
		}) {
			0
		} else {
			mode_failed
		}
	}

	/// Slot 0x70 (0x1003bcb0): the mode saved at +0x98 back: 0, or 2.
	pub fn restore_mode(&mut self) -> u32 {
		if restore(&self.saved_mode) {
			0
		} else {
			mode_failed
		}
	}

	/// Slot 0x74's body (0x1003bf20): a new font of `holder`, or none where
	/// the heap has no room.
	pub fn new_font(jgl: &mut JglState, holder: Option<FontHolderId>) -> Option<FontRef> {
		let font = jgl.fonts.insert(Font::default());
		Font::construct(jgl, font, holder);
		Some(font)
	}

	/// Slot 0x78's body (0x1003bf80): a new palette of `holder`.
	pub fn new_palette(jgl: &mut JglState, holder: Option<PaletteHolderId>) -> Option<PaletteRef> {
		let palette = jgl.palettes.insert(Palette::default());
		Palette::construct(jgl, palette, holder);
		Some(palette)
	}

	/// Slot 0x7c's body (0x1003bff0): a new surface of `holder`; its second
	/// argument nothing reads.
	pub fn new_surface(
		jgl: &mut JglState,
		holder: Option<EngineSurfaceId>,
		_flags: u32,
	) -> Option<SurfaceRef> {
		let surface = jgl.surfaces.insert(Surface::default());
		Surface::construct(jgl, surface, holder);
		Some(surface)
	}

	/// Slot 0x80's body (0x1003c060): a new sprite of `holder`; its second
	/// argument nothing reads.
	pub fn new_sprite(
		jgl: &mut JglState,
		holder: Option<SpriteHolderId>,
		_flags: u32,
	) -> Option<SpriteRef> {
		let sprite = jgl.sprites.insert(Sprite::default());
		Sprite::construct(jgl, sprite, holder);
		Some(sprite)
	}

	/// Slots 0x88..0x94 (0x1003c0c0): a jgl object deleted through its slot
	/// 0x00, its holder found through `holders`.
	pub fn delete_graphics_object(
		jgl: &mut JglState,
		holders: &mut dyn Holders,
		object: Option<ObjectRef>,
	) {
		let Some(object) = object else {
			return;
		};
		Object::delete_object(jgl, holders, object, 1);
	}

	/// Slot 0xa4's body, Present (0x1003baa0): the screen surface copied to
	/// the window, all of it for no `rect`, else where `rect` meets its
	/// bounds, in the global palette (`global`, resolved by the caller, of
	/// `screen`, graphsy's screen). Each copy to the window pays its
	/// modelled cost.
	pub fn do_present(
		jgl: &mut JglState,
		rect: Option<&Rect>,
		screen: &mut dyn EngineSurface,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		let surface = screen
			.jgl_surface()
			.expect("the screen has its jgl surface");
		let source = surface::live(jgl, surface).hold_dc();
		let palette = global_jgl_palette(global_palette(global));
		Surface::set_palette(jgl, surface, palette);
		let s = surface::live(jgl, surface);
		if let Some(rect) = rect {
			let area = window_rect(rect).intersect(window_rect(s.bounds_rect()));
			if !area.empty() {
				display::present_surface(source, area, area.left, area.top);
			}
		} else {
			// Its height from one call of the bounds' slot and its width
			// from a second, as the original's.
			let first = *s.bounds_rect();
			let second = *s.bounds_rect();
			let (width, height) = (second.right - second.left, first.bottom - first.top);
			display::present_surface(
				source,
				civ3_window::Rect {
					left: 0,
					top: 0,
					right: width,
					bottom: height,
				},
				0,
				0,
			);
		}
		surface::live(jgl, surface).release_dc(1);
		0
	}

	/// Slot 0xa8's body (0x1003bee0): the screen's width.
	pub fn do_width(&self) -> i32 {
		self.width
	}

	/// Slot 0xac's body (0x1003bef0): the screen's height.
	pub fn do_height(&self) -> i32 {
		self.height
	}

	/// Slot 0xb0 (0x1003bf00): the screen's bits, which the surface's
	/// create asks for (0x10001868).
	pub fn screen_bits(&self) -> i32 {
		self.bits
	}

	/// Slot 0xb8 (0x1003c130): the fonts' measuring context (0x10070f34)
	/// made afresh: 0. The original's is a memory DC that fonts are
	/// measured in, 2 where none can be made; the platform measures fonts
	/// without one.
	pub fn initialize_fonts(jgl: &mut JglState) -> u32 {
		close_measuring_context(jgl);
		jgl.fonts_measuring = 1;
		0
	}

	/// Slot 0xbc's body: the fonts' measuring context closed.
	pub fn fonts_end(jgl: &mut JglState) -> u32 {
		close_measuring_context(jgl)
	}

	/// Slot 0xc0 (0x1003c150): graphsy's global palette made of `first`'s
	/// and `second`'s (`first_id` and `second_id` their identities, kept),
	/// whose slot 0 makes each one's jgl palette.
	pub fn init_global_palette(
		jgl: &mut JglState,
		first_id: Option<PaletteHolderId>,
		first: Option<&mut dyn PaletteHolder>,
		second_id: Option<PaletteHolderId>,
		second: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		set_global_palette(jgl, first_id, first, second_id, second)
	}

	/// Slot 0xc4 (0x1003c170): graphsy's global palette deleted.
	pub fn release_global_palette(jgl: &mut JglState) -> u32 {
		release_global_palette(jgl)
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn modes_grow_one_at_a_time() {
		let mut modes = GrowingArray::<Mode> {
			growth: 1,
			..GrowingArray::default()
		};
		for width in 1..=3 {
			let at = append(&mut modes);
			modes.elements.as_mut().unwrap()[at].width = width;
		}
		assert_eq!((modes.count, modes.capacity), (3, 3));
		// Listed afresh, the array keeps its room and its elements.
		modes.count = 0;
		assert_eq!(append(&mut modes), 0);
		assert_eq!((modes.count, modes.capacity), (1, 3));
		let widths: Vec<i32> = modes.elements.unwrap().iter().map(|m| m.width).collect();
		assert_eq!(widths, [1, 2, 3]);
	}

	#[test]
	fn layout() {
		assert_eq!(SavedMode::LAYOUT.size, 0x94);
		assert_eq!(Mode::LAYOUT.size, 0x14);
		assert_eq!(GrowingArray::<Mode>::LAYOUT.size, 0x10);
		assert_eq!(civ3_base::original_offset!(Graphsy, "width"), 0x12c);
		assert_eq!(civ3_base::original_offset!(Graphsy, "screen"), 0x148);
		assert_eq!(Graphsy::LAYOUT.size, 0x14c);
	}
}
