// The governor dialog and multiplayer messages use these settings.

#include "civ3/game/native/city_governor_settings.h"

namespace civ3::game {

uint32_t city_set_governor(rc::Cpu&, City city, uint32_t settings) {
	city.governor() = settings;
	return settings;
}

uint32_t city_get_governor(rc::Cpu&, City city) {
	return city.governor();
}

uint32_t city_set_build_never(rc::Cpu&, City city, uint32_t settings) {
	city.build_never() = settings;
	return settings;
}

uint32_t city_get_build_never(rc::Cpu&, City city) {
	return city.build_never();
}

uint32_t city_set_build_often(rc::Cpu&, City city, uint32_t settings) {
	city.build_often() = settings;
	return settings;
}

uint32_t city_get_build_often(rc::Cpu&, City city) {
	return city.build_often();
}

} // namespace civ3::game

CIV3_ADAPTER(city_set_governor, civ3::game::city_set_governor);
CIV3_ADAPTER(city_get_governor, civ3::game::city_get_governor);
CIV3_ADAPTER(city_set_build_never, civ3::game::city_set_build_never);
CIV3_ADAPTER(city_get_build_never, civ3::game::city_get_build_never);
CIV3_ADAPTER(city_set_build_often, civ3::game::city_set_build_often);
CIV3_ADAPTER(city_get_build_often, civ3::game::city_get_build_often);
