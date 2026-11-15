#pragma once

namespace rc { struct Cpu; }

// Native process entry; the baseline still starts at the original CRT entry.
[[noreturn]] void start_game(rc::Cpu& c);
