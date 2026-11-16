// The display the game sees: its modes, the change of one and the way back
// to the desktop's, and its palettes. The HLE implements it (the virtual
// display, hle/src/display.cpp, and hle/src/user32.cpp), and its Win32
// functions (EnumDisplaySettingsA, ChangeDisplaySettingsA, CreatePalette)
// are adapters on it.
//
// jgl.dll keeps the modes it saves as Windows' DEVMODEA records in its
// object, which the record functions write and read as those Win32
// functions do: the record is jgl's memory, and how much of it a write
// covers is what the record declares.
#pragma once

#include <cstdint>
#include <optional>

namespace rc { struct Cpu; }

namespace platform::display {

struct Mode {
	uint32_t width = 0, height = 0, bits = 0, frequency = 0;
};

// The mode the display is in. This and the two below make the display
// first where it is not yet, as EnumDisplaySettingsA does.
Mode current(rc::Cpu& c);
// The mode the display had before the game changed it, which `restore`
// returns to.
Mode desktop(rc::Cpu& c);
// The `index`th of the modes the display offers, none past the last.
std::optional<Mode> offered(rc::Cpu& c, uint32_t index);
// The display changed to the mode: false where it offers no mode of that
// size and depth (a depth of 0 takes any).
bool set(rc::Cpu& c, const Mode& m);
// The desktop's mode back.
void restore(rc::Cpu& c);

// The mode written to the DEVMODEA record at `record` (EnumDisplaySettingsA's):
// as far as the size it declares where that is a DEVMODEA's (124, 148 or
// 156 bytes), else to its display frequency, declaring that (124).
void write_record(rc::Cpu& c, uint32_t record, const Mode& m);
// The mode the record at `record` asks for (ChangeDisplaySettingsA's): the
// current mode with the fields it gives, none where it declares no
// DEVMODEA's size (on some paths the game passes one that nothing filled in).
std::optional<Mode> read_record(rc::Cpu& c, uint32_t record);
// The mode the record at `record` holds: its depth, size and refresh rate,
// whatever fields it declares.
Mode record_mode(rc::Cpu& c, uint32_t record);

// A palette made of the LOGPALETTE at `logpalette`, and its deletion. The
// game's display is 16 bits deep, where palettes change no pixel.
uint32_t make_palette(rc::Cpu& c, uint32_t logpalette);
bool delete_palette(rc::Cpu& c, uint32_t palette);

} // namespace platform::display
