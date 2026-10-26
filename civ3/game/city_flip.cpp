// The culture flip (civ3/include/civ3/game/city.h, player.h,
// docs/re/cities.md, "The culture flip"): a city's test each turn of whether
// its people go over to another player, and the owner's turns of the loss
// of its capital that make it likelier. The code is the same in both
// releases but for the frame's size and how GOG tests the flag of
// cultural conversions (the same bit).
//
// The original reads the owner's fields through the players_ globals,
// indexed by the city's owner, and the other player's through its address;
// the hand-written code does the same, as the tester keeps the two apart.
// neighbor_offset's offsets stay where Steam's frame has them (GOG's are 4
// bytes lower, and nothing reads them after), and the calls are below them.

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

namespace {

using civ3::Citizen;
using civ3::City;
using civ3::Culture;
using civ3::Field;
using civ3::Game;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Ptr;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::Difficulty;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(Player::Layout);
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

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
// cdq; xor; sub: INT32_MIN stays itself.
int32_t magnitude(int32_t v) { return v < 0 ? minus(0, v) : v; }

// idiv's: a divide error for none and for the one quotient that does not fit.
int32_t quotient(Cpu& c, int32_t a, int32_t b) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, "city_culture_flip");
	return a / b;
}

// A city's distance from another, as the original inlines it: the larger
// of the axes' distances less half the rest, rounded up, which is about the
// diagonal moves' count.
int32_t distance(Cpu& c, uint32_t depth, const Map& map, const City& a, const City& b) {
	const int32_t dx = magnitude(civ3::direct_at<civ3::map::distance_x>(c, depth, map, a.x(), b.x()));
	const int32_t dy = magnitude(civ3::direct_at<civ3::map::distance_y>(c, depth, map, a.y(), b.y()));
	const int32_t most = dx > dy ? dx : dy, least = dx < dy ? dx : dy;
	return minus(most, plus(minus(plus(dy, dx) / 2, least), 1) / 2);
}

} // namespace

namespace civ3::cities {

// neighbor_offset's offsets are at -0xc and -8.
bool culture_flip(rc::Cpu& c, City city) {
	constexpr uint32_t depth = 0xc;
	const uint32_t dx = c.esp - 0xc, dy = c.esp - 8;
	if (city.flip_grace() > 0) {
		city.flip_grace() -= 1;
		return false;
	}
	const Game game = the_game(c);
	if (!(game.flags() & Game::cultural_conversions)) return false;
	const int32_t capital_id = Field<int32_t>(c.mem, globals::players_capital + u32(int32_t{city.owner()}) * player_size);
	if (city.id() == capital_id) return false;
	const City capital = find_city(the_city_list(c), capital_id);
	const Map map = the_map(c);

	for (int32_t k = 1; k < static_cast<int32_t>(Player::count); ++k) {
		const Player p = player(c, u32(k));
		if (!(game.player_bits() & bit(p.id())) || k == int32_t{city.owner()}) continue;

		// Its claim: the city's citizens of its race, those of them that
		// resist (any race's for -1, as the inlined count has it), and the
		// tiles around in its territory but two.
		const IdList citizens = city.citizens();
		int32_t nationals = 0, resisting = 0;
		const int32_t race = p.race();
		for (int32_t i = 0; i <= citizens.last(); ++i) {
			const Citizen z{c.mem, citizens.object(i)};
			if (z && z.race() == race) ++nationals;
		}
		for (int32_t i = 0; i <= citizens.last(); ++i) {
			const Citizen z{c.mem, citizens.object(i)};
			if (z && z.status() && (race == -1 || z.race() == race)) ++resisting;
		}
		int32_t territory = 0;
		for (int32_t n = 1; n < area_tiles; ++n) {
			direct_at<map::neighbor_offset>(c, depth, n, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
			const int32_t x = direct_at<map::wrap_x>(c, depth, map, plus(city.x(), Field<int32_t>(c.mem, dx)));
			const int32_t y = direct_at<map::wrap_y>(c, depth, map, plus(city.y(), Field<int32_t>(c.mem, dy)));
			if (!direct_at<map::in_bounds>(c, depth, map, x, y)) continue;
			const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff);
			const Tile t = direct_at<map::tile>(c, depth, map, index);
			if (static_cast<uint8_t>(virtual_at(c, depth, t.addr, Tile::get_territory)) == u32(k)) ++territory;
		}
		const int32_t beyond = minus(territory, free_tiles);
		int32_t claim = plus(beyond < 0 ? 0 : beyond, plus(resisting, nationals));
		if (claim >= most_claim)
			claim = most_claim;
		else if (claim <= 0)
			continue;

		// Doubled in disorder and where its culture in the city is above the
		// owner's, scaled by the two players' culture, halved in a
		// celebration, and less the people the units there quell.
		const uint32_t status = city.status();
		if (status & City::civil_disorder) claim = plus(claim, claim);
		const int32_t owner = city.owner();
		if (city.culture()[u32(k)] > city.culture()[u32(owner)]) claim = plus(claim, claim);
		const int32_t ours = plus(Culture(c.mem, globals::players_culture + u32(owner) * player_size).total(), 1);
		const int32_t theirs = plus(p.culture().total(), 1);
		claim = theirs > times(ours, most_culture) ? times(claim, most_culture) : quotient(c, times(theirs, claim), ours);
		if (status & City::celebrating) claim /= 2;
		// The original counts the units twice, for its test and for the
		// difference.
		const auto quelled = [&] {
			const int32_t level = Field<int32_t>(c.mem, globals::players_difficulty + u32(int32_t{city.owner()}) * player_size);
			const int32_t each = Ptr<Difficulty>(c.mem, globals::scenario_difficulties)[u32(level)].quelled_citizens();
			return times(direct_at<map::count_units_at>(c, depth, city.x(), city.y(), quelling_units, -1, 0, -1), each);
		};
		if (minus(claim, quelled()) < 0) continue;
		claim = minus(claim, quelled());
		if (claim <= 0) continue;

		// The draw's limit: by the distances from its capital and the
		// owner's where both have one, the city the likelier to go the
		// nearer it is to its capital than to the owner's. The claim is
		// 1.4 times as much (truncated) while the owner's turns of the loss
		// of its capital last.
		int32_t limit = plain_limit;
		const City theirs_capital = find_city(the_city_list(c), p.capital());
		if (capital && theirs_capital) {
			const int32_t far = times(distance(c, depth, map, city, theirs_capital), distance_scale);
			limit = quotient(c, far, distance(c, depth, map, city, capital));
			if (limit < least_limit)
				limit = least_limit;
			else if (limit > most_limit)
				limit = most_limit;
		}
		if (direct_at<players::capital_loss_turns>(c, depth, player(c, u32(int32_t{city.owner()})), k)) {
			rc::fpush(c, static_cast<double>(claim));
			rc::farith(c, 0, rc::ldf32(c.mem, globals::float_1_4), '*', false);
			claim = static_cast<int32_t>(direct_at<crt::_ftol>(c, depth));
		}
		if ((direct_at<random::draw>(c, depth, game.random(), u32(limit)) & 0xffff) >= claim) continue;
		direct_at<players::capture_city>(c, depth, p, city, Unit{c.mem, 0}, true, true);
		if (int32_t{city.owner()} == k) return true;
	}
	return false;
}

} // namespace civ3::cities

namespace civ3::players {

int32_t capital_loss_turns(rc::Cpu&, Player p, int32_t other) {
	return other == p.id() ? 0 : p.capital_loss_turns().get();
}

} // namespace civ3::players

CIV3_ADAPTER(city_culture_flip, civ3::cities::culture_flip);
CIV3_ADAPTER(player_capital_loss_turns, civ3::players::capital_loss_turns);
