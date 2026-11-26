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
static_assert(offsetof(DrawingFontLayout, jgl_font) == 4);
static_assert(offsetof(DrawingFontLayout, extra_height) == 8);
static_assert(offsetof(DrawingFontLayout, line_height) == 12);
static_assert(offsetof(DrawingFontLayout, baseline_height) == 16);
static_assert(sizeof(DrawingFontLayout) == 0x20);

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
static_assert(offsetof(PaletteListItemLayout,palette)==4);
static_assert(offsetof(PaletteListItemLayout,base)==8);
static_assert(sizeof(PaletteListItemLayout)==0x10);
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
static_assert(offsetof(DrawingFontTableLayout,fonts)==0x14);
static_assert(sizeof(DrawingFontTableLayout)==0x18);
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
static_assert(offsetof(LineRendererLayout,context)==8);
static_assert(offsetof(LineRendererLayout,rgba)==0x10);
static_assert(sizeof(LineRendererLayout)==0x20);
struct LineRenderer : View<LineRenderer,LineRendererLayout> {
	using View::View;
	CIV3_FIELDS(vtable,nt_dib_order,active,context,mode,rgba)
};

CIV3_GLOBAL(the_line_renderer, opengl_renderer, LineRenderer);
CIV3_GLOBAL(resource_shade, resource_shade, gaddr<uint16_t>);
} // namespace civ3

namespace civ3 {
struct MovieFrameRectLayout {
	int32_t left, top, width, height;
};
struct MovieFrameRect : View<MovieFrameRect, MovieFrameRectLayout> {
	using View::View;
	CIV3_FIELDS(left, top, width, height)
};

struct MovieInfoLayout {
	static constexpr bool partial=true;
	uint32_t width,height,frames,frame_number,last_frame;
	uint32_t rate,rate_divisor,read_error,flags;
	uint8_t pad24[4];
	uint32_t file_size;
	uint8_t pad2c[8];
	embed<MovieFrameRect> rectangles[8];
};
static_assert(offsetof(MovieInfoLayout,frame_number)==0xc);
static_assert(offsetof(MovieInfoLayout,read_error)==0x1c);
static_assert(offsetof(MovieInfoLayout, rectangles) == 0x34);
struct MovieInfo : View<MovieInfo,MovieInfoLayout> {
	using View::View;
	CIV3_FIELDS(width,height,frames,frame_number,last_frame,rate,rate_divisor,read_error,flags,file_size,rectangles)
};
struct MovieBufferLayout {
	static constexpr bool partial=true;
	uint32_t width,height,window_width,window_height,format;
	gaddr<void> pixels;
	int32_t pitch;
};
static_assert(offsetof(MovieBufferLayout,format)==0x10);
static_assert(offsetof(MovieBufferLayout,pixels)==0x14);
struct MovieBuffer : View<MovieBuffer,MovieBufferLayout> {
	using View::View;
	CIV3_FIELDS(width,height,window_width,window_height,format,pixels,pitch)
};
struct MoviePlayerLayout {
	vptr vtable;
	gaddr<MovieInfo> movie;
	gaddr<MovieBuffer> buffer;
	uint32_t window;
	int32_t x,y;
	uint32_t unused18;
};
static_assert(offsetof(MoviePlayerLayout,window)==0xc);
static_assert(sizeof(MoviePlayerLayout)==0x1c);
struct MoviePlayer : View<MoviePlayer,MoviePlayerLayout> {
	using View::View;
	CIV3_FIELDS(vtable,movie,buffer,window,x,y,unused18)
};
} // namespace civ3
