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
//! states they need; and the engine's `TimerSink` and `BufferOwner`, which
//! the engine's calls that pump take.

use civ3_engine::pcx::{Buffer, BufferOwner, BufferRef};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;
use civ3_engine::timer::{
	EngineTimer, TimerCallback, TimerMethod, TimerSink, Word, timer_message_tick,
};
use civ3_engine::window::message_pump::timer_flush_messages;
use civ3_jgl::graphsy::{EventSink, JglSystem, JglSystemRef};
use civ3_jgl::rect::Rect;
use civ3_jgl::state::JglState;
use civ3_jgl::surface::EngineBufferId;
use civ3_window::input::{self, key};
use civ3_window::{Event, EventKind, Game, OverlayInfo, Query, ValueHash};
use std::path::Path;

use crate::animator_state::ConsoleRender;
use crate::city_form::CityManagementWindow;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::window::window_pointer::{window_at_pointer, window_cursor_update};
use crate::engine::window::window_redraw::windows_redraw;
use crate::engine::window::window_routing::engine_input_target;
use crate::engine::window::window_tooltip::window_present_rectangle;
use crate::main_screen::Console;
use crate::map::regions::spot_hide_tip;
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
				use crate::controls::BaseButton;
				use crate::main_screen::{Console, ConsoleMessage, GameInterface};
				use crate::text_field::EditBox;
				use crate::windows::{ClassId, Part};
				let object = cx.ui.windows.get_mut(window)?;
				let class = object.class.id();
				let message = at.wrapping_sub(Console::MAP_MESSAGES_OFFSET);
				match (class, at) {
					(ClassId::Console, Console::CLICK_TIMER_OFFSET) => {
						Some(&mut cx.ui.windows.part_mut::<Console>(window).click_timer)
					}
					(ClassId::Console, Console::HOLD_TIMER_OFFSET) => {
						Some(&mut cx.ui.windows.part_mut::<Console>(window).hold_timer)
					}
					(ClassId::Console, Console::TURN_TIMER_OFFSET) => {
						Some(&mut cx.ui.windows.part_mut::<Console>(window).turn_timer)
					}
					(ClassId::Console, _)
						if message < 50 * ConsoleMessage::SIZE
							&& message % ConsoleMessage::SIZE == ConsoleMessage::TIMER_OFFSET =>
					{
						let k = (message / ConsoleMessage::SIZE) as usize;
						Some(
							&mut cx.ui.windows.part_mut::<Console>(window).console_messages[k]
								.timer,
						)
					}
					(ClassId::GameInterface, GameInterface::TIMER_OFFSET) => {
						Some(&mut cx.ui.windows.part_mut::<GameInterface>(window).timer)
					}
					(ClassId::GameInterface, GameInterface::SECOND_TIMER_OFFSET) => {
						Some(&mut cx.ui.windows.part_mut::<GameInterface>(window).second_timer)
					}
					(ClassId::MultiDebug, 0x598) => Some(
						&mut cx
							.ui
							.windows
							.part_mut::<crate::engine::window::MultiDebug>(window)
							.timer,
					),
					(_, BaseButton::HOVER_TIMER_AT) if BaseButton::of(&object.class).is_some() => {
						Some(&mut cx.ui.windows.part_mut::<BaseButton>(window).hover_timer)
					}
					(_, BaseButton::REPEAT_TIMER_AT) if BaseButton::of(&object.class).is_some() => {
						Some(&mut cx.ui.windows.part_mut::<BaseButton>(window).repeat_timer)
					}
					(crate::windows::ClassId::EditBox, EditBox::BLINK_TIMER_AT) => {
						Some(&mut cx.ui.windows.part_mut::<EditBox>(window).blink_timer)
					}
					(crate::windows::ClassId::AdvisorMessagePopup, 0x26b4) => Some(
						&mut cx
							.ui
							.windows
							.part_mut::<crate::game_popup::AdvisorMessagePopup>(window)
							.timer,
					),
					// The diplomacy screen's boxes' hover timer (its 0x13e0,
					// the table's timer at 0x20).
					(
						crate::windows::ClassId::DiplomacyWindow,
						crate::diplomacy_form::DiplomacyWindow::BOXES_TIMER_AT,
					) => Some(
						&mut cx
							.ui
							.windows
							.part_mut::<crate::diplomacy_form::DiplomacyWindow>(window)
							.boxes
							.timer,
					),
					// A popup's table's hover timer (its 0x1f1c, the table's
					// timer at 0x20).
					(_, 0x1f3c)
						if cx.ui.windows.get(window).is_some_and(|object| {
							<crate::popup::BasePopup as crate::windows::Part>::of(&object.class)
								.is_some()
						}) =>
					{
						Some(
							&mut cx
								.ui
								.windows
								.part_mut::<crate::popup::BasePopup>(window)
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
		TimerCallback::EditBoxBlink => {
			crate::controls::edit_field::caret_callback(cx, argument);
		}
		TimerCallback::ConsoleMessageThawCallbackDaemon => {
			crate::main::map_messages::console_message_thaw_callback_daemon(cx, argument);
		}
		TimerCallback::ConsoleMessageDelayCallbackDaemon => {
			crate::main::map_messages::console_message_delay_callback_daemon(cx, argument);
		}
		TimerCallback::ConsoleTimerTick => {
			crate::main::main_screen_slots::console_timer_tick(cx, argument);
		}
		TimerCallback::InputTick => {
			crate::main::main_screen_view::input_tick(cx);
		}
	}
}

/// A timer's method of two arguments dispatched to its function.
fn call_timer_method(cx: &mut UiCx<'_>, method: TimerMethod, first: Word, second: Word) -> u32 {
	match method {
		TimerMethod::ButtonTimerCallbackDaemon => {
			crate::controls::button_input::button_timer_callback_daemon(cx, first, second)
		}
		TimerMethod::ConsoleHoldTimer => {
			crate::main::main_screen_mouse::console_hold_timer(cx, first, second);
			0
		}
		TimerMethod::ConsoleClickTimer => {
			crate::main::main_screen_mouse::console_click_timer(cx, first, second);
			0
		}
		TimerMethod::SpotTimer => {
			crate::map::regions::spot_timer_callback(cx, first, second);
			0
		}
	}
}

impl Game for UiCx<'_> {
	/// The window's procedure: jgl's, which gives the events to this sink.
	fn window_event(&mut self, event: &Event) {
		match event.kind {
			EventKind::Touch => crate::phone::contact(self, event),
			EventKind::KeyDown
				if event.key == key::ESCAPE && crate::phone::dismiss_overlay(self) =>
			{
				press_hooks(self);
			}
			_ => civ3_jgl::graphsy_window::window_proc(self, event),
		}
	}

	fn phone_frame(&mut self, device: civ3_window::phone::Device) {
		crate::phone::refresh(self, device);
	}

	/// The game's close handler (`crate::state::window_hide`'s), which is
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
		surface: EngineBufferId,
		width: i32,
		height: i32,
		bits: i32,
		flags: u32,
	) -> u32 {
		let surface: BufferRef = surface.cast();
		self.with_surface(SurfaceAt::Engine(surface), |calls, s| {
			s.make(calls, width, height, bits, flags)
		})
	}

	/// The screen surface's slot 0x08 (graphsy's Shutdown releases it).
	fn release_surface(&mut self, surface: EngineBufferId) -> u32 {
		let surface: BufferRef = surface.cast();
		self.with_surface(SurfaceAt::Engine(surface), |calls, s| {
			s.close_buffer(calls.es())
		})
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

	fn wheel(&mut self, delta: i32, x: i32, y: i32) -> u32 {
		wheel(self, delta, x, y)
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
	fn flush_timer_messages(&mut self, graphics: Option<JglSystemRef>) {
		crate::phone::with_map_update(self, crate::phone::MapUpdate::Deferred, |cx| {
			timer_flush_messages(graphics, cx);
		});
	}
}

impl BufferOwner for UiCx<'_> {
	fn es(&mut self) -> &mut EngineState {
		self.es
	}

	/// `window->resize(width, height, client, bits)` of the form whose
	/// surface is being made, the surface put back in the form while it
	/// runs.
	fn resize(
		&mut self,
		window: WindowId,
		surface: &mut Buffer,
		width: i32,
		height: i32,
		client: u32,
		bits: u32,
	) -> u32 {
		std::mem::swap(
			surface,
			&mut self.ui.windows.part_mut::<GraphicWindow>(window).surface,
		);
		let result = dispatch::resize(self, window, width, height, client, bits);
		std::mem::swap(
			surface,
			&mut self.ui.windows.part_mut::<GraphicWindow>(window).surface,
		);
		result
	}
}

/// The after-key hook, which follows a press or a key (whose own
/// callbacks nothing sets): its answer, or 0 without one.
fn press_hooks(cx: &mut UiCx<'_>) -> u32 {
	match cx.ui.window_system.global_input_hook {
		Some(after) => after.call(cx),
		None => 0,
	}
}

impl Window {
	/// drag(x, y), of the window that window_system+0x58 drags: the move's,
	/// which jumps to it with its own arguments. The drag of the window's
	/// frame on to the pointer's (x, y) (turned into the window's
	/// coordinates in place), from the point window_system+0x5c had: its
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
		let state = &cx.ui.window_system;
		let dx = x - state.tracking_x;
		let dy = y - state.tracking_y;
		if dx == 0 && dy == 0 {
			return 0;
		}
		let window = cx.ui.windows.window(id);
		let (mut wmin, mut hmin) = (window.minimum_frame_width, window.minimum_frame_height);
		Window::outer_size(cx, id, &mut wmin, &mut hmin);
		let invalidated = |cx: &mut UiCx<'_>| {
			let window = cx.ui.windows.window(id);
			let mut rect = if framed {
				UiRect {
					left: 0,
					top: 0,
					right: window.right - window.left,
					bottom: window.bottom - window.top,
				}
			} else {
				UiRect {
					left: 0,
					top: 0,
					right: window.area_right - window.area_left,
					bottom: window.area_bottom - window.area_top,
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
		let hit = cx.ui.window_system.tracking_type;
		if hit != 2 && !(10..=17).contains(&hit) {
			return hit - 2;
		}
		const L: usize = 0;
		const T: usize = 1;
		const R: usize = 2;
		const B: usize = 3;
		let read = |window: &Window| [window.left, window.top, window.right, window.bottom];
		let write = |window: &mut Window, e: [i32; 4]| {
			window.left = e[L];
			window.top = e[T];
			window.right = e[R];
			window.bottom = e[B];
		};
		let mut edges = read(cx.ui.windows.window(id));
		let mut drag_x = cx.ui.window_system.tracking_x;
		let mut drag_y = cx.ui.window_system.tracking_y;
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
		cx.ui.window_system.tracking_x = drag_x;
		cx.ui.window_system.tracking_y = drag_y;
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
		cx.ui.window_system.animation_mode = 1;
		windows_redraw(cx, Some(&mut redrawn));
		window_present_rectangle(cx, Some(&redrawn));
		cx.ui.window_system.animation_mode = 0;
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
	let Some(host) = cx.ui.main_window else {
		return 1;
	};
	if cx.ui.window_system.tracking_window.is_some()
		|| cx.ui.windows.window(host).style & Window::CHILD == 0
	{
		return 1;
	}
	let bounds = JglSystem::window_rect().unwrap_or_default();
	let x = screen_x - bounds.left;
	let y = screen_y - bounds.top;
	let window = cx.ui.windows.window(host);
	let edge = window.frame_top / 2;
	let caption = if window.flags & 0x10 != 0 {
		window.frame_width
	} else {
		window.frame_top
	};
	if window.flags & 0x400 == 0 {
		return if y < caption { 2 } else { 1 };
	}
	let last_y = window.bottom - window.top - edge - 1;
	if x < edge {
		return if y < edge {
			13
		} else if y <= last_y {
			10
		} else {
			16
		};
	}
	if x > window.right - window.left - edge - 1 {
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

pub(crate) fn can_pan_map(cx: &mut UiCx<'_>) -> bool {
	if cx.gs.no_game_running != 0
		|| cx.gs.quit_game != 0
		|| cx.ui.main_menu_shown != 0
		|| cx.ui.keys_off != 0
		|| cx.ui.window_system.modal_count != 0
		|| cx.ui.engine_pump_mask != 0
	{
		return false;
	}
	let screen = cx.ui.console.id;
	let city_form = cx.ui.city_management.id;
	engine_input_target(cx) == Some(screen)
		&& Window::shown(cx, city_form) == 0
		&& cx
			.ui
			.windows
			.part::<CityManagementWindow>(city_form)
			.is_open
			== 0
		&& cx.ui.windows.part::<Console>(screen).turn_waiting != 0
}

pub fn map_pan(cx: &mut UiCx<'_>, dx: i32, dy: i32) -> u32 {
	if scroll_map(cx, dx, dy) {
		ConsoleRender::update_states(cx);
	}
	0
}

/// Whether the caller should draw the new position immediately. The phone
/// adjusts its crop at a map edge before presenting the frame.
pub(crate) fn scroll_map(cx: &mut UiCx<'_>, dx: i32, dy: i32) -> bool {
	if (dx == 0 && dy == 0) || !can_pan_map(cx) {
		return false;
	}
	let screen = cx.ui.console.id;
	let (old_x, old_y) = {
		let console = cx.ui.windows.part::<Console>(screen);
		(console.scroll_x, console.scroll_y)
	};
	Console::set_scroll_position(cx, screen, old_x + dx, old_y + dy, 0);
	let console = cx.ui.windows.part::<Console>(screen);
	(console.scroll_x != old_x || console.scroll_y != old_y)
		&& console.render.moving_count <= 0
		&& console.render.animating == 0
}

pub fn map_zoom(cx: &mut UiCx<'_>, zoom_in: bool) -> u32 {
	if set_map_zoom(cx, zoom_in) {
		ConsoleRender::update_states(cx);
	}
	0
}

// Like scrolling, the phone needs to place its crop before drawing.
pub(crate) fn set_map_zoom(cx: &mut UiCx<'_>, zoom_in: bool) -> bool {
	if !can_pan_map(cx) {
		return false;
	}
	let screen = cx.ui.console.id;
	let idle_animator = {
		let console = cx.ui.windows.part::<Console>(screen);
		console.render.moving_count <= 0 && console.render.animating == 0
	};
	if !idle_animator || cx.gs.scenario.map_zoomed == u8::from(!zoom_in) {
		return false;
	}
	Console::toggle_zoom(cx, screen);
	true
}

pub fn middle_down(cx: &mut UiCx<'_>, x: i32, y: i32) -> u32 {
	let (mut wx, mut wy) = (x, y);
	let window = window_at_pointer(cx, &mut wx, &mut wy);
	if window == Some(cx.ui.console.id)
		&& cx.ui.window_system.mouse_nonclient == 0
		&& can_pan_map(cx)
	{
		cx.ui.map_pan_drag = Some((x, y));
	}
	0
}

pub fn middle_up(cx: &mut UiCx<'_>) -> u32 {
	cx.ui.map_pan_drag = None;
	0
}

/// wheel(delta, x, y): the cursor of the window under the pointer, and the
/// wheel to it where the pointer is not on its frame.
pub fn wheel(cx: &mut UiCx<'_>, delta: i32, mut x: i32, mut y: i32) -> u32 {
	let window = window_at_pointer(cx, &mut x, &mut y);
	window_cursor_update(cx, window, true, -1, -1);
	let Some(window) = window else {
		return 0;
	};
	if cx.ui.window_system.mouse_nonclient != 0 {
		return 0;
	}
	dispatch::on_mouse_wheel(cx, window, delta, x, y)
}

/// A drag continues, otherwise the old window sees the pointer leave and
/// the new window sees its new coordinates.
pub fn mouse_move(cx: &mut UiCx<'_>, original_x: i32, original_y: i32) -> u32 {
	if let Some((last_x, last_y)) = cx.ui.map_pan_drag {
		if can_pan_map(cx) {
			cx.ui.map_pan_drag = Some((original_x, original_y));
			return map_pan(cx, last_x - original_x, last_y - original_y);
		}
		cx.ui.map_pan_drag = None;
	}
	if let Some(dragged) = cx.ui.window_system.tracking_window {
		return Window::drag(cx, dragged, original_x, original_y);
	}
	let (mut x, mut y) = (original_x, original_y);
	let window = window_at_pointer(cx, &mut x, &mut y);
	window_cursor_update(cx, window, true, -1, -1);
	let Some(window) = window else {
		return 0;
	};
	if let Some(last) = cx.ui.window_system.last_mouse_move
		&& window != last
	{
		let holder = cx.ui.window_system.mouse_capture;
		if holder.is_none() || holder == Some(last) {
			dispatch::on_mouse_leave(cx, last, x, y);
			let moved_over = cx.ui.window_system.last_mouse_move;
			spot_hide_tip(cx, moved_over.expect("the window left"));
		}
	}
	cx.ui.window_system.last_mouse_move = Some(window);
	let in_frame = cx.ui.window_system.mouse_nonclient;
	dispatch::on_mouse_move_with_flags(cx, window, x, y, in_frame)
}

/// A caption or edge hit starts a drag; other presses go to the window.
pub fn left_down(cx: &mut UiCx<'_>, twice: u32, mut x: i32, mut y: i32) -> u32 {
	if let Some(window) = window_at_pointer(cx, &mut x, &mut y) {
		let host = Some(window) == cx.ui.main_window;
		let on_frame = cx.ui.window_system.mouse_nonclient != 0;
		if !(host && on_frame) {
			if (on_frame || cx.ui.windows.window(window).flags & 0x4000000 != 0) && x >= 0 && y >= 0
			{
				let hit = dispatch::on_nc_hit_test(cx, window, x, y);
				if hit != 0 {
					Window::register_window(cx, window);
					if hit == 2 || (hit > 9 && hit <= 17) {
						let state = &mut cx.ui.window_system;
						state.tracking_type = hit as u32;
						state.tracking_window = Some(window);
						state.tracking_x = x;
						state.tracking_y = y;
						return 0;
					}
				}
			}
			let in_frame = cx.ui.window_system.mouse_nonclient;
			dispatch::on_left_button_down(cx, window, twice, x, y, in_frame);
		}
	}
	press_hooks(cx)
}

pub fn left_up(cx: &mut UiCx<'_>, mut x: i32, mut y: i32) -> u32 {
	cx.ui.window_system.tracking_window = None;
	match window_at_pointer(cx, &mut x, &mut y) {
		Some(window) => {
			let in_frame = cx.ui.window_system.mouse_nonclient;
			dispatch::on_left_button_up(cx, window, x, y, in_frame)
		}
		None => 0,
	}
}

pub fn right_down(cx: &mut UiCx<'_>, twice: u32, mut x: i32, mut y: i32) -> u32 {
	if let Some(window) = window_at_pointer(cx, &mut x, &mut y) {
		let in_frame = cx.ui.window_system.mouse_nonclient;
		dispatch::on_right_button_down(cx, window, twice, x, y, in_frame);
	}
	press_hooks(cx)
}

pub fn right_up(cx: &mut UiCx<'_>, mut x: i32, mut y: i32) -> u32 {
	cx.ui.window_system.tracking_window = None;
	match window_at_pointer(cx, &mut x, &mut y) {
		Some(window) => {
			let in_frame = cx.ui.window_system.mouse_nonclient;
			dispatch::on_right_button_up(cx, window, x, y, in_frame)
		}
		None => 0,
	}
}

/// size(cx, cy): the screen object's resize, where there is one.
pub fn set_size(cx: &mut UiCx<'_>, width: i32, height: i32) {
	if let Some(screen) = cx.ui.main_window {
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
		dispatch::on_key(cx, window, key, down);
	}
	press_hooks(cx)
}

/// char(ch): to the window that takes input.
pub fn character(cx: &mut UiCx<'_>, character: u32) -> u32 {
	match engine_input_target(cx) {
		Some(window) => dispatch::on_char(cx, window, character),
		None => 0,
	}
}

/// The mouse clip follows activation while a window holds capture.
pub fn activate(cx: &mut UiCx<'_>, active: u32) -> u32 {
	let captured = cx.ui.mouse_confines_window;
	if active == 0 {
		cx.ui.map_pan_drag = None;
		cx.ui.window_system.internal_capture = None;
		cx.ui.window_system.nc_internal_capture = None;
		return match captured {
			Some(_) => u32::from(input::confine_cursor(false)),
			None => 0,
		};
	}
	match captured {
		Some(captured) => {
			let mut bounds = cx.ui.mouse_confines_rect;
			let result = Window::set_mouse_confines(cx, captured, Some(&mut bounds));
			cx.ui.mouse_confines_rect = bounds;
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
fn stop_timer(cx: &mut UiCx<'_>, at: TimerAt, graphics: Option<JglSystemRef>) {
	let mut held = HeldFlushes::default();
	let timer = at.timer_mut(cx).expect("the timer just found");
	timer.stop(graphics, &mut held);
	for graphics in held.0 {
		cx.flush_timer_messages(graphics);
	}
}

/// The flushes of a timer's stop, held back until the stop is done.
#[derive(Default)]
struct HeldFlushes(Vec<Option<JglSystemRef>>);

impl TimerSink for HeldFlushes {
	fn flush_timer_messages(&mut self, graphics: Option<JglSystemRef>) {
		self.0.push(graphics);
	}
}
