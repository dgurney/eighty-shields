// jgl.dll's state shared across files and layers.
#pragma once

#include "jgl/font.h"
#include "jgl/graphsy.h"
#include "jgl/palette.h"
#include "jgl/sprite.h"

namespace jgl {

// One object, zero-filled before the game starts; each member is named after
// its original symbol and registered under its address.
struct JglState {
	// 1 while the fonts' measuring context is open (graphsy slots 0xb8 to 0xbc),
	// where the original keeps that context, a memory DC.
	uint32_t fonts_measuring;
	civ3::gaddr<Graphsy> graphsy;
	civ3::storage_t<GrowingArray> display_modes;
	civ3::gaddr<EventSink> event_sink;
	civ3::gaddr<PaletteHolder> global_palette_holder;
	// 1 while graphsy's global palette is made (0x1003d220, released by
	// 0x1003d350), where the original keeps the Windows palette it makes of the
	// system colours. Windows palettes change no pixel of the game's 16-bit
	// display, so the platform makes none.
	uint32_t global_palette_made;
	int32_t sprite_scale_x;
	int32_t sprite_scale_y;
	int32_t sprite_scale_unit;
};
inline JglState jgl_state;

JGL_SHARED(fonts_measuring, jgl_state, fonts_measuring, uint32_t);
JGL_SHARED(graphsy_object, jgl_state, graphsy, civ3::gaddr<Graphsy>);
JGL_SHARED(the_display_modes, jgl_state, display_modes, GrowingArray);
JGL_SHARED(event_sink, jgl_state, event_sink, civ3::gaddr<EventSink>);
JGL_SHARED(global_palette_holder, jgl_state, global_palette_holder, civ3::gaddr<PaletteHolder>);
JGL_SHARED(global_palette_made, jgl_state, global_palette_made, uint32_t);
JGL_SHARED_INIT(sprite_scale_x, jgl_state, sprite_scale_x, int32_t, 1);
JGL_SHARED_INIT(sprite_scale_y, jgl_state, sprite_scale_y, int32_t, 1);
JGL_SHARED_INIT(sprite_scale_unit, jgl_state, sprite_scale_unit, int32_t, 1);

} // namespace jgl
