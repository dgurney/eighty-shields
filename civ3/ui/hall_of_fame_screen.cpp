#include "civ3/ui/front_end.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/drawing_helpers.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/native/lines.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/startup.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_helpers.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/engine/native/window_host.h"
#include "civ3/game/audio.h"
#include "civ3/ui/popup.h"
// The Hall of Fame's screen (civ3/include/civ3/game/hall_of_fame.h's
// HallOfFame): its set-up and show, its drawing (the title and check box,
// the civilizations to show, the table of high scores and its heads), its
// mouse, its button and its timer; the table's list of the scores shown,
// made of copies of the scores of the civilizations checked and sorted by
// a column; and a high score's and a list's deleting destructors.
//
// The set-up's text reader and surface, the title's rectangle and the
// comparisons' two texts are where the original's frames have them: their
// addresses go to the callees.

#include "civ3/ui/native/ui_styles.h"
#include "civ3/image_strings.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_hall_of_fame_background, "art\\Advisors\\hall_o_fame_background.pcx");
CIV3_STRING(str_hall_of_fame_win, "HALL_OF_FAME_WIN");

} // namespace source_literals
} // namespace

#include "civ3/game/hall_of_fame.h"

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "platform/cp1252.h"
#include "platform/timer.h"

#include <cstring>


namespace civ3::hall_of_fame {

CIV3_GLOBAL(the_hall_of_fame, hall_of_fame, HallOfFame);
CIV3_GLOBAL(score_lines, opengl_renderer, LineRenderer);

namespace {

using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t length(const Cpu& c, uint32_t s) { return static_cast<uint32_t>(Bytes(c, s).str().size()); }

// The form's size and the places of its background's picture and button.
constexpr int32_t width = 0x400, height = 0x300, button_x = 0x3de, button_y = 0x2da;
// The civilizations' boxes: four to a column of 0x5f from x 0xda, rows of
// 0x10 from y 0x7e.
constexpr int32_t civilizations_x = 0xda, civilizations_column = 0x5f, civilizations_y = 0x7e, civilizations_row = 0x10;
int32_t civilization_x(int32_t k) { return k / 4 * civilizations_column + civilizations_x; }
int32_t civilization_y(int32_t k) { return k % 4 * civilizations_row + civilizations_y; }
// The table: its heads' x (the rank's, then the five columns') and y, and
// its rows' first y and step; ten rows at most.
constexpr int32_t rank_x = 0xc4, heads_y = 0xe1;
constexpr int32_t head_x[HallOfFame::head_count] = {0x101, 0x13e, 0x216, 0x272, 0x2ce};
constexpr int32_t first_row = 0x10a, row_step = 0x24, most_rows = 10, name_width = 0xd8;
// The check box's sprites (check_box_sprites': unchecked, checked) and
// label, and the title's box.
constexpr int32_t check_x = 0x26e, check_y = 0x62, check_label_x = 0x282, check_label_y = 0x67;

// The colours, RGB555's with a solid colour's top bit: the originals ask
// jgl's IsRGB565 (slot 0xb4) before each and compose the 555 values, which
// it answers for every surface (jgl/include/jgl/surface.h, SurfaceFormat);
// the last two heads take color_from_rgb's instead.
constexpr uint32_t black = 0x80000000u, white = 0x80007fffu, hovered_color = 0x80005960u, chosen_color = 0x800001d7u;

// The label `k`'s text.
uint32_t label(const HallOfFame& self, uint32_t k) { return self.labels().addr + k * HallOfFame::label_size; }

// A civilization's (RACE record's) name for the screen, its noun, and for
// the order, its name.
uint32_t civilization(const Cpu& c, int32_t race) {
	return civ3::the_scenario(c).civilizations()[u32(race)].addr;
}
int32_t civilization_count(const Cpu& c) { return civ3::the_scenario(c).civilization_count(); }

// The originals' strcpy into temp_str, and strcat onto it.
void to_temp(Cpu& c, uint32_t src) { Bytes(c, civ3::temp_str(c).addr).strcpy(Bytes(c, src)); }
void append(Cpu& c, uint32_t src) { Bytes(c, civ3::temp_str(c).addr).strcat(Bytes(c, src)); }
uint32_t temp_length(const Cpu& c) { return length(c, civ3::temp_str(c).addr); }

void style(Cpu& c, uint32_t depth, uint32_t surface, uint32_t color) {
	civ3::direct_at<civ3::engine::surface_set_style0>(c, depth, civ3::Surface(c, surface), color, 0xffffffffu, 2, 2);
}
void set_font(Cpu& c, uint32_t depth, uint32_t surface, uint32_t font) {
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, civ3::Surface(c, surface), civ3::DrawingFont(c, font), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
}
uint32_t font(Cpu& c, uint32_t depth, uint32_t size, uint32_t style_bits = 0) {
	return civ3::ui::font_get_at(c, depth, static_cast<int32_t>(size), static_cast<int32_t>(style_bits), 0).addr;
}
// temp_str drawn at (x, y), in the surface's font or in `with`.
void draw_temp(Cpu& c, uint32_t depth, uint32_t surface, int32_t x, int32_t y) {
	civ3::direct_at<civ3::engine::surface_draw_text>(c, depth, civ3::Surface(c, surface), civ3::temp_str(c).addr, u32(x), u32(y), temp_length(c));
}
void draw_temp_with(Cpu& c, uint32_t depth, uint32_t surface, uint32_t with, int32_t x, int32_t y) {
	civ3::direct_at<civ3::engine::surface_draw_text_at>(c, depth, civ3::Surface(c, surface), civ3::DrawingFont(c, with), civ3::temp_str(c).addr, u32(x), u32(y), temp_length(c));
}

void refresh(Cpu& c, uint32_t depth, const HallOfFame& self) { ::civ3::Window(c, self.addr).refresh_at(c, depth); }
// The form closed as its button, its key and its corner close it.
void close(Cpu& c, uint32_t depth, const HallOfFame& self) {
	::civ3::Window(c, self.addr).end_modal_at(c, depth);
	::civ3::Window(c, self.addr).close_at(c, depth);
}

// The nodes of a list from its first, counted with its cursor, which ends
// at none.
int32_t count_nodes(const HighScoreList& list) {
	int32_t n = 0;
	list.cursor().set(list.first().get());
	while (list.cursor()) {
		++n;
		list.cursor().set(list.cursor()->next());
	}
	return n;
}

// The text order of the comparisons: strcmp's, as -1, 0 or 1.
int32_t compare_text(const Cpu& c, uint32_t a, uint32_t b) {
	const int r = Bytes(c, a).str().compare(Bytes(c, b).str());
	return r < 0 ? -1 : r > 0 ? 1 : 0;
}
// The comparisons' order of two numbers: 1 where `a` is the greater, -1
// where it is the less (the originals' setge, after their test of equality).
int32_t sign(int32_t a, int32_t b) { return a == b ? 0 : a >= b ? 1 : -1; }

// The orders of the table's columns, of the scores at the two places of
// qsort's array: by score, the higher first; by the name, the civilization
// (its RACE record's name) or the kind of the end, each as spell_out_umlauts
// makes it into the two texts on the frame, then by score; by difficulty,
// the higher first, then by score; the end's, then a loss before a win,
// then by score. `reverse` gives the other way of each, the two scores'
// places swapped.
enum class Column { score, name, civilization, difficulty, victory };
int32_t order(Cpu& c, Column column, gaddr<uint32_t> a_at, gaddr<uint32_t> b_at) {
	constexpr uint32_t depth = 0x90;
	const uint32_t first = Frame(c).local<uint8_t>(0x48).addr, second = Frame(c).local<uint8_t>(0x90).addr;
	const HighScore a(c, deref(c, a_at).get());
	const auto b = [&] { return HighScore(c, deref(c, b_at).get()); };
	const auto by_text = [&](auto text_of) {
		direct_at<ui::spell_out_umlauts>(c, depth, gaddr<char>(first), gaddr<const char>(text_of(a)));
		direct_at<ui::spell_out_umlauts>(c, depth, gaddr<char>(second), gaddr<const char>(text_of(b())));
		return compare_text(c, first, second);
	};
	switch (column) {
	case Column::score: return sign(b().score(), a.score());
	case Column::difficulty:
		if (const int32_t r = sign(b().difficulty(), a.difficulty())) return r;
		return sign(b().score(), a.score());
	case Column::name:
		if (const int32_t r = by_text([](const HighScore& s) { return s.name().addr; })) return r;
		return sign(b().score(), a.score());
	case Column::civilization:
		if (const int32_t r = by_text([&](const HighScore& s) {
			    return ::civ3::biq::Civilization(c, civilization(c, s.race())).get_name_at(c, depth).addr;
		    }))
			return r;
		return sign(b().score(), a.score());
	case Column::victory:
		if (const int32_t r = by_text([&](const HighScore& s) {
			    return label(the_hall_of_fame(c), HallOfFame::first_victory + u32(s.victory()));
		    }))
			return r;
		if (const int32_t r = sign(a.won(), b().won())) return r;
		return sign(b().score(), a.score());
	}
	return 0;
}

} // namespace

bool hall_set_up(Cpu& c, HallOfFame self) {
	constexpr uint32_t depth = 0x4e0;
	const Frame frame(c);
	const Surface surface = frame.local<Surface>(0x2c4);
	const TextReader reader = frame.local<TextReader>(0x4e0);
	const Scenario scenario = the_scenario(c);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	civ3::direct_at<civ3::engine::text_reader_construct>(c, depth, reader);
	const uint32_t art =
	    direct_at<paths::scenario_resolve>(c, depth, scenario, gaddr<const char>(::source_literals::str_hall_of_fame_background.ptr().addr), true).addr;
	civ3::direct_at<civ3::engine::pcx_read>(c, depth, surface, art, 0, 0, 0x100, 2);
	civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth, civ3::Sprite(c, self.background().addr), surface, 0, 0, u32(width), u32(height), 1, 1);
	const int32_t sw = civ3::the_scenario(c).screen_width(), sh = civ3::the_scenario(c).screen_height();
	civ3::direct_at<civ3::engine::window_create>(c, depth, civ3::Form(c, self.addr), u32((sw - width) / 2), u32((sh - height) / 2), u32(width), u32(height), 0, 0x20, civ3::Window(c, civ3::the_main_screen(c).addr), civ3::Window(c, 0), engine::WindowFrameMetrics(c, 0));
	civ3::direct_at<civ3::engine::window_set_host>(c, depth, civ3::Window(c, self.addr));
	civ3::direct_at<civ3::engine::window_show>(c, depth, civ3::Window(c, self.addr));
	civ3::direct_at<civ3::engine::window_set_host>(c, depth, civ3::Window(c, civ3::the_main_screen(c).addr));
	civ3::direct_at<civ3::engine::window_show>(c, depth, civ3::Window(c, civ3::the_main_screen(c).addr));
	for (uint32_t k = 0; k < HallOfFame::label_count; ++k) deref(c, gaddr<uint8_t>(label(self, k))) = 0;
	civ3::direct_at<civ3::engine::text_reader_init>(c, depth, reader, HallOfFame::label_size);
	const gaddr<const char> labels_file(::civ3::image_strings::labels_file(c).get());
	const uint32_t labels = direct_at<paths::scenario_resolve>(c, depth, scenario, labels_file, true).addr;
	if (civ3::direct_at<civ3::engine::text_reader_open>(c, depth, reader, labels, ::source_literals::str_hall_of_fame_win.ptr().addr) == 0)
		for (uint32_t k = 0; k < HallOfFame::label_count; ++k) {
			const uint32_t line = civ3::direct_at<civ3::engine::text_reader_read_line>(c, depth, reader);
			platform_at<platform::cp1252::copy_bounded>(c, depth, label(self, k), line, HallOfFame::label_size);
		}
	civ3::direct_at<civ3::engine::text_reader_close>(c, depth, reader);
	civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
	self.all_checked() = 0;
	self.cleared() = 0;
	const Button button = self.button();
	const Sprite close_sprite = close_button_sprites(c)[0];
	direct_at<ui::button_create>(c, depth, button, gaddr<const char>(0), 0, button_x, button_y, int32_t{close_sprite.width()},
	                             int32_t{close_sprite.height()}, gaddr<void>(self.addr), 0u);
	button.images()[0] = close_sprite.addr;
	button.images()[1] = close_button_sprites(c)[1].addr;
	button.images()[2] = close_button_sprites(c)[2].addr;
	const uint32_t part = self.form().surface().addr;
	for (int32_t k = 0; k < civilization_count(c) - 1; ++k) {
		const HallRect box = self.civilizations()[u32(k)];
		box.left() = civilization_x(k);
		const uint32_t name = ::civ3::biq::Civilization(c, civilization(c, k + 1)).get_noun_at(c, depth).addr;
		box.right() = static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_text_width>(c, depth, civ3::Surface(c, part), name)) + box.left();
		box.top() = civilization_y(k);
		box.bottom() = civilization_y(k) + civilizations_row;
	}
	for (uint32_t k = 0; k < HallOfFame::head_count; ++k) {
		const int32_t h = static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_baseline_height>(c, depth, civ3::Surface(c, part)));
		const int32_t w = static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_text_width>(c, depth, civ3::Surface(c, part), label(self, HallOfFame::first_head + k)));
		const HallRect head = self.heads()[k];
		head.left() = head_x[k];
		head.top() = heads_y;
		head.right() = w + head_x[k];
		head.bottom() = h + heads_y;
	}
	const auto set = [](const HallRect& r, int32_t left, int32_t top, int32_t right, int32_t bottom) {
		r.left() = left;
		r.right() = right;
		r.top() = top;
		r.bottom() = bottom;
	};
	set(self.check_box(), check_x, check_y, 0x27e, 0x72);
	set(self.close_box(), 0x2da, 0x16, 0x34c, 0x66);
	self.column() = 0;
	self.reversed() = 0;
	direct_at<scores_read>(c, depth, self);
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	civ3::direct_at<civ3::engine::text_reader_base_destruct>(c, depth, reader);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
	return true;
}

void hall_show(Cpu& c, HallOfFame self) {
	constexpr uint32_t depth = 0;
	direct_at<hall_set_up>(c, depth, self);
	direct_at<ui::window_open>(c, depth, Window(c, self.addr), 0u);
	civ3::direct_at<civ3::ui::close_popups>(c, depth, 0);
	::civ3::Window(c, self.addr).run_at(c, depth, 0, 0, 0);
}

void hall_draw(Cpu& c, HallOfFame self) {
	constexpr uint32_t depth = 0;
	const uint32_t surface = self.addr ? self.form().surface().addr : 0;
	civ3::direct_at<civ3::engine::opengl_init>(c, depth, score_lines(c), civ3::Surface(c, surface));
	civ3::direct_at<civ3::engine::form_clear>(c, depth, civ3::Form(c, self.addr), white);
	civ3::direct_at<civ3::engine::sprite_draw>(c, depth, civ3::Sprite(c, self.background().addr), civ3::Surface(c, surface), 0, 0, civ3::Palette(c, 0));
	direct_at<hall_draw_title>(c, depth, self);
	direct_at<hall_draw_civilizations>(c, depth, self);
	direct_at<hall_draw_table>(c, depth, self);
	// The original's tail jump to the button's draw.
	::civ3::Window(c, self.button().addr).refresh_at(c, depth);
}

void hall_draw_title(Cpu& c, HallOfFame self) {
	constexpr uint32_t depth = 0x10;
	const uint32_t surface = self.form().surface().addr, rect = Frame(c).local<uint8_t>(0x10).addr;
	set_font(c, depth, surface, font(c, depth, 0x18));
	style(c, depth, surface, black);
	to_temp(c, label(self, HallOfFame::title));
	const uint32_t box[] = {0xf7, 0x1a, 0x309, 0x34};
	for (uint32_t k = 0; k < 4; ++k) deref(c, gaddr<uint32_t>(rect + 4 * k)) = box[k];
	civ3::direct_at<civ3::engine::text_spread>(c, depth, civ3::temp_str(c).addr, HallOfFame::label_size, 0x20, 2);
	civ3::direct_at<civ3::engine::surface_draw_text_in_rect>(c, depth, civ3::Surface(c, surface), civ3::temp_str(c).addr, civ3::Clip(c, rect), temp_length(c));
	const uint32_t check = check_box_sprites(c)[self.all_checked() ? 2 : 0].addr;
	civ3::direct_at<civ3::engine::sprite_draw>(c, depth, civ3::Sprite(c, check), civ3::Surface(c, surface), u32(check_x), u32(check_y), civ3::Palette(c, 0));
	style(c, depth, surface, black);
	to_temp(c, label(self, HallOfFame::check_box_label));
	draw_temp_with(c, depth, surface, font(c, depth, 0xc), check_label_x, check_label_y);
}

void hall_draw_civilizations(Cpu& c, HallOfFame self) {
	constexpr uint32_t depth = 0;
	const uint32_t surface = self.form().surface().addr;
	to_temp(c, label(self, HallOfFame::civilizations_head));
	append(c, ::civ3::source_literals::str_space.ptr().addr);
	style(c, depth, surface, black);
	set_font(c, depth, surface, font(c, depth, 0xe));
	draw_temp(c, depth, surface, 0xc5, 0x64);
	style(c, depth, surface, black);
	set_font(c, depth, surface, font(c, depth, 0xc));
	for (int32_t k = 0; k < civilization_count(c) - 1; ++k) {
		const uint32_t color = self.hovered() == k                      ? hovered_color
		                       : self.shown_civilizations()[u32(k)] != 0 ? chosen_color
		                                                                 : black;
		style(c, depth, surface, color);
		civ3::temp_str(c).bytes()[0] = 0;
		append(c, ::civ3::biq::Civilization(c, civilization(c, k + 1)).get_noun_at(c, depth).addr);
		draw_temp(c, depth, surface, civilization_x(k), civilization_y(k));
	}
}

void hall_draw_table(Cpu& c, HallOfFame self) {
	constexpr uint32_t depth = 0;
	const uint32_t surface = self.form().surface().addr;
	const LineRenderer gl = score_lines(c);
	direct_at<hall_draw_heads>(c, depth, self);
	const uint32_t rows_font = font(c, depth, 0xc);
	direct_at<hall_fill_shown>(c, depth, self);
	const HighScoreList shown = self.shown();
	int32_t rows = count_nodes(shown);
	if (rows < most_rows) rows = count_nodes(shown);
	else rows = most_rows;
	set_font(c, depth, surface, rows_font);
	shown.cursor().set(shown.first().get());
	int32_t y = first_row;
	for (int32_t rank = 1; rank < rows + 1; ++rank, y += row_step, shown.cursor().set(shown.cursor()->next())) {
		const HighScore s = *shown.cursor();
		if (s.race() >= civilization_count(c)) continue;
		civ3::direct_at<civ3::engine::opengl_set_opacity>(c, depth, gl, 0x80);
		civ3::direct_at<civ3::engine::opengl_set_line_width>(c, depth, gl, 6);
		const biq::Civilization civ(c, civilization(c, s.race()));
		civ3::direct_at<civ3::engine::opengl_set_color>(c, depth, gl, direct_at<biq::civilization::civ_color>(c, depth, civ, int32_t{civ.unique_colour()}));
		for (const int32_t below : {-6, 0, 6, 0xc})
			civ3::direct_at<civ3::engine::opengl_draw_line>(c, depth, gl, 0xb2, u32(y + below), 0x34a, u32(y + below));
		const int32_t text_y = y - 3;
		crt::write_decimal(c, civ3::temp_str(c).addr, rank);
		append(c, label(self, HallOfFame::rank_suffix));
		draw_temp_with(c, depth, surface, rows_font, rank_x, text_y);
		crt::write_decimal(c, civ3::temp_str(c).addr, s.score());
		draw_temp_with(c, depth, surface, rows_font, head_x[0], text_y);
		to_temp(c, s.name().addr);
		civ3::direct_at<civ3::engine::surface_draw_wrapped_at>(c, depth, civ3::Surface(c, surface), civ3::temp_str(c).addr, u32(head_x[1]), u32(text_y), u32(name_width));
		civ3::temp_str(c).bytes()[0] = 0;
		append(c, ::civ3::biq::Civilization(c, civ.addr).get_noun_at(c, depth).addr);
		draw_temp_with(c, depth, surface, rows_font, head_x[2], text_y);
		to_temp(c, civ3::the_scenario(c).difficulties()[u32(s.difficulty())].name().addr);
		draw_temp_with(c, depth, surface, rows_font, head_x[3], text_y);
		to_temp(c, label(self, HallOfFame::first_victory + u32(s.victory())));
		if (s.won() == 0 || s.won() == 1) {
			append(c, ::civ3::source_literals::str_space.ptr().addr);
			append(c, label(self, s.won() ? HallOfFame::win : HallOfFame::loss));
		}
		draw_temp_with(c, depth, surface, rows_font, head_x[4], text_y);
	}
}

void hall_draw_heads(Cpu& c, HallOfFame self) {
	constexpr uint32_t depth = 0;
	const uint32_t surface = self.form().surface().addr;
	// A font asked for and not used.
	font(c, depth, 0xc, 4);
	style(c, depth, surface, chosen_color);
	to_temp(c, label(self, HallOfFame::rank_head));
	draw_temp(c, depth, surface, rank_x, heads_y);
	for (uint32_t k = 0; k < HallOfFame::head_count; ++k) {
		const bool hovered = self.hovered() == HallOfFame::head(static_cast<int32_t>(k));
		const bool chosen = self.column() == static_cast<int32_t>(k);
		uint32_t color;
		if (k < 3) color = hovered ? hovered_color : chosen ? chosen_color : black;
		else if (hovered) color = civ3::direct_at<civ3::engine::color_from_rgb>(c, depth, 0xb4, 0x5e, 0);
		else if (chosen) color = civ3::direct_at<civ3::engine::color_from_rgb>(c, depth, 0, 0x73, 0xb9);
		else color = civ3::direct_at<civ3::engine::color_from_rgb>(c, depth, 0, 0, 0);
		style(c, depth, surface, color);
		to_temp(c, label(self, HallOfFame::first_head + k));
		if (k < 3) draw_temp(c, depth, surface, head_x[k], heads_y);
		else direct_at<ui::surface_draw_string>(c, depth, Surface(c, surface), gaddr<const char>(civ3::temp_str(c).addr), head_x[k], heads_y);
	}
	style(c, depth, surface, civ3::direct_at<civ3::engine::color_from_rgb>(c, depth, 0, 0, 0));
}

void hall_fill_shown(Cpu& c, HallOfFame self) {
	constexpr uint32_t depth = 0;
	const HighScoreList scores = self.scores(), shown = self.shown();
	int32_t n = count_nodes(scores);
	scores.cursor().set(scores.first().get());
	shown.cursor().set(shown.first().get());
	while (shown.cursor()) {
		shown.cursor().set(shown.cursor()->next());
		if (const uint32_t first = shown.first().get()) HighScore(c, first).delete_instance_at(c, depth, 1);
		shown.first().set(shown.cursor().get());
	}
	const auto checked = [&] {
		int32_t k = 0;
		for (uint32_t i = 0; i < 32; ++i)
			if (self.shown_civilizations()[i]) ++k;
		return k;
	};
	if (checked() != 0 && checked() != 32) {
		// Each score of a civilization checked: box k is RACE record k + 1's.
		for (; n > 0; --n) {
			for (int32_t k = 0; k < 32; ++k)
				if (k + 1 == scores.cursor()->race() && self.shown_civilizations()[u32(k)])
					direct_at<scores_insert>(c, depth, shown, *scores.cursor());
			scores.cursor().set(scores.cursor()->next());
		}
	} else {
		for (; n > 0; --n) {
			direct_at<scores_insert>(c, depth, shown, *scores.cursor());
			scores.cursor().set(scores.cursor()->next());
		}
	}
	direct_at<scores_sort>(c, depth, shown, int32_t{self.column()}, int32_t{self.reversed()});
}

void scores_insert(Cpu& c, HighScoreList list, HighScore from) {
	constexpr uint32_t depth = 0;
	const HighScore node(c, direct_at<crt::operator_new>(c, depth, uint32_t{sizeof(HighScoreLayout)}).addr);
	if (node) {
		node.vtable() = CIV3_VTABLE(high_score_vtable);
		Bytes(c, node.name().addr).strcpy(Bytes(c, from.name().addr));
		node.race() = from.race().get();
		node.victory() = from.victory().get();
		node.score() = from.score().get();
		node.difficulty() = from.difficulty().get();
		node.won() = from.won().get();
		node.next() = 0;
	}
	if (!list.first()) {
		list.first().set(node.addr);
		return;
	}
	// The place before the first of a score not above the new one's.
	uint32_t before = 0;
	list.cursor().set(list.first().get());
	do {
		if (list.cursor()->score() <= node.score()) break;
		before = list.cursor().get();
		list.cursor().set(list.cursor()->next());
	} while (list.cursor());
	if (!before) {
		node.next() = list.cursor().get();
		list.first().set(node.addr);
		return;
	}
	if (list.cursor()) node.next() = list.cursor().get();
	HighScore(c, before).next() = node.addr;
}

void scores_sort(Cpu& c, HighScoreList list, int32_t column, int32_t reversed) {
	constexpr uint32_t depth = 0;
	int32_t n = 0;
	if (!list.first()) return;
	for (uint32_t s = list.first().get(); s; s = HighScore(c, s).next()) ++n;
	if (n <= 0) return;
	const uint32_t nodes = direct_at<crt::operator_new>(c, depth, u32(n) * 4).addr;
	int32_t k = 0;
	for (uint32_t s = list.first().get(); s; s = HighScore(c, s).next()) deref(c, gaddr<uint32_t>(nodes + 4 * u32(k++))) = s;
	const crt::SortCompare orders[5][2] = {
	    {crt::SortCompare(code_of<&order_score>().addr), crt::SortCompare(code_of<&order_score_reverse>().addr)},
	    {crt::SortCompare(code_of<&order_name>().addr), crt::SortCompare(code_of<&order_name_reverse>().addr)},
	    {crt::SortCompare(code_of<&order_civilization>().addr), crt::SortCompare(code_of<&order_civilization_reverse>().addr)},
	    {crt::SortCompare(code_of<&order_difficulty>().addr), crt::SortCompare(code_of<&order_difficulty_reverse>().addr)},
	    {crt::SortCompare(code_of<&order_victory>().addr), crt::SortCompare(code_of<&order_victory_reverse>().addr)},
	};
	if (u32(column) <= 4) direct_at<crt::qsort>(c, depth, nodes, u32(k), 4, orders[column][reversed != 0]);
	uint32_t last = deref(c, gaddr<uint32_t>(nodes)).get();
	list.first().set(last);
	list.cursor().set(last);
	for (int32_t i = 1; i < k; ++i) {
		HighScore(c, last).next() = deref(c, gaddr<uint32_t>(nodes + 4 * u32(i))).get();
		last = deref(c, gaddr<uint32_t>(nodes + 4 * u32(i))).get();
	}
	HighScore(c, last).next() = 0;
	direct_at<crt::operator_delete>(c, depth, gaddr<void>(nodes));
}

uint32_t hall_tick(Cpu& c, HallOfFame self) {
	if (self.all_checked() || self.cleared()) refresh(c, 0, self);
	return 1;
}

void hall_command(Cpu& c, HallOfFame self, int32_t) { close(c, 0, self); }

void hall_mouse_move(Cpu& c, HallOfFame self, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0;
	bool over = false;
	// The mouse over `what`: whether that is new.
	const auto hover = [&](int32_t what) {
		self.hovered() = what;
		over = true;
		if (self.last_hovered() == what) return false;
		self.last_hovered() = what;
		return true;
	};
	for (int32_t k = 0; k < 32; ++k) {
		if (self.civilizations()[u32(k)].contains(x, y) && hover(k)) {
			if (civ3::direct_at<civ3::engine::feedback_on>(c, depth)) civ3::direct_at<civ3::engine::feedback_play>(c, depth, ::civ3::source_literals::str_mouseoverleft.ptr().addr);
			refresh(c, depth, self);
		}
		const int32_t head = HallOfFame::head(k);
		if (head > HallOfFame::head(5) && self.heads()[u32(k)].contains(x, y) && hover(head)) {
			if (civ3::direct_at<civ3::engine::feedback_on>(c, depth)) civ3::direct_at<civ3::engine::feedback_play>(c, depth, ::civ3::source_literals::str_mouseoverleft.ptr().addr);
			refresh(c, depth, self);
		}
	}
	if (!over) {
		self.hovered() = HallOfFame::nothing;
		if (self.last_hovered() != HallOfFame::nothing) {
			self.last_hovered() = HallOfFame::nothing;
			refresh(c, depth, self);
		}
	}
}

void hall_left_down(Cpu& c, HallOfFame self, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0;
	for (int32_t k = 0; k < 32; ++k) {
		if (self.civilizations()[u32(k)].contains(x, y)) {
			civ3::direct_at<civ3::game::play_sound_effect>(c, depth, 0x19);
			Field<uint8_t> checked = self.shown_civilizations()[u32(k)];
			checked = static_cast<uint8_t>(checked == 0);
			// The check box's state, meant to say whether every box is
			// checked: the original tests the box clicked, once for each
			// civilization (0x0053fe30 to 0x0053fe49), so it ends as that
			// box's.
			self.all_checked() = 1;
			for (int32_t i = 0; i < civilization_count(c); ++i)
				if (!checked) self.all_checked() = 0;
			refresh(c, depth, self);
		} else if (k < 5 && self.heads()[u32(k)].contains(x, y)) {
			if (self.column() == k) {
				self.reversed() = self.reversed() == 0;
			} else {
				self.column() = k;
				self.reversed() = 0;
			}
			civ3::direct_at<civ3::game::play_sound_effect>(c, depth, 0x19);
			refresh(c, depth, self);
		}
	}
	if (self.close_box().contains(x, y)) {
		civ3::direct_at<civ3::game::play_sound_effect>(c, depth, 1);
		close(c, depth, self);
		civ3::direct_at<civ3::engine::form_reset>(c, depth, civ3::Form(c, self.addr));
		return;
	}
	if (!self.check_box().contains(x, y)) return;
	civ3::direct_at<civ3::game::play_sound_effect>(c, depth, 0xd);
	const bool all = self.all_checked() != 0;
	Bytes(c, self.shown_civilizations().addr).fill(all ? 0 : 1, 32);
	self.cleared() = all ? 1 : 0;
	self.all_checked() = all ? 0 : 1;
	self.checked_at() = platform_at<platform::timer::milliseconds>(c, depth);
	refresh(c, depth, self);
}

HighScore score_delete(Cpu& c, HighScore self, uint8_t flags) {
	self.vtable() = CIV3_VTABLE(high_score_vtable);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

HighScoreList score_list_delete(Cpu& c, HighScoreList self, uint8_t flags) {
	self.vtable() = CIV3_VTABLE(high_score_list_vtable);
	self.cursor().set(self.first().get());
	while (self.cursor()) {
		self.cursor().set(self.cursor()->next());
		if (const uint32_t first = self.first().get()) HighScore(c, first).delete_instance(c, 1);
		self.first().set(self.cursor().get());
	}
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

int32_t order_score(Cpu& c, gaddr<uint32_t> a, gaddr<uint32_t> b) { return order(c, Column::score, a, b); }
int32_t order_score_reverse(Cpu& c, gaddr<uint32_t> a, gaddr<uint32_t> b) { return order(c, Column::score, b, a); }
int32_t order_name(Cpu& c, gaddr<uint32_t> a, gaddr<uint32_t> b) { return order(c, Column::name, a, b); }
int32_t order_name_reverse(Cpu& c, gaddr<uint32_t> a, gaddr<uint32_t> b) { return order(c, Column::name, b, a); }
int32_t order_civilization(Cpu& c, gaddr<uint32_t> a, gaddr<uint32_t> b) { return order(c, Column::civilization, a, b); }
int32_t order_civilization_reverse(Cpu& c, gaddr<uint32_t> a, gaddr<uint32_t> b) {
	return order(c, Column::civilization, b, a);
}
int32_t order_difficulty(Cpu& c, gaddr<uint32_t> a, gaddr<uint32_t> b) { return order(c, Column::difficulty, a, b); }
int32_t order_difficulty_reverse(Cpu& c, gaddr<uint32_t> a, gaddr<uint32_t> b) { return order(c, Column::difficulty, b, a); }
int32_t order_victory(Cpu& c, gaddr<uint32_t> a, gaddr<uint32_t> b) { return order(c, Column::victory, a, b); }
int32_t order_victory_reverse(Cpu& c, gaddr<uint32_t> a, gaddr<uint32_t> b) { return order(c, Column::victory, b, a); }

} // namespace civ3::hall_of_fame

namespace civ3::ui {



uint32_t surface_draw_string(rc::Cpu& c, Surface self, gaddr<const char> text, int32_t x, int32_t y) {
	if (!text.addr) return static_cast<uint32_t>(x);
	return civ3::direct_at<civ3::engine::surface_draw_text>(c, 0, civ3::Surface(c, self.addr), text.addr, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(Bytes(c, text.addr).str().size()));
}

gaddr<char> spell_out_umlauts(rc::Cpu& c, gaddr<char> to, gaddr<const char> from) {
	uint32_t at = to.addr;
	for (uint32_t s = from.addr; const uint8_t ch = deref(c, gaddr<uint8_t>(s)).get(); ++s) {
		const char* spelt = ch == 0xdf ? "ss" : ch == 0xe4 ? "ae" : ch == 0xf6 ? "oe" : ch == 0xfc ? "ue" : nullptr;
		if (spelt) {
			deref(c, gaddr<uint8_t>(at++)) = static_cast<uint8_t>(spelt[0]);
			deref(c, gaddr<uint8_t>(at)) = static_cast<uint8_t>(spelt[1]);
		} else {
			deref(c, gaddr<uint8_t>(at)) = ch;
		}
		++at;
	}
	deref(c, gaddr<uint8_t>(at)) = 0;
	return gaddr<char>(at);
}

} // namespace civ3::ui

CIV3_ADAPTER(hall_of_fame_set_up, civ3::hall_of_fame::hall_set_up);
CIV3_ADAPTER(hall_of_fame_show, civ3::hall_of_fame::hall_show);
CIV3_ADAPTER(hall_of_fame_draw, civ3::hall_of_fame::hall_draw);
CIV3_ADAPTER(hall_of_fame_draw_title, civ3::hall_of_fame::hall_draw_title);
CIV3_ADAPTER(hall_of_fame_draw_civilizations, civ3::hall_of_fame::hall_draw_civilizations);
CIV3_ADAPTER(hall_of_fame_draw_table, civ3::hall_of_fame::hall_draw_table);
CIV3_ADAPTER(hall_of_fame_draw_heads, civ3::hall_of_fame::hall_draw_heads);
CIV3_ADAPTER(hall_of_fame_fill_shown, civ3::hall_of_fame::hall_fill_shown);
CIV3_ADAPTER(hall_of_fame_tick, civ3::hall_of_fame::hall_tick);
CIV3_ADAPTER(hall_of_fame_command, civ3::hall_of_fame::hall_command);
CIV3_ADAPTER(hall_of_fame_mouse_move, civ3::hall_of_fame::hall_mouse_move);
CIV3_ADAPTER(hall_of_fame_left_up, civ3::hall_of_fame::hall_left_down);
CIV3_ADAPTER(high_scores_insert, civ3::hall_of_fame::scores_insert);
CIV3_ADAPTER(high_scores_sort, civ3::hall_of_fame::scores_sort);
CIV3_ADAPTER(high_score_delete, civ3::hall_of_fame::score_delete);
CIV3_ADAPTER(high_score_list_delete, civ3::hall_of_fame::score_list_delete);
CIV3_ADAPTER(high_score_order_score, civ3::hall_of_fame::order_score);
CIV3_ADAPTER(high_score_order_score_reverse, civ3::hall_of_fame::order_score_reverse);
CIV3_ADAPTER(high_score_order_name, civ3::hall_of_fame::order_name);
CIV3_ADAPTER(high_score_order_name_reverse, civ3::hall_of_fame::order_name_reverse);
CIV3_ADAPTER(high_score_order_civilization, civ3::hall_of_fame::order_civilization);
CIV3_ADAPTER(high_score_order_civilization_reverse, civ3::hall_of_fame::order_civilization_reverse);
CIV3_ADAPTER(high_score_order_difficulty, civ3::hall_of_fame::order_difficulty);
CIV3_ADAPTER(high_score_order_difficulty_reverse, civ3::hall_of_fame::order_difficulty_reverse);
CIV3_ADAPTER(high_score_order_victory, civ3::hall_of_fame::order_victory);
CIV3_ADAPTER(high_score_order_victory_reverse, civ3::hall_of_fame::order_victory_reverse);
CIV3_ADAPTER(surface_draw_string, civ3::ui::surface_draw_string);
CIV3_ADAPTER(spell_out_umlauts, civ3::ui::spell_out_umlauts);
