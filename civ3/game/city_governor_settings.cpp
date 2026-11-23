// The city's accessors of its governor's settings (0x034 to 0x03c), which
// the governor's dialog and the multiplayer messages of a city's settings
// call.

#include "civ3/game/city.h"
#include "civ3/guest/override.h"

namespace {

using civ3::City;

} // namespace

CIV3_THISCALL(city_set_governor, 1) {
	City(c, c.ecx).governor() = A(0);
	return A(0);
}
CIV3_THISCALL(city_get_governor, 0) { return City(c, c.ecx).governor(); }
CIV3_THISCALL(city_set_build_never, 1) {
	City(c, c.ecx).build_never() = A(0);
	return A(0);
}
CIV3_THISCALL(city_get_build_never, 0) { return City(c, c.ecx).build_never(); }
CIV3_THISCALL(city_set_build_often, 1) {
	City(c, c.ecx).build_often() = A(0);
	return A(0);
}
CIV3_THISCALL(city_get_build_often, 0) { return City(c, c.ecx).build_often(); }
