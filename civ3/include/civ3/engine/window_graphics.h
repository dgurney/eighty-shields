// The window operations on the graphics object that the engine gets from jgl.
#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/guest/override.h"
#include "civ3/guest/virtual.h"
#include "civ3/ui/regions.h"

namespace civ3::engine {

struct WindowGraphicsLayout {
	static constexpr bool partial = true;
	vptr vtable;
};

struct WindowEventSinkLayout {
	static constexpr bool partial = true;
	vptr vtable;
};

struct WindowEventSink : View<WindowEventSink, WindowEventSinkLayout> {
	using View::View;
	CIV3_FIELDS(vtable)
};

CIV3_GLOBAL(window_event_sink, window_jgl_hook, WindowEventSink);
CIV3_GLOBAL(pending_surface, window_pending_surface, Surface);
CIV3_GLOBAL(screen_surface, window_screen_surface, Surface);

struct WindowGraphics : View<WindowGraphics, WindowGraphicsLayout> {
	using View::View;
	CIV3_VIRTUAL(initialize, 0x04, uint32_t(WindowEventSink, gaddr<const char>, Surface, uint32_t))
	CIV3_VIRTUAL(shutdown, 0x08, void())
	CIV3_VIRTUAL(release, 0x0c, void())
	CIV3_VIRTUAL(start, 0x10, uint32_t())
	// graphsy_window at 0x1003be80 is slot 0x20.
	CIV3_VIRTUAL(window_handle, 0x20, uint32_t())
	CIV3_VIRTUAL(instance, jgl_object::instance, uint32_t())
	CIV3_VIRTUAL(switch_mode, 0x6c, uint32_t(uint32_t, uint32_t))
	CIV3_VIRTUAL(restore_mode, 0x70, uint32_t())
	CIV3_VIRTUAL(set_mode, 0x58, uint32_t(uint32_t, uint32_t, uint32_t))
	CIV3_VIRTUAL(set_mode_refresh, 0x5c, uint32_t(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t))
	CIV3_VIRTUAL(keep_mode, 0x60, uint32_t(uint32_t, uint32_t, uint32_t, uint32_t))
	CIV3_VIRTUAL(width, 0xa8, uint32_t())
	CIV3_VIRTUAL(height, 0xac, uint32_t())
	// The message pump entries at 0x1003d430–0x1003d8a0.
	CIV3_VIRTUAL(pump_frame, 0x124, uint32_t())
	CIV3_VIRTUAL(pump_message, 0x128, uint32_t())
	CIV3_VIRTUAL(pump_other, 0x12c, uint32_t())
	CIV3_VIRTUAL(pump_paint, 0x130, uint32_t())
	CIV3_VIRTUAL(pump_key, 0x134, uint32_t())
	CIV3_VIRTUAL(pump_mouse, 0x13c, uint32_t())
	CIV3_VIRTUAL(discard_keys, 0x148, void())
	CIV3_VIRTUAL(discard_mouse, 0x14c, void())
	CIV3_VIRTUAL(pump_timers, 0x150, uint32_t())
	CIV3_VIRTUAL(present, 0xa4, void(UiRect))
	// SetWindowPos, ScreenToClient, and GetWindowRect in the graphics vtable.
	CIV3_VIRTUAL(place_window, 0x28, void(uint32_t, uint32_t, uint32_t, uint32_t))
	CIV3_VIRTUAL(screen_to_client, 0x2c, void(gaddr<int32_t>, gaddr<int32_t>))
	CIV3_VIRTUAL(window_rect, 0x38, void(UiRect))
	CIV3_VIRTUAL(invalidate_window, 0x30, uint32_t(UiRect))
};

CIV3_GLOBAL(window_graphics, jgl, gaddr<WindowGraphics>);

struct WindowSurfaceLayout {
	static constexpr bool partial = true;
	vptr vtable;
};

struct WindowSurface : View<WindowSurface, WindowSurfaceLayout> {
	using View::View;
	// jgl's surface_get_bounds and surface_bounds are adjacent slots.
	CIV3_VIRTUAL(get_bounds, 0xd0, void(UiRect))
	CIV3_VIRTUAL(bounds, 0xd4, UiRect())
	// The dimensions and clip copy in jgl/include/jgl/surface.h.
	CIV3_VIRTUAL(width, 0xd8, uint32_t())
	CIV3_VIRTUAL(height, 0xdc, uint32_t())
	CIV3_VIRTUAL(get_clip, 0xc8, uint32_t(UiRect))
	CIV3_VIRTUAL(clear_colour, 0xc0, uint32_t())
};

} // namespace civ3::engine
