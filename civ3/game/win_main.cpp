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

#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario_life.h"
#include "civ3/game/win_main.h"
#include "civ3/override.h"
#include "platform/input.h"
#include "platform/process.h"
#include "platform/timer.h"

#include <cstring>
#include <string>
#include <string_view>

CIV3_HAND_WRITTEN(cpu_info);
CIV3_HAND_WRITTEN(debug_trace);
CIV3_HAND_WRITTEN(engine_start);
CIV3_HAND_WRITTEN(engine_shutdown);
CIV3_HAND_WRITTEN(sound_open_device);
CIV3_HAND_WRITTEN(sound_shutdown);
CIV3_HAND_WRITTEN(feedback_initialize);
CIV3_HAND_WRITTEN(feedback_shutdown);
CIV3_RECOMPILED(srand);
CIV3_HAND_WRITTEN(save_version_reset);
CIV3_HAND_WRITTEN(dword_list_push);

namespace {

using civ3::gaddr;
using rc::Cpu;
namespace globals = civ3::globals;
namespace prefs = civ3::prefs;

uint32_t rd32(const Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr32(Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

int32_t pref(Cpu& c, uint32_t key, int32_t value) {
	return civ3::direct<prefs::read_int>(c, gaddr<const char>(key), value, 0);
}

// strcpy's: the bytes and the NUL.
void put(Cpu& c, uint32_t to, std::string_view s) {
	std::memcpy(civ3::ptr(c, to), s.data(), s.size());
	rc::wr8(c.mem, to + static_cast<uint32_t>(s.size()), 0);
	RC_AUDIT_WRITE(to, static_cast<uint32_t>(s.size() + 1));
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
			rc::wr8(c.mem, globals::mp_join_pending, 1);
			rc::wr8(c.mem, globals::mp_join_direct, 1);
		} else if (name == "connect") {
			rc::wr8(c.mem, globals::mp_join_pending, 1);
			rc::wr8(c.mem, globals::mp_join_direct, 0);
			put(c, globals::mp_join_connect, value);
		} else if (name == "name") {
			put(c, globals::mp_join_name, value);
		} else if (name == "room") {
			put(c, globals::mp_join_address, value);
		} else if (name == "type") {
			wr32(c, globals::mp_join_type, static_cast<uint32_t>(decimal(value)));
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

// jgl's slots that WinMain calls: the display set to a size and depth, with
// a refresh rate, or kept at a size (KeepRes), its pixel format (1 for
// RGB565), its window and instance, and the start of its frame timing
// [guess].
enum JglSlot : uint32_t {
	jgl_start = 0x10,
	jgl_window = 0x20,
	jgl_instance = 0x24,
	jgl_set_mode = 0x58,
	jgl_set_mode_refresh = 0x5c,
	jgl_keep_mode = 0x60,
	jgl_format = 0xb4,
};
uint32_t jgl(Cpu& c, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	return civ3::call_virtual(c, rd32(c, globals::jgl), slot, args);
}

constexpr int32_t depth_bits = 16;

// The rectangle of the units' art, where the original's frame has it: its
// one local whose address it passes on.
constexpr uint32_t rect_depth = 0x31c;

// The dimmed colour table's: four of a 15- or 16-bit colour each, 7/8 to
// 4/8 of it, by the pixel format the screen has.
constexpr uint32_t dim_tables = 4, dim_table_bytes = 0x10000;

} // namespace

void civ3::unit_art::init_tables(Cpu& c) {
	// By action (19) and direction (9): the action whose animation it plays,
	// none (0) but for those listed, and the direction it is drawn facing.
	constexpr uint32_t actions = globals::unit_art_actions, directions = globals::unit_art_directions;
	std::memset(ptr(c, actions), 0, 0xab * 4);
	RC_AUDIT_WRITE(actions, 0xab * 4);
	for (uint32_t i = 0; i < 0xab; ++i) wr32(c, directions + 4 * i, i % 9);
	constexpr struct {
		uint32_t row, action;
	} played[] = {{2, 2}, {6, 0}, {3, 4}, {4, 5}, {5, 3}, {7, 0}, {10, 0}, {12, 0},
	              {13, 0xd}, {14, 0xe}, {15, 0xf}, {16, 0x10}, {17, 0x11}, {11, 0xb}, {18, 0x12}};
	for (uint32_t d = 0; d < 9; ++d)
		for (const auto& p : played) wr32(c, actions + 0x24 * p.row + 4 * d, p.action);
	// The directions mirrored: 0 to 7 drawn as 4, 3, 2, 1, 0, 7, 6, 5.
	constexpr uint32_t mirror[] = {4, 3, 2, 1, 0, 7, 6, 5};
	for (uint32_t i = 0; i < 8; ++i) wr32(c, globals::unit_art_mirror + 4 * i, mirror[i]);
}

void civ3::unit_art::init_lists(Cpu& c) {
	// Nothing reads these two.
	wr32(c, globals::unit_art_unread, 30);
	wr32(c, globals::unit_art_unread + 4, 5);
	// The palettes' list, of room for 0xaf, and the sheets' list [guess], of
	// none; each as operator new gives it (none where it fails).
	if (!rd32(c, globals::unit_art_palettes)) {
		const uint32_t list = direct<crt::operator_new>(c, 0x10).addr;
		if (list) {
			wr32(c, list, globals::unit_art_palettes_vtable);
			wr32(c, list + 4, 0);
			wr32(c, list + 4, direct<crt::operator_new>(c, 0xaf * 4).addr);
			wr32(c, list + 8, 0xaf);
			wr32(c, list + 0xc, 0);
		}
		wr32(c, globals::unit_art_palettes, list);
	}
	if (!rd32(c, globals::unit_art_sheets)) {
		const uint32_t list = direct<crt::operator_new>(c, 0x10).addr;
		if (list) {
			wr32(c, list, globals::unit_art_sheets_vtable);
			wr32(c, list + 4, 0);
			wr32(c, list + 8, 0);
			wr32(c, list + 0xc, 0);
		}
		wr32(c, globals::unit_art_sheets, list);
	}
	// Six empty sheets: the first three pushes inlined, the others the list's
	// push, which do the same.
	for (int i = 0; i < 6; ++i) civ3::call_method(c, civ3_dword_list_push, rd32(c, globals::unit_art_sheets), {0});
}

void civ3::unit_art::build_dim_tables(Cpu& c) {
	const uint32_t tables = direct<crt::operator_new>(c, dim_tables * dim_table_bytes).addr;
	wr32(c, globals::resource_shade, tables);
	for (uint32_t t = 0; t < dim_tables; ++t) {
		// Each step of 8 of a component scaled by (4 + t) / 8.
		const uint32_t step = 0x400 + 0x100 * t;
		for (uint32_t r = 0, rs = 0; r < 0x100; r += 8, rs += step)
			for (uint32_t g = 0, gs = 0; g < 0x100; g += 8, gs += step)
				for (uint32_t b = 0, bs = 0; b < 0x100; b += 8, bs += step) {
					const bool index_565 = jgl(c, jgl_format) == 1;
					const uint32_t index = index_565 ? (r >> 3) << 11 | (g >> 2) << 5 | b >> 3
					                                 : (r >> 3) << 10 | (g >> 3) << 5 | b >> 3;
					const uint32_t dr = rs >> 8 & 0xff, dg = gs >> 8 & 0xff, db = bs >> 8 & 0xff;
					const bool value_565 = jgl(c, jgl_format) == 1;
					const uint32_t value = value_565 ? (dr >> 3) << 11 | (dg >> 2) << 5 | db >> 3
					                                 : (dr >> 3) << 10 | (dg >> 3) << 5 | db >> 3;
					// The RGB565 index runs to 0xffdf, past the table's 0x8000
					// entries, into the next table and past the last one's end,
					// as the original's does.
					rc::wr16(c.mem, rd32(c, globals::resource_shade) + 2 * index + dim_table_bytes * t,
					         static_cast<uint16_t>(value));
				}
	}
}

uint32_t civ3::unit_art::set_up(Cpu& c, uint32_t art, gaddr<const void>) {
	wr32(c, art + 0x88, 0x3d072b02);
	std::memset(ptr(c, art + 4), 0, 0x80);
	RC_AUDIT_WRITE(art + 4, 0x80);
	direct<init_tables>(c);
	direct<init_lists>(c);
	direct<build_dim_tables>(c);
	return 0;
}

void civ3::flavors::read_prefs(Cpu& c) {
	int32_t type = pref(c, globals::str_flavor_relation_type, 4);
	if (type > 4 || type < 0) type = 4;
	wr32(c, globals::flavor_relation_type, static_cast<uint32_t>(type));
	// Percentages, as floats: fild, fmul by 0.01 and fstp, rounded as the x87
	// rounds them.
	const auto portion = [&](uint32_t at, int32_t percent) {
		rc::fpush(c, static_cast<double>(percent));
		rc::farith(c, 0, rc::ldf32(c.mem, globals::float_0_01), '*', false);
		rc::wrf32(c.mem, at, static_cast<float>(FST(0)));
		rc::fpop(c);
	};
	portion(globals::flavor_relation_portion, pref(c, globals::str_flavor_relation_portion, 90));
	portion(globals::flavor_tech_base_portion, pref(c, globals::str_flavor_tech_base_portion, 30));
}

CIV3_STDCALL(win_main, 4) {
	bool running = false;
	const uint32_t lock = platform::process::lock_instance(c, globals::str_instance_mutex, running);
	wr32(c, globals::instance_mutex, lock);
	if (lock && running) {
		platform::process::unlock_instance(c, lock);
		return 0;
	}
	civ3::direct<civ3::crt::_chmod>(c, gaddr<const char>(globals::str_conquests_biq), 0x100);
	civ3::direct<civ3::crt::_chmod>(c, gaddr<const char>(rd32(c, globals::conquests_mb_path)), 0x100);
	civ3::call(c, civ3_cpu_info, {0, globals::cpu_info_result});
	if (const uint32_t line = platform::process::command_line(c)) read_switches(c, civ3::ptr(c, line));
	// The game's random numbers seeded with the time, and the C runtime's.
	civ3::the_game(c).random().state() = platform::timer::milliseconds(c);
	civ3::call(c, civ3_srand, {platform::timer::milliseconds(c)});
	wr32(c, globals::unknown_0074cf90, rd32(c, globals::unknown_0074cf90) | 4);
	const int32_t mode = pref(c, globals::str_video_mode, 0);
	const int32_t keep_res = pref(c, globals::str_keep_res, 0);
	const int32_t quick_start = pref(c, globals::str_quick_start, 0);
	const int32_t no_sound = pref(c, globals::str_no_sound, 0);
	const int32_t refresh = pref(c, globals::str_refresh, 0);
	// Yumbo's number, a debugging switch [guess].
	rc::wr8(c.mem, globals::yumbo, pref(c, globals::str_yumbo, 0) == 0x38b);
	const int32_t no_force_feedback = pref(c, globals::str_no_force_feedback, 0);
	rc::wr8(c.mem, globals::ai_patrol, pref(c, globals::str_no_ai_patrol, 1) == 0);
	civ3::direct<civ3::flavors::read_prefs>(c);
	civ3::call(c, civ3_debug_trace);
	civ3::direct<prefs::write_int>(c, gaddr<const char>(globals::str_voice_quality),
	                               static_cast<uint32_t>(pref(c, globals::str_voice_quality, 0)), 0);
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
	platform::process::debug_output(c, globals::str_newline);
	constexpr uint32_t start_flags = 0x9a87, icon = 0x8b;
	const uint32_t failed = civ3::call(c, civ3_engine_start, {globals::str_jgl_dll, globals::str_window_title, start_flags, icon});
	const uint32_t w = static_cast<uint32_t>(size.width), h = static_cast<uint32_t>(size.height);
	if (!failed) {
		uint32_t mode_failed;
		if (keep_res && mode) mode_failed = jgl(c, jgl_keep_mode, {w, h, depth_bits, 1});
		else if (refresh) mode_failed = jgl(c, jgl_set_mode_refresh, {w, h, depth_bits, 0, static_cast<uint32_t>(refresh)});
		else mode_failed = jgl(c, jgl_set_mode, {w, h, depth_bits});
		if (!mode_failed) {
			wr32(c, globals::text_palette, globals::static_palette);
			// Magenta, the colour key, in the screen's format.
			wr32(c, globals::color_key, jgl(c, jgl_format) == 1 ? 0x8000f81f : 0x80007c1f);
			if (!no_sound) {
				const uint32_t window = jgl(c, jgl_window);
				civ3::call(c, civ3_sound_open_device, {window, 2});
			}
			if (!no_force_feedback) {
				const uint32_t window = jgl(c, jgl_window);
				const uint32_t instance = jgl(c, jgl_instance);
				civ3::call(c, civ3_feedback_initialize, {instance, window});
			}
			jgl(c, jgl_start);
			const uint32_t rect = c.esp - rect_depth;
			wr32(c, rect, 0);
			wr32(c, rect + 4, 0);
			wr32(c, rect + 8, w);
			wr32(c, rect + 0xc, h);
			civ3::direct_at<civ3::unit_art::set_up>(c, rect_depth, globals::unit_art, gaddr<const void>(rect));
			civ3::call(c, civ3_save_version_reset);
			civ3::direct_at<civ3::scenario::run>(c, rect_depth, civ3::the_scenario(c), size.width, size.height,
			                                      quick_start);
			civ3::call(c, civ3_feedback_shutdown);
			civ3::call(c, civ3_sound_shutdown);
			civ3::call(c, civ3_engine_shutdown);
		}
	}
	if (const uint32_t held = rd32(c, globals::instance_mutex)) platform::process::unlock_instance(c, held);
	return 0;
}

CIV3_ADAPTER(unit_art_set_up, civ3::unit_art::set_up);
CIV3_ADAPTER(unit_art_init_tables, civ3::unit_art::init_tables);
CIV3_ADAPTER(unit_art_init_lists, civ3::unit_art::init_lists);
CIV3_ADAPTER(unit_art_build_dim_tables, civ3::unit_art::build_dim_tables);
CIV3_ADAPTER(flavor_prefs_read, civ3::flavors::read_prefs);
