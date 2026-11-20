// The display the game sees: its modes, a change of mode and the way back,
// and its palettes. The HLE implements it (the virtual display,
// hle/src/display.cpp, and hle/src/user32.cpp), and its Win32 functions
// (EnumDisplaySettingsA, ChangeDisplaySettingsA, CreatePalette) are adapters
// on it; the tester's definitions (tools/tester/platform/display.cpp) call
// the stubs of those functions, so that the overrides suite's tests of
// jgl.dll see one display either way.
//
// jgl.dll keeps the modes as Windows' DEVMODEA records in its own memory
// (its object's saved modes, its list of the display's modes), which a mode
// is written into and a change of mode read from: how much of one a write
// covers is what the record declares.
#pragma once

#include <cstdint>

namespace rc { struct Cpu; }

namespace platform::display {

// EnumDisplaySettingsA's indexes of the mode the display is in and of the
// desktop's, besides the offered modes' from 0.
inline constexpr uint32_t current_mode = 0xffffffff, desktop_mode = 0xfffffffe;
// The display's mode of `index` written to the DEVMODEA record at `record`,
// as far as the size it declares where that is a DEVMODEA's (124, 148 or 156
// bytes), else to its display frequency, declaring that (124): false past
// the last offered mode. Makes the display first where it is not yet.
bool describe(rc::Cpu& c, uint32_t index, uint32_t record);
// The display changed to the mode the record at `record` asks for (the
// current mode with the fields it gives; `flags` ChangeDisplaySettingsA's
// CDS_ ones): 0, or DISP_CHANGE_BADMODE (-2) where the display offers no such
// mode. A null record, or one that declares no DEVMODEA's size (on some paths
// the game passes one that nothing filled in), takes the desktop's mode back.
int32_t change(rc::Cpu& c, uint32_t record, uint32_t flags);

// A palette made of the LOGPALETTE at `logpalette`, and its deletion. The
// game's display is 16 bits deep, where palettes change no pixel.
uint32_t make_palette(rc::Cpu& c, uint32_t logpalette);
uint32_t animate_palette(rc::Cpu& c, uint32_t palette, uint32_t first, uint32_t count, uint32_t entries);
bool delete_palette(rc::Cpu& c, uint32_t palette);

} // namespace platform::display
