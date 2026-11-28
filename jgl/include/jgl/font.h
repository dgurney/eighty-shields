// jgl.dll font object (vtable 0x100688ac, 0x24 bytes, ctor 0x1003c190).
// Installs optional TrueType files and writes text metrics into its DrawingFont holder.
#pragma once

#include "jgl/object.h"
#include "civ3/guest/virtual.h"

#include <cstddef>
#include <cstdint>

namespace jgl {

// The exe's font from its +0x04, which the font writes its metrics into.
struct FontHolderLayout {
	civ3::gaddr<struct Font> font; // this font object, which its destructor clears
	int32_t extra_height;
	int32_t line_height;     // tmHeight + tmExternalLeading
	int32_t baseline_height; // tmAscent - tmInternalLeading
	int32_t internal_leading;
	int32_t ascent;
	int32_t descent;
};
struct FontHolder : civ3::View<FontHolder, FontHolderLayout> {
	using View::View;
	CIV3_FIELDS(font, extra_height, line_height, baseline_height, internal_leading, ascent, descent)
};

// 1 while the fonts' measuring context is open (graphsy slots 0xb8 to 0xbc),
// where the original keeps that context, a memory DC.
JGL_GLOBAL(fonts_measuring, fonts_measuring, uint32_t);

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
	// The platform's font (platform::text), an HFONT in the original. Of its
	// value, jgl's code only tests whether it is 0 (release, create); the
	// rest pass it on to the platform.
	uint32_t font;
	uint32_t unknown_1c;
	// The original's name of the font resource file that names its TrueType
	// file (its path, its extension .fot), from jgl's heap. The platform
	// needs no font resource, so nothing sets it but the constructor.
	civ3::gaddr<char> resource;
};
namespace font_slot {
inline constexpr uint32_t remove = 0x00;  // (flags): destroyed, and freed for bit 0
inline constexpr uint32_t load = 0x04;    // (path, face, size, style): its file installed, then create
inline constexpr uint32_t create = 0x08;  // (face, size, style): 0, or an error
inline constexpr uint32_t release = 0x0c; // (): its font deleted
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
Font construct(Font self, FontHolder holder);
}

