// A city's citizens (civ3/include/civ3/game/city.h): whether one is a
// specialist, and the city's counts of them by what they are.

#include "civ3/guest/city_abi.h"
#include "civ3/ui/scenario_art.h"
#include "civ3/source_literals.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/game/biq/citizen.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/culture.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/city.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"

#include <functional>

namespace {

using civ3::Citizen;
using civ3::City;
using civ3::IdList;
using rc::Cpu;

// The citizens of the city for which `counts` holds, as each of the
// originals walks its list.
int32_t count_if(Cpu& c, const City& city, const std::function<bool(Citizen)>& counts) {
	const IdList zs = city.citizens();
	int32_t n = 0;
	for (int32_t i = 0; i <= zs.last(); ++i) {
		const uint32_t z = zs.object(i);
		if (z && counts(Citizen(c, z))) ++n;
	}
	return n;
}

constexpr int32_t percent = 100;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }

int32_t culture_total(const Cpu& c, int32_t player) {
	return civ3::player(c, player).culture().total();
}
civ3::biq::Government government(const Cpu& c, int32_t player) {
	return civ3::the_scenario(c).governments()[u32(
		civ3::player(c, player).government())];
}
// The player that plays the citizen's race, or -1.
int32_t nation(Cpu& c, const Citizen& z) {
	const auto civ = civ3::the_scenario(c).civilizations()[u32(z.race())];
	return civ3::direct<civ3::biq::civilization::player>(c,
		civ3::biq::Civilization(c, civ.addr));
}
// The owner of its city, which the original reads without checking the city.
int32_t owner_of(const Cpu& c, const Citizen& z) {
	return City(c, civ3::the_city_list(c).object(z.city_id())).owner();
}
int32_t draw(Cpu& c, int32_t n) {
	return static_cast<int32_t>(civ3::direct<civ3::random::draw>(c, civ3::the_game(c).random(), n) & 0xFFFF);
}

} // namespace

namespace civ3::citizens {

// It leaves the two kinds in ecx and edx, as the original does: the caller
// of the city's idle workers reads edx's upper half after it.
bool is_specialist(rc::Cpu& c, Citizen z) {
	const int32_t kind = z.worker_type(), other = the_scenario(c).default_citizen();
	city_abi::citizen_kinds(c, kind, other);
	return kind != other;
}

// Of a citizen of another owner, a draw of a hundred against the CULT
// record of the owner's culture over its nation's (culture_opinion), its
// first or its continued chance, with the owner's government's resistance
// modifier toward the nation's government, where the nation has cities and
// is at war with the owner. Its status after its resistance is set so.
uint8_t update_resistance(rc::Cpu& c, Citizen z, bool first) {
	bool resists = false;
	if (z.owner_turn() != -1 && z.owner_race() >= 0) {
		const int32_t p = nation(c, z), owner = owner_of(c, z);
		if (civ3::player(c, p).city_count() > 0 && civ3::player(c, owner).at_war()[u32(p)]) {
			// The original passes the global at 0x00a2a7e8 in ecx, which the opinion does not read.
			const int32_t level = direct<culture::opinion>(c, gaddr<void>(culture::opinion_receiver(c).addr),
				culture_total(c, owner), culture_total(c, p));
			const biq::Culture record = the_scenario(c).cultures()[u32(level)];
			const int32_t chance = first ? record.initial_resistance_chance() : record.continued_resistance_chance();
			const int32_t modifier = government(c, owner).relations()[u32(
				civ3::player(c, p).government())].resistance_modifier();
			resists = draw(c, percent) < static_cast<int32_t>(u32(modifier) + u32(chance));
		}
	}
	direct<set_resisting>(c, z, resists);
	return z.status();
}

// A citizen of another owner that does not resist, held by the owner longer
// than its race was its own before, whose owner's culture is above its
// nation's, takes the owner's race on a draw of a hundred below the owner's
// government's assimilation.
bool assimilate(rc::Cpu& c, Citizen z) {
	if (z.owner_turn() == -1 || z.owner_race() < 0) return false;
	const int32_t p = nation(c, z), owner = owner_of(c, z);
	if (z.status()) return false;
	const int32_t turn = the_game(c).turn();
	if (minus(turn, z.owner_turn()) <= minus(z.owner_turn(), z.race_turn())) return false;
	if (culture_total(c, owner) <= culture_total(c, p)) return false;
	if (draw(c, percent) >= government(c, owner).assimilation()) return false;
	z.race() = z.owner_race();
	z.race_turn() = the_game(c).turn();
	z.owner_race() = -1;
	z.owner_turn() = -1;
	return true;
}

// Its tip: its CTZN record's name and its nation's formal name in the
// citizens' art's template of its mood, or of a specialist's for one of
// another kind than the default citizen.
void set_tip(rc::Cpu& c, Citizen z) {
	constexpr int32_t specialist_template = 4;
	constexpr uint32_t none = 0xFFFFFFFFu;
	z.tip().bytes()[0] = 0;
	const auto ctzn = civ3::the_scenario(c).citizens()[u32(z.worker_type())];
	civ3::direct<civ3::engine::text_param_string>(c, 0, ctzn.name().addr, static_cast<int32_t>(none),
		static_cast<int32_t>(none));
	const uint32_t q = u32(nation(c, z));
	const uint32_t formal = civ3::direct<civ3::players::civ_formal_name>(c,
		civ3::Player(c, civ3::player(c, q).addr)).addr;
	civ3::direct<civ3::engine::text_param_string>(c, 1, formal, static_cast<int32_t>(none),
		static_cast<int32_t>(none));
	const int32_t k = z.worker_type() != the_scenario(c).default_citizen() ? specialist_template : z.mood().get();
	civ3::direct<civ3::engine::process_text_snippet>(c,
		the_citizen_art(c).description_templates()[u32(k)].addr, z.tip().addr);
}

} // namespace civ3::citizens

namespace civ3::cities {

int32_t resisting_citizens(rc::Cpu& c, City city, int32_t race) {
	return count_if(c, city, [&](Citizen z) { return z.status() != 0 && (race == -1 || z.race() == race); });
}

int32_t citizen_count(rc::Cpu& c, City city) {
	return count_if(c, city, [](Citizen) { return true; });
}

int32_t count_citizens_of_race(rc::Cpu& c, City city, int32_t race) {
	return count_if(c, city, [&](Citizen z) { return z.race() == race; });
}

int32_t specialists_of(rc::Cpu& c, City city, int32_t worker_type) {
	return count_if(c, city, [&](Citizen z) {
		return direct<citizens::is_specialist>(c, z) && z.worker_type() == worker_type;
	});
}

int32_t citizens_in_mood(rc::Cpu& c, City city, int32_t mood) {
	return count_if(c, city, [&](Citizen z) { return z.mood() == mood; });
}

int32_t idle_workers(rc::Cpu& c, City city) {
	return count_if(c, city, [&](Citizen z) {
		return z.status() == 0 && !direct<citizens::is_specialist>(c, z) && z.tile() == 0;
	});
}

Citizen worker_of_tile(rc::Cpu& c, City city, uint32_t tile) {
	const IdList zs = city.citizens();
	for (int32_t i = 0; i <= zs.last(); ++i) {
		const Citizen z(c, zs.object(i));
		if (z && !z.status() && !direct<citizens::is_specialist>(c, z) && uint32_t{z.tile()} == tile) return z;
	}
	return Citizen(c, 0);
}

} // namespace civ3::cities

CIV3_ADAPTER(citizen_update_resistance, civ3::citizens::update_resistance);
CIV3_ADAPTER(citizen_set_tip, civ3::citizens::set_tip);
CIV3_ADAPTER(citizen_assimilate, civ3::citizens::assimilate);
CIV3_ADAPTER(citizen_is_specialist, civ3::citizens::is_specialist);
CIV3_ADAPTER(city_worker_of_tile, civ3::cities::worker_of_tile);
CIV3_ADAPTER(city_resisting_citizens, civ3::cities::resisting_citizens);
CIV3_ADAPTER(city_citizen_count, civ3::cities::citizen_count);
CIV3_ADAPTER(city_count_citizens_of_race, civ3::cities::count_citizens_of_race);
CIV3_ADAPTER(city_specialists_of, civ3::cities::specialists_of);
CIV3_ADAPTER(city_citizens_in_mood, civ3::cities::citizens_in_mood);
CIV3_ADAPTER(city_idle_workers, civ3::cities::idle_workers);

// Its citizens of its owner's race (at the players_ globals, as the
// original reads it) over all of them, 1 for none. What the sacrifice's
// culture weighs.
double civ3::cities::nationals_share(rc::Cpu& c, City city) {
	const int32_t race = civ3::player(c, city.owner()).race();
	const int32_t nationals = count_if(c, city, [&](Citizen z) { return z.race() == race; });
	const int32_t all = count_if(c, city, [](Citizen) { return true; });
	if (all <= 0) return static_cast<double>(::civ3::source_literals::float_1.get());
	return static_cast<double>(nationals) / static_cast<double>(all);
}

CIV3_ADAPTER(city_nationals_share, civ3::cities::nationals_share);
