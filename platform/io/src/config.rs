//! The remaster's settings (civ3remaster.ini beside the executable, or with
//! the bundle's saves), which change only the platform (display, input,
//! network, the MCP server for agents) and the rates a person's new game
//! starts with, never the game's rules. The file also keeps the window's size
//! between runs.

use std::ffi::OsString;
use std::fs::{self, File, OpenOptions};
use std::io::{self, BufRead, BufReader, Write};
use std::path::{Path, PathBuf};
use std::sync::{LazyLock, Mutex, RwLock};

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

// The MCP server's port where the settings give none: on in the builds that
// have the server, so that an agent configured for this port (the
// repository's .mcp.json) finds a developer's game without setting it up,
// and off in the players' build, which has no server.
#[cfg(feature = "mcp")]
const DEFAULT_MCP_PORT: u16 = 7303;
#[cfg(not(feature = "mcp"))]
const DEFAULT_MCP_PORT: u16 = 0;

#[derive(Clone, Debug, PartialEq)]
pub struct Config {
	pub skip_intro: bool,
	// Percentages: multiples of 10 that together make at most 100.
	pub start_science: i32,
	pub start_luxury: i32,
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
	pub mcp_port: u16,
	pub window_width: i32,
	pub window_height: i32,
}

impl Default for Config {
	fn default() -> Self {
		Self {
			skip_intro: false,
			start_science: 50,
			start_luxury: 0,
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
			mcp_port: DEFAULT_MCP_PORT,
			window_width: 0,
			window_height: 0,
		}
	}
}

fn settings_text(c: &Config) -> Vec<u8> {
	let Config {
		skip_intro,
		start_science,
		start_luxury,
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
		mcp_port,
		window_width,
		window_height,
	} = c;
	let skip_intro = u8::from(*skip_intro);
	let fullscreen = u8::from(*fullscreen);
	let high_dpi = u8::from(*high_dpi);
	let keep_aspect = u8::from(*keep_aspect);
	let integer_scale = u8::from(*integer_scale);
	let allow_uncompared_builds = u8::from(*allow_uncompared_builds);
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
; (display, input, network) and the rates a new game starts with; the game's
; rules are untouched. The game rewrites this file to keep the window's size,
; so comments added here are not kept.

[General]
; Skip the intro movie on startup.
SkipIntro={skip_intro}

[NewGame]
; The science and luxury rates, in percent, that the player on this computer
; starts a new single-player or network game with (not a loaded one, nor a
; hotseat or play-by-email game, whose players share one computer or game),
; taxes taking the rest: 0 to 100 in steps of 10, together at most 100. The
; starting government's limit holds each rate; where taxes cannot take the
; rest within it, science and then luxury do, as at the start of a turn.
; Invalid values reset both to 50 and 0.
Science={start_science}
Luxuries={start_luxury}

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

[MCP]
; Serve agents the game's screen, state and input over the Model Context
; Protocol at http://127.0.0.1:<Port>/mcp (this computer only), where the
; build has the server (players' builds do not). 0 = off. Deterministic runs
; (CIV3R_DETERMINISTIC, tests') leave this out and serve only CIV3R_MCP's.
Port={mcp_port}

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
	// The starting rates were invalid, so both were reset to the defaults.
	rates_reset: bool,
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

fn port(out: &mut u16, value: &[u8]) -> Result<(), String> {
	let mut port = 0;
	integer(&mut port, value, 0, i32::from(u16::MAX))?;
	*out = port as u16;
	Ok(())
}

fn scale(out: &mut f64, value: &[u8]) -> Result<(), String> {
	let parsed = std::str::from_utf8(value)
		.ok()
		.and_then(|v| v.parse::<f64>().ok());
	*out = parsed
		.filter(|x| (0.0..=8.0).contains(x))
		.ok_or("must be a number from 0 to 8")?;
	Ok(())
}

// A starting rate taken where `value` is one: whether it is. Invalid rates
// are no error, but reset both.
fn start_rate(out: &mut i32, value: &[u8]) -> bool {
	let mut rate = 0;
	let valid = integer(&mut rate, value, 0, 100).is_ok() && rate % 10 == 0;
	if valid {
		*out = rate;
	}
	valid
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
	let mut invalid_rates = false;
	for (index, line) in BufReader::new(file)
		.split(b'\n')
		.map_while(Result::ok)
		.enumerate()
	{
		let line = trim(&line);
		let problem = if line.is_empty() || matches!(line[0], b';' | b'#') {
			None
		} else if let Some(name) = section_of(line) {
			section = name.to_ascii_lowercase();
			(!matches!(
				section.as_slice(),
				b"general"
					| b"newgame"
					| b"display"
					| b"presentation"
					| b"network"
					| b"debug"
					| b"mcp"
					| b"window"
			))
			.then(|| format!("unknown section [{}]", String::from_utf8_lossy(&section)))
		} else if let Some(equal) = line.iter().position(|&b| b == b'=') {
			let key = trim(&line[..equal]).to_ascii_lowercase();
			let value = trim(&line[equal + 1..]).to_ascii_lowercase();
			let status = match (section.as_slice(), key.as_slice()) {
				(b"general", b"skipintro") => boolean(&mut config.skip_intro, &value),
				(b"newgame", b"science") => {
					invalid_rates |= !start_rate(&mut config.start_science, &value);
					Ok(())
				}
				(b"newgame", b"luxuries") => {
					invalid_rates |= !start_rate(&mut config.start_luxury, &value);
					Ok(())
				}
				(b"display", b"fullscreen") => boolean(&mut config.fullscreen, &value),
				(b"display", b"gamewidth") => integer(&mut config.game_width, &value, 0, 8192),
				(b"display", b"gameheight") => integer(&mut config.game_height, &value, 0, 8192),
				(b"display", b"scale") => scale(&mut config.scale, &value),
				(b"display", b"highdpi") => boolean(&mut config.high_dpi, &value),
				(b"display", b"keepaspect") => boolean(&mut config.keep_aspect, &value),
				(b"display", b"integerscale") => boolean(&mut config.integer_scale, &value),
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
				(b"debug", b"updaterate") => integer(&mut config.update_rate, &value, 60, 120),
				(b"mcp", b"port") => port(&mut config.mcp_port, &value),
				(b"window", b"width") => integer(&mut config.window_width, &value, 0, 16384),
				(b"window", b"height") => integer(&mut config.window_height, &value, 0, 16384),
				_ => {
					let section = match section.as_slice() {
						b"general" => Some("General"),
						b"newgame" => Some("NewGame"),
						b"display" => Some("Display"),
						b"presentation" => Some("Presentation"),
						b"network" => Some("Network"),
						b"debug" => Some("Debug"),
						b"mcp" => Some("MCP"),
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
	}
	if invalid_rates || config.start_science + config.start_luxury > 100 {
		let defaults = Config::default();
		config.start_science = defaults.start_science;
		config.start_luxury = defaults.start_luxury;
		parsed.rates_reset = true;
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
static LIVE: LazyLock<RwLock<Config>> = LazyLock::new(|| RwLock::new(Config::default()));

// The settings in force: those read from the file, with the Remaster
// Settings popup's changes.
pub fn current() -> Config {
	LIVE.read().unwrap().clone()
}

// Reads the settings at `path` over those in force, writing the defaults
// where the file is missing; false, with the problems on stderr, where the
// file has errors (the game then exits).
pub fn load_settings(path: PathBuf) -> bool {
	let mut config = current();
	if !load(path, &mut config) {
		return false;
	}
	*LIVE.write().unwrap() = config;
	true
}

// What the in-game Remaster Settings popup edits.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct RemasterSettings {
	pub fullscreen: bool,
	pub scale: f64,
	pub skip_intro: bool,
	pub start_science: i32,
	pub start_luxury: i32,
}

impl RemasterSettings {
	fn apply(self, config: &mut Config) {
		config.fullscreen = self.fullscreen;
		config.scale = self.scale;
		config.skip_intro = self.skip_intro;
		config.start_science = self.start_science;
		config.start_luxury = self.start_luxury;
	}
}

// Changes the settings in force and rewrites the file with the popup's
// values, keeping the file's other settings as they are now.
pub fn save_remaster(settings: RemasterSettings) -> bool {
	settings.apply(&mut LIVE.write().unwrap());
	save_remaster_settings(settings)
}

// Keeps the windowed size for the next run, where it changed: whether the
// file now holds it.
pub fn keep_window_size(width: i32, height: i32) -> bool {
	{
		let live = LIVE.read().unwrap();
		if (live.window_width, live.window_height) == (width, height) {
			return false;
		}
	}
	if !save_window_size(width, height) {
		return false;
	}
	let mut live = LIVE.write().unwrap();
	live.window_width = width;
	live.window_height = height;
	true
}

// CIV3R_GAME_DISPLAY=1, for tests of the game's own display logic: the
// game's preferences (conquests.ini's KeepRes, Video Mode and Refresh) choose
// its display mode, and the resolution does not follow the window.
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

pub(crate) fn load(path: PathBuf, config: &mut Config) -> bool {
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
	}
	if parsed.rates_reset {
		let written = if write_settings(&path, config).is_ok() {
			"rewritten"
		} else {
			"left as it is"
		};
		log(
			Level::Warn,
			format_args!(
				"invalid [NewGame] rates in {} reset to the defaults; the file is {written}",
				path.display()
			),
		);
	}
	*saved_path = path;
	answer_game_settings(game_chooses_display());
	true
}

fn save_remaster_settings(settings: RemasterSettings) -> bool {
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
	settings.apply(&mut config);
	if write_settings(&path, &config).is_err() {
		log(
			Level::Warn,
			format_args!("cannot save remaster settings to {}", path.display()),
		);
		return false;
	}
	true
}

fn save_window_size(width: i32, height: i32) -> bool {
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

// Rewrites the settings' path when a prefix replay moves the overlay that
// holds it.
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
	fn keeps_settings_round_trippable() {
		let root = tempfile::tempdir().unwrap();
		let path = root.path().join("settings.ini");
		fs::write(&path, b"[display]\nScale=1.5\n[presentation]\nBackend=GPU\nPresentMode=Mailbox\n[General]\nSkipIntro=1\n[newgame]\nScience=30\nLuxuries=70\n[mcp]\nPort=8642\n[Window]\nWidth=1280\nHeight=800\n").unwrap();
		let mut config = Config::default();
		let parsed = parse_settings(&path, &mut config);
		assert!(parsed.found);
		assert_eq!(parsed.errors, Vec::<String>::new());
		assert_eq!((config.window_width, config.window_height), (1280, 800));
		assert_eq!(config.scale, 1.5);
		assert_eq!(config.backend, Backend::Gpu);
		assert_eq!(config.present_mode, PresentMode::Mailbox);
		assert!(config.skip_intro);
		assert_eq!((config.start_science, config.start_luxury), (30, 70));
		assert!(!parsed.rates_reset);
		assert_eq!(config.mcp_port, 8642);
		write_settings(&path, &config).unwrap();
		let mut reread = Config::default();
		let parsed = parse_settings(&path, &mut reread);
		assert!(parsed.found && parsed.errors.is_empty());
		assert_eq!(config, reread);
		assert_eq!(root.path().read_dir().unwrap().count(), 1);
	}

	#[test]
	fn diagnostics_use_original_line_numbers_and_validation() {
		let root = tempfile::tempdir().unwrap();
		let path = root.path().join("settings.ini");
		fs::write(&path, b"# note\r\nx=1\n[Other]\nsetting=4\n[Display]\nFullscreen=maybe\nGameWidth=+6\nScale=NaN\n[Presentation]\nBackend=another\nmissing\nWrong=1\n[Audio]\nMasterVolume=50\n[MCP]\nPort=65536\n").unwrap();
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
			"13: unknown section [audio]",
			"16: port must be a whole number from 0 to 65535",
		];
		assert_eq!(
			parsed.errors,
			expected.map(|message| format!("{}:{message}", path.display()))
		);
	}

	#[test]
	fn invalid_start_rates_reset_both() {
		let root = tempfile::tempdir().unwrap();
		let path = root.path().join("settings.ini");
		for rates in [
			"Science=55\nLuxuries=20",
			"Science=60\nLuxuries=50",
			"Science=110\nLuxuries=0",
			"Science=-10\nLuxuries=20",
			"Science=+20\nLuxuries=20",
			"Science=many\nLuxuries=20",
			"Science=\nLuxuries=20",
			"Science=20\nLuxuries=20\nLuxuries=90",
			"Luxuries=60",
		] {
			fs::write(&path, format!("[NewGame]\n{rates}\n")).unwrap();
			let mut config = Config::default();
			config.skip_intro = true;
			let parsed = parse_settings(&path, &mut config);
			assert_eq!(parsed.errors, Vec::<String>::new(), "{rates}");
			assert!(parsed.rates_reset, "{rates}");
			assert_eq!(
				(config.start_science, config.start_luxury),
				(50, 0),
				"{rates}"
			);
			assert!(config.skip_intro);
		}
		fs::write(&path, b"[NewGame]\nScience=0\nLuxuries=100\n").unwrap();
		let mut config = Config::default();
		let parsed = parse_settings(&path, &mut config);
		assert!(!parsed.rates_reset);
		assert_eq!((config.start_science, config.start_luxury), (0, 100));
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
