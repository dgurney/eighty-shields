#include "platform/log.h"
#include "platform/host/config.h"

#include "platform/ini.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <fstream>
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

const char* kDefault = R"(; Civilization III remaster settings. These change only the platform layer
; (display, audio, input); the game itself is untouched.

[Display]
; Borderless fullscreen on the current desktop (Alt+Enter toggles).
Fullscreen=0
; Window size when not fullscreen, in desktop units (logical pixels on a
; scaled desktop). 0 = fit to the desktop.
WindowWidth=0
WindowHeight=0
; Draw at the display's full pixel density on HiDPI (scaled) desktops. 0 lets
; the desktop upscale the window instead.
HighDPI=1
; Resolution the game renders at, at least 1024x768, an odd width rounded
; down to even. 0 = window size in
; pixels divided by Scale, which follows the window as it is resized (taken
; at the main menu or on the map; other screens keep the old size until
; then). Both set: fixed.
GameWidth=0
GameHeight=0
; Scale factor for HiDPI displays (0 = follow the desktop setting).
Scale=0
; Scaling filter: pixelart (sharp, for any scale), nearest, linear
Filter=pixelart
; Scale by whole multiples only (when the window is large enough).
IntegerScale=0
KeepAspect=1
; Use the resolution above even if conquests.ini has KeepRes=0. 0 also keeps
; the resolution from following the window.
ForceKeepRes=1

[Presentation]
; At most one frame per display refresh, never torn. 0 = uncapped. Neither
; makes the game wait for vblank.
VSync=1
; Frame rate cap for presentation (0 = none).
FpsCap=0
; auto (SDL_GPU, falling back to SDL_Renderer), gpu, renderer
Backend=auto
; SDL_GPU driver: vulkan, metal, direct3d12 (empty = the platform default).
GpuDriver=
; auto: mailbox where available (tear-free, does not hold frames back), else
; FIFO with VSync and immediate without. vsync (FIFO) can stall the game when
; the desktop shows frames more slowly than the refresh rate.
; auto, vsync, mailbox, immediate
PresentMode=auto
; Frames the GPU may queue (1-3).
FramesInFlight=3

[Audio]
; 0 to 1.
MasterVolume=1.0

[Network]
; Play LAN and Direct IP games with builds made where their source code could
; not be identified (without bash or git), which can't be told apart from
; other builds. Both players must allow it.
AllowUncomparedBuilds=0

[Debug]
; Skip the intro movie.
SkipIntro=0
; Full-window updates per second the game may draw (60-120). Some of its
; animations stop after a fixed number of updates, so they need this limit.
UpdateRate=60
)";

} // namespace

const Config& config() { return g_config; }

namespace {

// Display settings belong to the remaster: the game always runs at the
// "desktop" resolution the display layer reports, whatever conquests.ini says.
void answer_game_settings() {
	if (!g_config.force_keep_res) return;
	platform::ini::answer("Conquests", "KeepRes", "1");
	platform::ini::answer("Conquests", "Video Mode", "0");
	platform::ini::answer("Conquests", "Refresh", "0");
}

void load_settings(const std::string& path) {
	std::ifstream in(path);
	if (!in) {
		std::ofstream out(path);
		out << kDefault;
		out.close();
		if (out) PLATFORM_INFO("wrote default settings to %s", path.c_str());
		else PLATFORM_WARN("cannot write default settings to %s; using the defaults", path.c_str());
		return;
	}
	std::vector<std::string> errors;
	std::string line, section;
	for (int n = 1; std::getline(in, line); ++n) {
		line = trim(line);
		if (line.empty() || line[0] == ';' || line[0] == '#') continue;
		const auto bad = [&](const std::string& what) { errors.push_back(path + ":" + std::to_string(n) + ": " + what); };
		if (line[0] == '[') {
			section = lower(line.substr(1, line.find(']') - 1));
			if (section != "display" && section != "presentation" && section != "audio" && section != "network" &&
			    section != "debug")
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
		Config& c = g_config;
		if (section == "display") {
			if (key == "fullscreen") boolean(c.fullscreen);
			else if (key == "windowwidth") integer(c.window_width, 0, 16384);
			else if (key == "windowheight") integer(c.window_height, 0, 16384);
			else if (key == "gamewidth") integer(c.game_width, 0, 8192);
			else if (key == "gameheight") integer(c.game_height, 0, 8192);
			else if (key == "scale") number(c.scale, 0, 8);
			else if (key == "highdpi") boolean(c.high_dpi);
			else if (key == "keepaspect") boolean(c.keep_aspect);
			else if (key == "integerscale") boolean(c.integer_scale);
			else if (key == "forcekeepres") boolean(c.force_keep_res);
			else if (key == "filter")
				choice(c.filter, {{"pixelart", ScaleFilter::pixelart}, {"nearest", ScaleFilter::nearest}, {"linear", ScaleFilter::linear}});
			else bad("unknown setting " + key + " in [Display]");
		} else if (section == "presentation") {
			if (key == "vsync") boolean(c.vsync);
			else if (key == "fpscap") integer(c.fps_cap, 0, 1000);
			else if (key == "gpudriver") c.gpu_driver = lower(v);
			else if (key == "framesinflight") integer(c.frames_in_flight, 1, 3);
			else if (key == "backend")
				choice(c.backend, {{"auto", PresentBackend::automatic}, {"gpu", PresentBackend::gpu}, {"renderer", PresentBackend::renderer}});
			else if (key == "presentmode")
				choice(c.present_mode, {{"auto", PresentMode::automatic}, {"vsync", PresentMode::vsync},
				                        {"mailbox", PresentMode::mailbox}, {"immediate", PresentMode::immediate}});
			else bad("unknown setting " + key + " in [Presentation]");
		} else if (section == "audio") {
			if (key == "mastervolume") number(c.master_volume, 0, 1);
			else bad("unknown setting " + key + " in [Audio]");
		} else if (section == "network") {
			if (key == "allowuncomparedbuilds") boolean(c.allow_uncompared_builds);
			else bad("unknown setting " + key + " in [Network]");
		} else if (section == "debug") {
			if (key == "skipintro") boolean(c.skip_intro);
			else if (key == "updaterate") integer(c.update_rate, 60, 120);
			else bad("unknown setting " + key + " in [Debug]");
		} else if (section.empty()) {
			bad("setting outside a section");
		}
	}
	if (!errors.empty()) {
		for (auto& e : errors) std::fprintf(stderr, "%s\n", e.c_str());
		std::fprintf(stderr, "Fix these settings in %s (or delete the file to get the defaults).\n", path.c_str());
		std::exit(1);
	}
	PLATFORM_INFO("loaded settings from %s", path.c_str());
}

} // namespace

void load_config(const std::string& path) {
	load_settings(path);
	answer_game_settings();
}

} // namespace platform::host
