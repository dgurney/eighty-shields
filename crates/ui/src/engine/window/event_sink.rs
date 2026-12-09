//! The engine's window event sink (engine::WindowEventSink, vtable
//! window_jgl_hook_vtable, 0x0067138c, whose four slots are here): the
//! window's events as jgl's window procedure delivers them, routed to the
//! windows: its size, paint, hit test, keys, characters, the mouse's wheel,
//! presses and releases, moves (with the drag of a window's frame they
//! continue), activation, timer messages and the old network layer's
//! message.
//!
//! The sink is the interface's context: it implements `civ3_window::Game`,
//! which the host's pumps take, and jgl's `EventSink`, which jgl's pumps and
//! window procedure take, so that every event reaches the windows with the
//! states they need; and the engine's `TimerSink` and `SurfaceOwner`, which
//! the engine's calls that pump take.

use civ3_engine::pcx::{Surface, SurfaceOwner, SurfaceRef};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;
use civ3_engine::timer::{
	EngineTimer, TimerCallback, TimerMethod, TimerSink, Word, timer_message_tick,
};
use civ3_engine::window::message_pump::timer_flush_messages;
use civ3_jgl::graphsy::{EventSink, Graphsy, GraphsyRef};
use civ3_jgl::rect::Rect;
use civ3_jgl::state::JglState;
use civ3_jgl::surface::EngineSurfaceId;
use civ3_window::input::{self, key};
use civ3_window::{Event, Game, OverlayInfo, Query, ValueHash};
use std::path::Path;

use crate::animator_state::Animator;
use crate::city_form::CityForm;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::window::window_pointer::{window_at_pointer, window_cursor_update};
use crate::engine::window::window_redraw::windows_redraw;
use crate::engine::window::window_routing::engine_input_target;
use crate::engine::window::window_tooltip::window_present_rectangle;
use crate::main_screen::MainScreen;
use crate::map::regions::region_map_hide_tip;
use crate::state::UiCx;

const SHIFT_BIT: u32 = 0x10000;
const CONTROL_BIT: u32 = 0x20000;
const ALT_BIT: u32 = 0x40000;

/// The old network layer's manager (legacy_network_manager), which nothing
/// makes.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum LegacyNetworkManager {}

/// An engine timer as the event sink finds it from the identity its ticks
/// carry (`tick_object`, the original's timer address): the game's input
/// timer, a window's hit regions' hover timer, or a timer of a window's
/// class data at its original offset in the window. The window system
/// gives each place one identity (`InterfaceState::timer_ticks`); a class
/// that holds a timer finds it in `timer_mut`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum TimerAt {
	/// The game's input timer (`GameState::input_timer`).
	Input,
	/// The hover timer of a window's hit regions (`Window::regions`).
	Regions(WindowId),
	/// A timer of a window's class data, at its original offset in the
	/// window.
	Window(WindowId, u32),
}

impl TimerAt {
	/// The identity that the timer's ticks carry: its place's index among
	/// the places given one, plus one.
	pub fn tick_object(self, cx: &mut UiCx<'_>) -> usize {
		let ticks = &mut cx.ui.timer_ticks;
		let index = match ticks.iter().position(|&at| at == self) {
			Some(index) => index,
			None => {
				ticks.push(self);
				ticks.len() - 1
			}
		};
		index + 1
	}

	/// The place of a tick's identity, where the window system gave it.
	pub fn of_tick(cx: &UiCx<'_>, tick_object: usize) -> Option<TimerAt> {
		cx.ui.timer_ticks.get(tick_object.checked_sub(1)?).copied()
	}

	/// The timer at the place, where it is still there.
	pub fn timer_mut<'a>(self, cx: &'a mut UiCx<'_>) -> Option<&'a mut EngineTimer> {
		match self {
			TimerAt::Input => Some(&mut cx.gs.input_timer),
			TimerAt::Regions(window) => cx
				.ui
				.windows
				.get_mut(window)
				.map(|object| &mut object.window.regions.timer),
			TimerAt::Window(window, at) => {
				use crate::controls::Control;
				use crate::main_screen::{MainGui, MainScreen, MapMessage};
				use crate::text_field::TextField;
				use crate::windows::{ClassId, Part};
				let object = cx.ui.windows.get_mut(window)?;
				let class = object.class.id();
				let message = at.wrapping_sub(MainScreen::MAP_MESSAGES_OFFSET);
				match (class, at) {
					(ClassId::MainScreen, MainScreen::CLICK_TIMER_OFFSET) => {
						Some(&mut cx.ui.windows.part_mut::<MainScreen>(window).click_timer)
					}
					(ClassId::MainScreen, MainScreen::HOLD_TIMER_OFFSET) => {
						Some(&mut cx.ui.windows.part_mut::<MainScreen>(window).hold_timer)
					}
					(ClassId::MainScreen, MainScreen::TURN_TIMER_OFFSET) => {
						Some(&mut cx.ui.windows.part_mut::<MainScreen>(window).turn_timer)
					}
					(ClassId::MainScreen, _)
						if message < 50 * MapMessage::SIZE
							&& message % MapMessage::SIZE == MapMessage::TIMER_OFFSET =>
					{
						let k = (message / MapMessage::SIZE) as usize;
						Some(
							&mut cx.ui.windows.part_mut::<MainScreen>(window).map_messages[k].timer,
						)
					}
					(ClassId::MainGui, MainGui::TIMER_OFFSET) => {
						Some(&mut cx.ui.windows.part_mut::<MainGui>(window).timer)
					}
					(ClassId::MainGui, MainGui::SECOND_TIMER_OFFSET) => {
						Some(&mut cx.ui.windows.part_mut::<MainGui>(window).second_timer)
					}
					(ClassId::DebugWindow, 0x598) => Some(
						&mut cx
							.ui
							.windows
							.part_mut::<crate::engine::window::DebugWindow>(window)
							.timer,
					),
					(_, Control::HOVER_TIMER_AT) if Control::of(&object.class).is_some() => {
						Some(&mut cx.ui.windows.part_mut::<Control>(window).hover_timer)
					}
					(_, Control::REPEAT_TIMER_AT) if Control::of(&object.class).is_some() => {
						Some(&mut cx.ui.windows.part_mut::<Control>(window).repeat_timer)
					}
					(crate::windows::ClassId::TextField, TextField::BLINK_TIMER_AT) => {
						Some(&mut cx.ui.windows.part_mut::<TextField>(window).blink_timer)
					}
					(crate::windows::ClassId::NoticePopup, 0x26b4) => Some(
						&mut cx
							.ui
							.windows
							.part_mut::<crate::game_popup::NoticePopup>(window)
							.timer,
					),
					// The diplomacy screen's boxes' hover timer (its 0x13e0,
					// the table's timer at 0x20).
					(
						crate::windows::ClassId::DiplomacyForm,
						crate::diplomacy_form::DiplomacyForm::BOXES_TIMER_AT,
					) => Some(
						&mut cx
							.ui
							.windows
							.part_mut::<crate::diplomacy_form::DiplomacyForm>(window)
							.boxes
							.timer,
					),
					// A popup's table's hover timer (its 0x1f1c, the table's
					// timer at 0x20).
					(_, 0x1f3c)
						if cx.ui.windows.get(window).is_some_and(|object| {
							<crate::popup::Popup as crate::windows::Part>::of(&object.class)
								.is_some()
						}) =>
					{
						Some(
							&mut cx
								.ui
								.windows
								.part_mut::<crate::popup::Popup>(window)
								.table
								.timer,
						)
					}
					_ => panic!("no timer at {at:#x} of a {class:?}"),
				}
			}
		}
	}
}

/// A timer's callback of one argument dispatched to its function.
fn call_timer_callback(cx: &mut UiCx<'_>, callback: TimerCallback, argument: Word) {
	match callback {
		TimerCallback::TextFieldBlink => {
			crate::controls::edit_field::text_field_blink(cx, argument);
		}
		TimerCallback::MapMessageFirstSecond => {
			crate::main::map_messages::map_message_first_second(cx, argument);
		}
		TimerCallback::MapMessageTimeRestart => {
			crate::main::map_messages::map_message_time_restart(cx, argument);
		}
		TimerCallback::MainScreenTimerTick => {
			crate::main::main_screen_slots::main_screen_timer_tick(cx, argument);
		}
		TimerCallback::InputTick => {
			crate::main::main_screen_view::input_tick(cx);
		}
	}
}

/// A timer's method of two arguments dispatched to its function.
fn call_timer_method(cx: &mut UiCx<'_>, method: TimerMethod, first: Word, second: Word) -> u32 {
	match method {
		TimerMethod::ButtonTimer => crate::controls::button_input::button_timer(cx, first, second),
		TimerMethod::MainScreenHoldTimer => {
			crate::main::main_screen_mouse::main_screen_hold_timer(cx, first, second);
			0
		}
		TimerMethod::MainScreenClickTimer => {
			crate::main::main_screen_mouse::main_screen_click_timer(cx, first, second);
			0
		}
		TimerMethod::RegionMapTimer => {
			crate::map::regions::region_map_timer(cx, first, second);
			0
		}
	}
}

impl Game for UiCx<'_> {
	/// The window's procedure: jgl's, which gives the events to this sink.
	fn window_event(&mut self, event: &Event) {
		civ3_jgl::graphsy_window::handle(self, event);
	}

	/// The game's close handler (`crate::state::window_close`'s), which is
	/// always set.
	fn has_close_handler(&self) -> bool {
		true
	}

	fn close(&mut self) -> bool {
		crate::state::window_close::handle_window_close(self)
	}

	/// What the debug overlay shows of the game (`state::debug_probe`).
	fn overlay_info(&mut self) -> Option<OverlayInfo> {
		let info = civ3_game::state::debug_probe::read(self.gs);
		Some(OverlayInfo {
			turn: info.turn,
			debug_bits: info.debug_bits,
		})
	}

	/// The overlay's toggle of the game's debug mode.
	fn set_debug_mode(&mut self, on: bool) {
		civ3_game::state::debug_probe::set_debug_mode(self.gs, on);
	}

	/// An agent's query (`crate::game_report`).
	fn query(&mut self, query: &Query) -> Result<String, String> {
		crate::game_report::answer(self.gs, self.es, self.ui, query)
	}

	/// A queued (window) timer's tick, whose user is the engine timer's
	/// identity: its tick posted (`timer_message_tick`), where the timer is
	/// still there.
	fn timer(&mut self, _id: u32, timer: civ3_window::TimerCallback) {
		let tick_object = timer.user;
		if let Some(at) = TimerAt::of_tick(self, tick_object)
			&& let Some(engine_timer) = at.timer_mut(self)
		{
			timer_message_tick(engine_timer, tick_object);
		}
	}

	/// The value hash, its dump written to the file at `dump` where given.
	fn value_hash(&mut self, dump: Option<&Path>) -> Option<ValueHash> {
		let mut file = dump.map(|path| {
			std::fs::File::create(path).unwrap_or_else(|error| {
				civ3_core::log::fatal(format_args!("the value dump {}: {error}", path.display()))
			})
		});
		Some(crate::state::value_hash::value_hash(
			self.gs,
			self.es,
			self.ui,
			file.as_mut().map(|file| file as &mut dyn std::io::Write),
		))
	}

	fn state_hash(&mut self, hashed_bytes: &mut u64) -> u64 {
		crate::state::value_hash::state_hash(self.gs, self.es, self.ui, hashed_bytes)
	}

	/// The network session's listener: the context, whose handler of the
	/// session's events is the network layer's (`net::layer`).
	fn network(&mut self) -> Option<&mut dyn civ3_net::Listener> {
		Some(self)
	}
}

impl EventSink for UiCx<'_> {
	fn jgl(&mut self) -> &mut JglState {
		&mut self.es.jgl_state
	}

	/// The screen surface's slot 0 (graphsy's Init and the mode's
	/// changes make it). The ticks that its tables' resets flush are
	/// handled once it is back in its place, made: every present reads it.
	fn make_surface(
		&mut self,
		surface: EngineSurfaceId,
		width: i32,
		height: i32,
		bits: i32,
		flags: u32,
	) -> u32 {
		let surface: SurfaceRef = surface.cast();
		self.with_surface(SurfaceAt::Engine(surface), |calls, s| {
			s.make(calls, width, height, bits, flags)
		})
	}

	/// The screen surface's slot 0x08 (graphsy's Shutdown releases it).
	fn release_surface(&mut self, surface: EngineSurfaceId) -> u32 {
		let surface: SurfaceRef = surface.cast();
		self.with_surface(SurfaceAt::Engine(surface), |calls, s| s.release(calls.es()))
	}

	/// (`civ3_engine::engine_classes`) `set_size`.
	fn size(&mut self, width: u32, height: u32) {
		set_size(self, width as i32, height as i32);
	}

	/// (`civ3_engine::engine_classes`) `paint_rect`.
	fn paint(&mut self, area: &mut Rect) {
		paint_rect(self, area);
	}

	fn hit_test(&mut self, x: i32, y: i32) -> u32 {
		hit_test(self, x, y)
	}

	fn key(&mut self, key: u32, down: u32) -> u32 {
		self::key(self, key, down)
	}

	fn character(&mut self, character: u32) -> u32 {
		self::character(self, character)
	}

	fn mouse_move(&mut self, x: i32, y: i32) -> u32 {
		mouse_move(self, x, y)
	}

	fn wheel(&mut self, delta_x: i32, delta_y: i32, x: i32, y: i32) -> u32 {
		wheel(self, delta_x, delta_y, x, y)
	}

	fn left_down(&mut self, twice: u32, x: i32, y: i32) -> u32 {
		left_down(self, twice, x, y)
	}

	fn left_up(&mut self, x: i32, y: i32) -> u32 {
		left_up(self, x, y)
	}

	fn right_down(&mut self, twice: u32, x: i32, y: i32) -> u32 {
		right_down(self, twice, x, y)
	}

	fn right_up(&mut self, x: i32, y: i32) -> u32 {
		right_up(self, x, y)
	}

	fn middle_down(&mut self, x: i32, y: i32) -> u32 {
		middle_down(self, x, y)
	}

	fn middle_up(&mut self, _x: i32, _y: i32) -> u32 {
		middle_up(self)
	}

	fn map_pan(&mut self, dx: i32, dy: i32) -> u32 {
		map_pan(self, dx, dy)
	}

	fn map_zoom(&mut self, zoom_in: bool) -> u32 {
		map_zoom(self, zoom_in)
	}

	fn activate(&mut self, state: u32, _minimized: u32) -> u32 {
		activate(self, state)
	}

	/// (`civ3_engine::engine_classes`) `on_timer`'s word.
	fn timer(&mut self, timer: usize) -> u32 {
		on_timer(self, timer)
	}

	/// (`civ3_engine::engine_classes`) `on_network`, the old network
	/// layer's message (0x402): its manager's poll, but no code makes the
	/// manager, so there is nothing to poll. 0.
	fn network(&mut self) -> u32 {
		0
	}
}

impl TimerSink for UiCx<'_> {
	/// The ticks already posted handled through the context.
	fn flush_timer_messages(&mut self, graphics: Option<GraphsyRef>) {
		timer_flush_messages(graphics, self);
	}
}

impl SurfaceOwner for UiCx<'_> {
	fn es(&mut self) -> &mut EngineState {
		self.es
	}

	/// `window->resize(width, height, client, bits)` of the form whose
	/// surface is being made, the surface put back in the form while it
	/// runs.
	fn resize(
		&mut self,
		window: WindowId,
		surface: &mut Surface,
		width: i32,
		height: i32,
		client: u32,
		bits: u32,
	) -> u32 {
		std::mem::swap(
			surface,
			&mut self.ui.windows.part_mut::<Form>(window).surface,
		);
		let result = dispatch::resize(self, window, width, height, client, bits);
		std::mem::swap(
			surface,
			&mut self.ui.windows.part_mut::<Form>(window).surface,
		);
		result
	}
}

/// The after-key hook, which follows a press or a key (whose own
/// callbacks nothing sets): its answer, or 0 without one.
fn press_hooks(cx: &mut UiCx<'_>) -> u32 {
	match cx.ui.ui_defaults.after_key {
		Some(after) => after.call(cx),
		None => 0,
	}
}

impl Window {
	/// drag(x, y), of the window that ui_defaults+0x58 drags: the move's,
	/// which jumps to it with its own arguments. The drag of the window's
	/// frame on to the pointer's (x, y) (turned into the window's
	/// coordinates in place), from the point ui_defaults+0x5c had: its
	/// caption (2) moves it; an edge or corner (10 to 17) resizes its outer
	/// rectangle, no smaller than its frame's minimums, and resizes its
	/// routing root (slot 0xc) to it, the drag's point following the right
	/// and bottom edges. The rectangles before and after, and the companion
	/// window's as a framed window's move moves it too, are redrawn and
	/// presented.
	pub fn drag(cx: &mut UiCx<'_>, id: WindowId, mut x: i32, mut y: i32) -> u32 {
		let framed = cx.ui.windows.window(id).style & Window::CHILD != 0;
		if framed {
			Window::origin_from_screen(cx, id, &mut x, &mut y);
		} else {
			Window::from_screen(cx, id, &mut x, &mut y);
		}
		let state = &cx.ui.ui_defaults;
		let dx = x - state.drag_x;
		let dy = y - state.drag_y;
		if dx == 0 && dy == 0 {
			return 0;
		}
		let w = cx.ui.windows.window(id);
		let (mut wmin, mut hmin) = (w.minimum_frame_width, w.minimum_frame_height);
		Window::outer_size(cx, id, &mut wmin, &mut hmin);
		let invalidated = |cx: &mut UiCx<'_>| {
			let w = cx.ui.windows.window(id);
			let mut rect = if framed {
				UiRect {
					left: 0,
					top: 0,
					right: w.right - w.left,
					bottom: w.bottom - w.top,
				}
			} else {
				UiRect {
					left: 0,
					top: 0,
					right: w.area_right - w.area_left,
					bottom: w.area_bottom - w.area_top,
				}
			};
			if framed {
				Window::invalidate_child(cx, id, &mut rect);
			} else {
				Window::invalidate(cx, id, &mut rect);
			}
			rect
		};
		let before = invalidated(cx);
		let hit = cx.ui.ui_defaults.drag_hit;
		if hit != 2 && !(10..=17).contains(&hit) {
			return hit - 2;
		}
		const L: usize = 0;
		const T: usize = 1;
		const R: usize = 2;
		const B: usize = 3;
		let read = |w: &Window| [w.left, w.top, w.right, w.bottom];
		let write = |w: &mut Window, e: [i32; 4]| {
			w.left = e[L];
			w.top = e[T];
			w.right = e[R];
			w.bottom = e[B];
		};
		let mut edges = read(cx.ui.windows.window(id));
		let mut drag_x = cx.ui.ui_defaults.drag_x;
		let mut drag_y = cx.ui.ui_defaults.drag_y;
		// The outer rectangle no narrower or shorter than the minimums,
		// moving the edge the drag holds; where that is the right or bottom
		// one, the drag's point follows it.
		let narrowest = |edges: &mut [i32; 4], drag_x: &mut i32, right: bool| {
			if edges[R] - edges[L] >= wmin {
				return;
			}
			if !right {
				edges[L] = edges[R] - wmin;
				return;
			}
			let by = edges[L] - edges[R] + wmin;
			edges[R] += by;
			*drag_x += by;
		};
		let shortest = |edges: &mut [i32; 4], drag_y: &mut i32, bottom: bool| {
			if edges[B] - edges[T] >= hmin {
				return;
			}
			if !bottom {
				edges[T] = edges[B] - hmin;
				return;
			}
			let by = edges[T] - edges[B] + hmin;
			edges[B] += by;
			*drag_y += by;
		};
		let shift = |rect: &mut UiRect| {
			rect.left += dx;
			rect.top += dy;
			rect.right += dx;
			rect.bottom += dy;
		};
		// The companion's area before and after its move with the window.
		let mut companion_moved = None;
		let resized = match hit {
			2 => {
				let companion = cx.ui.windows.window(id).companion;
				let w = cx.ui.windows.window_mut(id);
				if !framed {
					let mut area = UiRect {
						left: w.area_left,
						top: w.area_top,
						right: w.area_right,
						bottom: w.area_bottom,
					};
					shift(&mut area);
					w.area_left = area.left;
					w.area_top = area.top;
					w.area_right = area.right;
					w.area_bottom = area.bottom;
				} else {
					let mut outer = UiRect {
						left: edges[L],
						top: edges[T],
						right: edges[R],
						bottom: edges[B],
					};
					shift(&mut outer);
					edges = [outer.left, outer.top, outer.right, outer.bottom];
					if let Some(companion) = companion {
						let c = cx.ui.windows.window_mut(companion);
						let mut area = UiRect {
							left: c.area_left,
							top: c.area_top,
							right: c.area_right,
							bottom: c.area_bottom,
						};
						let old = area;
						shift(&mut area);
						c.area_left = area.left;
						c.area_top = area.top;
						c.area_right = area.right;
						c.area_bottom = area.bottom;
						companion_moved = Some(old.united(area));
					}
				}
				false
			}
			10 => {
				if dx != 0 {
					edges[L] += dx;
					narrowest(&mut edges, &mut drag_x, false);
				}
				dx != 0
			}
			11 => {
				if dx != 0 {
					edges[R] += dx;
					drag_x += dx;
					narrowest(&mut edges, &mut drag_x, true);
				}
				dx != 0
			}
			12 => {
				if dy != 0 {
					edges[T] += dy;
					shortest(&mut edges, &mut drag_y, false);
				}
				dy != 0
			}
			15 => {
				if dy != 0 {
					edges[B] += dy;
					drag_y += dy;
					shortest(&mut edges, &mut drag_y, true);
				}
				dy != 0
			}
			13 => {
				edges[L] += dx;
				edges[T] += dy;
				shortest(&mut edges, &mut drag_y, false);
				narrowest(&mut edges, &mut drag_x, false);
				true
			}
			14 => {
				edges[R] += dx;
				edges[T] += dy;
				drag_x += dx;
				shortest(&mut edges, &mut drag_y, false);
				narrowest(&mut edges, &mut drag_x, true);
				true
			}
			16 => {
				edges[L] += dx;
				edges[B] += dy;
				drag_y += dy;
				shortest(&mut edges, &mut drag_y, true);
				narrowest(&mut edges, &mut drag_x, false);
				true
			}
			17 => {
				edges[R] += dx;
				edges[B] += dy;
				drag_x += dx;
				drag_y += dy;
				shortest(&mut edges, &mut drag_y, true);
				narrowest(&mut edges, &mut drag_x, true);
				true
			}
			_ => unreachable!("the drag's part was checked"),
		};
		write(cx.ui.windows.window_mut(id), edges);
		cx.ui.ui_defaults.drag_x = drag_x;
		cx.ui.ui_defaults.drag_y = drag_y;
		if resized {
			let root = cx.ui.windows.window(id).routing_root;
			let root = root.expect("a window has its drawing owner");
			dispatch::resize(cx, root, edges[R] - edges[L], edges[B] - edges[T], 0, 0);
		}
		let mut redrawn = before.united(invalidated(cx));
		// The picture popup's companion (0x0049f8e0) moves only with a
		// framed caption.
		if cx.ui.windows.window(id).companion.is_some()
			&& let Some(moved) = companion_moved
		{
			redrawn = redrawn.united(moved);
		}
		let clip = cx.ui.windows.window(id).clip_area;
		Window::update_clip(cx, id, clip);
		cx.ui.ui_defaults.presenting = 1;
		windows_redraw(cx, Some(&mut redrawn));
		window_present_rectangle(cx, Some(&redrawn));
		cx.ui.ui_defaults.presenting = 0;
		0
	}
}

/// paint(rect): the windows redrawn in `rect` and it presented.
pub fn paint_rect(cx: &mut UiCx<'_>, rect: &mut Rect) {
	windows_redraw(cx, Some(rect));
	window_present_rectangle(cx, Some(rect));
}

/// hit_test(x, y): where on the game's own window frame the screen point
/// is, as Windows' hit-test codes, where it has a frame and no window is
/// dragged; else the client (1). A fixed window has its caption (2) above
/// its title's height; a resizable one has corners (13, 14, 16, 17) and
/// edges (10, 11, 12, 15) half its frame's top wide, then the caption, and
/// otherwise no part of it (0).
pub fn hit_test(cx: &mut UiCx<'_>, screen_x: i32, screen_y: i32) -> u32 {
	let Some(host) = cx.ui.window_host else {
		return 1;
	};
	if cx.ui.ui_defaults.drag_window.is_some()
		|| cx.ui.windows.window(host).style & Window::CHILD == 0
	{
		return 1;
	}
	let bounds = Graphsy::window_rect().unwrap_or_default();
	let x = screen_x - bounds.left;
	let y = screen_y - bounds.top;
	let w = cx.ui.windows.window(host);
	let edge = w.frame_top / 2;
	let caption = if w.flags & 0x10 != 0 {
		w.frame_width
	} else {
		w.frame_top
	};
	if w.flags & 0x400 == 0 {
		return if y < caption { 2 } else { 1 };
	}
	let last_y = w.bottom - w.top - edge - 1;
	if x < edge {
		return if y < edge {
			13
		} else if y <= last_y {
			10
		} else {
			16
		};
	}
	if x > w.right - w.left - edge - 1 {
		return if y < edge {
			14
		} else if y <= last_y {
			11
		} else {
			17
		};
	}
	if y < edge {
		return 12;
	}
	if y > last_y {
		return 15;
	}
	if y < caption { 2 } else { 0 }
}

fn can_pan_map(cx: &mut UiCx<'_>) -> bool {
	if cx.gs.no_game_running != 0
		|| cx.gs.quit_game != 0
		|| cx.ui.main_menu_shown != 0
		|| cx.ui.keys_off != 0
		|| cx.ui.ui_defaults.modal_count != 0
		|| cx.ui.engine_pump_mask != 0
	{
		return false;
	}
	let screen = cx.ui.main_screen.id;
	let city_form = cx.ui.city_form.id;
	engine_input_target(cx) == Some(screen)
		&& Window::shown(cx, city_form) == 0
		&& cx.ui.windows.part::<CityForm>(city_form).is_open == 0
		&& cx.ui.windows.part::<MainScreen>(screen).turn_waiting != 0
}

pub fn map_pan(cx: &mut UiCx<'_>, dx: i32, dy: i32) -> u32 {
	if (dx == 0 && dy == 0) || !can_pan_map(cx) {
		return 0;
	}
	let screen = cx.ui.main_screen.id;
	let (old_x, old_y) = {
		let s = cx.ui.windows.part::<MainScreen>(screen);
		(s.scroll_x, s.scroll_y)
	};
	MainScreen::scroll_to(cx, screen, old_x + dx, old_y + dy, 0);
	let (moved, idle_animator) = {
		let s = cx.ui.windows.part::<MainScreen>(screen);
		(
			s.scroll_x != old_x || s.scroll_y != old_y,
			s.animator.moving_count <= 0 && s.animator.animating == 0,
		)
	};
	if moved && idle_animator {
		Animator::run(cx);
	}
	0
}

pub fn map_zoom(cx: &mut UiCx<'_>, zoom_in: bool) -> u32 {
	if !can_pan_map(cx) {
		return 0;
	}
	let screen = cx.ui.main_screen.id;
	let idle_animator = {
		let s = cx.ui.windows.part::<MainScreen>(screen);
		s.animator.moving_count <= 0 && s.animator.animating == 0
	};
	if !idle_animator {
		return 0;
	}
	let want_zoomed = u8::from(!zoom_in);
	if cx.gs.scenario.map_zoomed == want_zoomed {
		return 0;
	}
	MainScreen::toggle_zoom(cx, screen);
	Animator::run(cx);
	0
}

pub fn middle_down(cx: &mut UiCx<'_>, x: i32, y: i32) -> u32 {
	let (mut wx, mut wy) = (x, y);
	let window = window_at_pointer(cx, &mut wx, &mut wy);
	if window == Some(cx.ui.main_screen.id)
		&& cx.ui.ui_defaults.pointer_in_frame == 0
		&& can_pan_map(cx)
	{
		cx.ui.map_nav.middle_drag = Some((x, y));
	}
	0
}

pub fn middle_up(cx: &mut UiCx<'_>) -> u32 {
	cx.ui.map_nav.middle_drag = None;
	0
}

/// wheel(delta_x, delta_y, x, y): the cursor of the window under the pointer,
/// and the wheel to it where the pointer is not on its frame. Horizontal or
/// fractional trackpad scrolling over the main map pans smoothly in 2D;
/// discrete vertical notches and other windows keep the original notch dispatch.
pub fn wheel(cx: &mut UiCx<'_>, delta_x: i32, delta_y: i32, mut x: i32, mut y: i32) -> u32 {
	let window = window_at_pointer(cx, &mut x, &mut y);
	window_cursor_update(cx, window, true, -1, -1);
	let Some(window) = window else {
		return 0;
	};
	if cx.ui.ui_defaults.pointer_in_frame != 0 {
		return 0;
	}
	let screen = cx.ui.main_screen.id;
	let smooth_or_horizontal = delta_x != 0 || delta_y % 120 != 0;
	if window == screen && smooth_or_horizontal && can_pan_map(cx) {
		cx.ui.map_nav.wheel_remainder = 0;
		let (_, step_y) = MainScreen::tile_size(cx, screen);
		let step = step_y * 2;
		let total_x = cx.ui.map_nav.pan_remainder_x + delta_x * step;
		let total_y = cx.ui.map_nav.pan_remainder_y - delta_y * step;
		let px = total_x / 120;
		let py = total_y / 120;
		cx.ui.map_nav.pan_remainder_x = total_x % 120;
		cx.ui.map_nav.pan_remainder_y = total_y % 120;
		return map_pan(cx, px, py);
	}
	cx.ui.map_nav.pan_remainder_x = 0;
	cx.ui.map_nav.pan_remainder_y = 0;
	cx.ui.map_nav.wheel_remainder += delta_y;
	let notches = cx.ui.map_nav.wheel_remainder / 120;
	cx.ui.map_nav.wheel_remainder -= notches * 120;
	if notches == 0 {
		return 0;
	}
	dispatch::input_wheel(cx, window, notches * 120, x, y)
}

/// A drag continues, otherwise the old window sees the pointer leave and
/// the new window sees its new coordinates.
pub fn mouse_move(cx: &mut UiCx<'_>, original_x: i32, original_y: i32) -> u32 {
	if let Some((last_x, last_y)) = cx.ui.map_nav.middle_drag {
		if can_pan_map(cx) {
			cx.ui.map_nav.middle_drag = Some((original_x, original_y));
			return map_pan(cx, last_x - original_x, last_y - original_y);
		}
		cx.ui.map_nav.middle_drag = None;
	}
	if let Some(dragged) = cx.ui.ui_defaults.drag_window {
		return Window::drag(cx, dragged, original_x, original_y);
	}
	let (mut x, mut y) = (original_x, original_y);
	let window = window_at_pointer(cx, &mut x, &mut y);
	window_cursor_update(cx, window, true, -1, -1);
	let Some(window) = window else {
		return 0;
	};
	if let Some(last) = cx.ui.ui_defaults.moved_over
		&& window != last
	{
		let holder = cx.ui.ui_defaults.input_holder;
		if holder.is_none() || holder == Some(last) {
			dispatch::input_leave(cx, last, x, y);
			let moved_over = cx.ui.ui_defaults.moved_over;
			region_map_hide_tip(cx, moved_over.expect("the window left"));
		}
	}
	cx.ui.ui_defaults.moved_over = Some(window);
	let in_frame = cx.ui.ui_defaults.pointer_in_frame;
	dispatch::input_move(cx, window, x, y, in_frame)
}

/// A caption or edge hit starts a drag; other presses go to the window.
pub fn left_down(cx: &mut UiCx<'_>, twice: u32, mut x: i32, mut y: i32) -> u32 {
	if let Some(window) = window_at_pointer(cx, &mut x, &mut y) {
		let host = Some(window) == cx.ui.window_host;
		let on_frame = cx.ui.ui_defaults.pointer_in_frame != 0;
		if !(host && on_frame) {
			if (on_frame || cx.ui.windows.window(window).flags & 0x4000000 != 0) && x >= 0 && y >= 0
			{
				let hit = dispatch::hit_frame(cx, window, x, y);
				if hit != 0 {
					Window::register_window(cx, window);
					if hit == 2 || (hit > 9 && hit <= 17) {
						let state = &mut cx.ui.ui_defaults;
						state.drag_hit = hit as u32;
						state.drag_window = Some(window);
						state.drag_x = x;
						state.drag_y = y;
						return 0;
					}
				}
			}
			let in_frame = cx.ui.ui_defaults.pointer_in_frame;
			dispatch::input_left_down(cx, window, twice, x, y, in_frame);
		}
	}
	press_hooks(cx)
}

pub fn left_up(cx: &mut UiCx<'_>, mut x: i32, mut y: i32) -> u32 {
	cx.ui.ui_defaults.drag_window = None;
	match window_at_pointer(cx, &mut x, &mut y) {
		Some(window) => {
			let in_frame = cx.ui.ui_defaults.pointer_in_frame;
			dispatch::input_left_up(cx, window, x, y, in_frame)
		}
		None => 0,
	}
}

pub fn right_down(cx: &mut UiCx<'_>, twice: u32, mut x: i32, mut y: i32) -> u32 {
	if let Some(window) = window_at_pointer(cx, &mut x, &mut y) {
		let in_frame = cx.ui.ui_defaults.pointer_in_frame;
		dispatch::input_right_down(cx, window, twice, x, y, in_frame);
	}
	press_hooks(cx)
}

pub fn right_up(cx: &mut UiCx<'_>, mut x: i32, mut y: i32) -> u32 {
	cx.ui.ui_defaults.drag_window = None;
	match window_at_pointer(cx, &mut x, &mut y) {
		Some(window) => {
			let in_frame = cx.ui.ui_defaults.pointer_in_frame;
			dispatch::input_right_up(cx, window, x, y, in_frame)
		}
		None => 0,
	}
}

/// size(cx, cy): the screen object's resize, where there is one.
pub fn set_size(cx: &mut UiCx<'_>, width: i32, height: i32) {
	if let Some(screen) = cx.ui.window_host {
		dispatch::resize(cx, screen, width, height, 0, 0);
	}
}

/// key(vk, down): the key with the modifiers held to the window that takes
/// input, then the after-key hook.
pub fn key(cx: &mut UiCx<'_>, mut key: u32, down: u32) -> u32 {
	if input::was_key_down(key::SHIFT) {
		key |= SHIFT_BIT;
	}
	if input::was_key_down(key::CONTROL) {
		key |= CONTROL_BIT;
	}
	if input::was_key_down(key::ALT) {
		key |= ALT_BIT;
	}
	if let Some(window) = engine_input_target(cx) {
		dispatch::input_key(cx, window, key, down);
	}
	press_hooks(cx)
}

/// char(ch): to the window that takes input.
pub fn character(cx: &mut UiCx<'_>, character: u32) -> u32 {
	match engine_input_target(cx) {
		Some(window) => dispatch::input_character(cx, window, character),
		None => 0,
	}
}

/// The mouse clip follows activation while a window holds capture.
pub fn activate(cx: &mut UiCx<'_>, active: u32) -> u32 {
	let captured = cx.ui.window_captured;
	if active == 0 {
		cx.ui.map_nav = Default::default();
		cx.ui.ui_defaults.hovered_window = None;
		cx.ui.ui_defaults.secondary_hovered_window = None;
		return match captured {
			Some(_) => u32::from(input::confine_cursor(false)),
			None => 0,
		};
	}
	match captured {
		Some(captured) => {
			let mut bounds = cx.ui.window_capture_state;
			let result = Window::capture(cx, captured, Some(&mut bounds));
			cx.ui.window_capture_state = bounds;
			result
		}
		None => 0,
	}
}

/// timer(timer): an engine timer's posted tick (message 0x401). A one-shot
/// timer stops at its second tick; while a timer is selected only it fires;
/// none fires while the pump is masked. Its result is what the original
/// leaves in eax: the mask, the stop's, the selected timer's identity or
/// the method's. A tick of a timer whose window has gone (one posted
/// before the window ended) does nothing.
pub fn on_timer(cx: &mut UiCx<'_>, tick_object: usize) -> u32 {
	let Some(at) = TimerAt::of_tick(cx, tick_object) else {
		return 0;
	};
	let Some(timer) = at.timer_mut(cx) else {
		return 0;
	};
	timer.posted.set(0);
	let mask = cx.ui.engine_pump_mask;
	if mask != 0 {
		return mask;
	}
	let timer = at.timer_mut(cx).expect("the timer just found");
	let flags = timer.flags;
	if flags & 1 != 0 {
		if flags & 2 != 0 {
			let graphics = cx.es.window_graphics();
			stop_timer(cx, at, graphics);
			return 0;
		}
		timer.flags = flags | 2;
	}
	if let Some(selected) = cx.ui.timer_selected
		&& at != selected
	{
		return selected.tick_object(cx) as u32;
	}
	let timer = at.timer_mut(cx).expect("the timer just found");
	let (callback, method, first, second) = (
		timer.callback,
		timer.method,
		timer.first_argument,
		timer.second_argument,
	);
	if let Some(callback) = callback {
		call_timer_callback(cx, callback, first);
	}
	if let Some(method) = method {
		return call_timer_method(cx, method, first, second);
	}
	0
}

/// The timer at `at` reset (`EngineTimer::reset`) with the ticks its stop
/// flushes handled through the context where the stop flushes them: before
/// the timer is cleared, and before anything its caller does after (a
/// start of it reads the clock), as the original's are. False where the
/// timer has gone.
pub fn reset_timer(cx: &mut UiCx<'_>, at: TimerAt) -> bool {
	if at.timer_mut(cx).is_none() {
		return false;
	}
	let graphics = cx.es.window_graphics();
	stop_timer(cx, at, graphics);
	let Some(timer) = at.timer_mut(cx) else {
		return false;
	};
	timer.clear();
	true
}

/// The timer at `at` set (`EngineTimer::set`) to `callback` of
/// `first_argument` every `interval` milliseconds, its reset's flush
/// handled where the stop makes it (`reset_timer`): 0, or the start's
/// error.
pub fn set_timer(
	cx: &mut UiCx<'_>,
	at: TimerAt,
	callback: TimerCallback,
	first_argument: Word,
	interval: u32,
	resolution: u32,
) -> u32 {
	let tick_object = at.tick_object(cx);
	reset_timer(cx, at);
	let timer = at.timer_mut(cx).expect("the timer that is set");
	timer.configure_callback_fields(Some(callback), first_argument, interval, resolution);
	timer.start_periodic(tick_object)
}

/// The timer at `at` stopped, the ticks its stop flushes handled after it.
fn stop_timer(cx: &mut UiCx<'_>, at: TimerAt, graphics: Option<GraphsyRef>) {
	let mut held = HeldFlushes::default();
	let timer = at.timer_mut(cx).expect("the timer just found");
	timer.stop(graphics, &mut held);
	for graphics in held.0 {
		timer_flush_messages(graphics, cx);
	}
}

/// The flushes of a timer's stop, held back until the stop is done.
#[derive(Default)]
struct HeldFlushes(Vec<Option<GraphsyRef>>);

impl TimerSink for HeldFlushes {
	fn flush_timer_messages(&mut self, graphics: Option<GraphsyRef>) {
		self.0.push(graphics);
	}
}
