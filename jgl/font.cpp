// jgl.dll font object: construction, TrueType installation, metrics, and text measurement.

#include "jgl/crt.h"
#include "jgl/state.h"
#include "jgl/object.h"
#include "civ3/guest/jgl_override.h"
#include "jgl/font.h"
#include "civ3/guest/bytes.h"
#include "platform/file.h"
#include "platform/text.h"

#include <string>

namespace jgl::font {
void destruct(Font self);
Font delete_object(Font self, uint32_t flags);
Font delete_from_base(Object self, uint32_t flags);
uint32_t release(Font self);
uint32_t load(Font self, civ3::gaddr<const char> path, civ3::gaddr<const char> face, uint32_t size, uint32_t style);
uint32_t create(Font self, civ3::gaddr<const char> face, uint32_t size, uint32_t style);
int32_t text_width(Font self, civ3::gaddr<const char> text, uint32_t length);
}

namespace {

using jgl::Font;
using jgl::FontHolder;

// The face's name as a LOGFONTA holds it, whose lfFaceName is 32 bytes:
// CreateFontIndirectA reads no more of the name the original copied there.
constexpr uint32_t face_size = 32;

// The styles' bits: bold, italic, underlined.
constexpr uint32_t bold = 1, italic = 2, underlined = 4;

// The errors: no face or path, the font not made, the font file not a font.
constexpr uint32_t no_face = 3, no_path = 0x10, not_made = 0xd, not_a_font = 0x1c;

} // namespace

// The constructor (0x1003c190): of `holder`'s, with no font, its base
// registered in jgl's list of objects.
Font jgl::font::construct(Font self, FontHolder holder) {
	const Font f = self;
	f.vtable() = JGL_VTABLE(font_base_vtable);
	jgl::object::construct(f.object());
	f.object().vtable() = JGL_VTABLE(font_object_vtable);
	f.holder() = holder;
	f.vtable() = JGL_VTABLE(font_vtable);
	f.unknown_10() = 0;
	f.flags() = 0;
	f.font() = 0;
	f.unknown_1c() = 0;
	f.resource() = nullptr;
	return f;
}

// The destructor (0x1003c200): its holder's pointer to it cleared, its font
// released (slot 0x0c's, called directly), then its base's.
void jgl::font::destruct(Font self) {
	const Font f = self;
	f.vtable() = JGL_VTABLE(font_vtable);
	f.object().vtable() = JGL_VTABLE(font_object_vtable);
	if (const FontHolder holder = *f.holder()) holder.font() = 0;
	jgl::font::release(f);
	jgl::object::destruct(f.object());
	f.vtable() = JGL_VTABLE(font_base_vtable);
}

// Slot 0x00 (0x1003c6f0): destroyed, and freed for bit 0 of `flags`.
Font jgl::font::delete_object(Font self, uint32_t flags) {
	jgl::font::destruct(self);
	if (flags & 1) jgl::crt::operator_delete(self.ptr());
	return self;
}

// Its base's slot 0x00 (0x1003c710), through which jgl's list of objects
// deletes it (object_list_delete_all): slot 0x00 of the font the base is in.
Font jgl::font::delete_from_base(Object self, uint32_t flags) {
	return jgl::font::delete_object(civ3::containing<Font>(self, offsetof(FontLayout, object)), flags);
}

// Slot 0x0c (0x1003c5b0): its font deleted, where there is one. The
// original also removes its font resource, where it made one, and tells
// every window that the fonts changed; the platform keeps a font file loaded
// for the session. The original returns whether it removed a resource, which
// nothing reads: its callers are the destructor, load and create here, which
// drop it, and the exe calls only slots 0x04, 0x08 and 0x10 of a font.
uint32_t jgl::font::release(Font self) {
	const Font f = self;
	if (const uint32_t font = f.font()) {
		platform::text::destroy(font);
		f.font() = 0;
	}
	return 0;
}

// Slot 0x04 (0x1003c3e0): the TrueType file at `path` (in the current
// folder) loaded, then a font of `face` made. The original installs it as
// Windows' old font resource that names it, the file of its name with the
// extension .fot, written where it is missing, which the platform does
// without.
uint32_t jgl::font::load(Font self, civ3::gaddr<const char> path, civ3::gaddr<const char> face, uint32_t size, uint32_t style) {
	const Font f = self;
	f.release_font();
	if (!path || !face) return no_path;
	const civ3::Bytes source(path);
	const std::string full = platform::file::current_directory() + "\\" + std::string(source.str().substr(0, 0x10000));
	constexpr uint32_t file_depth = 0x104;
	civ3::storage_t<char[file_depth]> file_storage{};
	const civ3::Text<file_depth> file = civ3::local_view<char[file_depth]>(file_storage);
	civ3::bytes_of(file).strcpy(full.c_str());
	if (!platform::text::load_file(civ3::host_text(file.ptr()))) return not_a_font;
	f.flags() |= jgl::font_flag::installed;
	return f.make_font(face, size, style);
}

// Slot 0x08 (0x1003c270): create font of `face`, `size`, `style` and populate holder metrics.
// Installed font files keep their file and only recreate the font.
uint32_t jgl::font::create(Font self, civ3::gaddr<const char> face, uint32_t size, uint32_t style) {
	const Font f = self;
	if (!face) return no_face;
	if (!(f.flags() & jgl::font_flag::installed)) {
		f.release_font();
	} else {
		const FontHolder holder = *f.holder();
		holder.baseline_height() = 0;
		holder.line_height() = 0;
		holder.ascent() = 0;
		holder.descent() = 0;
		if (const uint32_t font = f.font()) {
			platform::text::destroy(font);
			f.font() = 0;
		}
	}
	// The original's LOGFONTA asks for TrueType faces only (OUT_TT_ONLY_PRECIS),
	// of weight 700 for bold, and of the size as the em's height.
	const std::string name(civ3::deref(face.as<const char[face_size]>()).get());
	const uint32_t font = platform::text::create(name, static_cast<int32_t>(size), (style & bold) != 0, (style & italic) != 0,
	                                             (style & underlined) != 0);
	f.font() = font;
	if (!font) return not_made;
	// Measured where the fonts' measuring context is open (graphsy slot
	// 0xb8); else zeros, for the TEXTMETRICA that the original's
	// GetTextMetricsA of no context leaves unwritten.
	const platform::text::Metrics m = fonts_measuring() ? platform::text::metrics(font) : platform::text::Metrics{};
	const FontHolder holder = *f.holder();
	holder.line_height() = m.height + m.external_leading;
	holder.baseline_height() = m.ascent - m.internal_leading;
	holder.internal_leading() = m.internal_leading;
	holder.ascent() = m.ascent;
	holder.descent() = m.descent;
	return 0;
}

// Slot 0x10 (0x1003c600): width of `length` characters in `text`.
// 0 where the fonts' measuring context is not open (graphsy slot 0xb8), as
// the original's GetTextExtentPoint32A of no context fails.
int32_t jgl::font::text_width(Font self, civ3::gaddr<const char> text, uint32_t length) {
	if (!text || !fonts_measuring()) return 0;
	return platform::text::measure(self.font(), std::string_view(civ3::host_text(text), length));
}
