// Remaster settings (civ3remaster.ini next to the executable). These only
// affect the platform layer (display, input, network); game rules are
// untouched. The file also keeps the window's size between runs.
#pragma once

#include <cstdint>
#include <string>

namespace platform::host {

enum class ScaleFilter { nearest, linear, pixelart };
// How the screen reaches the window: SDL_GPU (Vulkan, Metal, ...) with the
// SDL_Renderer fallback, SDL_GPU only, or SDL_Renderer only.
enum class PresentBackend { automatic, gpu, renderer };
// SDL_GPU present mode. automatic: mailbox if the window supports it, else
// FIFO. Presents are paced to the refresh rate whatever the mode.
enum class PresentMode { automatic, vsync, mailbox, immediate };

struct Config {
	// General
	bool skip_intro = false;
	// Window
	bool fullscreen = false; // borderless desktop fullscreen
	bool high_dpi = true; // present at the display's full pixel density
	// Game ("logical") resolution. 0 = window size divided by `scale`.
	int game_width = 0;
	int game_height = 0;
	double scale = 0.0; // 0 = follow the desktop's content scale (HiDPI)
	bool keep_aspect = true;
	ScaleFilter filter = ScaleFilter::pixelart;
	bool integer_scale = false; // whole multiples only (when the window is large enough)
	// Presentation
	PresentBackend backend = PresentBackend::automatic;
	std::string gpu_driver;  // SDL_GPU driver (vulkan, metal, ...); empty = SDL's choice
	PresentMode present_mode = PresentMode::automatic;
	int frames_in_flight = 3; // SDL_GPU frames in flight, 1..3
	// Network: whether this player plays with a build that can't be compared
	// with its own (platform/host/net.h's identity).
	bool allow_uncompared_builds = false;
	// Debugging
	// Full-window blits per second the game is charged for.
	int update_rate = 60;
	// Kept by the game, not set: the windowed size when the game last
	// closed, in desktop units (logical pixels on a scaled desktop). 0 = pick
	// a size that fits the desktop.
	int window_width = 0;
	int window_height = 0;
};

// Settings edited by the in-game Remaster Settings popup.
struct RemasterSettings {
	bool fullscreen = false;
	double scale = 0.0;
	ScaleFilter filter = ScaleFilter::pixelart;
	bool skip_intro = false;
};

const Config& config();
// Reads the settings, writing the defaults if the file is missing and
// rewriting it without the settings the remaster no longer has.
void load_config(const std::string& path);
// The text of a settings file holding `c`, with the comments describing each
// setting.
std::string settings_text(const Config& c);
// Updates the live config and rewrites the settings file with the popup's
// values, preserving any other settings currently on disk.
bool save_remaster_settings(const RemasterSettings& settings);
// Keeps the windowed size for the next run: rewrites the settings file with
// it, taking the file's other settings as they are now.
void save_window_size(int width, int height);
// Rewrites the settings path when prefix replay moves an overlay containing it.
void move_config_path(const std::string& from_dir, const std::string& to_dir);
// CIV3R_GAME_DISPLAY=1, for tests of the game's own display logic: the game's
// preferences (conquests.ini's KeepRes, Video Mode and Refresh) choose its
// display mode, and the resolution does not follow the window.
bool game_chooses_display();

} // namespace platform::host
