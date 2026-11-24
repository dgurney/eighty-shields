// The scenario screen's own (the Load Scenario window that scenario_load
// runs where no scenario is named): its texts and art, its buttons, its run,
// its paint and the description of the chosen scenario, its row icons,
// its buttons' handler and the end of Conquests!' list of scenarios. Its
// lists (civ3/game/scenario_list.cpp) are filled and shown by the run.
//
// The originals' locals whose addresses go to callees (the text reader, the
// surface, _itoa's digits) are where the originals' frames have them, the
// calls below the frame.

#include "civ3/engine/arena.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/text_helpers.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/game/audio.h"
#include "civ3/ui/map_view.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/files.h"
#include "civ3/game/labels.h"
#include "civ3/ui/native/scenario_screen.h"
#include "civ3/crt/runtime.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/list_part.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/popup.h"
#include "civ3/engine/native/text_flow.h"

namespace {
namespace source_literals {

CIV3_LITERAL(rule_bits, int32_t[12], {
	64, 128, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768, 131072, 262144
});
CIV3_STRING(str_by, " X ");
CIV3_STRING(str_file_icons, "Art\\file.pcx");
CIV3_STRING(str_scenario_background, "Art\\Scenario Mgmt\\x_Scenario Mgmt Back.pcx");
CIV3_STRING(str_scenario_pane, "Art\\Scenario Mgmt\\SCENARIO POP UP.PCX");
CIV3_STRING(str_scenario_window_labels, "SCENARIO_WINDOW_LABELS");
CIV3_LITERAL(victory_condition_bits, int32_t[6], {
	1, 2, 4, 8, 16, 65536
});

} // namespace source_literals
} // namespace

#include "civ3/crt/strings.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/scenario.h"
#include "civ3/game/scenario_list.h"
#include "civ3/game/scenario_load.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/paths.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/scenario_screen.h"

#include <string>


namespace {

CIV3_GLOBAL(close_button_sprites_art, close_button_sprites, civ3::embed<civ3::Sprite>[3]);
CIV3_GLOBAL(ok_button_sprites_art, ok_button_sprites, civ3::embed<civ3::Sprite>[3]);
CIV3_GLOBAL(scenario_background_art, scenario_background, civ3::Sprite);
CIV3_GLOBAL(scenario_icon_bic_art, scenario_icon_bic, civ3::Sprite);
CIV3_GLOBAL(scenario_icon_bix_art, scenario_icon_bix, civ3::Sprite);
CIV3_GLOBAL(scenario_icon_file_art, scenario_icon_file, civ3::Sprite);
CIV3_GLOBAL(scenario_list_bic_data, scenario_list_bic, civ3::NameList);
CIV3_GLOBAL(scenario_list_biq_data, scenario_list_biq, civ3::NameList);
CIV3_GLOBAL(scenario_list_bix_data, scenario_list_bix, civ3::NameList);
CIV3_GLOBAL(scenario_pane_bottom_art, scenario_pane_bottom, civ3::Sprite);
CIV3_GLOBAL(scenario_pane_bottom_left_art, scenario_pane_bottom_left, civ3::Sprite);
CIV3_GLOBAL(scenario_pane_bottom_right_art, scenario_pane_bottom_right, civ3::Sprite);
CIV3_GLOBAL(scenario_pane_left_art, scenario_pane_left, civ3::Sprite);
CIV3_GLOBAL(scenario_pane_middle_art, scenario_pane_middle, civ3::Surface);
CIV3_GLOBAL(scenario_pane_right_art, scenario_pane_right, civ3::Sprite);
CIV3_GLOBAL(scenario_pane_top_art, scenario_pane_top, civ3::Sprite);
CIV3_GLOBAL(scenario_pane_top_left_art, scenario_pane_top_left, civ3::Sprite);
CIV3_GLOBAL(scenario_pane_top_right_art, scenario_pane_top_right, civ3::Sprite);

using civ3::gaddr;
using rc::Cpu;

CIV3_GLOBAL(conquests_scenarios, conquests_scenario_list, civ3::NameList);
CIV3_GLOBAL(scenario_has_map, scenario_map_sections_loaded, uint32_t);
uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

constexpr uint32_t line = 0x104;
// The screen's lines of Text\labels.txt's SCENARIO_WINDOW_LABELS, from
// 0x958: its tooltips (0, 1), the prompts without and with a preview (2,
// 3), the players' and the map's captions (4, 5), the victory conditions'
// captions with and without the defaults (6, 7), the rules' (8, 9) and the
// title (10).
uint32_t label(civ3::ScenarioScreen screen, uint32_t k) { return screen.labels()[k].addr; }

// lstrcpynA's: at most n - 1 bytes, and a NUL after them.
void copy_line(Cpu& c, uint32_t to, uint32_t from, uint32_t n) {
	uint32_t k = 0;
	for (; k + 1 < n; ++k) {
		const uint8_t b = civ3::Bytes(c, from).at<uint8_t>(k);
		if (!b) break;
		civ3::Bytes(c, to).at<uint8_t>(k) = b;
	}
	civ3::Bytes(c, to).at<uint8_t>(k) = 0;
}

std::string text(const Cpu& c, uint32_t a) { return std::string(civ3::Bytes(c, a).str()); }
// The game's temporary string made `s`, as the originals' strcpy and
// strcat leave it.
void temp(Cpu& c, const std::string& s) {
	for (uint32_t k = 0; k <= s.size(); ++k) civ3::temp_str(c).bytes()[k] = k < s.size() ? s[k] : 0;
}

uint32_t resolve(Cpu& c, uint32_t depth, uint32_t name) {
	return civ3::direct_at<civ3::paths::scenario_resolve>(c, depth, civ3::the_scenario(c),
	                                                      gaddr<const char>(name), true)
	    .addr;
}

// The sprite cut from the surface at (x, y), w by h.
void cut(Cpu& c, uint32_t depth, uint32_t sprite, uint32_t surface, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
	civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth, civ3::Sprite(c, sprite), civ3::Surface(c, surface),
		static_cast<int32_t>(x), static_cast<int32_t>(y), static_cast<int32_t>(w), static_cast<int32_t>(h), 1, 1);
}

// The paint's font and colour, as each text sets them: a size and a style
// (font_get's), and the style's colour.
constexpr uint32_t black = 0x80000000u;
// The font set, as each text's set-up sets it. The colours are RGB555's:
// each set-up then asks jgl's IsRGB565 (slot 0xb4), which answers 0
// (jgl/include/jgl/surface.h, SurfaceFormat).
void set_font(Cpu& c, uint32_t surface, uint32_t size, uint32_t style) {
	const uint32_t f = civ3::ui::font_get_at(c, 0, static_cast<int32_t>(size), static_cast<int32_t>(style), 0).addr;
	civ3::direct<civ3::engine::surface_set_font>(c, civ3::Surface(c, surface), civ3::DrawingFont(c, f),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
}
void set_color(Cpu& c, uint32_t surface, uint32_t color) {
	civ3::direct<civ3::engine::surface_set_style0>(c, civ3::Surface(c, surface), color, 0xffffffffu, 2, 2);
}
void font(Cpu& c, uint32_t surface, uint32_t size, uint32_t style, uint32_t color) {
	set_font(c, surface, size, style);
	set_color(c, surface, color);
}
uint32_t length(const Cpu& c, uint32_t s) { return static_cast<uint32_t>(text(c, s).size()); }
void centered(Cpu& c, uint32_t surface, uint32_t s, uint32_t x, uint32_t y, uint32_t w) {
	civ3::direct<civ3::engine::surface_draw_text_centered>(c, civ3::Surface(c, surface), s, x, y, w, static_cast<int32_t>(length(c, s)));
}
void at(Cpu& c, uint32_t surface, uint32_t s, uint32_t x, uint32_t y) {
	civ3::direct<civ3::engine::surface_draw_text>(c, civ3::Surface(c, surface), s, x, y, static_cast<int32_t>(length(c, s)));
}

// _itoa's decimal digits of `v`, into the buffer at `digits` (the
// original's frame's), as _itoa writes them.
std::string itoa(Cpu& c, int32_t v, uint32_t digits) {
	civ3::crt::write_decimal(c, digits, v);
	return text(c, digits);
}

// The rules' captions, a bit each of GAME's rules: the labels' 0x89c to
// 0x8b0 for the defaults' victory conditions, 0x8b4 to 0x8e0 for the rules.
void rules(Cpu& c, uint32_t surface, uint32_t bits, uint32_t first, uint32_t end, uint32_t x) {
	uint32_t n = 0;
	for (uint32_t k = first; k < end; k += 4) {
		if (!(civ3::the_scenario(c).game_setup().rules() & civ3::Bytes(c, bits).at<uint32_t>(k - first).get())) continue;
		civ3::temp_str(c).bytes()[0] = 0;
		const uint32_t s = civ3::direct<civ3::engine::text_buffer_check_ptr>(c,
			civ3::StringPool(c, civ3::the_text_buffer(c).addr), gaddr<const char>(civ3::text_labels(c)[k / 4].get())).addr;
		temp(c, text(c, s));
		const uint32_t y = civ3::direct<civ3::engine::surface_line_height>(c, civ3::Surface(c, surface)) * n + 0x15d;
		++n;
		at(c, surface, civ3::temp_str(c).addr, x, y);
	}
}

} // namespace

namespace civ3::ui {

// The atexit end of Conquests!' list (0x0059eb50): its list's base's.
void conquests_scenario_list_destruct(Cpu& c) {
	const NameList list = conquests_scenarios(c);
	direct<ui::arena_list_destruct>(c, gaddr<void>(list.base_vtable().addr));
	list.base_vtable() = CIV3_VTABLE(arena_object_vtable).addr;
	object_arena(c).set(list.base_arena());
}

void scenario_screen_load_labels(Cpu& c, civ3::ScenarioScreen self) {
	constexpr uint32_t depth = 0x22c;
	const TextReader reader = Frame(c).local<TextReader>(0x228);
	civ3::direct_at<civ3::engine::text_reader_construct>(c, depth, reader);
	civ3::direct_at<civ3::engine::text_reader_init>(c, depth, reader, 0x104);
	const uint32_t file = resolve(c, depth + 4, ::civ3::source_literals::str_main_gui_labels.ptr().addr);
	if (!civ3::direct_at<civ3::engine::text_reader_open>(c, depth, reader, file,
		::source_literals::str_scenario_window_labels.ptr().addr)) {
		for (uint32_t k = 0; k < 11; ++k) {
			self.labels()[k].bytes()[0] = 0;
			copy_line(c, label(self, k), civ3::direct_at<civ3::engine::text_reader_read_line>(c, depth + 12,
				reader), line);
		}
		civ3::direct_at<civ3::engine::text_reader_close>(c, depth + 8, reader);
	}
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	civ3::direct_at<civ3::engine::text_reader_base_destruct>(c, depth, reader);
}

// The background, the list box's frame (eight sprites and the middle's
// surface) from Art\Scenario Mgmt\SCENARIO POP UP.PCX, and the icons of a
// BIC, a BIX and another file from Art\file.pcx, into the screen's globals.
void scenario_screen_load_art(Cpu& c, ScenarioScreen) {
	constexpr uint32_t depth = 0x2c8;
	const Surface surface = Frame(c).local<Surface>(0x2c4);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	const auto read = [&](uint32_t name) {
		civ3::direct_at<civ3::engine::pcx_read>(c, depth, surface, resolve(c, depth, name), 0, 0,
			0x100, 2);
	};
	read(::source_literals::str_scenario_background.ptr().addr);
	const JglSurface drawing(c, surface.jgl_surface());
	const int32_t h = drawing ? drawing.height_at(c, depth) : 0;
	const int32_t w = drawing ? JglSurface(c, surface.jgl_surface()).width_at(c, depth) : 0;
	civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth, civ3::Sprite(c, scenario_background_art(c).addr),
		surface, 0, 0, static_cast<int32_t>(w), static_cast<int32_t>(h), 1, 1);
	civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
	read(::source_literals::str_scenario_pane.ptr().addr);
	const struct {
		uint32_t sprite, x, y;
	} pane[] = {
		{scenario_pane_top_left_art(c).addr, 0xfb, 1},    {scenario_pane_top_art(c).addr, 0x139, 1},
		{scenario_pane_top_right_art(c).addr, 0x177, 1},  {scenario_pane_left_art(c).addr, 0xfb, 0x2e},
		{scenario_pane_right_art(c).addr, 0x177, 0x2e},   {scenario_pane_bottom_left_art(c).addr, 0xfb, 0x5b},
		{scenario_pane_bottom_art(c).addr, 0x139, 0x5b},  {scenario_pane_bottom_right_art(c).addr, 0x177, 0x5b},
	};
	for (const auto& p : pane) cut(c, depth, p.sprite, surface.addr, p.x, p.y, 0x3d, 0x2c);
	civ3::direct_at<civ3::engine::surface_init>(c, depth, civ3::Surface(c, scenario_pane_middle_art(c).addr), 0x3d,
		0x2c, 0, 1, 0, 0);
	civ3::direct_at<civ3::engine::surface_copy_area>(c, depth, surface, scenario_pane_middle_art(c), 0x139, 0x2e,
		0, 0, 0x3d, 0x2c);
	civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
	read(::source_literals::str_file_icons.ptr().addr);
	cut(c, depth, scenario_icon_bic_art(c).addr, surface.addr, 0x41, 1, 0x10, 0xe);
	cut(c, depth, scenario_icon_bix_art(c).addr, surface.addr, 0x31, 1, 0x10, 0xe);
	cut(c, depth, scenario_icon_file_art(c).addr, surface.addr, 0x51, 1, 0x10, 0xe);
	civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
}

// OK (-1) and close (-2), with their tooltips (the labels' 0x104 and 0)
// and their three sprites each, shown.
void scenario_screen_make_buttons(Cpu& c, civ3::ScenarioScreen self) {
	const struct {
		Button button;
		int32_t id, x;
		Array<Sprite, 3> sprites;
		uint32_t tip;
	} buttons[] = {
		{self.ok_button(), -1, 0x3c5, ok_button_sprites_art(c), label(self, 1)},
		{self.close_button(), -2, 0x3e3, close_button_sprites_art(c), label(self, 0)},
	};
	for (const auto& b : buttons) {
		const Sprite normal = b.sprites[0];
		direct_at<ui::button_create>(c, 8, b.button, 0, b.id, b.x, 0x2df, normal.width(), normal.height(), gaddr<void>(self.addr), 0);
		for (uint32_t k = 0; k < 3; ++k) b.button.images()[k] = b.sprites[k].addr;
		direct_at<ui::button_set_tooltip>(c, 8, b.button, b.tip);
		b.button.control().form().window().close_at(c, 8);
	}
}

void scenario_screen_run(Cpu& c, civ3::ScenarioScreen self) {
	constexpr uint32_t depth = 8;
	direct_at<scenario_screen_load_labels>(c, depth, self);
	direct_at<scenario_screen_load_art>(c, depth, self);
	direct_at<scenario_list::fill>(c, depth, self);
	const Sprite background(c, scenario_background_art(c).addr);
	const int32_t w = background.width(), h = background.height();
	civ3::direct_at<civ3::engine::window_create>(c, depth, self.form(),
		(civ3::the_scenario(c).screen_width().get() - w) / 2, (civ3::the_scenario(c).screen_height().get() - h) / 2,
		w, h, 0, 0, civ3::Window(c, 0), civ3::Window(c, 0), civ3::engine::WindowFrameMetrics(c, 0));
	direct_at<scenario_screen_make_buttons>(c, depth, self);
	direct_at<scenario_list::show>(c, depth, self);
	civ3::direct_at<civ3::ui::window_open>(c, depth, self.form().window(), 0);
	// The list box's window, by its virtual base, its OK and its close
	// button shown (their slot 4).
	self.list().window().window().open_at(c, depth, 0);
	self.ok_button().control().form().window().open_at(c, depth, 0);
	self.close_button().control().form().window().open_at(c, depth, 0);
	direct_at<ui::close_popups>(c, depth, false);
	self.form().window().run_at(c, depth, 0, 0, 0);
	direct<scenario_screen_end>(c, self);
}

// The map's picture made for the chosen scenario where it has a map (the
// sections' second word): 230 by 110, its height divided by the map's
// width over its height (an integer quotient) where that is above 1, or
// its width by the height over the width where that is 0; its width made
// even; drawn by the minimap's draw, and previewed 2. Else previewed 0.
void scenario_screen_describe(Cpu& c, civ3::ScenarioScreen self) {
	civ3::direct_at<civ3::engine::surface_release>(c, 8, self.preview());
	if (!scenario_has_map(c)) {
		self.previewed() = 0;
		return;
	}
	const Map map = the_map(c);
	int32_t w = 0xe6, h = 0x6e;
	const int32_t ratio = map.width() / map.height();
	if (ratio > 1) h = 0x6e / ratio;
	else if (ratio < 1) w = 0xe6 / (map.height() / map.width());
	if (w & 1) ++w;
	civ3::direct_at<civ3::engine::surface_init>(c, 0x14, self.preview(), u32(w), u32(h), 0x10, 1,
		0, 0);
	civ3::direct_at<civ3::ui::minimap_draw>(c, 0x14, self.preview(), w, h);
	self.previewed() = 2;
}

// The paint (its vtable's): the background, the title, then the chosen
// scenario's description, which the original's tail jump to it draws.
void scenario_screen_paint(Cpu& c, civ3::ScenarioScreen self) {
	const uint32_t surface = self ? self.form().surface().addr : 0;
	civ3::direct_at<civ3::engine::sprite_draw>(c, 0x10, civ3::Sprite(c, scenario_background_art(c).addr),
		civ3::Surface(c, surface), 0, 0, civ3::Palette(c, 0));
	font(c, self.form().surface().addr, 0x18, 0, black);
	temp(c, text(c, label(self, 10)));
	civ3::direct_at<civ3::engine::text_spread>(c, 0x10, civ3::temp_str(c).addr, 0x1000, 0x20, 2);
	centered(c, self.form().surface().addr, civ3::temp_str(c).addr, 0xd3, 0x1c, 0x22e);
	scenario_screen_draw_description(c, self);
}

// The players (a scenario's leaders, else the map's civilizations) where
// the scenario has a map or leaders and a human one, its title, its
// description, the victory conditions (the default ones' caption or each
// of GAME's), the rules, then the map's picture or the prompt (with or
// without a preview), and the map's size where it has one. The digits of
// _itoa go where the original's frame has them, 0x50 below the entry.
void scenario_screen_draw_description(Cpu& c, civ3::ScenarioScreen self) {
	constexpr uint32_t depth = 0x6c;
	const uint32_t digits = Frame(c).local<char[16]>(0x50).addr;
	const uint32_t s = self.form().surface().addr;
	const Scenario sc = civ3::the_scenario(c);
	const bool has_map = scenario_has_map(c) != 0;
	const bool has_players = sc.leader_count() > 0 && sc.first_human_player() > -1;
	if (has_map || has_players) {
		font(c, s, 0x12, 0, black);
		std::string t = text(c, label(self, 4)) + text(c, ::civ3::source_literals::str_space.ptr().addr);
		t += itoa(c, has_players ? sc.leader_count().get() : the_map(c).civ_count().get(), digits);
		temp(c, t);
		centered(c, s, civ3::temp_str(c).addr, 0x1f6, 0x5a, 0x1c5);
	}
	set_font(c, s, 0x16, 0);
	set_color(c, s, 0x80007fd9u);
	temp(c, text(c, sc.version().title().addr));
	centered(c, s, civ3::temp_str(c).addr, 0x1f6, 0x7c, 0x1c5);
	font(c, s, 0xe, 0, black);
	direct<engine::surface_draw_text_fit>(c, Surface(c, s), sc.version().description().addr, 0x1f6, 0xaa, 0x1c5);
	font(c, s, 0x12, 2, black);
	const bool kind = static_cast<uint8_t>(civ3::direct<civ3::game::has_setup_kind>(c, civ3::the_game(c),
		2)) != 0;
	centered(c, s, label(self, kind ? 6 : 7), 0x1f6, 0x140, 0x1c5);
	const civ3::biq::GameSetup setup = civ3::the_scenario(c).game_setup();
	if (setup.default_victory_conditions()) {
		font(c, s, 0xe, 2, black);
		at(c, s, label(self, 9), 0x1f6, 0x15d);
	} else {
		font(c, s, 0xe, 0, black);
		rules(c, s, ::source_literals::victory_condition_bits.ptr().addr, 0x89c, 0x8b4, 0x1eb);
	}
	if (setup.use_default_rules()) {
		font(c, s, 0xe, 2, black);
		at(c, s, label(self, 8), 0x2e7, 0x15d);
	} else {
		font(c, s, 0xe, 0, black);
		rules(c, s, ::source_literals::rule_bits.ptr().addr, 0x8b4, 0x8e4, 0x2dc);
	}
	switch (self.previewed()) {
	case 2: {
		const Surface map = self.preview();
		const auto dimension = [&](bool height) {
			const JglSurface drawing(c, map.jgl_surface());
			return drawing ? (height ? drawing.height_at(c, depth) : drawing.width_at(c, depth)) : 0;
		};
		const uint32_t mh = dimension(true), mw = dimension(false),
			mh2 = dimension(true), mw2 = dimension(false);
		civ3::direct_at<civ3::engine::surface_copy_area>(c, depth, map, Surface(c, s), 0, 0,
			u32((0xe6 - static_cast<int32_t>(mw2)) / 2 + 0x26f),
			u32((0x6e - static_cast<int32_t>(mh2)) / 2 + 0x213), mw, mh);
		break;
	}
	case 1:
		font(c, s, 0x10, 2, black);
		direct<engine::surface_draw_text_in>(c, Surface(c, s), label(self, 3), 0x26f, 0x213, 0xe6, 0x6e, static_cast<int32_t>(length(c, label(self, 3))));
		break;
	case 0:
		font(c, s, 0x10, 2, black);
		direct<engine::surface_draw_text_in>(c, Surface(c, s), label(self, 2), 0x26f, 0x213, 0xe6, 0x6e, static_cast<int32_t>(length(c, label(self, 2))));
		break;
	default: break;
	}
	if (!has_map) return;
	font(c, s, 0x12, 0, black);
	std::string t = text(c, label(self, 5)) + text(c, ::civ3::source_literals::str_space.ptr().addr);
	t += itoa(c, the_map(c).width().get(), digits);
	t += text(c, ::source_literals::str_by.ptr().addr);
	t += itoa(c, the_map(c).height().get(), digits);
	temp(c, t);
	centered(c, s, civ3::temp_str(c).addr, 0x26f, 0x28a, 0xe6);
}

// A row's icon (the list box's draw callback): the file's of the row's id
// in the first list that has it, BIQs', BICs' then BIXs', centred in the
// row's height a quarter of the icon's width in. Each list's cursor is left
// at its search's end.
void scenario_row_draw(Cpu& c, Form owner, int32_t id, uint32_t, int32_t x, int32_t y, int32_t height) {
	if (const JglObject jgl = *jgl_object_ptr(c)) jgl.set_sprite_scale_at(c, 8, 1, 1, 1);
	const struct {
		uint32_t list, icon;
	} lists[] = {
		{scenario_list_biq_data(c).addr, scenario_icon_file_art(c).addr},
		{scenario_list_bic_data(c).addr, scenario_icon_bic_art(c).addr},
		{scenario_list_bix_data(c).addr, scenario_icon_bix_art(c).addr},
	};
	for (const auto& l : lists) {
		const NameList list(c, l.list);
		if (!list.first()) continue;
		list.index() = 0;
		list.cursor() = list.first().get();
		for (int32_t k = 0; k < list.count(); ++k) {
			if (list.at_cursor().id() == id) {
				const Sprite icon(c, l.icon);
				const int32_t w = icon.width(), h = icon.height();
				civ3::direct_at<civ3::engine::sprite_draw>(c, 8, civ3::Sprite(c, l.icon),
					owner ? owner.surface() : Surface(c, 0), u32(w / 4 + x), u32((height - h) / 2 + y),
					civ3::Palette(c, 0));
				return;
			}
			list.index() += 1;
			list.cursor() = list.at_cursor().next().get();
		}
	}
}

// Its buttons' handler (a vtable slot): close (-2) empties the path, with
// sound 1; OK (-1) empties the BIQ data, with sound 0; either closes the
// screen (its slot 8).
void scenario_screen_button(Cpu& c, civ3::ScenarioScreen self, int32_t id) {
	if (id == -2) {
		self.path().bytes()[0] = 0;
		civ3::direct<civ3::game::play_sound_effect>(c, 1);
	} else if (id == -1) {
		direct<scenario::set_up>(c, civ3::the_scenario(c));
		civ3::direct<civ3::game::play_sound_effect>(c, 0);
	} else {
		return;
	}
	self.form().window().close_at(c, 4);
}

// Its slot that sets the list box's selection: its slot 0x104 with the
// argument, then 0xd4 with none.
void scenario_screen_select(Cpu& c, civ3::ScenarioScreen self, uint32_t arg) {
	self.form().window().list_selection_at(c, 4, static_cast<int32_t>(arg));
	self.form().window().invoke_button_at(c, 4, -1);
}

// The screen's end (0x0059ce50): its two buttons hidden (their slot
// 0x170), its list box's rows cleared (the list's clear inlined) and the
// box cleared, its art released, Conquests!'s three lists of scenarios
// cleared (the same) with their cursors' index 0, and its surface at 0x59c
// released, a tail call. Its result is the release's.
uint32_t scenario_screen_end(Cpu& c, civ3::ScenarioScreen self) {
	constexpr uint32_t depth = 0x14;
	self.close_button().control().form().window().reset_at(c, depth);
	self.ok_button().control().form().window().reset_at(c, depth);
	const ListBox box = self.list();
	const ListBoxBase base = box.base();
	name_list_clear(c, base.rows());
	base.selected() = 0;
	box.top() = 0;
	box.lines() = 0;
	direct_at<list_box_clear>(c, depth, box);
	civ3::direct_at<civ3::engine::surface_release>(c, depth, civ3::Surface(c, scenario_pane_middle_art(c).addr));
	for (const uint32_t sprite :
	     {scenario_background_art(c).addr, scenario_pane_bottom_art(c).addr, scenario_pane_bottom_left_art(c).addr,
	      scenario_pane_bottom_right_art(c).addr, scenario_pane_left_art(c).addr, scenario_pane_right_art(c).addr,
	      scenario_pane_top_art(c).addr, scenario_pane_top_left_art(c).addr, scenario_pane_top_right_art(c).addr,
	      scenario_icon_bic_art(c).addr, scenario_icon_bix_art(c).addr})
		(civ3::direct_at<civ3::engine::sprite_release>(c, depth, civ3::Sprite(c, sprite)));
	for (const uint32_t list : {scenario_list_bic_data(c).addr, scenario_list_bix_data(c).addr, scenario_list_biq_data(c).addr}) {
		const NameList l(c, list);
		name_list_clear(c, l);
		l.index() = 0;
	}
	return civ3::direct_at<civ3::engine::surface_release>(c, 0, self.preview());
}

} // namespace civ3::ui

// The destructor (0x0059cd50): its vtables; its end (as its run's), its
// list box (its own destructor's, its list part's, then its form's), its
// two buttons (their destructors inlined), its surface
// at 0x59c, then its form.
uint32_t civ3::ui::scenario_screen_destruct(rc::Cpu& c, const civ3::ScenarioScreen self) {
	self.form().window().vtable() = CIV3_VTABLE(scenario_screen_vtable).addr;
	self.form().surface().vtable() = CIV3_VTABLE(scenario_screen_part_vtable).addr;
	civ3::direct<civ3::ui::scenario_screen_end>(c, self);
	// The list box's own destructor and its form's take its form part, 0x64
	// into it, as the popup's choices' do (popup_choices_life.cpp).
	const civ3::ListBox list = self.list();
	civ3::direct<civ3::ui::list_box_destruct>(c, list.standalone_form());
	civ3::direct<civ3::ui::list_part_destruct>(c, list.standalone_part());
	civ3::direct<civ3::engine::form_destruct>(c, list.standalone_form());
	for (const Button button : {self.ok_button(), self.close_button()})
		civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, 0, button);
	civ3::direct<civ3::engine::surface_destruct>(c, self.preview());
	return civ3::direct<civ3::engine::form_destruct>(c, self.form());
}
CIV3_ADAPTER(scenario_screen_destruct, civ3::ui::scenario_screen_destruct);
// Its deleting destructor (0x0059cd30).
civ3::ScenarioScreen civ3::ui::scenario_screen_delete(rc::Cpu& c, ScenarioScreen self, uint32_t flags) {
	civ3::direct<scenario_screen_destruct>(c, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

// The surface part's deleting destructor: the screen's, `this` moved back
// to it.
civ3::ScenarioScreen civ3::ui::scenario_screen_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags) {
	return civ3::direct<scenario_screen_delete>(c, ScenarioScreen(c, Form::from_surface(surface).addr), flags);
}

CIV3_ADAPTER(scenario_screen_delete, civ3::ui::scenario_screen_delete);
CIV3_ADAPTER(scenario_screen_surface_delete, civ3::ui::scenario_screen_surface_delete);

CIV3_ADAPTER(conquests_scenario_list_destruct, civ3::ui::conquests_scenario_list_destruct);
CIV3_ADAPTER(scenario_screen_load_labels, civ3::ui::scenario_screen_load_labels);
CIV3_ADAPTER(scenario_screen_load_art, civ3::ui::scenario_screen_load_art);
CIV3_ADAPTER(scenario_screen_make_buttons, civ3::ui::scenario_screen_make_buttons);
CIV3_ADAPTER(scenario_screen_run, civ3::ui::scenario_screen_run);
CIV3_ADAPTER(scenario_screen_describe, civ3::ui::scenario_screen_describe);
CIV3_ADAPTER(scenario_screen_paint, civ3::ui::scenario_screen_paint);
CIV3_ADAPTER(scenario_row_draw, civ3::ui::scenario_row_draw);
CIV3_ADAPTER(scenario_screen_button, civ3::ui::scenario_screen_button);
CIV3_ADAPTER(scenario_screen_select, civ3::ui::scenario_screen_select);
CIV3_ADAPTER(scenario_screen_end, civ3::ui::scenario_screen_end);

// The constructor (scenario_screen_construct): the form, its surface at
// 0x59c, its two buttons and its list box (complete), then its argument at
// 0x2908 and the screen's vtables. Its `this`.
civ3::ScenarioScreen civ3::ui::scenario_screen_construct(rc::Cpu& c, ScenarioScreen screen, int32_t scenarios) {
	constexpr uint32_t depth = 0x14;
	const ScenarioScreen self = screen;
	civ3::direct_at<civ3::engine::form_construct>(c, depth, self.form());
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, self.preview());
	civ3::direct_at<civ3::ui::button_construct>(c, depth, self.close_button());
	civ3::direct_at<civ3::ui::button_construct>(c, depth, self.ok_button());
	civ3::direct_at<civ3::ui::list_box_construct>(c, depth, self.list(), 1);
	screen.scenarios() = scenarios;
	self.form().window().vtable() = CIV3_VTABLE(scenario_screen_vtable).addr;
	self.form().surface().vtable() = CIV3_VTABLE(scenario_screen_part_vtable).addr;
	return screen;
}

CIV3_ADAPTER(scenario_screen_construct, civ3::ui::scenario_screen_construct);
