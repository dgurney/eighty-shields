// jgl.dll's font object (jgl/include/jgl/font.h): its construction and
// destruction, its font file installed, its font made with the metrics its
// holder keeps, and the widths of text in it. The fonts, their files and
// their measures are the platform's (platform/text.h), which measures in
// the measuring context of graphsy slot 0xb8 (jgl::globals::measuring_dc)
// what the original measured there through GetTextMetricsA and
// GetTextExtentPoint32A with the font selected into it, and leaves its
// selection as the original's last SelectObject left it: the system font.

#include "civ3/guest/jgl_override.h"
#include "jgl/font.h"
#include "platform/file.h"
#include "platform/text.h"

#include <string>

JGL_HAND_WRITTEN(object_construct);
JGL_HAND_WRITTEN(object_destruct);
JGL_HAND_WRITTEN(crt_operator_delete);
JGL_HAND_WRITTEN(crt_malloc);
JGL_HAND_WRITTEN(crt_free);
JGL_HAND_WRITTEN(font_object_destruct);
JGL_HAND_WRITTEN(font_object_delete);
JGL_HAND_WRITTEN(font_object_release);

namespace {

using jgl::Font;
using jgl::FontHolder;

uint32_t virtual_call(rc::Cpu& c, uint32_t self, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	return civ3::call_virtual(c, self, slot, args);
}

uint32_t measuring(const rc::Cpu& c) { return rc::rd32(c.mem, jgl::globals::measuring_dc); }

// The guest's C string at `at`, of at most `max` characters.
std::string guest_string(const rc::Cpu& c, uint32_t at, uint32_t max = 0x10000) {
	std::string s;
	for (uint32_t i = 0; i < max; ++i) {
		const char ch = static_cast<char>(rc::rd8(c.mem, at + i));
		if (!ch) break;
		s.push_back(ch);
	}
	return s;
}

uint32_t guest_length(const rc::Cpu& c, uint32_t at) {
	uint32_t n = 0;
	while (rc::rd8(c.mem, at + n)) ++n;
	return n;
}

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
JGL_THISCALL(font_object_construct, 1) {
	const Font f(c, c.ecx);
	f.vtable() = jgl::globals::font_base_vtable;
	civ3::call_method(c, jgl_object_construct, f.addr + offsetof(jgl::FontLayout, object_vtable));
	f.object_vtable() = jgl::globals::font_object_vtable;
	f.holder().set(A(0));
	f.vtable() = jgl::globals::font_vtable;
	f.unknown_10() = 0;
	f.flags() = 0;
	f.font() = 0;
	f.unknown_1c() = 0;
	f.resource() = nullptr;
	return f.addr;
}

// The destructor (0x1003c200): its holder's pointer to it cleared, its font
// released (slot 0x0c's, called directly), then its base's.
JGL_THISCALL(font_object_destruct, 0) {
	const Font f(c, c.ecx);
	f.vtable() = jgl::globals::font_vtable;
	f.object_vtable() = jgl::globals::font_object_vtable;
	if (const FontHolder holder = *f.holder()) holder.font() = 0;
	civ3::call_method(c, jgl_font_object_release, f.addr);
	civ3::call_method(c, jgl_object_destruct, f.addr + offsetof(jgl::FontLayout, object_vtable));
	f.vtable() = jgl::globals::font_base_vtable;
	return c.eax;
}

// Slot 0x00 (0x1003c6f0): destroyed, and freed for bit 0 of `flags`.
JGL_THISCALL(font_object_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, jgl_font_object_destruct, self);
	if (A(0) & 1) civ3::call(c, jgl_crt_operator_delete, {self});
	return self;
}

// Its base's slot 0x00 (0x1003c710), through which jgl's list of objects
// deletes it (object_list_delete_all): slot 0x00 of the font the base is in.
JGL_THISCALL(font_object_delete_from_base, 1) {
	return civ3::call_method(c, jgl_font_object_delete, c.ecx - offsetof(jgl::FontLayout, object_vtable), {A(0)});
}

// Slot 0x0c (0x1003c5b0): its font deleted, and its font file no longer
// installed, where they are.
JGL_THISCALL(font_object_release, 0) {
	const Font f(c, c.ecx);
	if (const uint32_t font = f.font()) {
		platform::text::destroy(c, font);
		f.font() = 0;
	}
	if (const uint32_t resource = f.resource().get()) {
		platform::text::uninstall(c, resource);
		civ3::call(c, jgl_crt_free, {resource});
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
JGL_THISCALL(font_object_load, 4) {
	const Font f(c, c.ecx);
	const uint32_t path = A(0), face = A(1), size = A(2), style = A(3);
	virtual_call(c, f.addr, jgl::font_slot::release);
	if (!path || !face) return no_path;
	const uint32_t resource = civ3::call(c, jgl_crt_malloc, {guest_length(c, path) + 1});
	f.resource().set(resource);
	if (!resource) return out_of_memory;
	// The path's last four characters (its ".ttf") made ".fot", in place.
	civ3::copy_str(c, resource, path);
	rc::wr8(c.mem, resource + guest_length(c, resource) - 4, 0);
	const uint32_t end = resource + guest_length(c, resource);
	for (uint32_t i = 0; i < 5; ++i) rc::wr8(c.mem, end + i, static_cast<uint8_t>(".fot"[i]));
	// The file's full path, as the original makes it of GetCurrentDirectoryA's
	// and the path, in its buffer of 0x104 bytes where its frame has it, which
	// holds any current directory the platform gives the game, the install's.
	const std::string full = platform::file::current_directory(c) + "\\" + guest_string(c, path);
	constexpr uint32_t file_depth = 0x104, call_depth = 0x114;
	const uint32_t entry = c.esp, file = entry - file_depth;
	for (uint32_t i = 0; i <= full.size(); ++i) rc::wr8(c.mem, file + i, i < full.size() ? static_cast<uint8_t>(full[i]) : 0);
	c.esp = entry - call_depth;
	const platform::text::Install installed = platform::text::install(c, resource, file);
	c.esp = entry;
	if (installed != platform::text::Install::ok) {
		civ3::call(c, jgl_crt_free, {resource});
		f.resource() = nullptr;
		return installed == platform::text::Install::unwritable ? not_made : not_a_font;
	}
	f.flags() |= jgl::font_flag::installed;
	return virtual_call(c, f.addr, jgl::font_slot::create, {face, size, style});
}

// Slot 0x08 (0x1003c270): the font of `face`, `size` pixels high (its em),
// in the style's bold, italic and underline, made afresh; its metrics
// written to its holder. 3 without a face, 0xd where the font is not made.
// Of an installed file's font only the font goes, and the holder's metrics
// but for its internal leading; else slot 0x0c releases it all.
JGL_THISCALL(font_object_create, 3) {
	const Font f(c, c.ecx);
	const uint32_t face = A(0), size = A(1), style = A(2);
	if (!face) return no_face;
	if (!(f.flags() & jgl::font_flag::installed)) {
		virtual_call(c, f.addr, jgl::font_slot::release);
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
	spec.face = guest_string(c, face, face_size);
	const uint32_t font = platform::text::create(c, spec);
	f.font() = font;
	if (!font) return not_made;
	// A font the platform cannot measure (its face without a file) gets no
	// metrics: the original's would be the TEXTMETRICA that GetTextMetricsA
	// left unwritten.
	const platform::text::Metrics m = platform::text::metrics(c, measuring(c), font).value_or(platform::text::Metrics{});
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
JGL_THISCALL(font_object_text_width, 2) {
	const uint32_t text = A(0), length = A(1);
	if (!text) return 0;
	const std::optional<platform::text::Extent> e =
		platform::text::extent(c, measuring(c), Font(c, c.ecx).font(), text, length);
	return e ? static_cast<uint32_t>(e->width) : 0;
}
