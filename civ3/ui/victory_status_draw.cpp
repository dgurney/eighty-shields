// The victory status screen's drawing and its first page, the victory
// conditions (civ3/include/civ3/ui/victory_status.h).

#include "civ3/ui/victory_status.h"

#include "civ3/crt/format.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/override.h"
#include "civ3/ui/victory_status_text.h"

CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_at);
CIV3_HAND_WRITTEN(surface_draw_text_centered_at_with_font);
CIV3_HAND_WRITTEN(surface_draw_text_centered_in);
CIV3_HAND_WRITTEN(surface_draw_text_right);
CIV3_HAND_WRITTEN(surface_draw_text_right_with_font);
CIV3_HAND_WRITTEN(surface_line_height);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(window_fill_rect);
CIV3_HAND_WRITTEN(window_shown);

namespace civ3::ui {

namespace {

using namespace victory_text;

constexpr uint32_t player_size = uint32_t{sizeof(PlayerLayout)};
// The colour of the text, black, with no shadow (surface_set_style0's).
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
int32_t id_at(const rc::Cpu& c, int32_t k) { return Field<int32_t>(c.mem, globals::players_id + u32(k) * player_size); }

// Whether the leaders' loops count entry k: in the game by its id, not the
// screen player's own nor its entry, and the screen player has met it (an
// alliance's always).
bool rival(rc::Cpu& c, int32_t k, int32_t mine) {
	const int32_t sp = screen_player(c);
	if (!in_game(c, id_at(c, k)) || k == mine || k == sp) return false;
	return k >= int32_t{alliance_base} || (player_at(c, sp).contact()[u32(k)] & 1);
}

// A count of each entry (the players', then the alliances').
using Values = Array<Field<int32_t>, entry_count>;

// The texts of a row, on the screen's surface, each with its length.
struct Writer {
	rc::Cpu& c;
	uint32_t depth;
	uint32_t surface;
	uint32_t buffer;

	uint32_t text(uint32_t offset) const { return label_text(c, depth, offset); }
	void at(uint32_t font, uint32_t t, int32_t x, int32_t y) const {
		method_at(c, depth, civ3_surface_draw_text_at, surface, {font, t, u32(x), u32(y), length(c, t)});
	}
	void centred_in(uint32_t font, uint32_t t, int32_t x, int32_t y, int32_t width) const {
		method_at(c, depth, civ3_surface_draw_text_centered_in, surface, {font, t, u32(x), u32(y), u32(width), length(c, t)});
	}
	void right_with(uint32_t font, uint32_t t, int32_t x, int32_t y) const {
		method_at(c, depth, civ3_surface_draw_text_right_with_font, surface, {font, t, u32(x), u32(y), length(c, t)});
	}
	void right(uint32_t t, int32_t x, int32_t y) const {
		method_at(c, depth, civ3_surface_draw_text_right, surface, {t, u32(x), u32(y), length(c, t)});
	}
	void plain(uint32_t t, int32_t x, int32_t y) const {
		method_at(c, depth, civ3_surface_draw_text, surface, {t, u32(x), u32(y), length(c, t)});
	}
	// A label, where the text buffer has its text.
	void label_at(uint32_t font, uint32_t offset, int32_t x, int32_t y) const {
		if (const uint32_t t = text(offset)) at(font, t, x, y);
	}
	void label_right(uint32_t offset, int32_t x, int32_t y) const {
		if (const uint32_t t = text(offset)) right(t, x, y);
	}
	void label_plain(uint32_t offset, int32_t x, int32_t y) const {
		if (const uint32_t t = text(offset)) plain(t, x, y);
	}
	// A number, sprintf's "%d" into the buffer, at the right.
	void number(int32_t v, int32_t x, int32_t y) const {
		crt::format(c, buffer, globals::str_number, v);
		right(buffer, x, y);
	}
	// An entry's name: its alliance's (from 32) or its player's.
	uint32_t entry_name(int32_t k) const {
		if (k >= int32_t{alliance_base}) return alliance_name(c, k - int32_t{alliance_base});
		return direct_at<players::civ_formal_name>(c, depth, player_at(c, k)).addr;
	}
	// The leading rival's name and value, where there is one.
	void rival_columns(const Values& values, int32_t best, int32_t y, int32_t left) const {
		if (best <= 0) return;
		if (const uint32_t name = entry_name(best)) plain(name, left + 0x2b9, y);
		number(values[u32(best)], left + 0x3a4, y);
	}
};

// The percentage of `part` in `whole` (a float of the count), as the
// original's x87 gives it: the quotient by 100.0f, truncated (_ftol).
int32_t percent(rc::Cpu& c, uint32_t depth, int32_t part, float whole) {
	double v = rc::fop(c, static_cast<double>(part), static_cast<double>(whole), '/');
	v = rc::fop(c, v, static_cast<double>(rc::rdf32(c.mem, globals::float_100)), '*');
	rc::fpush(c, v);
	return static_cast<int32_t>(direct_at<crt::_ftol>(c, depth));
}

} // namespace

void victory_status_leaders(rc::Cpu& c, VictoryStatus, gaddr<int32_t> values, gaddr<int32_t> mine, gaddr<int32_t> best,
                            bool alliances) {
	const int32_t sp = screen_player(c);
	const Values v(c.mem, values.addr);
	Field<int32_t> own(c.mem, mine.addr), lead(c.mem, best.addr);
	own = -1;
	lead = -1;
	if (alliances && alliances_win(c, 0)) {
		for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
			const Player pl = player_at(c, p);
			if (!in_game(c, pl.id())) continue;
			const int32_t a = alliance_of(c, 0, pl.race());
			if (a) {
				if (p == sp) own = a + int32_t{alliance_base};
				v[u32(a) + alliance_base] += v[u32(p)];
				v[u32(p)] = -1;
			} else if (p == sp) {
				own = p;
			}
		}
	} else {
		own = sp;
	}
	for (int32_t k = 1; k < int32_t{entry_count}; ++k) {
		if (!rival(c, k, own)) continue;
		const int32_t value = v[u32(k)];
		if (value > 0 && (lead == -1 || v[u32(lead)] < value)) lead = k;
	}
}

void victory_status_draw_domination(rc::Cpu& c, VictoryStatus self, gaddr<int32_t> y_at, int32_t line, int32_t left,
                                    int32_t) {
	Field<int32_t> y(c.mem, y_at.addr);
	// The buffer of its numbers, in the original's frame; the calls below.
	constexpr uint32_t depth = 0x258;
	const Writer w{c, depth, self.form().surface().addr, c.esp - 0x194};
	const int32_t sp = screen_player(c);
	int32_t people[entry_count] = {}, land[entry_count] = {};
	int32_t all_people = 0, all_land = 0, mine = 0;
	const bool alliances = alliances_win(c, depth);
	// The land of each territory, a lake counting as land.
	const Map map = the_map(c);
	for (int32_t t = 0; t < map.tile_count(); ++t) {
		const auto ask = [&](uint32_t slot) { return virtual_at(c, depth, direct_at<map::tile>(c, depth, map, t).addr, slot); };
		if (static_cast<uint8_t>(ask(Tile::is_water)) && s32(ask(Tile::terrain_type)) != lake) continue;
		const uint32_t owner = ask(Tile::get_territory) & 0xff;
		++land[owner];
		++all_land;
	}
	const IdList cities = the_city_list(c);
	for (int32_t k = 0; k <= cities.last(); ++k) {
		const City city(c, cities.object(k));
		if (!city) continue;
		const int32_t size = city.population().size();
		people[city.owner()] += size;
		all_people += size;
	}
	if (alliances) {
		for (int32_t p = 0; p < int32_t{Player::count}; ++p) {
			const Player pl = player_at(c, p);
			if (p == 0 || !in_game(c, pl.id())) {
				people[p] = -1;
				land[p] = -1;
				continue;
			}
			const int32_t a = alliance_of(c, depth, pl.race());
			if (!a) {
				if (p == sp) mine = p;
				continue;
			}
			if (p == sp) mine = a + int32_t{alliance_base};
			people[a + int32_t{alliance_base}] += people[p];
			land[a + int32_t{alliance_base}] += land[p];
			people[p] = -1;
			land[p] = -1;
		}
	} else {
		mine = sp;
	}
	int32_t most_people = -1, most_land = -1;
	for (int32_t k = 1; k < int32_t{entry_count}; ++k) {
		if (!rival(c, k, mine)) continue;
		if (people[k] > 0 && (most_people == -1 || people[most_people] < people[k])) most_people = k;
		if (land[k] > 0 && (most_land == -1 || land[most_land] < land[k])) most_land = k;
	}

	const Game game = the_game(c);
	w.label_at(self.label_font().get(), label::domination, left + 0xa7, y.get());
	y += line;
	// Each row: its label, the game's percentage to win, the screen
	// player's own, and the leading rival's.
	const auto row = [&](uint32_t what, uint32_t own, uint32_t condition, const int32_t* counts, int32_t total, int32_t most) {
		w.label_plain(what, left + 0xb1, y.get());
		w.number(game.unknown_340()[condition], left + 0x1a6, y.get());
		w.label_plain(own, left + 0x1c4, y.get());
		const float whole = static_cast<float>(total);
		w.number(percent(c, depth, counts[mine], whole), left + 0x29b, y.get());
		if (most <= 0) return;
		if (const uint32_t name = w.entry_name(most)) w.plain(name, left + 0x2b9, y.get());
		w.number(percent(c, depth, counts[most], whole), left + 0x3a4, y.get());
	};
	row(label::world_area, label::own_area, domination_land, land, all_land, most_land);
	y += line;
	row(label::world_population, label::own_population, domination_population, people, all_people, most_people);
	y += 2 * line;
}

void victory_status_draw_culture(rc::Cpu& c, VictoryStatus self, gaddr<int32_t> y_at, int32_t line, int32_t left, int32_t) {
	Field<int32_t> y(c.mem, y_at.addr);
	constexpr uint32_t depth = 0x2c8;
	const Writer w{c, depth, self.form().surface().addr, c.esp - 0x200};
	const int32_t sp = screen_player(c);
	const bool alliances = alliances_win(c, depth);
	int32_t culture[entry_count] = {};
	// The screen player's city of the most culture, and its rivals' that it
	// has met: the first of the list where every one has none.
	int32_t own_most = 0, rival_most = 0;
	City own_city(c, 0), rival_city(c, 0);
	const IdList cities = the_city_list(c);
	for (int32_t k = 0; k <= cities.last(); ++k) {
		const City city(c, cities.object(k));
		if (!city) continue;
		const int32_t owner = city.owner();
		const int32_t v = city.culture()[u32(owner)];
		if (owner == sp) {
			if (v > own_most || !own_city) {
				own_most = v;
				own_city = city;
			}
		} else if ((v > rival_most || !rival_city) && (player_at(c, sp).contact()[u32(owner)] & 1)) {
			rival_most = v;
			rival_city = city;
		}
	}
	// The civilizations' culture, an alliance's its members' summed; the
	// screen player's entry even where it is out of the game.
	int32_t mine = 0;
	for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
		const Player pl = player_at(c, p);
		if (!in_game(c, pl.id()) && p != sp) continue;
		if (p == sp) mine = p;
		const int32_t total = pl.culture().total();
		const int32_t a = alliances ? alliance_of(c, depth, pl.race()) : 0;
		if (!a) {
			culture[p] = total;
			continue;
		}
		culture[a + int32_t{alliance_base}] += total;
		if (p == sp) mine = a + int32_t{alliance_base};
	}
	int32_t best = -1;
	for (int32_t k = 1; k < int32_t{entry_count}; ++k) {
		if (!rival(c, k, mine)) continue;
		if (culture[k] > 0 && (best == -1 || culture[best] < culture[k])) best = k;
	}

	const Game game = the_game(c);
	w.label_at(self.label_font().get(), label::cultural, left + 0xa7, y.get());
	y += line;
	w.label_plain(label::one_city, left + 0xb1, y.get());
	w.number(game.unknown_340()[city_culture_to_win], left + 0x1a6, y.get());
	if (own_city) {
		w.plain(own_city.name().addr, left + 0x1c4, y.get());
		w.number(own_most, left + 0x29b, y.get());
	}
	if (rival_city) {
		const uint32_t civ = direct_at<players::civ_formal_name>(c, depth, player_at(c, rival_city.owner())).addr;
		crt::format(c, w.buffer, globals::str_city_of_civ, crt::string_arg(c, rival_city.name().addr), crt::string_arg(c, civ));
		w.plain(w.buffer, left + 0x2b9, y.get());
		w.number(rival_most, left + 0x3a4, y.get());
	}
	y += line;
	w.label_plain(label::entire_civilization, left + 0xb1, y.get());
	w.number(direct_at<score::culture_to_win>(c, depth, game), left + 0x1a6, y.get());
	w.label_plain(label::entire_civilization, left + 0x1c4, y.get());
	w.number(culture[mine], left + 0x29b, y.get());
	if (best > 0) {
		if (const uint32_t name = w.entry_name(best)) w.plain(name, left + 0x2b9, y.get());
		w.number(culture[best], left + 0x3a4, y.get());
	}
	y += 2 * line;
}

namespace {

// The first page (0x00544250), from the drawing's entry esp, where its tail
// jump enters it.
void draw_conditions(rc::Cpu& c, VictoryStatus self) {
	// Its locals whose addresses go to callees, in the original's frame: the
	// leading rival and the screen player's entry, the row's y, the buffer
	// of the texts and numbers, and each victory's values; the calls below.
	constexpr uint32_t depth = 0x1d8;
	const uint32_t entry = c.esp;
	const gaddr<int32_t> best_at(entry - 0x1c4), y_at(entry - 0x1c0), mine_at(entry - 0x1a8), values_at(entry - 0x94);
	Field<int32_t> best(c.mem, best_at.addr), y(c.mem, y_at.addr), mine(c.mem, mine_at.addr);
	const Values values(c.mem, values_at.addr);
	const Writer w{c, depth, self.form().surface().addr, entry - 0x194};
	const int32_t sp = screen_player(c);
	const Player own = player_at(c, sp);
	const bool alliances = alliances_win(c, depth);
	const int32_t own_alliance = alliances ? alliance_of(c, depth, own.race()) : 0;
	const int32_t left = centred(Field<int32_t>(c.mem, globals::screen_width), self.status_art().width());
	const int32_t top = centred(Field<int32_t>(c.mem, globals::screen_height), self.status_art().height());
	const uint32_t label_font = self.label_font().get();
	method_at(c, depth, civ3_sprite_draw, self.status_art().addr, {w.surface, u32(left), u32(top), 0});
	if (const uint32_t t = w.text(label::title)) w.centred_in(self.title_font().get(), t, left + 0x8e, top + 0x15, 0x258);
	method_at(c, depth, civ3_surface_set_style0, w.surface, {black, ~0u, 2, 2});
	method_at(c, depth, civ3_surface_set_font, w.surface, {self.text_font().get(), 0, 0, 0});
	const int32_t line = s32(method_at(c, depth, civ3_surface_line_height, w.surface));

	// The header: the columns' titles, and the screen player's civilization
	// (with its alliance where the alliances win together).
	int32_t at_y = top + 0x82;
	w.label_at(label_font, label::condition, left + 0xa7, at_y);
	if (const uint32_t t = w.text(label::to_win)) w.right_with(label_font, t, left + 0x1a6, at_y);
	copy_str(c, w.buffer, direct_at<players::civ_formal_name>(c, depth, own).addr);
	if (alliances && own_alliance) {
		append(c, w.buffer, globals::str_open_paren);
		append(c, w.buffer, alliance_name(c, own_alliance));
		append(c, w.buffer, globals::str_close_paren);
	}
	w.centred_in(label_font, w.buffer, left + 0x1c4, at_y, 0xd7);
	if (const uint32_t t = w.text(label::rivals)) w.centred_in(label_font, t, left + 0x2b9, at_y, 0xeb);
	at_y += line;
	w.label_at(self.heading_font().get(), label::top_rival, left + 0x2b9, at_y);
	at_y += line;
	y = at_y;

	const Game game = the_game(c);
	if (game.flags() & allows_domination) direct_at<victory_status_draw_domination>(c, depth, self, y_at, line, left, top);
	if (game.flags() & allows_culture) direct_at<victory_status_draw_culture>(c, depth, self, y_at, line, left, top);
	at_y = y;
	// Each player's value of a victory into `values`, by `of` for those in
	// the game, from player `first`; then the leaders.
	const auto fill = [&](int32_t first, auto of, bool with_alliances) {
		for (uint32_t k = 0; k < entry_count; ++k) values[k] = 0;
		for (int32_t p = first; p < int32_t{Player::count}; ++p) {
			const Player pl = player_at(c, p);
			if (in_game(c, pl.id())) values[u32(p)] = of(pl);
		}
		direct_at<victory_status_leaders>(c, depth, self, values_at, mine_at, best_at, with_alliances);
	};
	// The screen player's value: none where it has no entry (-1, out of the
	// game while the alliances win together), where the original reads the
	// frame's dword below the values (docs/re/departures.md, "The victory
	// status of a player out of the game").
	const auto own_value = [&] { return mine < 0 ? 0 : values[u32(mine)].get(); };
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

	if (!(game.flags() & point_games)) {
		fill(1, [&](Player pl) {
			rc::fpush(c, rc::ldf32(c.mem, pl.score().addr));
			return static_cast<int32_t>(direct_at<crt::_ftol>(c, depth));
		}, true);
		w.label_at(label_font, label::score_row, left + 0xa7, at_y);
		w.label_right(label::tie_breaker, left + 0x1a6, at_y);
		w.label_plain(label::current_score, left + 0x1c4, at_y);
		w.number(own_value(), left + 0x29b, at_y);
		w.rival_columns(values, best, at_y, left);
	} else {
		fill(1, [](Player pl) { return pl.victory_points()[0].get(); }, true);
		row(label::points_row, label::limit, game.victory_point_limit(), label::current_points);
	}
	at_y += 2 * line;

	if (game.flags() & allows_space_race) {
		const int32_t parts = Field<int32_t>(c.mem, globals::scenario_spaceship_part_count);
		fill(0, [&](Player pl) {
			int32_t built = 0;
			for (int32_t k = 0; k < Field<int32_t>(c.mem, globals::scenario_spaceship_part_count); ++k)
				if (pl.spaceship_parts()[u32(k)].get() >= the_scenario(c).rules().spaceship_parts()[u32(k)].get()) ++built;
			return built;
		}, false);
		row(label::space_race, label::parts_built, parts, label::parts_built);
		at_y += 2 * line;
	}

	if (game.flags() & allows_diplomatic) {
		w.label_at(label_font, label::diplomatic, left + 0xa7, at_y);
		w.label_right(label::elected, left + 0x1a6, at_y);
		w.label_plain(label::united_nations_built_by, left + 0x2b9, at_y);
		// The first player in the game with the United Nations, or no one.
		best = -1;
		uint32_t name = 0;
		bool found = false;
		for (int32_t p = 1; p < int32_t{Player::count} && !found; ++p) {
			const Player pl = player_at(c, p);
			if (!in_game(c, pl.id())) continue;
			if (!direct_at<players::count_wonders_with_flag>(c, depth, pl, united_nations, City(c, 0))) continue;
			best = p;
			name = direct_at<players::civ_formal_name>(c, depth, pl).addr;
			found = true;
		}
		if (!found) name = w.text(label::no_one);
		if (name) w.right(name, left + 0x3a4, at_y);
		at_y += 2 * line;
	}

	if (game.flags() & allows_conquest) {
		w.label_at(label_font, label::conquest, left + 0xa7, at_y);
		w.label_right(label::eliminate, left + 0x1a6, at_y);
		w.label_plain(label::rivals_alive, left + 0x2b9, at_y);
		// The rivals in the game, but the screen player's allies where the
		// scenario has alliances (whatever their victory).
		Field<int32_t> alive(c.mem, globals::victory_status_count);
		alive = 0;
		const int32_t ally = direct_at<biq::game_setup::has_alliances>(c, depth, game_setup(c)) ? alliance_of(c, depth, own.race()) : 0;
		for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
			const Player pl = player_at(c, p);
			if (!in_game(c, pl.id()) || p == sp) continue;
			if (direct_at<biq::game_setup::has_alliances>(c, depth, game_setup(c)) && ally &&
			    alliance_of(c, depth, pl.race()) == ally)
				continue;
			alive += 1;
		}
		w.number(alive, left + 0x3a4, at_y);
		at_y += 2 * line;
	}

	w.label_at(label_font, label::time_limits, left + 0xa7, at_y);
	at_y += 2 * line;

	if (game.flags() & allows_wonders) {
		// The great wonders, those built by the screen player and by others
		// (each owner counted, the barbarians too).
		Field<int32_t> wonders(c.mem, globals::victory_status_count);
		wonders = 0;
		int32_t own_built = 0, others_built = 0;
		const Scenario scenario = the_scenario(c);
		for (int32_t b = 0; b < scenario.building_count(); ++b) {
			if ((scenario.buildings()[u32(b)].characteristics() & biq::Building::wonder) != biq::Building::wonder) continue;
			wonders += 1;
			if (!direct_at<game::wonder_built>(c, depth, game, b)) continue;
			for (int32_t q = 0; q < int32_t{Player::count}; ++q) {
				const Player pl = player_at(c, q);
				if (!in_game(c, pl.id()) || !direct_at<players::has_wonder>(c, depth, pl, b)) continue;
				if (q == sp) ++own_built;
				else ++others_built;
			}
		}
		w.label_at(label_font, label::wonder, left + 0xa7, at_y);
		w.label_right(label::total_to_build, left + 0x174, at_y);
		w.number(wonders, left + 0x1a6, at_y);
		w.label_plain(label::wonders_built, left + 0x1c4, at_y);
		w.number(own_built, left + 0x29b, at_y);
		w.label_plain(label::built_by_rivals, left + 0x2b9, at_y);
		w.number(others_built, left + 0x3a4, at_y);
		at_y += line;
	}

	w.label_at(label_font, label::turns, left + 0xa7, at_y);
	w.label_right(label::turns_in_game, left + 0x174, at_y);
	w.number(game.turn_limit(), left + 0x1a6, at_y);
	w.label_plain(label::current_turn, left + 0x2b9, at_y);
	w.number(game.turn(), left + 0x3a4, at_y);
	at_y += 2 * line;

	if (game.flags() & instant_losses) {
		w.label_at(label_font, label::instant_elimination, left + 0xa7, at_y);
		at_y += 2 * line;
	}

	if (game.flags() & elimination_games) {
		fill(0, [](Player pl) { return pl.cities_lost().get(); }, false);
		row(label::elimination, label::lose_cities, game.unknown_340()[cities_to_lose], label::cities_lost);
		at_y += line;
	}

	if (game.flags() & regicide_games) {
		fill(0, [&](Player pl) { return direct_at<players::count_kings>(c, depth, pl); }, false);
		w.label_at(label_font, label::regicide, left + 0xa7, at_y);
		w.label_right((game.flags() & all_kings_games) ? label::lose_all_kings : label::lose_one_king, left + 0x174, at_y);
		w.label_plain(label::kings_left, left + 0x1c4, at_y);
		w.number(own_value(), left + 0x29b, at_y);
		w.rival_columns(values, best, at_y, left);
	}

	w.label_plain(label::show, left + 0x96, top + 0x2a2);
}

} // namespace

void victory_status_draw(rc::Cpu& c, VictoryStatus self) {
	constexpr uint32_t depth = 0x3c;
	const ScrollBar bar = self.scroll_bar();
	const bool scrolls = Field<uint8_t>(c.mem, globals::victory_status_scrolls) != 0;
	if (self.page() == VictoryStatus::status) {
		if (scrolls) virtual_at(c, depth, bar.addr, Window::close);
		draw_conditions(c, self);
		return;
	}
	if (scrolls) virtual_at(c, depth, bar.addr, Window::open, {0});
	const Writer w{c, depth, self.form().surface().addr, 0};
	const int32_t left = centred(Field<int32_t>(c.mem, globals::screen_width), self.histograph_art().width());
	const int32_t top = centred(Field<int32_t>(c.mem, globals::screen_height), self.histograph_art().height());
	method_at(c, depth, civ3_sprite_draw, self.histograph_art().addr, {w.surface, u32(left), u32(top), 0});
	if (const uint32_t t = w.text(label::histograph)) w.centred_in(self.title_font().get(), t, left + 0x8e, top + 0x15, 0x258);
	if (const uint32_t t = w.text(label::histograph_score))
		method_at(c, depth, civ3_surface_draw_text_centered_at_with_font, w.surface,
		          {self.title_font().get(), t, u32(left + 0x369), u32(top + 0x15), length(c, t)});
	direct_at<histograph_draw_graph>(c, depth, self, self.range_from().get(), self.range_to().get(), gaddr<Surface>(w.surface),
	                                 0x8e, 0x5f, 0x25b, 0x23b, false);
	method_at(c, depth, civ3_surface_set_font, w.surface, {self.text_font().get(), 0, 0, 0});

	// The legend: a box of each civilization shown in its colour, with its
	// name (its alliance's where the alliances win together), spread across
	// the graph's width; its rows go up from the first.
	const int32_t height = self.text_font()->baseline_height() + 6;
	const bool alliances = alliances_win(c, depth);
	const auto name_of = [&](int32_t k, int32_t a) {
		if (alliances && a) return alliance_name(c, a);
		return direct_at<players::civ_formal_name>(c, depth, player_at(c, k)).addr;
	};
	const auto width_of = [&](uint32_t name) { return s32(method_at(c, depth, civ3_surface_text_width, w.surface, {name})); };
	int32_t widths = 0, count = 0;
	for (int32_t k = 0; k < int32_t{Player::count}; ++k) {
		if (!shown(c, depth, self, k) || !(History(c, globals::history).players() & bit(k))) continue;
		++count;
		const int32_t a = alliances ? alliance_of(c, depth, player_at(c, k).race()) : 0;
		widths += width_of(name_of(k, a)) + 6;
	}
	const int32_t gap = count <= 1 ? 0 : widths < 0x251 ? (0x251 - widths) / (count - 1) : 5;
	int32_t x = 0x96, y = 0x50;
	for (int32_t k = 0; k < int32_t{Player::count}; ++k) {
		if (!shown(c, depth, self, k) || !(History(c, globals::history).players() & bit(k))) continue;
		const Player pl = player_at(c, k);
		const int32_t a = alliances ? alliance_of(c, depth, pl.race()) : 0;
		const int32_t box = width_of(name_of(k, a)) + 6;
		if (x + box > 0x2e7) {
			y -= height;
			x = 0x96;
		}
		const uint32_t colour = direct_at<players::civ_color>(c, depth, pl);
		method_at(c, depth, civ3_window_fill_rect, self.addr, {u32(x + left), u32(y + top), u32(box), u32(height), colour});
		// The original asks the colour again and leaves it.
		direct_at<players::civ_color>(c, depth, pl);
		method_at(c, depth, civ3_surface_set_style0, w.surface, {direct_at<players::text_color>(c, depth, pl), ~0u, 2, 2});
		if (const uint32_t name = name_of(k, a)) w.plain(name, x + left + 3, y + top + 3);
		x += gap + box;
	}
	method_at(c, depth, civ3_surface_set_style0, w.surface, {black, ~0u, 2, 2});
	if (self.page() == VictoryStatus::victory_points) direct_at<histograph_draw_points_side>(c, depth, self);
	else direct_at<histograph_draw_side>(c, depth, self);
	w.label_plain(label::show, left + 0x96, top + 0x2a2);
	if (call_method(c, civ3_window_shown, bar.addr)) virtual_at(c, 0, bar.addr, Window::refresh);
}

} // namespace civ3::ui

CIV3_ADAPTER(victory_status_leaders, civ3::ui::victory_status_leaders);
CIV3_ADAPTER(victory_status_draw_domination, civ3::ui::victory_status_draw_domination);
CIV3_ADAPTER(victory_status_draw_culture, civ3::ui::victory_status_draw_culture);
CIV3_ADAPTER(victory_status_draw, civ3::ui::victory_status_draw);
