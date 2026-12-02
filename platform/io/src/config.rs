use std::ffi::OsString;
use std::fs::{self, File, OpenOptions};
use std::io::{self, BufRead, BufReader, Write};
use std::path::{Path, PathBuf};
use std::sync::{LazyLock, Mutex};

use civ3_core::log::{Level, log};

use crate::ini::{self, section_of, trim};
use crate::path::{host_bytes, host_path};

#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub enum Backend {
	#[default]
	Auto,
	Gpu,
	Renderer,
}

#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub enum PresentMode {
	#[default]
	Auto,
	Vsync,
	Mailbox,
	Immediate,
}

const BACKENDS: [(&str, Backend); 3] = [
	("auto", Backend::Auto),
	("gpu", Backend::Gpu),
	("renderer", Backend::Renderer),
];
const PRESENT_MODES: [(&str, PresentMode); 4] = [
	("auto", PresentMode::Auto),
	("vsync", PresentMode::Vsync),
	("mailbox", PresentMode::Mailbox),
	("immediate", PresentMode::Immediate),
];

#[derive(Debug, PartialEq)]
pub struct Config {
	pub skip_intro: bool,
	pub fullscreen: bool,
	pub high_dpi: bool,
	pub game_width: i32,
	pub game_height: i32,
	pub scale: f64,
	pub keep_aspect: bool,
	pub integer_scale: bool,
	pub backend: Backend,
	pub gpu_driver: Vec<u8>,
	pub present_mode: PresentMode,
	pub frames_in_flight: i32,
	pub allow_uncompared_builds: bool,
	pub update_rate: i32,
	pub window_width: i32,
	pub window_height: i32,
}

impl Default for Config {
	fn default() -> Self {
		Self {
			skip_intro: false,
			fullscreen: false,
			high_dpi: true,
			game_width: 0,
			game_height: 0,
			scale: 0.0,
			keep_aspect: true,
			integer_scale: false,
			backend: Backend::Auto,
			gpu_driver: Vec::new(),
			present_mode: PresentMode::Auto,
			frames_in_flight: 3,
			allow_uncompared_builds: false,
			update_rate: 60,
			window_width: 0,
			window_height: 0,
		}
	}
}

// The settings file has historically written Scale with printf("%g").
fn scale_text(scale: f64) -> String {
	let scientific = format!("{scale:.5e}");
	let Some((mantissa, exponent)) = scientific.split_once('e') else {
		return scientific.to_ascii_lowercase();
	};
	let power: i32 = exponent.parse().unwrap();
	let trimmed = |value: &str| value.trim_end_matches('0').trim_end_matches('.').to_owned();
	if !(-4..6).contains(&power) {
		format!("{}e{power:+03}", trimmed(mantissa))
	} else {
		let decimals = (5 - power) as usize;
		let fixed = format!("{scale:.decimals$}");
		if decimals == 0 {
			fixed
		} else {
			trimmed(&fixed)
		}
	}
}

pub fn settings_text(c: &Config) -> Vec<u8> {
	let Config {
		skip_intro,
		fullscreen,
		high_dpi,
		game_width,
		game_height,
		scale,
		keep_aspect,
		integer_scale,
		backend,
		gpu_driver,
		present_mode,
		frames_in_flight,
		allow_uncompared_builds,
		update_rate,
		window_width,
		window_height,
	} = c;
	let skip_intro = u8::from(*skip_intro);
	let fullscreen = u8::from(*fullscreen);
	let high_dpi = u8::from(*high_dpi);
	let keep_aspect = u8::from(*keep_aspect);
	let integer_scale = u8::from(*integer_scale);
	let allow_uncompared_builds = u8::from(*allow_uncompared_builds);
	let scale = scale_text(*scale);
	let backend = BACKENDS
		.iter()
		.find(|(_, value)| value == backend)
		.unwrap()
		.0;
	let present_mode = PRESENT_MODES
		.iter()
		.find(|(_, value)| value == present_mode)
		.unwrap()
		.0;
	let mut text = format!(
		"; Civilization III remaster settings. These change only the platform layer
; (display, input, network); the game itself is untouched. The game rewrites
; this file to keep the window's size, so comments added here are not kept.

[General]
; Skip the intro movie on startup.
SkipIntro={skip_intro}

[Display]
; Borderless fullscreen on the current desktop (Alt+Enter toggles).
Fullscreen={fullscreen}
; Draw at the display's full pixel density on HiDPI (scaled) desktops. 0 lets
; the desktop upscale the window instead.
HighDPI={high_dpi}
; Resolution the game renders at, at least 1024x768, an odd width rounded
; down to even. 0 = window size in pixels divided by Scale, which follows the
; window as it is resized (taken at the main menu or on the map; other screens
; keep the old size until then). Both set: fixed.
GameWidth={game_width}
GameHeight={game_height}
; Scale factor for HiDPI displays (0 = follow the desktop setting).
Scale={scale}
; Scale by whole multiples only (when the window is large enough).
IntegerScale={integer_scale}
KeepAspect={keep_aspect}

[Presentation]
; At most one frame is presented per display refresh, and the game never
; waits for vblank.
; auto (SDL_GPU, falling back to SDL_Renderer), gpu, renderer
Backend={backend}
; SDL_GPU driver: vulkan, metal, direct3d12 (empty = the platform default).
GpuDriver="
	)
	.into_bytes();
	text.extend_from_slice(gpu_driver);
	text.extend_from_slice(
		format!(
			"
; auto: mailbox where available (tear-free, does not hold frames back), else
; FIFO. vsync (FIFO) can stall the game when the desktop shows frames more
; slowly than the refresh rate. immediate can tear.
; auto, vsync, mailbox, immediate
PresentMode={present_mode}
; Frames the GPU may queue (1-3).
FramesInFlight={frames_in_flight}

[Network]
; Play LAN and Direct IP games with builds made where their source code could
; not be identified (without bash or git), which can't be told apart from
; other builds. Both players must allow it.
AllowUncomparedBuilds={allow_uncompared_builds}

[Debug]
; Full-window updates per second the game may draw (60-120). Some of its
; animations stop after a fixed number of updates, so they need this limit.
UpdateRate={update_rate}

[Window]
; Kept by the game: the window's size when it last closed, in desktop units
; (logical pixels on a scaled desktop). 0 = fit to the desktop.
Width={window_width}
Height={window_height}
"
		)
		.as_bytes(),
	);
	text
}

#[derive(Debug, Default)]
struct Parsed {
	found: bool,
	errors: Vec<String>,
	retired: bool,
}

fn boolean(out: &mut bool, value: &[u8]) -> Result<(), String> {
	*out = match value {
		b"1" | b"true" | b"yes" | b"on" => true,
		b"0" | b"false" | b"no" | b"off" => false,
		_ => return Err("must be 0 or 1".into()),
	};
	Ok(())
}

fn integer(out: &mut i32, value: &[u8], low: i32, high: i32) -> Result<(), String> {
	let parsed = std::str::from_utf8(value)
		.ok()
		.filter(|v| !v.starts_with('+'))
		.and_then(|v| v.parse().ok());
	*out = parsed
		.filter(|x| (low..=high).contains(x))
		.ok_or_else(|| format!("must be a whole number from {low} to {high}"))?;
	Ok(())
}

fn scale(out: &mut f64, value: &[u8]) -> Result<(), String> {
	// strtod stops at NUL and accepts leading vertical-tab and form-feed,
	// in addition to the whitespace already removed by the INI parser.
	let value = value.split(|&b| b == 0).next().unwrap();
	let value = std::str::from_utf8(value)
		.ok()
		.map(|s| s.trim_start_matches([' ', '\t', '\n', '\r', '\x0b', '\x0c']));
	let parsed = value.and_then(|v| {
		v.parse::<f64>().ok().or_else(|| {
			v.parse::<hexponent::FloatLiteral>()
				.ok()
				.map(|f| f.convert::<f64>().inner())
		})
	});
	*out = parsed
		.filter(|x| (0.0..=8.0).contains(x))
		.ok_or("must be a number from 0 to 8")?;
	Ok(())
}

fn choice<T: Copy>(out: &mut T, value: &[u8], choices: &[(&str, T)]) -> Result<(), String> {
	let (_, matched) = choices
		.iter()
		.find(|(name, _)| name.as_bytes() == value)
		.ok_or_else(|| {
			let names = choices
				.iter()
				.map(|(name, _)| *name)
				.collect::<Vec<_>>()
				.join(", ");
			format!("must be one of: {names}")
		})?;
	*out = *matched;
	Ok(())
}

fn parse_settings(path: &Path, config: &mut Config) -> Parsed {
	let Ok(file) = File::open(path) else {
		return Parsed::default();
	};
	let mut parsed = Parsed {
		found: true,
		..Parsed::default()
	};
	let mut section = Vec::new();
	let mut general_skip_intro = false;
	for (index, line) in BufReader::new(file)
		.split(b'\n')
		.map_while(Result::ok)
		.enumerate()
	{
		// The Windows host opened the remaster settings in CRT text mode.
		let eof = if cfg!(windows) {
			line.iter().position(|&b| b == 0x1a)
		} else {
			None
		};
		let line = trim(&line[..eof.unwrap_or(line.len())]);
		let problem = if line.is_empty() || matches!(line[0], b';' | b'#') {
			None
		} else if let Some(name) = section_of(line) {
			section = name.to_ascii_lowercase();
			(!matches!(
				section.as_slice(),
				b"general"
					| b"display" | b"presentation"
					| b"audio" | b"network"
					| b"debug" | b"window"
			))
			.then(|| format!("unknown section [{}]", String::from_utf8_lossy(&section)))
		} else if let Some(equal) = line.iter().position(|&b| b == b'=') {
			let key = trim(&line[..equal]).to_ascii_lowercase();
			let value = trim(&line[equal + 1..]).to_ascii_lowercase();
			let status = match (section.as_slice(), key.as_slice()) {
				(b"general", b"skipintro") => {
					general_skip_intro = true;
					boolean(&mut config.skip_intro, &value)
				}
				(b"display", b"fullscreen") => boolean(&mut config.fullscreen, &value),
				(b"display", b"gamewidth") => integer(&mut config.game_width, &value, 0, 8192),
				(b"display", b"gameheight") => integer(&mut config.game_height, &value, 0, 8192),
				(b"display", b"scale") => scale(&mut config.scale, &value),
				(b"display", b"highdpi") => boolean(&mut config.high_dpi, &value),
				(b"display", b"keepaspect") => boolean(&mut config.keep_aspect, &value),
				(b"display", b"integerscale") => boolean(&mut config.integer_scale, &value),
				(b"display", b"windowwidth") | (b"display", b"windowheight") => {
					parsed.retired = true;
					let out = if key == b"windowwidth" {
						&mut config.window_width
					} else {
						&mut config.window_height
					};
					integer(out, &value, 0, 16384)
				}
				(b"presentation", b"gpudriver") => {
					config.gpu_driver = value;
					Ok(())
				}
				(b"presentation", b"framesinflight") => {
					integer(&mut config.frames_in_flight, &value, 1, 3)
				}
				(b"presentation", b"backend") => choice(&mut config.backend, &value, &BACKENDS),
				(b"presentation", b"presentmode") => {
					choice(&mut config.present_mode, &value, &PRESENT_MODES)
				}
				(b"network", b"allowuncomparedbuilds") => {
					boolean(&mut config.allow_uncompared_builds, &value)
				}
				(b"debug", b"skipintro") => {
					parsed.retired = true;
					let mut previous = config.skip_intro;
					let result = boolean(&mut previous, &value);
					if !general_skip_intro {
						config.skip_intro = previous;
					}
					result
				}
				(b"debug", b"updaterate") => integer(&mut config.update_rate, &value, 60, 120),
				(b"window", b"width") => integer(&mut config.window_width, &value, 0, 16384),
				(b"window", b"height") => integer(&mut config.window_height, &value, 0, 16384),
				(b"display", b"filter" | b"forcekeepres")
				| (b"presentation", b"vsync" | b"fpscap")
				| (b"audio", b"mastervolume") => {
					parsed.retired = true;
					Ok(())
				}
				_ => {
					let section = match section.as_slice() {
						b"general" => Some("General"),
						b"display" => Some("Display"),
						b"presentation" => Some("Presentation"),
						b"audio" => Some("Audio"),
						b"network" => Some("Network"),
						b"debug" => Some("Debug"),
						b"window" => Some("Window"),
						_ => None,
					};
					if let Some(section) = section {
						parsed.errors.push(format!(
							"{}:{}: unknown setting {} in [{section}]",
							path.display(),
							index + 1,
							String::from_utf8_lossy(&key)
						));
					}
					Ok(())
				}
			};
			if section.is_empty() {
				Some(String::from("setting outside a section"))
			} else {
				status
					.err()
					.map(|error| format!("{} {error}", String::from_utf8_lossy(&key)))
			}
		} else {
			Some(String::from("expected key=value"))
		};
		if let Some(problem) = problem {
			parsed
				.errors
				.push(format!("{}:{}: {problem}", path.display(), index + 1));
		}
		if eof.is_some() {
			break;
		}
	}
	parsed
}

fn write_settings(path: &Path, config: &Config) -> io::Result<()> {
	let (tmp, mut file) = loop {
		let suffix = getrandom::u32().map_err(|error| io::Error::other(error.to_string()))?;
		let mut tmp = OsString::from(path);
		tmp.push(format!(".{suffix:08x}.tmp"));
		match OpenOptions::new().write(true).create_new(true).open(&tmp) {
			Ok(file) => break (PathBuf::from(tmp), file),
			Err(error) if error.kind() == io::ErrorKind::AlreadyExists => {}
			Err(error) => return Err(error),
		}
	};
	let result = file.write_all(&settings_text(config));
	drop(file);
	let result = result.and_then(|()| fs::rename(&tmp, path));
	if result.is_err() {
		let _ = fs::remove_file(tmp);
	}
	result
}

static SETTINGS_PATH: LazyLock<Mutex<PathBuf>> = LazyLock::new(Mutex::default);

pub fn game_chooses_display() -> bool {
	static GAME_DISPLAY: LazyLock<bool> = LazyLock::new(|| {
		std::env::var_os("CIV3R_GAME_DISPLAY")
			.is_some_and(|value| !value.is_empty() && value != "0")
	});
	*GAME_DISPLAY
}

fn answer_game_settings(game_chooses_display: bool) {
	if !game_chooses_display {
		for (key, value) in [
			(b"KeepRes".as_slice(), b"1"),
			(b"Video Mode", b"0"),
			(b"Refresh", b"0"),
		] {
			ini::answer(b"Conquests", key, value);
		}
	}
}

pub fn load(path: PathBuf, config: &mut Config) -> bool {
	let mut saved_path = SETTINGS_PATH.lock().unwrap();
	let parsed = parse_settings(&path, config);
	if !parsed.errors.is_empty() {
		for error in parsed.errors {
			eprintln!("{error}");
		}
		eprintln!(
			"Fix these settings in {} (or delete the file to get the defaults).",
			path.display()
		);
		return false;
	}
	if !parsed.found {
		if write_settings(&path, config).is_ok() {
			log(
				Level::Info,
				format_args!("wrote default settings to {}", path.display()),
			);
		} else {
			log(
				Level::Warn,
				format_args!(
					"cannot write default settings to {}; using the defaults",
					path.display()
				),
			);
		}
	} else {
		log(
			Level::Info,
			format_args!("loaded settings from {}", path.display()),
		);
		if parsed.retired {
			if write_settings(&path, config).is_ok() {
				log(
					Level::Info,
					format_args!(
						"removed settings the remaster no longer has from {}",
						path.display()
					),
				);
			} else {
				log(
					Level::Warn,
					format_args!(
						"cannot rewrite {} without the settings the remaster no longer has",
						path.display()
					),
				);
			}
		}
	}
	*saved_path = path;
	answer_game_settings(game_chooses_display());
	true
}

pub fn save_remaster_settings(fullscreen: bool, scale: f64, skip_intro: bool) -> bool {
	let path = SETTINGS_PATH.lock().unwrap();
	if path.as_os_str().is_empty() {
		return false;
	}
	let mut config = Config::default();
	// The file may have been edited by hand since the game started.
	let parsed = parse_settings(&path, &mut config);
	if let Some(error) = parsed.errors.first() {
		log(
			Level::Warn,
			format_args!("not saving remaster settings: {error}"),
		);
		return false;
	}
	config.fullscreen = fullscreen;
	config.scale = scale;
	config.skip_intro = skip_intro;
	if write_settings(&path, &config).is_err() {
		log(
			Level::Warn,
			format_args!("cannot save remaster settings to {}", path.display()),
		);
		return false;
	}
	true
}

pub fn save_window_size(width: i32, height: i32) -> bool {
	let path = SETTINGS_PATH.lock().unwrap();
	if path.as_os_str().is_empty() {
		return false;
	}
	let mut config = Config::default();
	let parsed = parse_settings(&path, &mut config);
	if let Some(error) = parsed.errors.first() {
		log(
			Level::Warn,
			format_args!("not keeping the window's size: {error}"),
		);
		return false;
	}
	config.window_width = width;
	config.window_height = height;
	if write_settings(&path, &config).is_err() {
		log(
			Level::Warn,
			format_args!("cannot keep the window's size in {}", path.display()),
		);
		return false;
	}
	true
}

pub fn move_path(from: &[u8], to: &[u8]) {
	let mut path = SETTINGS_PATH.lock().unwrap();
	let prefix = if from.ends_with(b"/") {
		from.to_vec()
	} else {
		[from, b"/"].concat()
	};
	if let Some(relative) = host_bytes(path.as_os_str()).strip_prefix(prefix.as_slice()) {
		let separator = if to.ends_with(b"/") {
			b"".as_slice()
		} else {
			b"/"
		};
		*path = host_path(&[to, separator, relative].concat());
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn migrates_and_keeps_settings_round_trippable() {
		let root = tempfile::tempdir().unwrap();
		let path = root.path().join("settings.ini");
		fs::write(&path, b"[display]\nWindowWidth=1280\nWindowHeight=800\nScale=0x1.8P0\nFilter=old\nForceKeepRes=1\n[presentation]\nVSync=0\nFpsCap=30\nBackend=GPU\nPresentMode=Mailbox\n[Audio]\nMasterVolume=50\n[Debug]\nSkipIntro=on\n[General]\nSkipIntro=no\n[Debug]\nSkipIntro=1\n").unwrap();
		let mut config = Config::default();
		let parsed = parse_settings(&path, &mut config);
		assert!(parsed.found && parsed.retired);
		assert_eq!(parsed.errors, Vec::<String>::new());
		assert_eq!((config.window_width, config.window_height), (1280, 800));
		assert_eq!(config.scale, 1.5);
		assert_eq!(config.backend, Backend::Gpu);
		assert_eq!(config.present_mode, PresentMode::Mailbox);
		assert!(!config.skip_intro);
		write_settings(&path, &config).unwrap();
		let mut reread = Config::default();
		let parsed = parse_settings(&path, &mut reread);
		assert!(parsed.found && !parsed.retired && parsed.errors.is_empty());
		assert_eq!(config, reread);
		assert_eq!(root.path().read_dir().unwrap().count(), 1);
	}

	#[test]
	fn diagnostics_use_original_line_numbers_and_validation() {
		let root = tempfile::tempdir().unwrap();
		let path = root.path().join("settings.ini");
		fs::write(&path, b"# note\r\nx=1\n[Other]\nsetting=4\n[Display]\nFullscreen=maybe\nGameWidth=+6\nScale=NaN\n[Presentation]\nBackend=another\nmissing\nWrong=1\n").unwrap();
		let parsed = parse_settings(&path, &mut Config::default());
		let expected = [
			"2: setting outside a section",
			"3: unknown section [other]",
			"6: fullscreen must be 0 or 1",
			"7: gamewidth must be a whole number from 0 to 8192",
			"8: scale must be a number from 0 to 8",
			"10: backend must be one of: auto, gpu, renderer",
			"11: expected key=value",
			"12: unknown setting wrong in [Presentation]",
		];
		assert_eq!(
			parsed.errors,
			expected.map(|message| format!("{}:{message}", path.display()))
		);
	}

	#[test]
	fn prints_scale_with_six_significant_digits() {
		for (value, text) in [
			(0.0, "0"),
			(-0.0, "-0"),
			(1.23456789, "1.23457"),
			(0.0001, "0.0001"),
			(0.00001, "1e-05"),
			(0.000099999999, "0.0001"),
		] {
			assert_eq!(scale_text(value), text);
		}
	}

	#[test]
	fn display_override_is_conditional() {
		answer_game_settings(true);
		assert_eq!(ini::get(b"missing.ini", b"Conquests", b"KeepRes"), None);
		answer_game_settings(false);
		assert_eq!(
			ini::get(b"missing.ini", b"Conquests", b"KeepRes"),
			Some(b"1".to_vec())
		);
		assert_eq!(
			ini::get(b"missing.ini", b"Conquests", b"Video Mode"),
			Some(b"0".to_vec())
		);
	}
}
