#include "platform/log.h"
#include "platform/host/config.h"

#include "platform/ini.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <type_traits>
#include <vector>

namespace platform::host {

namespace {
Config g_config;

std::string trim(std::string s) {
	const auto ws = " \t\r\n";
	s.erase(0, s.find_first_not_of(ws));
	s.erase(s.find_last_not_of(ws) + 1);
	return s;
}

std::string lower(std::string s) {
	for (auto& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
	return s;
}

const char* filter_name(ScaleFilter f) {
	switch (f) {
	case ScaleFilter::nearest: return "nearest";
	case ScaleFilter::linear: return "linear";
	case ScaleFilter::pixelart: break;
	}
	return "pixelart";
}

const char* backend_name(PresentBackend b) {
	switch (b) {
	case PresentBackend::gpu: return "gpu";
	case PresentBackend::renderer: return "renderer";
	case PresentBackend::automatic: break;
	}
	return "auto";
}

const char* present_mode_name(PresentMode m) {
	switch (m) {
	case PresentMode::vsync: return "vsync";
	case PresentMode::mailbox: return "mailbox";
	case PresentMode::immediate: return "immediate";
	case PresentMode::automatic: break;
	}
	return "auto";
}

std::string flag(bool b) { return b ? "1" : "0"; }

} // namespace

std::string settings_text(const Config& c) {
	char scale[32];
	std::snprintf(scale, sizeof scale, "%g", c.scale);
	const auto n = [](int x) { return std::to_string(x); };
	return std::string(R"(; Civilization III remaster settings. These change only the platform layer
; (display, input, network); the game itself is untouched. The game rewrites
; this file to keep the window's size, so comments added here are not kept.

[General]
; Skip the intro movie on startup.
SkipIntro=)") + flag(c.skip_intro) + R"(

[Display]
; Borderless fullscreen on the current desktop (Alt+Enter toggles).
Fullscreen=)" + flag(c.fullscreen) + R"(
; Draw at the display's full pixel density on HiDPI (scaled) desktops. 0 lets
; the desktop upscale the window instead.
HighDPI=)" + flag(c.high_dpi) + R"(
; Resolution the game renders at, at least 1024x768, an odd width rounded
; down to even. 0 = window size in pixels divided by Scale, which follows the
; window as it is resized (taken at the main menu or on the map; other screens
; keep the old size until then). Both set: fixed.
GameWidth=)" + n(c.game_width) + R"(
GameHeight=)" + n(c.game_height) + R"(
; Scale factor for HiDPI displays (0 = follow the desktop setting).
Scale=)" + scale + R"(
; Scaling filter: pixelart (sharp, for any scale), nearest, linear
Filter=)" + filter_name(c.filter) + R"(
; Scale by whole multiples only (when the window is large enough).
IntegerScale=)" + flag(c.integer_scale) + R"(
KeepAspect=)" + flag(c.keep_aspect) + R"(

[Presentation]
; At most one frame is presented per display refresh, and the game never
; waits for vblank.
; auto (SDL_GPU, falling back to SDL_Renderer), gpu, renderer
Backend=)" + backend_name(c.backend) + R"(
; SDL_GPU driver: vulkan, metal, direct3d12 (empty = the platform default).
GpuDriver=)" + c.gpu_driver + R"(
; auto: mailbox where available (tear-free, does not hold frames back), else
; FIFO. vsync (FIFO) can stall the game when the desktop shows frames more
; slowly than the refresh rate. immediate can tear.
; auto, vsync, mailbox, immediate
PresentMode=)" + present_mode_name(c.present_mode) + R"(
; Frames the GPU may queue (1-3).
FramesInFlight=)" + n(c.frames_in_flight) + R"(

[Network]
; Play LAN and Direct IP games with builds made where their source code could
; not be identified (without bash or git), which can't be told apart from
; other builds. Both players must allow it.
AllowUncomparedBuilds=)" + flag(c.allow_uncompared_builds) + R"(

[Debug]
; Full-window updates per second the game may draw (60-120). Some of its
; animations stop after a fixed number of updates, so they need this limit.
UpdateRate=)" + n(c.update_rate) + R"(

[Window]
; Kept by the game: the window's size when it last closed, in desktop units
; (logical pixels on a scaled desktop). 0 = fit to the desktop.
Width=)" + n(c.window_width) + R"(
Height=)" + n(c.window_height) + "\n";
}

const Config& config() { return g_config; }

bool game_chooses_display() {
	static const bool on = [] {
		const char* v = std::getenv("CIV3R_GAME_DISPLAY");
		return v && *v && std::strcmp(v, "0") != 0;
	}();
	return on;
}

namespace {

std::string g_path;

// Display settings belong to the remaster: the game always runs at the
// "desktop" resolution the display layer reports, whatever conquests.ini says.
void answer_game_settings() {
	if (game_chooses_display()) return;
	platform::ini::answer("Conquests", "KeepRes", "1");
	platform::ini::answer("Conquests", "Video Mode", "0");
	platform::ini::answer("Conquests", "Refresh", "0");
}

// Replaces the file whole, so a reader never sees half of it. Each writer has
// a file of its own to write first: test runs share one settings file, and
// each rewrites it without the settings the remaster no longer has.
bool write_settings(const std::string& path, const Config& c) {
	char suffix[32];
	std::snprintf(suffix, sizeof suffix, ".%08x.tmp", static_cast<unsigned>(std::random_device{}()));
	const std::string tmp = path + suffix;
	{
		std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
		out << settings_text(c);
		out.close();
		if (!out) return false;
	}
	std::error_code ec;
	std::filesystem::rename(tmp, path, ec);
	if (ec) std::filesystem::remove(tmp, ec);
	return !ec;
}

struct Parsed {
	bool found = false;
	std::vector<std::string> errors;
	// Settings the remaster no longer has were present (and were ignored).
	bool retired = false;
};

Parsed parse_settings(const std::string& path, Config& c) {
	Parsed r;
	std::ifstream in(path);
	if (!in) return r;
	r.found = true;
	std::string line, section;
	bool general_skip_intro = false;
	for (int n = 1; std::getline(in, line); ++n) {
		line = trim(line);
		if (line.empty() || line[0] == ';' || line[0] == '#') continue;
		const auto bad = [&](const std::string& what) { r.errors.push_back(path + ":" + std::to_string(n) + ": " + what); };
		if (line[0] == '[') {
			section = lower(line.substr(1, line.find(']') - 1));
			if (section != "general" && section != "display" && section != "presentation" && section != "network" &&
			    section != "debug" && section != "window" && section != "audio")
				bad("unknown section [" + section + "]");
			continue;
		}
		const size_t eq = line.find('=');
		if (eq == std::string::npos) {
			bad("expected key=value");
			continue;
		}
		const std::string key = lower(trim(line.substr(0, eq))), v = trim(line.substr(eq + 1));
		const auto boolean = [&](bool& out) {
			const std::string l = lower(v);
			if (l == "1" || l == "true" || l == "yes" || l == "on") out = true;
			else if (l == "0" || l == "false" || l == "no" || l == "off") out = false;
			else bad(key + " must be 0 or 1");
		};
		const auto integer = [&](int& out, int lo, int hi) {
			int x = 0;
			const auto [end, ec] = std::from_chars(v.data(), v.data() + v.size(), x);
			if (ec != std::errc() || end != v.data() + v.size() || x < lo || x > hi)
				bad(key + " must be a whole number from " + std::to_string(lo) + " to " + std::to_string(hi));
			else out = x;
		};
		const auto number = [&](auto& out, double lo, double hi) {
			char* end = nullptr;
			const double x = std::strtod(v.c_str(), &end);
			if (v.empty() || *end || !(x >= lo && x <= hi)) { // NaN fails too
				char range[64];
				std::snprintf(range, sizeof range, " must be a number from %g to %g", lo, hi);
				bad(key + range);
			}
			else out = static_cast<std::remove_reference_t<decltype(out)>>(x);
		};
		const auto choice = [&](auto& out, std::initializer_list<std::pair<const char*, std::remove_reference_t<decltype(out)>>> opts) {
			std::string names;
			for (auto& [name, val] : opts) {
				if (lower(v) == name) {
					out = val;
					return;
				}
				names += names.empty() ? name : std::string(", ") + name;
			}
			bad(key + " must be one of: " + names);
		};
		// Settings removed from the remaster, still in files written before.
		const auto retired = [&] { r.retired = true; };
		if (section == "general") {
			if (key == "skipintro") {
				boolean(c.skip_intro);
				general_skip_intro = true;
			} else bad("unknown setting " + key + " in [General]");
		} else if (section == "display") {
			if (key == "fullscreen") boolean(c.fullscreen);
			else if (key == "gamewidth") integer(c.game_width, 0, 8192);
			else if (key == "gameheight") integer(c.game_height, 0, 8192);
			else if (key == "scale") number(c.scale, 0, 8);
			else if (key == "highdpi") boolean(c.high_dpi);
			else if (key == "keepaspect") boolean(c.keep_aspect);
			else if (key == "integerscale") boolean(c.integer_scale);
			else if (key == "filter")
				choice(c.filter, {{"pixelart", ScaleFilter::pixelart}, {"nearest", ScaleFilter::nearest}, {"linear", ScaleFilter::linear}});
			// The window's size was a setting; a size set there is the one kept.
			else if (key == "windowwidth") {
				retired();
				integer(c.window_width, 0, 16384);
			} else if (key == "windowheight") {
				retired();
				integer(c.window_height, 0, 16384);
			}
			else if (key == "forcekeepres") retired();
			else bad("unknown setting " + key + " in [Display]");
		} else if (section == "presentation") {
			if (key == "gpudriver") c.gpu_driver = lower(v);
			else if (key == "framesinflight") integer(c.frames_in_flight, 1, 3);
			else if (key == "backend")
				choice(c.backend, {{"auto", PresentBackend::automatic}, {"gpu", PresentBackend::gpu}, {"renderer", PresentBackend::renderer}});
			else if (key == "presentmode")
				choice(c.present_mode, {{"auto", PresentMode::automatic}, {"vsync", PresentMode::vsync},
				                        {"mailbox", PresentMode::mailbox}, {"immediate", PresentMode::immediate}});
			else if (key == "vsync" || key == "fpscap") retired();
			else bad("unknown setting " + key + " in [Presentation]");
		} else if (section == "audio") {
			if (key == "mastervolume") retired();
			else bad("unknown setting " + key + " in [Audio]");
		} else if (section == "network") {
			if (key == "allowuncomparedbuilds") boolean(c.allow_uncompared_builds);
			else bad("unknown setting " + key + " in [Network]");
		} else if (section == "debug") {
			if (key == "skipintro") {
				// SkipIntro moved to [General]; migrate older files.
				retired();
				bool old_skip = c.skip_intro;
				boolean(old_skip);
				if (!general_skip_intro) c.skip_intro = old_skip;
			} else if (key == "updaterate") integer(c.update_rate, 60, 120);
			else bad("unknown setting " + key + " in [Debug]");
		} else if (section == "window") {
			if (key == "width") integer(c.window_width, 0, 16384);
			else if (key == "height") integer(c.window_height, 0, 16384);
			else bad("unknown setting " + key + " in [Window]");
		} else if (section.empty()) {
			bad("setting outside a section");
		}
	}
	return r;
}

void load_settings(const std::string& path) {
	g_path = path;
	const Parsed r = parse_settings(path, g_config);
	if (!r.found) {
		if (write_settings(path, g_config)) PLATFORM_INFO("wrote default settings to %s", path.c_str());
		else PLATFORM_WARN("cannot write default settings to %s; using the defaults", path.c_str());
		return;
	}
	if (!r.errors.empty()) {
		for (auto& e : r.errors) std::fprintf(stderr, "%s\n", e.c_str());
		std::fprintf(stderr, "Fix these settings in %s (or delete the file to get the defaults).\n", path.c_str());
		std::exit(1);
	}
	PLATFORM_INFO("loaded settings from %s", path.c_str());
	if (r.retired) {
		if (write_settings(path, g_config)) PLATFORM_INFO("removed settings the remaster no longer has from %s", path.c_str());
		else PLATFORM_WARN("cannot rewrite %s without the settings the remaster no longer has", path.c_str());
	}
}

} // namespace

void load_config(const std::string& path) {
	load_settings(path);
	answer_game_settings();
}

bool save_remaster_settings(const RemasterSettings& s) {
	g_config.fullscreen = s.fullscreen;
	g_config.scale = s.scale;
	g_config.filter = s.filter;
	g_config.skip_intro = s.skip_intro;
	if (g_path.empty()) return false;
	// Re-read the file first so edits made by hand while the game ran are kept.
	Config c;
	const Parsed r = parse_settings(g_path, c);
	if (!r.errors.empty()) {
		PLATFORM_WARN("not saving remaster settings: %s", r.errors.front().c_str());
		return false;
	}
	c.fullscreen = s.fullscreen;
	c.scale = s.scale;
	c.filter = s.filter;
	c.skip_intro = s.skip_intro;
	if (!write_settings(g_path, c)) {
		PLATFORM_WARN("cannot save remaster settings to %s", g_path.c_str());
		return false;
	}
	return true;
}

void save_window_size(int width, int height) {
	if (g_path.empty() || (width == g_config.window_width && height == g_config.window_height)) return;
	// The file as it is now, in case it was edited while the game ran.
	Config c;
	const Parsed r = parse_settings(g_path, c);
	if (!r.errors.empty()) {
		PLATFORM_WARN("not keeping the window's size: %s", r.errors.front().c_str());
		return;
	}
	c.window_width = width;
	c.window_height = height;
	if (!write_settings(g_path, c)) {
		PLATFORM_WARN("cannot keep the window's size in %s", g_path.c_str());
		return;
	}
	g_config.window_width = width;
	g_config.window_height = height;
}

void move_config_path(const std::string& from_dir, const std::string& to_dir) {
	if (g_path.empty()) return;
	const std::string prefix = from_dir.ends_with('/') ? from_dir : from_dir + "/";
	if (!g_path.starts_with(prefix)) return;
	const std::string dest = to_dir.ends_with('/') ? to_dir : to_dir + "/";
	g_path = dest + g_path.substr(prefix.size());
}

} // namespace platform::host
