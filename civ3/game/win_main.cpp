// WinMain (0x0056bf90), which the C runtime's start-up calls, and what it
// sets up before the game's run: the AI's flavours' preferences, the units'
// art's tables and lists, and the dimmed colour tables.
//
// The single-instance lock, the command line, the screen's metrics, the
// clock and the debugger's output go through the platform
// (platform/process.h, input.h, timer.h); the C runtime's string functions
// on the command line are the host's. The original's buffers for a switch's
// name and value (0x104 bytes each, on its stack) take any length here: the
// platform's command line has no switches (hle/src/k32_process.cpp), and a
// longer one overruns the original's frame.
//
// The switches are "+host", "+connect <address>", "+name <name>", "+room
// <room>" and "+type <number>", a network game's join, each value up to the
// next '+' less the character before it (the space), its quotes at either
// end taken off. Where a '+' follows a switch's name at once, the value is
// the one before, as the original's strncpy of no bytes leaves its buffer;
// it also writes a NUL below the buffer, into the rectangle of the units'
// art, which it writes whole before it passes it on.

#include "civ3/game/image_strings.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/libs/cpu_info.h"
#include "civ3/ui/mp_lobby.h"
#include "civ3/game/int_vector.h"
#include "civ3/engine/unit_art.h"
#include "civ3/game/source_literals.h"
#include "civ3/engine/native/audio.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/native/engine_start.h"
#include "civ3/game/native/game_start.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/guest/platform.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario_life.h"
#include "civ3/game/win_main.h"
#include "platform/input.h"
#include "platform/process.h"
#include "platform/timer.h"

#include <bit>
#include <cstring>
#include <string>
#include <string_view>

namespace {
namespace source_literals {

CIV3_LITERAL(float_0_01, float, 0x1.47ae140000000p-7f);
CIV3_STRING(str_flavor_relation_portion, "FlavorRelationPortion");
CIV3_STRING(str_flavor_relation_type, "FlavorRelationType");
CIV3_STRING(str_flavor_tech_base_portion, "FlavorTechBasePortion");
CIV3_STRING(str_instance_mutex, "smciv3PTW21030");
CIV3_STRING(str_jgl_dll, "jgl.dll");
CIV3_STRING(str_keep_res, "KeepRes");
CIV3_STRING(str_no_ai_patrol, "NoAIPatrol");
CIV3_STRING(str_no_force_feedback, "NoForceFeedback");
CIV3_STRING(str_quick_start, "QuickStart");
CIV3_STRING(str_refresh, "Refresh");
CIV3_STRING(str_video_mode, "Video Mode");
CIV3_STRING(str_window_title, "Sid Meier's Civilization III: Complete");
CIV3_STRING(str_yumbo, "Yumbo");

} // namespace source_literals
} // namespace


namespace {

using civ3::Bytes;
using civ3::gaddr;
using rc::Cpu;
namespace prefs = civ3::prefs;

CIV3_GLOBAL(instance_mutex, instance_mutex, uint32_t);
CIV3_GLOBAL(yumbo, yumbo, uint8_t);
CIV3_GLOBAL(ai_patrol, ai_patrol, uint8_t);
CIV3_GLOBAL(cpu_info_result, cpu_info_result, uint32_t);
CIV3_GLOBAL(window_defaults_word, unknown_0074cf90, uint32_t);
CIV3_GLOBAL(join_address, mp_join_address, char[0x104]);
CIV3_GLOBAL(join_type, mp_join_type, int32_t);
CIV3_GLOBAL(text_palette, text_palette, gaddr<civ3::Palette>);
CIV3_GLOBAL(static_palette, static_palette, civ3::Palette);
CIV3_GLOBAL_INIT(color_key, color_key, uint32_t, 0xff);
CIV3_GLOBAL(art_actions, unit_art_actions, uint32_t[19][9]);
CIV3_GLOBAL(art_directions, unit_art_directions, uint32_t[19][9]);
CIV3_GLOBAL(art_mirror, unit_art_mirror, uint32_t[8]);
CIV3_GLOBAL(art_unread, unit_art_unread, uint32_t[2]);
CIV3_GLOBAL(art_palettes, unit_art_palettes, gaddr<civ3::DwordList>);
CIV3_GLOBAL(art_sheets, unit_art_sheets, gaddr<civ3::DwordList>);
CIV3_GLOBAL(flavor_relation_type, flavor_relation_type, int32_t);
CIV3_GLOBAL_INIT(flavor_relation_portion, flavor_relation_portion, float, 0x1.cccccc0000000p-1f);
CIV3_GLOBAL_INIT(flavor_tech_base_portion, flavor_tech_base_portion, float, 0x1.3333340000000p-2f);

struct ShadeTableLayout {
	uint16_t colors[0x8000];
};
static_assert(sizeof(ShadeTableLayout) == 0x10000);

struct ShadeTable : civ3::View<ShadeTable, ShadeTableLayout> {
	using View::View;
	CIV3_FIELDS(colors)
};

CIV3_GLOBAL(shade_tables, resource_shade, gaddr<ShadeTable>);

int32_t pref(Cpu& c, gaddr<const char> key, int32_t value) {
	return civ3::direct<prefs::read_int>(c, gaddr<const char>(key), value, 0);
}

// atoi's: white space, a sign and decimal digits, wrapping.
int32_t decimal(std::string_view s) {
	size_t i = 0;
	while (i < s.size() && (s[i] == ' ' || (s[i] >= '\t' && s[i] <= '\r'))) ++i;
	const char sign = i < s.size() ? s[i] : 0;
	if (sign == '-' || sign == '+') ++i;
	uint32_t total = 0;
	for (; i < s.size() && s[i] >= '0' && s[i] <= '9'; ++i) total = total * 10 + static_cast<uint32_t>(s[i] - '0');
	return static_cast<int32_t>(sign == '-' ? 0 - total : total);
}

// The switches of the command line (`text`, to its NUL), a network game's
// join.
void read_switches(Cpu& c, const char* text) {
	std::string value;
	const char* p = text;
	while (p && *p) {
		const char* plus = std::strstr(p, "+");
		if (!plus) break;
		p = plus + 1;
		std::string name;
		while (*p && *p != ' ') name += *p++;
		if (*p) ++p;
		if (const char* next = std::strstr(p, "+")) {
			const size_t n = static_cast<size_t>(next - p);
			if (n) value.assign(p, n - 1);
		} else {
			value = p;
			p = nullptr;
		}
		// The quotes at its ends.
		std::string unquoted;
		for (size_t i = 0; i < value.size(); ++i)
			if ((i != 0 && i != value.size() - 1) || value[i] != '"') unquoted += value[i];
		value = unquoted;
		if (name == "host") {
			civ3::mp_join_pending(c) = 1;
			civ3::mp_join_direct(c) = 1;
		} else if (name == "connect") {
			civ3::mp_join_pending(c) = 1;
			civ3::mp_join_direct(c) = 0;
			civ3::bytes_of(civ3::mp_join_connect(c)).strcpy(value.c_str());
		} else if (name == "name") {
			civ3::bytes_of(civ3::mp_join_name(c)).strcpy(value.c_str());
		} else if (name == "room") {
			civ3::bytes_of(join_address(c)).strcpy(value.c_str());
		} else if (name == "type") {
			join_type(c) = decimal(value);
		}
	}
}

// The display's modes that the preferences' Video Mode names, by the width it
// is at least, and the screen's size within the bounds of a size the game
// draws.
struct Size {
	int32_t width, height;
};
Size video_mode(int32_t mode) {
	if (mode >= 1600) return {1600, 1200};
	if (mode >= 1280) return {1280, 1024};
	if (mode >= 1152) return {1152, 864};
	return {1024, 768};
}
int32_t bounded(int32_t v, int32_t least) { return v < least ? least : v > 0x2000 ? 0x2000 : v; }

constexpr int32_t depth_bits = 16;

// The rectangle of the units' art, where the original's frame has it: its
// one local whose address it passes on.
constexpr uint32_t rect_depth = 0x31c;

// The dimmed colour table's: four of an RGB555 colour each, 7/8 to 4/8 of
// it.
constexpr uint32_t dim_tables = 4;

} // namespace

void civ3::unit_art::init_tables(Cpu& c) {
	// By action (19) and direction (9): the action whose animation it plays,
	// none (0) but for those listed, and the direction it is drawn facing.
	const auto actions = art_actions(c);
	const auto directions = art_directions(c);
	civ3::bytes_of(actions).fill(0, 19 * 9 * sizeof(uint32_t));
	for (uint32_t action = 0; action < 19; ++action)
		for (uint32_t d = 0; d < 9; ++d) directions[action][d] = d;
	constexpr struct {
		uint32_t row, action;
	} played[] = {{2, 2}, {6, 0}, {3, 4}, {4, 5}, {5, 3}, {7, 0}, {10, 0}, {12, 0},
	              {13, 0xd}, {14, 0xe}, {15, 0xf}, {16, 0x10}, {17, 0x11}, {11, 0xb}, {18, 0x12}};
	for (uint32_t d = 0; d < 9; ++d)
		for (const auto& p : played) actions[p.row][d] = p.action;
	// The directions mirrored: 0 to 7 drawn as 4, 3, 2, 1, 0, 7, 6, 5.
	constexpr uint32_t mirror[] = {4, 3, 2, 1, 0, 7, 6, 5};
	for (uint32_t i = 0; i < 8; ++i) art_mirror(c)[i] = mirror[i];
}

void civ3::unit_art::init_lists(Cpu& c) {
	// Nothing reads these two.
	art_unread(c)[0] = 30;
	art_unread(c)[1] = 5;
	// The palettes' list has room for 0xaf entries, and the sheets' starts empty.
	if (!art_palettes(c)) {
		const DwordList list = DwordList(c, direct<crt::operator_new>(c, sizeof(DwordListLayout)).as<DwordList>());
		if (list) {
			list.vtable() = CIV3_VTABLE(unit_art_palettes_vtable);
			list.array().set(0);
			list.array().set(direct<crt::operator_new>(c, 0xaf * sizeof(Word)).as<Word>());
			list.capacity() = 0xaf;
			list.count() = 0;
		}
		art_palettes(c).set(list);
	}
	if (!art_sheets(c)) {
		const DwordList list = DwordList(c, direct<crt::operator_new>(c, sizeof(DwordListLayout)).as<DwordList>());
		if (list) {
			list.vtable() = CIV3_VTABLE(unit_art_sheets_vtable);
			list.array().set(0);
			list.capacity() = 0;
			list.count() = 0;
		}
		art_sheets(c).set(list);
	}
	// Six empty sheets: the first three pushes inlined, the others the list's push.
	for (int i = 0; i < 6; ++i) direct<int_vector::push_dword>(c, *art_sheets(c), 0);
}

void civ3::unit_art::build_dim_tables(Cpu& c) {
	shade_tables(c).set(direct<crt::operator_new>(c, dim_tables * sizeof(ShadeTableLayout)).as<ShadeTable>());
	for (uint32_t t = 0; t < dim_tables; ++t) {
		// Each step of 8 of a component scaled by (4 + t) / 8. The original
		// asks jgl's IsRGB565 (slot 0xb4) for each index and value, which
		// answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
		const uint32_t step = 0x400 + 0x100 * t;
		for (uint32_t r = 0, rs = 0; r < 0x100; r += 8, rs += step)
			for (uint32_t g = 0, gs = 0; g < 0x100; g += 8, gs += step)
				for (uint32_t b = 0, bs = 0; b < 0x100; b += 8, bs += step) {
					const uint32_t index = (r >> 3) << 10 | (g >> 3) << 5 | b >> 3;
					const uint32_t dr = rs >> 8 & 0xff, dg = gs >> 8 & 0xff, db = bs >> 8 & 0xff;
					const uint32_t value = (dr >> 3) << 10 | (dg >> 3) << 5 | db >> 3;
					shade_tables(c)[t].colors()[index] = static_cast<uint16_t>(value);
				}
	}
}

uint32_t civ3::unit_art::set_up(Cpu& c, UnitArt art, UiRect) {
	art.default_step() = std::bit_cast<float>(uint32_t{0x3d072b02});
	for (uint32_t i = 0; i < art.palettes().count; ++i) art.palettes()[i].set(0);
	direct<init_tables>(c);
	direct<init_lists>(c);
	direct<build_dim_tables>(c);
	return 0;
}

void civ3::flavors::read_prefs(Cpu& c) {
	int32_t type = pref(c, ::source_literals::str_flavor_relation_type.ptr(), 4);
	if (type > 4 || type < 0) type = 4;
	flavor_relation_type(c) = type;
	// Percentages, as floats.
	const auto portion = [](int32_t percent) {
		return static_cast<float>(static_cast<double>(percent) * ::source_literals::float_0_01.get());
	};
	flavor_relation_portion(c) = portion(pref(c, ::source_literals::str_flavor_relation_portion.ptr(), 90));
	flavor_tech_base_portion(c) = portion(pref(c, ::source_literals::str_flavor_tech_base_portion.ptr(), 30));
}

int32_t civ3::win_main(Cpu& c, uint32_t, uint32_t, gaddr<const char>, int32_t) {
	civ3::storage_t<UiRect> rect_storage{};
	bool running = false;
	const uint32_t lock = platform::process::lock_instance(c, ::source_literals::str_instance_mutex.get(), running);
	instance_mutex(c) = lock;
	if (lock && running) {
		platform::process::unlock_instance(c, lock);
		return 0;
	}
	civ3::direct<civ3::crt::_chmod>(c, ::civ3::source_literals::str_conquests_biq.ptr().as<const char>(), 0x100);
	civ3::direct<civ3::crt::_chmod>(c, ::civ3::image_strings::conquests_mb_path(c).get(), 0x100);
	direct<::cpu_info>(c, 0, cpu_info_result(c).ptr());
	if (const gaddr<const char> line = civ3::pointer_from_host<const char>(c, platform::process::command_line(c)))
		read_switches(c, Bytes(c, line).str().data());
	// The game's random numbers seeded with the time, and the C runtime's.
	civ3::the_game(c).random().state() = platform::timer::milliseconds(c);
	civ3::direct<civ3::crt::srand>(c, platform::timer::milliseconds(c));
	window_defaults_word(c) |= 4;
	const int32_t mode = pref(c, ::source_literals::str_video_mode.ptr(), 0);
	const int32_t keep_res = pref(c, ::source_literals::str_keep_res.ptr(), 0);
	const int32_t quick_start = pref(c, ::source_literals::str_quick_start.ptr(), 0);
	const int32_t no_sound = pref(c, ::civ3::source_literals::str_no_sound.ptr(), 0);
	const int32_t refresh = pref(c, ::source_literals::str_refresh.ptr(), 0);
	// Yumbo's number, a debugging switch [guess].
	yumbo(c) = pref(c, ::source_literals::str_yumbo.ptr(), 0) == 0x38b;
	const int32_t no_force_feedback = pref(c, ::source_literals::str_no_force_feedback.ptr(), 0);
	ai_patrol(c) = pref(c, ::source_literals::str_no_ai_patrol.ptr(), 1) == 0;
	civ3::direct<civ3::flavors::read_prefs>(c);
	civ3::direct<civ3::engine::debug_trace>(c);
	civ3::direct<prefs::write_int>(c, ::civ3::source_literals::str_voice_quality.ptr().as<const char>(),
	                               static_cast<uint32_t>(pref(c, ::civ3::source_literals::str_voice_quality.ptr(), 0)), 0);
	Size size{1024, 768};
	if (keep_res) {
		if (mode) {
			size = video_mode(mode);
		} else {
			const int32_t w = static_cast<int32_t>(platform::input::metric(c, 0));
			const int32_t h = static_cast<int32_t>(platform::input::metric(c, 1));
			size = {bounded(w, 1024), bounded(h, 768)};
		}
	}
	platform::process::debug_output(c, civ3::host_text(c, ::civ3::source_literals::str_newline.ptr()));
	constexpr uint32_t start_flags = 0x9a87, icon = 0x8b;
	const uint32_t failed = civ3::direct<civ3::engine::engine_start>(c, ::source_literals::str_jgl_dll.ptr(),
		::source_literals::str_window_title.ptr(), start_flags, icon);
	const uint32_t w = static_cast<uint32_t>(size.width), h = static_cast<uint32_t>(size.height);
	if (!failed) {
		uint32_t mode_failed;
		if (keep_res && mode) mode_failed = engine::window_graphics(c)->keep_mode(c, w, h, depth_bits, 1);
		else if (refresh) mode_failed = engine::window_graphics(c)->set_mode_refresh(c, w, h, depth_bits, 0, static_cast<uint32_t>(refresh));
		else mode_failed = engine::window_graphics(c)->set_mode(c, w, h, depth_bits);
		if (!mode_failed) {
			text_palette(c).set(static_palette(c));
			// Magenta, the colour key, RGB555's: the original asks jgl's
			// IsRGB565 (slot 0xb4), which answers 0 (jgl/include/jgl/surface.h,
			// SurfaceFormat).
			color_key(c) = 0x80007c1f;
			if (!no_sound) {
				const uint32_t window = engine::window_graphics(c)->window_handle(c);
				civ3::direct<civ3::engine::sound_open_device>(c, window, 2);
			}
			if (!no_force_feedback) {
				const uint32_t window = engine::window_graphics(c)->window_handle(c);
				const uint32_t instance = engine::window_graphics(c)->instance(c);
				direct<engine::feedback_initialize>(c, instance, window);
			}
			engine::window_graphics(c)->start(c);
			const UiRect rect = civ3::local_view<UiRect>(rect_storage);
			rect.left() = 0;
			rect.top() = 0;
			rect.right() = size.width;
			rect.bottom() = size.height;
			direct_at<unit_art::set_up>(c, rect_depth, the_unit_art(c), rect);
			civ3::direct<civ3::game::save_version_reset>(c);
			civ3::direct_at<civ3::scenario::run>(c, rect_depth, civ3::the_scenario(c), size.width, size.height,
			                                      quick_start);
			direct<engine::feedback_shutdown>(c);
			civ3::direct<civ3::engine::sound_shutdown>(c);
			civ3::direct<civ3::engine::engine_shutdown>(c);
		}
	}
	if (const uint32_t held = instance_mutex(c)) platform::process::unlock_instance(c, held);
	return 0;
}

CIV3_ADAPTER(win_main, civ3::win_main);
CIV3_ADAPTER(unit_art_set_up, civ3::unit_art::set_up);
CIV3_ADAPTER(unit_art_init_tables, civ3::unit_art::init_tables);
CIV3_ADAPTER(unit_art_init_lists, civ3::unit_art::init_lists);
CIV3_ADAPTER(unit_art_build_dim_tables, civ3::unit_art::build_dim_tables);
CIV3_ADAPTER(flavor_prefs_read, civ3::flavors::read_prefs);
