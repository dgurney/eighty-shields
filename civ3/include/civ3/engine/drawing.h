// The engine's drawing objects.
#pragma once

#include "civ3/engine/pcx.h"

namespace civ3 {

struct BitmapQuadLayout {
	uint8_t blue, green, red, reserved;
};
static_assert(sizeof(BitmapQuadLayout) == 4);
struct BitmapQuad : View<BitmapQuad, BitmapQuadLayout> {
	using View::View;
	CIV3_FIELDS(blue, green, red, reserved)
};

struct BitmapInfoLayout {
	uint8_t header[40];
	embed<BitmapQuad> colors[256];
};
static_assert(offsetof(BitmapInfoLayout, colors) == 40);
struct BitmapInfo : View<BitmapInfo, BitmapInfoLayout> {
	using View::View;
	CIV3_FIELDS(colors)
};

struct JglFont : View<JglFont, JglObjectLayout> {
	using View::View;
	CIV3_VIRTUAL(create_file, 4, uint32_t(gaddr<const char>, gaddr<const char>, uint32_t, uint32_t))
	CIV3_VIRTUAL(create, 8, uint32_t(gaddr<const char>, uint32_t, uint32_t))
	CIV3_VIRTUAL(text_width, 0x10, uint32_t(gaddr<const char>, uint32_t))
};

struct DrawingFontLayout {
	vptr vtable;
	gaddr<JglFont> jgl_font;
	int32_t extra_height;              // -1 uses line_height, otherwise baseline_height + this
	int32_t line_height;               // tmHeight + tmExternalLeading
	int32_t baseline_height;           // tmAscent - tmInternalLeading
	int32_t internal_leading;
	int32_t ascent;
	int32_t descent;
};
// Original DrawingFontLayout.jgl_font = 4.
// Original DrawingFontLayout.extra_height = 8.
// Original DrawingFontLayout.line_height = 12.
// Original DrawingFontLayout.baseline_height = 16.
// Original DrawingFontLayout size = 0x20.
struct DrawingFont : View<DrawingFont, DrawingFontLayout> {
	using View::View;
	CIV3_VIRTUAL(delete_fonts, 0, void(uint32_t))
	CIV3_FIELDS(vtable, jgl_font, extra_height, line_height, baseline_height, internal_leading, ascent, descent)
};

} // namespace civ3

namespace civ3 {
CIV3_GLOBAL(primary_palette, palette_primary, Palette);
CIV3_GLOBAL(secondary_palette, palette_secondary, Palette);

struct PaletteListItemLayout {
	vptr vbtable;
	gaddr<Palette> palette;
	embed<ArenaVirtualBase> base;
};
// Original PaletteListItemLayout.palette = 4.
// Original PaletteListItemLayout.base = 8.
// Original PaletteListItemLayout size = 0x10.
struct PaletteListItem : View<PaletteListItem,PaletteListItemLayout> {
	using View::View;
	static PaletteListItem from_arena_base(ArenaVirtualBase base) {
		return civ3::containing<PaletteListItem>(base, static_cast<uint32_t>(offsetof(PaletteListItemLayout, base)));
	}
	CIV3_FIELDS(vbtable,palette,base)
};
} // namespace civ3

namespace civ3 {
struct DrawingFontTableLayout {
	vptr vtable;
	int32_t count;
	int32_t step;
	int32_t maximum;
	int32_t minimum;
	gaddr<DrawingFont> fonts;
};
// Original DrawingFontTableLayout.fonts = 0x14.
// Original DrawingFontTableLayout size = 0x18.
struct DrawingFontTable : View<DrawingFontTable,DrawingFontTableLayout> {
	using View::View;
	CIV3_FIELDS(vtable,count,step,maximum,minimum,fonts)
};
} // namespace civ3

namespace civ3 {
struct LineRendererLayout {
	vptr vtable;
	uint8_t nt_dib_order, active;
	uint8_t pad[2];
	uint32_t context;
	uint32_t mode;
	float rgba[4];
};
// Original LineRendererLayout.context = 8.
// Original LineRendererLayout.rgba = 0x10.
// Original LineRendererLayout size = 0x20.
struct LineRenderer : View<LineRenderer,LineRendererLayout> {
	using View::View;
	CIV3_FIELDS(vtable,nt_dib_order,active,context,mode,rgba)
};

CIV3_GLOBAL(the_line_renderer, opengl_renderer, LineRenderer);
CIV3_GLOBAL(resource_shade, resource_shade, gaddr<uint16_t>);
} // namespace civ3

namespace platform::movie { struct Playback; }
namespace civ3 {
struct MoviePlayerLayout {
	vptr vtable;
	uint32_t window;
	platform::movie::Playback* playback;
};
struct MoviePlayer : View<MoviePlayer,MoviePlayerLayout> {
	using View::View;
	CIV3_FIELDS(vtable, window)
};
} // namespace civ3
