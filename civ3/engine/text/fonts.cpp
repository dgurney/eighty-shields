// Engine font objects and the eight style rows of the font table.
#include "platform/lifetime.h"
#include "civ3/engine/state.h"
#include "civ3/crt/host.h"
#include "civ3/engine/text.h"
#include "civ3/exe_names.h"

namespace {
namespace source_literals {

CIV3_STRING(font_default_name, "Times New Roman");

} // namespace source_literals
} // namespace

#include "civ3/crt/runtime.h"
#include "civ3/engine/text_layout.h"
#include "civ3/globals.h"
#include "civ3/text.h"
#include <cstring>

namespace {
using civ3::DrawingFont;
using civ3::DrawingFontTable;
using civ3::JglFont;

} // namespace

civ3::DrawingFont::DrawingFont() { jgl_font = 0; }
civ3::DrawingFont::~DrawingFont() { release(); }
void civ3::DrawingFont::release() {
	DrawingFont* font = this;
	if (font->jgl_font) the_jgl()->destroy_font(font->jgl_font);
	font->baseline_height=0;font->line_height=0;font->ascent=0;font->descent=0;font->extra_height=-1;
	return;
}
uint32_t civ3::DrawingFont::create(const char* name, uint32_t size, uint32_t style) {
	DrawingFont* font = this;
	if (!name) return 3;
	font->release();
	font->jgl_font = the_jgl()->make_font(font ? &font->jgl_font : nullptr);
	return font->jgl_font->make_font(name, size, style);
}
uint32_t civ3::DrawingFont::create_file(const char* path, const char* name, uint32_t size, uint32_t style) {
	DrawingFont* font = this;
	if (!path || !name) return 0x10;
	font->release();
	font->jgl_font = the_jgl()->make_font(font ? &font->jgl_font : nullptr);
	return font->jgl_font->load_font(path, name, size, style);
}
uint32_t civ3::DrawingFont::text_width(const char* const text) {
	DrawingFont* font = this;

	if (!font->jgl_font||!text) return 0;
	return font->jgl_font->text_width(text, static_cast<uint32_t>(std::strlen(text)));
}
uint32_t civ3::DrawingFont::text_width_n(const char* const text, int32_t count) {
	DrawingFont* font = this;

	if (!font->jgl_font||!text) return 0;
	if (count > 0) {
		const char* begin = civ3::host_text(text);
		if (const void* end = std::memchr(begin, 0, static_cast<size_t>(count)))
			count = static_cast<int32_t>(static_cast<const char*>(end) - begin);
	}
	return font->jgl_font->text_width(text, count);
}
const char* civ3::DrawingFont::wrap_text(const char* text, int32_t* width_left, uint32_t remaining) {
	DrawingFont* font = this;
	int32_t& out = (*width_left);
	const char* const first = text;
	const char* at = first;
	int32_t available = out;
	const auto consumed = [&] {
		text_flow_used() += static_cast<int32_t>(static_cast<uint32_t>(out) - static_cast<uint32_t>(available));
		out = available;
		return static_cast<const char*>(nullptr);
	};
	for (;;) {
		if (!remaining) return consumed();
		const char* const next = at + 1;
		const char* const data = next;
		const auto* found = static_cast<const char*>(std::memchr(data, ' ', remaining));
		if (!found) break;
		const char* const space = next + static_cast<int32_t>(found - data);
		const uint32_t width = font->text_width_n(at, static_cast<int32_t>(space - at));
		available = static_cast<int32_t>(static_cast<uint32_t>(available) - width);
		if (available < 0) {
			out = 0;
			if (at != first) return at + 1;
			return text_flow_used() ? at : space + 1;
		}
		remaining = static_cast<uint32_t>((at + static_cast<int32_t>(remaining)) - space);
		at = space;
	}
	const uint32_t width = font->text_width_n(at, static_cast<int32_t>(remaining));
	available = static_cast<int32_t>(static_cast<uint32_t>(available) - width);
	if (available >= 0) return consumed();
	out = 0;
	if (at != first) return at + 1;
	return text_flow_used() ? at : 0;
}
uint32_t civ3::engine::fonts_initialize(civ3::DrawingFont* font) {
	if (!font) return 3;
	civ3::engine::fonts_shutdown();
	const uint32_t result=the_jgl()->initialize_fonts();
	if (result) return result;
	default_font() = font;
	if (!font->jgl_font) return font->create(::source_literals::font_default_name.ptr(), 12, 0);
	return 0;
}
void civ3::engine::fonts_shutdown() {
	if (the_jgl()) the_jgl()->shutdown_fonts();
	default_font() = nullptr;
	return;
}
civ3::DrawingFontTable::DrawingFontTable() {
	count = 0;
	fonts = nullptr;
}
civ3::DrawingFontTable::~DrawingFontTable() { release(); }
void civ3::DrawingFontTable::release() {
	DrawingFontTable* table = this;
	if (table->fonts) table->fonts->delete_fonts(3);
	table->fonts=nullptr;
	return;
}
// Its deleting destructor (slot 0): its own vtable, its fonts released.
civ3::DrawingFontTable* civ3::DrawingFontTable::scalar_deleting_destructor(uint32_t flags) {
	DrawingFontTable* table = this;
	table->~DrawingFontTable();
	if (flags & 1) civ3::crt::operator_delete(table);
	return table;
}
uint32_t civ3::DrawingFontTable::create(const char* path, const char* name, int32_t low, int32_t high, int32_t step) {
	DrawingFontTable* table = this;
	if (!step) return 3;
	table->release();
	table->step = step;
	table->maximum = high;
	table->minimum = low;
	const int32_t count = static_cast<int32_t>(static_cast<uint32_t>(high) - static_cast<uint32_t>(low)) / step + 1;
	table->count = count;
	// new[] of 8 styles of each size.
	DrawingFont* const fonts = civ3::crt::new_array<DrawingFont>(static_cast<uint32_t>(count) * 8);
	table->fonts = fonts;
	if (!fonts) return 4;
	for (uint32_t style = 0; style < 8; ++style) {
		int32_t size = low;
		for (uint32_t i = 0; size <= high; ++i, size = static_cast<int32_t>(static_cast<uint32_t>(size) + step)) {
			DrawingFont* font = &table->fonts[static_cast<int32_t>(static_cast<uint32_t>(count) * style + i)];
			const uint32_t result = path ? font->create_file(path, name, size, style)
			                                  : font->create(name, size, style);
			if (result) return result;
		}
	}
	return 0;
}
void* civ3::DrawingFont::vector_deleting_destructor(uint32_t flags) {
	DrawingFont* font = this;
	if (flags & 2) {
		civ3::crt::ArrayHeader* array = civ3::crt::array_header<DrawingFont>(font);
		civ3::crt::destroy_array_elements(font);
		if (flags & 1) civ3::crt::operator_delete(array);
		return array;
	}
	font->~DrawingFont();
	if (flags & 1) civ3::crt::operator_delete(font);
	return font;
}
DrawingFont* civ3::DrawingFontTable::get(const int32_t size, int32_t style) {
	DrawingFontTable* table = this;

	int32_t index=static_cast<int32_t>(static_cast<uint32_t>(size)-static_cast<uint32_t>(table->minimum))/table->step;
	if (style<0) style=0;
	if (style>255) style=256;
	if (index<0) index=0;
	const int32_t count=table->count;
	if (count<=index) index=count;
	return &table->fonts[count * static_cast<uint32_t>(style) + static_cast<uint32_t>(index)];
}
uint32_t civ3::engine::font_global_initialize() {civ3::engine::font_global_construct();return civ3::engine::font_global_register();}
civ3::DrawingFont* civ3::engine::font_global_construct() { return new (&civ3::global_font()) DrawingFont; }
uint32_t civ3::engine::font_global_register() {return platform::lifetime::on_exit(&civ3::engine::font_global_destruct);}
void civ3::engine::font_global_destruct() { std::destroy_at(&civ3::global_font()); }
