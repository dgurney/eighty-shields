// The front end (civ3/include/civ3/ui/front_end.h).

#include "civ3/net/layer_globals.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/native/window_redraw.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/native/edit_field.h"
#include "civ3/engine/native/audio.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/game/audio.h"
#include "civ3/game/native/audio_policy.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/ui/native/picker.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/fonts.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/guest/code.h"
#include "civ3/engine/files.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/game/prefs.h"
#include "civ3/game/replay.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario_load.h"
#include "civ3/ui/credits.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/mp_lobby.h"
#include "civ3/ui/native/main_menu.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_LITERAL(mp_guid, uint8_t[16], {0xf0, 0x88, 0x61, 0x88, 0x9c, 0xf8, 0xc2, 0x46, 0x95, 0xf4, 0x98, 0x34, 0xaf, 0xc4, 0xb8, 0xc6});
CIV3_STRING(str_check_boxes, "art\\3checkboxes-USE.pcx");
CIV3_STRING(str_choose_default, "CHOOSEDEFAULT");
CIV3_STRING(str_combo_buttons, "art\\interface\\x_comboButtons.pcx");
CIV3_STRING(str_combo_topbar, "art\\interface\\x_comboTopbar.pcx");
CIV3_STRING(str_grand_choice, "GrandChoice");
CIV3_STRING(str_main_volume, "Main Volume");
CIV3_STRING(str_mp_bad_version, "MP_BAD_VERSION");
CIV3_STRING(str_mp_choose_gametype, "MP_CHOOSE_GAMETYPE");
CIV3_STRING(str_mp_game_cancelled, "MP_GAME_CANCELLED");
CIV3_STRING(str_mp_game_full, "MP_GAME_FULL");
CIV3_STRING(str_mp_got_kicked, "MP_GOT_KICKED");
CIV3_STRING(str_mp_quick, "Mpquick");
CIV3_STRING(str_music_volume, "Music Volume");
CIV3_STRING(str_ok_close_states, "Art\\X-o_ALLstates-sprite.pcx");
CIV3_STRING(str_player_setup_background, "art\\playersetup\\playerSetup.pcx");
CIV3_STRING(str_player_setup_custom_leader, "art\\playersetup\\customleadbutton.pcx");
CIV3_STRING(str_player_setup_leader, "art\\playersetup\\wholeader.pcx");
CIV3_STRING(str_popup_background, "art\\PopUpAndMenuBackground.pcx");
CIV3_STRING(str_remark, "REMARK");
CIV3_STRING(str_sfx_volume, "SFX Volume");
CIV3_STRING(str_title_alpha, "art\\x_title buttons alpha.PCX");
CIV3_STRING(str_title_background, "Art\\civ3complete_TITLE_bkgrnd.pcx");
CIV3_STRING(str_title_buttons, "art\\civ3complete_TITLE_buttons.pcx");
CIV3_STRING(str_version_number, "%d.%02d%c");
CIV3_STRING(str_widest_letter, "W");
CIV3_STRING(str_world_setup_age, "art\\worldsetup\\age.pcx");
CIV3_STRING(str_world_setup_background, "art\\worldsetup\\background.pcx");
CIV3_STRING(str_world_setup_climate, "art\\worldsetup\\climate.pcx");
CIV3_STRING(str_world_setup_landmass_large, "art\\worldsetup\\landmassWaterlarge.pcx");
CIV3_STRING(str_world_setup_landmass_lit, "art\\worldsetup\\landmassWatersmallrollovers.pcx");
CIV3_STRING(str_world_setup_landmass_pressed, "art\\worldsetup\\landmassWatersmalldepress.pcx");
CIV3_STRING(str_world_setup_landmass_small, "art\\worldsetup\\landmassWatersmall.pcx");
CIV3_STRING(str_world_setup_lit, "art\\worldsetup\\climtempagerollovers.pcx");
CIV3_STRING(str_world_setup_pressed, "art\\worldsetup\\climtempagedepress.pcx");
CIV3_STRING(str_world_setup_temperature, "art\\worldsetup\\temperature.pcx");

} // namespace source_literals
} // namespace

#include "platform/input.h"
#include "civ3/net/layer.h"
#include "platform/timer.h"
#include "platform/cp1252.h"
#include "platform/sync.h"
#include "civ3/crt/format.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/mp_setup_screen.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <utility>

#include "civ3/crt/runtime.h"
#include "civ3/net/setup_resets.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/net/mp_object_life.h"
#include "civ3/net/mp_setup.h"
#include "civ3/game/new_game.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tutorial.h"
#include "civ3/ui/control_art.h"
#include "civ3/ui/advisor_trade.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/leader_art.h"
#include "civ3/ui/player_setup.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/screen_clears.h"
#include "civ3/ui/text_field.h"


namespace civ3::ui {

namespace {

CIV3_GLOBAL(the_campaign_screen, campaign_screen, CampaignScreen);
CIV3_GLOBAL(mp_lock, mp_lock, uint8_t[0x18]);
CIV3_GLOBAL(popup_background_hook, popup_background_hook, Code<void(Window, gaddr<const char>, Surface)>);
CIV3_GLOBAL(popup_13dc, popup_13dc, gaddr<Surface>);
CIV3_GLOBAL(popup_button_colors, popup_button_colors, gaddr<void>[3]);
CIV3_GLOBAL(initial_button_colors, button_colors, gaddr<void>[3]);
CIV3_GLOBAL(control_metrics, control_metrics, uint32_t[7]);
CIV3_GLOBAL(unknown_0074cedc, unknown_0074cedc, uint32_t);
CIV3_GLOBAL(popup_button_images, popup_button_images, gaddr<Sprite>[2][3]);
CIV3_GLOBAL(check_box_images, check_box_images, gaddr<Sprite>[3]);
CIV3_GLOBAL(unknown_0074cf90, unknown_0074cf90, uint32_t);
CIV3_GLOBAL(keys_off, keys_off, uint8_t);
CIV3_GLOBAL(scenario_rules_choice, scenario_rules_choice, uint8_t[3]);
CIV3_GLOBAL(start_pending, start_pending, uint32_t);
CIV3_GLOBAL(sound_opened, sound_opened, uint8_t);
CIV3_GLOBAL(unknown_00b64a00, unknown_00b64a00, uint32_t);
CIV3_GLOBAL(mp_lock_held, mp_lock_held, uint8_t);
CIV3_GLOBAL(mp_join_type, mp_join_type, int32_t);
CIV3_GLOBAL(mp_session_name_flag, mp_session_name_flag, uint32_t);
CIV3_GLOBAL(popup_background_surface, popup_background_surface, Surface);
CIV3_GLOBAL(title_alpha_sprite, title_alpha_sprite, Sprite);
CIV3_GLOBAL(control_styles, control_styles, uint8_t[3][0x28]);
CIV3_GLOBAL(loaded_popup_background, loaded_popup_background, char[0x104]);
CIV3_GLOBAL(loaded_title_background, loaded_title_background, char[0x104]);
CIV3_GLOBAL(loaded_title_buttons, loaded_title_buttons, char[0x104]);
CIV3_GLOBAL(loaded_title_alpha, loaded_title_alpha, char[0x104]);
CIV3_GLOBAL(loaded_ok_close_states, loaded_ok_close_states, char[0x104]);
CIV3_GLOBAL(loaded_check_boxes, loaded_check_boxes, char[0x104]);
CIV3_GLOBAL(loaded_combo_topbar, loaded_combo_topbar, char[0x104]);
CIV3_GLOBAL(loaded_combo_buttons, loaded_combo_buttons, char[0x104]);
CIV3_GLOBAL(mp_join_address, mp_join_address, char[0x104]);
CIV3_GLOBAL(mp_session_name, mp_session_name, char[0x104]);
CIV3_GLOBAL(credits, credits, Credits);
CIV3_GLOBAL(menu_music, menu_music, SoundProxy);
CIV3_GLOBAL(credits_music, credits_music, SoundProxy);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

} // namespace

void world_setup_load_art(rc::Cpu& c, WorldSetup self, WorldCharacteristics, uint8_t new_game) {
	// The pictures' surface, the window's rectangle and the seed's digits,
	// where the original's frame has them; the calls go below it.
	constexpr uint32_t depth = 0x2f0;
	const Frame frame(c);
	const Surface surface = frame.local<Surface>(0x2c4);
	const UiRect rect = frame.local<UiRect>(0x2e0);
	const Text<12> digits = frame.local<char[12]>(0x2d0);
	const uint32_t f = self.addr;
	const auto screen_w = [&] { return civ3::the_scenario(c).screen_width().get(); };
	const auto screen_h = [&] { return civ3::the_scenario(c).screen_height().get(); };
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	civ3::direct_at<civ3::engine::surface_init>(c, depth, surface, u32(screen_w()),
		u32(screen_h()), 0, 1, 0, 0);
	const auto read = [&](uint32_t name) {
		const uint32_t path =
		    direct_at<paths::scenario_resolve>(c, depth, civ3::the_scenario(c), gaddr<const char>(name), true).addr;
		civ3::direct_at<civ3::engine::pcx_read>(c, depth, surface, path, 0, 0, 0x100, 1);
	};
	const auto cut = [&](uint32_t sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		civ3::direct_at<civ3::engine::sprite_copy_surface>(c, depth, civ3::Sprite(c, sprite),
			civ3::Surface(c, surface.addr), x, y, w, h, 1, 1);
	};
	// The background, whole, and the window made its size in the middle of
	// the screen (none where that fails).
	read(::source_literals::str_world_setup_background.ptr().addr);
	{
		const auto jgl = [&] { return surface.jgl_surface().get(); };
		const int32_t h = jgl() ? static_cast<int32_t>(engine::WindowSurface(c, jgl()).height_at(c, depth)) : 0;
		const int32_t w = jgl() ? static_cast<int32_t>(engine::WindowSurface(c, jgl()).width_at(c, depth)) : 0;
		cut(self.background().addr, 0, 0, w, h);
	}
	const Sprite background = self.background();
	const int32_t left = (screen_w() - background.width()) / 2, top = (screen_h() - background.height()) / 2;
	rect.left() = left;
	rect.top() = top;
	rect.right() = background.width() + left;
	rect.bottom() = background.height() + top;
	if (civ3::direct_at<civ3::engine::window_set_rect>(c, depth, self.form(), rect, 0, 0,
		civ3::Window(c, 0), civ3::Window(c, 0), civ3::engine::WindowFrameMetrics(c, 0))) {
		civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
		return;
	}
	// The landmass and water's nine large pictures (three by three), and
	// their small buttons' plain, lit and pressed nine.
	read(::source_literals::str_world_setup_landmass_large.ptr().addr);
	for (int32_t k = 0; k < 9; ++k) cut(self.landmass_pictures()[u32(k)].addr, k % 3 * 0x12d + 1, k / 3 * 0x113 + 1, 0x12c, 0xc8);
	for (const auto& [name, at] : {std::pair{::source_literals::str_world_setup_landmass_small.ptr().addr, 0u},
	                               std::pair{::source_literals::str_world_setup_landmass_lit.ptr().addr, 18u},
	                               std::pair{::source_literals::str_world_setup_landmass_pressed.ptr().addr, 9u}}) {
		read(name);
		for (int32_t k = 0; k < 9; ++k) cut(self.landmass_buttons()[at + u32(k)].addr, 1 + 0x4c * k, 1, 0x4b, 0x32);
	}
	// The climate's, temperature's and age's three large pictures each, and
	// their small buttons, plain, lit and pressed.
	struct Landscapes {
		uint32_t path;
		Array<Sprite, 3> pictures;
		Array<Sprite, 9> buttons;
		int32_t button_y;
	};
	const Landscapes landscapes[] = {
		{::source_literals::str_world_setup_climate.ptr().addr, self.climate_pictures(), self.climate_buttons(), 1},
		{::source_literals::str_world_setup_temperature.ptr().addr, self.temperature_pictures(), self.temperature_buttons(), 0x7c},
		{::source_literals::str_world_setup_age.ptr().addr, self.age_pictures(), self.age_buttons(), 0x119},
	};
	for (const Landscapes& group : landscapes) {
		read(group.path);
		for (int32_t k = 0; k < 3; ++k) {
			cut(group.pictures[u32(k)].addr, 1 + 0x12d * k, 1, 0x12c, 0xc8);
			cut(group.buttons[u32(k)].addr, 1 + 0x4c * k, 0x153, 0x4b, 0x32);
		}
	}
	for (const auto& [name, state] : {std::pair{::source_literals::str_world_setup_lit.ptr().addr, 6u},
	                                 std::pair{::source_literals::str_world_setup_pressed.ptr().addr, 3u}}) {
		read(name);
		for (const Landscapes& group : landscapes)
			for (int32_t k = 0; k < 3; ++k)
				cut(group.buttons[state + u32(k)].addr, 1 + 0x4c * k, group.button_y, 0x4b, 0x32);
	}
	civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
	self.title_font().set(civ3::ui::font_get_at(c, depth, 0x18, 0, 0).addr);
	self.heading_font().set(civ3::ui::font_get_at(c, depth, 0xe, 0, 0).addr);
	self.choice_font().set(civ3::ui::font_get_at(c, depth, 0xe, 0, 0).addr);
	// Its own surface of the screen's size, filled with colour 0xff.
	const uint32_t own = self.hit_map().addr;
	civ3::direct_at<civ3::engine::surface_init>(c, depth, civ3::Surface(c, own), u32(screen_w()), u32(screen_h()),
		8, 1, 0, 0);
	civ3::direct_at<civ3::engine::surface_fill>(c, depth, civ3::Surface(c, own), 0, 0, u32(screen_w()),
		u32(screen_h()), 0xff);
	self.hovered() = -1;
	// The choices: a new game's from the settings it last ended with
	// (conquests.ini's ActualWorld*), a scenario's from those chosen.
	const NewGame settings = the_new_game(c);
	if (new_game) {
		self.ocean_coverage() = settings.final_ocean_coverage();
		self.landmass() = settings.final_landmass();
		self.aridity() = settings.final_aridity();
		self.age() = settings.final_age();
		self.temperature() = settings.final_temperature();
		self.world_size() = settings.final_world_size();
		self.barbarian_activity() = settings.final_barbarian_activity() + 1;
	} else {
		self.ocean_coverage() = settings.ocean_coverage();
		self.landmass() = settings.landmass();
		self.aridity() = settings.aridity();
		self.age() = settings.age();
		self.temperature() = settings.temperature();
		self.world_size() = settings.world_size();
		self.barbarian_activity() = settings.barbarian_activity() + 1;
	}
	const auto label = [&](uint32_t offset) {
		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::StringPool(c, civ3::the_text_buffer(c).addr), civ3::text_labels(c)[(offset) / 4].get()).addr;
	};
	// Its OK (Continue) and back buttons, their tooltips copied into the
	// screen first.
	const auto button = [&](Button control, int32_t id, int32_t x, const Array<Sprite, 3>& pictures,
	                        Text<0x100> tooltip, uint32_t tip) {
		const Sprite p = pictures[0];
		direct_at<button_create>(c, depth, control, gaddr<const char>(0), id, x, 0x2da, p.width(), p.height(),
		                         gaddr<void>(f), 0u);
		for (uint32_t k = 0; k < 3; ++k) control.images()[k] = pictures[k].addr;
		tooltip.bytes()[0] = 0;
		::civ3::Bytes(c, tooltip.addr).strcpy(::civ3::Bytes(c, label(tip)));
		direct_at<button_set_tooltip>(c, depth, control, gaddr<const char>(tooltip.addr));
		control.control().form().window().close_at(c, depth);
	};
	button(self.ok_button(), 0, 0x3c0, ok_button_sprites(c), self.ok_tip(), labels::continue_label);
	button(self.back_button(), -1, 0x3de, close_button_sprites(c), self.back_tip(), labels::back);
	// The seed's field: as wide as 11 W's, after "Enter Seed: ", with the
	// new game's seed (its name, or its number where the name is "0"), or
	// "0" for a scenario's.
	const TextField seed = self.seed();
	const DrawingFont font = *self.heading_font();
	const int32_t w = static_cast<int32_t>(civ3::direct_at<civ3::engine::font_text_width>(c, depth,
		font, ::source_literals::str_widest_letter.ptr().addr));
	const int32_t x = static_cast<int32_t>(civ3::direct_at<civ3::engine::font_text_width>(c, depth,
		font, label(labels::enter_seed)));
	civ3::direct_at<civ3::ui::text_field_create>(c, depth, civ3::TextField(c, seed.addr), u32(x + 0x267), 0x18,
		w * 11, 0x14, f, 0);
	uint32_t text = ::civ3::source_literals::str_zero.ptr().addr;
	if (new_game) {
		text = settings.seed_name().addr;
		if (settings.seed() && Bytes(c, text).str() == ::civ3::source_literals::str_zero.get())
			text = crt::write_unsigned_decimal(c, digits.addr, u32(settings.seed()));
	}
	direct_at<text_field_set_text>(c, depth, seed, gaddr<int8_t>(text));
	civ3::direct_at<civ3::ui::text_field_set_limit>(c, depth, civ3::TextField(c, seed.addr), 10);
	// The field's colours, RGB555's (the original asks jgl's IsRGB565, slot
	// 0xb4, for each, even black, which answers 0: jgl/include/jgl/surface.h,
	// SurfaceFormat), and its text's style and font.
	const Surface style = Form(c, seed.addr).surface();
	seed.background() = 0x80007fdb;
	civ3::direct_at<civ3::engine::surface_set_style0>(c, depth, civ3::Surface(c, style.addr), 0x80000000, ~0u, 2, 2);
	seed.frame_dark() = 0x800056b2;
	seed.frame_light() = 0x800056b2;
	seed.selected_text() = 0x80000000;
	seed.selected_background() = 0x80005b36;
	Window(c, seed.addr).set_focus_at(c, depth, 1);
	seed.padding() = 4;
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, style,
		*self.heading_font(), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0),
		civ3::DrawingFont(c, 0));
	Window(c, seed.addr).open_at(c, depth, 0);
	Window(c, seed.addr).refresh_at(c, depth);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
}

void player_setup_load_art(rc::Cpu& c, PlayerSetup self, uint8_t new_game) {
	// The pictures' surface and the window's rectangle, where the
	// original's frame has them; the calls go below it.
	constexpr uint32_t depth = 0x2e4;
	const Frame frame(c);
	const uint32_t surface = frame.local<Surface>(0x2c4).addr;
	const UiRect rect = frame.local<UiRect>(0x2d4);
	const uint32_t f = self.addr;
	const auto screen_w = [&] { return civ3::the_scenario(c).screen_width().get(); };
	const auto screen_h = [&] { return civ3::the_scenario(c).screen_height().get(); };
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, civ3::Surface(c, surface));
	civ3::direct_at<civ3::engine::surface_init>(c, depth, civ3::Surface(c, surface), u32(screen_w()),
		u32(screen_h()), 0, 1, 0, 0);
	const auto read = [&](uint32_t name) {
		const uint32_t path =
		    direct_at<paths::scenario_resolve>(c, depth, civ3::the_scenario(c), gaddr<const char>(name), true).addr;
		civ3::direct_at<civ3::engine::pcx_read>(c, depth, civ3::Surface(c, surface), path, 0, 0, 0x100, 1);
	};
	const auto cut = [&](uint32_t sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		civ3::direct_at<civ3::engine::sprite_copy_surface>(c, depth, civ3::Sprite(c, sprite),
			civ3::Surface(c, surface), x, y, w, h, 1, 1);
	};
	const auto whole = [&](uint32_t sprite) {
		const auto jgl = [&] { return Surface(c, surface).jgl_surface().get(); };
		const int32_t h = jgl() ? static_cast<int32_t>(engine::WindowSurface(c, jgl()).height_at(c, depth)) : 0;
		const int32_t w = jgl() ? static_cast<int32_t>(engine::WindowSurface(c, jgl()).width_at(c, depth)) : 0;
		cut(sprite, 0, 0, w, h);
	};
	// The background, by whose size the window is put in the middle of the
	// screen (nothing more where that fails).
	read(::source_literals::str_player_setup_background.ptr().addr);
	whole(self.background().addr);
	const Sprite background = self.background();
	const int32_t left = (screen_w() - background.width()) / 2, top = (screen_h() - background.height()) / 2;
	rect.left() = left;
	rect.top() = top;
	rect.right() = background.width() + left;
	rect.bottom() = background.height() + top;
	if (civ3::direct_at<civ3::engine::window_set_rect>(c, depth, self.form(), rect, 0, 0,
		civ3::Window(c, 0), civ3::Window(c, 0), civ3::engine::WindowFrameMetrics(c, 0))) {
		civ3::direct_at<civ3::engine::surface_destruct>(c, depth, civ3::Surface(c, surface));
		return;
	}
	// The leader's frame, the description box's three parts and the custom
	// leader's button's three.
	read(::source_literals::str_player_setup_leader.ptr().addr);
	whole(self.leader_frame().addr);
	read(::civ3::source_literals::str_civilopedia_description_box.ptr().addr);
	for (int32_t k = 0; k < 3; ++k) cut(self.description_box()[u32(k)].addr, 1 + 0x67 * k, 1, 0x66, 0x11);
	read(::source_literals::str_player_setup_custom_leader.ptr().addr);
	for (int32_t k = 0; k < 3; ++k) cut(self.custom_leader_buttons()[u32(k)].addr, 1 + 0xc5 * k, 1, 0xc4, 0x5a);
	civ3::direct_at<civ3::engine::surface_release>(c, depth, civ3::Surface(c, surface));
	self.title_font().set(civ3::ui::font_get_at(c, depth, 0x18, 0, 0).addr);
	self.heading_font().set(civ3::ui::font_get_at(c, depth, 0x10, 0, 0).addr);
	self.text_font().set(civ3::ui::font_get_at(c, depth, 0xe, 0, 0).addr);
	const uint32_t own = self.hit_map().addr;
	civ3::direct_at<civ3::engine::surface_init>(c, depth, civ3::Surface(c, own), u32(screen_w()), u32(screen_h()),
		8, 1, 0, 0);
	civ3::direct_at<civ3::engine::surface_fill>(c, depth, civ3::Surface(c, own), 0, 0, u32(screen_w()),
		u32(screen_h()), 0xff);
	// The choices from the new game's settings: the difficulty, the
	// player's civilization (the last game's actual one for a new game; the
	// scenario's count, its random, where it is none or not playable), the
	// aggression, the rules (masked by those the screen offers [guess]),
	// the turn limit and the victory conditions.
	const NewGame settings = the_new_game(c);
	self.difficulty() = settings.difficulty();
	self.civilization() = new_game ? settings.final_civs()[0].get() : settings.factions()[0].get();
	self.aggression() = settings.aggression();
	const int32_t civs = civ3::the_scenario(c).civilization_count();
	if (self.civilization().get() <= 0 || self.civilization().get() > civs ||
	    !direct_at<biq::game_setup::is_playable>(c, depth, civ3::the_scenario(c).game_setup(), self.civilization().get()))
		self.civilization() = civ3::the_scenario(c).civilization_count();
	settings.rules() = settings.rules() & ~0x20000u;
	self.rules() = settings.rules().get();
	self.turn_limit() = settings.turn_limit();
	const int32_t victory[] = {
		settings.victory_point_limit(), settings.cities_to_eliminate(), settings.one_city_culture(),
		settings.all_cities_culture(), settings.domination_terrain(), settings.domination_population(),
		settings.points_wonders(), settings.points_kills(), settings.points_advances(), settings.points_cities(),
		settings.points_locations(), settings.points_princess(), settings.gold_for_capture(),
	};
	for (uint32_t k = 0; k < self.victory().count; ++k) self.victory()[k] = victory[k];
	the_game(c).flags() = the_game(c).flags() | 0x3ffff;
	civ3::direct_at<civ3::engine::surface_init>(c, depth, civ3::Surface(c, self.leader_surface().addr), 0xc8, 0xf0,
		0, 1, 0, 0);
	direct_at<player_setup_list_civs>(c, depth, self, new_game);
	const auto label = [&](uint32_t offset) {
		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::StringPool(c, civ3::the_text_buffer(c).addr), civ3::text_labels(c)[(offset) / 4].get()).addr;
	};
	// Its Continue and Back buttons, their tooltips through temp_str.
	const auto button = [&](Button control, int32_t id, int32_t x, const Array<Sprite, 3>& pictures,
	                        Text<0x100> tooltip, uint32_t tip) {
		const Sprite p = pictures[0];
		direct_at<button_create>(c, depth, control, gaddr<const char>(0), id, x, 0x2da, p.width(), p.height(),
		                         gaddr<void>(f), 0u);
		for (uint32_t k = 0; k < 3; ++k) control.images()[k] = pictures[k].addr;
		civ3::temp_str(c).bytes()[0] = 0;
		tooltip.bytes()[0] = 0;
		::civ3::Bytes(c, civ3::temp_str(c).addr).strcpy(::civ3::Bytes(c, label(tip)));
		::civ3::Bytes(c, tooltip.addr).strcpy(::civ3::Bytes(c, civ3::temp_str(c).addr));
		direct_at<button_set_tooltip>(c, depth, control, gaddr<const char>(tooltip.addr));
		control.unknown_630() = 0;
		control.control().form().window().close_at(c, depth);
	};
	button(self.ok_button(), 0, 0x3c0, ok_button_sprites(c), self.ok_tip(), labels::continue_label);
	button(self.back_button(), -1, 0x3de, close_button_sprites(c), self.back_tip(), labels::back);
	// Its two text buttons on the description box's parts, centred at
	// 0x202: Description and Game Limits (label 0x8c).
	const auto text_button = [&](Button control, int32_t id, int32_t y, uint32_t text) {
		const int32_t w = self.description_box()[0].width(), h = self.description_box()[0].height();
		direct_at<button_create>(c, depth, control, gaddr<const char>(label(text)), id, 0x202 - w / 2, y, w, h,
		                         gaddr<void>(f), 0u);
		for (uint32_t k = 0; k < 3; ++k) control.images()[k] = self.description_box()[k].addr;
		const Surface font_surface(c, control.control().form().surface().addr);
		const DrawingFont main_font = civ3::ui::font_get_at(c, depth, 0xe, 0, 0);
		direct_at<engine::surface_set_font>(c, depth, font_surface, main_font, DrawingFont(c, 0), DrawingFont(c, 0), DrawingFont(c, 0));
		control.control().form().window().refresh_at(c, depth);
		control.control().form().window().close_at(c, depth);
	};
	text_button(self.description_button(), 1, 0x181, labels::description);
	text_button(self.limits_button(), 2, 0x1a9, 0x8c);
	// The scenario's civilizations made anew.
	if (const uint32_t list = self.free_civs().get()) direct_at<crt::operator_delete>(c, depth, gaddr<void>(list));
	self.free_civs().set(0);
	self.fixed_players() = 0;
	// A scenario's human leader [guess], where it has leaders: its name
	// and gender where it has its own, its civilization unless any (-2).
	const int32_t leader = civ3::the_scenario(c).first_human_player();
	if (civ3::the_scenario(c).leader_count() > 0 && leader > -1) {
		direct_at<player_setup_make_civ_list>(c, depth, self);
		const auto lead = [&]() -> biq::Leader { return civ3::the_scenario(c).leaders()[u32(leader)]; };
		if (lead().custom_civ_data()) {
			::civ3::Bytes(c, self.custom_leader().leader_name().addr).strcpy(::civ3::Bytes(c, lead().name().addr));
			self.custom_leader().gender() = lead().gender();
		}
		direct_at<player_setup_count_civs>(c, depth, self);
		if (lead().difficulty() != -2) self.difficulty() = lead().difficulty();
	}
	if (static_cast<uint32_t>(civ3::the_scenario(c).game_setup().use_time_limit().get())) self.turn_limit() = civ3::the_scenario(c).game_setup().turn_limit();
	direct_at<player_setup_read_rules>(c, depth, self);
	// The chosen civilization's leader, animated, but for random (the
	// count).
	if (self.civilization().get() < civ3::the_scenario(c).civilization_count()) {
		self.leader_time() = civ3::platform_at<platform::timer::milliseconds>(c, depth);
		const LeaderArt art = self.leader();
		direct_at<leader_art_load>(c, depth, art, self.civilization().get(), true, ::civ3::player_setup_leader_era(c));
		direct_at<leader_art_reset>(c, depth, art);
		direct_at<leader_art_set_mood>(c, depth, art, ::civ3::player_setup_leader_mood(c));
	}
	direct_at<player_setup_fill_lists>(c, depth, self);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, civ3::Surface(c, surface));
}

int32_t world_setup_run(rc::Cpu& c, WorldSetup self, WorldCharacteristics world, uint8_t new_game) {
	constexpr uint32_t depth = 0x8;
	direct_at<world_setup_load_art>(c, depth, self, world, new_game);
	civ3::direct_at<civ3::ui::window_open>(c, depth, civ3::Window(c, self.addr), 0);
	for (const Button b : {self.ok_button(), self.back_button()}) ::civ3::Window(c, b.addr).open_at(c, depth, 0);
	civ3::direct_at<civ3::ui::close_popups>(c, depth, false);
	Window(c, self.addr).run_at(c, depth, 0, 0, 0);
	const NewGame settings = the_new_game(c);
	settings.aridity() = self.aridity();
	settings.barbarian_activity() = self.barbarian_activity() - 1;
	settings.landmass() = self.landmass();
	settings.ocean_coverage() = self.ocean_coverage();
	settings.temperature() = self.temperature();
	settings.age() = self.age();
	settings.world_size() = self.world_size();
	const uint32_t text = self.seed().text().get();
	const std::string_view seed_text = Bytes(c, text).str();
	settings.seed_name().strncpy(seed_text);
	auto seed = static_cast<int32_t>(crt::read_unsigned_decimal(c, text));
	if (seed == 0) {
		const char* s = seed_text.data();
		bool other = false;
		for (const char* p = s; *p && !other; ++p) other = *p != '0';
		if (other)
			for (const char* p = s; *p; ++p) seed = static_cast<int32_t>(u32(seed) * 33 + u32(int32_t{*p}));
	}
	settings.seed() = seed;
	if (self.world_size() == 5) self.world_size() = static_cast<int32_t>(civ3::direct_at<civ3::crt::rand>(c, depth)) % 5;
	world.world_size() = std::clamp(self.world_size().get(), 0, 4);
	world.ocean_coverage() = std::clamp(self.ocean_coverage().get(), 0, 4);
	world.aridity() = std::clamp(self.aridity().get(), 0, 3);
	world.age() = std::clamp(self.age().get(), 0, 3);
	world.landmass() = std::clamp(self.landmass().get(), 0, 3);
	world.temperature() = std::clamp(self.temperature().get(), 0, 3);
	world.chosen_barbarian_activity() = std::clamp(self.barbarian_activity().get() - 1, -1, 4);
	direct_at<world_setup_release_art>(c, depth, self);
	return self.result();
}

namespace {

// The sounds of a world size's or the barbarians' choice and of the
// others', and of the screen's acceptance and cancelling.
constexpr uint32_t sound_size = 0x1b, sound_world = 0x1c, sound_accept = 0, sound_cancel = 1;
constexpr int32_t key_return = 0xd, key_escape = 0x1b;

uint32_t spot_at(rc::Cpu& c, uint32_t depth, WorldSetup self, int32_t x, int32_t y) {
	return civ3::direct_at<civ3::engine::surface_get_pixel>(c, depth, civ3::Surface(c, self.hit_map().addr), u32(x),
		u32(y));
}
void refresh(rc::Cpu& c, uint32_t depth, WorldSetup self) { ::civ3::Window(c, self.addr).refresh_at(c, depth); }
void finish(rc::Cpu& c, uint32_t depth, WorldSetup self, int32_t result, uint32_t sound) {
	self.result() = result;
	civ3::direct_at<civ3::game::play_sound_effect>(c, depth, sound);
	::civ3::Window(c, self.addr).close_at(c, depth);
}

} // namespace

void world_setup_mouse_move(rc::Cpu& c, WorldSetup self, int32_t x, int32_t y) {
	constexpr uint32_t depth = 8;
	const int32_t before = self.hovered();
	const uint32_t spot = spot_at(c, depth, self, x, y);
	self.hovered() = static_cast<int32_t>(spot);
	if (spot == 0xff) self.hovered() = -1;
	if (self.hovered() == before) return;
	if (self.hovered() != -1 && civ3::direct_at<civ3::engine::feedback_on>(c, depth))
		civ3::direct_at<civ3::engine::feedback_play>(c, depth, ::civ3::source_literals::str_mouseoverleft.ptr());
	refresh(c, depth, self);
}

void world_setup_left_up(rc::Cpu& c, WorldSetup self, int32_t x, int32_t y) {
	constexpr uint32_t depth = 8;
	using S = WorldSetup;
	const auto sound = [&](uint32_t s) { civ3::direct_at<civ3::game::play_sound_effect>(c, depth, s); };
	const int32_t spot = static_cast<int32_t>(spot_at(c, depth, self, x, y));
	self.hovered() = spot;
	if (spot < S::spot_barbarians) {
		self.world_size() = spot;
		sound(sound_size);
	} else if (spot < S::spot_landmass) {
		self.barbarian_activity() = spot - S::spot_barbarians;
		sound(sound_size);
	} else if (spot < S::spot_climate) {
		sound(sound_world);
		if (self.hovered() == S::spot_landmass_random) {
			self.landmass() = S::random_choice;
			self.ocean_coverage() = S::random_choice;
		} else {
			// The nine by water across and landmass down, the landmass's rows
			// from the largest.
			const int32_t n = self.hovered() - S::spot_landmass;
			self.ocean_coverage() = n % 3;
			self.landmass() = n / 3;
			if (n / 3 != S::random_choice) self.landmass() = 2 - n / 3;
		}
	} else if (spot < S::spot_temperature) {
		const int32_t chosen = spot - S::spot_climate;
		if (chosen == S::random_choice) {
			if (self.aridity() != S::random_choice) self.temperature() = S::random_choice, self.age() = S::random_choice;
		} else if (self.aridity() == S::random_choice) {
			self.temperature() = 1, self.age() = 1;
		}
		self.aridity() = chosen;
		sound(sound_world);
	} else if (spot < S::spot_age) {
		if (self.temperature() == S::random_choice) self.aridity() = 1, self.age() = 1;
		self.temperature() = spot - S::spot_temperature;
		sound(sound_world);
		if (self.temperature() != S::random_choice) self.temperature() = 2 - self.temperature();
	} else if (spot < S::spot_end) {
		if (self.age() == S::random_choice) self.aridity() = 1, self.temperature() = 1;
		self.age() = spot - S::spot_age;
		sound(sound_world);
	} else {
		self.hovered() = -1;
	}
	refresh(c, depth, self);
}

uint32_t world_setup_key(rc::Cpu& c, WorldSetup self, int32_t, int32_t key) {
	constexpr uint32_t depth = 4;
	if (key == key_return) finish(c, depth, self, 0, sound_accept);
	else if (key == key_escape) finish(c, depth, self, -1, sound_cancel);
	return 1;
}

void world_setup_command(rc::Cpu& c, WorldSetup self, int32_t id) {
	constexpr uint32_t depth = 4;
	if (id == -1) finish(c, depth, self, -1, sound_cancel);
	else if (id == 0) finish(c, depth, self, 0, sound_accept);
}

void title_load_art(rc::Cpu& c) {
	// The pictures' surface and the combo boxes' three sprites, where the
	// original's frame has them; the calls go below it.
	constexpr uint32_t depth = 0x2e4;
	const uint32_t surface = Frame(c).local<Surface>(0x2c4).addr;
	const auto parts = Frame(c).local<gaddr<Sprite>[3]>(0x2d0);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, civ3::Surface(c, surface));
	popup_background_hook(c) = code_of<&popup_paint_background>();
	// A picture's path, where the scenario resolves it to another than the
	// one kept at `loaded` (kept there anew), else none.
	const auto changed = [&](uint32_t name, Text<0x104> loaded) -> uint32_t {
		const uint32_t path =
		    direct_at<paths::scenario_resolve>(c, depth, civ3::the_scenario(c), gaddr<const char>(name), true).addr;
		if (crt::same_ignoring_case(c, path, loaded.addr)) return 0;
		::civ3::Bytes(c, loaded.addr).strcpy(::civ3::Bytes(c, path));
		return path;
	};
	const auto read = [&](uint32_t into, uint32_t path) {
		return civ3::direct_at<civ3::engine::pcx_read>(c, depth, civ3::Surface(c, into), path, 0, 0, 0x100, 2);
	};
	const auto cut = [&](uint32_t sprite, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t flag) {
		civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth, civ3::Sprite(c, sprite),
			civ3::Surface(c, surface), x, y, w, h, 1, flag);
	};
	const auto jgl_size = [&](bool width) {
		const uint32_t jgl = Surface(c, surface).jgl_surface();
		const engine::WindowSurface target(c, jgl);
		return jgl ? static_cast<int32_t>(width ? target.width_at(c, depth) : target.height_at(c, depth)) : 0;
	};
	const auto release = [&] { civ3::direct_at<civ3::engine::surface_release>(c, depth, civ3::Surface(c, surface)); };
	const auto done = [&] { civ3::direct_at<civ3::engine::surface_destruct>(c, depth, civ3::Surface(c, surface)); };
	// The popups' and menus' background, a surface of its own that the
	// popups take (a failed read ends it all).
	if (const uint32_t path = changed(::source_literals::str_popup_background.ptr().addr, loaded_popup_background(c))) {
		if (read(popup_background_surface(c).addr, path)) return done();
		popup_13dc(c).set(popup_background_surface(c).addr);
	}
	// The title's background, whole.
	if (const uint32_t path = changed(::source_literals::str_title_background.ptr().addr, loaded_title_background(c))) {
		read(surface, path);
		const int32_t h = jgl_size(false), w = jgl_size(true);
		cut(::civ3::title_background_sprite(c).addr, 0, 0, w, h, 0);
		release();
	}
	// Its three buttons, side by side, and their alpha.
	if (const uint32_t path = changed(::source_literals::str_title_buttons.ptr().addr, loaded_title_buttons(c))) {
		read(surface, path);
		for (int32_t k = 0; k < 3; ++k)
			cut(::civ3::title_button_sprites(c)[u32(k)].addr, jgl_size(true) / 3 * k, 0, 0x27, 0x27, 0);
		release();
	}
	if (const uint32_t path = changed(::source_literals::str_title_alpha.ptr().addr, loaded_title_alpha(c))) {
		read(surface, path);
		cut(title_alpha_sprite(c).addr, 0, 0, 0x26, 0x26, 0);
		release();
	}
	// The popups' and the buttons' first row of colours, their styles and
	// sizes [guess].
	for (const auto colors : {popup_button_colors(c), initial_button_colors(c)}) {
		colors[1].set(control_styles(c)[1].addr);
		colors[2].set(control_styles(c)[2].addr);
		colors[0].set(control_styles(c)[0].addr);
	}
	for (const uint32_t index : {4u, 0u, 3u}) control_metrics(c)[index] = 0x23;
	unknown_0074cedc(c) = 0x23;
	for (const uint32_t index : {6u, 5u, 2u, 1u}) control_metrics(c)[index] = 0xa;
	// The OK and close buttons' three states each, which the popups' table
	// of their images takes.
	if (const uint32_t path = changed(::source_literals::str_ok_close_states.ptr().addr, loaded_ok_close_states(c))) {
		if (!read(surface, path)) {
			for (int32_t k = 0, x = 1; x < 0x6d; x += 0x24, ++k) {
				cut(ok_button_sprites(c)[u32(k)].addr, x, 1, 0x14, 0x14, 1);
				cut(close_button_sprites(c)[u32(k)].addr, x + 0x14, 1, 0x10, 0x14, 1);
			}
			for (uint32_t k = 0; k < 3; ++k) {
				popup_button_images(c)[0][k].set(ok_button_sprites(c)[k].addr);
				popup_button_images(c)[1][k].set(close_button_sprites(c)[k].addr);
			}
		}
		release();
	}
	// The check boxes' three states.
	if (const uint32_t path = changed(::source_literals::str_check_boxes.ptr().addr, loaded_check_boxes(c))) {
		read(surface, path);
		for (int32_t k = 0, x = 1; k < 3; ++k, x += 0x10) cut(check_box_sprites(c)[u32(k)].addr, x, 1, 0x10, 0x10, 1);
		for (uint32_t k = 0; k < 3; ++k)
			check_box_images(c)[k].set(check_box_sprites(c)[k].addr);
		release();
	}
	direct_at<popup_load_art>(c, depth);
	// The combo boxes' top bar and buttons, three sprites each made on the
	// heap (a sprite's constructor is sprite_construct's) and handed
	// over (a failed read ends it all).
	const auto combo = [&](uint32_t name, Text<0x104> loaded, auto at, auto take) {
		const uint32_t path = changed(name, loaded);
		if (!path) return true;
		if (read(surface, path)) return false;
		const int32_t h = jgl_size(false);
		for (uint32_t k = 0; k < 3; ++k) {
			const uint32_t sprite = direct_at<crt::operator_new>(c, depth, 0x2cu).addr;
			if (sprite) civ3::direct_at<civ3::engine::sprite_construct>(c, depth, civ3::Sprite(c, sprite));
			parts[k].set(sprite);
			const auto [x, y, w, sh] = at(k, h);
			cut(sprite, x, y, w, sh, 1);
		}
		take(gaddr<const uint32_t>(parts.addr));
		release();
		return true;
	};
	if (!combo(::source_literals::str_combo_topbar.ptr().addr, loaded_combo_topbar(c),
	           [](uint32_t k, int32_t h) { return std::array{1 + 0x55 * static_cast<int32_t>(k), 0, 0x54, h}; },
	           [&](gaddr<const uint32_t> sprites) { direct_at<combo_set_topbar>(c, depth, sprites); }))
		return done();
	combo(::source_literals::str_combo_buttons.ptr().addr, loaded_combo_buttons(c),
	      [](uint32_t k, int32_t) { return std::array{1 + 0x14 * static_cast<int32_t>(k), 1, 0x13, 0x14}; },
	      [&](gaddr<const uint32_t> sprites) { direct_at<combo_set_buttons>(c, depth, sprites); });
	done();
}

bool main_menu_new_game(rc::Cpu& c, int32_t mode) {
	// The world setup screen, where the original's frame has it; the calls
	// go below it.
	constexpr uint32_t depth = 0x3e4c;
	const WorldSetup screen = Frame(c).local<WorldSetup>(0x3e40);
	const bool interactive =
	    mode == 1 || mode == 0 || (mode == 3 && civ3::the_scenario(c).sections_loaded()[1].get() == 0);
	const WorldCharacteristics world = civ3::the_map(c).world();
	const NewGame settings = the_new_game(c);
	for (;;) {
		if (interactive) {
			direct_at<world_setup_construct>(c, depth, screen);
			const int32_t result = direct_at<world_setup_run>(c, depth, screen, world, uint8_t{mode == 0});
			direct_at<world_setup_destruct>(c, depth, screen);
			if (result == -1) return true;
		} else {
			world.aridity() = std::clamp(settings.aridity().get(), 0, 3);
			world.chosen_barbarian_activity() = std::clamp(settings.barbarian_activity().get(), -1, 4);
			world.landmass() = std::clamp(settings.landmass().get(), 0, 3);
			world.ocean_coverage() = std::clamp(settings.ocean_coverage().get(), 0, 4);
			world.temperature() = std::clamp(settings.temperature().get(), 0, 3);
			world.age() = std::clamp(settings.age().get(), 0, 3);
			world.world_size() = settings.world_size() == 5
			                         ? std::clamp(static_cast<int32_t>(civ3::direct_at<civ3::crt::rand>(c, depth)) % 5, 0, 4)
			                         : std::clamp(settings.world_size().get(), 0, 4);
		}
		if (!direct_at<game::set_up>(c, depth, mode)) return false;
		if (!interactive) return true;
	}
}

bool campaign_chosen(rc::Cpu& c, CampaignScreen self) {
	const gaddr<CrtFile> file = direct<crt::fopen>(c, gaddr<const char>(self.next_path().addr), gaddr<const char>(::civ3::source_literals::str_rb.ptr().addr));
	if (!file.addr) return false;
	direct<crt::fclose>(c, file);
	return true;
}

int32_t game_start(rc::Cpu& c, uint8_t quick) {
	// The text reader, the popup of the choice of the default rules, the
	// scenarios' choices and a hotseat game's names, where the original's
	// frame has them; the calls go below it.
	constexpr uint32_t depth = 0x2c48;
	const uint32_t reader = Frame(c).local<TextReader>(0x28dc).addr;
	const GamePopup rules_popup = Frame(c).local<GamePopup>(0x26c0);
	const uint32_t none = ~0u;
	const auto prefs_int = [&](uint32_t key, int32_t fallback) {
		return civ3::direct_at<civ3::prefs::read_int>(c, depth, key, fallback, 0);
	};
	const auto label = [&](uint32_t offset) {
		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::StringPool(c, civ3::the_text_buffer(c).addr), civ3::text_labels(c)[(offset) / 4].get()).addr;
	};
	// The music's and the effects' volumes, each its setting's share of
	// the main one's (of 127).
	const auto volumes = [&] {
		const double main = static_cast<double>(prefs_int(::source_literals::str_main_volume.ptr().addr, 0x7f)) * (1.0 / 127.0);
		const int32_t music = prefs_int(::source_literals::str_music_volume.ptr().addr, 0x7f);
		civ3::direct_at<civ3::engine::sound_mixer_set_volume>(c, depth, civ3::the_sound_wave_manager(c).addr, 0,
			u32(civ3::ftol(static_cast<double>(music) * main)));
		const int32_t effects = prefs_int(::source_literals::str_sfx_volume.ptr().addr, 0x7f);
		civ3::direct_at<civ3::engine::sound_mixer_set_volume>(c, depth, civ3::the_sound_wave_manager(c).addr, 1,
			u32(civ3::ftol(static_cast<double>(effects) * main)));
	};
	const auto playing = [&](SoundProxy sound) {
		return civ3::direct_at<civ3::engine::sound_is_playing>(c, depth, sound) != 0;
	};
	const auto fade = [&](SoundProxy sound, uint32_t ms) {
		civ3::direct_at<civ3::engine::sound_fade_out>(c, depth, sound.addr, ms);
	};
	const auto end = [&](int32_t result) {
		TextReader(c, reader).vtable() = CIV3_VTABLE(text_reader_vtable);
		civ3::direct_at<civ3::engine::text_reader_base_destruct>(c, depth, civ3::TextReader(c, reader));
		return result;
	};
	civ3::direct_at<civ3::engine::text_reader_construct>(c, depth, civ3::TextReader(c, reader));
	const bool grand = prefs_int(::source_literals::str_grand_choice.ptr().addr, 0) == 0xd5b;
	const uint32_t form = civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr;
	const uint32_t screen = civ3::the_main_screen(c).addr;
	civ3::direct_at<civ3::engine::form_clear>(c, depth, civ3::Form(c, screen), 0x80000000);
	civ3::direct_at<civ3::prefs::read_setup>(c, depth, 0);
	volumes();
	civ3::direct_at<civ3::replay::clear>(c, depth, civ3::the_replay(c));
	unknown_0074cf90(c) = unknown_0074cf90(c).get() & ~4u;
	civ3::direct_at<civ3::ui::ui_styles_init>(c, depth);
	// The version ("%d.%02d%c") and the remark of Text\version.txt.
	civ3::crt::format(c, ::civ3::version_text(c).addr, ::source_literals::str_version_number.ptr().addr,
		::civ3::source_literals::version_major.get(), ::civ3::source_literals::version_minor.get(),
		int32_t{static_cast<int8_t>(::civ3::source_literals::version_letter.get())});
	const uint32_t version_file =
	    direct_at<paths::scenario_resolve>(c, depth, civ3::the_scenario(c), gaddr<const char>(::civ3::source_literals::str_version_txt.ptr().addr), true).addr;
	if (!static_cast<uint32_t>(civ3::direct_at<civ3::engine::text_open>(c, depth, version_file, ::source_literals::str_remark.ptr().addr)) && civ3::direct_at<civ3::engine::text_read_line>(c,
		depth).addr)
		civ3::platform_at<platform::cp1252::copy_bounded>(c, depth, ::civ3::version_remark(c).addr, civ3::direct_at<civ3::engine::text_read_field>(c,
			depth).addr, 0x100);
	civ3::direct_at<civ3::scenario::set_up>(c, depth, civ3::the_scenario(c));
	civ3::direct_at<civ3::engine::labels_load>(c, depth);
	const NewGame settings = the_new_game(c);
	const Surface surface = Form(c, screen).surface();
	const SoundProxy music = menu_music(c), credits_track = credits_music(c);
	for (;;) {
		civ3::the_main_screen(c).loading() = 0;
		civ3::direct_at<civ3::ui::close_popups>(c, depth, false);
		civ3::direct_at<civ3::prefs::read_setup>(c, depth, 0);
		if (!settings.top_menu() && !settings.seed()) settings.top_menu() = 1;
		// The title: its background, the version and remark at the
		// bottom left, and the copyright's four lines under the middle.
		const Sprite title = ::civ3::title_background_sprite(c);
		const auto screen_w = [&] { return civ3::the_scenario(c).screen_width().get(); };
		const auto screen_h = [&] { return civ3::the_scenario(c).screen_height().get(); };
		the_game(c).is_offline_mp() = 0;
		the_game(c).is_pbem() = 0;
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, civ3::Sprite(c, title.addr), surface,
			u32((screen_w() - title.width()) / 2), u32((screen_h() - title.height()) / 2), civ3::Palette(c, 0));
		// White and black, RGB555's: the original asks jgl's IsRGB565 (slot
		// 0xb4) for each, which answers 0 (jgl/include/jgl/surface.h,
		// SurfaceFormat).
		const auto style = [&](uint32_t colour) { civ3::direct_at<civ3::engine::surface_set_style0>(c, depth,
			surface, colour, none, 2, 2); };
		style(0x80007fff);
		::civ3::version_line(c).bytes()[0] = 0;
		::civ3::Bytes(c, ::civ3::version_line(c).addr).strcpy(::civ3::Bytes(c, ::civ3::version_text(c).addr));
		if (::civ3::version_remark(c).bytes()[0].get()) {
			::civ3::Bytes(c, ::civ3::version_line(c).addr + u32(::civ3::Bytes(c, ::civ3::version_line(c).addr).str().size())).strcpy(::civ3::Bytes(c, ::civ3::source_literals::str_dash.ptr().addr));
			::civ3::Bytes(c, ::civ3::version_line(c).addr + u32(::civ3::Bytes(c, ::civ3::version_line(c).addr).str().size())).strcpy(::civ3::Bytes(c, ::civ3::version_remark(c).addr));
		}
		{
			const int32_t y = screen_h() - 0xd;
			const uint32_t font = civ3::direct_at<civ3::engine::font_table_get>(c, depth,
				font_table(c), 0xc, 0);
			civ3::direct_at<civ3::engine::surface_draw_text_at>(c, depth, surface,
				civ3::DrawingFont(c, font), ::civ3::version_line(c).addr, 1, u32(y),
				::civ3::Bytes(c, ::civ3::version_line(c).addr).str().size());
		}
		style(0x80007fff);
		{
			const int32_t x = (screen_w() - title.width()) / 2;
			int32_t y = (screen_h() - title.height()) / 2 + 0x2c3;
			for (const uint32_t line : {labels::copyright_1, labels::copyright_2, labels::copyright_3, labels::copyright_4}) {
				const uint32_t font = civ3::direct_at<civ3::engine::font_table_get>(c, depth,
					font_table(c), 0xa, 0);
				y = static_cast<int32_t>(
				    civ3::direct_at<civ3::engine::surface_draw_text_lines>(c, depth, surface,
					civ3::DrawingFont(c, font), label(line), x, y, 0x400));
			}
		}
		style(0x80000000);
		civ3::direct_at<civ3::engine::window_blit>(c, depth, civ3::Form(c, screen));
		// The choice: a quick start where asked (2), a game being joined
		// [guess] (8), else the menu's.
		int32_t choice;
		if (quick) {
			choice = 2;
			keys_off(c) = 0;
		} else if (::civ3::mp_join_pending(c).get()) {
			choice = 8;
			keys_off(c) = 0;
		} else {
			::civ3::main_menu_choice(c) = none;
			::civ3::main_menu_shown(c) = 1;
			keys_off(c) = 0;
			if (settings.preferences() & 8) {
				if (playing(credits_track)) fade(credits_track, 0x7d0);
				civ3::direct_at<civ3::game::main_menu_music>(c, depth);
				civ3::direct_at<civ3::engine::sound_play>(c, depth, music);
			}
			civ3::direct_at<civ3::ui::main_menu_choose>(c, depth);
			choice = static_cast<int32_t>(::civ3::main_menu_choice(c).get());
			::civ3::main_menu_shown(c) = 0;
			if (choice < 0 || choice == 10) return end(1);
		}
		settings.top_menu() = choice;
		civ3::direct_at<civ3::prefs::write_setup>(c, depth);
		direct_at<domestic_advisor_reset_for_game>(c, depth, domestic_advisor_state(c));
		direct_at<trade_advisor_reset_for_game>(c, depth, the_trade_advisor(c));
		direct_at<military_advisor_reset_for_game>(c, depth, military_advisor_state(c));
		direct_at<foreign_advisor_reset_for_game>(c, depth, foreign_advisor_state(c));
		direct_at<culture_advisor_reset_for_game>(c, depth, culture_advisor_state(c));
		direct_at<tutorial::set_on>(c, depth, the_tutorial(c), false);
		const auto load_default = [&](bool with_third) { return direct_at<scenario::load_default>(c, depth, civ3::the_scenario(c), with_third) != 0; };
		const auto new_game = [&](int32_t mode) { return direct_at<main_menu_new_game>(c, depth, mode); };
		// A scenario's choices (five words of -1) and its load.
		const auto load_scenario = [&](Array<Field<int32_t>, 5> choices, uint32_t path, uint32_t flag) {
			for (uint32_t k = 0; k < choices.count; ++k) choices[k] = -1;
			return static_cast<uint32_t>(civ3::direct_at<civ3::scenario::load>(c, depth, civ3::the_scenario(c), path, 0,
				choices.addr, flag)) != 0;
		};
		const auto mp_end = [&] { direct_at<civ3::net::host_end>(c, depth); };
		const auto clear_player_records = [&] { direct_at<net::player_records_clear>(c, depth, net::the_mp_session(c)); };
		const auto leave = [&] { civ3::platform_at<platform::sync::destroy>(c, depth, mp_lock(c).addr); };
		// One of the network's messages (kicked, cancelled, full, a bad
		// version) in the game's popup.
		const auto message = [&](int32_t r) {
			const uint32_t texts[] = {::source_literals::str_mp_got_kicked.ptr().addr, ::source_literals::str_mp_game_cancelled.ptr().addr, ::source_literals::str_mp_game_full.ptr().addr,
			                          ::source_literals::str_mp_bad_version.ptr().addr};
			Popup(c, form).set_script_text_at(c, depth, civ3::script_path(c).addr, texts[r - 2], -1, 0, 0, 0);
			civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, form), 0, 0);
		};
		// Whether the menu shows again (the choice came back to it), or ends
		// with the game it started.
		bool again = false;
		switch (choice) {
		case 0: again = load_default(true) || new_game(0); break;
		case 1:
			if (grand) {
				construct_game_popup(c, depth, rules_popup);
				Popup(c, rules_popup.addr).set_script_text_at(c, depth, civ3::script_path(c).addr, ::source_literals::str_choose_default.ptr().addr, -1, 0, 0, 0);
				const uint32_t r = static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, rules_popup.addr),
					0, 0));
				scenario_rules_choice(c)[0] = r ? 2 : 1;
				destroy_game_popup(c, depth, rules_popup);
			}
			again = load_default(true) || new_game(1);
			break;
		case 2: {
			settings.seed() = 0;
			const uint8_t rules = civ3::the_scenario(c).rules_kind().get();
			const bool same = scenario_rules_choice(c)[2].get() && rules &&
			                  scenario_rules_choice(c)[1].get() == rules;
			civ3::direct_at<civ3::ui::message_log_begin_progress>(c, depth, civ3::the_main_gui(c),
				same ? 0x23u : 0x16u, 1, 0);
			again = load_default(false) || new_game(2);
			if (civ3::the_main_screen(c).cursor_busy_flag().get() || civ3::direct_at<civ3::engine::window_shown>(c, depth,
				civ3::Window(c, civ3::the_main_screen(c).cursor_object().addr))) {
				civ3::platform_at<platform::input::set_cursor>(c, depth, civ3::the_main_screen(c).cursor_handle().get());
				civ3::the_main_screen(c).cursor_busy_flag() = 0;
			}
			civ3::direct_at<civ3::engine::form_reset>(c, depth, civ3::Form(c, civ3::the_main_screen(c).cursor_object().addr));
			break;
		}
		case 3:
			again = static_cast<uint32_t>(civ3::direct_at<civ3::save::load_game_dialog>(c, depth, 0)) != 0;
			if (!again) {
				if (start_pending(c).get()) {
					civ3::direct_at<civ3::ui::input_resume>(c, depth);
					the_game(c).flags() = settings.rules();
				}
			} else if (!playing(music)) {
				volumes();
				civ3::direct_at<civ3::engine::sound_play>(c, depth, music);
			}
			break;
		case 4: again = load_scenario(Frame(c).local<int32_t[5]>(0x2c24), 0, 0) || new_game(3); break;
		case 5: again = load_scenario(Frame(c).local<int32_t[5]>(0x2bfc), 0, 1) || new_game(3); break;
		case 6:
			if (load_default(false) || static_cast<uint32_t>(civ3::direct_at<civ3::hall_of_fame::screen_show>(c, depth,
				the_campaign_screen(c), 1)) != 1 ||
			    !direct_at<campaign_chosen>(c, depth, the_campaign_screen(c))) {
				again = true;
					break;
			}
			again = load_scenario(Frame(c).local<int32_t[5]>(0x2c10), the_campaign_screen(c).next_path().addr, 0) || new_game(3);
			break;
		case 7:
			::civ3::main_menu_shown(c) = 1;
			civ3::direct_at<civ3::ui::main_screen_preferences>(c, depth, civ3::MainScreen(c, screen));
			::civ3::main_menu_shown(c) = 0;
			again = true;
			break;
		case 8: {
			// A network game.
			::civ3::mp_hotseat_chosen(c) = 0;
			::civ3::mp_email_chosen(c) = 0;
			mp_setup::the_mp_setup(c).game_rules() = 0;
			if (!sound_opened(c).get() && prefs_int(::civ3::source_literals::str_no_sound.ptr().addr, 0)) {
				const uint32_t device = engine::window_graphics(c)->window_handle_at(c, depth);
				civ3::direct_at<civ3::engine::sound_open_device>(c, depth, device, 2);
				direct_at<game::sound_set_up>(c, depth, gaddr<uint16_t>(game::sound_system(c).addr));
				sound_opened(c) = 1;
			}
			unknown_00b64a00(c) = 0;
			direct_at<net::game_type_reset>(c, depth, mp_setup::the_mp_setup(c), true);
			direct_at<mp_session_reset>(c, depth, the_mp_session(c));
			clear_player_records();
			direct_at<net::reset_players>(c, depth, the_mp_players(c));
			direct_at<net::reset>(c, depth, civ3::the_mp_object(c));
			load_default(false);
			the_map(c).civ_count() = mp_setup::slots;
			mp_setup::clear_slots(c);
			mp_lock_held(c) = 1;
			civ3::platform_at<platform::sync::initialize>(c, depth, mp_lock(c).addr);
			if (!::civ3::mp_join_pending(c).get()) {
				// The game's type: on the Internet or a LAN (Location 1, 0),
				// hotseat (3) or by e-mail (4).
				Popup(c, form).set_script_text_at(c, depth, civ3::script_path(c).addr, ::source_literals::str_mp_choose_gametype.ptr().addr, -1, 0, 0x40, 0);
				const auto r = civ3::direct_at<civ3::ui::popup_show>(c, depth,
					civ3::Popup(c, form), 0, 0);
				if (r < 0 || r > 3) {
					if (civ3::net::net_globals::quit_game(c).get()) return end(static_cast<int32_t>(civ3::net::net_globals::quit_game(c).get()));
					continue;
				}
				const int32_t location = r == 0 ? 1 : r == 1 ? 0 : -1;
				if (r == 2) {
					::civ3::mp_hotseat_chosen(c) = 1;
					mp_setup::the_mp_setup(c).game_type() = mp_setup::hotseat;
				} else if (r == 3) {
					::civ3::mp_email_chosen(c) = 1;
					mp_setup::the_mp_setup(c).game_type() = mp_setup::email;
				}
				if (location != -1) civ3::direct_at<civ3::prefs::write_int>(c, depth,
					::civ3::source_literals::str_location.ptr().addr, u32(location), 0);
			}
			direct_at<civ3::net::host_begin>(c, depth, civ3::gaddr<const uint8_t>(::source_literals::mp_guid.ptr().addr), 0u);
			bool bl = true;
			if (::civ3::mp_join_pending(c).get()) {
				// A game being joined [guess]: its address, and the player's
				// names or the session's.
				::civ3::Bytes(c, ::civ3::mp_session_address(c).addr).strcpy(::civ3::Bytes(c, mp_join_address(c).addr));
				if (::civ3::mp_join_direct(c).get()) {
					clear_player_records();
					direct_at<civ3::net::host_session>(c, depth, civ3::gaddr<const char>(::civ3::mp_join_name(c).addr), civ3::gaddr<const char>(mp_join_address(c).addr));
					mp_setup::the_mp_setup(c).game_type() = mp_join_type(c).get();
				} else {
					::civ3::Bytes(c, mp_session_name(c).addr).strcpy(::civ3::Bytes(c, ::civ3::mp_join_name(c).addr));
					mp_session_name_flag(c) = 0;
					::civ3::mp_session_joining(c) = 1;
				}
				const auto r = direct_at<mp_session_run>(c, depth, the_mp_session(c));
				if (r == 0) {
					mp_end();
					clear_player_records();
				} else if (r == 1) {
					bl = false;
					direct_at<mp_setup_screen>(c, depth, 0, prefs_int(::source_literals::str_mp_quick.ptr().addr, 0));
				} else if (r >= 2 && r <= 5) {
					mp_end();
					clear_player_records();
					message(r);
				}
				leave();
				again = bl;
				break;
			}
			// The lobby, or a hotseat or e-mail game's names (the
			// player's net name and "'s_Game" after it).
			for (;;) {
				int32_t lobby;
				if (!::civ3::mp_email_chosen(c).get() && !::civ3::mp_hotseat_chosen(c).get()) {
					lobby = civ3::direct_at<civ3::ui::mp_lobby_run>(c, depth,
						::civ3::the_mp_lobby(c));
				} else {
					const uint32_t game_name = Frame(c).local<uint8_t>(0x2be8).ptr().addr, player_name = Frame(c).local<uint8_t>(0x2ae4).ptr().addr, fallback = Frame(c).local<uint8_t>(0x29e0).ptr().addr;
					Bytes(c, game_name).at<uint8_t>(0).set(0);
					Bytes(c, player_name).at<uint8_t>(0).set(0);
					Bytes(c, fallback).at<uint8_t>(0).set(0);
					::civ3::Bytes(c, fallback).strcpy(::civ3::Bytes(c, label(0x5c)));
					civ3::direct_at<civ3::prefs::read_string>(c, depth,
						::civ3::source_literals::str_net_name.ptr().addr, fallback, 0);
					Bytes(c, player_name).strcpy(Bytes(civ3::prefs::value(c)));
					::civ3::Bytes(c, game_name).strcpy(::civ3::Bytes(c, player_name));
					civ3::temp_str(c).bytes()[0] = 0;
					::civ3::Bytes(c, civ3::temp_str(c).addr).strcpy(::civ3::Bytes(c, label(0x94)));
					::civ3::Bytes(c, game_name + u32(::civ3::Bytes(c, game_name).str().size())).strcpy(::civ3::Bytes(c, civ3::temp_str(c).addr));
					::civ3::Bytes(c, ::civ3::mp_session_address(c).addr).strcpy(::civ3::Bytes(c, game_name));
					clear_player_records();
					direct_at<civ3::net::host_session>(c, depth, civ3::gaddr<const char>(player_name), civ3::gaddr<const char>(game_name));
					lobby = 2;
				}
				bl = lobby != 0;
				if (!bl) break;
				// The session, after which the lobby is done. The lobby's
				// results of GameSpy's rooms, 1 and 3, which went to GameSpy's
				// staging room (0x00497dc0) and then its query reporting's
				// end, never come: the lobby gives them only where GameSpy's
				// peer is connected, which the dropped SDK's never is
				// (civ3/libs/gamespy.cpp, civ3/ui/mp_lobby.cpp).
				::civ3::mp_session_joining(c) = 0;
				const auto r = direct_at<mp_session_run>(c, depth, the_mp_session(c));
				bl = r == 1;
				if (r >= 2 && r <= 5) message(r);
				break;
			}
			mp_setup::clear_slots(c);
			if (the_game(c).is_offline_mp()) {
				if (bl) {
					bl = false;
					mp_end();
					leave();
					again = false;
					break;
				}
			} else if (bl) {
				direct_at<mp_setup_screen>(c, depth, 0, prefs_int(::source_literals::str_mp_quick.ptr().addr, 0));
				leave();
				again = false;
				break;
			}
			mp_end();
			leave();
			again = true;
			break;
		}
		case 9:
			if (playing(music)) fade(music, 0x7d0);
			if (settings.preferences() & 8) {
				volumes();
				civ3::direct_at<civ3::engine::sound_play>(c, depth, credits_track);
			}
			civ3::direct_at<civ3::ui::credits_run>(c, depth, credits(c));
			if (playing(credits_track)) fade(credits_track, 0x7d0);
			again = true;
			break;
		default: break;
		}
		if (!again) {
			if (!civ3::net::net_globals::quit_game(c).get() && (settings.preferences() & 8)) fade(music, 0x1388);
			return end(static_cast<int32_t>(civ3::net::net_globals::quit_game(c).get()));
		}
		if (civ3::net::net_globals::quit_game(c).get()) return end(static_cast<int32_t>(civ3::net::net_globals::quit_game(c).get()));
	}
}

} // namespace civ3::ui

CIV3_ADAPTER(world_setup_load_art, civ3::ui::world_setup_load_art);
CIV3_ADAPTER(world_setup_run, civ3::ui::world_setup_run);
CIV3_ADAPTER(world_setup_mouse_move, civ3::ui::world_setup_mouse_move);
CIV3_ADAPTER(world_setup_left_up, civ3::ui::world_setup_left_up);
CIV3_ADAPTER(world_setup_key, civ3::ui::world_setup_key);
CIV3_ADAPTER(world_setup_command, civ3::ui::world_setup_command);
CIV3_ADAPTER(main_menu_new_game, civ3::ui::main_menu_new_game);
CIV3_ADAPTER(title_load_art, civ3::ui::title_load_art);
CIV3_ADAPTER(game_start, civ3::ui::game_start);
CIV3_ADAPTER(campaign_chosen, civ3::ui::campaign_chosen);
CIV3_ADAPTER(player_setup_load_art, civ3::ui::player_setup_load_art);
