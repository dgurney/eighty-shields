// The engine's inline text styles, links and drop-down markers.
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/drawing_helpers.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/text_layout.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/fonts.h"
#include "civ3/guest/override.h"

#include <cstring>

namespace {
using civ3::Bytes;
using civ3::gaddr;
using civ3::Local;
using civ3::Surface;
namespace engine = civ3::engine;

struct Markup {
	Surface surface;
	civ3::Field<uint32_t> style;
	civ3::Field<uint32_t> dropdown;

	civ3::gaddr<const char> boundary(gaddr<const char> text, gaddr<uint32_t> count) const {
		if (dropdown == 1) return engine::text_scan_dropdown_boundary(text, count);
		if (style == 3) return engine::text_scan_link_boundary(text, count);
		return engine::text_scan_draw_boundary(text, count);
	}

	uint32_t token(gaddr<const char>& at, uint32_t& remaining) {
		const Bytes token(at);
		const uint8_t ch = token.at<uint8_t>(0);
		const bool doubled = token.at<uint8_t>(1) == ch;
		const uint32_t previous = style;
		switch (ch) {
		case '$':
			if (!std::strncmp(reinterpret_cast<const char*>(Bytes(at).contiguous_data()), "$LINK<", 6)) {
				surface.tag() = 1;
				return 3;
			}
			if (!std::strncmp(reinterpret_cast<const char*>(Bytes(at).contiguous_data()), "$DROPDOWN", 9)) {
				dropdown = 1;
				return previous;
			}
			if (!std::strncmp(reinterpret_cast<const char*>(Bytes(at).contiguous_data()), "$DROPLINK", 9)) {
				dropdown = 1;
				return 3;
			}
			break;
		case '=': surface.tag() = 2; return previous;
		case '[': if (!doubled) return 2; break;
		case '{': if (!doubled) return 1; break;
		case ']': case '}': if (!doubled) return 0; break;
		case '~':
			if (dropdown == 1) {
				dropdown = 2;
				return 0;
			}
			break;
		default: return previous;
		}
		if (doubled) {
			at += 1;
			--remaining;
		}
		return previous;
	}

	gaddr<const char> after(civ3::gaddr<const char> at, uint32_t& remaining, uint32_t next_style, uint32_t& arrow_width) {
		if (surface.tag() == 1) {
			at += 5;
			remaining -= 5;
		} else if (dropdown == 1) {
			at += 9;
			remaining -= 9;
		} else if (dropdown == 2) {
			dropdown = 0;
			arrow_width = surface.dropdown_arrow() ? 25 : 30;
		}
		at += 1;
		if (surface.tag() == 2) {
			const char* target = reinterpret_cast<const char*>(Bytes(at).contiguous_data());
			const char* end = std::strchr(target, '>');
			next_style = 0;
			if (end) {
				const gaddr<const char> close = at + static_cast<int32_t>(end - target);
				remaining = static_cast<uint32_t>((at + static_cast<int32_t>(remaining) - 1) - close);
				at = close + 1;
			}
			surface.tag() = 0;
		}
		style = next_style;
		--remaining;
		return at;
	}
};

civ3::DrawingFont font_at(Surface surface, uint32_t style) {
	const civ3::DrawingFont font = *surface.fonts()[style];
	return font ? font : *surface.fonts()[0];
}
} // namespace

uint32_t civ3::engine::surface_text_width(Surface surface, gaddr<const char> input_text) {
	const gaddr<const char> text = input_text;
	if (!text) return 0;
	return surface_text_width_n(surface, text, Bytes(text).str().size());
}
uint32_t civ3::engine::surface_text_width_n(Surface surface, gaddr<const char> input_text, uint32_t input_length) {
	uint32_t input_length_slot_storage = input_length;
	const gaddr<const char> text = input_text;
	uint32_t remaining = input_length;
	if (!surface.fonts()[0]) surface.fonts()[0] = default_font_ptr().get();
	if (!surface.markup()) return civ3::engine::font_text_width_n(*surface.fonts()[0], text, static_cast<int32_t>(remaining));
	Markup markup{surface, surface.measure_style(), surface.measure_dropdown()};
	const gaddr<const char> end = text + Bytes(text).str().size();
	const Local<uint32_t> count = civ3::local_view<uint32_t>(input_length_slot_storage);
	uint32_t total = 0;
	gaddr<const char> at = text;
	for (;;) {
		count.set(remaining);
		civ3::gaddr<const char> delimiter = markup.boundary(at, count.ptr());
		remaining = count;
		if (static_cast<int32_t>(remaining) < 1) {
			total += civ3::engine::font_text_width_n(font_at(surface, markup.style), at, static_cast<int32_t>(delimiter - at));
			// This final-state case always reserves30, including a custom arrow.
			if (markup.dropdown == 2) total += 30;
			markup.dropdown = 0;
			surface.tag() = 0;
			return total;
		}
		const uint32_t next_style = markup.token(delimiter, remaining);
		total += civ3::engine::font_text_width_n(font_at(surface, markup.style), at, static_cast<int32_t>(delimiter - at));
		uint32_t arrow_width = 0;
		at = markup.after(delimiter, remaining, next_style, arrow_width);
		total += arrow_width;
		// A delimiter inside a dropdown label can repeat its nine-byte skip
		// past the terminating NUL. The original then measures unset bytes.
		if (at > end) {
			markup.dropdown = 0;
			surface.tag() = 0;
			return total;
		}
	}
}
civ3::gaddr<const char> civ3::engine::surface_wrap_text(Surface surface, gaddr<const char> input_text, gaddr<int32_t> input_available, uint32_t input_length) {
	uint32_t input_length_slot_storage = input_length;
	const gaddr<const char> first = input_text;
	const gaddr<int32_t> available = input_available;
	uint32_t remaining = input_length;
	if (!available) return 0;
	if (!surface.fonts()[0]) surface.fonts()[0] = default_font_ptr().get();
	if (surface.wrap_dropdown() == 2) surface.wrap_dropdown() = 1;
	if (!surface.markup()) return font_wrap_text(*surface.fonts()[0], first, available, remaining);
	Markup markup{surface, surface.wrap_style(), surface.wrap_dropdown()};
	const gaddr<const char> end = first + Bytes(first).str().size();
	const Local<uint32_t> count = civ3::local_view<uint32_t>(input_length_slot_storage);
	gaddr<const char> at = first;
	for (;;) {
		count.set(remaining);
		civ3::gaddr<const char> delimiter = markup.boundary(at, count.ptr());
		remaining = count;
		const bool last = static_cast<int32_t>(remaining) < 1;
		const uint32_t next_style = last ? static_cast<uint32_t>(markup.style) : markup.token(delimiter, remaining);
		const gaddr<const char> next_line = font_wrap_text(font_at(surface, markup.style), at, available, static_cast<uint32_t>(delimiter - at));
		if (next_line) {
			surface.tag() = 0;
			// The original tests the byte before at first. When next_line==at
			// both branches return at, so that byte need not be read.
			if (next_line == at || Bytes(next_line - 1).at<uint8_t>(0) == ' ') return next_line;
			return find_character_back(first, next_line, ' ');
		}
		if (last) {
			surface.tag() = 0;
			markup.dropdown = 0;
			return 0;
		}
		uint32_t arrow_width = 0;
		at = markup.after(delimiter, remaining, next_style, arrow_width);
		if (at > end) {
			surface.tag() = 0;
			markup.dropdown = 0;
			return 0;
		}
		// Wrapping does not reserve the arrow width that measuring adds.
	}
}
uint32_t civ3::engine::surface_wrap(Surface surface, gaddr<const char> input_text, int32_t input_width, gaddr<gaddr<const char>> input_lines, gaddr<uint32_t> input_count_out) {
	int32_t input_width_slot_storage = input_width;
	gaddr<const char> text = input_text;
	int32_t width = static_cast<uint32_t>(input_width);
	const gaddr<gaddr<const char>> lines = input_lines;
	const gaddr<uint32_t> count_out = input_count_out;
	if (!text) return 0;
	surface.lines() = 0;
	surface.pending_indent() = surface.indent();
	text_flow_used() = 0;
	uint32_t written = 0, height = 0;
	const Local<int32_t> available = civ3::local_view<int32_t>(input_width_slot_storage);
	for (;;) {
		if (lines) {
			elements(lines)[written].set(text);
			++written;
		}
		available.set(width);
		const uint32_t count = static_cast<uint32_t>(Bytes(text).str().size());
		text = surface_wrap_text(surface, text, available.ptr(), count);
		text_flow_used() = 0;
		height += surface_line_height(surface);
		surface.lines() += 1;
		if (surface.pending_indent()) {
			width = static_cast<int32_t>(static_cast<uint32_t>(width) - static_cast<uint32_t>(surface.pending_indent()));
			surface.pending_indent() = 0;
		}
		if (!text) break;
	}
	// The count is advanced only when the caller supplies the line array.
	if (count_out) deref(count_out).set(written);
	return height;
}
