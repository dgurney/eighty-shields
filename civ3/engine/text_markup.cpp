// The engine's inline text styles, links and drop-down markers.
#include "civ3/engine/drawing.h"
#include "civ3/guest/override.h"

#include <cstring>

CIV3_HAND_WRITTEN(text_scan_draw_boundary);
CIV3_HAND_WRITTEN(text_scan_link_boundary);
CIV3_HAND_WRITTEN(text_scan_dropdown_boundary);
CIV3_HAND_WRITTEN(font_text_width_n);
CIV3_HAND_WRITTEN(surface_text_width_n);
CIV3_HAND_WRITTEN(font_wrap_text);
CIV3_HAND_WRITTEN(find_character_back);
CIV3_HAND_WRITTEN(surface_wrap_text);
CIV3_HAND_WRITTEN(surface_line_height);

namespace {
using civ3::Surface;
using civ3::call_method;

struct Markup {
	Surface surface;
	civ3::Field<uint32_t> style;
	civ3::Field<uint32_t> dropdown;

	uint32_t boundary(rc::Cpu& c, uint32_t text, uint32_t count_at) const {
		const rc::HostFn scan = dropdown == 1 ? civ3_text_scan_dropdown_boundary :
			style == 3 ? civ3_text_scan_link_boundary : civ3_text_scan_draw_boundary;
		return civ3::call(c, scan, {text, count_at});
	}

	uint32_t token(rc::Cpu& c, uint32_t& at, uint32_t& remaining) {
		const uint8_t ch = rc::rd8(c.mem, at);
		const bool doubled = rc::rd8(c.mem, at + 1) == ch;
		const uint32_t previous = style;
		switch (ch) {
		case '$':
			if (!std::strncmp(reinterpret_cast<const char*>(c.mem + at), "$LINK<", 6)) {
				surface.tag() = 1;
				return 3;
			}
			if (!std::strncmp(reinterpret_cast<const char*>(c.mem + at), "$DROPDOWN", 9)) {
				dropdown = 1;
				return previous;
			}
			if (!std::strncmp(reinterpret_cast<const char*>(c.mem + at), "$DROPLINK", 9)) {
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
			++at;
			--remaining;
		}
		return previous;
	}

	uint32_t after(rc::Cpu& c, uint32_t at, uint32_t& remaining, uint32_t next_style,
	               uint32_t& arrow_width) {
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
		++at;
		if (surface.tag() == 2) {
			const char* end = std::strchr(reinterpret_cast<const char*>(c.mem + at), '>');
			next_style = 0;
			if (end) {
				const uint32_t close = static_cast<uint32_t>(reinterpret_cast<const uint8_t*>(end) - c.mem);
				remaining = at + remaining - 1 - close;
				at = close + 1;
			}
			surface.tag() = 0;
		}
		style = next_style;
		--remaining;
		return at;
	}
};

uint32_t font_at(Surface surface, uint32_t style) {
	const uint32_t font = surface.fonts()[style];
	return font ? font : static_cast<uint32_t>(surface.fonts()[0]);
}
} // namespace

CIV3_THISCALL(surface_text_width, 1) {
	const uint32_t text = A(0);
	if (!text) return 0;
	return call_method(c, civ3_surface_text_width_n, c.ecx,
		{text, static_cast<uint32_t>(std::strlen(reinterpret_cast<const char*>(c.mem + text)))});
}

CIV3_THISCALL(surface_text_width_n, 2) {
	const Surface surface(c, c.ecx);
	const uint32_t text = A(0);
	uint32_t remaining = A(1);
	if (!surface.fonts()[0]) surface.fonts()[0] = rc::rd32(c.mem, civ3::globals::default_font);
	if (!surface.markup()) return call_method(c, civ3_font_text_width_n, surface.fonts()[0], {text, remaining});
	Markup markup{surface, surface.measure_style(), surface.measure_dropdown()};
	const uint32_t end = text + std::strlen(reinterpret_cast<const char*>(c.mem + text));
	const uint32_t count_at = c.esp + 8;
	uint32_t total = 0, at = text;
	for (;;) {
		rc::wr32(c.mem, count_at, remaining);
		uint32_t delimiter = markup.boundary(c, at, count_at);
		remaining = rc::rd32(c.mem, count_at);
		if (static_cast<int32_t>(remaining) < 1) {
			total += call_method(c, civ3_font_text_width_n, font_at(surface, markup.style), {at, delimiter - at});
			// This final-state case always reserves30, including a custom arrow.
			if (markup.dropdown == 2) total += 30;
			markup.dropdown = 0;
			surface.tag() = 0;
			return total;
		}
		const uint32_t next_style = markup.token(c, delimiter, remaining);
		total += call_method(c, civ3_font_text_width_n, font_at(surface, markup.style), {at, delimiter - at});
		uint32_t arrow_width = 0;
		at = markup.after(c, delimiter, remaining, next_style, arrow_width);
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

CIV3_THISCALL(surface_wrap_text, 3) {
	const Surface surface(c, c.ecx);
	const uint32_t first = A(0), available = A(1);
	uint32_t remaining = A(2);
	if (!available) return 0;
	if (!surface.fonts()[0]) surface.fonts()[0] = rc::rd32(c.mem, civ3::globals::default_font);
	if (surface.wrap_dropdown() == 2) surface.wrap_dropdown() = 1;
	if (!surface.markup()) return call_method(c, civ3_font_wrap_text, surface.fonts()[0], {first, available, remaining});
	Markup markup{surface, surface.wrap_style(), surface.wrap_dropdown()};
	const uint32_t end = first + std::strlen(reinterpret_cast<const char*>(c.mem + first));
	const uint32_t count_at = c.esp + 12;
	uint32_t at = first;
	for (;;) {
		rc::wr32(c.mem, count_at, remaining);
		uint32_t delimiter = markup.boundary(c, at, count_at);
		remaining = rc::rd32(c.mem, count_at);
		const bool last = static_cast<int32_t>(remaining) < 1;
		const uint32_t next_style = last ? static_cast<uint32_t>(markup.style) : markup.token(c, delimiter, remaining);
		const uint32_t next_line = call_method(c, civ3_font_wrap_text, font_at(surface, markup.style),
			{at, available, delimiter - at});
		if (next_line) {
			surface.tag() = 0;
			// The original tests the byte before at first. When next_line==at
			// both branches return at, so that byte need not be read.
			if (next_line == at || rc::rd8(c.mem, next_line - 1) == ' ') return next_line;
			return civ3::call(c, civ3_find_character_back, {first, next_line, ' '});
		}
		if (last) {
			surface.tag() = 0;
			markup.dropdown = 0;
			return 0;
		}
		uint32_t arrow_width = 0;
		at = markup.after(c, delimiter, remaining, next_style, arrow_width);
		if (at > end) {
			surface.tag() = 0;
			markup.dropdown = 0;
			return 0;
		}
		// Wrapping does not reserve the arrow width that measuring adds.
	}
}

CIV3_THISCALL(surface_wrap, 4) {
	const Surface surface(c, c.ecx);
	uint32_t text = A(0);
	int32_t width = A(1);
	const uint32_t lines = A(2), count_out = A(3);
	if (!text) return 0;
	surface.lines() = 0;
	surface.pending_indent() = surface.indent();
	rc::wr32(c.mem, civ3::globals::text_flow_used, 0);
	uint32_t written = 0, height = 0;
	const uint32_t available = c.esp + 8;
	for (;;) {
		if (lines) {
			rc::wr32(c.mem, lines + 4 * written, text);
			++written;
		}
		rc::wr32(c.mem, available, static_cast<uint32_t>(width));
		const uint32_t count = static_cast<uint32_t>(std::strlen(reinterpret_cast<const char*>(c.mem + text)));
		text = call_method(c, civ3_surface_wrap_text, surface.addr, {text, available, count});
		rc::wr32(c.mem, civ3::globals::text_flow_used, 0);
		height += call_method(c, civ3_surface_line_height, surface.addr);
		surface.lines() += 1;
		if (surface.pending_indent()) {
			width = static_cast<int32_t>(static_cast<uint32_t>(width) - static_cast<uint32_t>(surface.pending_indent()));
			surface.pending_indent() = 0;
		}
		if (!text) break;
	}
	// The count is advanced only when the caller supplies the line array.
	if (count_out) rc::wr32(c.mem, count_out, written);
	return height;
}
