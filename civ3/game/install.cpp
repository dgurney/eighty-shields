// What the game asks of its install, and the files it sees to at its start
// (civ3/include/civ3/game/install.h).
//
// The original reads Min_Install under HKLM\SOFTWARE\Infogrames
// Interactive\Civilization III, which only a CD install sets; where it is
// set, the victory movies and the era music are looked for on a CD, found by
// a scan of the drives (0x0054c950). The GOG install does not set it, and
// the remaster is never a minimal install, so nothing reaches the scan,
// which the build leaves out as a trap (tools/tester/data/areas.toml).
//
// The start-up's folders and stale font file go through the C runtime's
// _mkdir, _chmod and remove, which are the platform's (civ3/crt/), and
// leave errno as the originals' do. jgl.dll makes the font file again from
// LSANS.TTF when the font table is made.

#include "civ3/image_strings.h"
#include "civ3/engine/native/drawing_helpers.h"
#include "civ3/engine/native/engine_statics.h"
#include "civ3/engine/native/window_skin.h"
#include "civ3/engine/window_state.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/native/button_input.h"
#include "civ3/ui/native/popup_defaults.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/fonts.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/native/error_message.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/guest/platform.h"
#include "platform/cp1252.h"
#include "civ3/game/install.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/labels.h"
#include "civ3/game/paths.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/interface_art.h"

namespace {
namespace source_literals {

CIV3_STRING(str_font_error, "FONT_ERROR");
CIV3_STRING(str_language, "Language");
CIV3_STRING(str_language_key, "LANGUAGE");
CIV3_STRING(str_lsans_fot, "LSANS.fot");
CIV3_STRING(str_lsans_ttf, "LSANS.TTF");
CIV3_STRING(str_lucida_sans, "Lucida Sans");
CIV3_STRING(str_saves, "Saves");
CIV3_STRING(str_saves_auto, "Saves\\Auto");
CIV3_STRING(str_scenarios_folder, "Scenarios");

} // namespace source_literals
} // namespace

namespace {

namespace crt = civ3::crt;
using namespace civ3;

struct PopupStyleLayout {
	uint8_t preceding_state[0xa0];
	gaddr<DrawingFont> font;
};
static_assert(offsetof(PopupStyleLayout, font) == 0xa0);
struct PopupStyle : View<PopupStyle, PopupStyleLayout> {
	using View::View;
	CIV3_FIELDS(font)
};

struct EditFieldStyleLayout {
	uint32_t background, frame_width, padding, text_shadow, shadow_x, shadow_y, selected_background, selected_text;
};
static_assert(offsetof(EditFieldStyleLayout, text_shadow) == 0xc);
static_assert(offsetof(EditFieldStyleLayout, selected_text) == 0x1c);
struct EditFieldStyle : View<EditFieldStyle, EditFieldStyleLayout> {
	using View::View;
	CIV3_FIELDS(background, frame_width, padding, text_shadow, shadow_x, shadow_y, selected_background, selected_text)
};

struct EditFieldFrameLayout {
	uint32_t light, dark, text;
};
static_assert(offsetof(EditFieldFrameLayout, text) == 8);
struct EditFieldFrame : View<EditFieldFrame, EditFieldFrameLayout> {
	using View::View;
	CIV3_FIELDS(light, dark, text)
};

CIV3_GLOBAL(install_popup_style, ui_defaults, PopupStyle);
CIV3_GLOBAL(edit_field_style, ui_colors_a, EditFieldStyle);
CIV3_GLOBAL(edit_field_frame, ui_colors_b, EditFieldFrame);
CIV3_GLOBAL(install_fonts, fonts, gaddr<DrawingFont>[25]);
CIV3_GLOBAL(install_font_table, font_table, DrawingFontTable);
CIV3_GLOBAL_INIT(install_text_back_color, text_back_color, uint32_t, 0xff);
CIV3_GLOBAL_INIT(install_no_game_running, no_game_running, uint32_t, 1);

// The language (text\version.txt's, or the preferences') whose Cancel keeps
// its case; OK is always in upper case.
constexpr uint32_t language_mixed_case = 2;

// A label of the labels' table in the game's temporary string, in upper
// case where `upper`.
void label_to_temp(rc::Cpu& c, uint32_t at, bool upper) {
	civ3::temp_str(c).bytes()[0] = 0;
	const Ptr<Ptr<Field<const char>>> labels = civ3::text_labels(c);
	const civ3::gaddr<char> s = civ3::direct<civ3::engine::text_buffer_check_ptr>(c,
		civ3::the_text_buffer(c), labels[at / sizeof(gaddr<const char>)].get());
	civ3::bytes_of(temp_str(c)).strcpy(Bytes(c, s));
	if (upper) platform::cp1252::uppercase(c, civ3::to_platform(civ3::temp_str(c).ptr()));
}

// A font of the font table, of a size and a style (bits: 1 bold, 2 italic,
// 4 underlined).
civ3::DrawingFont font(rc::Cpu& c, uint32_t size, uint32_t style) {
	return civ3::direct<civ3::engine::font_table_get>(c, install_font_table(c),
		static_cast<int32_t>(size), static_cast<int32_t>(style));
}

// The fonts' slots (globals::fonts), by their index.
void set_font(rc::Cpu& c, uint32_t slot, uint32_t size, uint32_t style) {
	install_fonts(c)[slot].set(font(c, size, style));
}

gaddr<civ3::DrawingFont> slot_font(const rc::Cpu& c, uint32_t slot) { return install_fonts(c)[slot].get(); }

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

} // namespace

bool civ3::install::min_install(rc::Cpu&) { return false; }

void civ3::install::fonts_init(rc::Cpu& c) {
	civ3::temp_str(c).bytes()[0] = 0;
	civ3::bytes_of(temp_str(c)).strcpy(Bytes(c, image_strings::script_file(c).get()));
	const gaddr<char> script = civ3::direct<paths::scenario_resolve>(c, the_scenario(c), civ3::temp_str(c).ptr(), true);
	civ3::direct<civ3::ui::script_set_path>(c, script);
	ui::popup_text_flags(c)[0] = 0xb;
	const DrawingFont main = *default_font_ptr(c);
	civ3::direct<civ3::ui::control_set_default_fonts>(c, main, nullptr, nullptr);
	direct<ui::popup_set_heading_fonts>(c, main, nullptr, nullptr);
	direct<ui::popup_set_default_fonts>(c, main, nullptr, nullptr, nullptr);
	// Writable, which the platform needs not for the remove.
	civ3::direct<crt::_chmod>(c, ::source_literals::str_lsans_fot.ptr().as<const char>(), 0x180);
	civ3::direct<crt::remove>(c, ::source_literals::str_lsans_fot.ptr().as<const char>());
	constexpr uint32_t smallest = 6, largest = 42, flags = 1;
	const uint32_t error = direct<engine::font_table_create>(c, install_font_table(c),
		::source_literals::str_lsans_ttf.ptr(), ::source_literals::str_lucida_sans.ptr(), smallest, largest, flags);
	if (error) {
		civ3::direct<civ3::engine::text_param_int>(c, 0, static_cast<int32_t>(error));
		civ3::direct<civ3::ui::error_message>(c, ::source_literals::str_font_error.ptr(),
			static_cast<int32_t>(error));
	}
	default_font_ptr(c).set(font(c, 16, 0));
	for (const Made& m : sixteen) set_font(c, m.slot, m.size, m.style);
	// Three of them are smaller on an 800-pixel screen.
	const uint32_t size = static_cast<uint32_t>(civ3::the_scenario(c).screen_width().get()) == 800 ? 12 : 16;
	set_font(c, 8, size, 0);
	set_font(c, 7, size, 2);
	set_font(c, 6, size, 1);
	for (const Made& m : twelve) set_font(c, m.slot, m.size, m.style);
	const DrawingFont first = font(c, 16, 0), second = font(c, 16, 0), third = font(c, 16, 0);
	direct<ui::button_set_default_fonts>(c, second, first.ptr(), third.ptr());
	engine::window_system(c).tooltip_font().set(slot_font(c, 3));
	// White, with the colour key's flag. The colours are RGB555's: the
	// original asks jgl's IsRGB565 (slot 0xb4) for each, which answers 0
	// (jgl/include/jgl/surface.h, SurfaceFormat).
	engine::window_system(c).tooltip_background() = 0x80007fff;
	install_text_back_color(c) = 0x80000000;
	set_font(c, 5, 24, 0);
	set_font(c, 4, 20, 1);
	ui::popup_text_flags(c)[0] = 0xf;
	direct<engine::font_set_default>(c, DrawingFont(c, slot_font(c, 8)));
	context_menu_font(c).set(font(c, 14, 0));
	direct<engine::window_frame_set_defaults>(c, engine::window_frame_initial(c).ptr());
	install_popup_style(c).font().set(slot_font(c, 5));
	const EditFieldStyle style = edit_field_style(c);
	const EditFieldFrame frame = edit_field_frame(c);
	style.background() = 0xff;
	frame.light() = 0xff;
	frame.dark() = 0xff;
	style.frame_width() = 0;
	style.padding() = 0;
	frame.text() = 0;
	style.text_shadow() = 0xffffffff;
	style.shadow_x() = 1;
	style.shadow_y() = 1;
	style.selected_text() = 0xff;
	// Grey.
	style.selected_background() = 0x80004210;
	civ3::direct<civ3::ui::ui_styles_init>(c);
}

bool civ3::install::startup_init(rc::Cpu& c) {
	for (const gaddr<const char> folder : {::source_literals::str_saves.ptr(), ::source_literals::str_saves_auto.ptr(), ::source_literals::str_scenarios_folder.ptr()})
		civ3::direct<crt::_mkdir>(c, folder);
	install_no_game_running(c) = 1;
	const gaddr<char> version =
		civ3::direct<paths::scenario_resolve>(c, the_scenario(c), ::civ3::source_literals::str_version_txt.ptr(), true);
	civ3::direct<civ3::engine::text_open>(c, version, ::source_literals::str_language_key.ptr());
	civ3::direct<civ3::engine::text_read_line>(c);
	const uint32_t language = civ3::direct<civ3::engine::text_read_number>(c);
	civ3::direct<civ3::engine::text_close>(c);
	direct<engine::language_set>(c, static_cast<uint32_t>(direct<prefs::read_int>(c, ::source_literals::str_language.ptr(), language, 0)));
	if (static_cast<uint32_t>(civ3::direct<civ3::engine::labels_load>(c)) & 0xff) return true;
	label_to_temp(c, civ3::labels::cancel, snippet_state::language(c).get() != language_mixed_case);
	civ3::direct<civ3::ui::popup_set_cancel_text>(c, civ3::temp_str(c).ptr());
	label_to_temp(c, civ3::labels::ok, true);
	civ3::direct<civ3::ui::popup_set_ok_text>(c, civ3::temp_str(c).ptr());
	civ3::direct<civ3::ui::startup_load_art>(c);
	civ3::direct<fonts_init>(c);
	return false;
}

CIV3_ADAPTER(min_install, civ3::install::min_install);
CIV3_ADAPTER(fonts_init, civ3::install::fonts_init);
CIV3_ADAPTER(startup_init, civ3::install::startup_init);
