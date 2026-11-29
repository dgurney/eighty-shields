#include "civ3/ui/front_end.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/startup.h"
#include "civ3/engine/files.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/game/audio.h"
#include "civ3/ui/popup.h"
// The Hall of Fame's screen (civ3/include/civ3/ui/hall_of_fame_screen.h's
// HallOfFame): its set-up and show, its drawing (the title and check box,
// the civilizations to show, the table of high scores and its heads), its
// mouse, its button and its timer; the table's list of the scores shown,
// made of copies of the scores of the civilizations checked and sorted by
// a column; and a high score's and a list's deleting destructors.
//
// The set-up's text reader and surface, the title's rectangle and the
// comparisons' two texts are where the original's frames have them: their
// addresses go to the callees.

#include "civ3/ui/ui_styles.h"
#include "civ3/image_strings.h"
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
#include "civ3/ui/hall_of_fame_screen.h"
#include "civ3/crt/scan.h"
#include "civ3/crt/host.h"
#include <initializer_list>
#include <string>
#include <string_view>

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
gaddr<char> label(const HallOfFame& self, uint32_t k) { return self.labels()[k].ptr(); }

// A civilization's (RACE record's) name for the screen, its noun, and for
// the order, its name.
int32_t civilization_count() { return civ3::the_scenario().civilization_count(); }

// The originals' strcpy into temp_str, and strcat onto it.
void to_temp(gaddr<char> src) { civ3::bytes_of(civ3::temp_str()).strcpy(Bytes(src)); }

void style(Surface surface, uint32_t color) {
	civ3::engine::surface_set_style0(surface, color, 0xffffffffu, 2, 2);
}
void set_font(Surface surface, DrawingFont font) {
	civ3::engine::surface_set_font(surface, font, civ3::DrawingFont(0), civ3::DrawingFont(0), civ3::DrawingFont(0));
}
DrawingFont font(uint32_t size, uint32_t style_bits = 0) {
	return civ3::ui::font_get(static_cast<int32_t>(size), static_cast<int32_t>(style_bits));
}
// temp_str drawn at (x, y), in the surface's font or in `with`.
void draw_temp(Surface surface, int32_t x, int32_t y) {
	civ3::engine::surface_draw_text(surface, civ3::temp_str().ptr(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), civ3::bytes_of(civ3::temp_str()).length());
}
void draw_temp_with(Surface surface, DrawingFont with, int32_t x, int32_t y) {
	civ3::engine::surface_draw_text_at(surface, with, civ3::temp_str().ptr(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), civ3::bytes_of(civ3::temp_str()).length());
}

void refresh(const HallOfFame& self) { self.as<::civ3::Window>().refresh(); }
// The form closed as its button, its key and its corner close it.
void close(const HallOfFame& self) {
	self.as<::civ3::Window>().end_modal();
	self.as<::civ3::Window>().close();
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
int32_t compare_text(gaddr<uint8_t> a, gaddr<uint8_t> b) {
	const int r = Bytes(a).str().compare(Bytes(b).str());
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
int32_t order(Column column, gaddr<const void> a_at, gaddr<const void> b_at) {
	uint8_t first_storage[0x48]{};
	uint8_t second_storage[0x48]{};
	const gaddr<uint8_t> first = civ3::local_view<uint8_t[0x48]>(first_storage).ptr(), second = civ3::local_view<uint8_t[0x48]>(second_storage).ptr();
	const HighScore a = *deref(a_at.as<const gaddr<HighScore>>());
	const auto b = [&] { return HighScore(*deref(b_at.as<const gaddr<HighScore>>())); };
	const auto by_text = [&](auto text_of) {
		ui::spell_out_umlauts(first.as<char>(), gaddr<const char>(text_of(a)));
		ui::spell_out_umlauts(second.as<char>(), gaddr<const char>(text_of(b())));
		return compare_text(first, second);
	};
	switch (column) {
	case Column::score: return sign(b().score(), a.score());
	case Column::difficulty:
		if (const int32_t r = sign(b().difficulty(), a.difficulty())) return r;
		return sign(b().score(), a.score());
	case Column::name:
		if (const int32_t r = by_text([](const HighScore& s) { return s.name().ptr(); })) return r;
		return sign(b().score(), a.score());
	case Column::civilization:
		if (const int32_t r = by_text([&](const HighScore& s) {
			    return civ3::scenario::civilization(s.race()).get_name();
		    }))
			return r;
		return sign(b().score(), a.score());
	case Column::victory:
		if (const int32_t r = by_text([&](const HighScore& s) {
			    return label(the_hall_of_fame(), HallOfFame::first_victory + static_cast<uint32_t>(s.victory()));
		    }))
			return r;
		if (const int32_t r = sign(a.won(), b().won())) return r;
		return sign(b().score(), a.score());
	}
	return 0;
}

} // namespace

bool hall_set_up(HallOfFame self) {

	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	const Scenario scenario = the_scenario();
	civ3::engine::surface_construct(surface);
	civ3::engine::text_reader_construct(reader);
	const gaddr<char> art =
	    paths::scenario_resolve(scenario, ::source_literals::str_hall_of_fame_background.ptr().as<const char>(), true);
	civ3::engine::pcx_read(surface, art, civ3::Palette::none(), 0, 0x100, 2);
	civ3::engine::sprite_from_surface(self.background(), surface, 0, 0, static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1, 1);
	const int32_t sw = civ3::the_scenario().screen_width(), sh = civ3::the_scenario().screen_height();
	civ3::engine::window_create(self.as<civ3::Form>(), static_cast<uint32_t>((sw - width) / 2), static_cast<uint32_t>((sh - height) / 2), static_cast<uint32_t>(width), static_cast<uint32_t>(height), nullptr, 0x20, civ3::the_main_screen().as<civ3::Window>(), civ3::Window(0), engine::WindowFrameMetrics(0));
	civ3::engine::window_set_host(self.as<civ3::Window>());
	civ3::engine::window_show(self.as<civ3::Window>());
	civ3::engine::window_set_host(civ3::the_main_screen().as<civ3::Window>());
	civ3::engine::window_show(civ3::the_main_screen().as<civ3::Window>());
	for (uint32_t k = 0; k < HallOfFame::label_count; ++k) deref(label(self, k).as<uint8_t>()) = 0;
	civ3::engine::text_reader_init(reader, HallOfFame::label_size);
	const gaddr<const char> labels_file(::civ3::image_strings::labels_file().get());
	const gaddr<char> labels = paths::scenario_resolve(scenario, labels_file, true);
	if (civ3::engine::text_reader_open(reader, labels, ::source_literals::str_hall_of_fame_win.ptr()) == 0)
		for (uint32_t k = 0; k < HallOfFame::label_count; ++k) {
			const gaddr<char> line = civ3::engine::text_reader_read_line(reader);
			platform::cp1252::copy_bounded(civ3::host_buffer(label(self, k)), civ3::host_text(line), HallOfFame::label_size);
		}
	civ3::engine::text_reader_close(reader);
	civ3::engine::surface_release(surface);
	self.all_checked() = 0;
	self.cleared() = 0;
	const Button button = self.button();
	const Sprite close_sprite = close_button_sprites()[0];
	ui::button_create(button, gaddr<const char>(nullptr), 0, button_x, button_y, int32_t{close_sprite.width()}, int32_t{close_sprite.height()}, self.ptr(), 0u);
	button.images()[0] = close_sprite;
	button.images()[1] = close_button_sprites()[1];
	button.images()[2] = close_button_sprites()[2];
	const Surface part = self.form().surface();
	for (int32_t k = 0; k < civilization_count() - 1; ++k) {
		const HallRect box = self.civilizations()[k];
		box.left() = civilization_x(k);
		const gaddr<const char> name = (civ3::scenario::civilization(k + 1)).get_noun();
		box.right() = static_cast<int32_t>(civ3::engine::surface_text_width(part, name)) + box.left();
		box.top() = civilization_y(k);
		box.bottom() = civilization_y(k) + civilizations_row;
	}
	for (uint32_t k = 0; k < HallOfFame::head_count; ++k) {
		const int32_t h = static_cast<int32_t>(civ3::engine::surface_baseline_height(part));
		const int32_t w = static_cast<int32_t>(civ3::engine::surface_text_width(part, label(self, HallOfFame::first_head + k)));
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
	scores_read(self);
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	civ3::engine::text_reader_base_destruct(reader);
	civ3::engine::surface_destruct(surface);
	return true;
}

void hall_show(HallOfFame self) {
	hall_set_up(self);
	ui::window_open(self.as<Window>(), 0u);
	civ3::ui::close_popups(0);
	self.as<::civ3::Window>().run(0, 0, 0);
}

void hall_draw(HallOfFame self) {
	const Surface surface = self ? Surface(self.form().surface()) : Surface::none();
	civ3::engine::opengl_init(score_lines(), surface);
	civ3::engine::form_clear(self.as<civ3::Form>(), white);
	civ3::engine::sprite_draw(self.background(), surface, 0, 0, civ3::Palette(0));
	hall_draw_title(self);
	hall_draw_civilizations(self);
	hall_draw_table(self);
	// The original's tail jump to the button's draw.
	self.button().as<::civ3::Window>().refresh();
}

void hall_draw_title(HallOfFame self) {
	const Surface surface = self.form().surface();
	civ3::storage_t<civ3::Clip> rect_storage{};
	const civ3::Clip rect = civ3::local_view<civ3::Clip>(rect_storage);
	set_font(surface, font(0x18));
	style(surface, black);
	to_temp(label(self, HallOfFame::title));
	const uint32_t box[] = {0xf7, 0x1a, 0x309, 0x34};
	for (uint32_t k = 0; k < 4; ++k) civ3::bytes_of(rect).at<uint32_t>(4 * k) = box[k];
	civ3::engine::text_spread(civ3::temp_str().ptr(), HallOfFame::label_size, 0x20, 2);
	civ3::engine::surface_draw_text_in_rect(surface, civ3::temp_str().ptr(), rect, civ3::bytes_of(civ3::temp_str()).length());
	const Sprite check = check_box_sprites()[self.all_checked() ? 2 : 0];
	civ3::engine::sprite_draw(check, surface, static_cast<uint32_t>(check_x), static_cast<uint32_t>(check_y), civ3::Palette(0));
	style(surface, black);
	to_temp(label(self, HallOfFame::check_box_label));
	draw_temp_with(surface, font(0xc), check_label_x, check_label_y);
}

void hall_draw_civilizations(HallOfFame self) {
	const Surface surface = self.form().surface();
	to_temp(label(self, HallOfFame::civilizations_head));
	civ3::temp_append(::civ3::source_literals::str_space.ptr());
	style(surface, black);
	set_font(surface, font(0xe));
	draw_temp(surface, 0xc5, 0x64);
	style(surface, black);
	set_font(surface, font(0xc));
	for (int32_t k = 0; k < civilization_count() - 1; ++k) {
		const uint32_t color = self.hovered() == k                      ? hovered_color
		                       : self.shown_civilizations()[k] != 0 ? chosen_color
		                                                                 : black;
		style(surface, color);
		civ3::temp_str().bytes()[0] = 0;
		civ3::temp_append((civ3::scenario::civilization(k + 1)).get_noun());
		draw_temp(surface, civilization_x(k), civilization_y(k));
	}
}

void hall_draw_table(HallOfFame self) {
	const Surface surface = self.form().surface();
	const LineRenderer gl = score_lines();
	hall_draw_heads(self);
	const DrawingFont rows_font = font(0xc);
	hall_fill_shown(self);
	const HighScoreList shown = self.shown();
	int32_t rows = count_nodes(shown);
	if (rows < most_rows) rows = count_nodes(shown);
	else rows = most_rows;
	set_font(surface, rows_font);
	shown.cursor().set(shown.first().get());
	int32_t y = first_row;
	for (int32_t rank = 1; rank < rows + 1; ++rank, y += row_step, shown.cursor().set(shown.cursor()->next())) {
		const HighScore s = *shown.cursor();
		if (s.race() >= civilization_count()) continue;
		civ3::engine::opengl_set_opacity(gl, 0x80);
		civ3::engine::opengl_set_line_width(gl, 6);
		const biq::Civilization civ = civ3::scenario::civilization(s.race());
		civ3::engine::opengl_set_color(gl, biq::civilization::civ_color(civ, int32_t{civ.unique_colour()}));
		for (const int32_t below : {-6, 0, 6, 0xc})
			civ3::engine::opengl_draw_line(gl, 0xb2, static_cast<uint32_t>(y + below), 0x34a, static_cast<uint32_t>(y + below));
		const int32_t text_y = y - 3;
		crt::write_decimal(civ3::temp_str().ptr().as<char>(), rank);
		civ3::temp_append(label(self, HallOfFame::rank_suffix));
		draw_temp_with(surface, rows_font, rank_x, text_y);
		crt::write_decimal(civ3::temp_str().ptr().as<char>(), s.score());
		draw_temp_with(surface, rows_font, head_x[0], text_y);
		to_temp(s.name().ptr());
		civ3::engine::surface_draw_wrapped_at(surface, civ3::temp_str().ptr(), static_cast<uint32_t>(head_x[1]), static_cast<uint32_t>(text_y), static_cast<uint32_t>(name_width));
		civ3::temp_str().bytes()[0] = 0;
		civ3::temp_append(civ.get_noun());
		draw_temp_with(surface, rows_font, head_x[2], text_y);
		to_temp(civ3::the_scenario().difficulties()[s.difficulty()].name().ptr());
		draw_temp_with(surface, rows_font, head_x[3], text_y);
		to_temp(label(self, HallOfFame::first_victory + static_cast<uint32_t>(s.victory())));
		if (s.won() == 0 || s.won() == 1) {
			civ3::temp_append(::civ3::source_literals::str_space.ptr());
			civ3::temp_append(label(self, s.won() ? HallOfFame::win : HallOfFame::loss));
		}
		draw_temp_with(surface, rows_font, head_x[4], text_y);
	}
}

void hall_draw_heads(HallOfFame self) {
	const Surface surface = self.form().surface();
	// A font asked for and not used.
	font(0xc, 4);
	style(surface, chosen_color);
	to_temp(label(self, HallOfFame::rank_head));
	draw_temp(surface, rank_x, heads_y);
	for (uint32_t k = 0; k < HallOfFame::head_count; ++k) {
		const bool hovered = self.hovered() == HallOfFame::head(static_cast<int32_t>(k));
		const bool chosen = self.column() == static_cast<int32_t>(k);
		uint32_t color;
		if (k < 3) color = hovered ? hovered_color : chosen ? chosen_color : black;
		else if (hovered) color = civ3::engine::color_from_rgb(0xb4, 0x5e, 0);
		else if (chosen) color = civ3::engine::color_from_rgb(0, 0x73, 0xb9);
		else color = civ3::engine::color_from_rgb(0, 0, 0);
		style(surface, color);
		to_temp(label(self, HallOfFame::first_head + k));
		if (k < 3) draw_temp(surface, head_x[k], heads_y);
		else ui::surface_draw_string(surface, civ3::temp_str().ptr().as<const char>(), head_x[k], heads_y);
	}
	style(surface, civ3::engine::color_from_rgb(0, 0, 0));
}

void hall_fill_shown(HallOfFame self) {
	const HighScoreList scores = self.scores(), shown = self.shown();
	int32_t n = count_nodes(scores);
	scores.cursor().set(scores.first().get());
	shown.cursor().set(shown.first().get());
	while (shown.cursor()) {
		shown.cursor().set(shown.cursor()->next());
		if (const HighScore first = HighScore(shown.first().get())) first.delete_instance(1);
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
				if (k + 1 == scores.cursor()->race() && self.shown_civilizations()[k])
					scores_insert(shown, *scores.cursor());
			scores.cursor().set(scores.cursor()->next());
		}
	} else {
		for (; n > 0; --n) {
			scores_insert(shown, *scores.cursor());
			scores.cursor().set(scores.cursor()->next());
		}
	}
	scores_sort(shown, int32_t{self.column()}, int32_t{self.reversed()});
}

void scores_insert(HighScoreList list, HighScore from) {
	const HighScore node = HighScore(crt::operator_new(uint32_t{sizeof(HighScoreLayout)}).as<HighScore>());
	if (node) {
		node.vtable() = CIV3_VTABLE(high_score_vtable);
		civ3::bytes_of(node.name()).strcpy(civ3::bytes_of(from.name()));
		node.race() = from.race().get();
		node.victory() = from.victory().get();
		node.score() = from.score().get();
		node.difficulty() = from.difficulty().get();
		node.won() = from.won().get();
		node.next() = 0;
	}
	if (!list.first()) {
		list.first().set(node);
		return;
	}
	// The place before the first of a score not above the new one's.
	HighScore before = HighScore::none();
	list.cursor().set(list.first().get());
	do {
		if (list.cursor()->score() <= node.score()) break;
		before = *list.cursor();
		list.cursor().set(list.cursor()->next());
	} while (list.cursor());
	if (!before) {
		node.next() = list.cursor().get();
		list.first().set(node);
		return;
	}
	if (list.cursor()) node.next() = list.cursor().get();
	before.next() = node;
}

void scores_sort(HighScoreList list, int32_t column, int32_t reversed) {
	int32_t n = 0;
	if (!list.first()) return;
	for (HighScore s = *list.first(); s; s = *s.next()) ++n;
	if (n <= 0) return;
	const gaddr<gaddr<HighScore>> nodes = crt::operator_new(static_cast<uint32_t>(n) * sizeof(gaddr<HighScore>)).as<gaddr<HighScore>>();
	int32_t k = 0;
	for (HighScore s = *list.first(); s; s = *s.next()) deref(nodes.plus(k++)) = s;
	const crt::SortCompare orders[5][2] = {
	    {crt::SortCompare(code_of<&order_score>()), crt::SortCompare(code_of<&order_score_reverse>())},
	    {crt::SortCompare(code_of<&order_name>()), crt::SortCompare(code_of<&order_name_reverse>())},
	    {crt::SortCompare(code_of<&order_civilization>()), crt::SortCompare(code_of<&order_civilization_reverse>())},
	    {crt::SortCompare(code_of<&order_difficulty>()), crt::SortCompare(code_of<&order_difficulty_reverse>())},
	    {crt::SortCompare(code_of<&order_victory>()), crt::SortCompare(code_of<&order_victory_reverse>())},
	};
	if (static_cast<uint32_t>(column) <= 4) crt::qsort(nodes, static_cast<uint32_t>(k), sizeof(gaddr<HighScore>), orders[column][reversed != 0]);
	HighScore last = *deref(nodes);
	list.first().set(last);
	list.cursor().set(last);
	for (int32_t i = 1; i < k; ++i) {
		last.next() = deref(nodes.plus(i)).get();
		last = *deref(nodes.plus(i));
	}
	last.next() = nullptr;
	crt::operator_delete(nodes);
}

uint32_t hall_tick(HallOfFame self) {
	if (self.all_checked() || self.cleared()) refresh(self);
	return 1;
}

void hall_command(HallOfFame self, int32_t) { close(self); }

void hall_mouse_move(HallOfFame self, int32_t x, int32_t y) {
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
		if (self.civilizations()[k].contains(x, y) && hover(k)) {
			if (civ3::engine::feedback_on()) civ3::engine::feedback_play(::civ3::source_literals::str_mouseoverleft.ptr());
			refresh(self);
		}
		const int32_t head = HallOfFame::head(k);
		if (head > HallOfFame::head(5) && self.heads()[k].contains(x, y) && hover(head)) {
			if (civ3::engine::feedback_on()) civ3::engine::feedback_play(::civ3::source_literals::str_mouseoverleft.ptr());
			refresh(self);
		}
	}
	if (!over) {
		self.hovered() = HallOfFame::nothing;
		if (self.last_hovered() != HallOfFame::nothing) {
			self.last_hovered() = HallOfFame::nothing;
			refresh(self);
		}
	}
}

void hall_left_down(HallOfFame self, int32_t x, int32_t y) {
	for (int32_t k = 0; k < 32; ++k) {
		if (self.civilizations()[k].contains(x, y)) {
			civ3::game::play_sound_effect(0x19);
			Field<uint8_t> checked = self.shown_civilizations()[k];
			checked = static_cast<uint8_t>(checked == 0);
			// The check box's state, meant to say whether every box is
			// checked: the original tests the box clicked, once for each
			// civilization (0x0053fe30 to 0x0053fe49), so it ends as that
			// box's.
			self.all_checked() = 1;
			for (int32_t i = 0; i < civilization_count(); ++i)
				if (!checked) self.all_checked() = 0;
			refresh(self);
		} else if (k < 5 && self.heads()[k].contains(x, y)) {
			if (self.column() == k) {
				self.reversed() = self.reversed() == 0;
			} else {
				self.column() = k;
				self.reversed() = 0;
			}
			civ3::game::play_sound_effect(0x19);
			refresh(self);
		}
	}
	if (self.close_box().contains(x, y)) {
		civ3::game::play_sound_effect(1);
		close(self);
		civ3::engine::form_reset(self.as<civ3::Form>());
		return;
	}
	if (!self.check_box().contains(x, y)) return;
	civ3::game::play_sound_effect(0xd);
	const bool all = self.all_checked() != 0;
	civ3::bytes_of(self.shown_civilizations()).fill(all ? 0 : 1, 32);
	self.cleared() = all ? 1 : 0;
	self.all_checked() = all ? 0 : 1;
	self.checked_at() = platform::timer::milliseconds();
	refresh(self);
}

HighScore score_delete(HighScore self, uint8_t flags) {
	self.vtable() = CIV3_VTABLE(high_score_vtable);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

HighScoreList score_list_delete(HighScoreList self, uint8_t flags) {
	self.vtable() = CIV3_VTABLE(high_score_list_vtable);
	self.cursor().set(self.first().get());
	while (self.cursor()) {
		self.cursor().set(self.cursor()->next());
		if (const HighScore first = HighScore(self.first().get())) first.delete_instance(1);
		self.first().set(self.cursor().get());
	}
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

int32_t order_score(gaddr<const void> a, gaddr<const void> b) { return order(Column::score, a, b); }
int32_t order_score_reverse(gaddr<const void> a, gaddr<const void> b) { return order(Column::score, b, a); }
int32_t order_name(gaddr<const void> a, gaddr<const void> b) { return order(Column::name, a, b); }
int32_t order_name_reverse(gaddr<const void> a, gaddr<const void> b) { return order(Column::name, b, a); }
int32_t order_civilization(gaddr<const void> a, gaddr<const void> b) { return order(Column::civilization, a, b); }
int32_t order_civilization_reverse(gaddr<const void> a, gaddr<const void> b) {
	return order(Column::civilization, b, a);
}
int32_t order_difficulty(gaddr<const void> a, gaddr<const void> b) { return order(Column::difficulty, a, b); }
int32_t order_difficulty_reverse(gaddr<const void> a, gaddr<const void> b) { return order(Column::difficulty, b, a); }
int32_t order_victory(gaddr<const void> a, gaddr<const void> b) { return order(Column::victory, a, b); }
int32_t order_victory_reverse(gaddr<const void> a, gaddr<const void> b) { return order(Column::victory, b, a); }

} // namespace civ3::hall_of_fame

namespace civ3::ui {

uint32_t surface_draw_string(Surface self, gaddr<const char> text, int32_t x, int32_t y) {
	if (!text) return static_cast<uint32_t>(x);
	return civ3::engine::surface_draw_text(self, text, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(Bytes(text).str().size()));
}

gaddr<char> spell_out_umlauts(gaddr<char> to, gaddr<const char> from) {
	gaddr<char> at = to;
	for (gaddr<const char> s = from; const uint8_t ch = deref(s.as<const uint8_t>()).get(); s += 1) {
		const char* spelt = ch == 0xdf ? "ss" : ch == 0xe4 ? "ae" : ch == 0xf6 ? "oe" : ch == 0xfc ? "ue" : nullptr;
		if (spelt) {
			deref(at.as<uint8_t>()) = static_cast<uint8_t>(spelt[0]);
			at += 1;
			deref(at.as<uint8_t>()) = static_cast<uint8_t>(spelt[1]);
		} else {
			deref(at.as<uint8_t>()) = ch;
		}
		at += 1;
	}
	deref(at.as<uint8_t>()) = 0;
	return at;
}

} // namespace civ3::ui


// ------------------------------------------------------------ the high scores' read
//
// HighScores.cv3's lines read as fscanf reads them (civ3/crt/scan.h), byte
// by byte through the stream as _input does, as the player can edit the
// file; the read never closes its file, as the original does not. The
// targets of the read's fields are where the original's frame has them.

namespace {
namespace source_literals {

CIV3_LITERAL(str_high_scores, char[16], "HighScores.cv3");
CIV3_STRING(str_read, "r");

} // namespace source_literals

namespace crt = civ3::crt;
using civ3::Bytes;
using civ3::Local;
using civ3::gaddr;

// strcpy's: the bytes and the NUL.
void put_text(gaddr<char> to, std::string_view s) {
	const Bytes dest(to);
	dest.copy(s.data(), s.size());
	dest.at<uint8_t>(static_cast<uint32_t>(s.size())) = 0;
}

// fscanf(f, "%s %d %d %d %d %d\n", name, ...) (0x00540820's call): the name's
// bytes as they are read, its terminator, and each number into its target,
// up to the first that does not convert or the stream's end; what is not
// read keeps what it held.
void read_score(uint32_t depth, gaddr<civ3::CrtFile> f, Bytes name, std::initializer_list<Local<int32_t>> targets) {
	namespace scan = crt::scan;
	scan::Stream in{depth, f};
	crt::lock_stream(f);
	struct Unlock {
				uint32_t depth;
		gaddr<civ3::CrtFile> f;
		~Unlock() { crt::unlock_stream(f); }
	} unlock{depth, f};
	uint32_t at = 0;
	const scan::Read word = scan::word(in, [&](uint8_t b) { name.at<uint8_t>(at++) = b; });
	if (!word.converted) return;
	name.at<uint8_t>(at) = 0;
	if (word.ended) return;
	for (const Local<int32_t>& target : targets) {
		scan::white(in);
		int32_t v;
		const scan::Read r = scan::decimal(in, v);
		if (!r.converted) return;
		target.set(v);
		if (r.ended) return;
	}
	scan::white_at_end(in);
}


} // namespace

void civ3::hall_of_fame::scores_read(HallOfFame hall) {
	civ3::storage_t<HighScore> entry_storage{};
	civ3::storage_t<char[0x104]> name_storage{};
	civ3::storage_t<int32_t> race_storage{};
	civ3::storage_t<int32_t> score_storage{};
	civ3::storage_t<int32_t> difficulty_storage{};
	civ3::storage_t<int32_t> victory_storage{};
	civ3::storage_t<int32_t> won_storage{};
	// The calls are below the original's frame, a dword deeper once the
	// file is open.
	constexpr uint32_t reading = 0x248;

	const HighScore entry = civ3::local_view<HighScore>(entry_storage);
	entry.vtable() = CIV3_VTABLE(high_score_vtable);
	entry.name().bytes()[0] = 0;
	entry.race() = -1;
	entry.score() = -1;
	entry.difficulty() = -1;
	entry.victory() = -1;
	entry.won() = -1;
	entry.next() = 0;
	// Both lists emptied, each node deleted through its vtable.
	for (const HighScoreList list : {hall.scores(), hall.shown()}) {
		list.cursor().set(list.first().get());
		while (list.cursor()) {
			list.cursor().set(list.cursor()->next());
			if (list.first()) list.first()->delete_instance(1u);
			list.first().set(list.cursor().get());
		}
	}
	const gaddr<CrtFile> f =
		crt::fopen(::source_literals::str_high_scores.ptr().as<const char>(), ::source_literals::str_read.ptr().as<const char>())
			;
	if (!f || crt::at_eof(f)) return;

	const Bytes name = civ3::bytes_of(civ3::local_view<char[0x104]>(name_storage));
	const Local<int32_t> race = civ3::local_view<int32_t>(race_storage), score = civ3::local_view<int32_t>(score_storage),
	                     difficulty = civ3::local_view<int32_t>(difficulty_storage), victory = civ3::local_view<int32_t>(victory_storage),
	                     won = civ3::local_view<int32_t>(won_storage);
	do {
		read_score(reading, f, name, {race, score, difficulty, victory, won});
		std::string decoded(name.str());
		for (char& ch : decoded)
			if (ch == '_') ch = ' ';
		put_text(name.ptr<char>(), decoded);
		put_text(entry.name().ptr(), decoded);
		entry.race() = race.get();
		entry.score() = score.get();
		entry.difficulty() = difficulty.get();
		entry.victory() = victory.get();
		entry.won() = won.get();
		scores_insert(hall.scores(), entry);
	} while (!crt::at_eof(f));
}
