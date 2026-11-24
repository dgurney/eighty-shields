// A unit type's animation's INI (scenario_unit_art_path, 0x00598a90):
// Art\Units\<folder>\<folder>.INI, its folder the line after its entry in
// Text\PediaIcons.txt, ANIMNAME_<the type's Civilopedia entry>_<the era's>,
// else without the era. A king's or a flag unit's on a holiday is the
// holiday's folder where its INI is there. A unit's (unit_animation_path,
// 0x00598e60) looks first for a scientific leader's entries (_SCI_<era>,
// _SCI) and for a unit of another people than its owner's (_SLAVE_<era>,
// _SLAVE).
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/native/error_message.h"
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

#include <cstring>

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
uint32_t holiday_folder(const rc::Cpu& c, uint16_t month, uint16_t day) {
	const auto folder = [&c](uint32_t k) { return civ3::image_strings::holiday_unit_folders(c)[k].get(); };
	switch (month) {
	case 1: return day == 8 ? folder(0) : 0;
	case 3: return day == 17 ? folder(3) : 0;
	case 10: return day == 31 ? folder(2) : 0;
	case 12: return day == 25 ? folder(1) : 0;
	default: return 0;
	}
}

// The holiday's folder of the local time, which the platform gives in the
// caller's frame at 0x10 below its entry esp; the calls from `depth`.
uint32_t holiday_today(rc::Cpu& c, uint32_t depth) {
	const civ3::Array<civ3::Field<uint16_t>, 8> time = civ3::Frame(c).local<uint16_t[8]>(0x10);
	civ3::platform_at<platform::timer::local_time>(c, depth, time.addr);
	return holiday_folder(c, time[1], time[3]);
}

// Art\Units\<folder>\<folder>.INI.
void ini_path(rc::Cpu& c, uint32_t out, uint32_t folder) {
	civ3::Bytes(c, out).strcpy(civ3::Bytes(c, ::source_literals::str_art_units.ptr().addr));
	civ3::Bytes(c, out).strcat(civ3::Bytes(c, folder));
	civ3::Bytes(c, out).strcat(civ3::Bytes(c, ::civ3::source_literals::str_backslash.ptr().addr));
	civ3::Bytes(c, out).strcat(civ3::Bytes(c, folder));
	civ3::Bytes(c, out).strcat(civ3::Bytes(c, ::source_literals::str_ini_extension.ptr().addr));
}

} // namespace

// (type, era, out, player): the path into `out`; whether the entry of the
// era was found. Where neither entry is, an error says so and `out` keeps
// the second key. The text file is closed only where its line was read,
// and after a holiday's folder too.
bool civ3::units::type_art_path(rc::Cpu& c, Scenario s, int32_t type, int32_t era,
                                gaddr<char> output, int32_t) {
	// The calls go below the frame, which has the time at 0x10 below the
	// entry esp.
	constexpr uint32_t depth = 0x30;
	const UnitType t = s.unit_types()[type];
	const uint32_t out_at = output.addr;
	namespace unit_type = civ3::biq::unit_type;
	uint32_t folder = 0;
	if (unit_type::has_ability(c, t, UnitType::king) || unit_type::has_ability(c, t, UnitType::flag_unit)) {
		folder = holiday_today(c, depth);
		if (folder) {
			ini_path(c, out_at, folder);
			const uint32_t path = civ3::direct_at<civ3::paths::scenario_resolve>(c, depth,
				civ3::Scenario(c, s.addr), out_at, false).addr;
			if (civ3::direct_at<civ3::crt::_access>(c, depth, civ3::gaddr<const char>(path), 4) == -1) folder = 0;
		}
	}
	bool found = false;
	if (!folder) {
		const uint32_t file = civ3::direct_at<civ3::paths::scenario_resolve>(c, depth, civ3::Scenario(c, s.addr),
			::civ3::source_literals::str_pedia_icons.ptr().addr, true).addr;
		const auto key = [&] {
			civ3::Bytes(c, out_at).strcpy(civ3::Bytes(c, ::source_literals::str_anim_name.ptr().addr));
			civ3::Bytes(c, out_at).strcat(civ3::Bytes(c, t.civilopedia_entry().addr));
		};
		key();
		civ3::Bytes(c, out_at).strcat(civ3::Bytes(c, ::civ3::source_literals::str_pedia_separator.ptr().addr));
		civ3::Bytes(c, out_at).strcat(civ3::Bytes(c, s.eras()[era].civilopedia_entry().addr));
		if (!civ3::direct_at<civ3::engine::text_open>(c, depth, file, out_at)) {
			found = true;
			folder = civ3::direct_at<civ3::engine::text_read_line>(c, depth).addr;
		} else {
			key();
			if (!civ3::direct_at<civ3::engine::text_open>(c, depth, file, out_at)) {
				folder = civ3::direct_at<civ3::engine::text_read_line>(c, depth).addr;
			} else {
				constexpr uint32_t none = 0xffffffff;
				civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, file, static_cast<int32_t>(none),
					static_cast<int32_t>(none));
				civ3::direct_at<civ3::engine::text_param_string>(c, depth, 1, out_at, static_cast<int32_t>(none),
					static_cast<int32_t>(none));
				civ3::direct_at<civ3::ui::error_message>(c, depth,
					::civ3::source_literals::str_pedia_icons_missing_entry.ptr().addr, 1);
			}
		}
		if (!folder) return found;
	}
	ini_path(c, out_at, folder);
	civ3::direct_at<civ3::engine::text_close>(c, depth);
	return found;
}

// (unit, era, out, player): the path of the unit's animation's INI into
// `out`, as scenario_unit_art_path's of its type, but before its type's
// entries a scientific leader's (_SCI_<era>, else _SCI) and, for a unit
// whose people is not its owner's, a slave's (_SLAVE_<era>, else _SLAVE),
// where their line is there. Whether an entry of the era was found: only
// those of the era say so. The icons' file is resolved again for each.
bool civ3::units::animation_path(rc::Cpu& c, Scenario s, Unit u, int32_t era,
                                 gaddr<char> output, int32_t) {
	constexpr uint32_t depth = 0x2c;
	const UnitType t = s.unit_types()[u.type()];
	const uint32_t out_at = output.addr;
	namespace unit_type = civ3::biq::unit_type;
	uint32_t folder = 0;
	if (unit_type::has_ability(c, t, UnitType::king) || unit_type::has_ability(c, t, UnitType::flag_unit)) {
		folder = holiday_today(c, depth);
		if (folder) {
			ini_path(c, out_at, folder);
			const uint32_t path = civ3::direct_at<civ3::paths::scenario_resolve>(c, depth,
				civ3::Scenario(c, s.addr), out_at, false).addr;
			if (civ3::direct_at<civ3::crt::_access>(c, depth, civ3::gaddr<const char>(path), 4) == -1) folder = 0;
		}
	}
	bool found = false;
	if (!folder) {
		const auto icons = [&] {
			return civ3::direct_at<civ3::paths::scenario_resolve>(c, depth, civ3::Scenario(c, s.addr),
				::civ3::source_literals::str_pedia_icons.ptr().addr, true).addr;
		};
		const auto key = [&](uint32_t suffix) {
			civ3::Bytes(c, out_at).strcpy(civ3::Bytes(c, ::source_literals::str_anim_name.ptr().addr));
			civ3::Bytes(c, out_at).strcat(civ3::Bytes(c, t.civilopedia_entry().addr));
			if (suffix) civ3::Bytes(c, out_at).strcat(civ3::Bytes(c, suffix));
		};
		const auto with_era = [&](uint32_t suffix) {
			key(suffix);
			civ3::Bytes(c, out_at).strcat(civ3::Bytes(c, s.eras()[era].civilopedia_entry().addr));
		};
		const auto open = [&](uint32_t file) { return static_cast<uint32_t>(civ3::direct_at<civ3::engine::text_open>(c, depth, file,
			out_at)) == 0; };
		const auto line = [&] { return civ3::direct_at<civ3::engine::text_read_line>(c, depth).addr; };
		// A variant's entries: the era's, else the one without it.
		const auto variant = [&](uint32_t era_suffix, uint32_t suffix) {
			const uint32_t file = icons();
			with_era(era_suffix);
			if (open(file)) {
				found = true;
				folder = line();
				return;
			}
			key(suffix);
			if (open(file)) folder = line();
		};
		if (civ3::direct_at<civ3::units::is_scientific_leader>(c, depth, u))
			variant(::source_literals::str_anim_scientific_era.ptr().addr, ::civ3::source_literals::str_unit_icon_scientific.ptr().addr);
		if (!folder && u.race() != civ3::player(c, static_cast<uint32_t>(u.owner().get())).race())
			variant(::source_literals::str_anim_slave_era.ptr().addr, ::source_literals::str_anim_slave.ptr().addr);
		if (!folder) {
			const uint32_t file = icons();
			with_era(::civ3::source_literals::str_pedia_separator.ptr().addr);
			if (open(file)) {
				found = true;
			} else {
				key(0);
				if (!open(file)) {
					constexpr uint32_t none = 0xffffffff;
					civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, file, static_cast<int32_t>(none),
						static_cast<int32_t>(none));
					civ3::direct_at<civ3::engine::text_param_string>(c, depth, 1, out_at,
						static_cast<int32_t>(none), static_cast<int32_t>(none));
					civ3::direct_at<civ3::ui::error_message>(c, depth,
						::civ3::source_literals::str_pedia_icons_missing_entry.ptr().addr, 1);
					return found;
				}
			}
			folder = line();
			if (!folder) return found;
		}
	}
	ini_path(c, out_at, folder);
	civ3::direct_at<civ3::engine::text_close>(c, depth);
	return found;
}

CIV3_ADAPTER(scenario_unit_art_path, civ3::units::type_art_path);
CIV3_ADAPTER(unit_animation_path, civ3::units::animation_path);
