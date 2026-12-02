// Connect the Rust overlay to the game's registered probes and host APIs.
#include "platform/host/overlay.h"

#include "civ3-overlay/src/bridge.rs.h"
#include "platform/clock.h"
#include "platform/heap.h"
#include "platform/host/config.h"
#include "platform/host/display.h"
#include "platform/log.h"

namespace platform::host::overlay {

namespace {
GameProbe g_probe{}; // Registered during static initialization.

void log_sink(platform::LogLevel level, double seconds, const char* message) {
	native::push_log(static_cast<uint8_t>(level), seconds, rust::String::lossy(message));
}
}

void set_game_probe(const GameProbe& probe) { g_probe = probe; }

namespace native {

Point window_point(int32_t x, int32_t y) {
	Point point;
	display::screen_to_window(x, y, &point.x, &point.y);
	return point;
}

DisplayFacts display_facts() {
	const auto m = display::current_mode();
	return {m.width, m.height, config().keep_aspect, config().integer_scale};
}

RuntimeFacts runtime_facts() { return {clock::deterministic(), clock::watching()}; }

Probe game_probe() {
	GameInfo game{};
	if (g_probe.read) g_probe.read(game);
	return {g_probe.read != nullptr, g_probe.set_debug_mode != nullptr, game.turn, game.debug_bits};
}

void set_debug_mode(bool on) { g_probe.set_debug_mode(on); }

HeapUsage heap_usage() {
	const auto usage = platform::heap::usage();
	return {usage.blocks, usage.bytes};
}

uint8_t log_level() { return static_cast<uint8_t>(platform::log_level()); }
void set_log_level(uint8_t level) { platform::set_log_level(static_cast<platform::LogLevel>(level)); }

void install_log_sink(bool enabled) { platform::set_log_sink(enabled ? log_sink : nullptr); }

void render_warning(rust::Str error) {
	PLATFORM_WARN("overlay: %.*s", static_cast<int>(error.size()), error.data());
}

}
}
