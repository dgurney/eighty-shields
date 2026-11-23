// jgl.dll's font object (vtable 0x100688ac, 0x24 bytes, made by graphsy slot
// 0x74, 0x1003bf20, and its constructor 0x1003c190): a font of a face, and
// optionally the TrueType file it is installed from, with its metrics
// written into its holder, the exe's font (civ3/include/civ3/engine/drawing.h's
// DrawingFont, from its +0x04), and the widths of text in it, which decide
// the game's layout. Its fonts and their measures are the platform's
// (platform/text.h), in the measuring context that graphsy slot 0xb8 opens.
#pragma once

#include "jgl/object.h"
#include "civ3/guest/virtual.h"

#include <cstddef>
#include <cstdint>

namespace jgl {

// The exe's font from its +0x04, which the font writes its metrics into.
struct FontHolderLayout {
	uint32_t font; // this font object, which its destructor clears
	int32_t extra_height;
	int32_t line_height;     // tmHeight + tmExternalLeading
	int32_t baseline_height; // tmAscent - tmInternalLeading
	int32_t internal_leading;
	int32_t ascent;
	int32_t descent;
};
static_assert(offsetof(FontHolderLayout, line_height) == 0x8);
static_assert(offsetof(FontHolderLayout, descent) == 0x18);
static_assert(sizeof(FontHolderLayout) == 0x1c);
struct FontHolder : civ3::View<FontHolder, FontHolderLayout> {
	using View::View;
	CIV3_FIELDS(font, extra_height, line_height, baseline_height, internal_leading, ascent, descent)
};

// The measuring context opened by graphsy slot 0xb8.
JGL_GLOBAL(measuring_dc, measuring_dc, uint32_t);

// Its flags (+0x14).
namespace font_flag {
// Its font file is installed (slot 0x04): a new font of it (slot 0x08) keeps
// the file.
inline constexpr uint32_t installed = 0x1;
} // namespace font_flag

struct FontLayout {
	civ3::vptr vtable;
	civ3::gaddr<FontHolder> holder;
	// The base every jgl object has (object_construct, 0x10001310), which
	// registers it in jgl's list of objects: its vtable (0x100688c0), whose
	// slot 0x00 deletes the font from the base's address (0x1003c710).
	civ3::embed<Object> object;
	uint32_t unknown_0c; // nothing sets it
	uint32_t unknown_10;
	uint32_t flags;
	uint32_t font; // the platform's font, an HFONT
	uint32_t unknown_1c;
	// The name of the font resource file that names its TrueType file (its
	// path, its extension .fot), from jgl's heap.
	civ3::gaddr<char> resource;
};
static_assert(offsetof(FontLayout, holder) == 0x4);
static_assert(offsetof(FontLayout, object) == 0x8);
static_assert(offsetof(FontLayout, flags) == 0x14);
static_assert(offsetof(FontLayout, font) == 0x18);
static_assert(offsetof(FontLayout, resource) == 0x20);
static_assert(sizeof(FontLayout) == 0x24);

namespace font_slot {
inline constexpr uint32_t remove = 0x00;  // (flags): destroyed, and freed for bit 0
inline constexpr uint32_t load = 0x04;    // (path, face, size, style): its file installed, then create
inline constexpr uint32_t create = 0x08;  // (face, size, style): 0, or an error
inline constexpr uint32_t release = 0x0c; // (): its font deleted, its file no longer installed
inline constexpr uint32_t width = 0x10;   // (text, length): the text's width
} // namespace font_slot

struct Font : civ3::View<Font, FontLayout> {
	using View::View;
	CIV3_FIELDS(vtable, holder, object, unknown_0c, unknown_10, flags, font, unknown_1c, resource)
	CIV3_VIRTUAL(make_font, font_slot::create, uint32_t(civ3::gaddr<const char>, uint32_t, uint32_t))
	CIV3_VIRTUAL(release_font, font_slot::release, uint32_t())
};

} // namespace jgl

namespace jgl::font {
Font construct(rc::Cpu& c, Font self, FontHolder holder);
}

JGL_NATIVE(thiscall, jgl::font::construct, font_object_construct);
