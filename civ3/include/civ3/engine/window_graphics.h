// The window operations on the graphics object that the engine gets from jgl.
#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/guest/override.h"
#include "civ3/engine/regions.h"

namespace civ3::engine {

// jgl's graphics system and surfaces, as the windows use them.
using WindowGraphics = jgl::Graphsy;
using WindowSurface = jgl::Surface;

// The window's event sink, which jgl's window procedure calls.
struct WindowEventSink : jgl::EventSink {
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	uint32_t size(uint32_t width, uint32_t height) override;
	uint32_t paint(jgl::Rect* area) override;
	uint32_t hit_test(int32_t x, int32_t y) override;
	uint32_t key(uint32_t key, uint32_t down) override;
	uint32_t character(uint32_t character) override;
	uint32_t mouse_move(int32_t x, int32_t y) override;
	uint32_t wheel(int32_t delta, int32_t x, int32_t y) override;
	uint32_t left_down(uint32_t twice, int32_t x, int32_t y) override;
	uint32_t left_up(int32_t x, int32_t y) override;
	uint32_t right_down(uint32_t twice, int32_t x, int32_t y) override;
	uint32_t right_up(int32_t x, int32_t y) override;
	uint32_t activate(uint32_t state, uint32_t minimized) override;
	uint32_t timer(void* timer) override;
	uint32_t network() override;
	CIV3_FIELDS(vtable)

	uint32_t paint_rect(civ3::UiRect* rect);
	Word on_timer(civ3::EngineTimer* timer);
	void on_network();
	uint32_t set_size(int32_t width, int32_t height);
};

} // namespace civ3::engine
