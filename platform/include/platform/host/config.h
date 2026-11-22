// Remaster settings (civ3remaster.ini next to the executable). These only
// affect the platform layer (display, audio, input, network); game rules are
// untouched.
#pragma once

#include <cstdint>
#include <string>

namespace platform::host {

enum class ScaleFilter { nearest, linear, pixelart };
// How the screen reaches the window: SDL_GPU (Vulkan, Metal, ...) with the
// SDL_Renderer fallback, SDL_GPU only, or SDL_Renderer only.
enum class PresentBackend { automatic, gpu, renderer };
// SDL_GPU present mode. automatic: mailbox if the window supports it; else
// FIFO with `vsync`, immediate without. `vsync` itself means pacing to the
// refresh rate, whatever the mode.
enum class PresentMode { automatic, vsync, mailbox, immediate };

struct Config {
	// Window
	bool fullscreen = false; // borderless desktop fullscreen
	// Window size in desktop units (logical pixels on a scaled desktop).
	// 0 = pick a size that fits the desktop.
	int window_width = 0;
	int window_height = 0;
	bool high_dpi = true; // present at the display's full pixel density
	// Game ("logical") resolution. 0 = window size divided by `scale`.
	int game_width = 0;
	int game_height = 0;
	double scale = 0.0; // 0 = follow the desktop's content scale (HiDPI)
	bool keep_aspect = true;
	ScaleFilter filter = ScaleFilter::pixelart;
	bool integer_scale = false; // whole multiples only (when the window is large enough)
	// Presentation
	bool vsync = true;
	int fps_cap = 0; // 0 = uncapped
	PresentBackend backend = PresentBackend::automatic;
	std::string gpu_driver;  // SDL_GPU driver (vulkan, metal, ...); empty = SDL's choice
	PresentMode present_mode = PresentMode::automatic;
	int frames_in_flight = 3; // SDL_GPU frames in flight, 1..3
	// Make the game use the remaster's resolution even if conquests.ini says
	// KeepRes=0 (which would ask for a 1024x768 display mode).
	bool force_keep_res = true;
	// Audio
	float master_volume = 1.0f;
	// Network: whether this player plays with a build that can't be compared
	// with its own (platform/host/net.h's identity).
	bool allow_uncompared_builds = false;
	// Debugging
	bool skip_intro = false;
	// Full-window blits per second the game is charged for (docs/presentation.md).
	int update_rate = 60;
};

const Config& config();
void load_config(const std::string& path);

} // namespace platform::host
