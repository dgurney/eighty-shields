// Connect the overlay to the C++ presenter and the game's registered probes.
#include "platform/host/overlay.h"

#include "civ3-overlay/src/bridge.rs.h"
#include "platform/clock.h"
#include "platform/heap.h"
#include "platform/host/autotest.h"
#include "platform/host/config.h"
#include "platform/host/display.h"
#include "platform/log.h"
#include "present_shaders.h"

#include <SDL3/SDL.h>
#include <chrono>
#include <cstdio>
#include <memory>

namespace platform::host::overlay {

namespace {
GameProbe g_probe{}; // Registered during static initialization.
const auto g_start = std::chrono::steady_clock::now();

rust::String text(const std::string& value) {
	return rust::String::lossy(value.data(), value.size());
}

native::Presenter presenter(const PresenterInfo& info) {
	return {text(info.api), text(info.device), text(info.mode)};
}

void log_sink(platform::LogLevel level, double seconds, const char* message) {
	native::push_log(static_cast<uint8_t>(level), seconds, rust::String::lossy(message));
}
}

void set_game_probe(const GameProbe& probe) { g_probe = probe; }

void init_gpu(SDL_Window* window, SDL_GPUDevice* dev, int target_format, const PresenterInfo& info) {
	native::init_gpu(window, dev, target_format, presenter(info),
	                 {overlay_vert_spv, overlay_vert_spv_size}, {overlay_frag_spv, overlay_frag_spv_size},
	                 {overlay_msl, overlay_msl_size});
	platform::set_log_sink(log_sink);
}

void init_renderer(SDL_Window* window, SDL_Renderer* renderer, const PresenterInfo& info) {
	native::init_renderer(window, renderer, presenter(info));
	platform::set_log_sink(log_sink);
}

void shutdown() {
	platform::set_log_sink(nullptr);
	native::shutdown();
}

bool visible() { return native::visible(); }
bool wants_frame() { return native::wants_frame(); }

bool build(const int* damage_xywh) {
	if (!damage_xywh) return native::build({});
	const int* d = damage_xywh;
	return native::build({d[0], d[1], d[2], d[3]});
}

void prepare_gpu(SDL_GPUCommandBuffer* cmd) { native::prepare_gpu(cmd); }
void render_gpu(SDL_GPUCommandBuffer*, SDL_GPURenderPass* pass) { native::render_gpu(pass); }
void render_renderer(SDL_Renderer*) { native::render_renderer(); }
void note_present(bool presented, double seconds) { native::note_present(presented, seconds); }

bool handle_event(const SDL_Event& ev) {
	return native::handle_event(&ev, autotest::kScriptDevice, platform::clock::deterministic());
}

namespace native {

Point window_point(int32_t x, int32_t y) {
	Point point;
	display::screen_to_window(x, y, &point.x, &point.y);
	return point;
}

DisplayFacts display_facts() {
	const auto m = display::current_mode();
	return {m.width, m.height, display::paced_rate(), config().keep_aspect, config().integer_scale};
}

RuntimeFacts runtime_facts() {
	const auto wall = std::chrono::steady_clock::now() - g_start;
	return {clock::deterministic(), clock::watching(), clock::now_us() / 1e6,
	        std::chrono::duration<double>(wall).count(), config().update_rate};
}

Probe game_probe() {
	GameInfo game{};
	if (g_probe.read) g_probe.read(game);
	return {g_probe.read != nullptr, g_probe.set_debug_mode != nullptr, game.turn,
	        game.debug_bits, game.random, game.has_holdrand, game.holdrand};
}

void set_debug_mode(bool on) { g_probe.set_debug_mode(on); }

HeapUsage heap_usage() {
	const auto usage = platform::heap::usage();
	return {usage.blocks, usage.bytes};
}

bool has_value_walk() { return autotest::value_hash() != nullptr; }

Hash hash_game() {
	Hash result{};
	if (const auto fn = autotest::value_hash()) {
		result.available = true;
		result.value = fn(nullptr, result.elsewhere);
	}
	return result;
}

rust::String dump_game(uint64_t& hash) {
	const auto fn = autotest::value_hash();
	if (!fn) return {};
	const auto close = [](std::FILE* f) { std::fclose(f); };
	const std::unique_ptr<std::FILE, decltype(close)> file(std::tmpfile(), close);
	if (!file) {
		PLATFORM_WARN("overlay: no temporary file for the value dump");
		return {};
	}
	uint64_t elsewhere = 0;
	hash = fn(file.get(), elsewhere);
	const long size = std::ftell(file.get());
	if (size <= 0 || std::fseek(file.get(), 0, SEEK_SET) != 0) return {};
	std::string contents(static_cast<size_t>(size), '\0');
	if (std::fread(contents.data(), 1, contents.size(), file.get()) != contents.size()) return {};
	return text(contents);
}

rust::String state_report() { return text(autotest::state_report()); }

uint8_t log_level() { return static_cast<uint8_t>(platform::log_level()); }
void set_log_level(uint8_t level) { platform::set_log_level(static_cast<platform::LogLevel>(level)); }

void render_warning(rust::Str error) {
	PLATFORM_WARN("overlay: %.*s", static_cast<int>(error.size()), error.data());
}

}
}
