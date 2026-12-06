//! WinMain (0x0056bf90), which the C runtime's start-up calls, and what it
//! sets up before the game's run. The AI's flavours' preferences are the
//! rules' (`civ3_game::win_main::flavors`) and the units' art's tables,
//! lists and dimmed colour tables the engine's
//! (`civ3_engine::game::win_main::unit_art`), so that the rules' harness of
//! saves and the interface's tests make them as the start-up does.
//!
//! The single-instance lock, the screen's metrics, the clock and the
//! debugger's output go through the platform (`civ3_core`, `civ3_window`);
//! the C runtime's string functions on the command line are the host's.
//! The remaster starts the game with an empty command line, so the
//! switches below are never found. The original's buffers for a switch's
//! name and value (0x104 bytes each, on its stack) take any length here: a
//! longer one overruns the original's frame.
//!
//! The switches are "+host", "+connect <address>", "+name <name>", "+room
//! <room>" and "+type <number>", a network game's join, each value up to
//! the next '+' less the character before it (the space), its quotes at
//! either end taken off. Where a '+' follows a switch's name at once, the
//! value is the one before, as the original's strncpy of no bytes leaves
//! its buffer; it also writes a NUL below the buffer, into the rectangle of
//! the units' art, which it writes whole before it passes it on.

use civ3_base::crt::fileops::chmod;
use civ3_base::literals::Text;
use civ3_base::literals::source::{str_conquests_biq, str_no_sound, str_voice_quality};
use civ3_base::text::cstr;
use civ3_engine::game::win_main::unit_art;
use civ3_engine::regions::UiRect;
use civ3_game::game_start::save_version_reset;
use civ3_game::game_statics::command_line;
use civ3_game::image_strings::str_conquests_mb_name_text;
use civ3_game::interface::Interface;
use civ3_game::prefs;
use civ3_game::scenario::Scenario;
use civ3_game::source_literals::str_newline;
use civ3_game::win_main::{flavors, pref};
use civ3_jgl::graphsy::Graphsy;
use civ3_ui::engine::engine_start::{engine_shutdown, engine_start};
use civ3_ui::net::state::NetworkState;
use civ3_ui::state::UiCx;

civ3_base::string!(str_instance_mutex = b"smciv3PTW21030");
civ3_base::string!(str_jgl_dll = b"jgl.dll");
civ3_base::string!(str_keep_res = b"KeepRes");
civ3_base::string!(str_no_ai_patrol = b"NoAIPatrol");
civ3_base::string!(str_no_force_feedback = b"NoForceFeedback");
civ3_base::string!(str_quick_start = b"QuickStart");
civ3_base::string!(str_refresh = b"Refresh");
civ3_base::string!(str_video_mode = b"Video Mode");
civ3_base::string!(str_window_title = b"Sid Meier's Civilization III: Complete");
civ3_base::string!(str_yumbo = b"Yumbo");

/// The path of the scenario's text of messages that WinMain makes writable
/// (`image_strings::conquests_mb_path`): an original writable global that
/// only its initial value fills.
pub const conquests_mb_path: Text = str_conquests_mb_name_text;

/// The start's flags (jgl's window, the interface, the palettes, the
/// engine's state, the fonts, the file dialog's labels, the cursor's
/// metrics and the timers) and the window's icon.
const start_flags: u32 = 0x9a87;
const icon: u32 = 0x8b;

/// The bits of the screen's colours.
const depth_bits: i32 = 16;

/// atoi's: white space, a sign and decimal digits, wrapping.
fn decimal(s: &[u8]) -> i32 {
	let mut i = 0;
	while i < s.len() && (s[i] == b' ' || (b'\t'..=b'\r').contains(&s[i])) {
		i += 1;
	}
	let sign = s.get(i).copied().unwrap_or(0);
	if sign == b'-' || sign == b'+' {
		i += 1;
	}
	let mut total = 0u32;
	while i < s.len() && s[i].is_ascii_digit() {
		total = total * 10 + u32::from(s[i] - b'0');
		i += 1;
	}
	(if sign == b'-' { 0 - total } else { total }) as i32
}

/// strstr(text + from, "+"): the place of the next '+'.
fn next_plus(text: &[u8], from: usize) -> Option<usize> {
	text[from..]
		.iter()
		.position(|&byte| byte == b'+')
		.map(|at| from + at)
}

/// The switches of the command line (`text`, to its NUL), a network game's
/// join.
fn read_switches(net: &mut NetworkState, text: &[u8]) {
	let text = cstr::view(text);
	let mut value: Vec<u8> = Vec::new();
	let mut p = Some(0);
	while let Some(mut at) = p.filter(|&at| at < text.len()) {
		let Some(plus) = next_plus(text, at) else {
			break;
		};
		at = plus + 1;
		let start = at;
		while at < text.len() && text[at] != b' ' {
			at += 1;
		}
		let name = &text[start..at];
		if at < text.len() {
			at += 1;
		}
		match next_plus(text, at) {
			Some(next) => {
				let n = next - at;
				if n != 0 {
					value = text[at..at + n - 1].to_vec();
				}
				p = Some(at);
			}
			None => {
				value = text[at..].to_vec();
				p = None;
			}
		}
		// The quotes at its ends.
		let last = value.len().wrapping_sub(1);
		value = value
			.iter()
			.enumerate()
			.filter(|&(i, &byte)| (i != 0 && i != last) || byte != b'"')
			.map(|(_, &byte)| byte)
			.collect();
		match name {
			b"host" => {
				net.mp_join_pending = 1;
				net.mp_join_direct = 1;
			}
			b"connect" => {
				net.mp_join_pending = 1;
				net.mp_join_direct = 0;
				net.mp_join_connect.assign(&value);
			}
			b"name" => net.mp_join_name.assign(&value),
			b"room" => net.mp_join_address.assign(&value),
			b"type" => net.mp_join_type = decimal(&value),
			_ => {}
		}
	}
}

/// The display's modes that the preferences' Video Mode names, by the width
/// it is at least.
fn video_mode(mode: i32) -> (i32, i32) {
	if mode >= 1600 {
		(1600, 1200)
	} else if mode >= 1280 {
		(1280, 1024)
	} else if mode >= 1152 {
		(1152, 864)
	} else {
		(1024, 768)
	}
}

/// The screen's size within the bounds of a size the game draws.
fn bounded(v: i32, least: i32) -> i32 {
	if v < least {
		least
	} else if v > 0x2000 {
		0x2000
	} else {
		v
	}
}

/// WinMain (0x0056bf90): its arguments (the instance, the previous one,
/// the command line and the window's show state) are not read. 0.
pub fn win_main(cx: &mut UiCx<'_>) -> i32 {
	// The rectangle of the units' art, where the original's frame has it:
	// its one local whose address it passes on.
	let mut rect_storage = UiRect::default();
	// The original's named mutex, whose handle it keeps: here 1 while this
	// copy holds the lock. Another copy holding it ends this one. With an
	// overlay the lock is the overlay's.
	let overlay = if civ3_io::vfs::overlay_active() {
		civ3_io::vfs::overlay_dir()
	} else {
		Default::default()
	};
	let overlay = civ3_io::host_bytes(overlay.as_os_str());
	if !civ3_core::instance_lock::acquire(str_instance_mutex.get(), &overlay) {
		return 0;
	}
	cx.es.instance_mutex = 1;
	chmod(str_conquests_biq.get(), 0x100);
	chmod(conquests_mb_path.get(), 0x100);
	// The original calls Intel's sample CPU-info library here (0x0062ce00,
	// filling 0x00b42998) and ignores its result. The only reader of what
	// it finds is the FLC palette loader's choice of copy, which gives the
	// same palette either way (Flc::color), so the call is left out.
	read_switches(&mut cx.ui.net, &command_line());
	// The game's random numbers seeded with the time, and the C runtime's.
	cx.gs.game.random.state = civ3_core::timer::milliseconds();
	cx.es.rand.srand(civ3_core::timer::milliseconds());
	cx.ui.add_list_defaults_flags(4);
	let mode = pref(&mut cx.rules(), str_video_mode.get(), 0);
	let keep_res = pref(&mut cx.rules(), str_keep_res.get(), 0);
	let quick_start = pref(&mut cx.rules(), str_quick_start.get(), 0);
	let no_sound = pref(&mut cx.rules(), str_no_sound.get(), 0);
	let refresh = pref(&mut cx.rules(), str_refresh.get(), 0);
	// Yumbo's number, a debugging switch [guess].
	cx.es.yumbo = u8::from(pref(&mut cx.rules(), str_yumbo.get(), 0) == 0x38b);
	let no_force_feedback = pref(&mut cx.rules(), str_no_force_feedback.get(), 0);
	cx.gs.game.ai_patrol = u8::from(pref(&mut cx.rules(), str_no_ai_patrol.get(), 1) == 0);
	flavors::read_prefs(&mut cx.rules());
	civ3_engine::debug_trace::debug_trace();
	let voice_quality = pref(&mut cx.rules(), str_voice_quality.get(), 0);
	prefs::write_int(
		&mut cx.rules(),
		str_voice_quality.get(),
		voice_quality as u32,
		0,
	);
	let mut size = (1024, 768);
	if keep_res != 0 {
		if mode != 0 {
			size = video_mode(mode);
		} else {
			// The screen's size (GetSystemMetrics(0) and (1), 0x0056bf90).
			let screen = civ3_window::display::screen_size();
			size = (
				bounded(screen.width as i32, 1024),
				bounded(screen.height as i32, 768),
			);
		}
	}
	civ3_core::process::debug_output(str_newline.get());
	let failed = engine_start(
		cx,
		Some(str_jgl_dll.get()),
		str_window_title.get(),
		start_flags,
		icon,
	);
	let (w, h) = size;
	if failed == 0 {
		let graphics = cx
			.es
			.window_graphics()
			.expect("the engine's start made the graphics object");
		let mode_failed = if keep_res != 0 && mode != 0 {
			Graphsy::keep_mode(cx, graphics, w, h, depth_bits, 1)
		} else if refresh != 0 {
			Graphsy::set_mode_refresh(
				cx,
				graphics,
				w as u32,
				h as u32,
				depth_bits as u32,
				0,
				refresh as u32,
			)
		} else {
			Graphsy::set_mode(cx, graphics, w, h, depth_bits)
		};
		if mode_failed == 0 {
			cx.es.text_palette = Some(cx.es.static_palette);
			// Magenta, the colour key, RGB555's: the original asks jgl's
			// IsRGB565 (slot 0xb4), which answers 0
			// (civ3_jgl::graphsy::is_rgb565).
			cx.es.color_key = 0x8000_7c1f;
			if no_sound == 0 {
				let window = cx.es.jgl_state.graphsy_objects[graphics].window_handle();
				civ3_engine::audio::sound_open_device(cx.es, window, 2);
			}
			if no_force_feedback == 0 {
				let objects = &cx.es.jgl_state.graphsy_objects;
				let window = objects[graphics].window_handle();
				let instance = objects[graphics].instance_handle();
				civ3_engine::feedback::feedback_initialize(cx.es, instance, window);
			}
			Graphsy::start(cx);
			let rect = &mut rect_storage;
			rect.left = 0;
			rect.top = 0;
			rect.right = w;
			rect.bottom = h;
			unit_art::set_up(cx.es, rect);
			save_version_reset(cx.gs);
			Scenario::run(&mut cx.rules(), w, h, quick_start);
			civ3_engine::feedback::feedback_shutdown();
			civ3_engine::audio::sound_shutdown(cx.es);
			engine_shutdown(cx);
		}
	}
	if cx.es.instance_mutex != 0 {
		civ3_core::instance_lock::release();
	}
	0
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn decimal_reads_as_atoi() {
		assert_eq!(decimal(b"  -42x"), -42);
		assert_eq!(decimal(b"\t+7"), 7);
		assert_eq!(decimal(b"z1"), 0);
		assert_eq!(decimal(b"4294967297"), 1);
	}

	#[test]
	fn the_switches_of_a_join() {
		let mut net = NetworkState::new();
		read_switches(
			&mut net,
			b"civ3.exe +connect \"10.0.0.2\" +name Joe +type 3\0junk",
		);
		assert_eq!((net.mp_join_pending, net.mp_join_direct), (1, 0));
		assert_eq!(net.mp_join_connect.view(), b"10.0.0.2");
		assert_eq!(net.mp_join_name.view(), b"Joe");
		assert_eq!(net.mp_join_type, 3);
		// A '+' right after a name's space keeps the value before, and
		// +host is direct.
		let mut net = NetworkState::new();
		read_switches(&mut net, b"+room lobby +name +host");
		assert_eq!(net.mp_join_address.view(), b"lobby");
		assert_eq!(net.mp_join_name.view(), b"lobby");
		assert_eq!((net.mp_join_pending, net.mp_join_direct), (1, 1));
	}

	#[test]
	fn the_screen_sizes() {
		assert_eq!(video_mode(1700), (1600, 1200));
		assert_eq!(video_mode(1280), (1280, 1024));
		assert_eq!(video_mode(1200), (1152, 864));
		assert_eq!(video_mode(0), (1024, 768));
		assert_eq!(bounded(800, 1024), 1024);
		assert_eq!(bounded(0x3000, 768), 0x2000);
	}
}
