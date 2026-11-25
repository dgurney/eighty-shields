// The city screen's controls' draws and slots (civ3/include/civ3/ui/city_form.h):
// a row of one of its lists, which tells a row's value (the list's own,
// TaggedListBox::values) to the surface's draw style; the production
// button's draw; and a list's right press, which opens the Civilopedia's
// entry of a row's order.

#include "civ3/engine/native/window_focus.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/ui/native/button_input.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/guest/code.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/main_screen.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/net/multiplayer.h"
#include "civ3/guest/frame.h"
#include "civ3/game/scenario.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/guest/override.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/regions.h"

#include <cstring>

CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_set_style_braces);
CIV3_HAND_WRITTEN(surface_set_style_brackets);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_clip);
CIV3_HAND_WRITTEN(surface_draw_frame_rect);
CIV3_HAND_WRITTEN(surface_draw_wrapped_text);
CIV3_HAND_WRITTEN(surface_draw_text_left_in_rect);
CIV3_HAND_WRITTEN(surface_draw_text_right_in_rect);
CIV3_HAND_WRITTEN(form_fill_area);
CIV3_HAND_WRITTEN(button_draw);
CIV3_HAND_WRITTEN(surface_draw_text_fit_rect_with_font);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(game_has_debug_bit);

namespace {

CIV3_GLOBAL(drawing_list, list_box_drawing, civ3::gaddr<civ3::TaggedListBox>);
CIV3_GLOBAL(drawing_list_row, list_box_shown_row, int32_t);

using civ3::Form;
using civ3::ListBox;
using civ3::ListBoxBase;
using civ3::NameList;
using civ3::UiRect;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }
// The guest's wrapping arithmetic, for the sizes the lists' owners set,
// which nothing bounds.
int32_t add(int32_t a, int32_t b) { return s32(u32(a) + u32(b)); }
int32_t sub(int32_t a, int32_t b) { return s32(u32(a) - u32(b)); }
int32_t mul(int32_t a, int32_t b) { return s32(u32(a) * u32(b)); }

int32_t quotient(rc::Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}
int32_t remainder(rc::Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a % b;
}

// The row's rectangle and the frame's, where the original's frame has
// them, 0x20 and 0x10 bytes below the entry esp; every call is made from
// below them.
constexpr uint32_t row_rect_depth = 0x20, frame_rect_depth = 0x10, depth = 0x38;

uint32_t surface_of(ListBox b) { return b.window().surface().addr; }

// The text styles from the part's, but for their text colours, which
// `color` replaces where it is given.
void set_styles(rc::Cpu& c, ListBoxBase p, uint32_t surface, const int32_t* color = nullptr) {
	const auto style = [&]<auto Fn>(uint32_t k) {
		const int32_t text = color ? *color : p.text_colors()[k].get();
		civ3::direct_at<Fn>(c, depth, civ3::Surface(c, surface), u32(text), u32(p.shadow_colors()[k]),
		              u32(p.shadow_dx()[k]), u32(p.shadow_dy()[k]));
	};
	style.operator()<civ3::engine::surface_set_style0>(0);
	style.operator()<civ3::engine::surface_set_style_braces>(1);
	style.operator()<civ3::engine::surface_set_style_brackets>(2);
}

void set_clip(rc::Cpu& c, uint32_t surface, UiRect rect) {
	civ3::direct_at<civ3::engine::surface_set_clip>(c, depth, civ3::Surface(c, surface), civ3::Clip(c, rect.addr));
}

// The rows' cursor on row `at` (from the last for a negative one), as the
// original's inlined seek: false where the list is too short.
bool seek(NameList rows, int32_t at) {
	const int32_t count = rows.count();
	if (at > count - 1) return false;
	rows.cursor() = rows.first().get();
	if (at < 0) {
		if (-at > count) return false;
		for (int32_t k = -at; k > 0; --k) rows.cursor() = rows.at_cursor().prev().get();
		rows.index() = count + at;
	} else {
		for (int32_t k = at; k > 0; --k) rows.cursor() = rows.at_cursor().next().get();
		rows.index() = at;
	}
	return true;
}

// The cursor's row's text, none for a list without rows.
uint32_t cursor_name(NameList rows) { return rows.first() ? rows.current().name().get() : 0; }

// The cursor's row's text in `rect`: wrapped where it takes more than a
// line, else on one line at the left; what follows a '|' at the right, the
// '|' cut for the while.
void draw_text(rc::Cpu& c, ListBox b, UiRect rect) {
	const NameList rows = b.base().rows();
	const uint32_t surface = surface_of(b);
	const auto text = [&]() {
		if (!rows.first()) return;
		if (s32(rows.current().tag()) > 1) {
			civ3::direct_at<civ3::engine::surface_draw_wrapped_text>(c, depth, civ3::Surface(c, surface),
				cursor_name(rows), civ3::Clip(c, rect.addr), 0, 0);
		} else if (const uint32_t name = cursor_name(rows)) {
			civ3::direct_at<civ3::engine::surface_draw_text_left_in_rect>(c, depth, civ3::Surface(c, surface), name,
				civ3::Clip(c, rect.addr), civ3::Bytes(c, name).str().size());
		}
	};
	const uint32_t name = cursor_name(rows);
	const civ3::Bytes label(c, name);
	const size_t bar = name ? label.str().find('|') : std::string_view::npos;
	if (bar == std::string_view::npos) {
		text();
		return;
	}
	const auto separator = label.at<uint8_t>(static_cast<uint32_t>(bar));
	separator.set(0);
	text();
	separator.set('|');
	const auto after = label + static_cast<uint32_t>(bar + 1);
	civ3::direct_at<civ3::engine::surface_draw_text_right_in_rect>(c, depth, civ3::Surface(c, surface), after.ptr<const char>(),
		civ3::Clip(c, rect.addr), static_cast<int32_t>(after.str().size()));
}

} // namespace

// A row of one of the screen's lists (0x004238e0, the slot 0 of each list's
// own vtable), `this` the list; nothing for a negative row or one past the
// last. Its rectangle: in a list of one column below the rows shown above
// it, a row's height each (not their lines, as the list box's own draw
// counts them); in one of columns at its place in its column. It is chosen
// where it is marked (a list of marks) or selected. The surface's draw
// style is the row's value. The part's frame lines; the row callback, but
// for a row past the part's height, which ends the draw; the list's hook
// of the whole row; a chosen row of a focused window filled with the
// list's colour; the text inside the frame and past the indent, and the
// chosen row's frame lines.
uint32_t civ3::ui::city_list_draw_row(rc::Cpu& c, TaggedListBox list, int32_t row) {
	static constexpr const char* fn = "city_list_draw_row";
	const ListBox b = list.box();
	const ListBoxBase p = b.base();
	const Form form = b.window();
	const NameList rows = p.rows();
	const uint32_t surface = surface_of(b);
	if (row < 0) return 0;
	const UiRect rect = Frame(c).local<UiRect>(row_rect_depth);
	const int32_t pad = p.top_margin(), margin = p.margin();
	rect.left() = margin;
	rect.top() = pad;
	rect.right() = sub(p.column_width(), margin);
	rect.bottom() = add(pad, p.row_height());
	if (p.column_count() == 1) {
		seek(rows, b.top() - 1);
		const int32_t above = sub(row, b.top()) > 0 ? sub(row, b.top()) : 0;
		const int32_t down = mul(add(p.row_height(), p.gap()), above);
		rect.top() = add(rect.top(), down);
		rect.bottom() = add(rect.bottom(), down);
	} else {
		const int32_t at = sub(row, b.top());
		const int32_t across = mul(add(p.column_width(), p.gap()), quotient(c, at, p.column_rows(), fn));
		rect.right() = add(rect.right(), across);
		rect.left() = add(margin, across);
		const int32_t down = mul(add(p.row_height(), p.gap()), remainder(c, at, p.column_rows(), fn));
		rect.top() = add(down, pad);
		rect.bottom() = add(rect.bottom(), down);
	}
	if (row >= rows.count()) return 0;
	bool chosen;
	if (!b.unknown_0c()) {
		chosen = p.selected() == row;
	} else {
		seek(rows, row);
		chosen = civ3::NameItem(c, rows.first() ? rows.current().addr : 0).unknown_8() != 0;
	}
	set_clip(c, surface, rect);
	set_styles(c, p, surface);
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, civ3::Surface(c, surface),
		civ3::DrawingFont(c, p.fonts()[0]), civ3::DrawingFont(c, p.fonts()[1]), civ3::DrawingFont(c, p.fonts()[2]),
		civ3::DrawingFont(c, 0));
	form.surface().draw_style() = Bytes(c, list.values()).at<uint32_t>(u32(row) * sizeof(uint32_t)).get();
	if (!chosen) {
		set_styles(c, p, surface);
	} else {
		set_clip(c, surface, rect);
		const int32_t color = b.unknown_18() != -1 ? b.unknown_18() : s32(p.background());
		set_styles(c, p, surface, &color);
	}
	const int32_t id = civ3::direct_at<civ3::ui::list_box_id_at>(c, depth, p, row);
	const UiRect frame = Frame(c).local<UiRect>(frame_rect_depth);
	if (const uint32_t jgl = form.surface().jgl_surface())
		civ3::engine::WindowSurface(c, jgl).get_bounds_at(c, depth, frame);
	for (int32_t k = 0; k < p.unknown_b8(); ++k) {
		civ3::direct_at<civ3::engine::surface_draw_frame_rect>(c, depth, civ3::Surface(c, surface), civ3::Clip(c, frame.addr),
			p.frame_colors()[0], p.frame_colors()[1]);
		frame.left() = frame.left() + 1;
		frame.top() = frame.top() + 1;
		frame.right() = frame.right() - 1;
		frame.bottom() = frame.bottom() - 1;
	}
	seek(rows, row);
	if (const Code<void(Form, int32_t, int32_t, int32_t, int32_t, int32_t)> draw(b.row_draw().get()); draw) {
		if (rect.bottom() > p.height()) return 0;
		drawing_list(c) = list;
		const int32_t shown = drawing_list_row(c);
		draw.at(c, depth, form, id, add(b.top(), shown), rect.left(), rect.top(), sub(rect.bottom(), rect.top()));
	}
	if (const Code<uint32_t(Form, int32_t, int32_t, UiRect, gaddr<const char>)> whole(b.draw_entire_row().get()); whole) {
		const gaddr<const char> name(cursor_name(rows));
		const int32_t at = civ3::direct_at<civ3::ui::list_box_id_at>(c, depth, p, row);
		if (whole.at(c, depth, form, at, row, rect, name)) return 0;
	}
	if (chosen && direct_at<engine::window_is_focused>(c, depth, form.window())) {
		set_clip(c, surface, rect);
		if (b.row_color() != u32(-1)) civ3::direct_at<civ3::engine::form_fill_area>(c, depth,
			civ3::Form(c, form.addr), civ3::UiRect(c, rect.addr), b.row_color());
	}
	// The text inside the chosen row's frame and after the indent.
	const int32_t inset = add(b.unknown_40(), 1);
	rect.right() = sub(rect.right(), inset);
	rect.left() = add(rect.left(), add(p.text_indent(), inset));
	set_clip(c, surface, rect);
	draw_text(c, b, rect);
	rect.left() = sub(sub(rect.left(), inset), p.text_indent());
	rect.right() = add(rect.right(), inset);
	set_clip(c, surface, rect);
	if (!chosen) return 0;
	for (int32_t k = 0; k < b.unknown_40(); ++k) {
		civ3::direct_at<civ3::engine::surface_draw_frame_rect>(c, depth, civ3::Surface(c, surface), civ3::Clip(c, rect.addr),
			u32(b.unknown_38()), u32(b.unknown_3c()));
		rect.left() = rect.left() + 1;
		rect.right() = rect.right() - 1;
		rect.top() = rect.top() + 1;
		rect.bottom() = rect.bottom() - 1;
	}
	return 0;
}

// The production button's draw (its window's paint), `this` the button,
// while the screen shows a city: the button's own, then the production's
// picture, and its two lines (what the city builds and its turns) in the
// box below it, lower for an improvement's taller picture.
uint32_t civ3::ui::city_production_button_draw(rc::Cpu& c, Button self) {
	// The box and the lines, locals whose addresses the original passes on.
	constexpr uint32_t frame = 0x218;
	const Frame locals(c);
	const UiRect box = locals.local<UiRect>(0x210);
	const CityProductionText lines = locals.local<CityProductionText>(0x200);
	const CityForm screen = the_city_form(c);
	box.left() = 0;
	box.top() = 0;
	box.right() = 0;
	box.bottom() = 0;
	if (!screen.city()) return 0;
	civ3::direct_at<civ3::ui::button_draw>(c, frame, civ3::Button(c, self.addr));
	civ3::direct_at<civ3::ui::city_form_print_production>(c, frame, screen,
	                                                      lines, 0x100u);
	const City city(c, screen.city());
	const int32_t type = city.order().type();
	civ3::direct_at<civ3::ui::city_form_draw_production_art>(c, frame, screen, type,
	                                                         city.order().id().get(), self.addr);
	const civ3::Surface surface = self.control().form().surface();
	const JglSurface image = drawing_surface(c, surface);
	const int32_t height = image ? s32(image.height_at(c, frame)) : 0;
	const int32_t top = height / 2 + (type == civ3::City::improvement ? 8 : 0x10);
	box.top() = top;
	box.bottom() = top + (type == civ3::City::improvement ? 0x22 : 0x1a);
	box.left() = 0xa;
	box.right() = 0x68;
	const uint32_t font = civ3::ui::font_get_at(c, frame, 0xa, 0, 0).addr;
	civ3::direct_at<civ3::engine::surface_draw_text_fit_rect_with_font>(c, frame, civ3::Surface(c, surface.addr),
		civ3::DrawingFont(c, font), lines.addr, civ3::Clip(c, box.addr));
	return 0;
}

// A right press on the production list or the queue (their form's slot
// 0x84, `this` the form before its vtordisp, which the slot's thunk and
// body, one function, take off), for the player's city (or another's outside a network game
// with the debug bits' 4): the row under it found as the list box finds it
// (in a list of one column by the rows' lines), and the Civilopedia opened
// on its order's entry: an improvement's (kind 1), a unit's (2), or that of
// the city's queued order of the row (0, the queue's rows). Nothing for a
// row of a negative id or another kind.
uint32_t civ3::ui::city_list_right_press(rc::Cpu& c, uint32_t form_base, int32_t x, int32_t y) {
	static constexpr const char* fn = "city_list_right_press";
	const civ3::Form form = civ3::Form::of_vtordisp(c, form_base);
	const civ3::TaggedListBox list(c, form.addr - civ3::TaggedListBox::form_at);
	const ListBox b = list.box();
	const ListBoxBase p = b.base();
	const NameList rows = p.rows();
	const civ3::City city(c, the_city_form(c).city());
	if (city.owner() != static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())) {
		if (civ3::direct<civ3::net::is_multiplayer>(c)) return previous_result(c);
		if (!civ3::direct<civ3::game::has_debug_bit>(c, the_game(c), 4)) return previous_result(c);
	}
	if (!rows.count()) return previous_result(c);
	int32_t dy = sub(y, p.top_margin());
	if (dy < 0) return previous_result(c);
	int32_t at;
	if (p.columns() != 1) {
		const int32_t column = quotient(c, sub(x, p.margin()), add(p.column_width(), p.gap()), fn);
		at = add(mul(column, p.column_rows()), quotient(c, dy, add(p.row_height(), p.gap()), fn));
	} else {
		seek(rows, b.top() - 1);
		at = 0;
		for (int32_t left = rows.count(); left > 0 && dy >= 0; --left) {
			rows.advance();
			++at;
			const int32_t lines = rows.cursor() ? s32(rows.current().tag()) : 0;
			dy = sub(dy, mul(add(p.gap(), p.row_height()), lines));
		}
		if (at == 0) return previous_result(c);
		--at;
	}
	if (at >= b.shown()) return previous_result(c);
	const int32_t index = add(b.top(), at);
	if (index >= rows.count()) return previous_result(c);
	seek(rows, index);
	uint32_t kind = 0;
	int32_t id = 0;
	if (rows.first()) {
		id = rows.at_cursor().id();
		if (id < 0) return previous_result(c);
		kind = rows.current().unknown_8();
	}
	const civ3::Ptr<civ3::biq::Building> buildings = civ3::the_scenario(c).buildings();
	const civ3::Ptr<civ3::biq::UnitType> types = civ3::the_scenario(c).unit_types();
	int32_t type = kind == 1 ? civ3::City::improvement : civ3::City::unit;
	if (kind == 0) {
		const civ3::CityOrder order = city.queue()[u32(id)];
		type = order.type();
		id = order.id();
	} else if (kind > 2) {
		return previous_result(c);
	}
	uint32_t key;
	if (type == civ3::City::improvement) key = buildings[u32(id)].civilopedia().addr;
	else if (type == civ3::City::unit) key = types[u32(id)].civilopedia_entry().addr;
	else return previous_result(c);
	civ3::direct<civ3::ui::civilopedia_open>(c, civ3::the_civilopedia(c), key, uint8_t{1});
	return previous_result(c);
}

CIV3_ADAPTER(city_list_draw_row, civ3::ui::city_list_draw_row);
CIV3_ADAPTER(city_production_button_draw, civ3::ui::city_production_button_draw);
CIV3_ADAPTER(city_list_right_press, civ3::ui::city_list_right_press);
