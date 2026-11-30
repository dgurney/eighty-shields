// Wrapped text, text in a rectangle and the incremental paragraph cursor.
//
// A wrap gives Surface::wrap_text the width left in a dword that it lowers by
// what it takes; that dword stays in guest memory, a slot below the entry esp
// (where the originals have a local) or the first argument's slot (where they
// reuse it), and the calls that follow go below it.

#include "civ3/engine/text.h"
#include "civ3/engine/state.h"
#include "civ3/guest/global.h"
#include "civ3/engine/source_literals.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_dropdown_limit, "Maximum drop down spots exceeded!");

} // namespace source_literals
} // namespace

#include "platform/dialog.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/text_layout.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/regions.h"

#include <algorithm>

namespace {

using civ3::Clip;
using civ3::Surface;
using civ3::TextFlow;
using civ3::FixedString;
namespace engine = civ3::engine;

CIV3_GLOBAL(text_flow_buffer, text_flow_buffer, civ3::FixedString<1024>);

// The styles and tag that the flows leave cleared as they end.
void reset_styles(Surface* surface) {
	surface->draw_style = 0;
	surface->measure_style = 0;
	surface->wrap_style = 0;
	surface->tag = 0;
}

enum class Alignment { left, centred, right };

// The text wrapped to `width` from (x, y), a line at a time, each drawn
// aligned; the y after the last line. Left and right alignment take the
// surface's indent for the lines after the first (left moves x by it too);
// left alignment keeps each line's start in `lines` where it is given, its
// count in `count_out`, and the last draw's result in last_text_x.
// `available` is the guest dword for the width left, `depth` where the
// calls go.
uint32_t wrapped(Surface* surface, const char* text, int32_t x, int32_t y, int32_t width, Alignment alignment, const char** lines = 0, uint32_t* count_out = 0) {
	civ3::text_flow_used() = 0;
	surface->lines = 0;
	if (alignment != Alignment::centred) surface->pending_indent = surface->indent;
	uint32_t written = 0;
	for (;;) {
		if (lines) (*(lines + static_cast<int32_t>(written++))) = text;
		int32_t available = width;
		civ3::text_flow_used() = 0;
		const char* const next =
			surface->Surface::wrap_text(text, civ3::pointer_from_host<int32_t>(&available), static_cast<uint32_t>(std::strlen(text)));
		const uint32_t count = next ? static_cast<uint32_t>(next - text) : static_cast<uint32_t>(std::strlen(text));
		const auto ux = static_cast<uint32_t>(x), uy = static_cast<uint32_t>(y);
		switch (alignment) {
		case Alignment::left:
			civ3::last_text_x() = surface->Surface::draw_text(text, ux, uy, count);
			break;
		case Alignment::centred:
			surface->Surface::draw_text_centered(text, ux, uy, width, count);
			break;
		case Alignment::right:
			surface->Surface::draw_text_right(text, ux, uy, count);
			break;
		}
		surface->lines += 1;
		y += static_cast<int32_t>(surface->Surface::line_height());
		if (alignment != Alignment::centred && surface->pending_indent) {
			const int32_t indent = surface->pending_indent;
			width -= indent;
			if (alignment == Alignment::left) x += indent;
			surface->pending_indent = 0;
		}
		if (!next) break;
		text = next;
	}
	if (count_out) (*count_out) = written;
	return static_cast<uint32_t>(y);
}

} // namespace

// draw_text_in(text, x, y, width, height, count): in_rect's, of that area.
uint32_t civ3::Surface::draw_text_in(const char* input_text, uint32_t input_x, uint32_t input_y, uint32_t input_width, uint32_t input_height, int32_t input_length) {
	Surface* surface = this;
	const char* const text = input_text;
	const uint32_t x = input_x, y = input_y, width = input_width, height = input_height, count = static_cast<uint32_t>(input_length);
	// The rectangle, where the original's frame has it.
	Clip rect_storage{};
	Clip* rect = &rect_storage;
	rect->left = static_cast<int32_t>(x);
	rect->top = static_cast<int32_t>(y);
	rect->right = static_cast<int32_t>(x + width);
	rect->bottom = static_cast<int32_t>(y + height);
	return surface->Surface::draw_text_in_rect(text, rect, count);
}
// draw_text_in_rect(text, rect, count): the first `count` bytes centred in
// the rectangle, centred by the whole text's width; 0, or 3 without a font.
uint32_t civ3::Surface::draw_text_in_rect(const char* text, Clip* rect, int32_t requested) {
	Surface* surface = this;
	if (!text || !rect) return 0;
	civ3::DrawingFont* font = surface->fonts[0];
	if (!font || !font->jgl_font) return 3;
	const int32_t full = static_cast<int32_t>(std::strlen(text));
	const int32_t count = std::min(full, requested);
	if (count <= 0) return 0;
	const int32_t left = rect->left, top = rect->top, right = rect->right, bottom = rect->bottom;
	const int32_t width = static_cast<int32_t>(surface->Surface::text_width(text));
	const int32_t x = left + (right - left - width) / 2;
	const int32_t height = static_cast<int32_t>(surface->Surface::baseline_height());
	const int32_t y = top + (bottom - top - height) / 2;
	return surface->Surface::render_text_run(text, x, y, count);
}
// draw_wrapped_text(text, rect, lines, count_out): left-aligned in the
// rectangle's width from its corner; the y after it, or the top without text.
uint32_t civ3::Surface::draw_wrapped_text(const char* input_text, Clip* rect, const char** input_lines, uint32_t* input_count_out) {
	Surface* surface = this;
	if (!input_text || !rect) return static_cast<uint32_t>(rect->top);
	return wrapped(surface, input_text, rect->left, rect->top, rect->right - rect->left, Alignment::left, input_lines, input_count_out);
}
// draw_wrapped_at(text, x, y, width): left-aligned; y without text or width.
uint32_t civ3::Surface::draw_wrapped_at(const char* input_text, int32_t input_x, int32_t input_y, int32_t input_width) {
	Surface* surface = this;
	if (!input_text || !static_cast<uint32_t>(input_width)) return static_cast<uint32_t>(input_y);
	return wrapped(surface, input_text, input_x, input_y, input_width, Alignment::left);
}
// draw_text_fit(text, x, y, width): each line centred in the width.
uint32_t civ3::Surface::draw_text_fit(const char* input_text, int32_t input_x, int32_t input_y, int32_t input_width) {
	Surface* surface = this;
	if (!input_text) return static_cast<uint32_t>(input_y);
	return wrapped(surface, input_text, input_x, input_y, input_width, Alignment::centred);
}
// draw_text_fit_in_rect(text, rect): centred in the rectangle's width.
uint32_t civ3::Surface::draw_text_fit_in_rect(const char* input_text, Clip* rect) {
	Surface* surface = this;
	if (!input_text || !rect) return static_cast<uint32_t>(rect->top);
	return wrapped(surface, input_text, rect->left, rect->top, rect->right - rect->left, Alignment::centred);
}
// draw_wrapped_right(text, x, y, width): each line right-aligned at x.
uint32_t civ3::Surface::draw_wrapped_right(const char* input_text, int32_t input_x, int32_t input_y, int32_t input_width) {
	Surface* surface = this;
	if (!input_text) return static_cast<uint32_t>(input_y);
	return wrapped(surface, input_text, input_x, input_y, input_width, Alignment::right);
}
// The paragraph cursor (text_flow, 0x00cab2b4): a measure of how tall
// paragraphs wrapped to a width are, or their drawing, appended a piece at a
// time; its `used` is the wrap's cumulative width (text_flow_used).

// begin_measure(text, width): the measure started, the text appended.
uint32_t civ3::Surface::begin_text_measure(const char* input_text, int32_t input_width) {
	Surface* surface = this;
	TextFlow* flow = &text_flow_state();
	surface->lines = 0;
	surface->pending_indent = surface->indent;
	surface->tag = 0;
	flow->y = 0;
	flow->used = 0;
	flow->width = input_width;
	return surface->Surface::append_text_measure(input_text);
}
// append_measure(text): the text measured on from where the last ended; the
// height so far, or 0 without a measure. The first font is the default one
// where it has none.
uint32_t civ3::Surface::append_text_measure(const char* input_text) {
	Surface* surface = this;
	TextFlow* flow = &text_flow_state();
	const char* text = input_text;
	if (!flow->width) return 0;
	if (!text) return static_cast<uint32_t>(flow->y);
	if (!surface->fonts[0]) surface->fonts[0] = default_font();
	int32_t available{};
	while (static_cast<uint8_t>(text[0])) {
		available = flow->width - flow->used;
		text = surface->Surface::wrap_text(text, civ3::pointer_from_host<int32_t>(&available), static_cast<uint32_t>(std::strlen(text)));
		if (!text) {
			flow->used += static_cast<int32_t>(
				surface->Surface::text_width(::civ3::source_literals::str_space.ptr()));
			break;
		}
		surface->lines += 1;
		const int32_t height = static_cast<int32_t>(surface->Surface::line_height());
		flow->used = 0;
		flow->y += height;
		if (surface->pending_indent) {
			flow->width -= surface->pending_indent;
			surface->pending_indent = 0;
		}
	}
	return static_cast<uint32_t>(flow->y);
}
// end_measure(): a line more for what was left on the last one; the height.
uint32_t civ3::Surface::end_text_measure() {
	Surface* surface = this;
	TextFlow* flow = &text_flow_state();
	if (flow->used) {
		flow->y += static_cast<int32_t>(surface->Surface::line_height());
		surface->lines += 1;
	}
	flow->width = 0;
	reset_styles(surface);
	return static_cast<uint32_t>(flow->y);
}
// begin_flow(text, x, y, width): the drawing started at (x, y), the text
// appended.
uint32_t civ3::Surface::begin_text_flow(const char* input_text, int32_t input_x, int32_t input_y, int32_t input_width) {
	Surface* surface = this;
	TextFlow* flow = &text_flow_state();
	surface->pending_indent = surface->indent;
	surface->lines = 0;
	flow->x = input_x;
	flow->used = 0;
	flow->y = input_y;
	flow->width = input_width;
	surface->tag = 0;
	text_flow_buffer()[0] = 0;
	return surface->Surface::append_text_flow(input_text);
}
// append_flow(text): the text added to the line being built (after a space
// where it has some), each full line drawn as it fills; the y so far, or 0
// without a flow.
uint32_t civ3::Surface::append_text_flow(const char* input_text) {
	Surface* surface = this;
	TextFlow* flow = &text_flow_state();
	FixedString<1024>& buffer = text_flow_buffer();
	const char* text = input_text;
	if (!flow->width) return 0;
	if (!text || !static_cast<uint8_t>(text[0])) return static_cast<uint32_t>(flow->y);
	int32_t available{};
	for (;;) {
		if (buffer[0]) {
			buffer.append((::civ3::source_literals::str_space.ptr()));
			flow->used += static_cast<int32_t>(
				surface->Surface::text_width(::civ3::source_literals::str_space.ptr()));
		}
		const char* next = text;
		if (flow->used < flow->width) {
			available = flow->width - flow->used;
			next = surface->Surface::wrap_text(text, &available, static_cast<uint32_t>(std::strlen(text)));
		}
		// What one line holds, which the buffer's 1024 bytes always fit.
		if (!next) {
			buffer.append(text);
			break;
		}
		buffer.append(std::string_view(text, static_cast<size_t>(next - text)));
		surface->Surface::draw_text(buffer.ptr(), flow->x, flow->y, static_cast<uint32_t>(buffer.size()));
		buffer[0] = 0;
		flow->used = 0;
		surface->lines += 1;
		flow->y += static_cast<int32_t>(surface->Surface::line_height());
		if (surface->pending_indent) {
			flow->width -= surface->pending_indent;
			flow->x += surface->pending_indent;
			surface->pending_indent = 0;
		}
		text = next;
	}
	return static_cast<uint32_t>(flow->y);
}
// end_flow(): the last line drawn where it has text; the y after it.
uint32_t civ3::Surface::end_text_flow() {
	Surface* surface = this;
	TextFlow* flow = &text_flow_state();
	FixedString<1024>& buffer = text_flow_buffer();
	if (buffer[0]) {
		surface->Surface::draw_text(buffer.ptr(), flow->x, flow->y, static_cast<uint32_t>(buffer.size()));
		flow->y += static_cast<int32_t>(surface->Surface::line_height());
		surface->lines += 1;
	}
	buffer[0] = 0;
	flow->width = 0;
	reset_styles(surface);
	return static_cast<uint32_t>(flow->y);
}
// draw_paragraphs(list, x, y, width, flags): the paragraphs of a name list
// (each item's name its text, its unknown_8 its kind), from its first or,
// with flags bit 1, from its cursor, flowed from (x, y) in the width until
// the y passes the surface's height; the y after them. A paragraph of kind 0
// goes on the line before; one of another kind ends the flow and starts
// another: kind 3 a line lower, kind 2 after its own text centred, the
// others with its own text. The surface's paragraph hook, where it has one,
// is called with each node's id and kind first.
uint32_t civ3::Surface::draw_paragraphs(NameList* list, uint32_t input_x, int32_t input_y, uint32_t input_width, uint32_t input_flags) {
	Surface* surface = this;
	const uint32_t x = input_x, width = input_width, flags = input_flags;
	if (!list || !list->count) return static_cast<uint32_t>(input_y);
	if (!(flags & 2) && list->count - 1 >= 0) {
		list->index = 0;
		list->cursor = list->first;
	}
	const auto node = [&] { return static_cast<civ3::NameNode*>(list->cursor); };
	const auto kind_now = [&]() -> uint32_t { return list->first ? node()->item->unknown_8 : 0; };
	const auto text_now = [&]() -> const char* { return list->first ? reinterpret_cast<const char*>(node()->item->name) : nullptr; };
	const auto notify = [&](uint32_t kind) {
		if (const auto hook(surface->paragraph_hook); hook)
			hook(list->first ? node()->id : 0, kind);
	};
	// A flow started for a paragraph of `kind`; y as it starts.
	int32_t y = input_y;
	const auto begin = [&](uint32_t kind) {
		const char* text = nullptr;
		if (kind == 3) {
			y += static_cast<int32_t>(surface->Surface::line_height());
		} else if (kind == 2) {
			y = static_cast<int32_t>(surface->Surface::draw_text_fit(text_now(), x, y, width));
		} else {
			text = text_now();
		}
		surface->Surface::begin_text_flow(text, x, y, width);
	};
	const uint32_t first_kind = kind_now();
	notify(first_kind);
	begin(first_kind);
	while (list->index < list->count - 1) {
		::civ3::JglSurface* jgl = surface->jgl_surface;
		const int32_t height = jgl ? static_cast<int32_t>(jgl->get_height()) : 0;
		if (y > height) break;
		list->next();
		const uint32_t kind = kind_now();
		if (list->first && kind) {
			const int32_t ended = static_cast<int32_t>(surface->Surface::end_text_flow());
			notify(kind);
			if (ended >= y) y = ended;
			begin(kind);
		} else {
			notify(kind);
			surface->Surface::append_text_flow(text_now());
		}
	}
	const int32_t ended = static_cast<int32_t>(surface->Surface::end_text_flow());
	return static_cast<uint32_t>(ended >= y ? ended : y);
}
// add_dropdown_spot(id, detail, x, y, width, height): a drop-down's area
// added to the surface's hit regions, without a tooltip; past the 20th since
// the surface's spots were reset, a warning box instead, its result returned.
// The count goes up either way.
uint32_t civ3::Surface::add_dropdown_spot(int32_t input_id, int32_t input_detail, int32_t input_x, int32_t input_y, int32_t input_width, int32_t input_height) {
	Surface* surface = this;
	surface->dropdown_count += 1;
	if (static_cast<int32_t>(surface->dropdown_count) > 20)
		return static_cast<uint32_t>(platform::dialog::message(civ3::host_text(::source_literals::str_dropdown_limit.ptr()), civ3::host_text(::civ3::source_literals::str_warning.ptr())));
	return static_cast<uint32_t>(civ3::ui::region_map_add(&surface->dropdown_spots, static_cast<int32_t>(static_cast<uint32_t>(input_id)), static_cast<int32_t>(static_cast<uint32_t>(input_detail)), input_x, input_y, input_width, static_cast<int32_t>(static_cast<uint32_t>(input_height)), static_cast<const char*>(nullptr)));
}
