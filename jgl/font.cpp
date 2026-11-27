// jgl.dll's font object (jgl/include/jgl/font.h): its construction and
// destruction, its font file installed, its font made with the metrics its
// holder keeps, and the widths of text in it. The fonts, their files and
// their measures are the platform's (platform/text.h), which measures in
// the measuring context of graphsy slot 0xb8 (measuring_dc)
// what the original measured there through GetTextMetricsA and
// GetTextExtentPoint32A with the font selected into it, and leaves its
// selection as the original's last SelectObject left it: the system font.

#include "jgl/crt.h"
#include "jgl/object.h"
#include "civ3/guest/jgl_override.h"
#include "jgl/font.h"
#include "civ3/guest/bytes.h"
#include "platform/file.h"
#include "platform/text.h"

#include <string>

namespace jgl::font {
void destruct(rc::Cpu& c, Font self);
Font delete_object(rc::Cpu& c, Font self, uint32_t flags);
Font delete_from_base(rc::Cpu& c, Object self, uint32_t flags);
uint32_t release(rc::Cpu& c, Font self);
uint32_t load(rc::Cpu& c, Font self, civ3::gaddr<const char> path, civ3::gaddr<const char> face, uint32_t size,
              uint32_t style);
uint32_t create(rc::Cpu& c, Font self, civ3::gaddr<const char> face, uint32_t size, uint32_t style);
int32_t text_width(rc::Cpu& c, Font self, civ3::gaddr<const char> text, uint32_t length);
}

JGL_NATIVE(thiscall, jgl::font::destruct, font_object_destruct);
JGL_NATIVE(thiscall, jgl::font::delete_object, font_object_delete);
JGL_NATIVE(thiscall, jgl::font::delete_from_base, font_object_delete_from_base);
JGL_NATIVE(thiscall, jgl::font::release, font_object_release);
JGL_NATIVE(thiscall, jgl::font::load, font_object_load);
JGL_NATIVE(thiscall, jgl::font::create, font_object_create);
JGL_NATIVE(thiscall, jgl::font::text_width, font_object_text_width);

namespace {

using jgl::Font;
using jgl::FontHolder;

// The face's name as a LOGFONTA holds it, whose lfFaceName is 32 bytes:
// CreateFontIndirectA reads no more of the name the original copied there.
constexpr uint32_t face_size = 32;

// The styles' bits: bold, italic, underlined.
constexpr uint32_t bold = 1, italic = 2, underlined = 4;
constexpr int32_t bold_weight = 700;
// OUT_TT_ONLY_PRECIS: TrueType faces only.
constexpr uint8_t truetype_only = 7;

// The errors: no face or path, no room in the heap, the font resource or
// the font not made, the font file not a font.
constexpr uint32_t no_face = 3, no_path = 0x10, out_of_memory = 4, not_made = 0xd, not_a_font = 0x1c;

} // namespace

// The constructor (0x1003c190): of `holder`'s, with no font, its base
// registered in jgl's list of objects.
Font jgl::font::construct(rc::Cpu& c, Font self, FontHolder holder) {
	const Font f = self;
	f.vtable() = JGL_VTABLE(font_base_vtable);
	civ3::direct<jgl::object::construct>(c, f.object());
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
void jgl::font::destruct(rc::Cpu& c, Font self) {
	const Font f = self;
	f.vtable() = JGL_VTABLE(font_vtable);
	f.object().vtable() = JGL_VTABLE(font_object_vtable);
	if (const FontHolder holder = *f.holder()) holder.font() = 0;
	civ3::direct<jgl::font::release>(c, f);
	civ3::direct<jgl::object::destruct>(c, f.object());
	f.vtable() = JGL_VTABLE(font_base_vtable);
}

// Slot 0x00 (0x1003c6f0): destroyed, and freed for bit 0 of `flags`.
Font jgl::font::delete_object(rc::Cpu& c, Font self, uint32_t flags) {
	civ3::direct<jgl::font::destruct>(c, self);
	if (flags & 1) civ3::direct<jgl::crt::operator_delete>(c, self.ptr());
	return self;
}

// Its base's slot 0x00 (0x1003c710), through which jgl's list of objects
// deletes it (object_list_delete_all): slot 0x00 of the font the base is in.
Font jgl::font::delete_from_base(rc::Cpu& c, Object self, uint32_t flags) {
	return civ3::direct<jgl::font::delete_object>(c, civ3::containing<Font>(self, offsetof(FontLayout, object)), flags);
}

// Slot 0x0c (0x1003c5b0): its font deleted, and its font file no longer
// installed, where they are.
uint32_t jgl::font::release(rc::Cpu& c, Font self) {
	const Font f = self;
	if (const uint32_t font = f.font()) {
		platform::text::destroy(c, font);
		f.font() = 0;
	}
	if (const gaddr<char> resource = f.resource().get()) {
		platform::text::uninstall(c, civ3::host_text(c, resource));
		civ3::direct<jgl::crt::free>(c, resource);
		f.resource() = nullptr;
		platform::text::changed(c);
		return 1;
	}
	return 0;
}

// Slot 0x04 (0x1003c3e0): the TrueType font file at `path` (relative to the
// current directory) installed through its font resource file, named as
// it is with the extension .fot, then the font made of `face` (slot 0x08).
// 0x10 without a path or face, 4 where the heap has no room for the name,
// 0xd where the resource cannot be written, 0x1c where the file is not a
// font; else slot 0x08's result.
uint32_t jgl::font::load(rc::Cpu& c, Font self, civ3::gaddr<const char> path, civ3::gaddr<const char> face,
                         uint32_t size, uint32_t style) {
	const Font f = self;
	f.release_font(c);
	if (!path || !face) return no_path;
	const civ3::Bytes source(c, path);
	const uint32_t length = static_cast<uint32_t>(source.str().size());
	const civ3::gaddr<void> resource = civ3::direct<jgl::crt::malloc>(c, length + 1);
	f.resource().set(resource.as<char>());
	if (!resource) return out_of_memory;
	// The path's last four characters (its ".ttf") made ".fot", in place.
	const civ3::Bytes resource_name(c, resource);
	resource_name.strcpy(source);
	const uint32_t end = static_cast<uint32_t>(resource_name.str().size());
	resource_name.at<uint8_t>(end - 4) = 0;
	(resource_name + static_cast<uint32_t>(resource_name.str().size())).strcpy(".fot");
	// The file's full path, as the original makes it of GetCurrentDirectoryA's
	// and the path, in its buffer of 0x104 bytes where its frame has it, which
	// holds any current directory the platform gives the game, the install's.
	const std::string full = platform::file::current_directory(c) + "\\" + std::string(source.str().substr(0, 0x10000));
	constexpr uint32_t file_depth = 0x104, call_depth = 0x114;
	civ3::storage_t<char[file_depth]> file_storage{};
	const civ3::Text<file_depth> file = civ3::local_view<char[file_depth]>(file_storage);
	civ3::bytes_of(file).strcpy(full.c_str());
	const platform::text::Install installed =
		civ3::platform_at<platform::text::install>(c, call_depth, civ3::host_text(c, resource), civ3::host_text(c, file.ptr()));
	if (installed != platform::text::Install::ok) {
		civ3::direct<jgl::crt::free>(c, resource);
		f.resource() = nullptr;
		return installed == platform::text::Install::unwritable ? not_made : not_a_font;
	}
	f.flags() |= jgl::font_flag::installed;
	return f.make_font(c, face, size, style);
}

// Slot 0x08 (0x1003c270): the font of `face`, `size` pixels high (its em),
// in the style's bold, italic and underline, made afresh; its metrics
// written to its holder. 3 without a face, 0xd where the font is not made.
// Of an installed file's font only the font goes, and the holder's metrics
// but for its internal leading; else slot 0x0c releases it all.
uint32_t jgl::font::create(rc::Cpu& c, Font self, civ3::gaddr<const char> face, uint32_t size, uint32_t style) {
	const Font f = self;
	if (!face) return no_face;
	if (!(f.flags() & jgl::font_flag::installed)) {
		f.release_font(c);
	} else {
		const FontHolder holder = *f.holder();
		holder.baseline_height() = 0;
		holder.line_height() = 0;
		holder.ascent() = 0;
		holder.descent() = 0;
		if (const uint32_t font = f.font()) {
			platform::text::destroy(c, font);
			f.font() = 0;
		}
	}
	platform::text::Spec spec;
	spec.height = -static_cast<int32_t>(size);
	spec.weight = style & bold ? bold_weight : 0;
	spec.italic = (style & italic) != 0;
	spec.underline = (style & underlined) != 0;
	spec.out_precision = truetype_only;
	spec.face = civ3::deref(c, face.as<const char[face_size]>()).get();
	const uint32_t font = platform::text::create(c, spec);
	f.font() = font;
	if (!font) return not_made;
	// A font the platform cannot measure (its face without a file) gets no
	// metrics: the original's would be the TEXTMETRICA that GetTextMetricsA
	// left unwritten.
	const platform::text::Metrics m = platform::text::metrics(c, measuring_dc(c), font).value_or(platform::text::Metrics{});
	const FontHolder holder = *f.holder();
	holder.line_height() = m.height + m.external_leading;
	holder.baseline_height() = m.ascent - m.internal_leading;
	holder.internal_leading() = m.internal_leading;
	holder.ascent() = m.ascent;
	holder.descent() = m.descent;
	return 0;
}

// Slot 0x10 (0x1003c600): the width of `length` characters of `text` in the
// font, 0 for no text. The original measures in the measuring context's own
// font where it has none (its SelectObject of no font selects nothing), as
// the platform does; where the context cannot measure, its width would be
// the SIZE that GetTextExtentPoint32A left unwritten.
int32_t jgl::font::text_width(rc::Cpu& c, Font self, civ3::gaddr<const char> text, uint32_t length) {
	if (!text) return 0;
	const std::optional<platform::text::Extent> e =
		platform::text::extent(c, measuring_dc(c), self.font(), civ3::host_text(c, text), length);
	return e ? e->width : 0;
}

JGL_ADAPTER(font_object_construct, jgl::font::construct);
JGL_ADAPTER(font_object_destruct, jgl::font::destruct);
JGL_ADAPTER(font_object_delete, jgl::font::delete_object);
JGL_ADAPTER(font_object_delete_from_base, jgl::font::delete_from_base);
JGL_ADAPTER(font_object_release, jgl::font::release);
JGL_ADAPTER(font_object_load, jgl::font::load);
JGL_ADAPTER(font_object_create, jgl::font::create);
JGL_ADAPTER(font_object_text_width, jgl::font::text_width);
