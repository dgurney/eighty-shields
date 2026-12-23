use std::ffi::{CStr, CString};
use std::time::Instant;

use egui::{
	Context, Event, ImeEvent, Key, Modifiers, MouseWheelUnit, Order, OutputCommand, PlatformOutput,
	PointerButton, Pos2, RawInput, Rect, ViewportId, pos2, vec2,
};
use sdl3_sys::everything::*;

use crate::input::{Capture, Kind, Routing};

#[derive(Clone, Copy)]
pub(crate) struct Viewport {
	pub pixels: [i32; 2],
	pixels_per_point: f32,
	points_per_window_unit: [f32; 2],
}

impl Viewport {
	fn new(window: *mut SDL_Window) -> Self {
		let mut pixels = [0; 2];
		let mut size = [0; 2];
		// The presenter owns the window for the life of this adapter.
		let scale = unsafe {
			SDL_GetWindowSize(window, &mut size[0], &mut size[1]);
			SDL_GetWindowSizeInPixels(window, &mut pixels[0], &mut pixels[1]);
			SDL_GetWindowDisplayScale(window)
				.max(SDL_GetWindowPixelDensity(window))
				.max(1.0)
		};
		// SDL events are already in window units. Retina usually has 2 drawable
		// pixels per unit, while Windows at 150% has one pixel per unit.
		let points_per_window_unit =
			std::array::from_fn(|i| pixels[i].max(1) as f32 / size[i].max(1) as f32 / scale);
		Self {
			pixels,
			pixels_per_point: scale,
			points_per_window_unit,
		}
	}

	pub fn to_points(self, x: f32, y: f32) -> Pos2 {
		pos2(
			x * self.points_per_window_unit[0],
			y * self.points_per_window_unit[1],
		)
	}
}

pub(crate) struct SdlInput {
	window: *mut SDL_Window,
	viewport: Viewport,
	start: Instant,
	events: Vec<Event>,
	routing: Routing,
	pointer: Option<Pos2>,
	held: [bool; 5],
	composing: bool,
}

pub(crate) struct Handled {
	pub take: bool,
	pub toggle: bool,
}

impl SdlInput {
	pub fn new(window: *mut SDL_Window) -> Self {
		Self {
			window,
			viewport: Viewport::new(window),
			start: Instant::now(),
			events: Vec::new(),
			routing: Routing::default(),
			pointer: None,
			held: [false; 5],
			composing: false,
		}
	}

	pub fn viewport(&self) -> Viewport {
		self.viewport
	}

	pub fn cursor_hidden(&self) -> bool {
		unsafe { !SDL_CursorVisible() }
	}

	pub fn begin_frame(&mut self) -> RawInput {
		self.viewport = Viewport::new(self.window);
		let [w, h] = self.viewport.pixels;
		let scale = self.viewport.pixels_per_point;
		let rect = Rect::from_min_size(Pos2::ZERO, vec2(w as f32 / scale, h as f32 / scale));
		let flags = unsafe { SDL_GetWindowFlags(self.window) };
		if self.pointer.is_none() && flags.0 & SDL_WINDOW_MOUSE_FOCUS.0 != 0 {
			let (mut x, mut y) = (0.0, 0.0);
			unsafe { SDL_GetMouseState(&mut x, &mut y) };
			self.motion(self.viewport.to_points(x, y));
		}
		self.events.push(Event::ModifiersChanged(modifiers(unsafe {
			SDL_GetModState()
		})));
		let mut input = RawInput {
			screen_rect: Some(rect),
			time: Some(self.start.elapsed().as_secs_f64()),
			focused: flags.0 & SDL_WINDOW_INPUT_FOCUS.0 != 0,
			events: std::mem::take(&mut self.events),
			..Default::default()
		};
		let root = input.viewports.get_mut(&ViewportId::ROOT).unwrap();
		root.native_pixels_per_point = Some(scale);
		root.inner_rect = Some(rect);
		root.focused = Some(input.focused);
		input
	}

	pub fn end_frame(&mut self, output: PlatformOutput) {
		for command in output.commands {
			if let OutputCommand::CopyText(text) = command
				&& let Ok(text) = CString::new(text)
			{
				unsafe { SDL_SetClipboardText(text.as_ptr()) };
			}
		}
		if let Some(ime) = output.ime {
			let [x, y] = self.viewport.points_per_window_unit;
			let rect = SDL_Rect {
				x: (ime.cursor_rect.min.x / x).round() as i32,
				y: (ime.cursor_rect.min.y / y).round() as i32,
				w: (ime.cursor_rect.width() / x).ceil() as i32,
				h: (ime.cursor_rect.height() / y).ceil() as i32,
			};
			unsafe {
				SDL_SetTextInputArea(self.window, &rect, 0);
				if !SDL_TextInputActive(self.window) {
					SDL_StartTextInput(self.window);
				}
			}
		} else {
			self.stop_text_input();
		}
	}

	fn stop_text_input(&mut self) {
		unsafe {
			if SDL_TextInputActive(self.window) {
				SDL_StopTextInput(self.window);
			}
		}
		self.composing = false;
	}

	pub fn close(&mut self, ctx: &Context) {
		self.events.clear();
		self.release_pointer();
		self.events.push(Event::WindowFocused(false));
		ctx.memory_mut(|mem| mem.stop_text_input());
		self.stop_text_input();
	}

	fn release_pointer(&mut self) {
		self.pointer = None;
		for (held, button) in self.held.iter_mut().zip(BUTTONS) {
			if std::mem::take(held) {
				// Cancel a captured press without clicking the widget under it.
				self.events.push(Event::PointerButton {
					pos: pos2(-100.0, -100.0),
					button,
					pressed: false,
					modifiers: Modifiers::NONE,
				});
			}
		}
		self.events.push(Event::PointerGone);
	}

	fn motion(&mut self, pos: Pos2) {
		self.pointer = Some(pos);
		self.events.push(Event::PointerMoved(pos));
	}

	pub fn handle(
		&mut self,
		event: &SDL_Event,
		script: u32,
		ctx: &Context,
		visible: bool,
		deterministic: bool,
	) -> Handled {
		let mut result = Handled {
			take: false,
			toggle: false,
		};
		// SDL's event type determines which member of the union is initialized.
		let ty = SDL_EventType(unsafe { event.r#type });
		let (kind, device, pos) = match ty {
			SDL_EVENT_KEY_DOWN | SDL_EVENT_KEY_UP => {
				let key = unsafe { &event.key };
				let pressed = ty == SDL_EVENT_KEY_DOWN;
				let toggle = key.scancode == SDL_SCANCODE_GRAVE
					|| (cfg!(target_os = "ios") && key.scancode == SDL_SCANCODE_NONUSBACKSLASH);
				if key.which.0 != script && toggle {
					return Handled {
						take: true,
						toggle: pressed && !key.repeat,
					};
				}
				(
					Kind::Key {
						code: key.scancode.0,
						pressed,
					},
					key.which.0,
					None,
				)
			}
			SDL_EVENT_TEXT_INPUT | SDL_EVENT_TEXT_EDITING => (Kind::Text, 0, None),
			SDL_EVENT_MOUSE_MOTION => {
				let motion = unsafe { &event.motion };
				(
					Kind::Motion,
					motion.which.0,
					Some(self.viewport.to_points(motion.x, motion.y)),
				)
			}
			SDL_EVENT_MOUSE_BUTTON_DOWN | SDL_EVENT_MOUSE_BUTTON_UP => {
				let button = unsafe { &event.button };
				(
					Kind::Button {
						button: button.button,
						pressed: ty == SDL_EVENT_MOUSE_BUTTON_DOWN,
					},
					button.which.0,
					Some(self.viewport.to_points(button.x, button.y)),
				)
			}
			SDL_EVENT_MOUSE_WHEEL => {
				let wheel = unsafe { &event.wheel };
				(
					Kind::Wheel,
					wheel.which.0,
					Some(self.viewport.to_points(wheel.mouse_x, wheel.mouse_y)),
				)
			}
			SDL_EVENT_WINDOW_FOCUS_GAINED => {
				if visible {
					self.events.push(Event::WindowFocused(true));
				}
				return result;
			}
			SDL_EVENT_WINDOW_FOCUS_LOST => {
				self.routing.lost_focus();
				if visible {
					self.events.push(Event::WindowFocused(false));
					self.release_pointer();
				}
				return result;
			}
			SDL_EVENT_WINDOW_MOUSE_LEAVE => {
				if visible && !self.held.iter().any(|&held| held) {
					self.pointer = None;
					self.events.push(Event::PointerGone);
				}
				return result;
			}
			_ => return result,
		};
		let scripted = device == script;
		let touch = device == SDL_TOUCH_MOUSEID.0;
		let capture = if visible && !scripted {
			let over_window = pos.is_some_and(|p| {
				ctx.layer_id_at(p)
					.is_some_and(|layer| layer.order != Order::Background)
			});
			let popup = egui::Popup::is_any_open(ctx);
			let hit = over_window || (popup && !touch);
			Capture {
				visible,
				deterministic,
				hit,
				mouse: hit || ctx.egui_is_using_pointer(),
				// A menu has no text focus, but Escape must dismiss it without
				// also reaching the game.
				keyboard: popup || ctx.egui_wants_keyboard_input(),
			}
		} else {
			Capture::default()
		};
		result.take = self.routing.route(kind, device, scripted, touch, &capture);
		if visible && !scripted {
			if matches!(kind, Kind::Button { pressed: true, .. }) && !capture.hit {
				ctx.memory_mut(|mem| mem.stop_text_input());
				egui::Popup::close_all(ctx);
			}
			self.feed(event, ty, kind, pos, result.take);
		}
		result
	}

	fn feed(
		&mut self,
		event: &SDL_Event,
		ty: SDL_EventType,
		kind: Kind,
		pos: Option<Pos2>,
		taken: bool,
	) {
		match kind {
			// A release can end a key the overlay previously handled. Only
			// captured presses may drive egui navigation.
			Kind::Key { pressed, .. } if taken || !pressed => {
				self.key(unsafe { &event.key }, pressed);
			}
			Kind::Key { .. } => {}
			Kind::Text if ty == SDL_EVENT_TEXT_EDITING => {
				let edit = unsafe { &event.edit };
				let text = sdl_text(edit.text);
				self.composing = !text.is_empty();
				let active_range_chars = (edit.start >= 0 && edit.length >= 0).then(|| {
					let start = edit.start as usize;
					start..start + edit.length as usize
				});
				self.events.push(Event::Ime(ImeEvent::Preedit {
					text,
					active_range_chars,
				}));
			}
			Kind::Text => {
				let text = sdl_text(unsafe { event.text.text });
				if std::mem::take(&mut self.composing) {
					self.events.push(Event::Ime(ImeEvent::Commit(text)));
				} else {
					self.events.push(Event::Text(text));
				}
			}
			Kind::Motion => self.motion(pos.unwrap()),
			Kind::Button { button, pressed } => {
				let pos = pos.unwrap();
				self.motion(pos);
				if let Some(button) = pointer_button(button) {
					let held = &mut self.held[button as usize];
					if (pressed && taken) || (!pressed && *held) {
						*held = pressed;
						self.events.push(Event::PointerButton {
							pos,
							button,
							pressed,
							modifiers: modifiers(unsafe { SDL_GetModState() }),
						});
					}
				}
			}
			Kind::Wheel if taken => {
				let wheel = unsafe { &event.wheel };
				self.motion(pos.unwrap());
				// SDL already applies the desktop's scrolling direction.
				self.events.push(Event::MouseWheel {
					unit: MouseWheelUnit::Line,
					phase: egui::TouchPhase::Move,
					source: egui::MouseWheelSource::Unknown,
					delta: vec2(-wheel.x, wheel.y),
					modifiers: modifiers(unsafe { SDL_GetModState() }),
				});
			}
			Kind::Wheel => {}
		}
	}

	fn key(&mut self, event: &SDL_KeyboardEvent, pressed: bool) {
		let mods = modifiers(event.r#mod);
		let physical_key =
			map_key(unsafe { SDL_GetKeyFromScancode(event.scancode, SDL_KMOD_NONE, false) });
		let Some(key) = map_key(event.key).or(physical_key) else {
			return;
		};
		if pressed && mods.command {
			match key {
				Key::C => {
					self.events.push(Event::Copy);
					return;
				}
				Key::X => {
					self.events.push(Event::Cut);
					return;
				}
				Key::V => {
					// SDL returns an allocated UTF-8 string.
					let data = unsafe { SDL_GetClipboardText() };
					if !data.is_null() {
						let text = sdl_text(data);
						unsafe { SDL_free(data.cast()) };
						self.events.push(Event::Paste(text.replace("\r\n", "\n")));
					}
					return;
				}
				_ => {}
			}
		}
		self.events.push(Event::Key {
			key,
			physical_key,
			pressed,
			repeat: event.repeat,
			modifiers: mods,
		});
	}
}

fn sdl_text(text: *const std::ffi::c_char) -> String {
	// SDL keyboard and clipboard events carry an optional NUL-terminated string.
	if text.is_null() {
		String::new()
	} else {
		unsafe { CStr::from_ptr(text) }
			.to_string_lossy()
			.into_owned()
	}
}

const BUTTONS: [PointerButton; 5] = [
	PointerButton::Primary,
	PointerButton::Secondary,
	PointerButton::Middle,
	PointerButton::Extra1,
	PointerButton::Extra2,
];

fn pointer_button(button: u8) -> Option<PointerButton> {
	match i32::from(button) {
		SDL_BUTTON_LEFT => Some(PointerButton::Primary),
		SDL_BUTTON_RIGHT => Some(PointerButton::Secondary),
		SDL_BUTTON_MIDDLE => Some(PointerButton::Middle),
		SDL_BUTTON_X1 => Some(PointerButton::Extra1),
		SDL_BUTTON_X2 => Some(PointerButton::Extra2),
		_ => None,
	}
}

fn modifiers(m: SDL_Keymod) -> Modifiers {
	let ctrl = m.0 & SDL_KMOD_CTRL.0 != 0;
	let mac_cmd = cfg!(target_vendor = "apple") && m.0 & SDL_KMOD_GUI.0 != 0;
	Modifiers {
		alt: m.0 & SDL_KMOD_ALT.0 != 0,
		ctrl,
		shift: m.0 & SDL_KMOD_SHIFT.0 != 0,
		mac_cmd,
		command: if cfg!(target_vendor = "apple") {
			mac_cmd
		} else {
			ctrl
		},
	}
}

fn map_key(key: SDL_Keycode) -> Option<Key> {
	Some(match key {
		SDLK_LEFT => Key::ArrowLeft,
		SDLK_RIGHT => Key::ArrowRight,
		SDLK_UP => Key::ArrowUp,
		SDLK_DOWN => Key::ArrowDown,
		SDLK_ESCAPE => Key::Escape,
		SDLK_TAB => Key::Tab,
		SDLK_BACKSPACE => Key::Backspace,
		SDLK_RETURN | SDLK_KP_ENTER => Key::Enter,
		SDLK_SPACE => Key::Space,
		SDLK_INSERT => Key::Insert,
		SDLK_DELETE => Key::Delete,
		SDLK_HOME => Key::Home,
		SDLK_END => Key::End,
		SDLK_PAGEUP => Key::PageUp,
		SDLK_PAGEDOWN => Key::PageDown,
		SDLK_F1 => Key::F1,
		SDLK_F2 => Key::F2,
		SDLK_F3 => Key::F3,
		SDLK_F4 => Key::F4,
		SDLK_F5 => Key::F5,
		SDLK_F6 => Key::F6,
		SDLK_F7 => Key::F7,
		SDLK_F8 => Key::F8,
		SDLK_F9 => Key::F9,
		SDLK_F10 => Key::F10,
		SDLK_F11 => Key::F11,
		SDLK_F12 => Key::F12,
		_ => return char::from_u32(key.0).and_then(|c| Key::from_name(c.encode_utf8(&mut [0; 4]))),
	})
}
