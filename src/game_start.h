#pragma once

namespace rc { struct Cpu; }

// Native process entry; the baseline still starts at the original CRT entry.
void initialize_game_objects(rc::Cpu& c);
[[noreturn]] void start_game(rc::Cpu& c);
