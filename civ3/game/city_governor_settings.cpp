// The governor dialog and multiplayer messages use these settings.

#include "civ3/game/native/city_governor_settings.h"

namespace civ3::game {

uint32_t city_set_governor(City city, uint32_t settings) {
	city.governor() = settings;
	return settings;
}

uint32_t city_get_governor(City city) {
	return city.governor();
}

uint32_t city_set_build_never(City city, uint32_t settings) {
	city.build_never() = settings;
	return settings;
}

uint32_t city_get_build_never(City city) {
	return city.build_never();
}

uint32_t city_set_build_often(City city, uint32_t settings) {
	city.build_often() = settings;
	return settings;
}

uint32_t city_get_build_often(City city) {
	return city.build_often();
}

} // namespace civ3::game

