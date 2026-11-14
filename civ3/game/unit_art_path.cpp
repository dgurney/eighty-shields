// A unit type's animation's INI (scenario_unit_art_path, 0x00598a90):
// Art\Units\<folder>\<folder>.INI, its folder the line after its entry in
// Text\PediaIcons.txt, ANIMNAME_<the type's Civilopedia entry>_<the era's>,
// else without the era. A king's or a flag unit's on a holiday is the
// holiday's folder where its INI is there.
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/era.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/scenario.h"
#include "civ3/override.h"

#include <cstring>

CIV3_HAND_WRITTEN(scenario_resolve);
CIV3_HAND_WRITTEN(text_open);
CIV3_HAND_WRITTEN(text_read_line);
CIV3_HAND_WRITTEN(text_close);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(error_message);

namespace {

using civ3::biq::UnitType;

// The holidays' folders, by GetLocalTime's month and day: The King on 8
// January, the Leprechaun on 17 March, the Zombie on 31 October and Santa
// on 25 December; 0 on other days.
uint32_t holiday_folder(rc::Cpu& c, uint16_t month, uint16_t day) {
	const uint32_t folders = civ3::globals::holiday_unit_folders;
	const auto folder = [&](uint32_t k) { return rc::rd32(c.mem, folders + 4 * k); };
	switch (month) {
	case 1: return day == 8 ? folder(0) : 0;
	case 3: return day == 17 ? folder(3) : 0;
	case 10: return day == 31 ? folder(2) : 0;
	case 12: return day == 25 ? folder(1) : 0;
	default: return 0;
	}
}

// Art\Units\<folder>\<folder>.INI.
void ini_path(rc::Cpu& c, char* out, uint32_t folder) {
	std::strcpy(out, civ3::ptr(c, civ3::globals::str_art_units));
	std::strcat(out, civ3::ptr(c, folder));
	std::strcat(out, civ3::ptr(c, civ3::globals::str_backslash));
	std::strcat(out, civ3::ptr(c, folder));
	std::strcat(out, civ3::ptr(c, civ3::globals::str_ini_extension));
}

} // namespace

// (type, era, out, player): the path into `out`; whether the entry of the
// era was found. Where neither entry is, an error says so and `out` keeps
// the second key. The text file is closed only where its line was read,
// and after a holiday's folder too.
CIV3_THISCALL(scenario_unit_art_path, 4) {
	// The calls go below the frame, which has the time at 0x10 below the
	// entry esp.
	constexpr uint32_t depth = 0x30;
	const civ3::Scenario s(c, c.ecx);
	const UnitType t = s.unit_types()[A(0)];
	const uint32_t out_at = A(2);
	char* const out = civ3::ptr(c, out_at);
	namespace unit_type = civ3::biq::unit_type;
	uint32_t folder = 0;
	if (unit_type::has_ability(c, t, UnitType::king) || unit_type::has_ability(c, t, UnitType::flag_unit)) {
		const uint32_t time = c.esp - 0x10;
		civ3::import_at(c, depth, civ3::imports::GetLocalTime, {time});
		folder = holiday_folder(c, rc::rd16(c.mem, time + 2), rc::rd16(c.mem, time + 6));
		if (folder) {
			ini_path(c, out, folder);
			const uint32_t path = civ3::method_at(c, depth, civ3_scenario_resolve, s.addr, {out_at, 0});
			if (civ3::direct_at<civ3::crt::_access>(c, depth, civ3::gaddr<const char>(path), 4) == -1) folder = 0;
		}
	}
	bool found = false;
	if (!folder) {
		const uint32_t file = civ3::method_at(c, depth, civ3_scenario_resolve, s.addr, {civ3::globals::str_pedia_icons, 1});
		const auto key = [&] {
			std::strcpy(out, civ3::ptr(c, civ3::globals::str_anim_name));
			std::strcat(out, civ3::ptr(c, t.civilopedia_entry().addr));
		};
		key();
		std::strcat(out, civ3::ptr(c, civ3::globals::str_pedia_separator));
		std::strcat(out, civ3::ptr(c, s.eras()[A(1)].civilopedia_entry().addr));
		if (!civ3::call_at(c, depth, civ3_text_open, {file, out_at})) {
			found = true;
			folder = civ3::call_at(c, depth, civ3_text_read_line);
		} else {
			key();
			if (!civ3::call_at(c, depth, civ3_text_open, {file, out_at})) {
				folder = civ3::call_at(c, depth, civ3_text_read_line);
			} else {
				constexpr uint32_t none = 0xffffffff;
				civ3::call_at(c, depth, civ3_text_param_string, {0, file, none, none});
				civ3::call_at(c, depth, civ3_text_param_string, {1, out_at, none, none});
				civ3::call_at(c, depth, civ3_error_message, {civ3::globals::str_pedia_icons_missing_entry, 1});
			}
		}
		if (!folder) return found;
	}
	ini_path(c, out, folder);
	civ3::call_at(c, depth, civ3_text_close);
	return found;
}
