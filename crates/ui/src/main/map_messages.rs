//! The map's messages (MapMessage), a message's text read from the
//! script, shown above its tile for its time, its place on the screen,
//! its drawing, and the timer that ends its first second and then starts
//! its time again.

use civ3_base::FixedString;
use civ3_base::crt::scan;
use civ3_core::timer::milliseconds;
use civ3_engine::drawing::DrawingFont;
use civ3_engine::files::{text_open, text_read_line};
use civ3_engine::pcx::{Clip, SurfaceOwner};
use civ3_engine::regions::WindowId;
use civ3_engine::text::text_fields::script_keyword;
use civ3_engine::timer::{TimerCallback, Word};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::scenario::Scenario;

use crate::animator_state::{Animator, MapMessageAt};
use crate::engine::form::SurfaceAt;
use crate::engine::graphics::snippets::process_text_snippet;
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::window::event_sink::{self, TimerAt};
use crate::engine::window::message_pump::{game_prepare_screens, pump_discard_keys, pump_frame};
use crate::main::main_gui::clear_colour;
use crate::main_screen::{MainGui, MainScreen, MapMessage};
use crate::popup::game_popup_slots::script_line_condition;
use crate::state::UiCx;

/// The script's condition that gives a message its time, in seconds
/// (script_line_condition's 7, "#time").
const TIME_CONDITION: i32 = 7;
/// The timer's mode, and its first second and the rest of the time.
const TIMER_MODE: u32 = 5;
const FIRST_SECOND: u32 = 1000;
const REST: u32 = 4000;

/// A map message's word, which its timer's callbacks are given: its offset
/// in the main screen, as the original's is its address there.
fn message_word(index: usize) -> Word {
	Word::Integer(MainScreen::MAP_MESSAGES_OFFSET + index as u32 * MapMessage::SIZE)
}

/// The map message a timer's word names, or none for a null word.
fn word_message(word: Word) -> Option<usize> {
	match word {
		Word::Integer(at) if at >= MainScreen::MAP_MESSAGES_OFFSET => {
			Some(((at - MainScreen::MAP_MESSAGES_OFFSET) / MapMessage::SIZE) as usize)
		}
		_ => None,
	}
}

/// The place of a map message's timer, among the main screen's.
fn timer_at(screen: WindowId, index: usize) -> TimerAt {
	TimerAt::Window(
		screen,
		MainScreen::MAP_MESSAGES_OFFSET
			+ index as u32 * MapMessage::SIZE
			+ MapMessage::TIMER_OFFSET,
	)
}

fn message<'a>(cx: &'a UiCx<'_>, screen: WindowId, index: usize) -> &'a MapMessage {
	&cx.ui.windows.part::<MainScreen>(screen).map_messages[index]
}

fn message_mut<'a>(cx: &'a mut UiCx<'_>, screen: WindowId, index: usize) -> &'a mut MapMessage {
	&mut cx.ui.windows.part_mut::<MainScreen>(screen).map_messages[index]
}

/// The map message's timer set to `callback` of its word after `interval`.
fn set_timer(
	cx: &mut UiCx<'_>,
	screen: WindowId,
	index: usize,
	callback: TimerCallback,
	interval: u32,
) -> u32 {
	event_sink::set_timer(
		cx,
		timer_at(screen, index),
		callback,
		message_word(index),
		interval,
		TIMER_MODE,
	)
}

impl MapMessage {
	/// Made (0x004ee490): its vtable and its timer; not waiting, lowered or
	/// on the screen, no text, no font, its colours, flags and tile -1.
	pub fn construct(&mut self) {
		self.vtable = civ3_base::vtable!(MAP_MESSAGE_VTABLE);
		self.timer = civ3_engine::timer::EngineTimer::new();
		self.waiting = 0;
		self.lowered = 0;
		self.on_screen = 0;
		self.text.data_mut()[0] = 0;
		self.font = None;
		self.flags = 0xffff_ffff;
		self.back_color = -1;
		self.color = 0xffff_ffff;
		self.x = -1;
		self.y = -1;
	}

	/// Its show above (x, y) of the script's text under `key`, waiting out
	/// its first second where `wait` asks (0x004d7810): the main screen's
	/// message of `index`. The script's lines are read to the next key:
	/// a line of a condition gives "#time" its seconds (3 at first); the
	/// others are its text, one after another. Outside a network game the
	/// map is brought to the tile where it is off the screen, or drawn anew
	/// where it is on it and the turn does not wait for orders (where the
	/// original draws nothing); in one the text goes to the message log.
	/// Lowered half a tile off another shown message it would cover, and
	/// that one ended where it still covers it; then shown, its first
	/// second's timer set and, where it waits, the messages pumped until
	/// that second is over.
	pub fn show(
		cx: &mut UiCx<'_>,
		screen: WindowId,
		index: usize,
		x: i32,
		y: i32,
		key: &[u8],
		wait: bool,
	) {
		let mut duration: u32 = 3000;
		let wait = wait && !is_multiplayer(cx.gs);
		let m = message_mut(cx, screen, index);
		m.x = x;
		m.y = y;
		m.text.data_mut()[0] = 0;
		let script_file = cx.es.script_file.get();
		let path = Scenario::resolve(&mut cx.rules(), script_file, true).to_vec();
		if text_open(cx.es, Some(&path), Some(key)) {
			return;
		}
		while let Some(line) = text_read_line(cx.es).map(<[u8]>::to_vec) {
			cx.es.temp_str.data_mut()[0] = 0;
			let mut out = FixedString::<0x1000>::new();
			process_text_snippet(cx, &line, out.data_mut());
			cx.es.temp_str.assign(out.view());
			if cx.es.temp_str.data()[0] == b'#' {
				let mut text = cx.es.temp_str.data().to_vec();
				let mut cursor = 1usize;
				if script_keyword(cx.es, &mut text, &mut cursor) != -1 {
					continue;
				}
				let mut after = civ3_base::text::cstr::view(&text[cursor..]).to_vec();
				let condition = script_line_condition(&mut after);
				if condition == -1 {
					break;
				}
				if condition == TIME_CONDITION {
					// The "%d\n" at 0x00685f24 leaves the previous value
					// where the script has no number.
					let mut input = scan::Text::new(&after);
					let mut seconds = duration as i32;
					scan::decimal(&mut input, &mut seconds);
					duration = (seconds as u32).wrapping_mul(1000);
				}
			} else {
				// Its text past its field is cut, where the original runs
				// on into the message's time and the next message.
				let text = cx.es.temp_str.view().to_vec();
				message_mut(cx, screen, index).text.append_truncated(&text);
			}
		}
		let main = cx.ui.main_screen.id;
		let (x0, y0) = (message(cx, screen, index).x, message(cx, screen, index).y);
		if !is_multiplayer(cx.gs) {
			// The map brought to the tile where it is off the screen.
			let s = cx.ui.windows.part::<MainScreen>(main);
			if !s.tile_on_screen(cx.gs, x0, y0, 4, 6) {
				cx.ui.windows.part_mut::<MainScreen>(main).blink = 0;
				MainScreen::center_on(cx, main, x0, y0, 0, 0);
				game_prepare_screens(cx);
			} else if s.turn_waiting == 0 {
				// The animator draws no frame while the turn does not wait
				// for orders unless the map is to be drawn anew, which only
				// the move to the tile asks for. Without this, a message
				// over a tile on the screen is never drawn, and the screen
				// stays still while one message after another plays its
				// sound, for as long as the screen shows their tiles.
				cx.ui.animator_mut().map_redraw = 1;
			}
		} else {
			let text = message(cx, screen, index).text.view().to_vec();
			let gui = cx.ui.windows.part::<MainScreen>(main).main_gui.id;
			MainGui::log_add(cx, gui, &text, x, y);
		}
		// Lowered half a tile off another shown message it would cover, and
		// that one ended where it still covers it.
		let at = MapMessageAt(index as u32);
		let place = MapMessage::place(cx, at);
		let other = Animator::message_over(cx, &place);
		if let Some(other) = other {
			message_mut(cx, screen, index).lowered = 1;
			let place = MapMessage::place(cx, at);
			if Animator::message_over(cx, &place).is_some() && other != at {
				Animator::end_message(cx, other);
				message_mut(cx, screen, index).lowered = 0;
				MapMessage::place(cx, at);
			}
		}
		let m = message_mut(cx, screen, index);
		m.duration = duration;
		m.shown_at = milliseconds();
		m.shown = 1;
		Animator::add_message(cx, at);
		message_mut(cx, screen, index).waiting = 1;
		set_timer(
			cx,
			screen,
			index,
			TimerCallback::MapMessageFirstSecond,
			FIRST_SECOND,
		);
		if wait {
			while message(cx, screen, index).waiting != 0 {
				pump_discard_keys(cx);
				pump_frame(cx);
				// Inside a masked drain of the queue (the diplomacy screen's
				// pump_messages_idle, 0x0051b270) the timer's ticks are
				// dropped (WindowEventSink::on_timer), and nothing the loop
				// handles clears the mask, so the original waits forever.
				// End the first second here once its duration elapses, as
				// the timer tick would.
				if cx.ui.engine_pump_mask != 0
					&& milliseconds().wrapping_sub(message(cx, screen, index).shown_at)
						>= FIRST_SECOND
				{
					map_message_first_second(cx, message_word(index));
				}
			}
		}
	}

	/// Its drawing on `surface`, shaded from the screen's surface `screen`
	/// (0x004d7d40): its place filled with the surface's clear colour, the
	/// screen shaded into it by the explosion palette, and its text in its
	/// style and font.
	pub fn draw(
		cx: &mut UiCx<'_>,
		message_at: MapMessageAt,
		surface: SurfaceAt,
		screen: SurfaceAt,
	) {
		let main = cx.ui.main_screen.id;
		let index = message_at.0 as usize;
		let fill = clear_colour(cx, surface);
		let m = message(cx, main, index);
		let rect = Clip {
			left: m.rect[0],
			top: m.rect[1],
			right: m.rect[2],
			bottom: m.rect[3],
		};
		let (color, back_color, font) = (m.color, m.back_color, m.font);
		let text = m.text.view().to_vec();
		cx.with_surface(surface, |calls, s| {
			s.fill_rect(SurfaceOwner::es(calls), Some(&rect), fill);
		});
		let palette: Vec<u16> = cx.gs.scenario.explosion_palette.clone().unwrap_or_default();
		cx.with_surfaces(surface, screen, |calls, s, pattern| {
			s.fill_pattern(
				SurfaceOwner::es(calls),
				Some(&rect),
				Some(pattern),
				0x28,
				&palette,
			);
		});
		surface.get(cx).set_style0(color, back_color as u32, 2, 2);
		let mut place = rect;
		let length = text.len() as i32;
		civ3_engine::pcx::Surface::draw_text_rect_with_font(
			cx, surface, font, &text, &mut place, length,
		);
	}

	/// Its place on the screen, which it gives (0x004d7dc0): its text's
	/// width and its font's height above its tile, centred, half a tile
	/// lower where lowered; 0s and not on the screen where its tile is off
	/// it.
	pub fn place(cx: &mut UiCx<'_>, message_at: MapMessageAt) -> [i32; 4] {
		let main = cx.ui.main_screen.id;
		let index = message_at.0 as usize;
		let m = message(cx, main, index);
		let font = m
			.font
			.expect("a map message's font, which the turns' start sets");
		let text = m.text.view().to_vec();
		let (x, y) = (m.x, m.y);
		let width = DrawingFont::text_width(cx.es, font, &text) as i32 + 4;
		let f = &cx.es.fonts[font];
		let extra_height = f.extra_height;
		let height = if extra_height < 0 {
			f.line_height
		} else {
			f.baseline_height.wrapping_add(extra_height)
		};
		let s = cx.ui.windows.part::<MainScreen>(main);
		if !s.tile_on_screen(cx.gs, x, y, 0, 0) {
			let m = message_mut(cx, main, index);
			m.rect = [0; 4];
			m.on_screen = 0;
			return m.rect;
		}
		let (px, mut py) = MainScreen::tile_to_point(cx, main, x, y);
		// A tile is 0x80 by 0x40, half that zoomed out; a lowered message
		// is half a tile lower.
		let zoomed = cx.gs.scenario.map.zoomed(cx.gs);
		if message(cx, main, index).lowered != 0 {
			py = py.wrapping_add(if zoomed { 0x10 } else { 0x20 });
		}
		let tile_width = if zoomed { 0x40 } else { 0x80 };
		let m = message_mut(cx, main, index);
		m.on_screen = 1;
		let left = (tile_width >> 1) - width / 2 + px - 2;
		let top = py - height - 2;
		m.rect = [left, top, left + width, top + height];
		m.rect
	}
}

/// A map message's timer's callback at its first second's end (0x004ee500):
/// the first second over, the timer starts its time again in four.
pub fn map_message_first_second(cx: &mut UiCx<'_>, word: Word) -> u32 {
	let Some(index) = word_message(word) else {
		return 0;
	};
	let screen = cx.ui.main_screen.id;
	message_mut(cx, screen, index).waiting = 0;
	set_timer(
		cx,
		screen,
		index,
		TimerCallback::MapMessageTimeRestart,
		REST,
	)
}

/// A map message's timer's callback at the restart of its time
/// (0x004ee4e0): the timer reset, and its time started anew.
pub fn map_message_time_restart(cx: &mut UiCx<'_>, word: Word) -> u32 {
	let Some(index) = word_message(word) else {
		return 0;
	};
	let screen = cx.ui.main_screen.id;
	cx.engine(|calls, ui| {
		let graphics = SurfaceOwner::es(calls).jgl;
		ui.windows.part_mut::<MainScreen>(screen).map_messages[index]
			.timer
			.reset(graphics, calls);
	});
	let m = message_mut(cx, screen, index);
	m.shown_at = milliseconds();
	m.shown_at
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn words_name_their_messages() {
		assert_eq!(MainScreen::MAP_MESSAGES_OFFSET, 0x590);
		assert_eq!(MapMessage::SIZE, 0x170);
		for (k, offset) in [(0usize, 0x590), (1, 0x700), (17, 0x1e00), (49, 0x4c00)] {
			assert_eq!(message_word(k), Word::Integer(offset));
			assert_eq!(word_message(Word::Integer(offset)), Some(k));
			assert_eq!(word_message(message_word(k)), Some(k));
		}
		assert_eq!(word_message(Word::Integer(0)), None);
		assert_eq!(word_message(Word::Integer(0x58f)), None);
		assert_eq!(word_message(Word::Integer(0x701)), Some(1));
	}
}
