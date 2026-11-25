// A run of text drawn on the engine's surface: read with the surface's markup
// (styles, links and drop-downs), and the plain pieces between its marks.

#include "civ3/engine/native/text_run.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/code.h"
#include "civ3/ui/native/picker.h"
#include "civ3/engine/source_literals.h"
#include "civ3/engine/native/fonts.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_links_limit, "Maximum hypertext links exceeded!");

} // namespace source_literals
} // namespace

#include "platform/dialog.h"
#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/flc.h"
#include "civ3/guest/override.h"
#include "civ3/ui/regions.h"

#include <algorithm>
#include <cstring>

namespace {

using civ3::DrawingFont;
using civ3::Bytes;
using civ3::gaddr;
using civ3::JglSurface;
using civ3::Surface;

struct TextParameterListLayout {
	gaddr<civ3::Picker> picker;
	uint8_t pad[4];
};
static_assert(sizeof(TextParameterListLayout) == 8);
struct TextParameterList : civ3::View<TextParameterList, TextParameterListLayout> {
	using View::View;
	CIV3_FIELDS(picker)
};

CIV3_GLOBAL(text_parameter_lists, text_param_lists, civ3::embed<TextParameterList>[10]);

// The plain run's frame: its locals and saved registers, 0x12c bytes, with
// the piece of text it draws at a time in the top 0x104 of them, which
// TextOutA reads.
constexpr uint32_t plain_frame = 0x12c, plain_piece = 0x104;
// Tabs move the pen to the next multiple of this many pixels.
constexpr int32_t tab_stop = 30;

// The colour set as the text's: with bit 31 an RGB555 colour, otherwise a
// palette index. The original asks jgl's IsRGB565 (slot 0xb4) for each
// component, which answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
void set_colour(rc::Cpu& c, uint32_t depth, JglSurface jgl, int32_t colour) {
	if (colour >= 0) {
		jgl.set_text_index_at(c, depth, static_cast<uint32_t>(colour));
		return;
	}
	const uint32_t green = colour >> 2 & 0xf8;
	const uint32_t red = colour >> 7 & 0xf8;
	jgl.set_text_rgb_at(c, depth, red, green, static_cast<uint32_t>(colour) << 3 & 0xff);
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
uint32_t civ3::engine::surface_draw_plain_text(rc::Cpu& c, Surface surface, gaddr<const char> input_text,
                                              int32_t x, int32_t y, int32_t count) {
	using DrawHook = Code<uint32_t(gaddr<const char>, int32_t, int32_t, int32_t)>;
	if (const DrawHook hook(surface.draw_text_hook()); hook) {
		if (const uint32_t drawn = hook.at(c, plain_frame, input_text, x, y, count))
			return drawn;
	}
	const JglSurface jgl = drawing_surface(c, surface);
	if (!count || !jgl) return static_cast<uint32_t>(x);
	Bytes text(c, input_text);
	const gaddr<void> copy = civ3::direct<civ3::crt::malloc>(c, static_cast<uint32_t>(count));
	if (copy.addr) {
		const Bytes moved(c, copy);
		moved.copy_forward(c, text, static_cast<uint32_t>(count));
		text = moved;
	}
	// A piece is never longer than the run.
	const uint32_t room = std::max<uint32_t>(plain_piece, (static_cast<uint32_t>(std::max(count, 0)) + 3) & ~3u);
	const uint32_t depth = plain_frame - plain_piece + room;
	const Bytes piece(c, Frame(c).local<uint8_t>(room).ptr());
	const bool sixteen_bits = jgl.format_at(c, depth).bits() == 16;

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
	const DrawingFont selected(c, font());
	jgl.select_font_at(c, depth, selected ? selected.jgl_font().addr : 0);

	const int32_t shadow = surface.shadow_colors()[colour_style];
	if (shadow != -1 && !(sixteen_bits && shadow == 0xff)) {
		set_colour(c, depth, jgl, shadow);
		jgl.text_out_at(c, depth,
		                static_cast<uint32_t>(x) + static_cast<uint32_t>(surface.shadow_dx()[colour_style]),
		                static_cast<uint32_t>(y) + static_cast<uint32_t>(surface.shadow_dy()[colour_style]),
		                text.ptr<const char>(), count);
	}
	set_colour(c, depth, jgl, surface.text_colors()[colour_style]);

	int32_t pen = x;
	int32_t start = 0;
	for (int32_t i = 0; i <= count; ++i) {
		const bool end = i == count;
		if (!end && text.at<uint8_t>(i) != '\t') continue;
		const uint32_t length = static_cast<uint32_t>(i - start);
		piece.copy(text + static_cast<uint32_t>(start), length);
		jgl.text_out_at(c, depth, pen, y, piece.ptr<const char>(), length);
		pen += static_cast<int32_t>(civ3::direct_at<civ3::engine::font_text_width_n>(c, depth,
			DrawingFont(c, font()), piece.addr, static_cast<int32_t>(length)));
		if (!end) pen += tab_stop - pen % tab_stop;
		start = i + 1;
	}
	jgl.deselect_font_at(c, depth);
	if (copy.addr) civ3::direct<civ3::crt::free>(c, copy);
	return static_cast<uint32_t>(x) +
		civ3::direct_at<civ3::engine::font_text_width_n>(c, depth, DrawingFont(c, font()), input_text.addr, count);
}
CIV3_ADAPTER(surface_draw_plain_text, civ3::engine::surface_draw_plain_text);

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
uint32_t civ3::engine::surface_render_text_run(rc::Cpu& c, Surface surface, gaddr<const char> input_text,
                                               int32_t x, int32_t y, int32_t remaining) {
	if (!surface.markup()) return civ3::direct<surface_draw_plain_text>(c, surface, input_text, x, y, remaining);
	const uint32_t text = input_text.addr;
	// The scans lower the count in the original's argument slot.
	const Local<uint32_t> count = Frame(c).arg<uint32_t>(3);
	const auto dropdown_list = [&] {
		return *text_parameter_lists(c)[static_cast<uint32_t>(surface.dropdown().get())].picker();
	};
	const auto draw = [&](uint32_t from, uint32_t to, int32_t at_x) {
		return static_cast<int32_t>(civ3::direct<surface_draw_plain_text>(c, surface, from, at_x, y, to - from));
	};
	// What follows a piece drawn from `from` to `to`: its drop-down spots and
	// arrow, or its link's spot.
	const auto mark = [&](int32_t from, int32_t& to) {
		if (surface.draw_dropdown() && to - from > 0) {
			const uint32_t font = font_or_first(surface, surface.draw_style());
			if (font)
				civ3::direct<surface_add_dropdown_spot>(c, surface, surface.dropdown(), 1, from, y, to - from,
			                                            line_height(DrawingFont(c, font)));
			if (surface.draw_dropdown() != 2) return;
			surface.draw_dropdown() = 0;
			const uint32_t arrow = surface.dropdown_arrow();
			if (!font || !arrow || dropdown_list()) return;
			civ3::direct<sprite_draw>(c, Sprite(c, arrow), surface, to, y, Palette(c, 0));
			const int32_t left = to;
			to = static_cast<int32_t>(static_cast<uint32_t>(to) + static_cast<uint32_t>(civ3::Sprite(c, arrow).width().get()));
			civ3::direct<surface_add_dropdown_spot>(c, surface, surface.dropdown(), 0, left, y, to - left,
			                                            line_height(DrawingFont(c, font)));
		} else if (surface.draw_style() == 3 && static_cast<int32_t>(surface.link_count()) < 0x28) {
			const uint32_t font = font_or_first(surface, 3);
			if (!font) return;
			civ3::direct<civ3::ui::region_map_add>(
				c, surface.link_spots(),
				static_cast<int32_t>(surface.link_count() - 1), 0, from, y, to - from,
				line_height(DrawingFont(c, font)), civ3::gaddr<const char>(0u));
		}
	};

	// Where the original reads past the text's end (below), the run ends
	// there: what follows is not the game's.
	const uint32_t end = text + static_cast<uint32_t>(Bytes(c, text).str().size());
	// `from`: where this pass's piece starts, which is marked, or none.
	const auto ended = [&](const int32_t* from) {
		if (from) mark(*from, x);
		surface.draw_dropdown() = 0;
		surface.tag() = 0;
		return static_cast<uint32_t>(x);
	};

	uint32_t start = text;
	for (;;) {
		const auto scan = [&] {
			if (surface.draw_dropdown() == 1) return civ3::direct<text_scan_dropdown_boundary>(c, start, count.ptr());
			if (surface.draw_style() == 3) return civ3::direct<text_scan_link_boundary>(c, start, count.ptr());
			return civ3::direct<text_scan_draw_boundary>(c, start, count.ptr());
		};
		uint32_t at;
		if (remaining >= 0) {
			count.set(remaining);
			at = scan().addr;
			remaining = static_cast<int32_t>(count.get());
		} else {
			// A skip past the count leaves it negative, and the original's
			// scan then stops only at a mark: past the text's end where it
			// has none left.
			count.set(end - start);
			at = scan().addr;
			if (at == end) {
				count.set(remaining);
				return ended(nullptr);
			}
			remaining -= static_cast<int32_t>(at - start);
			count.set(remaining);
		}
		if (remaining < 1) {
			const int32_t from = x;
			int32_t to = draw(start, at, x);
			mark(from, to);
			return static_cast<uint32_t>(to);
		}

		// The mark: the style after it, and the tag or drop-down it opens.
		const char* mark_text = reinterpret_cast<const char*>(Bytes(c, at).contiguous_data());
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
					platform::dialog::message(c, 0, ::source_literals::str_links_limit.ptr().addr, ::civ3::source_literals::str_warning.ptr().addr, 0);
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
			if (dropdown_list() && surface.delegate_window(c).addr) {
				surface.delegate_window(c);
				const Picker picker = dropdown_list();
				const uint32_t name = civ3::direct<ui::picker_selected_text>(c, picker);
				const int32_t width =
					std::max<int32_t>(static_cast<int32_t>(civ3::direct<surface_text_width>(c, surface, name)) + 30, 200);
				const gaddr<Window> parent = surface.delegate_window(c);
				civ3::direct<ui::picker_create>(c, picker, x, y, width, 0x138, Window(c, parent.addr), 7);
				const DrawingFont none(c, 0);
				civ3::direct<surface_set_font>(c, picker.field().form().surface(),
				                               DrawingFont(c, surface.fonts()[surface.draw_style()]), none, none, none);
				civ3::direct<ui::picker_reset>(c, dropdown_list());
				x = static_cast<int32_t>(static_cast<uint32_t>(x) + civ3::direct<ui::picker_field_width>(c, picker));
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
			surface.dropdown() = static_cast<int8_t>(Bytes(c, at).at<uint8_t>(0)) - '0';
		}
		if (at >= end) return ended(&from);
		start = at + 1;
		if (tag == 2) {
			const Bytes target_text(c, start);
			const char* target_data = reinterpret_cast<const char*>(target_text.contiguous_data());
			if (const char* close = std::strchr(target_data, '>')) {
				const uint32_t end = start + static_cast<uint32_t>(close - target_data);
				const uint32_t links = surface.link_count();
				if (static_cast<int32_t>(links) < 0x28) {
					// The index is the count less one: the arrays' dword before their first is 0x110's.
					const Field<int32_t> target = surface.link_targets()[links - 1];
					const Field<uint32_t> name_at = surface.link_names()[links - 1];
					const uint8_t first = target_text.at<uint8_t>(0);
					if (first >= '0' && first <= '9') {
						target.set(civ3::crt::read_decimal(c, start));
					} else {
						const uint32_t length = end - start;
						target.set(-1);
						const uint32_t name = civ3::direct<civ3::crt::malloc>(c, length + 1).addr;
						name_at.set(name);
						if (name) {
							const Bytes copy(c, name);
							copy.copy_forward(c, target_text, length);
							copy.at<uint8_t>(length) = 0;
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
CIV3_ADAPTER(surface_render_text_run, civ3::engine::surface_render_text_run);
