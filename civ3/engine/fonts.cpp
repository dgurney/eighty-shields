// Engine font objects and the eight style rows of the font table.
#include "platform/lifetime.h"
#include "civ3/crt/host.h"
#include "civ3/engine/native/fonts.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(font_default_name, "Times New Roman");

} // namespace source_literals
} // namespace

#include "civ3/crt/runtime.h"
#include "civ3/engine/text_layout.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
#include <cstring>

namespace {
using civ3::Bytes;
using civ3::DrawingFont;
using civ3::DrawingFontTable;
using civ3::gaddr;
using civ3::JglFont;
using civ3::Local;

CIV3_GLOBAL(global_font, font_global, DrawingFont);

uint32_t length(gaddr<const void> text) {
	return static_cast<uint32_t>(Bytes(text).str().size());
}

struct FontArrayLayout {
	int32_t count;
	civ3::embed<DrawingFont> first;
};
// The original array starts at offset 4.
struct FontArray : civ3::View<FontArray, FontArrayLayout> {
	using View::View;
	CIV3_FIELDS(count, first)

	static constexpr uint32_t header_size = offsetof(Layout, first);
	static FontArray from_first(DrawingFont font) { return civ3::containing<FontArray>(font, header_size); }
};
} // namespace

civ3::DrawingFont civ3::engine::font_construct(const civ3::DrawingFont font) {
	font.vtable()=CIV3_VTABLE(font_vtable);font.jgl_font()=0;
	return font;
}
void civ3::engine::font_release(const civ3::DrawingFont font) {
	if (font.jgl_font()) jgl_object_ptr()->destroy_font(font.jgl_font());
	font.baseline_height()=0;font.line_height()=0;font.ascent()=0;font.descent()=0;font.extra_height()=-1;
	return;
}
void civ3::engine::font_destruct(const civ3::DrawingFont font) {
	font.vtable()=CIV3_VTABLE(font_vtable);
	font_release(font);
}
uint32_t civ3::engine::font_create(DrawingFont font, gaddr<const char> name, uint32_t size, uint32_t style) {
	if (!name) return 3;
	font_release(font);
	font.jgl_font() = jgl_object_ptr()->make_font(font ? font.jgl_font().ptr() : nullptr);
	return font.jgl_font()->create(name, size, style);
}
uint32_t civ3::engine::font_create_file(DrawingFont font, gaddr<const char> path, gaddr<const char> name, uint32_t size, uint32_t style) {
	if (!path || !name) return 0x10;
	font_release(font);
	font.jgl_font() = jgl_object_ptr()->make_font(font ? font.jgl_font().ptr() : nullptr);
	return font.jgl_font()->create_file(path, name, size, style);
}
uint32_t civ3::engine::font_text_width(const civ3::DrawingFont font, const gaddr<const char> text) {

	if (!font.jgl_font()||!text) return 0;
	return font.jgl_font()->text_width(text, length(text));
}
uint32_t civ3::engine::font_text_width_n(const civ3::DrawingFont font, const gaddr<const char> text, int32_t count) {

	if (!font.jgl_font()||!text) return 0;
	if (count > 0) {
		const char* begin = civ3::host_text(text);
		if (const void* end = std::memchr(begin, 0, static_cast<size_t>(count)))
			count = static_cast<int32_t>(static_cast<const char*>(end) - begin);
	}
	return font.jgl_font()->text_width(text, count);
}
civ3::gaddr<const char> civ3::engine::font_wrap_text(DrawingFont font, gaddr<const char> text, gaddr<int32_t> width_left, uint32_t remaining) {
	const Local<int32_t> out = deref(width_left);
	const gaddr<const char> first = text;
	gaddr<const char> at = first;
	int32_t available = out;
	const auto consumed = [&] {
		text_flow_used() += static_cast<int32_t>(static_cast<uint32_t>(out.get()) - static_cast<uint32_t>(available));
		out.set(available);
		return gaddr<const char>(nullptr);
	};
	for (;;) {
		if (!remaining) return consumed();
		const Bytes next(at + 1);
		const uint8_t* data = next.contiguous_data();
		const auto* found = static_cast<const uint8_t*>(std::memchr(data, ' ', remaining));
		if (!found) break;
		const gaddr<const char> space = (next + static_cast<uint32_t>(found - data)).ptr<const char>();
		const uint32_t width = font_text_width_n(font, at, static_cast<int32_t>(space - at));
		available = static_cast<int32_t>(static_cast<uint32_t>(available) - width);
		if (available < 0) {
			out.set(0);
			if (at != first) return at + 1;
			return text_flow_used() ? at : space + 1;
		}
		remaining = static_cast<uint32_t>((at + static_cast<int32_t>(remaining)) - space);
		at = space;
	}
	const uint32_t width = font_text_width_n(font, at, static_cast<int32_t>(remaining));
	available = static_cast<int32_t>(static_cast<uint32_t>(available) - width);
	if (available >= 0) return consumed();
	out.set(0);
	if (at != first) return at + 1;
	return text_flow_used() ? at : 0;
}
uint32_t civ3::engine::fonts_initialize(const civ3::DrawingFont font) {
	if (!font) return 3;
	civ3::engine::fonts_shutdown();
	const uint32_t result=jgl_object_ptr()->initialize_fonts();
	if (result) return result;
	default_font_ptr() = font;
	if (!font.jgl_font()) return font_create(font, ::source_literals::font_default_name.ptr(), 12, 0);
	return 0;
}
void civ3::engine::fonts_shutdown() {
	if (jgl_object_ptr()) jgl_object_ptr()->shutdown_fonts();
	default_font_ptr() = nullptr;
	return;
}
civ3::DrawingFontTable civ3::engine::font_table_construct(const civ3::DrawingFontTable table) {
	table.vtable()=CIV3_VTABLE(font_table_vtable);
	table.count()=0;table.fonts()=nullptr;
	return table;
}
void civ3::engine::font_table_release(const civ3::DrawingFontTable table) {
	if (table.fonts()) table.fonts()->delete_fonts(3);
	table.fonts()=nullptr;
	return;
}
// Its deleting destructor (slot 0): its own vtable, its fonts released.
civ3::DrawingFontTable civ3::engine::font_table_delete(DrawingFontTable table, uint32_t flags) {
	table.vtable() = CIV3_VTABLE(font_table_vtable);
	font_table_release(table);
	if (flags & 1) civ3::crt::operator_delete(table.ptr());
	return table;
}
uint32_t civ3::engine::font_table_create(DrawingFontTable table, gaddr<const char> path, gaddr<const char> name, int32_t low, int32_t high, int32_t step) {
	if (!step) return 3;
	font_table_release(table);
	table.step() = step;
	table.maximum() = high;
	table.minimum() = low;
	const int32_t count = static_cast<int32_t>(static_cast<uint32_t>(high) - static_cast<uint32_t>(low)) / step + 1;
	table.count() = count;
	const uint32_t all = static_cast<uint32_t>(count) * 8;
	constexpr uint32_t font_size = sizeof(DrawingFontLayout);
	const gaddr<void> block = civ3::crt::operator_new(all * font_size + FontArray::header_size);
	const FontArray fonts = FontArray(block.as<FontArray>());
	table.fonts().set(fonts ? fonts.first() : DrawingFont::none());
	if (!fonts) return 4;
	fonts.count() = all;
	civ3::crt::eh_vector_constructor_iterator(fonts.first().ptr(), font_size, all, code_of<&font_construct>(), code_of<&font_destruct>());
	for (uint32_t style = 0; style < 8; ++style) {
		int32_t size = low;
		for (uint32_t i = 0; size <= high; ++i, size = static_cast<int32_t>(static_cast<uint32_t>(size) + step)) {
			const DrawingFont font = table.fonts()[static_cast<uint32_t>(count) * style + i];
			const uint32_t result = path ? font_create_file(font, path, name, size, style)
			                                  : font_create(font, name, size, style);
			if (result) return result;
		}
	}
	return 0;
}
civ3::gaddr<void> civ3::engine::font_delete(DrawingFont font, uint32_t flags) {
	if (flags & 2) {
		const FontArray array = FontArray::from_first(font);
		civ3::crt::eh_vector_destructor_iterator(font.ptr(), sizeof(DrawingFontLayout), array.count(), code_of<&font_destruct>());
		if (flags & 1) civ3::crt::operator_delete(array.ptr());
		return array.ptr();
	}
	font.vtable() = CIV3_VTABLE(font_vtable);
	font_release(font);
	if (flags & 1) civ3::crt::operator_delete(font.ptr());
	return font.ptr();
}
DrawingFont civ3::engine::font_table_get(const civ3::DrawingFontTable table, const int32_t size, int32_t style) {

	int32_t index=static_cast<int32_t>(static_cast<uint32_t>(size)-static_cast<uint32_t>(table.minimum()))/table.step();
	if (style<0) style=0;
	if (style>255) style=256;
	if (index<0) index=0;
	const int32_t count=table.count();
	if (count<=index) index=count;
	return table.fonts()[static_cast<uint32_t>(count) * static_cast<uint32_t>(style) + static_cast<uint32_t>(index)];
}
uint32_t civ3::engine::font_global_initialize() {civ3::engine::font_global_construct();return civ3::engine::font_global_register();}
civ3::DrawingFont civ3::engine::font_global_construct() {return civ3::engine::font_construct(global_font());}
uint32_t civ3::engine::font_global_register() {return platform::lifetime::on_exit(&civ3::engine::font_global_destruct);}
void civ3::engine::font_global_destruct() {
	global_font().vtable()=CIV3_VTABLE(font_vtable);
	civ3::engine::font_release(global_font());
}
