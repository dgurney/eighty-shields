#pragma once

#include <cstdint>
#include "rust/cxx.h"

namespace platform::host::overlay::native {

struct DisplayFacts;
struct RuntimeFacts;
struct Probe;
struct HeapUsage;
struct Point;

Point window_point(int32_t x, int32_t y);
DisplayFacts display_facts();
RuntimeFacts runtime_facts();
Probe game_probe();
void set_debug_mode(bool on);
HeapUsage heap_usage();
uint8_t log_level();
void set_log_level(uint8_t level);
void render_warning(rust::Str error);
void install_log_sink(bool enabled);

}
