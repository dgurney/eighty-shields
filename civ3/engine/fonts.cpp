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

uint32_t length(rc::Cpu& c, gaddr<const void> text) {
	return static_cast<uint32_t>(Bytes(c, text).str().size());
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

civ3::DrawingFont civ3::engine::font_construct(rc::Cpu&, const civ3::DrawingFont font) {
	font.vtable()=CIV3_VTABLE(font_vtable);font.jgl_font()=0;
	return font;
}
CIV3_ADAPTER(font_construct, civ3::engine::font_construct);
void civ3::engine::font_release(rc::Cpu& c, const civ3::DrawingFont font) {
	if (font.jgl_font()) jgl_object_ptr(c)->destroy_font(c, font.jgl_font());
	font.baseline_height()=0;font.line_height()=0;font.ascent()=0;font.descent()=0;font.extra_height()=-1;
	return;
}
CIV3_ADAPTER(font_release, civ3::engine::font_release);
void civ3::engine::font_destruct(rc::Cpu& c, const civ3::DrawingFont font) {
	font.vtable()=CIV3_VTABLE(font_vtable);
	civ3::direct<font_release>(c, font);
}
CIV3_ADAPTER(font_destruct, civ3::engine::font_destruct);
uint32_t civ3::engine::font_create(rc::Cpu& c, DrawingFont font, gaddr<const char> name, uint32_t size, uint32_t style) {
	if (!name) return 3;
	civ3::direct<font_release>(c, font);
	font.jgl_font() = jgl_object_ptr(c)->make_font(c, font ? font.jgl_font().ptr() : nullptr);
	return font.jgl_font()->create(c, name, size, style);
}
CIV3_ADAPTER(font_create, civ3::engine::font_create);

uint32_t civ3::engine::font_create_file(rc::Cpu& c, DrawingFont font, gaddr<const char> path, gaddr<const char> name,
                                        uint32_t size, uint32_t style) {
	if (!path || !name) return 0x10;
	civ3::direct<font_release>(c, font);
	font.jgl_font() = jgl_object_ptr(c)->make_font(c, font ? font.jgl_font().ptr() : nullptr);
	return font.jgl_font()->create_file(c, path, name, size, style);
}
CIV3_ADAPTER(font_create_file, civ3::engine::font_create_file);

uint32_t civ3::engine::font_text_width(rc::Cpu& c, const civ3::DrawingFont font, const gaddr<const char> text) {

	if (!font.jgl_font()||!text) return 0;
	return font.jgl_font()->text_width(c, text, length(c, text));
}
CIV3_ADAPTER(font_text_width, civ3::engine::font_text_width);
uint32_t civ3::engine::font_text_width_n(rc::Cpu& c, const civ3::DrawingFont font, const gaddr<const char> text, int32_t count) {

	if (!font.jgl_font()||!text) return 0;
	if (count > 0) {
		const char* begin = civ3::host_text(c, text);
		if (const void* end = std::memchr(begin, 0, static_cast<size_t>(count)))
			count = static_cast<int32_t>(static_cast<const char*>(end) - begin);
	}
	return font.jgl_font()->text_width(c, text, count);
}
CIV3_ADAPTER(font_text_width_n, civ3::engine::font_text_width_n);
civ3::gaddr<const char> civ3::engine::font_wrap_text(rc::Cpu& c, DrawingFont font, gaddr<const char> text,
                                                     gaddr<int32_t> width_left, uint32_t remaining) {
	const Local<int32_t> out = deref(c, width_left);
	const gaddr<const char> first = text;
	gaddr<const char> at = first;
	int32_t available = out;
	const auto consumed = [&] {
		text_flow_used(c) += static_cast<int32_t>(static_cast<uint32_t>(out.get()) - static_cast<uint32_t>(available));
		out.set(available);
		return gaddr<const char>(nullptr);
	};
	for (;;) {
		if (!remaining) return consumed();
		const Bytes next(c, at + 1);
		const uint8_t* data = next.contiguous_data();
		const auto* found = static_cast<const uint8_t*>(std::memchr(data, ' ', remaining));
		if (!found) break;
		const gaddr<const char> space = (next + static_cast<uint32_t>(found - data)).ptr<const char>();
		const uint32_t width = civ3::direct<font_text_width_n>(c, font, at, static_cast<int32_t>(space - at));
		available = static_cast<int32_t>(static_cast<uint32_t>(available) - width);
		if (available < 0) {
			out.set(0);
			if (at != first) return at + 1;
			return text_flow_used(c) ? at : space + 1;
		}
		remaining = static_cast<uint32_t>((at + static_cast<int32_t>(remaining)) - space);
		at = space;
	}
	const uint32_t width = civ3::direct<font_text_width_n>(c, font, at, static_cast<int32_t>(remaining));
	available = static_cast<int32_t>(static_cast<uint32_t>(available) - width);
	if (available >= 0) return consumed();
	out.set(0);
	if (at != first) return at + 1;
	return text_flow_used(c) ? at : 0;
}
CIV3_ADAPTER(font_wrap_text, civ3::engine::font_wrap_text);

uint32_t civ3::engine::fonts_initialize(rc::Cpu& c, const civ3::DrawingFont font) {
	if (!font) return 3;
	civ3::direct<civ3::engine::fonts_shutdown>(c);
	const uint32_t result=jgl_object_ptr(c)->initialize_fonts(c);
	if (result) return result;
	default_font_ptr(c) = font;
	if (!font.jgl_font()) return civ3::direct<font_create>(c, font, ::source_literals::font_default_name.ptr(), 12, 0);
	return 0;
}
CIV3_ADAPTER(fonts_initialize, civ3::engine::fonts_initialize);
void civ3::engine::fonts_shutdown(rc::Cpu& c) {
	if (jgl_object_ptr(c)) jgl_object_ptr(c)->shutdown_fonts(c);
	default_font_ptr(c) = nullptr;
	return;
}
CIV3_ADAPTER(fonts_shutdown, civ3::engine::fonts_shutdown);
civ3::DrawingFontTable civ3::engine::font_table_construct(rc::Cpu&, const civ3::DrawingFontTable table) {
	table.vtable()=CIV3_VTABLE(font_table_vtable);
	table.count()=0;table.fonts()=nullptr;
	return table;
}
CIV3_ADAPTER(font_table_construct, civ3::engine::font_table_construct);
void civ3::engine::font_table_release(rc::Cpu& c, const civ3::DrawingFontTable table) {
	if (table.fonts()) table.fonts()->delete_fonts(c, 3);
	table.fonts()=nullptr;
	return;
}
CIV3_ADAPTER(font_table_release, civ3::engine::font_table_release);
// Its deleting destructor (slot 0): its own vtable, its fonts released.
civ3::DrawingFontTable civ3::engine::font_table_delete(rc::Cpu& c, DrawingFontTable table, uint32_t flags) {
	table.vtable() = CIV3_VTABLE(font_table_vtable);
	civ3::direct<font_table_release>(c, table);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, table.ptr());
	return table;
}
CIV3_ADAPTER(font_table_delete, civ3::engine::font_table_delete);

uint32_t civ3::engine::font_table_create(rc::Cpu& c, DrawingFontTable table, gaddr<const char> path,
                                         gaddr<const char> name, int32_t low, int32_t high, int32_t step) {
	if (!step) return 3;
	civ3::direct<font_table_release>(c, table);
	table.step() = step;
	table.maximum() = high;
	table.minimum() = low;
	const int32_t count = static_cast<int32_t>(static_cast<uint32_t>(high) - static_cast<uint32_t>(low)) / step + 1;
	table.count() = count;
	const uint32_t all = static_cast<uint32_t>(count) * 8;
	constexpr uint32_t font_size = sizeof(DrawingFontLayout);
	const gaddr<void> block = civ3::direct<civ3::crt::operator_new>(c, all * font_size + FontArray::header_size);
	const FontArray fonts = FontArray(c, block.as<FontArray>());
	table.fonts().set(fonts ? fonts.first() : DrawingFont::none(c));
	if (!fonts) return 4;
	fonts.count() = all;
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, fonts.first().ptr(), font_size, all,
	                                                        code_of<&font_construct>(), code_of<&font_destruct>());
	for (uint32_t style = 0; style < 8; ++style) {
		int32_t size = low;
		for (uint32_t i = 0; size <= high; ++i, size = static_cast<int32_t>(static_cast<uint32_t>(size) + step)) {
			const DrawingFont font = table.fonts()[static_cast<uint32_t>(count) * style + i];
			const uint32_t result = path ? civ3::direct<font_create_file>(c, font, path, name, size, style)
			                                  : civ3::direct<font_create>(c, font, name, size, style);
			if (result) return result;
		}
	}
	return 0;
}
CIV3_ADAPTER(font_table_create, civ3::engine::font_table_create);

civ3::gaddr<void> civ3::engine::font_delete(rc::Cpu& c, DrawingFont font, uint32_t flags) {
	if (flags & 2) {
		const FontArray array = FontArray::from_first(font);
		civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, font.ptr(), sizeof(DrawingFontLayout), array.count(),
		                                                       code_of<&font_destruct>());
		if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, array.ptr());
		return array.ptr();
	}
	font.vtable() = CIV3_VTABLE(font_vtable);
	civ3::direct<font_release>(c, font);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, font.ptr());
	return font.ptr();
}
CIV3_ADAPTER(font_delete, civ3::engine::font_delete);

DrawingFont civ3::engine::font_table_get(rc::Cpu&, const civ3::DrawingFontTable table, const int32_t size, int32_t style) {

	int32_t index=static_cast<int32_t>(static_cast<uint32_t>(size)-static_cast<uint32_t>(table.minimum()))/table.step();
	if (style<0) style=0;
	if (style>255) style=256;
	if (index<0) index=0;
	const int32_t count=table.count();
	if (count<=index) index=count;
	return table.fonts()[static_cast<uint32_t>(count) * static_cast<uint32_t>(style) + static_cast<uint32_t>(index)];
}
CIV3_ADAPTER(font_table_get, civ3::engine::font_table_get);
uint32_t civ3::engine::font_global_initialize(rc::Cpu& c) {civ3::direct<civ3::engine::font_global_construct>(c);return civ3::direct<civ3::engine::font_global_register>(c);}
CIV3_ADAPTER(font_global_initialize, civ3::engine::font_global_initialize);
civ3::DrawingFont civ3::engine::font_global_construct(rc::Cpu& c) {return civ3::direct<civ3::engine::font_construct>(c,
	global_font(c));}
CIV3_ADAPTER(font_global_construct, civ3::engine::font_global_construct);
uint32_t civ3::engine::font_global_register(rc::Cpu&) {return platform::lifetime::on_exit(&civ3::engine::font_global_destruct);}
CIV3_ADAPTER(font_global_register, civ3::engine::font_global_register);
void civ3::engine::font_global_destruct(rc::Cpu& c) {
	global_font(c).vtable()=CIV3_VTABLE(font_vtable);
	civ3::direct<civ3::engine::font_release>(c, global_font(c));
}
CIV3_ADAPTER(font_global_destruct, civ3::engine::font_global_destruct);
