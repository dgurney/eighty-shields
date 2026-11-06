// Wrapped text, text in a rectangle and the incremental paragraph cursor
// (docs/re/engine-drawing.md, "Wrapped text and the paragraph cursor").
//
// A wrap gives surface_wrap_text the width left in a dword that it lowers by
// what it takes; that dword stays in guest memory, a slot below the entry esp
// (where the originals have a local) or the first argument's slot (where they
// reuse it), and the calls that follow go below it.

#include "civ3/engine/drawing.h"
#include "civ3/engine/text_layout.h"
#include "civ3/override.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/regions.h"

#include <cstring>

CIV3_HAND_WRITTEN(surface_wrap_text);
CIV3_HAND_WRITTEN(surface_line_height);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(surface_baseline_height);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_centered);
CIV3_HAND_WRITTEN(surface_draw_text_right);
CIV3_HAND_WRITTEN(surface_draw_text_in_rect);
CIV3_HAND_WRITTEN(surface_append_text_measure);
CIV3_HAND_WRITTEN(surface_append_text_flow);
CIV3_HAND_WRITTEN(surface_draw_text_fit);
CIV3_HAND_WRITTEN(surface_begin_text_flow);
CIV3_HAND_WRITTEN(surface_end_text_flow);
CIV3_HAND_WRITTEN(surface_render_text_run);

namespace {

using civ3::Clip;
using civ3::Surface;
using civ3::TextFlow;
using civ3::method_at;

uint32_t length(const rc::Cpu& c, uint32_t text) {
	return static_cast<uint32_t>(std::strlen(civ3::ptr(c, text)));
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
uint32_t wrapped(rc::Cpu& c, Surface surface, uint32_t text, int32_t x, int32_t y, int32_t width,
                 Alignment alignment, uint32_t available, uint32_t depth, uint32_t lines = 0, uint32_t count_out = 0) {
	rc::wr32(c.mem, civ3::globals::text_wrap_state, 0);
	surface.lines() = 0;
	if (alignment != Alignment::centred) surface.pending_indent() = surface.indent();
	uint32_t written = 0;
	for (;;) {
		if (lines) rc::wr32(c.mem, lines + 4 * written++, text);
		rc::wr32(c.mem, available, static_cast<uint32_t>(width));
		rc::wr32(c.mem, civ3::globals::text_wrap_state, 0);
		const uint32_t next =
			method_at(c, depth, civ3_surface_wrap_text, surface.addr, {text, available, length(c, text)});
		const uint32_t count = next ? next - text : length(c, text);
		const auto ux = static_cast<uint32_t>(x), uy = static_cast<uint32_t>(y);
		switch (alignment) {
		case Alignment::left:
			rc::wr32(c.mem, civ3::globals::last_text_x,
			         method_at(c, depth, civ3_surface_draw_text, surface.addr, {text, ux, uy, count}));
			break;
		case Alignment::centred:
			method_at(c, depth, civ3_surface_draw_text_centered, surface.addr,
			          {text, ux, uy, static_cast<uint32_t>(width), count});
			break;
		case Alignment::right:
			method_at(c, depth, civ3_surface_draw_text_right, surface.addr, {text, ux, uy, count});
			break;
		}
		surface.lines() += 1;
		y += static_cast<int32_t>(method_at(c, depth, civ3_surface_line_height, surface.addr));
		if (alignment != Alignment::centred && surface.pending_indent()) {
			const int32_t indent = surface.pending_indent();
			width -= indent;
			if (alignment == Alignment::left) x += indent;
			surface.pending_indent() = 0;
		}
		if (!next) break;
		text = next;
	}
	if (count_out) rc::wr32(c.mem, count_out, written);
	return static_cast<uint32_t>(y);
}

} // namespace

// draw_text_in(text, x, y, width, height, count): in_rect's, of that area.
CIV3_THISCALL(surface_draw_text_in, 6) {
	const uint32_t text = A(0), x = A(1), y = A(2), width = A(3), height = A(4), count = A(5);
	// The rectangle, where the original's frame has it.
	const Clip rect(c, c.esp - 0x10);
	rect.left() = static_cast<int32_t>(x);
	rect.top() = static_cast<int32_t>(y);
	rect.right() = static_cast<int32_t>(x + width);
	rect.bottom() = static_cast<int32_t>(y + height);
	return method_at(c, 0x14, civ3_surface_draw_text_in_rect, c.ecx, {text, rect.addr, count});
}

// draw_text_in_rect(text, rect, count): the first `count` bytes centred in
// the rectangle, centred by the whole text's width; 0, or 3 without a font.
CIV3_THISCALL(surface_draw_text_in_rect, 3) {
	const Surface surface(c, c.ecx);
	const uint32_t text = A(0), at = A(1);
	if (!text || !at) return 0;
	const uint32_t font = surface.fonts()[0];
	if (!font || !civ3::DrawingFont(c, font).jgl_font()) return 3;
	const int32_t full = static_cast<int32_t>(length(c, text));
	const int32_t count = full < static_cast<int32_t>(A(2)) ? full : static_cast<int32_t>(A(2));
	if (count <= 0) return 0;
	const Clip rect(c, at);
	const int32_t left = rect.left(), top = rect.top(), right = rect.right(), bottom = rect.bottom();
	const int32_t width = static_cast<int32_t>(civ3::call_method(c, civ3_surface_text_width, surface.addr, {text}));
	const int32_t x = left + (right - left - width) / 2;
	const int32_t height = static_cast<int32_t>(civ3::call_method(c, civ3_surface_baseline_height, surface.addr));
	const int32_t y = top + (bottom - top - height) / 2;
	return civ3::call_method(c, civ3_surface_render_text_run, surface.addr,
	                         {text, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(count)});
}

// draw_wrapped_text(text, rect, lines, count_out): left-aligned in the
// rectangle's width from its corner; the y after it, or the top without text.
CIV3_THISCALL(surface_draw_wrapped_text, 4) {
	const Clip rect(c, A(1));
	if (!A(0) || !rect.addr) return static_cast<uint32_t>(rect.top());
	return wrapped(c, Surface(c, c.ecx), A(0), rect.left(), rect.top(), rect.right() - rect.left(), Alignment::left,
	               c.esp - 4, 4, A(2), A(3));
}

// draw_wrapped_at(text, x, y, width): left-aligned; y without text or width.
CIV3_THISCALL(surface_draw_wrapped_at, 4) {
	if (!A(0) || !A(3)) return A(2);
	return wrapped(c, Surface(c, c.ecx), A(0), static_cast<int32_t>(A(1)), static_cast<int32_t>(A(2)),
	               static_cast<int32_t>(A(3)), Alignment::left, c.esp + 4, 0);
}

// draw_text_fit(text, x, y, width): each line centred in the width.
CIV3_THISCALL(surface_draw_text_fit, 4) {
	if (!A(0)) return A(2);
	return wrapped(c, Surface(c, c.ecx), A(0), static_cast<int32_t>(A(1)), static_cast<int32_t>(A(2)),
	               static_cast<int32_t>(A(3)), Alignment::centred, c.esp + 4, 0);
}

// draw_text_fit_in_rect(text, rect): centred in the rectangle's width.
CIV3_THISCALL(surface_draw_text_fit_in_rect, 2) {
	const Clip rect(c, A(1));
	if (!A(0) || !rect.addr) return static_cast<uint32_t>(rect.top());
	return wrapped(c, Surface(c, c.ecx), A(0), rect.left(), rect.top(), rect.right() - rect.left(),
	               Alignment::centred, c.esp - 4, 4);
}

// draw_wrapped_right(text, x, y, width): each line right-aligned at x.
CIV3_THISCALL(surface_draw_wrapped_right, 4) {
	if (!A(0)) return A(2);
	return wrapped(c, Surface(c, c.ecx), A(0), static_cast<int32_t>(A(1)), static_cast<int32_t>(A(2)),
	               static_cast<int32_t>(A(3)), Alignment::right, c.esp + 4, 0);
}

// The paragraph cursor (text_flow, 0x00cab2b4): a measure of how tall
// paragraphs wrapped to a width are, or their drawing, appended a piece at a
// time; its `used` is the wrap's cumulative width (text_wrap_state).

// begin_measure(text, width): the measure started, the text appended.
CIV3_THISCALL(surface_begin_text_measure, 2) {
	const Surface surface(c, c.ecx);
	const TextFlow flow(c, civ3::globals::text_flow);
	surface.lines() = 0;
	surface.pending_indent() = surface.indent();
	surface.tag() = 0;
	flow.y() = 0;
	flow.used() = 0;
	flow.width() = static_cast<int32_t>(A(1));
	return civ3::call_method(c, civ3_surface_append_text_measure, surface.addr, {A(0)});
}

// append_measure(text): the text measured on from where the last ended; the
// height so far, or 0 without a measure. The first font is the default one
// where it has none.
CIV3_THISCALL(surface_append_text_measure, 1) {
	const Surface surface(c, c.ecx);
	const TextFlow flow(c, civ3::globals::text_flow);
	uint32_t text = A(0);
	if (!flow.width()) return 0;
	if (!text) return static_cast<uint32_t>(flow.y());
	if (!surface.fonts()[0]) surface.fonts()[0] = rc::rd32(c.mem, civ3::globals::default_font);
	const uint32_t available = c.esp + 4;
	while (rc::rd8(c.mem, text)) {
		rc::wr32(c.mem, available, static_cast<uint32_t>(flow.width() - flow.used()));
		text = civ3::call_method(c, civ3_surface_wrap_text, surface.addr, {text, available, length(c, text)});
		if (!text) {
			flow.used() += static_cast<int32_t>(
				civ3::call_method(c, civ3_surface_text_width, surface.addr, {civ3::globals::str_space}));
			break;
		}
		surface.lines() += 1;
		const int32_t height = static_cast<int32_t>(civ3::call_method(c, civ3_surface_line_height, surface.addr));
		flow.used() = 0;
		flow.y() += height;
		if (surface.pending_indent()) {
			flow.width() -= surface.pending_indent();
			surface.pending_indent() = 0;
		}
	}
	return static_cast<uint32_t>(flow.y());
}

// end_measure(): a line more for what was left on the last one; the height.
CIV3_THISCALL(surface_end_text_measure, 0) {
	const Surface surface(c, c.ecx);
	const TextFlow flow(c, civ3::globals::text_flow);
	if (flow.used()) {
		flow.y() += static_cast<int32_t>(civ3::call_method(c, civ3_surface_line_height, surface.addr));
		surface.lines() += 1;
	}
	flow.width() = 0;
	reset_styles(surface);
	return static_cast<uint32_t>(flow.y());
}

// begin_flow(text, x, y, width): the drawing started at (x, y), the text
// appended.
CIV3_THISCALL(surface_begin_text_flow, 4) {
	const Surface surface(c, c.ecx);
	const TextFlow flow(c, civ3::globals::text_flow);
	surface.pending_indent() = surface.indent();
	surface.lines() = 0;
	flow.x() = static_cast<int32_t>(A(1));
	flow.used() = 0;
	flow.y() = static_cast<int32_t>(A(2));
	flow.width() = static_cast<int32_t>(A(3));
	surface.tag() = 0;
	rc::wr8(c.mem, civ3::globals::text_flow_buffer, 0);
	return civ3::call_method(c, civ3_surface_append_text_flow, surface.addr, {A(0)});
}

// append_flow(text): the text added to the line being built (after a space
// where it has some), each full line drawn as it fills; the y so far, or 0
// without a flow.
CIV3_THISCALL(surface_append_text_flow, 1) {
	const Surface surface(c, c.ecx);
	const TextFlow flow(c, civ3::globals::text_flow);
	const uint32_t buffer = civ3::globals::text_flow_buffer;
	uint32_t text = A(0);
	if (!flow.width()) return 0;
	if (!text || !rc::rd8(c.mem, text)) return static_cast<uint32_t>(flow.y());
	const uint32_t available = c.esp - 4;
	for (;;) {
		if (rc::rd8(c.mem, buffer)) {
			civ3::copy_forward(c, buffer + length(c, buffer), civ3::globals::str_space, 2);
			flow.used() += static_cast<int32_t>(
				method_at(c, 4, civ3_surface_text_width, surface.addr, {civ3::globals::str_space}));
		}
		uint32_t next = text;
		if (flow.used() < flow.width()) {
			rc::wr32(c.mem, available, static_cast<uint32_t>(flow.width() - flow.used()));
			next = method_at(c, 4, civ3_surface_wrap_text, surface.addr, {text, available, length(c, text)});
		}
		if (!next) {
			civ3::copy_forward(c, buffer + length(c, buffer), text, length(c, text) + 1);
			break;
		}
		const uint32_t end = buffer + length(c, buffer);
		civ3::copy_forward(c, end, text, next - text);
		rc::wr8(c.mem, end + (next - text), 0);
		method_at(c, 4, civ3_surface_draw_text, surface.addr,
		          {buffer, static_cast<uint32_t>(flow.x()), static_cast<uint32_t>(flow.y()), length(c, buffer)});
		rc::wr8(c.mem, buffer, 0);
		flow.used() = 0;
		surface.lines() += 1;
		flow.y() += static_cast<int32_t>(method_at(c, 4, civ3_surface_line_height, surface.addr));
		if (surface.pending_indent()) {
			flow.width() -= surface.pending_indent();
			flow.x() += surface.pending_indent();
			surface.pending_indent() = 0;
		}
		text = next;
	}
	return static_cast<uint32_t>(flow.y());
}

// end_flow(): the last line drawn where it has text; the y after it.
CIV3_THISCALL(surface_end_text_flow, 0) {
	const Surface surface(c, c.ecx);
	const TextFlow flow(c, civ3::globals::text_flow);
	const uint32_t buffer = civ3::globals::text_flow_buffer;
	if (rc::rd8(c.mem, buffer)) {
		civ3::call_method(c, civ3_surface_draw_text, surface.addr,
		                  {buffer, static_cast<uint32_t>(flow.x()), static_cast<uint32_t>(flow.y()), length(c, buffer)});
		flow.y() += static_cast<int32_t>(civ3::call_method(c, civ3_surface_line_height, surface.addr));
		surface.lines() += 1;
	}
	rc::wr8(c.mem, buffer, 0);
	flow.width() = 0;
	reset_styles(surface);
	return static_cast<uint32_t>(flow.y());
}

// draw_paragraphs(list, x, y, width, flags): the paragraphs of a name list
// (each item's name its text, its unknown_8 its kind), from its first or,
// with flags bit 1, from its cursor, flowed from (x, y) in the width until
// the y passes the surface's height; the y after them. A paragraph of kind 0
// goes on the line before; one of another kind ends the flow and starts
// another: kind 3 a line lower, kind 2 after its own text centred, the
// others with its own text. The surface's paragraph hook, where it has one,
// is called with each node's id and kind first.
CIV3_THISCALL(surface_draw_paragraphs, 5) {
	const Surface surface(c, c.ecx);
	const civ3::NameList list(c, A(0));
	const uint32_t x = A(1), width = A(3), flags = A(4);
	if (!list.addr || !list.count()) return A(2);
	if (!(flags & 2) && list.count() - 1 >= 0) {
		list.index() = 0;
		list.cursor() = list.first();
	}
	const auto node = [&] { return civ3::NameNode(c, list.cursor()); };
	const auto kind_now = [&]() -> uint32_t { return list.first() ? node().item()->unknown_8() : 0; };
	const auto text_now = [&]() -> uint32_t { return list.first() ? node().item()->name().get() : 0; };
	const auto notify = [&](uint32_t kind) {
		if (const uint32_t hook = surface.paragraph_hook())
			civ3::call_indirect(c, hook, {list.first() ? static_cast<uint32_t>(node().id()) : 0, kind});
	};
	// A flow started for a paragraph of `kind`; y as it starts.
	int32_t y = static_cast<int32_t>(A(2));
	const auto begin = [&](uint32_t kind) {
		uint32_t text = 0;
		if (kind == 3) {
			y += static_cast<int32_t>(civ3::call_method(c, civ3_surface_line_height, surface.addr));
		} else if (kind == 2) {
			y = static_cast<int32_t>(civ3::call_method(c, civ3_surface_draw_text_fit, surface.addr,
			                                           {text_now(), x, static_cast<uint32_t>(y), width}));
		} else {
			text = text_now();
		}
		civ3::call_method(c, civ3_surface_begin_text_flow, surface.addr, {text, x, static_cast<uint32_t>(y), width});
	};
	const uint32_t first_kind = kind_now();
	notify(first_kind);
	begin(first_kind);
	while (list.index() < list.count() - 1) {
		const uint32_t jgl = surface.jgl_surface();
		const int32_t height = jgl ? static_cast<int32_t>(civ3::call_virtual(c, jgl, 0xdc)) : 0;
		if (y > height) break;
		civ3::direct<civ3::ui::name_list_next>(c, list);
		const uint32_t kind = kind_now();
		if (list.first() && kind) {
			const int32_t ended = static_cast<int32_t>(civ3::call_method(c, civ3_surface_end_text_flow, surface.addr));
			notify(kind);
			if (ended >= y) y = ended;
			begin(kind);
		} else {
			notify(kind);
			civ3::call_method(c, civ3_surface_append_text_flow, surface.addr, {text_now()});
		}
	}
	const int32_t ended = static_cast<int32_t>(civ3::call_method(c, civ3_surface_end_text_flow, surface.addr));
	return static_cast<uint32_t>(ended >= y ? ended : y);
}

// add_dropdown_spot(id, detail, x, y, width, height): a drop-down's area
// added to the surface's hit regions, without a tooltip; past the 20th since
// the surface's spots were reset, a warning box instead, its result returned.
// The count goes up either way.
CIV3_THISCALL(surface_add_dropdown_spot, 6) {
	const Surface surface(c, c.ecx);
	surface.dropdown_count() += 1;
	if (static_cast<int32_t>(surface.dropdown_count()) > 20)
		return civ3::call_import(c, civ3::imports::MessageBoxA,
		                         {0, civ3::globals::str_dropdown_limit, civ3::globals::str_warning, 0});
	return static_cast<uint32_t>(civ3::direct<civ3::ui::region_map_add>(
		c, civ3::RegionMap(c, surface.addr + Surface::dropdown_spots_at), static_cast<int32_t>(A(0)),
		static_cast<int32_t>(A(1)), static_cast<int32_t>(A(2)), static_cast<int32_t>(A(3)), static_cast<int32_t>(A(4)),
		static_cast<int32_t>(A(5)), civ3::gaddr<const char>(0u)));
}
