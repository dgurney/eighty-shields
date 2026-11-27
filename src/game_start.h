#pragma once

namespace rc { struct Cpu; }

// Shared process initialisation for the game and its rules harness.
rc::Cpu& initialize_game_process();
void initialize_game_objects(rc::Cpu& c);
[[noreturn]] void start_game(rc::Cpu& c);
