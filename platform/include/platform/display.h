// The display the game sees: its modes, a change of mode and the way back,
// and its palettes. The Win32 functions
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
#include <optional>
#include <span>

#include <cstddef>
#include <cstdint>

namespace platform::display {

struct ModeRecord {
	uint8_t device_name[32];
	uint16_t spec_version;
	uint16_t driver_version;
	uint16_t size;
	uint16_t driver_extra;
	uint32_t fields; // the DM_ bits of the fields it gives
	uint8_t unknown_2c[0x3c]; // the printers' fields
	uint32_t bits;
	uint32_t width;
	uint32_t height;
	uint32_t display_flags;
	uint32_t frequency;
	uint8_t unknown_7c[0x18]; // the ICM fields
};
static_assert(offsetof(ModeRecord, size) == 36);
static_assert(offsetof(ModeRecord, fields) == 40);
static_assert(offsetof(ModeRecord, bits) == 104);
static_assert(offsetof(ModeRecord, width) == 108);
static_assert(offsetof(ModeRecord, height) == 112);
static_assert(offsetof(ModeRecord, frequency) == 120);
static_assert(sizeof(ModeRecord) == 0x94);

// EnumDisplaySettingsA's indexes of the mode the display is in and of the
// desktop's, besides the offered modes' from 0.
inline constexpr uint32_t current_mode = 0xffffffff, desktop_mode = 0xfffffffe;
// The display's mode of `index` written to the DEVMODEA record at `record`,
// as far as the size it declares where that is a DEVMODEA's (124, 148 or 156
// bytes), else to its display frequency, declaring that (124): false past
// the last offered mode. Makes the display first where it is not yet.
bool describe(uint32_t index, ModeRecord* record);
// The display changed to the mode the record at `record` asks for (the
// current mode with the fields it gives; `flags` ChangeDisplaySettingsA's
// CDS_ ones): 0, or DISP_CHANGE_BADMODE (-2) where the display offers no such
// mode. A null record, or one that declares no DEVMODEA's size (on some paths
// the game passes one that nothing filled in), takes the desktop's mode back.
int32_t change(const ModeRecord* record, uint32_t flags);

// The game's resolution following the window. A window resize (or a script's
// `resize` step) marks a new size as wanted and posts WM_DISPLAYCHANGE to
// wake a waiting game; nothing changes until the game, at a point where
// nothing on its screen depends on the old size, calls refit.
struct Size {
	uint32_t width, height;
};
// Cheap; whether refit may have a new size.
bool fit_wanted();
// The display's desktop and current modes changed to the size wanted, which
// it returns, with a new screen buffer and the mouse kept inside it; nothing
// where the size is unchanged or there is no display. Main thread only.
std::optional<Size> refit();

// A palette made of the LOGPALETTE at `logpalette`, and its deletion. The
// game's display is 16 bits deep, where palettes change no pixel.
struct PaletteEntry { uint8_t red, green, blue, flags; };
uint32_t make_palette(std::span<const std::byte> entries);
uint32_t animate_palette(uint32_t palette, uint32_t first, std::span<const std::byte> entries);
bool delete_palette(uint32_t palette);

} // namespace platform::display
