// A city's citizens (civ3/include/civ3/game/city.h): whether one is a
// specialist, and the city's counts of them by what they are.

#include "civ3/game/city.h"
#include "civ3/game/scenario.h"
#include "civ3/override.h"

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

} // namespace

namespace civ3::citizens {

// It leaves the two kinds in ecx and edx, as the original does: the caller
// of the city's idle workers reads edx's upper half after it.
bool is_specialist(rc::Cpu& c, Citizen z) {
	const int32_t kind = z.worker_type(), other = the_scenario(c).default_citizen();
	c.ecx = static_cast<uint32_t>(kind);
	c.edx = static_cast<uint32_t>(other);
	return kind != other;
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

} // namespace civ3::cities

CIV3_ADAPTER(citizen_is_specialist, civ3::citizens::is_specialist);
CIV3_ADAPTER(city_resisting_citizens, civ3::cities::resisting_citizens);
CIV3_ADAPTER(city_citizen_count, civ3::cities::citizen_count);
CIV3_ADAPTER(city_count_citizens_of_race, civ3::cities::count_citizens_of_race);
CIV3_ADAPTER(city_specialists_of, civ3::cities::specialists_of);
CIV3_ADAPTER(city_citizens_in_state, civ3::cities::citizens_in_mood);
CIV3_ADAPTER(city_idle_workers, civ3::cities::idle_workers);
