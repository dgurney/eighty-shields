// The culture flip (civ3/include/civ3/game/city.h, player.h): a city's test
// each turn of whether its people go over to another player, and the owner's
// turns of the loss of its capital that make it likelier.
//
// The original reads the owner's fields through the players_ globals,
// indexed by the city's owner, and the other player's through its address;
// the hand-written code does the same, as the tester keeps the two apart.
// neighbor_offset's offsets stay in a frame of their own (the original's
// are 4 bytes lower, and nothing reads them after), and the calls are below
// them.

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/game/source_literals.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/game/state.h"

namespace {

using civ3::Citizen;
using civ3::City;
using civ3::Game;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
// The tiles around a city whose territory counts (neighbor_offset's 1 to
// 20), and how many of them count for nothing.
constexpr int32_t area_tiles = 21, free_tiles = 2;
// The most a player's claim on a city counts before its multipliers, and
// the most its culture multiplies it by.
constexpr int32_t most_claim = 10, most_culture = 4;
// The limit of the draw where either capital is missing, the scale of the
// distances' ratio and its bounds.
constexpr int32_t plain_limit = 2000, distance_scale = 2000, least_limit = 500, most_limit = 8000;
// count_units_at's filter of the units that quell a city's people, as a
// new capital counts them [guess].
constexpr uint32_t quelling_units = 4;

// cdq; xor; sub: INT32_MIN stays itself.

// idiv's: a divide error for none and for the one quotient that does not fit.

// A city's distance from another, as the original inlines it: the larger
// of the axes' distances less half the rest, rounded up, which is about the
// diagonal moves' count.
int32_t distance(const Map& map, const City& a, const City& b) {
	const int32_t dx = civ3::wrapping_abs(civ3::map::distance_x(map, a.x(), b.x()));
	const int32_t dy = civ3::wrapping_abs(civ3::map::distance_y(map, a.y(), b.y()));
	const int32_t most = dx > dy ? dx : dy, least = dx < dy ? dx : dy;
	return most - ((dy + dx) / 2 - least + 1) / 2;
}

} // namespace

namespace civ3::cities {

// neighbor_offset's offsets are at -0xc and -8.
bool culture_flip(City city) {

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	if (city.flip_grace() > 0) {
		city.flip_grace() -= 1;
		return false;
	}
	const Game game = the_game();
	if (!(game.flags() & Game::cultural_conversions)) return false;
	const int32_t capital_id = player(city.owner()).capital();
	if (city.id() == capital_id) return false;
	const City capital = find_city(the_city_list(), capital_id);
	const Map map = the_map();

	for (int32_t k = 1; k < static_cast<int32_t>(Player::count); ++k) {
		const Player p = player(k);
		if (!(game.player_bits() & civ3::bit(p.id())) || k == int32_t{city.owner()}) continue;

		// Its claim: the city's citizens of its race, those of them that
		// resist (any race's for -1, as the inlined count has it), and the
		// tiles around in its territory but two.
		const IdList citizens = city.citizens();
		int32_t nationals = 0, resisting = 0;
		const int32_t race = p.race();
		for (int32_t i = 0; i <= citizens.last(); ++i) {
			const Citizen z(citizens.object(i).as<Citizen>());
			if (z && z.race() == race) ++nationals;
		}
		for (int32_t i = 0; i <= citizens.last(); ++i) {
			const Citizen z(citizens.object(i).as<Citizen>());
			if (z && z.status() && (race == -1 || z.race() == race)) ++resisting;
		}
		int32_t territory = 0;
		for (int32_t n = 1; n < area_tiles; ++n) {
			map::neighbor_offset(n, dx.ptr(), dy.ptr());
			const int32_t x = map::wrap_x(map, city.x() + dx);
			const int32_t y = map::wrap_y(map, city.y() + dy);
			if (!map::in_bounds(map, x, y)) continue;
			const int32_t index = static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xffff) >> 1)) & 0xffff);
			const Tile t = map::tile(map, index);
			if (t.get_territory() == static_cast<uint32_t>(k)) ++territory;
		}
		const int32_t beyond = territory - free_tiles;
		int32_t claim = (beyond < 0 ? 0 : beyond) + resisting + nationals;
		if (claim >= most_claim)
			claim = most_claim;
		else if (claim <= 0)
			continue;

		// Doubled in disorder and where its culture in the city is above the
		// owner's, scaled by the two players' culture, halved in a
		// celebration, and less the people the units there quell.
		const uint32_t status = city.status();
		if (status & City::civil_disorder) claim = claim + claim;
		const int32_t owner = city.owner();
		if (city.culture()[k] > city.culture()[owner]) claim = claim + claim;
		const int32_t ours = player(owner).culture().total() + 1;
		const int32_t theirs = p.culture().total() + 1;
		claim = theirs > ours * most_culture ? claim * most_culture : civ3::checked_div(theirs * claim, ours, "city_culture_flip");
		if (status & City::celebrating) claim /= 2;
		// The original counts the units twice, for its test and for the
		// difference.
		const auto quelled = [&] {
			const int32_t level = player(city.owner()).difficulty();
			const int32_t each = the_scenario().difficulties()[level].quelled_citizens();
			return map::count_units_at(city.x(), city.y(), quelling_units, -1, 0, -1) * each;
		};
		if (claim - quelled() < 0) continue;
		claim = claim - quelled();
		if (claim <= 0) continue;

		// The draw's limit: by the distances from its capital and the
		// owner's where both have one, the city the likelier to go the
		// nearer it is to its capital than to the owner's. The claim is
		// 1.4 times as much (truncated) while the owner's turns of the loss
		// of its capital last.
		int32_t limit = plain_limit;
		const City theirs_capital = find_city(the_city_list(), p.capital());
		if (capital && theirs_capital) {
			const int32_t far = distance(map, city, theirs_capital) * distance_scale;
			limit = civ3::checked_div(far, distance(map, city, capital), "city_culture_flip");
			if (limit < least_limit)
				limit = least_limit;
			else if (limit > most_limit)
				limit = most_limit;
		}
		if (players::capital_loss_turns(player(int32_t{city.owner()}), k))
			claim = civ3::ftol(static_cast<double>(claim) * static_cast<double>(civ3::source_literals::float_1_4.get()));
		if ((random::draw(game.random(), static_cast<uint32_t>(limit)) & 0xffff) >= claim) continue;
		players::capture_city(p, city, Unit{0}, true, true);
		if (int32_t{city.owner()} == k) return true;
	}
	return false;
}

} // namespace civ3::cities

namespace civ3::players {

int32_t capital_loss_turns(Player p, int32_t other) {
	return other == p.id() ? 0 : p.capital_loss_turns().get();
}

} // namespace civ3::players

