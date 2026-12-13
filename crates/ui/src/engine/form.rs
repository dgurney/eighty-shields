//! The engine's windows: `Window` (with its `AutoSound` base), its list of
//! child controls, and `GraphicWindow` (`Window` + `Buffer`), which the interface's
//! controls and screens derive from.
//!
//! A window is an entry of the interface's window arena
//! (`crate::windows::Windows`): its `Window` base, and its class with the
//! class's data past the base (`GraphicWindow` and what derives from it). Its
//! virtual slots are `crate::dispatch`'s functions.

use civ3_base::{Fields, Vtable};
use civ3_engine::arena::ArenaRef;
use civ3_engine::audio::SoundRef;
use civ3_engine::drawing::FontRef;
use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::{Buffer, BufferRef};
use civ3_engine::regions::{Spot, UiRect, WindowId};
use civ3_engine::state::EngineState;

use crate::control_node::ControlNodeRef;
use crate::state::UiCx;
use crate::windows::{ClassId, WindowClass, Windows};

/// A circular linked list of child controls owned by a window (vtable
/// control_list_vtable, 0x00671528): its cursor is on the focused control.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct ControlList {
	pub vtable: Vtable,
	/// 0x04
	#[hash(skip)]
	pub first: Option<ControlNodeRef>,
	/// 0x08
	#[hash(skip)]
	pub cursor: Option<ControlNodeRef>,
	/// 0x0c
	pub count: i32,
	/// 0x10
	pub index: i32,
	/// 0x14, null for nodes of the heap
	#[hash(skip)]
	pub arena: Option<ArenaRef>,
}

impl ControlList {
	pub const NODE_CONTROL: u32 = 0x04;
	pub const NODE_NEXT: u32 = 0x0c;
}

/// A cursor the window shows over itself (0x214), which only the window's
/// reset clears: nothing makes one.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CursorHandle {}
civ3_base::pointer_layout!(CursorHandle);

/// The window's resize callback (0x230, cdecl, (width, height)), its
/// pointer callback at 0x238 ((x, y)) and its input callbacks (0x23c, each
/// of its own type by its event), called before its slots: only the reset
/// writes them, clearing them, so no callback can be one.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum WindowCallback {}
civ3_base::pointer_layout!(WindowCallback);

/// The base UI window, 0x274 bytes (vtable window_vtable, 0x006713c8), with
/// its `AutoSound` base's fields first (auto_sound_vtable's slot 0 the
/// scalar deleting destructor). Geometry in screen pixels.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct Window {
	/// The original's vtable of the window's class, its identity: what its
	/// constructors and destructors write.
	pub vtable: Vtable,
	/// 0x04, AutoSound::def_wave_on_move
	pub move_hook: u32,
	/// 0x08, AutoSound::def_wave_on_moving
	pub moving_hook: u32,
	/// 0x0c, the sound of its opening
	#[hash(skip)]
	pub show_hook: Option<SoundRef>,
	/// 0x10, of its closing
	#[hash(skip)]
	pub hide_hook: Option<SoundRef>,
	/// 0x14, the sounds played on its events
	#[hash(skip)]
	pub event_hooks: [Option<SoundRef>; 34],
	/// 0x09c
	pub flags: u32,
	/// 0x0a0, Window::Style
	pub style: u32,
	/// 0x0a4, the destination lookup table, also used by hit testing
	pub dest_table: u32,
	/// 0x0a8, unsigned char* overload of draw_multi_table_dest (0x0060297b)
	pub multi_table_dest_8: u32,
	/// 0x0ac, unsigned short* overload of draw_multi_table_dest (0x0060298c)
	pub multi_table_dest_16: u32,
	/// 0x0b0
	#[hash(skip)]
	pub routing_root: Option<WindowId>,
	/// 0x0b4
	pub routing_related: [u32; 2],
	/// 0x0bc, hit targets for pointer events
	#[hash(skip)]
	pub regions: Spot,
	/// 0x11c
	#[hash(skip)]
	pub frame_surfaces: [Option<BufferRef>; 4],
	/// 0x12c, moved with this window
	#[hash(skip)]
	pub companion: Option<WindowId>,
	/// 0x130, the form it is a control of, or null for a top-level window
	#[hash(skip)]
	pub parent: Option<WindowId>,
	/// 0x134, whose cursor is on the focused control
	#[hash(skip)]
	pub controls: ControlList,
	/// 0x14c, a string of the heap, or null
	#[hash(skip)]
	pub title: Option<Vec<u8>>,
	/// 0x150
	#[hash(skip)]
	pub caption_buttons: [Option<WindowId>; 3],
	/// 0x15c
	#[hash(skip)]
	pub refreshed_with: Option<WindowId>,
	/// 0x160, 0x0060822f
	pub client_background_color: u32,
	/// 0x164
	#[hash(skip)]
	pub title_font: Option<FontRef>,
	/// 0x168
	#[hash(skip)]
	pub background_sprite: Option<SpriteRef>,
	/// 0x16c
	pub background_color: u32,
	/// 0x170
	pub title_colors: [i32; 4],
	/// 0x180
	pub frame_width: i32,
	/// 0x184
	pub frame_top: i32,
	/// 0x188
	pub frame_bottom: i32,
	/// 0x18c
	pub frame_light: u32,
	/// 0x190
	pub frame_dark: u32,
	/// 0x194
	pub frame_margin: i32,
	/// 0x198
	pub title_indent: i32,
	/// 0x19c, 0x006081cf
	#[hash(skip)]
	pub client_background_surface: Option<BufferRef>,
	/// 0x1a0, 0x00608309
	pub center_client_background: u32,
	/// 0x1a4
	pub minimum_frame_width: i32,
	/// 0x1a8
	pub minimum_frame_height: i32,
	// The requested creation rect and the current screen rect (right and
	// bottom exclusive).
	/// 0x1ac
	pub area_left: i32,
	/// 0x1b0
	pub area_top: i32,
	/// 0x1b4
	pub area_right: i32,
	/// 0x1b8
	pub area_bottom: i32,
	/// 0x1bc
	pub left: i32,
	/// 0x1c0
	pub top: i32,
	/// 0x1c4
	pub right: i32,
	/// 0x1c8
	pub bottom: i32,
	/// 0x1cc
	pub initial_area: UiRect,
	/// 0x1dc
	pub clip_area: UiRect,
	/// 0x1ec
	pub caption_hit_height: i32,
	/// 0x1f0
	pub resize_hit_width: i32,
	/// 0x1f4
	pub resize_parameters: [i32; 4],
	/// 0x204
	pub cursor_flags: u32,
	/// 0x208
	#[hash(skip)]
	pub cursor_image: Option<SpriteRef>,
	/// 0x20c
	pub cursor_x: i32,
	/// 0x210
	pub cursor_y: i32,
	/// 0x214
	#[hash(skip)]
	pub cursor_handle: Option<CursorHandle>,
	/// 0x218
	pub system_cursor: u32,
	/// 0x21c
	pub layout_state: u32,
	/// 0x220, Window::State
	pub state: u32,
	/// 0x224, the descendants' array of the heap, `descendant_capacity`
	/// long, of which the first `descendant_count` are set
	#[hash(skip)]
	pub descendants: Option<Vec<Option<WindowId>>>,
	/// 0x228
	pub descendant_capacity: i32,
	/// 0x22c
	pub descendant_count: i32,
	/// 0x230, (width, height)
	#[hash(skip)]
	pub resize_callback: Option<WindowCallback>,
	/// 0x234, unused. The gap between resize and mouse move matches
	/// the system-close event in `AutoSound`.
	pub sys_close_callback: u32,
	/// 0x238, (x, y)
	#[hash(skip)]
	pub mouse_move_callback: Option<WindowCallback>,
	/// 0x23c, cdecl callbacks before dispatch. Left and right double clicks
	/// come first, then click, down, and up for left, right, and keyboard.
	#[hash(skip)]
	pub input_callbacks: [Option<WindowCallback>; 11],
	/// 0x268, unused. Its position at the end of the client callbacks
	/// matches the mouse-over event in `AutoSound`.
	pub mouse_over_callback: u32,
	/// 0x26c
	#[hash(skip)]
	pub scroll_v: Option<WindowId>,
	/// 0x270
	#[hash(skip)]
	pub scroll_h: Option<WindowId>,
}

impl Default for Window {
	fn default() -> Self {
		Self {
			vtable: Vtable::NONE,
			move_hook: 0,
			moving_hook: 0,
			show_hook: None,
			hide_hook: None,
			event_hooks: [None; 34],
			flags: 0,
			style: 0,
			dest_table: 0,
			multi_table_dest_8: 0,
			multi_table_dest_16: 0,
			routing_root: None,
			routing_related: [0; 2],
			regions: Spot::default(),
			frame_surfaces: [None; 4],
			companion: None,
			parent: None,
			controls: ControlList::default(),
			title: None,
			caption_buttons: [None; 3],
			refreshed_with: None,
			client_background_color: 0,
			title_font: None,
			background_sprite: None,
			background_color: 0,
			title_colors: [0; 4],
			frame_width: 0,
			frame_top: 0,
			frame_bottom: 0,
			frame_light: 0,
			frame_dark: 0,
			frame_margin: 0,
			title_indent: 0,
			client_background_surface: None,
			center_client_background: 0,
			minimum_frame_width: 0,
			minimum_frame_height: 0,
			area_left: 0,
			area_top: 0,
			area_right: 0,
			area_bottom: 0,
			left: 0,
			top: 0,
			right: 0,
			bottom: 0,
			initial_area: UiRect::default(),
			clip_area: UiRect::default(),
			caption_hit_height: 0,
			resize_hit_width: 0,
			resize_parameters: [0; 4],
			cursor_flags: 0,
			cursor_image: None,
			cursor_x: 0,
			cursor_y: 0,
			cursor_handle: None,
			system_cursor: 0,
			layout_state: 0,
			state: 0,
			descendants: None,
			descendant_capacity: 0,
			descendant_count: 0,
			resize_callback: None,
			sys_close_callback: 0,
			mouse_move_callback: None,
			input_callbacks: [None; 11],
			mouse_over_callback: 0,
			scroll_v: None,
			scroll_h: None,
		}
	}
}

impl Window {
	pub const SIZE: u32 = 0x274;

	pub const ARROW_CURSOR: i32 = 0x7f00;
	pub const HAND_CURSOR: i32 = 0x7f89;

	// Window::Style
	pub const OPEN_STYLE: u32 = 0x1;
	pub const CHILD: u32 = 0x2;
	/// Draw above the other children and inherit the parent's clip.
	pub const OVER_SIBLINGS: u32 = 0x20;
	pub const MADE: u32 = 0x4;
	pub const KEEPS_HOVER: u32 = 0x2;
	// Window::State
	pub const PAINTING: u32 = 0x1;
	pub const OPENED: u32 = 0x2;
	// Window::Open
	pub const NO_PAINT: u32 = 0x1;
	pub const NO_FIT: u32 = 0x2;
	pub const NO_REGISTER: u32 = 0x4;
}

/// The vtable slots that the window code names (Window::Slot), by their
/// offsets in the window's vtable.
pub mod slot {
	pub const OPEN: u32 = 0x04;
	pub const CLOSE: u32 = 0x08;
	pub const RESIZE: u32 = 0x0c;
	pub const RELEASED: u32 = 0x10;
	pub const PAINT: u32 = 0x58;
	pub const KEY_DOWN: u32 = 0x8c;
	pub const SET_FOCUS: u32 = 0xf0;
	pub const CLOSING: u32 = 0xf8;
	pub const OPENING: u32 = 0xfc;
	pub const RUN: u32 = 0x110;
	pub const END_MODAL: u32 = 0x114;
	pub const REFRESH: u32 = 0x124;
	pub const PRESENT: u32 = 0x128;
	pub const FOCUS: u32 = 0x130;
	pub const RESET: u32 = 0x170;
}

/// A surface as the window code passes one: one of the engine's (its
/// arena's), or a form's own, the `Buffer` base of the form's part.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum SurfaceAt {
	Engine(BufferRef),
	Form(WindowId),
}
civ3_base::pointer_layout!(SurfaceAt);

impl SurfaceAt {
	/// The surface itself, which a form keeps in its part.
	pub fn get<'a>(self, cx: &'a mut UiCx<'_>) -> &'a mut Buffer {
		match self {
			SurfaceAt::Engine(surface) => &mut cx.es.surfaces[surface],
			SurfaceAt::Form(form) => &mut cx.ui.windows.part_mut::<GraphicWindow>(form).surface,
		}
	}
}

/// A modal loop's poll (`run`'s `uint32_t (*)()`, a context menu's 0x217c),
/// by its original function: what the loop calls before each pump, ending
/// the loop where it answers 0.
#[derive(Clone, Copy, Debug)]
pub enum ModalPoll {
	DiplomacyModalCallback,
	PlayerSetupAnimate,
	/// A test's own poll.
	#[cfg(test)]
	Test(fn(&mut UiCx<'_>)),
}
civ3_base::pointer_layout!(ModalPoll);

impl ModalPoll {
	pub const fn address(self) -> u32 {
		use civ3_base::symbols::functions;
		match self {
			ModalPoll::DiplomacyModalCallback => functions::DIPLOMACY_MODAL_CALLBACK,
			ModalPoll::PlayerSetupAnimate => functions::PLAYER_SETUP_ANIMATE,
			#[cfg(test)]
			ModalPoll::Test(_) => 0,
		}
	}

	pub fn call(self, cx: &mut UiCx<'_>) -> u32 {
		match self {
			ModalPoll::DiplomacyModalCallback => {
				crate::diplomacy::diplomacy_window::diplomacy_modal_callback(cx)
			}
			ModalPoll::PlayerSetupAnimate => crate::screens::player_setup::player_setup_animate(cx),
			#[cfg(test)]
			ModalPoll::Test(poll) => {
				poll(cx);
				0
			}
		}
	}
}

/// A form's background hook (0x56c, cdecl (form, text, surface)), which
/// draws its title: the popups' and the game popup's.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum BackgroundHook {
	GamePopupDrawTitle,
	PopupPaintBackground,
}
civ3_base::pointer_layout!(BackgroundHook);

impl BackgroundHook {
	pub const fn address(self) -> u32 {
		use civ3_base::symbols::functions;
		match self {
			BackgroundHook::GamePopupDrawTitle => functions::GAME_POPUP_DRAW_TITLE,
			BackgroundHook::PopupPaintBackground => functions::POPUP_PAINT_BACKGROUND,
		}
	}

	pub fn call(self, cx: &mut UiCx<'_>, form: WindowId, text: &[u8], surface: SurfaceAt) {
		match self {
			BackgroundHook::GamePopupDrawTitle => {
				crate::popup::game_popup_slots::game_popup_draw_title(cx, text, surface)
			}
			BackgroundHook::PopupPaintBackground => {
				crate::controls::control_art::popup_paint_background(cx, form, text, surface)
			}
		}
	}
}

/// A form's draw hook (0x570, thiscall, called before its paint on a
/// refresh), which the context menus copy from the menus' hooks: nothing
/// sets those, so no hook can be one.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum DrawHook {}
civ3_base::pointer_layout!(DrawHook);

/// The part of a form past its `Window` base (constructor 0x00601e20, 0x574
/// bytes with the base; vtables graphic_window_vtable, 0x00671218, and its surface's
/// graphic_window_surface_vtable, 0x00671200): its `Buffer` base, whose class field
/// holds the surface's vtable and the form as the surface's owner window,
/// and the form's own fields.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct GraphicWindow {
	/// 0x274
	#[layout(offset = 0x274)]
	#[hash(skip)]
	pub surface: Buffer,
	/// 0x52c, the corners, edges and caption controls
	#[hash(skip)]
	pub frame_sprites: [Option<SpriteRef>; 15],
	/// 0x568
	#[hash(skip)]
	pub background_surface: Option<BufferRef>,
	/// 0x56c, cdecl
	#[hash(skip)]
	pub background_hook: Option<BackgroundHook>,
	/// 0x570, thiscall, called before the paint on a refresh
	#[hash(skip)]
	pub draw_hook: Option<DrawHook>,
}

impl GraphicWindow {
	pub const SIZE: u32 = 0x574;
}

impl WindowClass for GraphicWindow {
	const CLASS: ClassId = ClassId::GraphicWindow;
	fn zeroed(_: &mut Windows, _: &mut EngineState) -> Self {
		Self::default()
	}
	fn embedded(&self, _: &mut Vec<WindowId>) {}
	fn dropped(&self, _: &mut EngineState) {}
}
