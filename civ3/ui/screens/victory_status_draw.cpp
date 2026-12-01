// The victory status screen's drawing and its first page, the victory
// conditions (civ3/include/civ3/ui/victory_status.h).

#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/exe_names.h"

namespace {
namespace source_literals {

CIV3_STRING(str_city_of_civ, "%s(%s)");

} // namespace source_literals
} // namespace

#include "civ3/ui/victory_status.h"
#include "civ3/ui/governor.h"

#include "civ3/crt/format.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/engine/window.h"
#include "civ3/globals.h"
#include "civ3/text.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/net/screens.h"
#include "civ3/ui/state.h"
#include "civ3/ui/victory_status_text.h"
#include "civ3/game/state.h"
#include "civ3/net/state.h"

namespace civ3::ui {

namespace {

CIV3_GLOBAL(victory_row_count, victory_status_count, int32_t);

using namespace victory_text;

// The colour of the text, black, with no shadow (Surface::set_style0's).
constexpr uint32_t black = 0x80000000u;

// The background's place: the screen's middle less the art's, each halved
// on its own as the drawings do (the set-up halves the difference).
int32_t centred(int32_t screen, int32_t art) { return screen / 2 - art / 2; }

// The id of the player at index `k`, read where players_id has it, as the
// counts' loops read it for each of the 37 entries (0x005441d1, 0x00543560,
// 0x00543c3d): for the alliances' entries, past the players' 32, it is a
// dword of what follows them, bytes 0x14 to 0x17 of saved_search_folder
// (0x00a94b20) and four of the governor (0x00a95910), which the file
// dialogs and the governor set. Whether its bit is among the players in
// the game decides whether an alliance can be the leading rival; the
// rewrite reads them as the original does.
int32_t rival_player_bit(int32_t k) {
	if (k < int32_t{Player::count}) return civ3::player(civ3::game_state, k)->id;
	Governor* g = &the_governor();
	// The bit test uses only the low five bits of each original dword.
	switch (k - Player::count) {
	case 0: return static_cast<uint8_t>(saved_search_folder()[0x14]);
	case 1: return static_cast<uint8_t>(g->texts[6][0xa4]);
	case 2: return g->general_pickers[0].popup.clip_area.right;
	case 3: return g->general_pickers[0].field.frame_dark;
	default: {
		const auto callback = g->general_pickers[1].popup.cancel_button
		                          .input_callbacks[0];
		return callback ? int32_t(function_identity(callback) & 31) : 0;
	}
	}
}

// Whether the leaders' loops count entry k: in the game by its id, not the
// screen player's own nor its entry, and the screen player has met it (an
// alliance's always).
bool rival(int32_t k, int32_t mine) {
	const int32_t sp = civ3::screen_player();
	if (!civ3::game::player_in_game(civ3::game_state, rival_player_bit(k)) || k == mine || k == sp) return false;
	return k >= int32_t{alliance_base} || (civ3::player(civ3::game_state, sp)->contact[k] & 1);
}

// A count of each entry (the players', then the alliances').
using Values = int32_t*;

// The texts of a row, on the screen's surface, each with its length.
struct Writer {
		uint32_t depth;
	Surface* surface;
	char* buffer;

	char* text(uint32_t offset) const { return civ3::labels::get(civ3::game_state, offset); }
	void at(DrawingFont* font, const char* t, int32_t x, int32_t y) {
		surface->Surface::draw_text_at(font, t, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(std::strlen(t)));
	}
	void centred_in(DrawingFont* font, const char* t, int32_t x, int32_t y, int32_t width) {
		surface->Surface::draw_text_centered_in(static_cast<DrawingFont*>(font), t, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(width), static_cast<uint32_t>(std::strlen(t)));
	}
	void right_with(DrawingFont* font, const char* t, int32_t x, int32_t y) {
		surface->Surface::draw_text_right_with_font(font, t, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(std::strlen(t)));
	}
	void right(const char* t, int32_t x, int32_t y) {
		surface->Surface::draw_text_right(t, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(std::strlen(t)));
	}
	void plain(const char* t, int32_t x, int32_t y) {
		surface->Surface::draw_text(t, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(std::strlen(t)));
	}
	// A label, where the text buffer has its text.
	void label_at(DrawingFont* font, uint32_t offset, int32_t x, int32_t y) {
		if (char* const t = text(offset)) at(static_cast<DrawingFont*>(font), t, x, y);
	}
	void label_right(uint32_t offset, int32_t x, int32_t y) {
		if (char* const t = text(offset)) right(t, x, y);
	}
	void label_plain(uint32_t offset, int32_t x, int32_t y) {
		if (char* const t = text(offset)) plain(t, x, y);
	}
	// A number, sprintf's "%d" into the buffer, at the right.
	void number(int32_t v, int32_t x, int32_t y) {
		crt::format(buffer, ::civ3::source_literals::str_number.ptr(), v);
		right(buffer, x, y);
	}
	// An entry's name: its alliance's (from 32) or its player's.
	char* entry_name(int32_t k) const {
		if (k >= int32_t{alliance_base}) return alliance_name(k - int32_t{alliance_base});
		return civ3::player(civ3::game_state, k)->civ_formal_name(civ3::game_state);
	}
	// The leading rival's name and value, where there is one.
	void rival_columns(const Values& values, int32_t best, int32_t y, int32_t left) {
		if (best <= 0) return;
		if (char* const name = entry_name(best)) plain(name, left + 0x2b9, y);
		number(values[best], left + 0x3a4, y);
	}
};

// The percentage of `part` in `whole` (a float of the count): the quotient
// times 100.0f, truncated.
int32_t percent(int32_t part, float whole) {
	const double v = (static_cast<double>(part) / static_cast<double>(whole)) *
	                 static_cast<double>(::civ3::source_literals::float_100.get());
	return civ3::ftol(v);
}

} // namespace
} // namespace civ3::ui

void civ3::VictoryStatus::leaders(int32_t* values, int32_t* mine, int32_t* best, bool alliances) {
	const int32_t sp = civ3::screen_player();
	const ui::Values v = values;
	int32_t& own = (*mine), &lead = (*best);
	own = -1;
	lead = -1;
	if (alliances && ui::alliances_win()) {
		for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
			Player* pl = civ3::player(civ3::game_state, p);
			if (!civ3::game::player_in_game(civ3::game_state, pl->id)) continue;
			const int32_t a = ui::alliance_of(pl->race);
			if (a) {
				if (p == sp) own = a + int32_t{ui::alliance_base};
				v[static_cast<int32_t>(static_cast<uint32_t>(a) + ui::alliance_base)] += v[p];
				v[p] = -1;
			} else if (p == sp) {
				own = p;
			}
		}
	} else {
		own = sp;
	}
	for (int32_t k = 1; k < int32_t{ui::entry_count}; ++k) {
		if (!ui::rival(k, own)) continue;
		const int32_t value = v[k];
		if (value > 0 && (lead == -1 || v[lead] < value)) lead = k;
	}
}

void civ3::VictoryStatus::draw_domination(int32_t* y_at, int32_t line, int32_t left, int32_t) {
	VictoryStatus* self = this;
	int32_t& y = (*y_at);
	// The buffer of its numbers, in the original's frame; the calls below.
	constexpr uint32_t depth = 0x258;
	civ3::FixedString<0x100> w_storage{};
	ui::Writer w{depth, self, w_storage.ptr()};
	const int32_t sp = civ3::screen_player();
	int32_t people[ui::entry_count] = {}, land[ui::entry_count] = {};
	int32_t all_people = 0, all_land = 0, mine = 0;
	const bool alliances = ui::alliances_win();
	// The land of each territory, a lake counting as land.
	Map* map = &the_map();
	for (int32_t t = 0; t < map->tile_count; ++t) {
		const auto tile = [&] { return map->tile(civ3::game_state, t); };
		if (tile()->is_water() && tile()->terrain_type() != ui::lake) continue;
		const uint32_t owner = tile()->get_territory();
		++land[owner];
		++all_land;
	}
	IdList* cities = &the_city_list();
	for (int32_t k = 0; k <= cities->last; ++k) {
		City* city(static_cast<City*>(cities->object(k)));
		if (!city) continue;
		const int32_t size = city->population.size;
		people[city->owner] += size;
		all_people += size;
	}
	if (alliances) {
		for (int32_t p = 0; p < int32_t{Player::count}; ++p) {
			Player* pl = civ3::player(civ3::game_state, p);
			if (p == 0 || !civ3::game::player_in_game(civ3::game_state, pl->id)) {
				people[p] = -1;
				land[p] = -1;
				continue;
			}
			const int32_t a = ui::alliance_of(pl->race);
			if (!a) {
				if (p == sp) mine = p;
				continue;
			}
			if (p == sp) mine = a + int32_t{ui::alliance_base};
			people[a + int32_t{ui::alliance_base}] += people[p];
			land[a + int32_t{ui::alliance_base}] += land[p];
			people[p] = -1;
			land[p] = -1;
		}
	} else {
		mine = sp;
	}
	int32_t most_people = -1, most_land = -1;
	for (int32_t k = 1; k < int32_t{ui::entry_count}; ++k) {
		if (!ui::rival(k, mine)) continue;
		if (people[k] > 0 && (most_people == -1 || people[most_people] < people[k])) most_people = k;
		if (land[k] > 0 && (most_land == -1 || land[most_land] < land[k])) most_land = k;
	}

	Game* game = &the_game();
	w.label_at(self->label_font, ui::label::domination, left + 0xa7, y);
	y += line;
	// Each row: its label, the game's percentage to win, the screen
	// player's own, and the leading rival's.
	const auto row = [&](uint32_t what, uint32_t own, uint32_t condition, const int32_t* counts, int32_t total, int32_t most) {
		w.label_plain(what, left + 0xb1, y);
		w.number(game->unknown_340[static_cast<int32_t>(condition)], left + 0x1a6, y);
		w.label_plain(own, left + 0x1c4, y);
		const float whole = static_cast<float>(total);
		w.number(ui::percent(counts[mine], whole), left + 0x29b, y);
		if (most <= 0) return;
		if (char* const name = w.entry_name(most)) w.plain(name, left + 0x2b9, y);
		w.number(ui::percent(counts[most], whole), left + 0x3a4, y);
	};
	row(ui::label::world_area, ui::label::own_area, ui::domination_land, land, all_land, most_land);
	y += line;
	row(ui::label::world_population, ui::label::own_population, ui::domination_population, people, all_people, most_people);
	y += 2 * line;
}

void civ3::VictoryStatus::draw_culture(int32_t* y_at, int32_t line, int32_t left, int32_t) {
	VictoryStatus* self = this;
	int32_t& y = (*y_at);
	constexpr uint32_t depth = 0x2c8;
	civ3::FixedString<0x100> w_storage{};
	ui::Writer w{depth, self, w_storage.ptr()};
	const int32_t sp = civ3::screen_player();
	const bool alliances = ui::alliances_win();
	int32_t culture[ui::entry_count] = {};
	// The screen player's city of the most culture, and its rivals' that it
	// has met: the first of the list where every one has none.
	int32_t own_most = 0, rival_most = 0;
	City* own_city(0), *rival_city(0);
	IdList* cities = &the_city_list();
	for (int32_t k = 0; k <= cities->last; ++k) {
		City* city(static_cast<City*>(cities->object(k)));
		if (!city) continue;
		const int32_t owner = city->owner;
		const int32_t v = city->culture[owner];
		if (owner == sp) {
			if (v > own_most || !own_city) {
				own_most = v;
				own_city = city;
			}
		} else if ((v > rival_most || !rival_city) && (civ3::player(civ3::game_state, sp)->contact[owner] & 1)) {
			rival_most = v;
			rival_city = city;
		}
	}
	// The civilizations' culture, an alliance's its members' summed; the
	// screen player's entry even where it is out of the game.
	int32_t mine = 0;
	for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
		Player* pl = civ3::player(civ3::game_state, p);
		if (!civ3::game::player_in_game(civ3::game_state, pl->id) && p != sp) continue;
		if (p == sp) mine = p;
		const int32_t total = pl->culture.total;
		const int32_t a = alliances ? ui::alliance_of(pl->race) : 0;
		if (!a) {
			culture[p] = total;
			continue;
		}
		culture[a + int32_t{ui::alliance_base}] += total;
		if (p == sp) mine = a + int32_t{ui::alliance_base};
	}
	int32_t best = -1;
	for (int32_t k = 1; k < int32_t{ui::entry_count}; ++k) {
		if (!ui::rival(k, mine)) continue;
		if (culture[k] > 0 && (best == -1 || culture[best] < culture[k])) best = k;
	}

	Game* game = &the_game();
	w.label_at(self->label_font, ui::label::cultural, left + 0xa7, y);
	y += line;
	w.label_plain(ui::label::one_city, left + 0xb1, y);
	w.number(game->unknown_340[static_cast<int32_t>(ui::city_culture_to_win)], left + 0x1a6, y);
	if (own_city) {
		w.plain(own_city->name.ptr(), left + 0x1c4, y);
		w.number(own_most, left + 0x29b, y);
	}
	if (rival_city) {
		char* const civ = civ3::player(civ3::game_state, rival_city->owner)->civ_formal_name(civ3::game_state);
		crt::format(w.buffer, ::source_literals::str_city_of_civ.ptr(), crt::string_arg(rival_city->name.ptr()), crt::string_arg(civ));
		w.plain(w.buffer, left + 0x2b9, y);
		w.number(rival_most, left + 0x3a4, y);
	}
	y += line;
	w.label_plain(ui::label::entire_civilization, left + 0xb1, y);
	w.number(game->culture_to_win(civ3::game_state), left + 0x1a6, y);
	w.label_plain(ui::label::entire_civilization, left + 0x1c4, y);
	w.number(culture[mine], left + 0x29b, y);
	if (best > 0) {
		if (char* const name = w.entry_name(best)) w.plain(name, left + 0x2b9, y);
		w.number(culture[best], left + 0x3a4, y);
	}
	y += 2 * line;
}

namespace civ3::ui {

namespace {

// The first page (0x00544250), from the drawing's entry esp, where its tail
// jump enters it.
void draw_conditions(VictoryStatus* self) {
	// Its locals whose addresses go to callees, in the original's frame: the
	// leading rival and the screen player's entry, the row's y, the buffer
	// of the texts and numbers, and each victory's values; the calls below.
	constexpr uint32_t depth = 0x1d8;

	int32_t y_storage{};
	int32_t best_storage{};
	int32_t& best = best_storage, &y = y_storage;
	int32_t mine{};
	int32_t values_storage[entry_count]{};
	const Values values = values_storage;
	civ3::FixedString<0x100> w_storage{};
	Writer w{depth, self, w_storage.ptr()};
	const int32_t sp = civ3::screen_player();
	Player* own = civ3::player(civ3::game_state, sp);
	const bool alliances = alliances_win();
	const int32_t own_alliance = alliances ? alliance_of(own->race) : 0;
	const int32_t left = centred(civ3::the_scenario().screen_width, self->status_art.width);
	const int32_t top = centred(civ3::the_scenario().screen_height, self->status_art.height);
	DrawingFont* label_font = self->label_font;
	self->status_art.draw(w.surface, static_cast<uint32_t>(left), static_cast<uint32_t>(top), nullptr);
	if (char* const t = w.text(ui::label::title)) w.centred_in(self->title_font, t, left + 0x8e, top + 0x15, 0x258);
	w.surface->Surface::set_style0(black, ~0u, 2, 2);
	DrawingFont* default_font(0);
	w.surface->Surface::set_font(self->text_font, default_font, default_font, default_font);
	const int32_t line = static_cast<int32_t>(w.surface->Surface::line_height());

	// The header: the columns' titles, and the screen player's civilization
	// (with its alliance where the alliances win together).
	int32_t at_y = top + 0x82;
	w.label_at(label_font, ui::label::condition, left + 0xa7, at_y);
	if (char* const t = w.text(ui::label::to_win)) w.right_with(static_cast<DrawingFont*>(label_font), t, left + 0x1a6, at_y);
	char* const buffer = w.buffer;
	cstr::copy(buffer, cstr::view((own->civ_formal_name(civ3::game_state))));
	if (alliances && own_alliance) {
		cstr::append(buffer, ::civ3::source_literals::str_open_paren.get());
		cstr::append(buffer, cstr::view((alliance_name(own_alliance))));
		cstr::append(buffer, ::civ3::source_literals::str_close_paren.get());
	}
	w.centred_in(label_font, w.buffer, left + 0x1c4, at_y, 0xd7);
	if (char* const t = w.text(ui::label::rivals)) w.centred_in(label_font, t, left + 0x2b9, at_y, 0xeb);
	at_y += line;
	w.label_at(self->heading_font, ui::label::top_rival, left + 0x2b9, at_y);
	at_y += line;
	y = at_y;

	Game* game = &the_game();
	if (game->flags & allows_domination) self->draw_domination(&y, line, left, top);
	if (game->flags & allows_culture) self->draw_culture(&y, line, left, top);
	at_y = y;
	// Each player's value of a victory into `values`, by `of` for those in
	// the game, from player `first`; then the leaders.
	const auto fill = [&](int32_t first, auto of, bool with_alliances) {
		for (uint32_t k = 0; k < entry_count; ++k) values[k] = 0;
		for (int32_t p = first; p < int32_t{Player::count}; ++p) {
			Player* pl = civ3::player(civ3::game_state, p);
			if (civ3::game::player_in_game(civ3::game_state, pl->id)) values[p] = of(pl);
		}
		self->leaders(values, &mine, &best, with_alliances);
	};
	// The screen player's value: none where it has no entry (-1, out of the
	// game while the alliances win together), where the original reads out of
	// bounds below the values array.
	const auto own_value = [&] { return mine < 0 ? 0 : values[mine]; };
	// A victory's row: its name, the condition's label and value, the
	// screen player's label and value, and the leading rival's.
	const auto row = [&](uint32_t what, uint32_t condition, int32_t limit, uint32_t own_label) {
		w.label_at(label_font, what, left + 0xa7, at_y);
		w.label_right(condition, left + 0x174, at_y);
		w.number(limit, left + 0x1a6, at_y);
		w.label_plain(own_label, left + 0x1c4, at_y);
		w.number(own_value(), left + 0x29b, at_y);
		w.rival_columns(values, best, at_y, left);
	};

	if (!(game->flags & point_games)) {
		fill(1, [](Player* pl) { return civ3::ftol(static_cast<double>(pl->score)); }, true);
		w.label_at(label_font, ui::label::score_row, left + 0xa7, at_y);
		w.label_right(ui::label::tie_breaker, left + 0x1a6, at_y);
		w.label_plain(ui::label::current_score, left + 0x1c4, at_y);
		w.number(own_value(), left + 0x29b, at_y);
		w.rival_columns(values, best, at_y, left);
	} else {
		fill(1, [](Player* pl) { return pl->victory_points[0]; }, true);
		row(ui::label::points_row, ui::label::limit, game->victory_point_limit, ui::label::current_points);
	}
	at_y += 2 * line;

	if (game->flags & allows_space_race) {
		const int32_t parts = civ3::the_scenario().rules.spaceship_part_count;
		fill(0, [&](Player* pl) {
			int32_t built = 0;
			for (int32_t k = 0; k < civ3::the_scenario().rules.spaceship_part_count; ++k)
				if (pl->spaceship_parts[k] >= the_scenario().rules.spaceship_parts[k]) ++built;
			return built;
		}, false);
		row(ui::label::space_race, ui::label::parts_built, parts, ui::label::parts_built);
		at_y += 2 * line;
	}

	if (game->flags & allows_diplomatic) {
		w.label_at(label_font, ui::label::diplomatic, left + 0xa7, at_y);
		w.label_right(ui::label::elected, left + 0x1a6, at_y);
		w.label_plain(ui::label::united_nations_built_by, left + 0x2b9, at_y);
		// The first player in the game with the United Nations, or no one.
		best = -1;
		char* name = nullptr;
		bool found = false;
		for (int32_t p = 1; p < int32_t{Player::count} && !found; ++p) {
			Player* pl = civ3::player(civ3::game_state, p);
			if (!civ3::game::player_in_game(civ3::game_state, pl->id)) continue;
			if (!pl->count_wonders_with_flag(civ3::game_state, united_nations, nullptr)) continue;
			best = p;
			name = pl->civ_formal_name(civ3::game_state);
			found = true;
		}
		if (!found) name = w.text(ui::label::no_one);
		if (name) w.right(name, left + 0x3a4, at_y);
		at_y += 2 * line;
	}

	if (game->flags & allows_conquest) {
		w.label_at(label_font, ui::label::conquest, left + 0xa7, at_y);
		w.label_right(ui::label::eliminate, left + 0x1a6, at_y);
		w.label_plain(ui::label::rivals_alive, left + 0x2b9, at_y);
		// The rivals in the game, but the screen player's allies where the
		// scenario has alliances (whatever their victory).
		auto&& alive = victory_row_count();
		alive = 0;
		const int32_t ally = civ3::the_scenario().game_setup.has_alliances() ? alliance_of(own->race) : 0;
		for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
			Player* pl = civ3::player(civ3::game_state, p);
			if (!civ3::game::player_in_game(civ3::game_state, pl->id) || p == sp) continue;
			if (civ3::the_scenario().game_setup.has_alliances() && ally &&
			    alliance_of(pl->race) == ally)
				continue;
			alive += 1;
		}
		w.number(alive, left + 0x3a4, at_y);
		at_y += 2 * line;
	}

	w.label_at(label_font, ui::label::time_limits, left + 0xa7, at_y);
	at_y += 2 * line;

	if (game->flags & allows_wonders) {
		// The great wonders, those built by the screen player and by others
		// (each owner counted, the barbarians too).
		auto&& wonders = victory_row_count();
		wonders = 0;
		int32_t own_built = 0, others_built = 0;
		Scenario* scenario = &the_scenario();
		for (int32_t b = 0; b < scenario->building_count; ++b) {
			if ((scenario->buildings[b].characteristics & biq::Building::wonder) != biq::Building::wonder) continue;
			wonders += 1;
			if (!game->wonder_built(b)) continue;
			for (int32_t q = 0; q < int32_t{Player::count}; ++q) {
				Player* pl = civ3::player(civ3::game_state, q);
				if (!civ3::game::player_in_game(civ3::game_state, pl->id) || !pl->has_wonder(civ3::game_state, b)) continue;
				if (q == sp) ++own_built;
				else ++others_built;
			}
		}
		w.label_at(label_font, ui::label::wonder, left + 0xa7, at_y);
		w.label_right(ui::label::total_to_build, left + 0x174, at_y);
		w.number(wonders, left + 0x1a6, at_y);
		w.label_plain(ui::label::wonders_built, left + 0x1c4, at_y);
		w.number(own_built, left + 0x29b, at_y);
		w.label_plain(ui::label::built_by_rivals, left + 0x2b9, at_y);
		w.number(others_built, left + 0x3a4, at_y);
		at_y += line;
	}

	w.label_at(label_font, ui::label::turns, left + 0xa7, at_y);
	w.label_right(ui::label::turns_in_game, left + 0x174, at_y);
	w.number(game->turn_limit, left + 0x1a6, at_y);
	w.label_plain(ui::label::current_turn, left + 0x2b9, at_y);
	w.number(game->turn, left + 0x3a4, at_y);
	at_y += 2 * line;

	if (game->flags & instant_losses) {
		w.label_at(label_font, ui::label::instant_elimination, left + 0xa7, at_y);
		at_y += 2 * line;
	}

	if (game->flags & elimination_games) {
		fill(0, [](Player* pl) { return pl->cities_lost; }, false);
		row(ui::label::elimination, ui::label::lose_cities, game->unknown_340[static_cast<int32_t>(cities_to_lose)], ui::label::cities_lost);
		at_y += line;
	}

	if (game->flags & regicide_games) {
		fill(0, [&](Player* pl) { return players::count_kings(pl); }, false);
		w.label_at(label_font, ui::label::regicide, left + 0xa7, at_y);
		w.label_right((game->flags & all_kings_games) ? ui::label::lose_all_kings : ui::label::lose_one_king, left + 0x174, at_y);
		w.label_plain(ui::label::kings_left, left + 0x1c4, at_y);
		w.number(own_value(), left + 0x29b, at_y);
		w.rival_columns(values, best, at_y, left);
	}

	w.label_plain(ui::label::show, left + 0x96, top + 0x2a2);
}

} // namespace

} // namespace civ3::ui

// Its drawing (slot 0x58): the first page, the victory conditions (which the
// original's tail jump reaches, 0x00544250), else the histograph, its
// legend of the civilizations shown and its side.
void civ3::VictoryStatus::paint() {
	VictoryStatus* self = this;
	constexpr uint32_t depth = 0x3c;
	ScrollBar* bar = &self->scroll_bar;
	const bool scrolls = victory_status_scrolls() != 0;
	if (self->page == VictoryStatus::status) {
		if (scrolls) static_cast<::civ3::Window*>(bar)->close();
		ui::draw_conditions(self);
		return;
	}
	if (scrolls) static_cast<::civ3::Window*>(bar)->open(0);
	ui::Writer w{depth, self, 0};
	const int32_t left = ui::centred(civ3::the_scenario().screen_width, self->histograph_art.width);
	const int32_t top = ui::centred(civ3::the_scenario().screen_height, self->histograph_art.height);
	self->histograph_art.draw(w.surface, static_cast<uint32_t>(left), static_cast<uint32_t>(top), nullptr);
	if (char* const t = w.text(ui::label::histograph)) w.centred_in(self->title_font, t, left + 0x8e, top + 0x15, 0x258);
	if (char* const t = w.text(ui::label::histograph_score))
		w.surface->Surface::draw_text_centered_at_with_font(self->title_font, t, static_cast<uint32_t>(left + 0x369), static_cast<uint32_t>(top + 0x15), static_cast<uint32_t>(std::strlen(t)));
	self->draw_graph(self->range_from, self->range_to, static_cast<Surface*>(w.surface), 0x8e, 0x5f, 0x25b, 0x23b, false);
	DrawingFont* default_font(0);
	w.surface->Surface::set_font(self->text_font, default_font, default_font, default_font);

	// The legend: a box of each civilization shown in its colour, with its
	// name (its alliance's where the alliances win together), spread across
	// the graph's width; its rows go up from the first.
	const int32_t height = self->text_font->baseline_height + 6;
	const bool alliances = ui::alliances_win();
	const auto name_of = [&](int32_t k, int32_t a) {
		if (alliances && a) return ui::alliance_name(a);
		return civ3::player(civ3::game_state, k)->civ_formal_name(civ3::game_state);
	};
	const auto width_of = [&](char* name) { return static_cast<int32_t>(w.surface->Surface::text_width(name)); };
	int32_t widths = 0, count = 0;
	for (int32_t k = 0; k < int32_t{Player::count}; ++k) {
		if (!ui::shown(self, k) || !(the_history().players & civ3::bit(k))) continue;
		++count;
		const int32_t a = alliances ? ui::alliance_of(civ3::player(civ3::game_state, k)->race) : 0;
		widths += width_of(name_of(k, a)) + 6;
	}
	const int32_t gap = count <= 1 ? 0 : widths < 0x251 ? (0x251 - widths) / (count - 1) : 5;
	int32_t x = 0x96, y = 0x50;
	for (int32_t k = 0; k < int32_t{Player::count}; ++k) {
		if (!ui::shown(self, k) || !(the_history().players & civ3::bit(k))) continue;
		Player* pl = civ3::player(civ3::game_state, k);
		const int32_t a = alliances ? ui::alliance_of(pl->race) : 0;
		const int32_t box = width_of(name_of(k, a)) + 6;
		if (x + box > 0x2e7) {
			y -= height;
			x = 0x96;
		}
		const uint32_t colour = pl->civ_color(civ3::game_state);
		self->Form::fill_rect(static_cast<uint32_t>(x + left), static_cast<uint32_t>(y + top), static_cast<uint32_t>(box), static_cast<uint32_t>(height), colour);
		// The original asks the colour again and leaves it.
		pl->civ_color(civ3::game_state);
		w.surface->Surface::set_style0(pl->text_color(civ3::game_state), ~0u, 2, 2);
		if (char* const name = name_of(k, a)) w.plain(name, x + left + 3, y + top + 3);
		x += gap + box;
	}
	w.surface->Surface::set_style0(ui::black, ~0u, 2, 2);
	if (self->page == VictoryStatus::victory_points) self->draw_points_side();
	else self->draw_side();
	w.label_plain(ui::label::show, left + 0x96, top + 0x2a2);
	if (static_cast<Window*>(bar)->Window::shown()) static_cast<::civ3::Window*>(bar)->refresh();
}

