// WinMain (0x0056bf90), which the C runtime's start-up calls, and what it
// sets up before the game's run: the AI's flavours' preferences, the units'
// art's tables and lists, and the dimmed colour tables.
//
// The single-instance lock, the screen's metrics, the clock and the
// debugger's output go through the platform (platform/process.h, input.h,
// timer.h); the C runtime's string functions on the command line are the
// host's. The remaster starts the game with an empty command line, so the
// switches below are never found. The original's buffers for a switch's
// name and value (0x104 bytes each, on its stack) take any length here: a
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
#include "civ3/engine/startup.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/game/int_vector.h"
#include "civ3/engine/unit_art.h"
#include "civ3/game/source_literals.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/game/game.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/guest/platform.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/prefs.h"
#include "civ3/game/remarks.h"
#include "civ3/game/scenario_life.h"
#include "civ3/game/win_main.h"
#include "platform/display.h"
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
namespace prefs = civ3::prefs;

CIV3_GLOBAL(instance_mutex, instance_mutex, uint32_t);
CIV3_GLOBAL(yumbo, yumbo, uint8_t);
CIV3_GLOBAL(ai_patrol, ai_patrol, uint8_t);
CIV3_GLOBAL(window_defaults_word, unknown_0074cf90, uint32_t);
// The network lobby's join that the command line asks for: pending, direct
// (a host's), the address to connect to and the player's name; the room
// and the type.
CIV3_GLOBAL(join_pending, mp_join_pending, uint8_t);
CIV3_GLOBAL(join_direct, mp_join_direct, uint8_t);
CIV3_GLOBAL(join_connect, mp_join_connect, char[0x104]);
CIV3_GLOBAL(join_name, mp_join_name, char[0x104]);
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

int32_t pref(gaddr<const char> key, int32_t value) {
	return prefs::read_int(gaddr<const char>(key), value, 0);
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
void read_switches(const char* text) {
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
			join_pending() = 1;
			join_direct() = 1;
		} else if (name == "connect") {
			join_pending() = 1;
			join_direct() = 0;
			civ3::bytes_of(join_connect()).strcpy(value.c_str());
		} else if (name == "name") {
			civ3::bytes_of(join_name()).strcpy(value.c_str());
		} else if (name == "room") {
			civ3::bytes_of(join_address()).strcpy(value.c_str());
		} else if (name == "type") {
			join_type() = decimal(value);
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

// The dimmed colour table's: four of an RGB555 colour each, 7/8 to 4/8 of
// it.
constexpr uint32_t dim_tables = 4;

} // namespace

void civ3::unit_art::init_tables() {
	// By action (19) and direction (9): the action whose animation it plays,
	// none (0) but for those listed, and the direction it is drawn facing.
	const auto actions = art_actions();
	const auto directions = art_directions();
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
	for (uint32_t i = 0; i < 8; ++i) art_mirror()[i] = mirror[i];
}

void civ3::unit_art::init_lists() {
	// Nothing reads these two.
	art_unread()[0] = 30;
	art_unread()[1] = 5;
	// The palettes' list has room for 0xaf entries, and the sheets' starts empty.
	if (!art_palettes()) {
		const DwordList list = DwordList(crt::operator_new(sizeof(DwordListLayout)).as<DwordList>());
		if (list) {
			list.vtable() = CIV3_VTABLE(unit_art_palettes_vtable);
			list.array().set(0);
			list.array().set(crt::operator_new(0xaf * sizeof(Word)).as<Word>());
			list.capacity() = 0xaf;
			list.count() = 0;
		}
		art_palettes().set(list);
	}
	if (!art_sheets()) {
		const DwordList list = DwordList(crt::operator_new(sizeof(DwordListLayout)).as<DwordList>());
		if (list) {
			list.vtable() = CIV3_VTABLE(unit_art_sheets_vtable);
			list.array().set(0);
			list.capacity() = 0;
			list.count() = 0;
		}
		art_sheets().set(list);
	}
	// Six empty sheets: the first three pushes inlined, the others the list's push.
	for (int i = 0; i < 6; ++i) int_vector::push_dword(*art_sheets(), 0);
}

void civ3::unit_art::build_dim_tables() {
	shade_tables().set(crt::operator_new(dim_tables * sizeof(ShadeTableLayout)).as<ShadeTable>());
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
					shade_tables()[t].colors()[index] = static_cast<uint16_t>(value);
				}
	}
}

uint32_t civ3::unit_art::set_up(UnitArt art, UiRect) {
	art.default_step() = std::bit_cast<float>(uint32_t{0x3d072b02});
	for (uint32_t i = 0; i < art.palettes().count; ++i) art.palettes()[i].set(0);
	init_tables();
	init_lists();
	build_dim_tables();
	return 0;
}

void civ3::flavors::read_prefs() {
	int32_t type = pref(::source_literals::str_flavor_relation_type.ptr(), 4);
	if (type > 4 || type < 0) type = 4;
	flavor_relation_type() = type;
	// Percentages, as floats.
	const auto portion = [](int32_t percent) {
		return static_cast<float>(static_cast<double>(percent) * ::source_literals::float_0_01.get());
	};
	flavor_relation_portion() = portion(pref(::source_literals::str_flavor_relation_portion.ptr(), 90));
	flavor_tech_base_portion() = portion(pref(::source_literals::str_flavor_tech_base_portion.ptr(), 30));
}

int32_t civ3::win_main() {
	civ3::storage_t<UiRect> rect_storage{};
	// The original's named mutex, whose handle it keeps: here 1 while this
	// copy holds the lock. Another copy holding it ends this one.
	if (!platform::process::acquire_instance_lock(::source_literals::str_instance_mutex.get())) return 0;
	instance_mutex() = 1;
	civ3::crt::_chmod(::civ3::source_literals::str_conquests_biq.ptr().as<const char>(), 0x100);
	civ3::crt::_chmod(::civ3::image_strings::conquests_mb_path().get(), 0x100);
	// The original calls Intel's sample CPU-info library here (0x0062ce00,
	// filling 0x00b42998) and ignores its result. The only reader of what it
	// finds is the FLC palette loader's choice of copy, which gives the same
	// palette either way (civ3/engine/flc.cpp, flc_color), so the call is
	// left out.
	read_switches(Bytes(civ3::game::command_line()).str().data());
	// The game's random numbers seeded with the time, and the C runtime's.
	civ3::the_game().random().state() = platform::timer::milliseconds();
	civ3::crt::srand(platform::timer::milliseconds());
	window_defaults_word() |= 4;
	const int32_t mode = pref(::source_literals::str_video_mode.ptr(), 0);
	const int32_t keep_res = pref(::source_literals::str_keep_res.ptr(), 0);
	const int32_t quick_start = pref(::source_literals::str_quick_start.ptr(), 0);
	const int32_t no_sound = pref(::civ3::source_literals::str_no_sound.ptr(), 0);
	const int32_t refresh = pref(::source_literals::str_refresh.ptr(), 0);
	// Yumbo's number, a debugging switch [guess].
	yumbo() = pref(::source_literals::str_yumbo.ptr(), 0) == 0x38b;
	const int32_t no_force_feedback = pref(::source_literals::str_no_force_feedback.ptr(), 0);
	ai_patrol() = pref(::source_literals::str_no_ai_patrol.ptr(), 1) == 0;
	civ3::flavors::read_prefs();
	civ3::engine::debug_trace();
	prefs::write_int(::civ3::source_literals::str_voice_quality.ptr().as<const char>(), static_cast<uint32_t>(pref(::civ3::source_literals::str_voice_quality.ptr(), 0)), 0);
	Size size{1024, 768};
	if (keep_res) {
		if (mode) {
			size = video_mode(mode);
		} else {
			// The screen's size (GetSystemMetrics(0) and (1), 0x0056bf90).
			const platform::display::Size screen = platform::display::screen_size();
			size = {bounded(static_cast<int32_t>(screen.width), 1024), bounded(static_cast<int32_t>(screen.height), 768)};
		}
	}
	platform::process::debug_output(civ3::host_text(::civ3::source_literals::str_newline.ptr()));
	constexpr uint32_t start_flags = 0x9a87, icon = 0x8b;
	const uint32_t failed = civ3::engine::engine_start(::source_literals::str_jgl_dll.ptr(), ::source_literals::str_window_title.ptr(), start_flags, icon);
	const uint32_t w = static_cast<uint32_t>(size.width), h = static_cast<uint32_t>(size.height);
	if (!failed) {
		uint32_t mode_failed;
		if (keep_res && mode) mode_failed = engine::window_graphics()->keep_mode(w, h, depth_bits, 1);
		else if (refresh) mode_failed = engine::window_graphics()->set_mode_refresh(w, h, depth_bits, 0, static_cast<uint32_t>(refresh));
		else mode_failed = engine::window_graphics()->set_mode(w, h, depth_bits);
		if (!mode_failed) {
			text_palette().set(static_palette());
			// Magenta, the colour key, RGB555's: the original asks jgl's
			// IsRGB565 (slot 0xb4), which answers 0 (jgl/include/jgl/surface.h,
			// SurfaceFormat).
			color_key() = 0x80007c1f;
			if (!no_sound) {
				const uint32_t window = engine::window_graphics()->window_handle();
				civ3::engine::sound_open_device(window, 2);
			}
			if (!no_force_feedback) {
				const uint32_t window = engine::window_graphics()->window_handle();
				const uint32_t instance = engine::window_graphics()->instance();
				engine::feedback_initialize(instance, window);
			}
			engine::window_graphics()->start();
			const UiRect rect = civ3::local_view<UiRect>(rect_storage);
			rect.left() = 0;
			rect.top() = 0;
			rect.right() = size.width;
			rect.bottom() = size.height;
			unit_art::set_up(the_unit_art(), rect);
			civ3::game::save_version_reset();
			civ3::scenario::run(civ3::the_scenario(), size.width, size.height, quick_start);
			engine::feedback_shutdown();
			civ3::engine::sound_shutdown();
			civ3::engine::engine_shutdown();
		}
	}
	if (instance_mutex()) platform::process::release_instance_lock();
	return 0;
}

