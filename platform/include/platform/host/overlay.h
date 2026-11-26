// The debug overlay (Dear ImGui): windows over the presented game, toggled
// with the key left of 1 (` on US keyboards, § on Nordic ones), for looking
// at the platform, the runtime and the game's state while it runs.
//
// It lives in the presentation: the presenters draw it after the game's
// screen, on the game's thread, where reading guest memory races nothing.
// It reads; the one thing it writes is the game's own debug mode, and not in
// deterministic mode. It takes input only from the host's devices, never the
// script's, and in deterministic mode keeps all of the host's input while it
// is open, so a scripted session plays the same game with it open or not.
// Screenshots (`shot`, F12) read the game's screen and `pshot` draws without
// it, so neither shows it.
//
// Built with CIV3_DEBUG_OVERLAY (on by default, off in CIV3_RELEASE builds);
// without it these are no-ops.
#pragma once

#include <cstdint>
#include <string>

struct SDL_Window;
struct SDL_Renderer;
struct SDL_GPUDevice;
struct SDL_GPUCommandBuffer;
struct SDL_GPURenderPass;
union SDL_Event;

namespace platform::host::overlay {

// What the game's side (civ3/state/debug_probe.cpp, which knows the typed
// views) tells the overlay.
struct GameInfo {
	int32_t turn;
	uint32_t debug_bits;
	uint32_t random;   // the game's generator's state (Game::random)
	bool has_holdrand; // the main thread's C runtime data block exists
	uint32_t holdrand; // the C runtime's rand state
};
struct GameProbe {
	void (*read)(GameInfo& out);
	void (*set_debug_mode)(bool on); // bits 4 and 8, as the game's toggle sets them
};

// What the presenter is, for the Display section; an empty field is unknown.
struct PresenterInfo {
	std::string api;    // "SDL_GPU metal", "SDL_Renderer opengl"
	std::string device; // the GPU and its driver
	std::string mode;   // how frames reach the screen
};

#ifdef CIV3R_DEBUG_OVERLAY

void set_game_probe(const GameProbe& probe);

// The presenters' calls. init_* after the backend is set up; shutdown before
// it is torn down.
void init_gpu(SDL_Window* window, SDL_GPUDevice* dev, int target_format, const PresenterInfo& info);
void init_renderer(SDL_Window* window, SDL_Renderer* renderer, const PresenterInfo& info);
void shutdown();
bool visible();
// Whether present() should draw although the screen did not change: the
// overlay is open and its last frame is old enough.
bool wants_frame();
// Builds this frame's windows; the damaged rectangle of the screen that is
// being presented, if any, for the damage view. Returns whether there is
// anything to draw.
bool build(const int* damage_xywh);
// SDL_GPU: prepare uploads (before the render pass), then draw inside it.
void prepare_gpu(SDL_GPUCommandBuffer* cmd);
void render_gpu(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass);
void render_renderer(SDL_Renderer* renderer);

// For the performance window: a call to display::present() that reached the
// presenter took `seconds` and presented (or found no swapchain image free).
void note_present(bool presented, double seconds);

// The toggle key and the overlay's own input. Returns true if the event is
// the overlay's and must not reach the game.
bool handle_event(const SDL_Event& ev);

#else

inline void set_game_probe(const GameProbe&) {}
inline void init_gpu(SDL_Window*, SDL_GPUDevice*, int, const PresenterInfo&) {}
inline void init_renderer(SDL_Window*, SDL_Renderer*, const PresenterInfo&) {}
inline void shutdown() {}
inline bool visible() { return false; }
inline bool wants_frame() { return false; }
inline bool build(const int*) { return false; }
inline void prepare_gpu(SDL_GPUCommandBuffer*) {}
inline void render_gpu(SDL_GPUCommandBuffer*, SDL_GPURenderPass*) {}
inline void render_renderer(SDL_Renderer*) {}
inline void note_present(bool, double) {}
inline bool handle_event(const SDL_Event&) { return false; }

#endif

} // namespace platform::host::overlay
