#pragma once

#include <cstdint>
#include "rust/cxx.h"

struct SDL_Window;
struct SDL_Renderer;
struct SDL_GPUDevice;
struct SDL_GPUCommandBuffer;
struct SDL_GPURenderPass;
union SDL_Event;

namespace platform::host::overlay::native {

struct DisplayFacts;
struct RuntimeFacts;
struct Probe;
struct HeapUsage;
struct Hash;
struct Point;

Point window_point(int32_t x, int32_t y);
DisplayFacts display_facts();
RuntimeFacts runtime_facts();
Probe game_probe();
void set_debug_mode(bool on);
HeapUsage heap_usage();
bool has_value_walk();
Hash hash_game();
rust::String dump_game(uint64_t& hash);
rust::String state_report();
uint8_t log_level();
void set_log_level(uint8_t level);
void render_warning(rust::Str error);
void install_log_sink(bool enabled);

}
