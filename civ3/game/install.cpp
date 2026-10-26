// What the game asks of its install, and the files it sees to at its start
// (civ3/include/civ3/game/install.h, docs/re/exe-os.md, 1.4, 2 and 3.4).
//
// The original reads Min_Install under HKLM\SOFTWARE\Infogrames
// Interactive\Civilization III, which only a CD install sets; where it is
// set, the victory movies and the era music are looked for on a CD, found by
// a scan of the drives (Steam 0x00557850, GOG 0x0054c950). Neither the Steam
// nor the GOG install sets it, and the remaster is never a minimal install,
// so the scan stays recompiled and nothing reaches it
// (tools/recomp/data/areas.toml).
//
// The start-up's folders and stale font file go through the C runtime's
// _mkdir, _chmod and remove, which are the platform's (civ3/crt/), and
// leave errno as the originals' do. jgl.dll makes the font file again from
// LSANS.TTF when the font table is made (docs/re/jgl.md).

#include "civ3/game/install.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/paths.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario.h"
#include "civ3/override.h"

#include <cstring>
#include <string>
#include <string_view>

CIV3_HAND_WRITTEN(text_open);
CIV3_HAND_WRITTEN(text_read_line);
CIV3_RECOMPILED(text_read_number);
CIV3_RECOMPILED(text_close);
CIV3_RECOMPILED(text_buffer_check_ptr);
CIV3_RECOMPILED(text_param_int);
CIV3_RECOMPILED(error_message);
CIV3_RECOMPILED(language_set);
CIV3_RECOMPILED(labels_load);
CIV3_RECOMPILED(popup_set_cancel_text);
CIV3_RECOMPILED(popup_set_ok_text);
CIV3_RECOMPILED(explosion_palette_load);
CIV3_RECOMPILED(script_set_path);
CIV3_RECOMPILED(control_set_default_fonts);
CIV3_RECOMPILED(popup_set_heading_fonts);
CIV3_RECOMPILED(popup_set_default_fonts);
CIV3_RECOMPILED(button_set_default_fonts);
CIV3_RECOMPILED(font_table_create);
CIV3_RECOMPILED(font_table_get);
CIV3_RECOMPILED(font_set_default);
CIV3_RECOMPILED(text_colors_set);
CIV3_RECOMPILED(ui_styles_init);

namespace {

namespace crt = civ3::crt;
namespace globals = civ3::globals;
using civ3::gaddr;

uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

// strcpy's: the bytes and the NUL.
void put(rc::Cpu& c, uint32_t to, std::string_view s) {
	std::memcpy(civ3::ptr(c, to), s.data(), s.size());
	rc::wr8(c.mem, to + static_cast<uint32_t>(s.size()), 0);
	RC_AUDIT_WRITE(to, static_cast<uint32_t>(s.size() + 1));
}

// The labels of the popups' buttons, by their offsets in the labels' table,
// which the releases number apart: Cancel and OK.
constexpr uint32_t label_cancel = civ3::off(0x37c, 0x378), label_ok = civ3::off(0x378, 0x374);
// The language (text\version.txt's, or the preferences') whose Cancel keeps
// its case; OK is always in upper case.
constexpr uint32_t language_mixed_case = 2;

// A label of the labels' table in the game's temporary string, in upper
// case where `upper`.
void label_to_temp(rc::Cpu& c, uint32_t at, bool upper) {
	rc::wr8(c.mem, globals::temp_str, 0);
	const uint32_t labels = rd32(c, globals::text_labels);
	const uint32_t s = civ3::call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer, {rd32(c, labels + at)});
	put(c, globals::temp_str, civ3::ptr(c, s));
	if (upper) civ3::call_import(c, civ3::imports::CharUpperA, {globals::temp_str});
}

// The jgl surfaces' pixel format: 1 for RGB565, else RGB555.
bool rgb565(rc::Cpu& c) {
	const uint32_t jgl = rd32(c, globals::jgl);
	return civ3::call_virtual(c, jgl, 0xb4, {}) == 1;
}

// A font of the font table, of a size and a style (bits: 1 bold, 2 italic,
// 4 underlined).
uint32_t font(rc::Cpu& c, uint32_t size, uint32_t style) {
	return civ3::call_method(c, civ3_font_table_get, globals::font_table, {size, style});
}

// The fonts' slots (globals::fonts), by their index.
void set_font(rc::Cpu& c, uint32_t slot, uint32_t size, uint32_t style) {
	wr32(c, globals::fonts + 4 * slot, font(c, size, style));
}

uint32_t slot_font(const rc::Cpu& c, uint32_t slot) { return rd32(c, globals::fonts + 4 * slot); }

// The fonts the start-up makes, in its order: the slots of four sizes, each
// plain, italic, bold and underlined, and of the 12-pixel fonts.
struct Made {
	uint32_t slot, size, style;
};
constexpr Made sixteen[] = {
	{24, 16, 0}, {20, 16, 2}, {19, 16, 1}, {12, 16, 4}, {23, 16, 0}, {18, 16, 2}, {17, 16, 1}, {11, 16, 4},
	{22, 16, 0}, {16, 16, 2}, {15, 16, 1}, {10, 16, 4}, {21, 16, 0}, {14, 16, 2}, {13, 16, 1}, {9, 16, 4},
};
constexpr Made twelve[] = {{3, 12, 0}, {2, 12, 2}, {1, 12, 1}, {0, 12, 4}};

// The text style fields that the start-up sets (globals::ui_defaults): the
// default font, its colour and the popups' font.
constexpr uint32_t ui_font = 0, ui_color = 0x10, ui_popup_font = 0xa0;

} // namespace

bool civ3::install::min_install(rc::Cpu&) { return false; }

void civ3::install::fonts_init(rc::Cpu& c) {
	rc::wr8(c.mem, globals::temp_str, 0);
	put(c, globals::temp_str, civ3::ptr(c, rd32(c, globals::script_file)));
	const gaddr<char> script = civ3::direct<paths::scenario_resolve>(c, the_scenario(c), globals::temp_str, true);
	civ3::call(c, civ3_script_set_path, {script.addr});
	wr32(c, globals::popup_text_flags, 0xb);
	const uint32_t main = rd32(c, globals::default_font);
	civ3::call(c, civ3_control_set_default_fonts, {main, 0, 0});
	civ3::call(c, civ3_popup_set_heading_fonts, {main, 0, 0});
	civ3::call(c, civ3_popup_set_default_fonts, {main, 0, 0, 0});
	// Writable, which the platform needs not for the remove.
	civ3::direct<crt::_chmod>(c, gaddr<const char>(globals::str_lsans_fot), 0x180);
	civ3::direct<crt::remove>(c, gaddr<const char>(globals::str_lsans_fot));
	constexpr uint32_t smallest = 6, largest = 42, flags = 1;
	const uint32_t error = civ3::call_method(c, civ3_font_table_create, globals::font_table,
	                                         {globals::str_lsans_ttf, globals::str_lucida_sans, smallest, largest, flags});
	if (error) {
		civ3::call(c, civ3_text_param_int, {0, error});
		civ3::call(c, civ3_error_message, {globals::str_font_error, error});
	}
	wr32(c, globals::default_font, font(c, 16, 0));
	for (const Made& m : sixteen) set_font(c, m.slot, m.size, m.style);
	// Three of them are smaller on an 800-pixel screen.
	const uint32_t size = rd32(c, globals::screen_width) == 800 ? 12 : 16;
	set_font(c, 8, size, 0);
	set_font(c, 7, size, 2);
	set_font(c, 6, size, 1);
	for (const Made& m : twelve) set_font(c, m.slot, m.size, m.style);
	const uint32_t first = font(c, 16, 0), second = font(c, 16, 0), third = font(c, 16, 0);
	civ3::call(c, civ3_button_set_default_fonts, {second, first, third});
	wr32(c, globals::ui_defaults + ui_font, slot_font(c, 3));
	// White, with the colour key's flag.
	wr32(c, globals::ui_defaults + ui_color, rgb565(c) ? 0x8000ffff : 0x80007fff);
	rgb565(c);
	wr32(c, globals::text_back_color, 0x80000000);
	set_font(c, 5, 24, 0);
	set_font(c, 4, 20, 1);
	wr32(c, globals::popup_text_flags, 0xf);
	civ3::call(c, civ3_font_set_default, {slot_font(c, 8)});
	wr32(c, globals::font_14, font(c, 14, 0));
	civ3::call(c, civ3_text_colors_set, {globals::text_colors});
	wr32(c, globals::ui_defaults + ui_popup_font, slot_font(c, 5));
	const uint32_t s = globals::ui_colors_a, t = globals::ui_colors_b;
	wr32(c, s, 0xff);
	wr32(c, t, 0xff);
	wr32(c, t + 4, 0xff);
	wr32(c, s + 4, 0);
	wr32(c, s + 8, 0);
	wr32(c, t + 8, 0);
	wr32(c, s + 0xc, 0xffffffff);
	wr32(c, s + 0x10, 1);
	wr32(c, s + 0x14, 1);
	const bool c565 = rgb565(c);
	wr32(c, s + 0x1c, 0xff);
	// Grey.
	wr32(c, s + 0x18, c565 ? 0x80008410 : 0x80004210);
	civ3::call(c, civ3_ui_styles_init);
}

bool civ3::install::startup_init(rc::Cpu& c) {
	for (const uint32_t folder : {globals::str_saves, globals::str_saves_auto, globals::str_scenarios_folder})
		civ3::direct<crt::_mkdir>(c, gaddr<const char>(folder));
	wr32(c, globals::no_game_running, 1);
	const gaddr<char> version =
		civ3::direct<paths::scenario_resolve>(c, the_scenario(c), globals::str_version_txt, true);
	civ3::call(c, civ3_text_open, {version.addr, globals::str_language_key});
	civ3::call(c, civ3_text_read_line);
	const uint32_t language = civ3::call(c, civ3_text_read_number);
	civ3::call(c, civ3_text_close);
	civ3::call(c, civ3_language_set,
	           {static_cast<uint32_t>(civ3::direct<prefs::read_int>(c, globals::str_language, language, 0))});
	if (civ3::call(c, civ3_labels_load) & 0xff) return true;
	label_to_temp(c, label_cancel, rd32(c, globals::language) != language_mixed_case);
	civ3::call(c, civ3_popup_set_cancel_text, {globals::temp_str});
	label_to_temp(c, label_ok, true);
	civ3::call(c, civ3_popup_set_ok_text, {globals::temp_str});
	civ3::call(c, civ3_explosion_palette_load);
	civ3::direct<fonts_init>(c);
	return false;
}

CIV3_ADAPTER(min_install, civ3::install::min_install);
CIV3_ADAPTER(fonts_init, civ3::install::fonts_init);
CIV3_ADAPTER(startup_init, civ3::install::startup_init);
