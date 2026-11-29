// A unit type's animation's INI (scenario_unit_art_path, 0x00598a90):
// Art\Units\<folder>\<folder>.INI, its folder the line after its entry in
// Text\PediaIcons.txt, ANIMNAME_<the type's Civilopedia entry>_<the era's>,
// else without the era. A king's or a flag unit's on a holiday is the
// holiday's folder where its INI is there. A unit's (unit_animation_path,
// 0x00598e60) looks first for a scientific leader's entries (_SCI_<era>,
// _SCI) and for a unit of another people than its owner's (_SLAVE_<era>,
// _SLAVE).
#include "civ3/game/interface.h"
#include "civ3/text.h"
#include "civ3/engine/files.h"
#include "civ3/engine/snippets.h"
#include "civ3/guest/frame.h"
#include "civ3/game/image_strings.h"
#include "civ3/game/source_literals.h"
#include "civ3/game/paths.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "platform/timer.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/era.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/game/scenario.h"
#include "civ3/game/state.h"

#include <cstring>

namespace civ3::image_strings {
namespace {

CIV3_GLOBAL_INIT(holiday_unit_folders, holiday_unit_folders, gaddr<const char>[4], {
	str_holiday_unit_folders_0.ptr(),
	str_holiday_unit_folders_1.ptr(),
	str_holiday_unit_folders_2.ptr(),
	str_holiday_unit_folders_3.ptr()
});

} // namespace
} // namespace civ3::image_strings

namespace {
namespace source_literals {

CIV3_STRING(str_anim_name, "ANIMNAME_");
CIV3_STRING(str_anim_scientific_era, "_SCI_");
CIV3_STRING(str_anim_slave, "_SLAVE");
CIV3_STRING(str_anim_slave_era, "_SLAVE_");
CIV3_STRING(str_art_units, "Art\\Units\\");
CIV3_STRING(str_ini_extension, ".INI");

} // namespace source_literals
} // namespace

namespace {

using civ3::biq::UnitType;

// The holidays' folders, by GetLocalTime's month and day: The King on 8
// January, the Leprechaun on 17 March, the Zombie on 31 October and Santa
// on 25 December; 0 on other days.
civ3::gaddr<const char> holiday_folder(uint16_t month, uint16_t day) {
	const auto folder = [](uint32_t k) { return civ3::image_strings::holiday_unit_folders()[k].get(); };
	switch (month) {
	case 1: return day == 8 ? folder(0) : nullptr;
	case 3: return day == 17 ? folder(3) : nullptr;
	case 10: return day == 31 ? folder(2) : nullptr;
	case 12: return day == 25 ? folder(1) : nullptr;
	default: return nullptr;
	}
}

// The holiday folder follows the local date.
civ3::gaddr<const char> holiday_today() {
	const std::tm time = platform::timer::local_time().fields;
	return holiday_folder(static_cast<uint16_t>(time.tm_mon + 1), static_cast<uint16_t>(time.tm_mday));
}

// Art\Units\<folder>\<folder>.INI.
void ini_path(civ3::gaddr<char> out, civ3::gaddr<const char> folder) {
	civ3::cstr::copy(civ3::chars(out), civ3::chars(::source_literals::str_art_units.ptr()));
	civ3::cstr::append(civ3::chars(out), civ3::chars(folder));
	civ3::cstr::append(civ3::chars(out), civ3::chars(::civ3::source_literals::str_backslash.ptr()));
	civ3::cstr::append(civ3::chars(out), civ3::chars(folder));
	civ3::cstr::append(civ3::chars(out), civ3::chars(::source_literals::str_ini_extension.ptr()));
}

} // namespace

// (type, era, out, player): the path into `out`; whether the entry of the
// era was found. Where neither entry is, an error says so and `out` keeps
// the second key. The text file is closed only where its line was read,
// and after a holiday's folder too.
bool civ3::units::type_art_path(Scenario s, int32_t type, int32_t era, gaddr<char> output, int32_t) {
	// The calls go below the frame, which has the time at 0x10 below the
	// entry esp.
	const UnitType t = s.unit_types()[type];
	const gaddr<char> out_at = output;
	namespace unit_type = civ3::biq::unit_type;
	civ3::gaddr<const char> folder = nullptr;
	if (unit_type::has_ability(t, UnitType::king) || unit_type::has_ability(t, UnitType::flag_unit)) {
		folder = holiday_today();
		if (folder) {
			ini_path(out_at, folder);
			const civ3::gaddr<char> path = civ3::paths::scenario_resolve(s, out_at, false);
			if (civ3::crt::_access(civ3::gaddr<const char>(path), 4) == -1) folder = 0;
		}
	}
	bool found = false;
	if (!folder) {
		const civ3::gaddr<char> file = civ3::paths::scenario_resolve(s, ::civ3::source_literals::str_pedia_icons.ptr(), true);
		const auto key = [&] {
			civ3::cstr::copy(civ3::chars(out_at), civ3::chars(::source_literals::str_anim_name.ptr()));
			civ3::cstr::append(civ3::chars(out_at), t.civilopedia_entry());
		};
		key();
		civ3::cstr::append(civ3::chars(out_at), civ3::chars(::civ3::source_literals::str_pedia_separator.ptr()));
		civ3::cstr::append(civ3::chars(out_at), s.eras()[era].civilopedia_entry());
		if (!civ3::engine::text_open(file, out_at)) {
			found = true;
			folder = civ3::engine::text_read_line();
		} else {
			key();
			if (!civ3::engine::text_open(file, out_at)) {
				folder = civ3::engine::text_read_line();
			} else {
				constexpr uint32_t none = 0xffffffff;
				civ3::engine::text_param_string(0, file, static_cast<int32_t>(none), static_cast<int32_t>(none));
				civ3::engine::text_param_string(1, out_at, static_cast<int32_t>(none), static_cast<int32_t>(none));
				civ3::game::the_interface().error(::civ3::source_literals::str_pedia_icons_missing_entry.ptr(), 1);
			}
		}
		if (!folder) return found;
	}
	ini_path(out_at, folder);
	civ3::engine::text_close();
	return found;
}

// (unit, era, out, player): the path of the unit's animation's INI into
// `out`, as scenario_unit_art_path's of its type, but before its type's
// entries a scientific leader's (_SCI_<era>, else _SCI) and, for a unit
// whose people is not its owner's, a slave's (_SLAVE_<era>, else _SLAVE),
// where their line is there. Whether an entry of the era was found: only
// those of the era say so. The icons' file is resolved again for each.
bool civ3::units::animation_path(Scenario s, Unit u, int32_t era, gaddr<char> output, int32_t) {
	const UnitType t = s.unit_types()[u.type()];
	const gaddr<char> out_at = output;
	namespace unit_type = civ3::biq::unit_type;
	civ3::gaddr<const char> folder = nullptr;
	if (unit_type::has_ability(t, UnitType::king) || unit_type::has_ability(t, UnitType::flag_unit)) {
		folder = holiday_today();
		if (folder) {
			ini_path(out_at, folder);
			const civ3::gaddr<char> path = civ3::paths::scenario_resolve(s, out_at, false);
			if (civ3::crt::_access(civ3::gaddr<const char>(path), 4) == -1) folder = 0;
		}
	}
	bool found = false;
	if (!folder) {
		const auto icons = [&] {
			return civ3::paths::scenario_resolve(s, ::civ3::source_literals::str_pedia_icons.ptr(), true);
		};
		const auto key = [&](gaddr<const char> suffix) {
			civ3::cstr::copy(civ3::chars(out_at), civ3::chars(::source_literals::str_anim_name.ptr()));
			civ3::cstr::append(civ3::chars(out_at), t.civilopedia_entry());
			if (suffix) civ3::cstr::append(civ3::chars(out_at), civ3::chars(suffix));
		};
		const auto with_era = [&](gaddr<const char> suffix) {
			key(suffix);
			civ3::cstr::append(civ3::chars(out_at), s.eras()[era].civilopedia_entry());
		};
		const auto open = [&](civ3::gaddr<char> file) { return static_cast<uint32_t>(civ3::engine::text_open(file, out_at)) == 0; };
		const auto line = [&] { return civ3::engine::text_read_line(); };
		// A variant's entries: the era's, else the one without it.
		const auto variant = [&](gaddr<const char> era_suffix, gaddr<const char> suffix) {
			const civ3::gaddr<char> file = icons();
			with_era(era_suffix);
			if (open(file)) {
				found = true;
				folder = line();
				return;
			}
			key(suffix);
			if (open(file)) folder = line();
		};
		if (civ3::units::is_scientific_leader(u))
			variant(::source_literals::str_anim_scientific_era.ptr(), ::civ3::source_literals::str_unit_icon_scientific.ptr());
		if (!folder && u.race() != civ3::player(static_cast<uint32_t>(u.owner().get())).race())
			variant(::source_literals::str_anim_slave_era.ptr(), ::source_literals::str_anim_slave.ptr());
		if (!folder) {
			const civ3::gaddr<char> file = icons();
			with_era(::civ3::source_literals::str_pedia_separator.ptr());
			if (open(file)) {
				found = true;
			} else {
				key(nullptr);
				if (!open(file)) {
					constexpr uint32_t none = 0xffffffff;
					civ3::engine::text_param_string(0, file, static_cast<int32_t>(none), static_cast<int32_t>(none));
					civ3::engine::text_param_string(1, out_at, static_cast<int32_t>(none), static_cast<int32_t>(none));
					civ3::game::the_interface().error(::civ3::source_literals::str_pedia_icons_missing_entry.ptr(), 1);
					return found;
				}
			}
			folder = line();
			if (!folder) return found;
		}
	}
	ini_path(out_at, folder);
	civ3::engine::text_close();
	return found;
}

