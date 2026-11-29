// The victory status screen's drawing and its first page, the victory
// conditions (civ3/include/civ3/ui/victory_status.h).

#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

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
#include "civ3/guest/frame.h"
#include "civ3/text.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/net/screen_views.h"
#include "civ3/ui/state.h"
#include "civ3/ui/victory_status_text.h"
#include "civ3/game/state.h"
#include "civ3/net/state.h"

namespace civ3::ui {

namespace {

CIV3_GLOBAL(victory_row_count, victory_status_count, int32_t);

using namespace victory_text;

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
int32_t rival_player_bit(int32_t k) {
	if (k < int32_t{Player::count}) return civ3::player(k).id();
	const Governor g = the_governor();
	// The bit test uses only the low five bits of each original dword.
	switch (k - Player::count) {
	case 0: return static_cast<uint8_t>(saved_search_folder()[0x14]);
	case 1: return static_cast<uint8_t>(g.texts()[6][0xa4]);
	case 2: return g.general_pickers()[0].picker().popup().popup().form().window().clip_area().right();
	case 3: return g.general_pickers()[0].picker().field().form().window().frame_dark();
	default: {
		const auto callback = g.general_pickers()[1].picker().popup().popup().cancel_button()
		                          .control().form().window().input_callbacks()[0].get();
		return callback ? int32_t(function_identities().at(callback.target()) & 31) : 0;
	}
	}
}

// Whether the leaders' loops count entry k: in the game by its id, not the
// screen player's own nor its entry, and the screen player has met it (an
// alliance's always).
bool rival(int32_t k, int32_t mine) {
	const int32_t sp = civ3::screen_player();
	if (!civ3::game::player_in_game(rival_player_bit(k)) || k == mine || k == sp) return false;
	return k >= int32_t{alliance_base} || (civ3::player(sp).contact()[k] & 1);
}

// A count of each entry (the players', then the alliances').
using Values = Array<Field<int32_t>, entry_count>;

// The texts of a row, on the screen's surface, each with its length.
struct Writer {
		uint32_t depth;
	Surface surface;
	gaddr<char> buffer;

	gaddr<char> text(uint32_t offset) const { return civ3::labels::get(offset); }
	void at(DrawingFont font, gaddr<const char> t, int32_t x, int32_t y) const {
		engine::surface_draw_text_at(surface, font, t, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(std::strlen(chars(t))));
	}
	void centred_in(gaddr<DrawingFont> font, gaddr<const char> t, int32_t x, int32_t y, int32_t width) const {
		engine::surface_draw_text_centered_in(surface, DrawingFont(font), t, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(width), static_cast<uint32_t>(std::strlen(chars(t))));
	}
	void right_with(DrawingFont font, gaddr<const char> t, int32_t x, int32_t y) const {
		engine::surface_draw_text_right_with_font(surface, font, t, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(std::strlen(chars(t))));
	}
	void right(gaddr<const char> t, int32_t x, int32_t y) const {
		engine::surface_draw_text_right(surface, t, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(std::strlen(chars(t))));
	}
	void plain(gaddr<const char> t, int32_t x, int32_t y) const {
		engine::surface_draw_text(surface, t, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(std::strlen(chars(t))));
	}
	// A label, where the text buffer has its text.
	void label_at(gaddr<DrawingFont> font, uint32_t offset, int32_t x, int32_t y) const {
		if (const gaddr<char> t = text(offset)) at(DrawingFont(font), t, x, y);
	}
	void label_right(uint32_t offset, int32_t x, int32_t y) const {
		if (const gaddr<char> t = text(offset)) right(t, x, y);
	}
	void label_plain(uint32_t offset, int32_t x, int32_t y) const {
		if (const gaddr<char> t = text(offset)) plain(t, x, y);
	}
	// A number, sprintf's "%d" into the buffer, at the right.
	void number(int32_t v, int32_t x, int32_t y) const {
		crt::format(buffer, ::civ3::source_literals::str_number.ptr(), v);
		right(buffer, x, y);
	}
	// An entry's name: its alliance's (from 32) or its player's.
	gaddr<char> entry_name(int32_t k) const {
		if (k >= int32_t{alliance_base}) return alliance_name(k - int32_t{alliance_base});
		return players::civ_formal_name(civ3::player(k));
	}
	// The leading rival's name and value, where there is one.
	void rival_columns(const Values& values, int32_t best, int32_t y, int32_t left) const {
		if (best <= 0) return;
		if (const gaddr<char> name = entry_name(best)) plain(name, left + 0x2b9, y);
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

void victory_status_leaders(VictoryStatus, gaddr<int32_t> values, gaddr<int32_t> mine, gaddr<int32_t> best, bool alliances) {
	const int32_t sp = civ3::screen_player();
	const Values v = deref(values.as<int32_t[entry_count]>());
	Local<int32_t> own = deref(mine), lead = deref(best);
	own = -1;
	lead = -1;
	if (alliances && alliances_win()) {
		for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
			const Player pl = civ3::player(p);
			if (!civ3::game::player_in_game(pl.id())) continue;
			const int32_t a = alliance_of(pl.race());
			if (a) {
				if (p == sp) own = a + int32_t{alliance_base};
				v[static_cast<uint32_t>(a) + alliance_base] += v[p];
				v[p] = -1;
			} else if (p == sp) {
				own = p;
			}
		}
	} else {
		own = sp;
	}
	for (int32_t k = 1; k < int32_t{entry_count}; ++k) {
		if (!rival(k, own)) continue;
		const int32_t value = v[k];
		if (value > 0 && (lead == -1 || v[lead] < value)) lead = k;
	}
}

void victory_status_draw_domination(VictoryStatus self, gaddr<int32_t> y_at, int32_t line, int32_t left, int32_t) {
	Local<int32_t> y = deref(y_at);
	// The buffer of its numbers, in the original's frame; the calls below.
	constexpr uint32_t depth = 0x258;
	civ3::FixedString<0x100> w_storage{};
	const Writer w{depth, self.form().surface(), w_storage.ptr()};
	const int32_t sp = civ3::screen_player();
	int32_t people[entry_count] = {}, land[entry_count] = {};
	int32_t all_people = 0, all_land = 0, mine = 0;
	const bool alliances = alliances_win();
	// The land of each territory, a lake counting as land.
	const Map map = the_map();
	for (int32_t t = 0; t < map.tile_count(); ++t) {
		const auto tile = [&] { return map::tile(map, t); };
		if (tile().is_water() && tile().terrain_type() != lake) continue;
		const uint32_t owner = tile().get_territory();
		++land[owner];
		++all_land;
	}
	const IdList cities = the_city_list();
	for (int32_t k = 0; k <= cities.last(); ++k) {
		const City city(cities.object(k).as<City>());
		if (!city) continue;
		const int32_t size = city.population().size();
		people[city.owner()] += size;
		all_people += size;
	}
	if (alliances) {
		for (int32_t p = 0; p < int32_t{Player::count}; ++p) {
			const Player pl = civ3::player(p);
			if (p == 0 || !civ3::game::player_in_game(pl.id())) {
				people[p] = -1;
				land[p] = -1;
				continue;
			}
			const int32_t a = alliance_of(pl.race());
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
		if (!rival(k, mine)) continue;
		if (people[k] > 0 && (most_people == -1 || people[most_people] < people[k])) most_people = k;
		if (land[k] > 0 && (most_land == -1 || land[most_land] < land[k])) most_land = k;
	}

	const Game game = the_game();
	w.label_at(self.label_font().get(), label::domination, left + 0xa7, y.get());
	y += line;
	// Each row: its label, the game's percentage to win, the screen
	// player's own, and the leading rival's.
	const auto row = [&](uint32_t what, uint32_t own, uint32_t condition, const int32_t* counts, int32_t total, int32_t most) {
		w.label_plain(what, left + 0xb1, y.get());
		w.number(game.unknown_340()[condition], left + 0x1a6, y.get());
		w.label_plain(own, left + 0x1c4, y.get());
		const float whole = static_cast<float>(total);
		w.number(percent(counts[mine], whole), left + 0x29b, y.get());
		if (most <= 0) return;
		if (const gaddr<char> name = w.entry_name(most)) w.plain(name, left + 0x2b9, y.get());
		w.number(percent(counts[most], whole), left + 0x3a4, y.get());
	};
	row(label::world_area, label::own_area, domination_land, land, all_land, most_land);
	y += line;
	row(label::world_population, label::own_population, domination_population, people, all_people, most_people);
	y += 2 * line;
}

void victory_status_draw_culture(VictoryStatus self, gaddr<int32_t> y_at, int32_t line, int32_t left, int32_t) {
	Local<int32_t> y = deref(y_at);
	constexpr uint32_t depth = 0x2c8;
	civ3::FixedString<0x100> w_storage{};
	const Writer w{depth, self.form().surface(), w_storage.ptr()};
	const int32_t sp = civ3::screen_player();
	const bool alliances = alliances_win();
	int32_t culture[entry_count] = {};
	// The screen player's city of the most culture, and its rivals' that it
	// has met: the first of the list where every one has none.
	int32_t own_most = 0, rival_most = 0;
	City own_city(0), rival_city(0);
	const IdList cities = the_city_list();
	for (int32_t k = 0; k <= cities.last(); ++k) {
		const City city(cities.object(k).as<City>());
		if (!city) continue;
		const int32_t owner = city.owner();
		const int32_t v = city.culture()[owner];
		if (owner == sp) {
			if (v > own_most || !own_city) {
				own_most = v;
				own_city = city;
			}
		} else if ((v > rival_most || !rival_city) && (civ3::player(sp).contact()[owner] & 1)) {
			rival_most = v;
			rival_city = city;
		}
	}
	// The civilizations' culture, an alliance's its members' summed; the
	// screen player's entry even where it is out of the game.
	int32_t mine = 0;
	for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
		const Player pl = civ3::player(p);
		if (!civ3::game::player_in_game(pl.id()) && p != sp) continue;
		if (p == sp) mine = p;
		const int32_t total = pl.culture().total();
		const int32_t a = alliances ? alliance_of(pl.race()) : 0;
		if (!a) {
			culture[p] = total;
			continue;
		}
		culture[a + int32_t{alliance_base}] += total;
		if (p == sp) mine = a + int32_t{alliance_base};
	}
	int32_t best = -1;
	for (int32_t k = 1; k < int32_t{entry_count}; ++k) {
		if (!rival(k, mine)) continue;
		if (culture[k] > 0 && (best == -1 || culture[best] < culture[k])) best = k;
	}

	const Game game = the_game();
	w.label_at(self.label_font().get(), label::cultural, left + 0xa7, y.get());
	y += line;
	w.label_plain(label::one_city, left + 0xb1, y.get());
	w.number(game.unknown_340()[city_culture_to_win], left + 0x1a6, y.get());
	if (own_city) {
		w.plain(own_city.name().ptr(), left + 0x1c4, y.get());
		w.number(own_most, left + 0x29b, y.get());
	}
	if (rival_city) {
		const gaddr<char> civ = players::civ_formal_name(civ3::player(rival_city.owner()));
		crt::format(w.buffer, ::source_literals::str_city_of_civ.ptr(), crt::string_arg(rival_city.name().ptr()), crt::string_arg(civ));
		w.plain(w.buffer, left + 0x2b9, y.get());
		w.number(rival_most, left + 0x3a4, y.get());
	}
	y += line;
	w.label_plain(label::entire_civilization, left + 0xb1, y.get());
	w.number(score::culture_to_win(game), left + 0x1a6, y.get());
	w.label_plain(label::entire_civilization, left + 0x1c4, y.get());
	w.number(culture[mine], left + 0x29b, y.get());
	if (best > 0) {
		if (const gaddr<char> name = w.entry_name(best)) w.plain(name, left + 0x2b9, y.get());
		w.number(culture[best], left + 0x3a4, y.get());
	}
	y += 2 * line;
}

namespace {

// The first page (0x00544250), from the drawing's entry esp, where its tail
// jump enters it.
void draw_conditions(VictoryStatus self) {
	// Its locals whose addresses go to callees, in the original's frame: the
	// leading rival and the screen player's entry, the row's y, the buffer
	// of the texts and numbers, and each victory's values; the calls below.
	constexpr uint32_t depth = 0x1d8;

	civ3::storage_t<int32_t> y_storage{};
	civ3::storage_t<int32_t> best_storage{};
	Local<int32_t> best = civ3::local_view<int32_t>(best_storage), y = civ3::local_view<int32_t>(y_storage);
	civ3::storage_t<int32_t> mine_storage{};
	Local<int32_t> mine = civ3::local_view<int32_t>(mine_storage);
	civ3::storage_t<int32_t[entry_count]> values_storage{};
	const Values values = civ3::local_view<int32_t[entry_count]>(values_storage);
	civ3::FixedString<0x100> w_storage{};
	const Writer w{depth, self.form().surface(), w_storage.ptr()};
	const int32_t sp = civ3::screen_player();
	const Player own = civ3::player(sp);
	const bool alliances = alliances_win();
	const int32_t own_alliance = alliances ? alliance_of(own.race()) : 0;
	const int32_t left = centred(civ3::the_scenario().screen_width(), self.status_art().width());
	const int32_t top = centred(civ3::the_scenario().screen_height(), self.status_art().height());
	const gaddr<DrawingFont> label_font = self.label_font().get();
	engine::sprite_draw(self.status_art(), w.surface, static_cast<uint32_t>(left), static_cast<uint32_t>(top), Palette::none());
	if (const gaddr<char> t = w.text(label::title)) w.centred_in(self.title_font().get(), t, left + 0x8e, top + 0x15, 0x258);
	engine::surface_set_style0(w.surface, black, ~0u, 2, 2);
	const DrawingFont default_font(0);
	engine::surface_set_font(w.surface, *self.text_font(), default_font, default_font, default_font);
	const int32_t line = static_cast<int32_t>(engine::surface_line_height(w.surface));

	// The header: the columns' titles, and the screen player's civilization
	// (with its alliance where the alliances win together).
	int32_t at_y = top + 0x82;
	w.label_at(label_font, label::condition, left + 0xa7, at_y);
	if (const gaddr<char> t = w.text(label::to_win)) w.right_with(DrawingFont(label_font), t, left + 0x1a6, at_y);
	char* const buffer = chars(w.buffer);
	cstr::copy(buffer, cstr::view(chars(players::civ_formal_name(own))));
	if (alliances && own_alliance) {
		cstr::append(buffer, ::civ3::source_literals::str_open_paren.get());
		cstr::append(buffer, cstr::view(chars(alliance_name(own_alliance))));
		cstr::append(buffer, ::civ3::source_literals::str_close_paren.get());
	}
	w.centred_in(label_font, w.buffer, left + 0x1c4, at_y, 0xd7);
	if (const gaddr<char> t = w.text(label::rivals)) w.centred_in(label_font, t, left + 0x2b9, at_y, 0xeb);
	at_y += line;
	w.label_at(self.heading_font().get(), label::top_rival, left + 0x2b9, at_y);
	at_y += line;
	y = at_y;

	const Game game = the_game();
	if (game.flags() & allows_domination) victory_status_draw_domination(self, y.ptr(), line, left, top);
	if (game.flags() & allows_culture) victory_status_draw_culture(self, y.ptr(), line, left, top);
	at_y = y;
	// Each player's value of a victory into `values`, by `of` for those in
	// the game, from player `first`; then the leaders.
	const auto fill = [&](int32_t first, auto of, bool with_alliances) {
		for (uint32_t k = 0; k < entry_count; ++k) values[k] = 0;
		for (int32_t p = first; p < int32_t{Player::count}; ++p) {
			const Player pl = civ3::player(p);
			if (civ3::game::player_in_game(pl.id())) values[p] = of(pl);
		}
		victory_status_leaders(self, values.ptr(), mine.ptr(), best.ptr(), with_alliances);
	};
	// The screen player's value: none where it has no entry (-1, out of the
	// game while the alliances win together), where the original reads out of
	// bounds below the values array.
	const auto own_value = [&] { return mine < 0 ? 0 : values[mine].get(); };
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
		fill(1, [](Player pl) { return civ3::ftol(static_cast<double>(pl.score().get())); }, true);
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
		const int32_t parts = civ3::the_scenario().rules().spaceship_part_count();
		fill(0, [&](Player pl) {
			int32_t built = 0;
			for (int32_t k = 0; k < civ3::the_scenario().rules().spaceship_part_count(); ++k)
				if (pl.spaceship_parts()[k].get() >= the_scenario().rules().spaceship_parts()[k].get()) ++built;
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
		gaddr<char> name = nullptr;
		bool found = false;
		for (int32_t p = 1; p < int32_t{Player::count} && !found; ++p) {
			const Player pl = civ3::player(p);
			if (!civ3::game::player_in_game(pl.id())) continue;
			if (!players::count_wonders_with_flag(pl, united_nations, City::none())) continue;
			best = p;
			name = players::civ_formal_name(pl);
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
		Field<int32_t> alive = victory_row_count();
		alive = 0;
		const int32_t ally = biq::game_setup::has_alliances(civ3::the_scenario().game_setup()) ? alliance_of(own.race()) : 0;
		for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
			const Player pl = civ3::player(p);
			if (!civ3::game::player_in_game(pl.id()) || p == sp) continue;
			if (biq::game_setup::has_alliances(civ3::the_scenario().game_setup()) && ally &&
			    alliance_of(pl.race()) == ally)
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
		Field<int32_t> wonders = victory_row_count();
		wonders = 0;
		int32_t own_built = 0, others_built = 0;
		const Scenario scenario = the_scenario();
		for (int32_t b = 0; b < scenario.building_count(); ++b) {
			if ((scenario.buildings()[b].characteristics() & biq::Building::wonder) != biq::Building::wonder) continue;
			wonders += 1;
			if (!game::wonder_built(game, b)) continue;
			for (int32_t q = 0; q < int32_t{Player::count}; ++q) {
				const Player pl = civ3::player(q);
				if (!civ3::game::player_in_game(pl.id()) || !players::has_wonder(pl, b)) continue;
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
		fill(0, [&](Player pl) { return players::count_kings(pl); }, false);
		w.label_at(label_font, label::regicide, left + 0xa7, at_y);
		w.label_right((game.flags() & all_kings_games) ? label::lose_all_kings : label::lose_one_king, left + 0x174, at_y);
		w.label_plain(label::kings_left, left + 0x1c4, at_y);
		w.number(own_value(), left + 0x29b, at_y);
		w.rival_columns(values, best, at_y, left);
	}

	w.label_plain(label::show, left + 0x96, top + 0x2a2);
}

} // namespace

void victory_status_draw(VictoryStatus self) {
	constexpr uint32_t depth = 0x3c;
	const ScrollBar bar = self.scroll_bar();
	const bool scrolls = victory_status_scrolls() != 0;
	if (self.page() == VictoryStatus::status) {
		if (scrolls) bar.as<::civ3::Window>().close();
		draw_conditions(self);
		return;
	}
	if (scrolls) bar.as<::civ3::Window>().open(0);
	const Writer w{depth, self.form().surface(), 0};
	const int32_t left = centred(civ3::the_scenario().screen_width(), self.histograph_art().width());
	const int32_t top = centred(civ3::the_scenario().screen_height(), self.histograph_art().height());
	engine::sprite_draw(self.histograph_art(), w.surface, static_cast<uint32_t>(left), static_cast<uint32_t>(top), Palette::none());
	if (const gaddr<char> t = w.text(label::histograph)) w.centred_in(self.title_font().get(), t, left + 0x8e, top + 0x15, 0x258);
	if (const gaddr<char> t = w.text(label::histograph_score))
		engine::surface_draw_text_centered_at_with_font(w.surface, *self.title_font(), t, static_cast<uint32_t>(left + 0x369), static_cast<uint32_t>(top + 0x15), static_cast<uint32_t>(std::strlen(chars(t))));
	histograph_draw_graph(self, self.range_from().get(), self.range_to().get(), w.surface.ptr().as<Surface>(), 0x8e, 0x5f, 0x25b, 0x23b, false);
	const DrawingFont default_font(0);
	engine::surface_set_font(w.surface, *self.text_font(), default_font, default_font, default_font);

	// The legend: a box of each civilization shown in its colour, with its
	// name (its alliance's where the alliances win together), spread across
	// the graph's width; its rows go up from the first.
	const int32_t height = self.text_font()->baseline_height() + 6;
	const bool alliances = alliances_win();
	const auto name_of = [&](int32_t k, int32_t a) {
		if (alliances && a) return alliance_name(a);
		return players::civ_formal_name(civ3::player(k));
	};
	const auto width_of = [&](gaddr<char> name) { return static_cast<int32_t>(engine::surface_text_width(w.surface, name)); };
	int32_t widths = 0, count = 0;
	for (int32_t k = 0; k < int32_t{Player::count}; ++k) {
		if (!shown(self, k) || !(the_history().players() & civ3::bit(k))) continue;
		++count;
		const int32_t a = alliances ? alliance_of(civ3::player(k).race()) : 0;
		widths += width_of(name_of(k, a)) + 6;
	}
	const int32_t gap = count <= 1 ? 0 : widths < 0x251 ? (0x251 - widths) / (count - 1) : 5;
	int32_t x = 0x96, y = 0x50;
	for (int32_t k = 0; k < int32_t{Player::count}; ++k) {
		if (!shown(self, k) || !(the_history().players() & civ3::bit(k))) continue;
		const Player pl = civ3::player(k);
		const int32_t a = alliances ? alliance_of(pl.race()) : 0;
		const int32_t box = width_of(name_of(k, a)) + 6;
		if (x + box > 0x2e7) {
			y -= height;
			x = 0x96;
		}
		const uint32_t colour = players::civ_color(pl);
		engine::window_fill_rect(self.form(), static_cast<uint32_t>(x + left), static_cast<uint32_t>(y + top), static_cast<uint32_t>(box), static_cast<uint32_t>(height), colour);
		// The original asks the colour again and leaves it.
		players::civ_color(pl);
		engine::surface_set_style0(w.surface, players::text_color(pl), ~0u, 2, 2);
		if (const gaddr<char> name = name_of(k, a)) w.plain(name, x + left + 3, y + top + 3);
		x += gap + box;
	}
	engine::surface_set_style0(w.surface, black, ~0u, 2, 2);
	if (self.page() == VictoryStatus::victory_points) histograph_draw_points_side(self);
	else histograph_draw_side(self);
	w.label_plain(label::show, left + 0x96, top + 0x2a2);
	if (engine::window_shown(bar.as<Window>())) bar.as<::civ3::Window>().refresh();
}

} // namespace civ3::ui

