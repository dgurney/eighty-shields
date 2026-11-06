// A run of text drawn on the engine's surface: read with the surface's markup
// (styles, links and drop-downs), and the plain pieces between its marks
// (docs/re/engine-text.md, "Drawing a run").

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/flc.h"
#include "civ3/override.h"
#include "civ3/ui/regions.h"

#include <algorithm>
#include <cstring>

CIV3_HAND_WRITTEN(font_text_width_n);
CIV3_HAND_WRITTEN(text_scan_draw_boundary);
CIV3_HAND_WRITTEN(text_scan_link_boundary);
CIV3_HAND_WRITTEN(text_scan_dropdown_boundary);
CIV3_HAND_WRITTEN(surface_draw_plain_text);
CIV3_HAND_WRITTEN(surface_add_dropdown_spot);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(picker_selected_text);
CIV3_HAND_WRITTEN(picker_field_width);
CIV3_RECOMPILED(picker_create);
CIV3_RECOMPILED(picker_reset);

namespace {

using civ3::DrawingFont;
using civ3::Surface;
using civ3::call_method;
using civ3::virtual_at;
namespace jgl_surface = civ3::jgl_surface;

// The plain run's frame: its locals and saved registers, 0x12c bytes, with
// the piece of text it draws at a time in the top 0x104 of them, which
// TextOutA reads.
constexpr uint32_t plain_frame = 0x12c, plain_piece = 0x104;
// Tabs move the pen to the next multiple of this many pixels.
constexpr int32_t tab_stop = 30;

// The colour set as the text's: with bit 31 an RGB colour of 16 bits, by
// jgl's pixel format (asked again for each component, as the original
// does), otherwise a palette index.
void set_colour(rc::Cpu& c, uint32_t depth, uint32_t jgl, int32_t colour) {
	if (colour >= 0) {
		virtual_at(c, depth, jgl, jgl_surface::text_index, {static_cast<uint32_t>(colour)});
		return;
	}
	const auto rgb565 = [&] {
		return virtual_at(c, depth, rc::rd32(c.mem, civ3::globals::jgl), civ3::jgl_object::is_rgb565) == 1;
	};
	const uint32_t green = rgb565() ? colour >> 3 & 0xfc : colour >> 2 & 0xf8;
	const uint32_t red = rgb565() ? colour >> 8 & 0xf8 : colour >> 7 & 0xf8;
	virtual_at(c, depth, jgl, jgl_surface::text_rgb, {red, green, static_cast<uint32_t>(colour) << 3 & 0xff});
}

int32_t line_height(DrawingFont font) {
	return font.extra_height() >= 0
		? static_cast<int32_t>(static_cast<uint32_t>(font.baseline_height()) + static_cast<uint32_t>(font.extra_height()))
		: font.line_height().get();
}

// A style's font, or the first style's where it has none; either may be null.
uint32_t font_or_first(Surface surface, uint32_t style) {
	const uint32_t font = surface.fonts()[style];
	return font ? font : static_cast<uint32_t>(surface.fonts()[0]);
}

} // namespace

// draw_plain_text(text, x, y, count): `count` bytes of text drawn from x with
// their top at y, in the style the markup is in (the first style without
// markup); the x after the text, as its width measures it. The surface's
// text hook, where it has one, is asked first, and what it returns other
// than 0 is returned instead.
//
// The style's font and colours stand in for those it lacks: a style without
// a font is drawn with the first's, one with a text colour of -1 with the
// first's colours and shadow. The top is moved down to the baseline (the
// first font's, or the highest of the first three styles' with markup),
// the shadow drawn first at its offset, and then the text a piece at a
// time, each tab moving the pen to the next multiple of 30 pixels. The
// width returned is of the whole text, tabs included.
//
// The original copies the text into the heap and draws the copy; it
// decides its colours with the palette of 0x00caae74, which WinMain sets to
// the static palette at 0x00b42938 once the screen's mode is set, before
// any text is drawn, and which nothing gives a jgl palette: so a palette
// index is always set as one, and an index of 0xff is no shadow where the
// jgl surface has 16 bits. Its pieces go through a local of 0x104 bytes,
// which a longer piece runs past into its return address; this one makes
// room for any.
CIV3_THISCALL(surface_draw_plain_text, 4) {
	const Surface surface(c, c.ecx);
	uint32_t text = A(0);
	const int32_t x = static_cast<int32_t>(A(1));
	int32_t y = static_cast<int32_t>(A(2));
	const int32_t count = static_cast<int32_t>(A(3));
	if (const uint32_t hook = surface.draw_text_hook()) {
		if (const uint32_t drawn = civ3::call_indirect_at(c, plain_frame, hook, {text, A(1), A(2), A(3)}))
			return drawn;
	}
	const uint32_t jgl = surface.jgl_surface();
	if (!count || !jgl) return static_cast<uint32_t>(x);
	const uint32_t original = text;
	const uint32_t copy = civ3::direct<civ3::crt::malloc>(c, static_cast<uint32_t>(count)).addr;
	if (copy) {
		civ3::copy_forward(c, copy, text, static_cast<uint32_t>(count));
		text = copy;
	}
	// A piece is never longer than the run.
	const uint32_t room = std::max<uint32_t>(plain_piece, (static_cast<uint32_t>(std::max(count, 0)) + 3) & ~3u);
	const uint32_t depth = plain_frame - plain_piece + room, piece = c.esp - room;
	const bool sixteen_bits =
		civ3::PixelFormat(c, virtual_at(c, depth, jgl, jgl_surface::format)).bits() == 16;

	uint32_t font_style = 0, colour_style = 0;
	if (!surface.markup()) {
		y += DrawingFont(c, surface.fonts()[0]).baseline_height().get();
	} else {
		const uint32_t style = surface.draw_style();
		if (surface.fonts()[style]) font_style = style;
		if (surface.text_colors()[style] != -1) colour_style = style;
		int32_t baseline = 0;
		for (uint32_t i = 0; i < 3; ++i) {
			if (const uint32_t font = surface.fonts()[i]) baseline = std::max(baseline, DrawingFont(c, font).baseline_height().get());
		}
		y += baseline;
	}
	const auto font = [&] { return static_cast<uint32_t>(surface.fonts()[font_style]); };
	virtual_at(c, depth, jgl, jgl_surface::select_font, {font() ? font() + 4 : 0});

	const int32_t shadow = surface.shadow_colors()[colour_style];
	if (shadow != -1 && !(sixteen_bits && shadow == 0xff)) {
		set_colour(c, depth, jgl, shadow);
		virtual_at(c, depth, jgl, jgl_surface::text_out,
		           {static_cast<uint32_t>(x) + static_cast<uint32_t>(surface.shadow_dx()[colour_style]),
		            static_cast<uint32_t>(y) + static_cast<uint32_t>(surface.shadow_dy()[colour_style]), text,
		            static_cast<uint32_t>(count)});
	}
	set_colour(c, depth, jgl, surface.text_colors()[colour_style]);

	int32_t pen = x;
	int32_t start = 0;
	for (int32_t i = 0; i <= count; ++i) {
		const bool end = i == count;
		if (!end && rc::rd8(c.mem, text + static_cast<uint32_t>(i)) != '\t') continue;
		const uint32_t length = static_cast<uint32_t>(i - start);
		std::memcpy(c.mem + piece, c.mem + text + static_cast<uint32_t>(start), length);
		virtual_at(c, depth, jgl, jgl_surface::text_out, {static_cast<uint32_t>(pen), static_cast<uint32_t>(y), piece, length});
		pen += static_cast<int32_t>(civ3::method_at(c, depth, civ3_font_text_width_n, font(), {piece, length}));
		if (!end) pen += tab_stop - pen % tab_stop;
		start = i + 1;
	}
	virtual_at(c, depth, jgl, jgl_surface::deselect_font);
	if (copy) civ3::direct<civ3::crt::free>(c, civ3::gaddr<void>(copy));
	return static_cast<uint32_t>(x) +
		civ3::method_at(c, depth, civ3_font_text_width_n, font(), {original, static_cast<uint32_t>(count)});
}

// render_text_run(text, x, y, count): `count` bytes of text drawn from x with
// their top at y, read with the surface's markup where it has it (each
// plain piece by draw_plain_text); the x after it.
//
// The marks are those that measuring (surface_text_width_n) reads, and
// drawing keeps what they mark besides: each `$LINK<` counts a link (past
// 0x28, a warning box), whose target after `=` up to `>` is kept as a
// number where it starts with a digit, else as a name copied into the heap,
// and whose text, while the count is below 0x28, is added to the links'
// spots. A drop-down's label is not drawn: at its `~`, with a picker of its
// digit's in the text's lists and a surface that stands for another, the
// picker is made there, with its field as wide as its choice's name and 30
// more (200 at least), the pen moves past its field and the field is added
// to the drop-down spots. Without one the drop-down stays at its end until
// a piece of some width is drawn, that piece is added to the spots, and the
// surface's drop-down arrow, where it has one, is drawn after it and added
// too. The pieces inside a drop-down are added to its spots as well.
//
// A target's index is the link count less one, so a `=` read in a
// `$DROPLINK` with no link counted yet writes the dword before the targets
// (the links' spots' last) and the last target. A drop-down still at its
// end when the run ends stays so, and the next run starts in it.
CIV3_THISCALL(surface_render_text_run, 4) {
	const Surface surface(c, c.ecx);
	const uint32_t text = A(0);
	int32_t x = static_cast<int32_t>(A(1));
	const int32_t y = static_cast<int32_t>(A(2));
	if (!surface.markup()) return call_method(c, civ3_surface_draw_plain_text, surface.addr, {text, A(1), A(2), A(3)});
	// The scans lower the count in the original's argument slot.
	const uint32_t count_at = c.esp + 16;
	int32_t remaining = static_cast<int32_t>(A(3));
	const auto dropdown_list = [&] {
		return rc::rd32(c.mem, civ3::globals::text_param_lists + 8 * static_cast<uint32_t>(surface.dropdown().get()));
	};
	const auto draw = [&](uint32_t from, uint32_t to, int32_t at_x) {
		return static_cast<int32_t>(call_method(c, civ3_surface_draw_plain_text, surface.addr,
		                                        {from, static_cast<uint32_t>(at_x), static_cast<uint32_t>(y), to - from}));
	};
	// What follows a piece drawn from `from` to `to`: its drop-down spots and
	// arrow, or its link's spot.
	const auto mark = [&](int32_t from, int32_t& to) {
		if (surface.draw_dropdown() && to - from > 0) {
			const uint32_t font = font_or_first(surface, surface.draw_style());
			if (font)
				call_method(c, civ3_surface_add_dropdown_spot, surface.addr,
				            {static_cast<uint32_t>(surface.dropdown().get()), 1, static_cast<uint32_t>(from),
				             static_cast<uint32_t>(y), static_cast<uint32_t>(to - from),
				             static_cast<uint32_t>(line_height(DrawingFont(c, font)))});
			if (surface.draw_dropdown() != 2) return;
			surface.draw_dropdown() = 0;
			const uint32_t arrow = surface.dropdown_arrow();
			if (!font || !arrow || dropdown_list()) return;
			call_method(c, civ3_sprite_draw, arrow, {surface.addr, static_cast<uint32_t>(to), static_cast<uint32_t>(y), 0});
			const int32_t left = to;
			to = static_cast<int32_t>(static_cast<uint32_t>(to) + static_cast<uint32_t>(civ3::Sprite(c, arrow).width().get()));
			call_method(c, civ3_surface_add_dropdown_spot, surface.addr,
			            {static_cast<uint32_t>(surface.dropdown().get()), 0, static_cast<uint32_t>(left),
			             static_cast<uint32_t>(y), static_cast<uint32_t>(to - left),
			             static_cast<uint32_t>(line_height(DrawingFont(c, font)))});
		} else if (surface.draw_style() == 3 && static_cast<int32_t>(surface.link_count()) < 0x28) {
			const uint32_t font = font_or_first(surface, 3);
			if (!font) return;
			civ3::direct<civ3::ui::region_map_add>(
				c, civ3::RegionMap(c, surface.addr + Surface::link_spots_at),
				static_cast<int32_t>(surface.link_count() - 1), 0, from, y, to - from,
				line_height(DrawingFont(c, font)), civ3::gaddr<const char>(0u));
		}
	};

	// Where the original reads past the text's end (below), the run ends
	// there: what follows is not the game's.
	const uint32_t end = text + static_cast<uint32_t>(std::strlen(civ3::ptr(c, text)));
	// `from`: where this pass's piece starts, which is marked, or none.
	const auto ended = [&](const int32_t* from) {
		if (from) mark(*from, x);
		surface.draw_dropdown() = 0;
		surface.tag() = 0;
		return static_cast<uint32_t>(x);
	};

	uint32_t start = text;
	for (;;) {
		const rc::HostFn scan = surface.draw_dropdown() == 1 ? civ3_text_scan_dropdown_boundary
			: surface.draw_style() == 3 ? civ3_text_scan_link_boundary : civ3_text_scan_draw_boundary;
		uint32_t at;
		if (remaining >= 0) {
			rc::wr32(c.mem, count_at, static_cast<uint32_t>(remaining));
			at = civ3::call(c, scan, {start, count_at});
			remaining = static_cast<int32_t>(rc::rd32(c.mem, count_at));
		} else {
			// A skip past the count leaves it negative, and the original's
			// scan then stops only at a mark: past the text's end where it
			// has none left.
			rc::wr32(c.mem, count_at, end - start);
			at = civ3::call(c, scan, {start, count_at});
			if (at == end) {
				rc::wr32(c.mem, count_at, static_cast<uint32_t>(remaining));
				return ended(nullptr);
			}
			remaining -= static_cast<int32_t>(at - start);
			rc::wr32(c.mem, count_at, static_cast<uint32_t>(remaining));
		}
		if (remaining < 1) {
			const int32_t from = x;
			int32_t to = draw(start, at, x);
			mark(from, to);
			return static_cast<uint32_t>(to);
		}

		// The mark: the style after it, and the tag or drop-down it opens.
		const char* mark_text = civ3::ptr(c, at);
		const uint8_t ch = static_cast<uint8_t>(*mark_text);
		uint32_t next = surface.draw_style();
		bool literal = false;
		switch (ch) {
		case '=': surface.tag() = 2; break;
		case '$':
			if (!std::strncmp(mark_text, "$LINK<", 6)) {
				surface.link_count() += 1;
				surface.tag() = 1;
				next = 3;
				if (static_cast<int32_t>(surface.link_count()) > 0x28)
					civ3::call_import(c, civ3::imports::MessageBoxA,
					                  {0, civ3::globals::str_links_limit, civ3::globals::str_warning, 0});
			} else if (!std::strncmp(mark_text, "$DROPDOWN", 9)) {
				surface.draw_dropdown() = 1;
			} else if (!std::strncmp(mark_text, "$DROPLINK", 9)) {
				surface.draw_dropdown() = 1;
				next = 3;
			} else {
				literal = true;
			}
			break;
		case '~':
			if (surface.draw_dropdown() == 1) {
				surface.draw_dropdown() = 2;
				next = 0;
			} else {
				literal = true;
			}
			break;
		case '{': case '[':
			if (static_cast<uint8_t>(mark_text[1]) == ch) literal = true;
			else next = ch == '{' ? 1 : 2;
			break;
		case '}': case ']':
			if (static_cast<uint8_t>(mark_text[1]) == ch) literal = true;
			else next = 0;
			break;
		default: break;
		}
		// A doubled mark stands for itself: its first is drawn with the piece.
		if (literal && static_cast<uint8_t>(mark_text[1]) == ch) {
			++at;
			--remaining;
		}

		const int32_t from = x;
		if (surface.draw_dropdown() == 2) {
			if (dropdown_list() && civ3::call_virtual(c, surface.addr, Surface::delegate)) {
				civ3::call_virtual(c, surface.addr, Surface::delegate);
				const uint32_t picker = dropdown_list();
				const uint32_t name = call_method(c, civ3_picker_selected_text, picker);
				const int32_t width =
					std::max<int32_t>(static_cast<int32_t>(call_method(c, civ3_surface_text_width, surface.addr, {name})) + 30, 200);
				const uint32_t parent = civ3::call_virtual(c, surface.addr, Surface::delegate);
				call_method(c, civ3_picker_create, picker,
				            {static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(width), 0x138, parent, 7});
				call_method(c, civ3_surface_set_font, picker + 0x23d0, {surface.fonts()[surface.draw_style()], 0, 0, 0});
				call_method(c, civ3_picker_reset, dropdown_list());
				x = static_cast<int32_t>(static_cast<uint32_t>(x) + call_method(c, civ3_picker_field_width, picker));
			}
		} else {
			x = draw(start, at, x);
		}

		// Past the mark: the rest of `$LINK<` or `$DROPDOWN` and the
		// drop-down's digit (read after each mark while in one), and a
		// link's target, which ends the link.
		const uint32_t tag = surface.tag();
		if (tag == 1) {
			at += 5;
			remaining -= 5;
		} else if (surface.draw_dropdown() == 1) {
			at += 9;
			remaining -= 9;
			// A mark inside a drop-down's label skips nine bytes too, which
			// can pass the text's end.
			if (at > end) return ended(&from);
			surface.dropdown() = static_cast<int8_t>(rc::rd8(c.mem, at)) - '0';
		}
		if (at >= end) return ended(&from);
		start = at + 1;
		if (tag == 2) {
			if (const char* close = std::strchr(civ3::ptr(c, start), '>')) {
				const uint32_t end = civ3::addr(c, close);
				const uint32_t links = surface.link_count();
				if (static_cast<int32_t>(links) < 0x28) {
					// The index is the count less one: the arrays' dword before their first is 0x110's.
					const uint32_t target = surface.addr + 0x110 + 4 * links, name_at = surface.addr + 0x1b0 + 4 * links;
					const uint8_t first = rc::rd8(c.mem, start);
					if (first >= '0' && first <= '9') {
						rc::wr32(c.mem, target, static_cast<uint32_t>(civ3::crt::read_decimal(c, start)));
					} else {
						const uint32_t length = end - start;
						rc::wr32(c.mem, target, static_cast<uint32_t>(-1));
						const uint32_t name = civ3::direct<civ3::crt::malloc>(c, length + 1).addr;
						rc::wr32(c.mem, name_at, name);
						if (name) {
							civ3::copy_forward(c, name, start, length);
							rc::wr8(c.mem, name + length, 0);
						}
					}
				}
				remaining += static_cast<int32_t>(start - end) - 1;
				start = end + 1;
			}
			next = 0;
			surface.tag() = 0;
		}

		mark(from, x);
		--remaining;
		surface.draw_style() = next;
	}
}
