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
#include "civ3/guest/virtual.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/code.h"
#include "jgl/surface.h"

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

// The exe's engine surface (civ3::Surface), as seen by jgl.
struct EngineSurfaceLayout {
	static constexpr bool partial = true;
	civ3::vptr vtable;
	civ3::gaddr<Surface> surface;
};
static_assert(offsetof(EngineSurfaceLayout, surface) == 4);
struct EngineSurface : civ3::View<EngineSurface, EngineSurfaceLayout> {
	using View::View;
	CIV3_FIELDS(vtable, surface)
	CIV3_VIRTUAL(make, 0x00, uint32_t(int32_t, int32_t, int32_t, uint32_t))
	CIV3_VIRTUAL(release, 0x08, uint32_t())
};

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
	civ3::vptr vtable;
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

struct GraphsyLayout {
	civ3::vptr vtable;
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
	civ3::gaddr<EngineSurface> screen;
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

struct Graphsy : civ3::View<Graphsy, GraphsyLayout> {
	using View::View;
	CIV3_FIELDS(vtable, desktop_mode, saved_mode, width, height, bits, window_dc, unknown_13c, instance, window, screen)
	CIV3_VIRTUAL(delete_object, graphsy_slot::release, uint32_t(uint32_t))
	CIV3_VIRTUAL(set_mode, graphsy_slot::set_mode, uint32_t(int32_t, int32_t, int32_t))
	CIV3_VIRTUAL(keep_mode, graphsy_slot::keep_mode, uint32_t(int32_t, int32_t, int32_t, uint32_t))
	CIV3_VIRTUAL(change_mode, graphsy_slot::change_mode, uint32_t(int32_t))
	CIV3_VIRTUAL(screen_bits, 0xb0, int32_t())
	CIV3_VIRTUAL(modes, graphsy_slot::modes, GrowingArray())
	CIV3_VIRTUAL(pump_char, graphsy_slot::pump_char, uint32_t())
	CIV3_VIRTUAL(pump_message, graphsy_slot::pump_message, uint32_t())
};

JGL_GLOBAL(graphsy_object, graphsy, civ3::gaddr<Graphsy>);
JGL_GLOBAL(owned_graphsy, graphsy_owned, civ3::gaddr<Graphsy>);
JGL_GLOBAL(the_display_modes, display_modes, GrowingArray);
JGL_GLOBAL(the_display_mode_records, display_mode_records, GrowingArray);

// The display's modes (jgl::globals::display_modes), which slot 0x68 lists
// and returns, an array of Modes; and their DEVMODEA records as
// EnumDisplaySettingsA gave them (jgl::globals::display_mode_records), which
// slot 0x64 changes the display to.
inline Mode mode_at(const GrowingArray& modes, uint32_t i) {
	return civ3::Bytes(modes.elements()).at<Mode>(i * sizeof(ModeLayout));
}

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

struct EventSinkLayout {
	static constexpr bool partial = true;
	civ3::vptr vtable;
};
struct EventSink : civ3::View<EventSink, EventSinkLayout> {
	using View::View;
	CIV3_FIELDS(vtable)
	CIV3_VIRTUAL(size, sink_slot::size, uint32_t(uint32_t, uint32_t))
	CIV3_VIRTUAL(paint, sink_slot::paint, uint32_t(Rect))
	CIV3_VIRTUAL(hit_test, sink_slot::hit_test, uint32_t(int32_t, int32_t))
	CIV3_VIRTUAL(key, sink_slot::key, uint32_t(uint32_t, uint32_t))
	CIV3_VIRTUAL(character, sink_slot::character, uint32_t(uint32_t))
	CIV3_VIRTUAL(mouse_move, sink_slot::mouse_move, uint32_t(int32_t, int32_t))
	CIV3_VIRTUAL(wheel, sink_slot::wheel, uint32_t(int32_t, int32_t, int32_t))
	CIV3_VIRTUAL(left_down, sink_slot::left_down, uint32_t(uint32_t, int32_t, int32_t))
	CIV3_VIRTUAL(left_up, sink_slot::left_up, uint32_t(int32_t, int32_t))
	CIV3_VIRTUAL(right_down, sink_slot::right_down, uint32_t(uint32_t, int32_t, int32_t))
	CIV3_VIRTUAL(right_up, sink_slot::right_up, uint32_t(int32_t, int32_t))
	CIV3_VIRTUAL(activate, sink_slot::activate, uint32_t(uint32_t, uint32_t))
	CIV3_VIRTUAL(timer, sink_slot::timer, uint32_t(uint32_t))
	CIV3_VIRTUAL(network, sink_slot::network, uint32_t())
};

JGL_GLOBAL(event_sink, event_sink, civ3::gaddr<EventSink>);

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

namespace window {
uint32_t procedure(rc::Cpu& c, uint32_t window, uint32_t msg, uint32_t wparam, uint32_t lparam);
uint32_t on_palette_changed(rc::Cpu& c, uint32_t window, uint32_t changer);
} // namespace window

} // namespace jgl

JGL_NATIVE(stdcall, jgl::window::procedure, graphsy_window_procedure);
JGL_NATIVE(cdecl, jgl::window::on_palette_changed, graphsy_on_palette_changed);
