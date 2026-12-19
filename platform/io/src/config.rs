//! The remaster's settings (eightyshields.ini beside the executable, or with
//! the bundle's saves), which change only the platform (display, input,
//! network, the MCP server for agents) and the rates a person's new game
//! starts with, never the game's rules. The file also keeps the window's size
//! between runs.

use std::ffi::OsString;
use std::fs::{self, OpenOptions};
use std::io::{self, Write};
use std::path::{Path, PathBuf};
use std::sync::{LazyLock, Mutex, RwLock};

use civ3_core::log::{Level, log};

use crate::ini;

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum MenuMusic {
	#[default]
	Conquests,
	Ptw,
	Civ3,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum EdgeScroll {
	#[default]
	Always,
	Fullscreen,
	Off,
}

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

const MENU_MUSICS: [(&str, MenuMusic); 3] = [
	("conquests", MenuMusic::Conquests),
	("ptw", MenuMusic::Ptw),
	("civ3", MenuMusic::Civ3),
];
const EDGE_SCROLLS: [(&str, EdgeScroll); 3] = [
	("always", EdgeScroll::Always),
	("fullscreen", EdgeScroll::Fullscreen),
	("off", EdgeScroll::Off),
];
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
	pub mute_on_focus_loss: bool,
	pub save_messages: bool,
	pub menu_music: MenuMusic,
	pub edge_scroll: EdgeScroll,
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
	pub gpu_driver: String,
	pub present_mode: PresentMode,
	pub frames_in_flight: i32,
	pub allow_uncompared_builds: bool,
	pub mcp_port: u16,
	pub window_width: i32,
	pub window_height: i32,
}

impl Default for Config {
	fn default() -> Self {
		Self {
			skip_intro: false,
			mute_on_focus_loss: false,
			save_messages: false,
			menu_music: MenuMusic::Conquests,
			edge_scroll: EdgeScroll::Always,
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
			gpu_driver: String::new(),
			present_mode: PresentMode::Auto,
			frames_in_flight: 3,
			allow_uncompared_builds: false,
			mcp_port: DEFAULT_MCP_PORT,
			window_width: 0,
			window_height: 0,
		}
	}
}

fn settings_text(config: &Config) -> String {
	let Config {
		skip_intro,
		mute_on_focus_loss,
		save_messages,
		menu_music,
		edge_scroll,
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
		mcp_port,
		window_width,
		window_height,
	} = config;
	let skip_intro = u8::from(*skip_intro);
	let mute_on_focus_loss = u8::from(*mute_on_focus_loss);
	let save_messages = u8::from(*save_messages);
	let fullscreen = u8::from(*fullscreen);
	let high_dpi = u8::from(*high_dpi);
	let keep_aspect = u8::from(*keep_aspect);
	let integer_scale = u8::from(*integer_scale);
	let allow_uncompared_builds = u8::from(*allow_uncompared_builds);
	let menu_music = menu_music_name(*menu_music);
	let edge_scroll = edge_scroll_name(*edge_scroll);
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
	let app = civ3_core::version::APP_NAME;
	format!(
		"; {app} settings

[General]
; Skip the intro movie
SkipIntro={skip_intro}
; Mute audio while the game window is out of focus
MuteOnFocusLoss={mute_on_focus_loss}
; Show a message after each successful manual save or autosave
SaveMessages={save_messages}
; Main menu music: conquests, ptw, civ3
MenuMusic={menu_music}
; Map edge scrolling: always, fullscreen, off
EdgeScroll={edge_scroll}

[NewGame]
; Starting rates for new games (0-100%, steps of 10, sum <= 100)
Science={start_science}
Luxuries={start_luxury}

[Display]
; Borderless fullscreen (Alt+Enter toggles)
Fullscreen={fullscreen}
; Native pixel density on HiDPI displays
HighDPI={high_dpi}
; Fixed render resolution, min 1024x768 (0 = follow window)
GameWidth={game_width}
GameHeight={game_height}
; UI scale factor (0 = desktop scale)
Scale={scale}
; Scale by whole multiples only
IntegerScale={integer_scale}
; Preserve aspect ratio
KeepAspect={keep_aspect}

[Presentation]
; auto, gpu, renderer
Backend={backend}
; vulkan, metal, direct3d12 (empty = default)
GpuDriver={gpu_driver}
; auto, vsync, mailbox, immediate
PresentMode={present_mode}
; Max queued GPU frames (1-3)
FramesInFlight={frames_in_flight}

[Network]
; Allow multiplayer with unverified builds (both players must enable)
AllowUncomparedBuilds={allow_uncompared_builds}

[MCP]
; Local MCP server port on 127.0.0.1 (0 = off; dev builds only)
Port={mcp_port}

[Window]
; Last window size, saved on exit (0 = fit to desktop)
Width={window_width}
Height={window_height}
"
	)
}

#[derive(Debug, Default)]
struct Parsed {
	source: Option<String>,
	warnings: Vec<String>,
	errors: Vec<String>,
	// The starting rates were invalid, so both were reset to the defaults.
	rates_reset: bool,
}

fn boolean(out: &mut bool, value: &str) -> Result<(), String> {
	*out = match value {
		"1" | "true" | "yes" | "on" => true,
		"0" | "false" | "no" | "off" => false,
		_ => return Err("must be 0 or 1".into()),
	};
	Ok(())
}

fn integer(out: &mut i32, value: &str, low: i32, high: i32) -> Result<(), String> {
	let parsed = (!value.starts_with('+'))
		.then(|| value.parse().ok())
		.flatten();
	*out = parsed
		.filter(|x| (low..=high).contains(x))
		.ok_or_else(|| format!("must be a whole number from {low} to {high}"))?;
	Ok(())
}

fn port(out: &mut u16, value: &str) -> Result<(), String> {
	let mut port = 0;
	integer(&mut port, value, 0, i32::from(u16::MAX))?;
	*out = port as u16;
	Ok(())
}

fn scale(out: &mut f64, value: &str) -> Result<(), String> {
	*out = value
		.parse::<f64>()
		.ok()
		.filter(|x| (0.0..=8.0).contains(x))
		.ok_or("must be a number from 0 to 8")?;
	Ok(())
}

// A starting rate taken where `value` is one: whether it is. Invalid rates
// are no error, but reset both.
fn start_rate(out: &mut i32, value: &str) -> bool {
	let mut rate = 0;
	let valid = integer(&mut rate, value, 0, 100).is_ok() && rate % 10 == 0;
	if valid {
		*out = rate;
	}
	valid
}

fn menu_music_name(music: MenuMusic) -> &'static str {
	MENU_MUSICS
		.iter()
		.find(|(_, value)| *value == music)
		.unwrap()
		.0
}

fn edge_scroll_name(edge_scroll: EdgeScroll) -> &'static str {
	EDGE_SCROLLS
		.iter()
		.find(|(_, value)| *value == edge_scroll)
		.unwrap()
		.0
}

fn choice<T: Copy>(out: &mut T, value: &str, choices: &[(&str, T)]) -> Result<(), String> {
	let (_, matched) = choices
		.iter()
		.find(|(name, _)| *name == value)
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

fn section_name(line: &str) -> Option<&str> {
	let trimmed = line.trim_matches([' ', '\t', '\r', '\n']);
	let rest = trimmed.strip_prefix('[')?;
	Some(rest.split(']').next().unwrap())
}

fn setting_key(line: &str) -> Option<&str> {
	let trimmed = line.trim_matches([' ', '\t', '\r', '\n']);
	if trimmed.is_empty() || trimmed.starts_with([';', '#', '[']) {
		return None;
	}
	let (key, _) = trimmed.split_once('=')?;
	Some(key.trim_matches([' ', '\t', '\r', '\n']))
}

fn canonical_section(name: &str) -> Option<&'static str> {
	match name {
		"general" => Some("General"),
		"newgame" => Some("NewGame"),
		"display" => Some("Display"),
		"presentation" => Some("Presentation"),
		"network" => Some("Network"),
		"mcp" => Some("MCP"),
		"window" => Some("Window"),
		_ => None,
	}
}

fn parse_settings(path: &Path, config: &mut Config) -> Parsed {
	let Ok(bytes) = fs::read(path) else {
		return Parsed::default();
	};
	let text = String::from_utf8_lossy(&bytes).into_owned();
	let mut parsed = Parsed {
		source: Some(text),
		..Parsed::default()
	};
	let text = parsed.source.as_deref().unwrap();
	let mut section = String::new();
	let mut invalid_rates = false;
	for (index, line) in text.lines().enumerate() {
		let line = line.trim_matches([' ', '\t', '\r', '\n']);
		let problem = if line.is_empty() || line.starts_with([';', '#']) {
			None
		} else if let Some(name) = line.strip_prefix('[') {
			let name = name.split(']').next().unwrap();
			section = name.to_ascii_lowercase();
			if canonical_section(&section).is_none() {
				parsed.warnings.push(format!(
					"{}:{}: unknown section [{section}]",
					path.display(),
					index + 1,
				));
			}
			None
		} else if let Some((key, value)) = line.split_once('=') {
			let key = key
				.trim_matches([' ', '\t', '\r', '\n'])
				.to_ascii_lowercase();
			let value = value
				.trim_matches([' ', '\t', '\r', '\n'])
				.to_ascii_lowercase();
			let status = match (section.as_str(), key.as_str()) {
				("general", "skipintro") => boolean(&mut config.skip_intro, &value),
				("general", "muteonfocusloss") => boolean(&mut config.mute_on_focus_loss, &value),
				("general", "savemessages") => boolean(&mut config.save_messages, &value),
				("general", "menumusic") => choice(&mut config.menu_music, &value, &MENU_MUSICS),
				("general", "edgescroll") => choice(&mut config.edge_scroll, &value, &EDGE_SCROLLS),
				("newgame", "science") => {
					invalid_rates |= !start_rate(&mut config.start_science, &value);
					Ok(())
				}
				("newgame", "luxuries") => {
					invalid_rates |= !start_rate(&mut config.start_luxury, &value);
					Ok(())
				}
				("display", "fullscreen") => boolean(&mut config.fullscreen, &value),
				("display", "gamewidth") => integer(&mut config.game_width, &value, 0, 8192),
				("display", "gameheight") => integer(&mut config.game_height, &value, 0, 8192),
				("display", "scale") => scale(&mut config.scale, &value),
				("display", "highdpi") => boolean(&mut config.high_dpi, &value),
				("display", "keepaspect") => boolean(&mut config.keep_aspect, &value),
				("display", "integerscale") => boolean(&mut config.integer_scale, &value),
				("presentation", "gpudriver") => {
					config.gpu_driver = value;
					Ok(())
				}
				("presentation", "framesinflight") => {
					integer(&mut config.frames_in_flight, &value, 1, 3)
				}
				("presentation", "backend") => choice(&mut config.backend, &value, &BACKENDS),
				("presentation", "presentmode") => {
					choice(&mut config.present_mode, &value, &PRESENT_MODES)
				}
				("network", "allowuncomparedbuilds") => {
					boolean(&mut config.allow_uncompared_builds, &value)
				}
				("mcp", "port") => port(&mut config.mcp_port, &value),
				("window", "width") => integer(&mut config.window_width, &value, 0, 16384),
				("window", "height") => integer(&mut config.window_height, &value, 0, 16384),
				_ => {
					if let Some(section) = canonical_section(&section) {
						parsed.warnings.push(format!(
							"{}:{}: unknown setting {key} in [{section}]",
							path.display(),
							index + 1,
						));
					}
					Ok(())
				}
			};
			if section.is_empty() {
				Some(String::from("setting outside a section"))
			} else {
				status.err().map(|error| format!("{key} {error}"))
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

fn patch_settings_text(existing: &str, updates: &[(&str, &str, String)]) -> String {
	let eol = if existing.contains("\r\n") {
		"\r\n"
	} else {
		"\n"
	};
	let mut lines: Vec<String> = existing.lines().map(str::to_owned).collect();

	for (section, key, value) in updates {
		let mut in_section = false;
		let mut key_lines = Vec::new();
		let mut last_section_header = None;

		for (i, line) in lines.iter().enumerate() {
			if let Some(name) = section_name(line) {
				in_section = name.eq_ignore_ascii_case(section);
				if in_section {
					last_section_header = Some(i);
				}
			} else if in_section && setting_key(line).is_some_and(|k| k.eq_ignore_ascii_case(key)) {
				key_lines.push(i);
			}
		}

		let formatted = format!("{key}={value}");
		if let Some(&first) = key_lines.first() {
			lines[first] = formatted;
			for &dup in key_lines[1..].iter().rev() {
				lines.remove(dup);
			}
		} else if let Some(header) = last_section_header {
			let body_start = header + 1;
			let body_end = lines[body_start..]
				.iter()
				.position(|line| section_name(line).is_some())
				.map_or(lines.len(), |offset| body_start + offset);
			let insert_at = lines[body_start..body_end]
				.iter()
				.rposition(|line| setting_key(line).is_some())
				.map_or(body_start, |offset| body_start + offset + 1);
			lines.insert(insert_at, formatted);
		} else {
			if lines.last().is_some_and(|line| !line.trim().is_empty()) {
				lines.push(String::new());
			}
			lines.push(format!("[{section}]"));
			lines.push(formatted);
		}
	}

	let mut out = lines.join(eol);
	if !out.is_empty() {
		out.push_str(eol);
	}
	out
}

fn write_file_atomic(path: &Path, text: &str) -> io::Result<()> {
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
	let result = file.write_all(text.as_bytes());
	drop(file);
	let result = result.and_then(|()| fs::rename(&tmp, path));
	if result.is_err() {
		let _ = fs::remove_file(tmp);
	}
	result
}

fn write_settings(path: &Path, config: &Config) -> io::Result<()> {
	write_file_atomic(path, &settings_text(config))
}

fn write_or_update(
	path: &Path,
	source: Option<&str>,
	config: &Config,
	updates: &[(&str, &str, String)],
) -> io::Result<()> {
	match source {
		Some(text) => write_file_atomic(path, &patch_settings_text(text, updates)),
		None => write_settings(path, config),
	}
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
	pub mute_on_focus_loss: bool,
	pub save_messages: bool,
	pub menu_music: MenuMusic,
	pub edge_scroll: EdgeScroll,
	pub start_science: i32,
	pub start_luxury: i32,
}

impl RemasterSettings {
	fn apply(self, config: &mut Config) {
		config.fullscreen = self.fullscreen;
		config.scale = self.scale;
		config.skip_intro = self.skip_intro;
		config.mute_on_focus_loss = self.mute_on_focus_loss;
		config.save_messages = self.save_messages;
		config.menu_music = self.menu_music;
		config.edge_scroll = self.edge_scroll;
		config.start_science = self.start_science;
		config.start_luxury = self.start_luxury;
	}
}

// Changes the settings in force and updates the file with the popup's
// values, keeping the file's comments and other settings as they are now.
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
	if let Some(source) = parsed.source {
		for warning in parsed.warnings {
			log(Level::Warn, format_args!("{warning}"));
		}
		log(
			Level::Info,
			format_args!("loaded settings from {}", path.display()),
		);
		if parsed.rates_reset {
			let updates = [
				("NewGame", "Science", config.start_science.to_string()),
				("NewGame", "Luxuries", config.start_luxury.to_string()),
			];
			let written =
				if write_file_atomic(&path, &patch_settings_text(&source, &updates)).is_ok() {
					"updated"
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
	} else if write_settings(&path, config).is_ok() {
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
	let updates = [
		(
			"General",
			"SkipIntro",
			u8::from(settings.skip_intro).to_string(),
		),
		(
			"General",
			"MuteOnFocusLoss",
			u8::from(settings.mute_on_focus_loss).to_string(),
		),
		(
			"General",
			"SaveMessages",
			u8::from(settings.save_messages).to_string(),
		),
		(
			"General",
			"MenuMusic",
			menu_music_name(settings.menu_music).to_owned(),
		),
		(
			"General",
			"EdgeScroll",
			edge_scroll_name(settings.edge_scroll).to_owned(),
		),
		("NewGame", "Science", settings.start_science.to_string()),
		("NewGame", "Luxuries", settings.start_luxury.to_string()),
		(
			"Display",
			"Fullscreen",
			u8::from(settings.fullscreen).to_string(),
		),
		("Display", "Scale", settings.scale.to_string()),
	];
	if write_or_update(&path, parsed.source.as_deref(), &config, &updates).is_err() {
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
	let updates = [
		("Window", "Width", width.to_string()),
		("Window", "Height", height.to_string()),
	];
	if write_or_update(&path, parsed.source.as_deref(), &config, &updates).is_err() {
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
pub fn move_path(from: &Path, to: &Path) {
	let mut path = SETTINGS_PATH.lock().unwrap();
	if let Ok(relative) = path.strip_prefix(from) {
		*path = to.join(relative);
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn keeps_settings_round_trippable() {
		let root = tempfile::tempdir().unwrap();
		let path = root.path().join("settings.ini");
		fs::write(&path, "[display]\nScale=1.5\n[presentation]\nBackend=GPU\nPresentMode=Mailbox\n[General]\nSkipIntro=1\nMenuMusic=PTW\nEdgeScroll=Fullscreen\n[newgame]\nScience=30\nLuxuries=70\n[mcp]\nPort=8642\n[Window]\nWidth=1280\nHeight=800\n").unwrap();
		let mut config = Config::default();
		let parsed = parse_settings(&path, &mut config);
		assert!(parsed.source.is_some());
		assert_eq!(parsed.warnings, Vec::<String>::new());
		assert_eq!(parsed.errors, Vec::<String>::new());
		assert_eq!((config.window_width, config.window_height), (1280, 800));
		assert_eq!(config.scale, 1.5);
		assert_eq!(config.backend, Backend::Gpu);
		assert_eq!(config.present_mode, PresentMode::Mailbox);
		assert!(config.skip_intro);
		assert_eq!(config.menu_music, MenuMusic::Ptw);
		assert_eq!(config.edge_scroll, EdgeScroll::Fullscreen);
		assert_eq!((config.start_science, config.start_luxury), (30, 70));
		assert!(!parsed.rates_reset);
		assert_eq!(config.mcp_port, 8642);
		write_settings(&path, &config).unwrap();
		let mut reread = Config::default();
		let parsed = parse_settings(&path, &mut reread);
		assert!(parsed.source.is_some() && parsed.warnings.is_empty() && parsed.errors.is_empty());
		assert_eq!(config, reread);
		assert_eq!(root.path().read_dir().unwrap().count(), 1);
	}

	#[test]
	fn patch_preserves_comments_layout_and_line_endings() {
		let input = "; top comment\r\n# hash note\r\n\r\n[Display]\r\n; keep me\r\nFullscreen=0\r\n\r\n; above window\r\n[Window]\r\nwidth = 800\r\nHeight=600\r\n";
		let patched = patch_settings_text(
			input,
			&[
				("Display", "Scale", "1.5".into()),
				("Window", "Width", "1280".into()),
				("Window", "Height", "720".into()),
				("NewGame", "Science", "60".into()),
				("NewGame", "Luxuries", "20".into()),
			],
		);
		assert_eq!(
			patched,
			"; top comment\r\n# hash note\r\n\r\n[Display]\r\n; keep me\r\nFullscreen=0\r\nScale=1.5\r\n\r\n; above window\r\n[Window]\r\nWidth=1280\r\nHeight=720\r\n\r\n[NewGame]\r\nScience=60\r\nLuxuries=20\r\n"
		);

		// Duplicate keys are collapsed to the updated entry.
		let dup = "[NewGame]\nScience=20\n; note\nLuxuries=20\nLuxuries=90\n";
		let patched_dup = patch_settings_text(
			dup,
			&[
				("NewGame", "Science", "50".into()),
				("NewGame", "Luxuries", "0".into()),
			],
		);
		assert_eq!(patched_dup, "[NewGame]\nScience=50\n; note\nLuxuries=0\n");
	}

	#[test]
	fn diagnostics_use_original_line_numbers_and_validation() {
		let root = tempfile::tempdir().unwrap();
		let path = root.path().join("settings.ini");
		fs::write(&path, "# note\r\nx=1\n[Other]\nsetting=4\n[General]\nMenuMusic=gold\nEdgeScroll=sideways\n[Display]\nFullscreen=maybe\nGameWidth=+6\nScale=NaN\n[Presentation]\nBackend=another\nmissing\nWrong=1\n[Audio]\nMasterVolume=50\n[MCP]\nPort=65536\n").unwrap();
		let parsed = parse_settings(&path, &mut Config::default());
		let expected_warnings = [
			"3: unknown section [other]",
			"15: unknown setting wrong in [Presentation]",
			"16: unknown section [audio]",
		];
		let expected_errors = [
			"2: setting outside a section",
			"6: menumusic must be one of: conquests, ptw, civ3",
			"7: edgescroll must be one of: always, fullscreen, off",
			"9: fullscreen must be 0 or 1",
			"10: gamewidth must be a whole number from 0 to 8192",
			"11: scale must be a number from 0 to 8",
			"13: backend must be one of: auto, gpu, renderer",
			"14: expected key=value",
			"19: port must be a whole number from 0 to 65535",
		];
		assert_eq!(
			parsed.warnings,
			expected_warnings.map(|message| format!("{}:{message}", path.display()))
		);
		assert_eq!(
			parsed.errors,
			expected_errors.map(|message| format!("{}:{message}", path.display()))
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
		fs::write(&path, "[NewGame]\nScience=0\nLuxuries=100\n").unwrap();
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
