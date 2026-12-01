#include "civ3/ui/front_end.h"
#include "civ3/engine/state.h"
#include "civ3/globals.h"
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
// The set-up's text reader and surface and the title's rectangle are where
// the original's frames have them: their addresses go to the callees.

#include "civ3/ui/ui_styles.h"
#include "civ3/image_strings.h"
#include "civ3/ui/main_screen.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"
#include "civ3/raw.h"
#include "civ3/text.h"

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
#include "civ3/ui/state.h"
#include "platform/cp1252.h"
#include "platform/timer.h"
#include "civ3/game/state.h"

#include <cstring>

namespace civ3::hall_of_fame {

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
char* label(HallOfFame* self, uint32_t k) { return self->labels[static_cast<int32_t>(k)].ptr(); }

// A civilization's (RACE record's) name for the screen, its noun, and for
// the order, its name.
int32_t civilization_count() { return civ3::the_scenario().civilization_count; }

// The originals' strcpy into temp_str, and strcat onto it.
void to_temp(std::string_view src) { civ3::temp_str().assign(src); }

void style(Surface* surface, uint32_t color) {
	surface->Surface::set_style0(color, 0xffffffffu, 2, 2);
}
void set_font(Surface* surface, DrawingFont* font) {
	surface->Surface::set_font(font, nullptr, nullptr, nullptr);
}
DrawingFont* font(uint32_t size, uint32_t style_bits = 0) {
	return civ3::ui::font_get(static_cast<int32_t>(size), static_cast<int32_t>(style_bits));
}
// temp_str drawn at (x, y), in the surface's font or in `with`.
void draw_temp(Surface* surface, int32_t x, int32_t y) {
	surface->Surface::draw_text(civ3::temp_str().ptr(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(civ3::temp_str().size()));
}
void draw_temp_with(Surface* surface, DrawingFont* with, int32_t x, int32_t y) {
	surface->Surface::draw_text_at(with, civ3::temp_str().ptr(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(civ3::temp_str().size()));
}

void refresh(HallOfFame* self) { static_cast<::civ3::Window*>(self)->refresh(); }
// The form closed as its button, its key and its corner close it.
void close(HallOfFame* self) {
	static_cast<::civ3::Window*>(self)->end_modal();
	static_cast<::civ3::Window*>(self)->close();
}

// The nodes of a list from its first, counted with its cursor, which ends
// at none.
int32_t count_nodes(HighScoreList* list) {
	int32_t n = 0;
	list->cursor = list->first;
	while (list->cursor) {
		++n;
		list->cursor = list->cursor->next;
	}
	return n;
}

// The text order of the comparisons: strcmp's, as -1, 0 or 1.
int32_t compare_text(const char* a, const char* b) {
	const int r = cstr::view(a).compare(cstr::view(b));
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
int32_t order(Column column, const void* a_at, const void* b_at) {
	HighScore* a = (*reinterpret_cast<HighScore**>(const_cast<void*>(a_at)));
	const auto b = [&]() -> HighScore* { return (*reinterpret_cast<HighScore**>(const_cast<void*>(b_at))); };
	const auto by_text = [&](auto text_of) {
		const std::string a_text(text_of(a));
		const std::string b_text(text_of(b()));
		// The original spells each text into a 0x48-byte stack buffer, which an
		// edited name or label can overrun; size to fit the whole expanded text.
		std::string first(a_text.size() * 2 + 1, '\0');
		std::string second(b_text.size() * 2 + 1, '\0');
		ui::spell_out_umlauts(first.data(), a_text.c_str());
		ui::spell_out_umlauts(second.data(), b_text.c_str());
		return compare_text(first.c_str(), second.c_str());
	};
	switch (column) {
	case Column::score: return sign(b()->score, a->score);
	case Column::difficulty:
		if (const int32_t r = sign(b()->difficulty, a->difficulty)) return r;
		return sign(b()->score, a->score);
	case Column::name:
		if (const int32_t r = by_text([](HighScore* s) { return s->name_text(); })) return r;
		return sign(b()->score, a->score);
	case Column::civilization:
		if (const int32_t r = by_text([&](HighScore* s) {
			    return civ3::cstr::view(civ3::scenario::civilization(civ3::game_state, s->race)->get_name());
		    }))
			return r;
		return sign(b()->score, a->score);
	case Column::victory:
		if (const int32_t r = by_text([&](HighScore* s) {
			    return civ3::cstr::view(label(&the_hall_of_fame(), HallOfFame::first_victory + static_cast<uint32_t>(s->victory)));
		    }))
			return r;
		if (const int32_t r = sign(a->won, b()->won)) return r;
		return sign(b()->score, a->score);
	}
	return 0;
}

} // namespace

} // namespace civ3::hall_of_fame

bool civ3::HallOfFame::set_up() {
	HallOfFame* self = this;
	ZeroFilled<Surface> surface_storage;
	Surface* surface = surface_storage.get();
	ZeroFilled<TextReader> reader_storage;
	TextReader* reader = reader_storage.get();
	Scenario* scenario = &the_scenario();
	char* const art =
	    scenario->resolve(civ3::game_state, ::source_literals::str_hall_of_fame_background.ptr(), true);
	surface->Surface::read_pcx(art, nullptr, 0, 0x100, 2);
	self->background.from_surface(surface, 0, 0, static_cast<uint32_t>(hall_of_fame::width), static_cast<uint32_t>(hall_of_fame::height), 1, 1);
	const int32_t sw = civ3::the_scenario().screen_width, sh = civ3::the_scenario().screen_height;
	static_cast<civ3::Form*>(self)->Form::create(static_cast<uint32_t>((sw - hall_of_fame::width) / 2), static_cast<uint32_t>((sh - hall_of_fame::height) / 2), static_cast<uint32_t>(hall_of_fame::width), static_cast<uint32_t>(hall_of_fame::height), nullptr, 0x20, static_cast<civ3::Window*>(&civ3::the_main_screen()), nullptr, nullptr);
	civ3::engine::window_set_host(static_cast<civ3::Window*>(self));
	static_cast<civ3::Window*>(self)->Window::show();
	civ3::engine::window_set_host(static_cast<civ3::Window*>(&civ3::the_main_screen()));
	static_cast<civ3::Window*>(&civ3::the_main_screen())->Window::show();
	for (uint32_t k = 0; k < HallOfFame::label_count; ++k) (*reinterpret_cast<uint8_t*>(hall_of_fame::label(self, k))) = 0;
	reader->init(HallOfFame::label_size);
	const char* const labels_file(::civ3::image_strings::labels_file());
	char* const labels = scenario->resolve(civ3::game_state, labels_file, true);
	if (reader->open(labels, ::source_literals::str_hall_of_fame_win.ptr()) == 0)
		for (uint32_t k = 0; k < HallOfFame::label_count; ++k) {
			char* const line = reader->read_line();
			platform::cp1252::copy_bounded(civ3::host_buffer(hall_of_fame::label(self, k)), civ3::host_text(line), HallOfFame::label_size);
		}
	reader->close();
	surface->Surface::release_surface();
	self->all_checked = 0;
	self->cleared = 0;
	Button* button = &self->button;
	Sprite* close_sprite = &close_button_sprites()[0];
	button->create_button(static_cast<const char*>(nullptr), 0, hall_of_fame::button_x, hall_of_fame::button_y, int32_t{close_sprite->width}, int32_t{close_sprite->height}, self, 0u);
	button->images[0] = close_sprite;
	button->images[1] = &close_button_sprites()[1];
	button->images[2] = &close_button_sprites()[2];
	Surface* part = self;
	for (int32_t k = 0; k < hall_of_fame::civilization_count() - 1; ++k) {
		HallRect* box = &self->civilizations[k];
		box->left = hall_of_fame::civilization_x(k);
		const char* const name = (civ3::scenario::civilization(civ3::game_state, k + 1))->get_noun();
		box->right = static_cast<int32_t>(part->Surface::text_width(name)) + box->left;
		box->top = hall_of_fame::civilization_y(k);
		box->bottom = hall_of_fame::civilization_y(k) + hall_of_fame::civilizations_row;
	}
	for (uint32_t k = 0; k < HallOfFame::head_count; ++k) {
		const int32_t h = static_cast<int32_t>(part->Surface::baseline_height());
		const int32_t w = static_cast<int32_t>(part->Surface::text_width(hall_of_fame::label(self, HallOfFame::first_head + k)));
		HallRect* head = &self->heads[k];
		head->left = hall_of_fame::head_x[k];
		head->top = hall_of_fame::heads_y;
		head->right = w + hall_of_fame::head_x[k];
		head->bottom = h + hall_of_fame::heads_y;
	}
	const auto set = [](HallRect* r, int32_t left, int32_t top, int32_t right, int32_t bottom) {
		r->left = left;
		r->right = right;
		r->top = top;
		r->bottom = bottom;
	};
	set(&self->check_box, hall_of_fame::check_x, hall_of_fame::check_y, 0x27e, 0x72);
	set(&self->close_box, 0x2da, 0x16, 0x34c, 0x66);
	self->column = 0;
	self->reversed = 0;
	self->read_scores();
	return true;
}

void civ3::HallOfFame::show() {
	HallOfFame* self = this;
	self->set_up();
	ui::window_open(static_cast<Window*>(self), 0u);
	civ3::ui::close_popups(0);
	static_cast<::civ3::Window*>(self)->run(0, 0, 0);
}

void civ3::HallOfFame::paint() {
	HallOfFame* self = this;
	Surface* surface = self ? static_cast<Surface*>(&*self) : nullptr;
	the_line_renderer().init(surface);
	static_cast<civ3::Form*>(self)->Form::clear(hall_of_fame::white);
	self->background.draw(surface, 0, 0, nullptr);
	self->draw_title();
	self->draw_civilizations();
	self->draw_table();
	// The original's tail jump to the button's draw.
	static_cast<::civ3::Window*>(&self->button)->refresh();
}

void civ3::HallOfFame::draw_title() {
	HallOfFame* self = this;
	Surface* surface = self;
	civ3::Clip rect_storage{};
	civ3::Clip* rect = &rect_storage;
	hall_of_fame::set_font(surface, hall_of_fame::font(0x18));
	hall_of_fame::style(surface, hall_of_fame::black);
	hall_of_fame::to_temp(hall_of_fame::label(self, HallOfFame::title));
	rect->left = 0xf7;
	rect->top = 0x1a;
	rect->right = 0x309;
	rect->bottom = 0x34;
	civ3::engine::text_spread(civ3::temp_str().ptr(), HallOfFame::label_size, 0x20, 2);
	surface->Surface::draw_text_in_rect(civ3::temp_str().ptr(), rect, static_cast<uint32_t>(civ3::temp_str().size()));
	Sprite* check = &check_box_sprites()[self->all_checked ? 2 : 0];
	check->draw(surface, static_cast<uint32_t>(hall_of_fame::check_x), static_cast<uint32_t>(hall_of_fame::check_y), nullptr);
	hall_of_fame::style(surface, hall_of_fame::black);
	hall_of_fame::to_temp(hall_of_fame::label(self, HallOfFame::check_box_label));
	hall_of_fame::draw_temp_with(surface, hall_of_fame::font(0xc), hall_of_fame::check_label_x, hall_of_fame::check_label_y);
}

void civ3::HallOfFame::draw_civilizations() {
	HallOfFame* self = this;
	Surface* surface = self;
	hall_of_fame::to_temp(hall_of_fame::label(self, HallOfFame::civilizations_head));
	civ3::temp_append(::civ3::source_literals::str_space.ptr());
	hall_of_fame::style(surface, hall_of_fame::black);
	hall_of_fame::set_font(surface, hall_of_fame::font(0xe));
	hall_of_fame::draw_temp(surface, 0xc5, 0x64);
	hall_of_fame::style(surface, hall_of_fame::black);
	hall_of_fame::set_font(surface, hall_of_fame::font(0xc));
	for (int32_t k = 0; k < hall_of_fame::civilization_count() - 1; ++k) {
		const uint32_t color = self->hovered == k                      ? hall_of_fame::hovered_color
		                       : self->shown_civilizations[k] != 0 ? hall_of_fame::chosen_color
		                                                                 : hall_of_fame::black;
		hall_of_fame::style(surface, color);
		civ3::temp_str()[0] = 0;
		civ3::temp_append((civ3::scenario::civilization(civ3::game_state, k + 1))->get_noun());
		hall_of_fame::draw_temp(surface, hall_of_fame::civilization_x(k), hall_of_fame::civilization_y(k));
	}
}

void civ3::HallOfFame::draw_table() {
	HallOfFame* self = this;
	Surface* surface = self;
	LineRenderer* gl = &the_line_renderer();
	self->draw_heads();
	DrawingFont* rows_font = hall_of_fame::font(0xc);
	self->fill_shown();
	HighScoreList* shown = &self->shown;
	int32_t rows = hall_of_fame::count_nodes(shown);
	if (rows < hall_of_fame::most_rows) rows = hall_of_fame::count_nodes(shown);
	else rows = hall_of_fame::most_rows;
	hall_of_fame::set_font(surface, rows_font);
	shown->cursor = shown->first;
	int32_t y = hall_of_fame::first_row;
	for (int32_t rank = 1; rank < rows + 1; ++rank, y += hall_of_fame::row_step, shown->cursor = shown->cursor->next) {
		HighScore* s = shown->cursor;
		if (s->race >= hall_of_fame::civilization_count()) continue;
		gl->set_opacity(0x80);
		gl->set_line_width(6);
		biq::Civilization* civ = civ3::scenario::civilization(civ3::game_state, s->race);
		gl->set_color(civ->civ_color(int32_t{civ->unique_colour}));
		for (const int32_t below : {-6, 0, 6, 0xc})
			gl->draw_line(0xb2, static_cast<uint32_t>(y + below), 0x34a, static_cast<uint32_t>(y + below));
		const int32_t text_y = y - 3;
		crt::write_decimal(civ3::temp_str().ptr(), rank);
		civ3::temp_append(hall_of_fame::label(self, HallOfFame::rank_suffix));
		hall_of_fame::draw_temp_with(surface, rows_font, hall_of_fame::rank_x, text_y);
		crt::write_decimal(civ3::temp_str().ptr(), s->score);
		hall_of_fame::draw_temp_with(surface, rows_font, hall_of_fame::head_x[0], text_y);
		hall_of_fame::to_temp(s->name_text());
		surface->Surface::draw_wrapped_at(civ3::temp_str().ptr(), static_cast<uint32_t>(hall_of_fame::head_x[1]), static_cast<uint32_t>(text_y), static_cast<uint32_t>(hall_of_fame::name_width));
		civ3::temp_str()[0] = 0;
		civ3::temp_append(civ->get_noun());
		hall_of_fame::draw_temp_with(surface, rows_font, hall_of_fame::head_x[2], text_y);
		hall_of_fame::to_temp(civ3::the_scenario().difficulties[s->difficulty].name.ptr());
		hall_of_fame::draw_temp_with(surface, rows_font, hall_of_fame::head_x[3], text_y);
		hall_of_fame::to_temp(hall_of_fame::label(self, HallOfFame::first_victory + static_cast<uint32_t>(s->victory)));
		if (s->won == 0 || s->won == 1) {
			civ3::temp_append(::civ3::source_literals::str_space.ptr());
			civ3::temp_append(hall_of_fame::label(self, s->won ? HallOfFame::win : HallOfFame::loss));
		}
		hall_of_fame::draw_temp_with(surface, rows_font, hall_of_fame::head_x[4], text_y);
	}
}

void civ3::HallOfFame::draw_heads() {
	HallOfFame* self = this;
	Surface* surface = self;
	// A font asked for and not used.
	hall_of_fame::font(0xc, 4);
	hall_of_fame::style(surface, hall_of_fame::chosen_color);
	hall_of_fame::to_temp(hall_of_fame::label(self, HallOfFame::rank_head));
	hall_of_fame::draw_temp(surface, hall_of_fame::rank_x, hall_of_fame::heads_y);
	for (uint32_t k = 0; k < HallOfFame::head_count; ++k) {
		const bool hovered = self->hovered == HallOfFame::head(static_cast<int32_t>(k));
		const bool chosen = self->column == static_cast<int32_t>(k);
		uint32_t color;
		if (k < 3) color = hovered ? hall_of_fame::hovered_color : chosen ? hall_of_fame::chosen_color : hall_of_fame::black;
		else if (hovered) color = civ3::engine::color_from_rgb(0xb4, 0x5e, 0);
		else if (chosen) color = civ3::engine::color_from_rgb(0, 0x73, 0xb9);
		else color = civ3::engine::color_from_rgb(0, 0, 0);
		hall_of_fame::style(surface, color);
		hall_of_fame::to_temp(hall_of_fame::label(self, HallOfFame::first_head + k));
		if (k < 3) hall_of_fame::draw_temp(surface, hall_of_fame::head_x[k], hall_of_fame::heads_y);
		else ui::surface_draw_string(surface, static_cast<const char*>(civ3::temp_str().ptr()), hall_of_fame::head_x[k], hall_of_fame::heads_y);
	}
	hall_of_fame::style(surface, civ3::engine::color_from_rgb(0, 0, 0));
}

void civ3::HallOfFame::fill_shown() {
	HallOfFame* self = this;
	HighScoreList* scores = &self->scores, *shown = &self->shown;
	int32_t n = hall_of_fame::count_nodes(scores);
	scores->cursor = scores->first;
	shown->cursor = shown->first;
	while (shown->cursor) {
		shown->cursor = shown->cursor->next;
		if (HighScore* first = shown->first) first->delete_with(1);
		shown->first = shown->cursor;
	}
	const auto checked = [&] {
		int32_t k = 0;
		for (uint32_t i = 0; i < 32; ++i)
			if (self->shown_civilizations[i]) ++k;
		return k;
	};
	if (checked() != 0 && checked() != 32) {
		// Each score of a civilization checked: box k is RACE record k + 1's.
		for (; n > 0; --n) {
			for (int32_t k = 0; k < 32; ++k)
				if (k + 1 == scores->cursor->race && self->shown_civilizations[k])
					shown->insert(scores->cursor);
			scores->cursor = scores->cursor->next;
		}
	} else {
		for (; n > 0; --n) {
			shown->insert(scores->cursor);
			scores->cursor = scores->cursor->next;
		}
	}
	shown->sort(int32_t{self->column}, int32_t{self->reversed});
}

void civ3::HighScoreList::insert(HighScore* from) {
	HighScoreList* list = this;
	HighScore* node = static_cast<HighScore*>(crt::operator_new(uint32_t{sizeof(HighScore)}));
	if (node) {
		new (node) HighScore;
		// strcpy of the name. One of 0x100 bytes without a NUL, from an edited
		// file's name of 0x100 bytes or more (read_scores), runs the
		// original's on into the numbers after it to their first zero byte,
		// and the copies below write them again: the whole field stays.
		if (from->name.view().size() < from->name.capacity) node->name.assign(from->name.view());
		else node->name = from->name;
		node->race = from->race;
		node->victory = from->victory;
		node->score = from->score;
		node->difficulty = from->difficulty;
		node->won = from->won;
		node->next = 0;
	}
	if (!list->first) {
		list->first = node;
		return;
	}
	// The place before the first of a score not above the new one's.
	HighScore* before = nullptr;
	list->cursor = list->first;
	do {
		if (list->cursor->score <= node->score) break;
		before = list->cursor;
		list->cursor = list->cursor->next;
	} while (list->cursor);
	if (!before) {
		node->next = list->cursor;
		list->first = node;
		return;
	}
	if (list->cursor) node->next = list->cursor;
	before->next = node;
}

void civ3::HighScoreList::sort(int32_t column, int32_t reversed) {
	HighScoreList* list = this;
	int32_t n = 0;
	if (!list->first) return;
	for (HighScore* s = list->first; s; s = s->next) ++n;
	if (n <= 0) return;
	HighScore** const nodes = static_cast<HighScore**>(crt::operator_new(static_cast<uint32_t>(n) * sizeof(HighScore*)));
	int32_t k = 0;
	for (HighScore* s = list->first; s; s = s->next) (*(nodes + k++)) = s;
	const crt::SortCompare orders[5][2] = {
	    {crt::SortCompare(&hall_of_fame::order_score), crt::SortCompare(&hall_of_fame::order_score_reverse)},
	    {crt::SortCompare(&hall_of_fame::order_name), crt::SortCompare(&hall_of_fame::order_name_reverse)},
	    {crt::SortCompare(&hall_of_fame::order_civilization), crt::SortCompare(&hall_of_fame::order_civilization_reverse)},
	    {crt::SortCompare(&hall_of_fame::order_difficulty), crt::SortCompare(&hall_of_fame::order_difficulty_reverse)},
	    {crt::SortCompare(&hall_of_fame::order_victory), crt::SortCompare(&hall_of_fame::order_victory_reverse)},
	};
	if (static_cast<uint32_t>(column) <= 4) crt::qsort(nodes, static_cast<uint32_t>(k), sizeof(HighScore*), orders[column][reversed != 0]);
	HighScore* last = (*nodes);
	list->first = last;
	list->cursor = last;
	for (int32_t i = 1; i < k; ++i) {
		last->next = (*(nodes + i));
		last = (*(nodes + i));
	}
	last->next = nullptr;
	crt::operator_delete(nodes);
}

uint32_t civ3::HallOfFame::tick() {
	HallOfFame* self = this;
	if (self->all_checked || self->cleared) hall_of_fame::refresh(self);
	return 1;
}

void civ3::HallOfFame::command(int32_t) { hall_of_fame::close(this); }

void civ3::HallOfFame::move(int32_t x, int32_t y) {
	HallOfFame* self = this;
	bool over = false;
	// The mouse over `what`: whether that is new.
	const auto hover = [&](int32_t what) {
		self->hovered = what;
		over = true;
		if (self->last_hovered == what) return false;
		self->last_hovered = what;
		return true;
	};
	for (int32_t k = 0; k < 32; ++k) {
		if (self->civilizations[k].contains(x, y) && hover(k)) {
			if (civ3::engine::feedback_on()) civ3::engine::feedback_play(::civ3::source_literals::str_mouseoverleft.ptr());
			hall_of_fame::refresh(self);
		}
		const int32_t head = HallOfFame::head(k);
		if (head > HallOfFame::head(5) && self->heads[k].contains(x, y) && hover(head)) {
			if (civ3::engine::feedback_on()) civ3::engine::feedback_play(::civ3::source_literals::str_mouseoverleft.ptr());
			hall_of_fame::refresh(self);
		}
	}
	if (!over) {
		self->hovered = HallOfFame::nothing;
		if (self->last_hovered != HallOfFame::nothing) {
			self->last_hovered = HallOfFame::nothing;
			hall_of_fame::refresh(self);
		}
	}
}

void civ3::HallOfFame::left_down(int32_t x, int32_t y) {
	HallOfFame* self = this;
	for (int32_t k = 0; k < 32; ++k) {
		if (self->civilizations[k].contains(x, y)) {
			civ3::game::play_sound_effect(civ3::game_state, 0x19);
			uint8_t& checked = self->shown_civilizations[k];
			checked = static_cast<uint8_t>(checked == 0);
			// The check box's state, meant to say whether every box is
			// checked: the original tests the box clicked, once for each
			// civilization (0x0053fe30 to 0x0053fe49), so it ends as that
			// box's.
			self->all_checked = 1;
			for (int32_t i = 0; i < hall_of_fame::civilization_count(); ++i)
				if (!checked) self->all_checked = 0;
			hall_of_fame::refresh(self);
		} else if (k < 5 && self->heads[k].contains(x, y)) {
			if (self->column == k) {
				self->reversed = self->reversed == 0;
			} else {
				self->column = k;
				self->reversed = 0;
			}
			civ3::game::play_sound_effect(civ3::game_state, 0x19);
			hall_of_fame::refresh(self);
		}
	}
	if (self->close_box.contains(x, y)) {
		civ3::game::play_sound_effect(civ3::game_state, 1);
		hall_of_fame::close(self);
		static_cast<civ3::Form*>(self)->Form::reset_form();
		return;
	}
	if (!self->check_box.contains(x, y)) return;
	civ3::game::play_sound_effect(civ3::game_state, 0xd);
	const bool all = self->all_checked != 0;
	std::memset(raw_bytes(&self->shown_civilizations), all ? 0 : 1, 32);
	self->cleared = all ? 1 : 0;
	self->all_checked = all ? 0 : 1;
	self->checked_at = platform::timer::milliseconds();
	hall_of_fame::refresh(self);
}

std::string civ3::HighScore::name_text() const {
	return civ3::TextRead()
	    .from(name)
	    .from(race)
	    .from(score)
	    .from(difficulty)
	    .from(victory)
	    .from(won)
	    .take();
}

// The scalar deleting destructors of a high score (its vtable's slot 0)
// and of a list, which deletes its scores.
void civ3::HighScore::delete_with(uint32_t a0) {
	HighScore* self = this;
	uint8_t flags = static_cast<uint8_t>(a0);
	self->~HighScore();
	if (flags & 1) crt::operator_delete(self);
}

civ3::HighScoreList::HighScoreList() {
	first = 0;
	cursor = 0;
}
// Each score deleted, from the first.
civ3::HighScoreList::~HighScoreList() {
	HighScoreList* self = this;
	self->cursor = self->first;
	while (self->cursor) {
		self->cursor = self->cursor->next;
		if (HighScore* first = self->first) first->delete_with(1);
		self->first = self->cursor;
	}
}
void civ3::HighScoreList::delete_with(uint32_t a0) {
	HighScoreList* self = this;
	uint8_t flags = static_cast<uint8_t>(a0);
	self->~HighScoreList();
	if (flags & 1) crt::operator_delete(self);
}

namespace civ3::hall_of_fame {

int32_t order_score(const void* a, const void* b) { return order(Column::score, a, b); }
int32_t order_score_reverse(const void* a, const void* b) { return order(Column::score, b, a); }
int32_t order_name(const void* a, const void* b) { return order(Column::name, a, b); }
int32_t order_name_reverse(const void* a, const void* b) { return order(Column::name, b, a); }
int32_t order_civilization(const void* a, const void* b) { return order(Column::civilization, a, b); }
int32_t order_civilization_reverse(const void* a, const void* b) {
	return order(Column::civilization, b, a);
}
int32_t order_difficulty(const void* a, const void* b) { return order(Column::difficulty, a, b); }
int32_t order_difficulty_reverse(const void* a, const void* b) { return order(Column::difficulty, b, a); }
int32_t order_victory(const void* a, const void* b) { return order(Column::victory, a, b); }
int32_t order_victory_reverse(const void* a, const void* b) { return order(Column::victory, b, a); }

} // namespace civ3::hall_of_fame

namespace civ3::ui {

uint32_t surface_draw_string(Surface* self, const char* text, int32_t x, int32_t y) {
	if (!text) return static_cast<uint32_t>(x);
	return self->Surface::draw_text(text, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(std::strlen(text)));
}

char* spell_out_umlauts(char* to, const char* from) {
	char* at = to;
	for (const char* s = from; const uint8_t ch = (*reinterpret_cast<const uint8_t*>(s)); s += 1) {
		const char* spelt = ch == 0xdf ? "ss" : ch == 0xe4 ? "ae" : ch == 0xf6 ? "oe" : ch == 0xfc ? "ue" : nullptr;
		if (spelt) {
			(*reinterpret_cast<uint8_t*>(at)) = static_cast<uint8_t>(spelt[0]);
			at += 1;
			(*reinterpret_cast<uint8_t*>(at)) = static_cast<uint8_t>(spelt[1]);
		} else {
			(*reinterpret_cast<uint8_t*>(at)) = ch;
		}
		at += 1;
	}
	(*reinterpret_cast<uint8_t*>(at)) = 0;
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

// fscanf(f, "%s %d %d %d %d %d\n", name, ...) (0x00540820's call): the name's
// bytes as they are read, its terminator, and each number into its target,
// up to the first that does not convert or the stream's end; what is not
// read keeps what it held.
// The scores' writer puts a leader's name of at most 0x27 bytes, so a word
// that does not fit the name's 0x104 bytes is no file the game wrote: the
// original reads the rest on over its frame, and the rewrite keeps the
// word's first 0x103 bytes and reads the rest of it without keeping it.
void read_score(uint32_t depth, civ3::CrtFile* f, civ3::FixedString<0x104>& name, std::initializer_list<int32_t*> targets) {
	namespace scan = crt::scan;
	scan::Stream in{depth, f};
	crt::lock_stream(f);
	struct Unlock {
				uint32_t depth;
		civ3::CrtFile* f;
		~Unlock() { crt::unlock_stream(f); }
	} unlock{depth, f};
	uint32_t at = 0;
	const scan::Read word = scan::word(in, [&](uint8_t b) {
		if (at + 1 < name.capacity) name[at++] = static_cast<char>(b);
	});
	if (!word.converted) return;
	name[at] = 0;
	if (word.ended) return;
	for (int32_t* target : targets) {
		scan::white(in);
		int32_t v;
		const scan::Read r = scan::decimal(in, v);
		if (!r.converted) return;
		*target = v;
		if (r.ended) return;
	}
	scan::white_at_end(in);
}

} // namespace

void civ3::HallOfFame::read_scores() {
	HallOfFame* hall = this;
	ZeroFilled<HighScore> entry_storage;
	civ3::FixedString<0x104> name_storage{};
	int32_t race_storage{};
	int32_t score_storage{};
	int32_t difficulty_storage{};
	int32_t victory_storage{};
	int32_t won_storage{};
	// The calls are below the original's frame, a dword deeper once the
	// file is open.
	constexpr uint32_t reading = 0x248;

	HighScore* entry = entry_storage.get();
	entry->name[0] = 0;
	entry->race = -1;
	entry->score = -1;
	entry->difficulty = -1;
	entry->victory = -1;
	entry->won = -1;
	entry->next = 0;
	// Both lists emptied, each node deleted through its vtable.
	for (HighScoreList* list : {&hall->scores, &hall->shown}) {
		list->cursor = list->first;
		while (list->cursor) {
			list->cursor = list->cursor->next;
			if (list->first) list->first->delete_with(1u);
			list->first = list->cursor;
		}
	}
	CrtFile* const f =
		crt::fopen(::source_literals::str_high_scores.ptr(), ::source_literals::str_read.ptr())
			;
	if (!f || crt::at_eof(f)) return;

	int32_t& race = race_storage, &score = score_storage,
	                     &difficulty = difficulty_storage, &victory = victory_storage,
	                     &won = won_storage;
	do {
		read_score(reading, f, name_storage, {&race, &score, &difficulty, &victory, &won});
		std::string decoded(name_storage.view());
		for (char& ch : decoded)
			if (ch == '_') ch = ' ';
		name_storage.assign(decoded);
		// strcpy of the name's up to 0x103 bytes into the entry's 0x100: a
		// longer name's last bytes and NUL fall on race, which is set next.
		if (decoded.size() < entry->name.capacity) entry->name.assign(decoded);
		else std::memcpy(entry->name.data(), decoded.data(), entry->name.capacity);
		entry->race = race;
		entry->score = score;
		entry->difficulty = difficulty;
		entry->victory = victory;
		entry->won = won;
		hall->scores.insert(entry);
	} while (!crt::at_eof(f));
}
