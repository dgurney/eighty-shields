// jgl.dll's library object, graphsy (vtable 0x100685f8, 86 slots, 0x14c
// bytes): the one object the exe gets from the export get_graphsy_object_ptr
// (0x1003b290) and keeps in its global `jgl` (0x00cab2cc), and calls through
// its vtable (civ3/include/civ3/engine/pcx.h's jgl_object names some slots).
// It owns the game's window, the display's modes, the message pumps, the
// presentation of the screen surface, the making and deleting of jgl's other
// objects, the measuring DC of the fonts and the global palette. What it does
// with Windows is the platform's (platform/window.h, display.h, text.h).
#pragma once

#include "civ3/guest/jgl_override.h"
#include "civ3/guest/view.h"

#include <cstddef>
#include <cstdint>

namespace jgl {

// A DEVMODEA as jgl.dll declares it, without the panning fields (0x94
// bytes): the record of a mode that the display writes and reads
// (platform/display.h), as far as the size it declares.
struct DevModeLayout {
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
static_assert(offsetof(DevModeLayout, size) == 36);
static_assert(offsetof(DevModeLayout, fields) == 40);
static_assert(offsetof(DevModeLayout, bits) == 104);
static_assert(offsetof(DevModeLayout, width) == 108);
static_assert(offsetof(DevModeLayout, height) == 112);
static_assert(offsetof(DevModeLayout, frequency) == 120);
static_assert(sizeof(DevModeLayout) == 0x94);
struct DevMode : civ3::View<DevMode, DevModeLayout> {
	using View::View;
	CIV3_FIELDS(device_name, spec_version, driver_version, size, driver_extra, fields, unknown_2c, bits, width, height,
	            display_flags, frequency, unknown_7c)
};
inline constexpr uint32_t devmode_size = sizeof(DevModeLayout);

// The fields a change of mode gives (DM_BITSPERPEL, DM_PELSWIDTH,
// DM_PELSHEIGHT, DM_DISPLAYFREQUENCY), and its CDS_FULLSCREEN: for the game's
// run, not kept in the registry.
namespace devmode_field {
inline constexpr uint32_t bits = 0x40000, width = 0x80000, height = 0x100000, frequency = 0x400000;
} // namespace devmode_field
inline constexpr uint32_t change_for_run = 4;

struct GraphsyLayout {
	uint32_t vtable;
	// The mode the display was in when slot 0x64 (0x1003b9e0) changed it,
	// which only that slot writes; Shutdown changes back to it.
	civ3::embed<DevMode> desktop_mode;
	// The mode slot 0x6c saved before its change, which slot 0x70 restores.
	// Nothing sets its dmSize, so EnumDisplaySettingsA writes it to its
	// display frequency (124 bytes) and declares that much.
	civ3::embed<DevMode> saved_mode;
	// The screen's, as the slots 0xa8, 0xac and 0xb0 report them.
	int32_t width;
	int32_t height;
	int32_t bits;
	// The window's own DC (CS_OWNDC), which Present copies the screen into.
	uint32_t window_dc;
	uint32_t unknown_13c; // nothing sets it
	uint32_t instance;    // the exe's module (GetModuleHandleA(NULL))
	uint32_t window;
	// The exe's screen surface (window_screen_surface, vtable 0x006711d0),
	// which Init's third argument gives: its slot 0x00 makes its jgl surface
	// (width, height, bits, 1), slot 0x08 releases it, and +0x04 holds it.
	uint32_t screen;
};
static_assert(offsetof(GraphsyLayout, desktop_mode) == 0x4);
static_assert(offsetof(GraphsyLayout, saved_mode) == 0x98);
static_assert(offsetof(GraphsyLayout, width) == 0x12c);
static_assert(offsetof(GraphsyLayout, height) == 0x130);
static_assert(offsetof(GraphsyLayout, bits) == 0x134);
static_assert(offsetof(GraphsyLayout, window_dc) == 0x138);
static_assert(offsetof(GraphsyLayout, instance) == 0x140);
static_assert(offsetof(GraphsyLayout, window) == 0x144);
static_assert(offsetof(GraphsyLayout, screen) == 0x148);
static_assert(sizeof(GraphsyLayout) == 0x14c);

struct Graphsy : civ3::View<Graphsy, GraphsyLayout> {
	using View::View;
	CIV3_FIELDS(vtable, desktop_mode, saved_mode, width, height, bits, window_dc, unknown_13c, instance, window, screen)
};

// The slots of graphsy's vtable that its own code calls, thiscall.
namespace graphsy_slot {
inline constexpr uint32_t release = 0x00;      // (flags): destroyed, and freed for bit 0
inline constexpr uint32_t set_mode = 0x58;     // (width, height, bits): the best refresh rate up to 75 Hz
inline constexpr uint32_t keep_mode = 0x60;    // (width, height, bits, keep)
inline constexpr uint32_t change_mode = 0x64;  // (index): the mode of that index of the list, 0x1003b9e0
inline constexpr uint32_t modes = 0x68;        // (): the list of the display's modes, 0x1003b560
inline constexpr uint32_t pump_char = 0x138;   // (): a character's message taken off the queue and handled, 1, or 0 for none
inline constexpr uint32_t pump_message = 0x128; // (): a message taken off the queue and handled, 1, or 0 for none
} // namespace graphsy_slot

// The display's modes as slot 0x68 lists them: each one's width, height,
// bits and refresh rate (the width once more at +0x08, which nothing reads).
struct ModeLayout {
	int32_t width;
	int32_t height;
	int32_t width_again;
	int32_t bits;
	int32_t frequency;
};
static_assert(sizeof(ModeLayout) == 0x14);
struct Mode : civ3::View<Mode, ModeLayout> {
	using View::View;
	CIV3_FIELDS(width, height, width_again, bits, frequency)
};

// A growing array, three of jgl's static objects (0x10070ef4, 0x10070f08
// and 0x10070f1c, which its static initializers make): its elements, how
// many it has room for and holds, and by how many its room grows when full.
struct GrowingArrayLayout {
	uint32_t vtable;
	civ3::gaddr<void> elements;
	int32_t capacity;
	int32_t count;
	int32_t growth;
};
static_assert(offsetof(GrowingArrayLayout, elements) == 0x4);
static_assert(offsetof(GrowingArrayLayout, count) == 0xc);
static_assert(sizeof(GrowingArrayLayout) == 0x14);
struct GrowingArray : civ3::View<GrowingArray, GrowingArrayLayout> {
	using View::View;
	CIV3_FIELDS(vtable, elements, capacity, count, growth)
};

// The display's modes (jgl::globals::display_modes), which slot 0x68 lists
// and returns, an array of Modes; and their DEVMODEA records as
// EnumDisplaySettingsA gave them (jgl::globals::display_mode_records), which
// slot 0x64 changes the display to.
inline Mode mode_at(const GrowingArray& modes, uint32_t i) {
	return Mode(modes.mem, modes.elements().get() + i * static_cast<uint32_t>(sizeof(ModeLayout)));
}

// The slots of the exe's screen surface (Init's third argument) that graphsy
// calls, thiscall.
namespace screen_slot {
inline constexpr uint32_t make = 0x00;    // (width, height, bits, 1): its jgl surface made that size
inline constexpr uint32_t release = 0x08; // (): its jgl surface released
} // namespace screen_slot

// The slots of the exe's event sink (vtable 0x0067138c,
// civ3/engine/event_sink.cpp), the first argument of Init, which the window
// procedure calls, thiscall.
namespace sink_slot {
inline constexpr uint32_t size = 0x00;        // (width, height)
inline constexpr uint32_t paint = 0x04;       // (RECT): the area to paint
inline constexpr uint32_t hit_test = 0x08;    // (x, y): WM_NCHITTEST's result
inline constexpr uint32_t key = 0x0c;         // (key, down)
inline constexpr uint32_t character = 0x10;   // (character)
inline constexpr uint32_t mouse_move = 0x14;  // (x, y)
inline constexpr uint32_t wheel = 0x18;       // (delta, x, y)
inline constexpr uint32_t left_down = 0x1c;   // (double, x, y)
inline constexpr uint32_t left_up = 0x20;     // (x, y)
inline constexpr uint32_t right_down = 0x24;  // (double, x, y)
inline constexpr uint32_t right_up = 0x28;    // (x, y)
inline constexpr uint32_t activate = 0x2c;    // (state, minimized): WM_ACTIVATE's
inline constexpr uint32_t timer = 0x30;       // (timer): an engine timer's message, 0x401
inline constexpr uint32_t network = 0x34;     // (): the old network layer's message, 0x402
} // namespace sink_slot

// The slots of a jgl surface that Present calls, thiscall.
namespace present_slot {
inline constexpr uint32_t hold_dc = 0x28;     // (): its DC, held once more
inline constexpr uint32_t release_dc = 0x2c;  // (count): as many holds undone
inline constexpr uint32_t bounds = 0xd4;      // (): its bounds' RECT
inline constexpr uint32_t set_palette = 0xec; // (palette)
} // namespace present_slot

// Windows' messages that the window procedure and the pumps handle.
namespace message {
inline constexpr uint32_t size = 0x0005, activate = 0x0006, paint = 0x000f, copy_data = 0x004a, hit_test = 0x0084;
inline constexpr uint32_t key_down = 0x0100, key_up = 0x0101, character = 0x0102, sys_key_down = 0x0104,
                          sys_key_up = 0x0105, last_key = 0x0108, sys_command = 0x0112;
inline constexpr uint32_t mouse_move = 0x0200, left_down = 0x0201, left_up = 0x0202, left_double = 0x0203,
                          right_down = 0x0204, right_up = 0x0205, right_double = 0x0206, wheel = 0x020a;
inline constexpr uint32_t power = 0x0218, query_new_palette = 0x030f, palette_changed = 0x0311;
// The engine's timers' messages (WM_USER + 1) and the old network layer's.
inline constexpr uint32_t timer = 0x0401, network = 0x0402;
} // namespace message

} // namespace jgl
