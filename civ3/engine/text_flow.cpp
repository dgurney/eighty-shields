// Wrapped text, text in a rectangle and the incremental paragraph cursor.
//
// A wrap gives surface_wrap_text the width left in a dword that it lowers by
// what it takes; that dword stays in guest memory, a slot below the entry esp
// (where the originals have a local) or the first argument's slot (where they
// reuse it), and the calls that follow go below it.

#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/text_run.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/code.h"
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
#include "civ3/guest/override.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/regions.h"

#include <algorithm>

namespace {

using civ3::Clip;
using civ3::Surface;
using civ3::TextFlow;
using civ3::Bytes;
using civ3::gaddr;
using civ3::Local;
namespace engine = civ3::engine;

uint32_t length(const rc::Cpu& c, gaddr<const void> text) {
	return static_cast<uint32_t>(Bytes(c, text).str().size());
}

// The styles and tag that the flows leave cleared as they end.
void reset_styles(Surface surface) {
	surface.draw_style() = 0;
	surface.measure_style() = 0;
	surface.wrap_style() = 0;
	surface.tag() = 0;
}

enum class Alignment { left, centred, right };

// The text wrapped to `width` from (x, y), a line at a time, each drawn
// aligned; the y after the last line. Left and right alignment take the
// surface's indent for the lines after the first (left moves x by it too);
// left alignment keeps each line's start in `lines` where it is given, its
// count in `count_out`, and the last draw's result in last_text_x.
// `available` is the guest dword for the width left, `depth` where the
// calls go.
uint32_t wrapped(rc::Cpu& c, Surface surface, gaddr<const char> text, int32_t x, int32_t y, int32_t width,
                 Alignment alignment, Local<int32_t> available, uint32_t depth, gaddr<gaddr<const char>> lines = 0, gaddr<uint32_t> count_out = 0) {
	civ3::text_flow_used(c) = 0;
	surface.lines() = 0;
	if (alignment != Alignment::centred) surface.pending_indent() = surface.indent();
	uint32_t written = 0;
	for (;;) {
		if (lines) Bytes(c, lines).at<gaddr<const char>>(4 * written++).set(text);
		available.set(width);
		civ3::text_flow_used(c) = 0;
		const civ3::gaddr<const char> next =
			civ3::direct_at<engine::surface_wrap_text>(c, depth, surface, text, available.ptr(), length(c, text));
		const uint32_t count = next ? static_cast<uint32_t>(next - text) : length(c, text);
		const auto ux = static_cast<uint32_t>(x), uy = static_cast<uint32_t>(y);
		switch (alignment) {
		case Alignment::left:
			civ3::last_text_x(c) = civ3::direct_at<engine::surface_draw_text>(c, depth, surface, text, ux, uy, count);
			break;
		case Alignment::centred:
			civ3::direct_at<engine::surface_draw_text_centered>(c, depth, surface, text, ux, uy, width, count);
			break;
		case Alignment::right:
			civ3::direct_at<engine::surface_draw_text_right>(c, depth, surface, text, ux, uy, count);
			break;
		}
		surface.lines() += 1;
		y += static_cast<int32_t>(civ3::direct_at<engine::surface_line_height>(c, depth, surface));
		if (alignment != Alignment::centred && surface.pending_indent()) {
			const int32_t indent = surface.pending_indent();
			width -= indent;
			if (alignment == Alignment::left) x += indent;
			surface.pending_indent() = 0;
		}
		if (!next) break;
		text = next;
	}
	if (count_out) civ3::deref(c, count_out).set(written);
	return static_cast<uint32_t>(y);
}

} // namespace

// draw_text_in(text, x, y, width, height, count): in_rect's, of that area.
uint32_t civ3::engine::surface_draw_text_in(rc::Cpu& c, Surface surface, gaddr<const char> input_text, uint32_t input_x, uint32_t input_y, uint32_t input_width, uint32_t input_height, int32_t input_length) {
	const gaddr<const char> text = input_text;
	const uint32_t x = input_x, y = input_y, width = input_width, height = input_height, count = static_cast<uint32_t>(input_length);
	// The rectangle, where the original's frame has it.
	const Clip rect = civ3::Frame(c).local<Clip>(0x10);
	rect.left() = static_cast<int32_t>(x);
	rect.top() = static_cast<int32_t>(y);
	rect.right() = static_cast<int32_t>(x + width);
	rect.bottom() = static_cast<int32_t>(y + height);
	return civ3::direct_at<surface_draw_text_in_rect>(c, 0x14, surface, text, rect, count);
}
CIV3_ADAPTER(surface_draw_text_in, civ3::engine::surface_draw_text_in);

// draw_text_in_rect(text, rect, count): the first `count` bytes centred in
// the rectangle, centred by the whole text's width; 0, or 3 without a font.
uint32_t civ3::engine::surface_draw_text_in_rect(rc::Cpu& c, Surface surface, gaddr<const char> text, Clip rect, int32_t requested) {
	if (!text || !rect) return 0;
	const civ3::DrawingFont font = *surface.fonts()[0];
	if (!font || !font.jgl_font()) return 3;
	const int32_t full = static_cast<int32_t>(length(c, text));
	const int32_t count = std::min(full, requested);
	if (count <= 0) return 0;
	const int32_t left = rect.left(), top = rect.top(), right = rect.right(), bottom = rect.bottom();
	const int32_t width = static_cast<int32_t>(civ3::direct<surface_text_width>(c, surface, text));
	const int32_t x = left + (right - left - width) / 2;
	const int32_t height = static_cast<int32_t>(civ3::direct<surface_baseline_height>(c, surface));
	const int32_t y = top + (bottom - top - height) / 2;
	return civ3::direct<surface_render_text_run>(c, surface, text, x, y, count);
}
CIV3_ADAPTER(surface_draw_text_in_rect, civ3::engine::surface_draw_text_in_rect);

// draw_wrapped_text(text, rect, lines, count_out): left-aligned in the
// rectangle's width from its corner; the y after it, or the top without text.
uint32_t civ3::engine::surface_draw_wrapped_text(rc::Cpu& c, Surface surface, gaddr<const char> input_text, Clip rect, gaddr<gaddr<const char>> input_lines, gaddr<uint32_t> input_count_out) {
	if (!input_text || !rect) return static_cast<uint32_t>(rect.top());
	return wrapped(c, surface, input_text, rect.left(), rect.top(), rect.right() - rect.left(), Alignment::left,
	               Frame(c).local<int32_t>(4), 4, input_lines, input_count_out);
}
CIV3_ADAPTER(surface_draw_wrapped_text, civ3::engine::surface_draw_wrapped_text);

// draw_wrapped_at(text, x, y, width): left-aligned; y without text or width.
uint32_t civ3::engine::surface_draw_wrapped_at(rc::Cpu& c, Surface surface, gaddr<const char> input_text, int32_t input_x, int32_t input_y, int32_t input_width) {
	if (!input_text || !static_cast<uint32_t>(input_width)) return static_cast<uint32_t>(input_y);
	return wrapped(c, surface, input_text, input_x, input_y,
	               input_width, Alignment::left, Frame(c).arg<int32_t>(0), 0);
}
CIV3_ADAPTER(surface_draw_wrapped_at, civ3::engine::surface_draw_wrapped_at);

// draw_text_fit(text, x, y, width): each line centred in the width.
uint32_t civ3::engine::surface_draw_text_fit(rc::Cpu& c, Surface surface, gaddr<const char> input_text, int32_t input_x, int32_t input_y, int32_t input_width) {
	if (!input_text) return static_cast<uint32_t>(input_y);
	return wrapped(c, surface, input_text, input_x, input_y,
	               input_width, Alignment::centred, Frame(c).arg<int32_t>(0), 0);
}
CIV3_ADAPTER(surface_draw_text_fit, civ3::engine::surface_draw_text_fit);

// draw_text_fit_in_rect(text, rect): centred in the rectangle's width.
uint32_t civ3::engine::surface_draw_text_fit_in_rect(rc::Cpu& c, Surface surface, gaddr<const char> input_text, Clip rect) {
	if (!input_text || !rect) return static_cast<uint32_t>(rect.top());
	return wrapped(c, surface, input_text, rect.left(), rect.top(), rect.right() - rect.left(),
	               Alignment::centred, Frame(c).local<int32_t>(4), 4);
}
CIV3_ADAPTER(surface_draw_text_fit_in_rect, civ3::engine::surface_draw_text_fit_in_rect);

// draw_wrapped_right(text, x, y, width): each line right-aligned at x.
uint32_t civ3::engine::surface_draw_wrapped_right(rc::Cpu& c, Surface surface, gaddr<const char> input_text, int32_t input_x, int32_t input_y, int32_t input_width) {
	if (!input_text) return static_cast<uint32_t>(input_y);
	return wrapped(c, surface, input_text, input_x, input_y,
	               input_width, Alignment::right, Frame(c).arg<int32_t>(0), 0);
}
CIV3_ADAPTER(surface_draw_wrapped_right, civ3::engine::surface_draw_wrapped_right);

// The paragraph cursor (text_flow, 0x00cab2b4): a measure of how tall
// paragraphs wrapped to a width are, or their drawing, appended a piece at a
// time; its `used` is the wrap's cumulative width (text_flow_used).

// begin_measure(text, width): the measure started, the text appended.
uint32_t civ3::engine::surface_begin_text_measure(rc::Cpu& c, Surface surface, gaddr<const char> input_text, int32_t input_width) {
	const TextFlow flow = text_flow_state(c);
	surface.lines() = 0;
	surface.pending_indent() = surface.indent();
	surface.tag() = 0;
	flow.y() = 0;
	flow.used() = 0;
	flow.width() = input_width;
	return civ3::direct<surface_append_text_measure>(c, surface, input_text);
}
CIV3_ADAPTER(surface_begin_text_measure, civ3::engine::surface_begin_text_measure);

// append_measure(text): the text measured on from where the last ended; the
// height so far, or 0 without a measure. The first font is the default one
// where it has none.
uint32_t civ3::engine::surface_append_text_measure(rc::Cpu& c, Surface surface, gaddr<const char> input_text) {
	const TextFlow flow = text_flow_state(c);
	gaddr<const char> text = input_text;
	if (!flow.width()) return 0;
	if (!text) return static_cast<uint32_t>(flow.y());
	if (!surface.fonts()[0]) surface.fonts()[0] = default_font_ptr(c).get();
	const Local<int32_t> available = Frame(c).arg<int32_t>(0);
	while (Bytes(c, text).at<uint8_t>(0)) {
		available.set(flow.width() - flow.used());
		text = civ3::direct<surface_wrap_text>(c, surface, text, available.ptr(), length(c, text));
		if (!text) {
			flow.used() += static_cast<int32_t>(
				civ3::direct<surface_text_width>(c, surface, ::civ3::source_literals::str_space.ptr()));
			break;
		}
		surface.lines() += 1;
		const int32_t height = static_cast<int32_t>(civ3::direct<surface_line_height>(c, surface));
		flow.used() = 0;
		flow.y() += height;
		if (surface.pending_indent()) {
			flow.width() -= surface.pending_indent();
			surface.pending_indent() = 0;
		}
	}
	return static_cast<uint32_t>(flow.y());
}
CIV3_ADAPTER(surface_append_text_measure, civ3::engine::surface_append_text_measure);

// end_measure(): a line more for what was left on the last one; the height.
uint32_t civ3::engine::surface_end_text_measure(rc::Cpu& c, const civ3::Surface surface) {
	const TextFlow flow = text_flow_state(c);
	if (flow.used()) {
		flow.y() += static_cast<int32_t>(civ3::direct<surface_line_height>(c, surface));
		surface.lines() += 1;
	}
	flow.width() = 0;
	reset_styles(surface);
	return static_cast<uint32_t>(flow.y());
}
CIV3_ADAPTER(surface_end_text_measure, civ3::engine::surface_end_text_measure);

// begin_flow(text, x, y, width): the drawing started at (x, y), the text
// appended.
uint32_t civ3::engine::surface_begin_text_flow(rc::Cpu& c, Surface surface, gaddr<const char> input_text, int32_t input_x, int32_t input_y, int32_t input_width) {
	const TextFlow flow = text_flow_state(c);
	surface.pending_indent() = surface.indent();
	surface.lines() = 0;
	flow.x() = input_x;
	flow.used() = 0;
	flow.y() = input_y;
	flow.width() = input_width;
	surface.tag() = 0;
	civ3::bytes_of(text_flow_buffer(c)).at<uint8_t>(0) = 0;
	return civ3::direct<surface_append_text_flow>(c, surface, input_text);
}
CIV3_ADAPTER(surface_begin_text_flow, civ3::engine::surface_begin_text_flow);

// append_flow(text): the text added to the line being built (after a space
// where it has some), each full line drawn as it fills; the y so far, or 0
// without a flow.
uint32_t civ3::engine::surface_append_text_flow(rc::Cpu& c, Surface surface, gaddr<const char> input_text) {
	const TextFlow flow = text_flow_state(c);
	const Bytes buffer = civ3::bytes_of(text_flow_buffer(c));
	gaddr<const char> text = input_text;
	if (!flow.width()) return 0;
	if (!text || !Bytes(c, text).at<uint8_t>(0)) return static_cast<uint32_t>(flow.y());
	const Local<int32_t> available = Frame(c).local<int32_t>(4);
	for (;;) {
		if (buffer.at<uint8_t>(0)) {
			(buffer + length(c, buffer.ptr())).copy_forward(c, Bytes(c, ::civ3::source_literals::str_space.ptr()), 2);
			flow.used() += static_cast<int32_t>(
				civ3::direct_at<surface_text_width>(c, 4, surface, ::civ3::source_literals::str_space.ptr()));
		}
		gaddr<const char> next = text;
		if (flow.used() < flow.width()) {
			available.set(flow.width() - flow.used());
			next = civ3::direct_at<surface_wrap_text>(c, 4, surface, text, available.ptr(), length(c, text));
		}
		if (!next) {
			(buffer + length(c, buffer.ptr())).copy_forward(c, Bytes(c, text), length(c, text) + 1);
			break;
		}
		const Bytes end = buffer + length(c, buffer.ptr());
		end.copy_forward(c, Bytes(c, text), next - text);
		end.at<uint8_t>(next - text) = 0;
		civ3::direct_at<surface_draw_text>(c, 4, surface, buffer.ptr<const char>(), flow.x(), flow.y(), length(c, buffer.ptr()));
		buffer.at<uint8_t>(0) = 0;
		flow.used() = 0;
		surface.lines() += 1;
		flow.y() += static_cast<int32_t>(civ3::direct_at<surface_line_height>(c, 4, surface));
		if (surface.pending_indent()) {
			flow.width() -= surface.pending_indent();
			flow.x() += surface.pending_indent();
			surface.pending_indent() = 0;
		}
		text = next;
	}
	return static_cast<uint32_t>(flow.y());
}
CIV3_ADAPTER(surface_append_text_flow, civ3::engine::surface_append_text_flow);

// end_flow(): the last line drawn where it has text; the y after it.
uint32_t civ3::engine::surface_end_text_flow(rc::Cpu& c, const civ3::Surface surface) {
	const TextFlow flow = text_flow_state(c);
	const Bytes buffer = civ3::bytes_of(text_flow_buffer(c));
	if (buffer.at<uint8_t>(0)) {
		civ3::direct<surface_draw_text>(c, surface, buffer.ptr<const char>(), flow.x(), flow.y(), length(c, buffer.ptr()));
		flow.y() += static_cast<int32_t>(civ3::direct<surface_line_height>(c, surface));
		surface.lines() += 1;
	}
	buffer.at<uint8_t>(0) = 0;
	flow.width() = 0;
	reset_styles(surface);
	return static_cast<uint32_t>(flow.y());
}
CIV3_ADAPTER(surface_end_text_flow, civ3::engine::surface_end_text_flow);

// draw_paragraphs(list, x, y, width, flags): the paragraphs of a name list
// (each item's name its text, its unknown_8 its kind), from its first or,
// with flags bit 1, from its cursor, flowed from (x, y) in the width until
// the y passes the surface's height; the y after them. A paragraph of kind 0
// goes on the line before; one of another kind ends the flow and starts
// another: kind 3 a line lower, kind 2 after its own text centred, the
// others with its own text. The surface's paragraph hook, where it has one,
// is called with each node's id and kind first.
uint32_t civ3::engine::surface_draw_paragraphs(rc::Cpu& c, Surface surface, NameList list, uint32_t input_x, int32_t input_y, uint32_t input_width, uint32_t input_flags) {
	const uint32_t x = input_x, width = input_width, flags = input_flags;
	if (!list || !list.count()) return static_cast<uint32_t>(input_y);
	if (!(flags & 2) && list.count() - 1 >= 0) {
		list.index() = 0;
		list.cursor() = list.first();
	}
	const auto node = [&] { return civ3::NameNode(c, list.cursor()); };
	const auto kind_now = [&]() -> uint32_t { return list.first() ? node().item()->unknown_8() : 0; };
	const auto text_now = [&]() -> gaddr<const char> { return list.first() ? node().item()->name().get().as<const char>() : nullptr; };
	const auto notify = [&](uint32_t kind) {
		if (const Code<void(int32_t, uint32_t)> hook(surface.paragraph_hook()); hook)
			hook(c, list.first() ? node().id().get() : 0, kind);
	};
	// A flow started for a paragraph of `kind`; y as it starts.
	int32_t y = input_y;
	const auto begin = [&](uint32_t kind) {
		gaddr<const char> text = nullptr;
		if (kind == 3) {
			y += static_cast<int32_t>(civ3::direct<surface_line_height>(c, surface));
		} else if (kind == 2) {
			y = static_cast<int32_t>(civ3::direct<surface_draw_text_fit>(c, surface, text_now(), x, y, width));
		} else {
			text = text_now();
		}
		civ3::direct<surface_begin_text_flow>(c, surface, text, x, y, width);
	};
	const uint32_t first_kind = kind_now();
	notify(first_kind);
	begin(first_kind);
	while (list.index() < list.count() - 1) {
		const ::civ3::JglSurface jgl = *surface.jgl_surface();
		const int32_t height = jgl ? static_cast<int32_t>(jgl.height(c)) : 0;
		if (y > height) break;
		civ3::direct<civ3::ui::name_list_next>(c, list);
		const uint32_t kind = kind_now();
		if (list.first() && kind) {
			const int32_t ended = static_cast<int32_t>(civ3::direct<civ3::engine::surface_end_text_flow>(c,
				surface));
			notify(kind);
			if (ended >= y) y = ended;
			begin(kind);
		} else {
			notify(kind);
			civ3::direct<surface_append_text_flow>(c, surface, text_now());
		}
	}
	const int32_t ended = static_cast<int32_t>(civ3::direct<civ3::engine::surface_end_text_flow>(c,
		surface));
	return static_cast<uint32_t>(ended >= y ? ended : y);
}
CIV3_ADAPTER(surface_draw_paragraphs, civ3::engine::surface_draw_paragraphs);

// add_dropdown_spot(id, detail, x, y, width, height): a drop-down's area
// added to the surface's hit regions, without a tooltip; past the 20th since
// the surface's spots were reset, a warning box instead, its result returned.
// The count goes up either way.
uint32_t civ3::engine::surface_add_dropdown_spot(rc::Cpu& c, Surface surface, int32_t input_id, int32_t input_detail, int32_t input_x, int32_t input_y, int32_t input_width, int32_t input_height) {
	surface.dropdown_count() += 1;
	if (static_cast<int32_t>(surface.dropdown_count()) > 20)
		return platform::dialog::message(c, 0, civ3::to_platform(::source_literals::str_dropdown_limit.ptr()), civ3::to_platform(::civ3::source_literals::str_warning.ptr()), 0);
	return static_cast<uint32_t>(civ3::direct<civ3::ui::region_map_add>(
		c, surface.dropdown_spots(), static_cast<int32_t>(static_cast<uint32_t>(input_id)),
		static_cast<int32_t>(static_cast<uint32_t>(input_detail)), input_x, input_y, input_width,
		static_cast<int32_t>(static_cast<uint32_t>(input_height)), civ3::gaddr<const char>(nullptr)));
}
CIV3_ADAPTER(surface_add_dropdown_spot, civ3::engine::surface_add_dropdown_spot);
