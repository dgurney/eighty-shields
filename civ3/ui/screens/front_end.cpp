// The front end (civ3/include/civ3/ui/front_end.h).

#include "civ3/engine/frame.h"
#include "civ3/net/layer_globals.h"
#include "civ3/engine/window.h"
#include "civ3/engine/startup.h"
#include "civ3/engine/text.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/edit_field.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/drawing.h"
#include "civ3/game/audio.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/ui/picker.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/files.h"
#include "civ3/engine/sprites.h"
#include "civ3/guest/code.h"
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
#include "civ3/ui/main_menu.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"
#include "platform/version.h"

#include <algorithm>
#include <cstring>
#include <string_view>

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
CIV3_GLOBAL(initial_button_art, button_art, gaddr<void>[3]);
CIV3_GLOBAL(control_metrics, control_metrics, uint32_t[7]);
CIV3_GLOBAL(unknown_0074cedc, unknown_0074cedc, uint32_t);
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
CIV3_GLOBAL(control_styles, control_styles, civ3::embed<civ3::SurfaceFrame>[3]);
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


} // namespace

void world_setup_load_art(WorldSetup self, WorldCharacteristics, uint8_t new_game) {
	// The pictures' surface, the window's rectangle and the seed's digits,
	// where the original's frame has them; the calls go below it.

	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	civ3::storage_t<char[12]> digits_storage{};
	const Text<12> digits = civ3::local_view<char[12]>(digits_storage);
	const WorldSetup f = self;
	const auto screen_w = [&] { return civ3::the_scenario().screen_width().get(); };
	const auto screen_h = [&] { return civ3::the_scenario().screen_height().get(); };
	civ3::engine::surface_construct(surface);
	civ3::engine::surface_init(surface, static_cast<uint32_t>(screen_w()), static_cast<uint32_t>(screen_h()), 0, 1, 0, 0);
	const auto read = [&](gaddr<const char> name) {
		const gaddr<char> path =
		    paths::scenario_resolve(civ3::the_scenario(), gaddr<const char>(name), true);
		civ3::engine::pcx_read(surface, path, civ3::Palette::none(), 0, 0x100, 1);
	};
	const auto cut = [&](Sprite sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		civ3::engine::sprite_copy_surface(sprite, surface, x, y, w, h, 1, 1);
	};
	// The background, whole, and the window made its size in the middle of
	// the screen (none where that fails).
	read(::source_literals::str_world_setup_background.ptr());
	{
		const auto jgl = [&] { return surface.jgl_surface().get(); };
		const int32_t h = jgl() ? static_cast<int32_t>(engine::WindowSurface(jgl().as<engine::WindowSurface>()).height()) : 0;
		const int32_t w = jgl() ? static_cast<int32_t>(engine::WindowSurface(jgl().as<engine::WindowSurface>()).width()) : 0;
		cut(self.background(), 0, 0, w, h);
	}
	const Sprite background = self.background();
	const int32_t left = (screen_w() - background.width()) / 2, top = (screen_h() - background.height()) / 2;
	rect.left() = left;
	rect.top() = top;
	rect.right() = background.width() + left;
	rect.bottom() = background.height() + top;
	if (civ3::engine::window_set_rect(self.form(), rect, nullptr, 0, civ3::Window(0), civ3::Window(0), civ3::engine::WindowFrameMetrics(0))) {
		civ3::engine::surface_destruct(surface);
		return;
	}
	// The landmass and water's nine large pictures (three by three), and
	// their small buttons' plain, lit and pressed nine.
	read(::source_literals::str_world_setup_landmass_large.ptr());
	for (int32_t k = 0; k < 9; ++k) cut(self.landmass_pictures()[k], k % 3 * 0x12d + 1, k / 3 * 0x113 + 1, 0x12c, 0xc8);
	for (const auto& [name, at] : {std::pair{::source_literals::str_world_setup_landmass_small.ptr(), 0u},
	                               std::pair{::source_literals::str_world_setup_landmass_lit.ptr(), 18u},
	                               std::pair{::source_literals::str_world_setup_landmass_pressed.ptr(), 9u}}) {
		read(name);
		for (int32_t k = 0; k < 9; ++k) cut(self.landmass_buttons()[at + static_cast<uint32_t>(k)], 1 + 0x4c * k, 1, 0x4b, 0x32);
	}
	// The climate's, temperature's and age's three large pictures each, and
	// their small buttons, plain, lit and pressed.
	struct Landscapes {
		gaddr<const char> path;
		Array<Sprite, 3> pictures;
		Array<Sprite, 9> buttons;
		int32_t button_y;
	};
	const Landscapes landscapes[] = {
		{::source_literals::str_world_setup_climate.ptr(), self.climate_pictures(), self.climate_buttons(), 1},
		{::source_literals::str_world_setup_temperature.ptr(), self.temperature_pictures(), self.temperature_buttons(), 0x7c},
		{::source_literals::str_world_setup_age.ptr(), self.age_pictures(), self.age_buttons(), 0x119},
	};
	for (const Landscapes& group : landscapes) {
		read(group.path);
		for (int32_t k = 0; k < 3; ++k) {
			cut(group.pictures[k], 1 + 0x12d * k, 1, 0x12c, 0xc8);
			cut(group.buttons[k], 1 + 0x4c * k, 0x153, 0x4b, 0x32);
		}
	}
	for (const auto& [name, state] : {std::pair{::source_literals::str_world_setup_lit.ptr(), 6u},
	                                 std::pair{::source_literals::str_world_setup_pressed.ptr(), 3u}}) {
		read(name);
		for (const Landscapes& group : landscapes)
			for (int32_t k = 0; k < 3; ++k)
				cut(group.buttons[state + static_cast<uint32_t>(k)], 1 + 0x4c * k, group.button_y, 0x4b, 0x32);
	}
	civ3::engine::surface_release(surface);
	self.title_font().set(civ3::ui::font_get(0x18, 0));
	self.heading_font().set(civ3::ui::font_get(0xe, 0));
	self.choice_font().set(civ3::ui::font_get(0xe, 0));
	// Its own surface of the screen's size, filled with colour 0xff.
	const Surface own = self.hit_map();
	civ3::engine::surface_init(own, static_cast<uint32_t>(screen_w()), static_cast<uint32_t>(screen_h()), 8, 1, 0, 0);
	civ3::engine::surface_fill(own, 0, 0, static_cast<uint32_t>(screen_w()), static_cast<uint32_t>(screen_h()), 0xff);
	self.hovered() = -1;
	// The choices: a new game's from the settings it last ended with
	// (conquests.ini's ActualWorld*), a scenario's from those chosen.
	const NewGame settings = the_new_game();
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
		return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[(offset) / 4].get());
	};
	// Its OK (Continue) and back buttons, their tooltips copied into the
	// screen first.
	const auto button = [&](Button control, int32_t id, int32_t x, const Array<Sprite, 3>& pictures,
	                        Text<0x100> tooltip, uint32_t tip) {
		const Sprite p = pictures[0];
		button_create(control, gaddr<const char>(nullptr), id, x, 0x2da, p.width(), p.height(), f.ptr(), 0u);
		for (uint32_t k = 0; k < 3; ++k) control.images()[k] = pictures[k];
		tooltip.bytes()[0] = 0;
		civ3::bytes_of(tooltip).strcpy(::civ3::Bytes(label(tip)));
		button_set_tooltip(control, tooltip.ptr().as<const char>());
		control.control().form().window().close();
	};
	button(self.ok_button(), 0, 0x3c0, ok_button_sprites(), self.ok_tip(), labels::continue_label);
	button(self.back_button(), -1, 0x3de, close_button_sprites(), self.back_tip(), labels::back);
	// The seed's field: as wide as 11 W's, after "Enter Seed: ", with the
	// new game's seed (its name, or its number where the name is "0"), or
	// "0" for a scenario's.
	const TextField seed = self.seed();
	const DrawingFont font = *self.heading_font();
	const int32_t w = static_cast<int32_t>(civ3::engine::font_text_width(font, ::source_literals::str_widest_letter.ptr()));
	const int32_t x = static_cast<int32_t>(civ3::engine::font_text_width(font, label(labels::enter_seed)));
	civ3::ui::text_field_create(seed, static_cast<uint32_t>(x + 0x267), 0x18, w * 11, 0x14, f.as<civ3::Window>(), 0);
	gaddr<const char> text = ::civ3::source_literals::str_zero.ptr();
	if (new_game) {
		text = settings.seed_name().ptr();
		if (settings.seed() && Bytes(text).str() == ::civ3::source_literals::str_zero.get())
			text = crt::write_unsigned_decimal(digits.ptr(), static_cast<uint32_t>(settings.seed()));
	}
	text_field_set_text(seed, text.as<int8_t>());
	civ3::ui::text_field_set_limit(seed, 10);
	// The field's colours, RGB555's (the original asks jgl's IsRGB565, slot
	// 0xb4, for each, even black, which answers 0: jgl/include/jgl/surface.h,
	// SurfaceFormat), and its text's style and font.
	const Surface style = seed.as<Form>().surface();
	seed.background() = 0x80007fdb;
	civ3::engine::surface_set_style0(style, 0x80000000, ~0u, 2, 2);
	seed.frame_dark() = 0x800056b2;
	seed.frame_light() = 0x800056b2;
	seed.selected_text() = 0x80000000;
	seed.selected_background() = 0x80005b36;
	seed.as<Window>().set_focus(1);
	seed.padding() = 4;
	civ3::engine::surface_set_font(style, *self.heading_font(), civ3::DrawingFont(0), civ3::DrawingFont(0), civ3::DrawingFont(0));
	seed.as<Window>().open(0);
	seed.as<Window>().refresh();
	civ3::engine::surface_destruct(surface);
}

void player_setup_load_art(PlayerSetup self, uint8_t new_game) {
	// The pictures' surface and the window's rectangle, where the
	// original's frame has them; the calls go below it.

	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	const PlayerSetup f = self;
	const auto screen_w = [&] { return civ3::the_scenario().screen_width().get(); };
	const auto screen_h = [&] { return civ3::the_scenario().screen_height().get(); };
	civ3::engine::surface_construct(surface);
	civ3::engine::surface_init(surface, static_cast<uint32_t>(screen_w()), static_cast<uint32_t>(screen_h()), 0, 1, 0, 0);
	const auto read = [&](gaddr<const char> name) {
		const gaddr<char> path =
		    paths::scenario_resolve(civ3::the_scenario(), gaddr<const char>(name), true);
		civ3::engine::pcx_read(surface, path, civ3::Palette::none(), 0, 0x100, 1);
	};
	const auto cut = [&](Sprite sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		civ3::engine::sprite_copy_surface(sprite, surface, x, y, w, h, 1, 1);
	};
	const auto whole = [&](Sprite sprite) {
		const auto jgl = [&] { return surface.jgl_surface().get(); };
		const int32_t h = jgl() ? static_cast<int32_t>(engine::WindowSurface(jgl().as<engine::WindowSurface>()).height()) : 0;
		const int32_t w = jgl() ? static_cast<int32_t>(engine::WindowSurface(jgl().as<engine::WindowSurface>()).width()) : 0;
		cut(sprite, 0, 0, w, h);
	};
	// The background, by whose size the window is put in the middle of the
	// screen (nothing more where that fails).
	read(::source_literals::str_player_setup_background.ptr());
	whole(self.background());
	const Sprite background = self.background();
	const int32_t left = (screen_w() - background.width()) / 2, top = (screen_h() - background.height()) / 2;
	rect.left() = left;
	rect.top() = top;
	rect.right() = background.width() + left;
	rect.bottom() = background.height() + top;
	if (civ3::engine::window_set_rect(self.form(), rect, nullptr, 0, civ3::Window(0), civ3::Window(0), civ3::engine::WindowFrameMetrics(0))) {
		civ3::engine::surface_destruct(surface);
		return;
	}
	// The leader's frame, the description box's three parts and the custom
	// leader's button's three.
	read(::source_literals::str_player_setup_leader.ptr());
	whole(self.leader_frame());
	read(::civ3::source_literals::str_civilopedia_description_box.ptr());
	for (int32_t k = 0; k < 3; ++k) cut(self.description_box()[k], 1 + 0x67 * k, 1, 0x66, 0x11);
	read(::source_literals::str_player_setup_custom_leader.ptr());
	for (int32_t k = 0; k < 3; ++k) cut(self.custom_leader_buttons()[k], 1 + 0xc5 * k, 1, 0xc4, 0x5a);
	civ3::engine::surface_release(surface);
	self.title_font().set(civ3::ui::font_get(0x18, 0));
	self.heading_font().set(civ3::ui::font_get(0x10, 0));
	self.text_font().set(civ3::ui::font_get(0xe, 0));
	const Surface own = self.hit_map();
	civ3::engine::surface_init(own, static_cast<uint32_t>(screen_w()), static_cast<uint32_t>(screen_h()), 8, 1, 0, 0);
	civ3::engine::surface_fill(own, 0, 0, static_cast<uint32_t>(screen_w()), static_cast<uint32_t>(screen_h()), 0xff);
	// The choices from the new game's settings: the difficulty, the
	// player's civilization (the last game's actual one for a new game; the
	// scenario's count, its random, where it is none or not playable), the
	// aggression, the rules (masked by those the screen offers [guess]),
	// the turn limit and the victory conditions.
	const NewGame settings = the_new_game();
	self.difficulty() = settings.difficulty();
	self.civilization() = new_game ? settings.final_civs()[0].get() : settings.factions()[0].get();
	self.aggression() = settings.aggression();
	const int32_t civs = civ3::the_scenario().civilization_count();
	if (self.civilization().get() <= 0 || self.civilization().get() > civs ||
	    !biq::game_setup::is_playable(civ3::the_scenario().game_setup(), self.civilization().get()))
		self.civilization() = civ3::the_scenario().civilization_count();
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
	the_game().flags() = the_game().flags() | 0x3ffff;
	civ3::engine::surface_init(self.leader_surface(), 0xc8, 0xf0, 0, 1, 0, 0);
	player_setup_list_civs(self, new_game);
	const auto label = [&](uint32_t offset) {
		return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[(offset) / 4].get());
	};
	// Its Continue and Back buttons, their tooltips through temp_str.
	const auto button = [&](Button control, int32_t id, int32_t x, const Array<Sprite, 3>& pictures,
	                        Text<0x100> tooltip, uint32_t tip) {
		const Sprite p = pictures[0];
		button_create(control, gaddr<const char>(nullptr), id, x, 0x2da, p.width(), p.height(), f.ptr(), 0u);
		for (uint32_t k = 0; k < 3; ++k) control.images()[k] = pictures[k];
		civ3::temp_str().bytes()[0] = 0;
		tooltip.bytes()[0] = 0;
		civ3::bytes_of(civ3::temp_str()).strcpy(::civ3::Bytes(label(tip)));
		civ3::bytes_of(tooltip).strcpy(civ3::bytes_of(civ3::temp_str()));
		button_set_tooltip(control, tooltip.ptr().as<const char>());
		control.unknown_630() = 0;
		control.control().form().window().close();
	};
	button(self.ok_button(), 0, 0x3c0, ok_button_sprites(), self.ok_tip(), labels::continue_label);
	button(self.back_button(), -1, 0x3de, close_button_sprites(), self.back_tip(), labels::back);
	// Its two text buttons on the description box's parts, centred at
	// 0x202: Description and Game Limits (label 0x8c).
	const auto text_button = [&](Button control, int32_t id, int32_t y, uint32_t text) {
		const int32_t w = self.description_box()[0].width(), h = self.description_box()[0].height();
		button_create(control, gaddr<const char>(label(text)), id, 0x202 - w / 2, y, w, h, f.ptr(), 0u);
		for (uint32_t k = 0; k < 3; ++k) control.images()[k] = self.description_box()[k];
		const Surface font_surface = control.control().form().surface();
		const DrawingFont main_font = civ3::ui::font_get(0xe, 0);
		engine::surface_set_font(font_surface, main_font, DrawingFont(0), DrawingFont(0), DrawingFont(0));
		control.control().form().window().refresh();
		control.control().form().window().close();
	};
	text_button(self.description_button(), 1, 0x181, labels::description);
	text_button(self.limits_button(), 2, 0x1a9, 0x8c);
	// The scenario's civilizations made anew.
	if (const gaddr<uint8_t> list = self.free_civs().get()) crt::operator_delete(gaddr<void>(list));
	self.free_civs().set(0);
	self.fixed_players() = 0;
	// A scenario's human leader [guess], where it has leaders: its name
	// and gender where it has its own, its civilization unless any (-2).
	const int32_t leader = civ3::the_scenario().first_human_player();
	if (civ3::the_scenario().leader_count() > 0 && leader > -1) {
		player_setup_make_civ_list(self);
		const auto lead = [&]() -> biq::Leader { return civ3::the_scenario().leaders()[leader]; };
		if (lead().custom_civ_data()) {
			civ3::bytes_of(self.custom_leader().leader_name()).strcpy(civ3::bytes_of(lead().name()));
			self.custom_leader().gender() = lead().gender();
		}
		player_setup_count_civs(self);
		if (lead().difficulty() != -2) self.difficulty() = lead().difficulty();
	}
	if (static_cast<uint32_t>(civ3::the_scenario().game_setup().use_time_limit().get())) self.turn_limit() = civ3::the_scenario().game_setup().turn_limit();
	player_setup_read_rules(self);
	// The chosen civilization's leader, animated, but for random (the
	// count).
	if (self.civilization().get() < civ3::the_scenario().civilization_count()) {
		self.leader_time() = platform::timer::milliseconds();
		const LeaderArt art = self.leader();
		leader_art_load(art, self.civilization().get(), true, ::civ3::player_setup_leader_era());
		leader_art_reset(art);
		leader_art_set_mood(art, ::civ3::player_setup_leader_mood());
	}
	player_setup_fill_lists(self);
	civ3::engine::surface_destruct(surface);
}

int32_t world_setup_run(WorldSetup self, WorldCharacteristics world, uint8_t new_game) {
	world_setup_load_art(self, world, new_game);
	civ3::ui::window_open(self.as<civ3::Window>(), 0);
	for (const Button b : {self.ok_button(), self.back_button()}) b.as<::civ3::Window>().open(0);
	civ3::ui::close_popups(false);
	self.as<Window>().run(0, 0, 0);
	const NewGame settings = the_new_game();
	settings.aridity() = self.aridity();
	settings.barbarian_activity() = self.barbarian_activity() - 1;
	settings.landmass() = self.landmass();
	settings.ocean_coverage() = self.ocean_coverage();
	settings.temperature() = self.temperature();
	settings.age() = self.age();
	settings.world_size() = self.world_size();
	const gaddr<int8_t> text = self.seed().text().get();
	const std::string_view seed_text = Bytes(text).str();
	settings.seed_name().strncpy(seed_text);
	auto seed = static_cast<int32_t>(crt::read_unsigned_decimal(text));
	if (seed == 0) {
		const char* s = seed_text.data();
		bool other = false;
		for (const char* p = s; *p && !other; ++p) other = *p != '0';
		if (other)
			for (const char* p = s; *p; ++p) seed = static_cast<int32_t>(static_cast<uint32_t>(seed) * 33 + static_cast<uint32_t>(int32_t{*p}));
	}
	settings.seed() = seed;
	if (self.world_size() == 5) self.world_size() = static_cast<int32_t>(civ3::crt::rand()) % 5;
	world.world_size() = std::clamp(self.world_size().get(), 0, 4);
	world.ocean_coverage() = std::clamp(self.ocean_coverage().get(), 0, 4);
	world.aridity() = std::clamp(self.aridity().get(), 0, 3);
	world.age() = std::clamp(self.age().get(), 0, 3);
	world.landmass() = std::clamp(self.landmass().get(), 0, 3);
	world.temperature() = std::clamp(self.temperature().get(), 0, 3);
	world.chosen_barbarian_activity() = std::clamp(self.barbarian_activity().get() - 1, -1, 4);
	world_setup_release_art(self);
	return self.result();
}

namespace {

// The sounds of a world size's or the barbarians' choice and of the
// others', and of the screen's acceptance and cancelling.
constexpr uint32_t sound_size = 0x1b, sound_world = 0x1c, sound_accept = 0, sound_cancel = 1;
constexpr int32_t key_return = 0xd, key_escape = 0x1b;

uint32_t spot_at(WorldSetup self, int32_t x, int32_t y) {
	return civ3::engine::surface_get_pixel(self.hit_map(), static_cast<uint32_t>(x), static_cast<uint32_t>(y));
}
void refresh(WorldSetup self) { self.as<::civ3::Window>().refresh(); }
void finish(WorldSetup self, int32_t result, uint32_t sound) {
	self.result() = result;
	civ3::game::play_sound_effect(sound);
	self.as<::civ3::Window>().close();
}

} // namespace

void world_setup_mouse_move(WorldSetup self, int32_t x, int32_t y) {
	const int32_t before = self.hovered();
	const uint32_t spot = spot_at(self, x, y);
	self.hovered() = static_cast<int32_t>(spot);
	if (spot == 0xff) self.hovered() = -1;
	if (self.hovered() == before) return;
	if (self.hovered() != -1 && civ3::engine::feedback_on())
		civ3::engine::feedback_play(::civ3::source_literals::str_mouseoverleft.ptr());
	refresh(self);
}

void world_setup_left_up(WorldSetup self, int32_t x, int32_t y) {
	using S = WorldSetup;
	const auto sound = [&](uint32_t s) { civ3::game::play_sound_effect(s); };
	const int32_t spot = static_cast<int32_t>(spot_at(self, x, y));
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
	refresh(self);
}

uint32_t world_setup_key(WorldSetup self, int32_t, int32_t key) {
	if (key == key_return) finish(self, 0, sound_accept);
	else if (key == key_escape) finish(self, -1, sound_cancel);
	return 1;
}

void world_setup_command(WorldSetup self, int32_t id) {
	if (id == -1) finish(self, -1, sound_cancel);
	else if (id == 0) finish(self, 0, sound_accept);
}

void title_load_art() {
	// The pictures' surface and the combo boxes' three sprites, where the
	// original's frame has them; the calls go below it.
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<gaddr<Sprite>[3]> parts_storage{};
	const auto parts = civ3::local_view<gaddr<Sprite>[3]>(parts_storage);
	civ3::engine::surface_construct(surface);
	popup_background_hook() = code_of<&popup_paint_background>();
	// A picture's path, where the scenario resolves it to another than the
	// one kept at `loaded` (kept there anew), else none.
	const auto changed = [&](gaddr<const char> name, Text<0x104> loaded) -> gaddr<char> {
		const gaddr<char> path =
		    paths::scenario_resolve(civ3::the_scenario(), gaddr<const char>(name), true);
		if (crt::same_ignoring_case(path, loaded.ptr())) return nullptr;
		civ3::bytes_of(loaded).strcpy(::civ3::Bytes(path));
		return path;
	};
	const auto read = [&](Surface into, gaddr<const char> path) {
		return civ3::engine::pcx_read(into, path, civ3::Palette::none(), 0, 0x100, 2);
	};
	const auto cut = [&](Sprite sprite, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t flag) {
		civ3::engine::sprite_from_surface(sprite, surface, x, y, w, h, 1, flag);
	};
	const auto jgl_size = [&](bool width) {
		const engine::WindowSurface jgl = surface.jgl_surface()->as<engine::WindowSurface>();
		const engine::WindowSurface target = jgl;
		return jgl ? static_cast<int32_t>(width ? target.width() : target.height()) : 0;
	};
	const auto release = [&] { civ3::engine::surface_release(surface); };
	const auto done = [&] { civ3::engine::surface_destruct(surface); };
	// The popups' and menus' background, a surface of its own that the
	// popups take (a failed read ends it all).
	if (const gaddr<char> path = changed(::source_literals::str_popup_background.ptr(), loaded_popup_background())) {
		if (read(popup_background_surface(), path)) return done();
		popup_13dc()[0].set(popup_background_surface());
	}
	// The title's background, whole.
	if (const gaddr<char> path = changed(::source_literals::str_title_background.ptr(), loaded_title_background())) {
		read(surface, path);
		const int32_t h = jgl_size(false), w = jgl_size(true);
		cut(::civ3::title_background_sprite(), 0, 0, w, h, 0);
		release();
	}
	// Its three buttons, side by side, and their alpha.
	if (const gaddr<char> path = changed(::source_literals::str_title_buttons.ptr(), loaded_title_buttons())) {
		read(surface, path);
		for (int32_t k = 0; k < 3; ++k)
			cut(::civ3::title_button_sprites()[k], jgl_size(true) / 3 * k, 0, 0x27, 0x27, 0);
		release();
	}
	if (const gaddr<char> path = changed(::source_literals::str_title_alpha.ptr(), loaded_title_alpha())) {
		read(surface, path);
		cut(title_alpha_sprite(), 0, 0, 0x26, 0x26, 0);
		release();
	}
	// The popups' and the buttons' first row of art, the states' fills, from
	// the control styles.
	for (const auto art : {popup_button_art()[0], initial_button_art()}) {
		art[1].set(control_styles()[1].ptr());
		art[2].set(control_styles()[2].ptr());
		art[0].set(control_styles()[0].ptr());
	}
	for (const uint32_t index : {4u, 0u, 3u}) control_metrics()[index] = 0x23;
	unknown_0074cedc() = 0x23;
	for (const uint32_t index : {6u, 5u, 2u, 1u}) control_metrics()[index] = 0xa;
	// The OK and close buttons' three states each, which the popups' table
	// of their images takes.
	if (const gaddr<char> path = changed(::source_literals::str_ok_close_states.ptr(), loaded_ok_close_states())) {
		if (!read(surface, path)) {
			for (int32_t k = 0, x = 1; x < 0x6d; x += 0x24, ++k) {
				cut(ok_button_sprites()[k], x, 1, 0x14, 0x14, 1);
				cut(close_button_sprites()[k], x + 0x14, 1, 0x10, 0x14, 1);
			}
			for (uint32_t k = 0; k < 3; ++k) {
				popup_button_images()[0][k].set(ok_button_sprites()[k]);
				popup_button_images()[1][k].set(close_button_sprites()[k]);
			}
		}
		release();
	}
	// The check boxes' three states.
	if (const gaddr<char> path = changed(::source_literals::str_check_boxes.ptr(), loaded_check_boxes())) {
		read(surface, path);
		for (int32_t k = 0, x = 1; k < 3; ++k, x += 0x10) cut(check_box_sprites()[k], x, 1, 0x10, 0x10, 1);
		for (uint32_t k = 0; k < 3; ++k)
			check_box_images()[k].set(check_box_sprites()[k]);
		release();
	}
	popup_load_art();
	// The combo boxes' top bar and buttons, three sprites each made on the
	// heap (a sprite's constructor is sprite_construct's) and handed
	// over (a failed read ends it all).
	const auto combo = [&](gaddr<const char> name, Text<0x104> loaded, auto at, auto take) {
		const gaddr<char> path = changed(name, loaded);
		if (!path) return true;
		if (read(surface, path)) return false;
		const int32_t h = jgl_size(false);
		for (uint32_t k = 0; k < 3; ++k) {
			const Sprite sprite = Sprite(crt::operator_new(Sprite::size).as<Sprite>());
			if (sprite) civ3::engine::sprite_construct(sprite);
			parts[k].set(sprite);
			const auto [x, y, w, sh] = at(k, h);
			cut(sprite, x, y, w, sh, 1);
		}
		take(parts.ptr());
		release();
		return true;
	};
	if (!combo(::source_literals::str_combo_topbar.ptr(), loaded_combo_topbar(),
	           [](uint32_t k, int32_t h) { return std::array{1 + 0x55 * static_cast<int32_t>(k), 0, 0x54, h}; },
	           [&](gaddr<gaddr<Sprite>> sprites) { combo_set_topbar(sprites); }))
		return done();
	combo(::source_literals::str_combo_buttons.ptr(), loaded_combo_buttons(),
	      [](uint32_t k, int32_t) { return std::array{1 + 0x14 * static_cast<int32_t>(k), 1, 0x13, 0x14}; },
	      [&](gaddr<gaddr<Sprite>> sprites) { combo_set_buttons(sprites); });
	done();
}

bool main_menu_new_game(int32_t mode) {
	// The world setup screen, where the original's frame has it; the calls
	// go below it.
	civ3::storage_t<WorldSetup> screen_storage{};
	const WorldSetup screen = civ3::local_view<WorldSetup>(screen_storage);
	const bool interactive =
	    mode == 1 || mode == 0 || (mode == 3 && civ3::the_scenario().sections_loaded()[1].get() == 0);
	const WorldCharacteristics world = civ3::the_map().world();
	const NewGame settings = the_new_game();
	for (;;) {
		if (interactive) {
			world_setup_construct(screen);
			const int32_t result = world_setup_run(screen, world, uint8_t{mode == 0});
			world_setup_destruct(screen);
			if (result == -1) return true;
		} else {
			world.aridity() = std::clamp(settings.aridity().get(), 0, 3);
			world.chosen_barbarian_activity() = std::clamp(settings.barbarian_activity().get(), -1, 4);
			world.landmass() = std::clamp(settings.landmass().get(), 0, 3);
			world.ocean_coverage() = std::clamp(settings.ocean_coverage().get(), 0, 4);
			world.temperature() = std::clamp(settings.temperature().get(), 0, 3);
			world.age() = std::clamp(settings.age().get(), 0, 3);
			world.world_size() = settings.world_size() == 5
			                         ? std::clamp(static_cast<int32_t>(civ3::crt::rand()) % 5, 0, 4)
			                         : std::clamp(settings.world_size().get(), 0, 4);
		}
		if (!game::set_up(mode)) return false;
		if (!interactive) return true;
	}
}

bool campaign_chosen(CampaignScreen self) {
	const gaddr<CrtFile> file = crt::fopen(self.next_path().ptr().as<const char>(), ::civ3::source_literals::str_rb.ptr().as<const char>());
	if (!file) return false;
	crt::fclose(file);
	return true;
}

int32_t format_version_line() {
	char* const line = civ3::host_buffer(::civ3::version_line().ptr());
	constexpr size_t cap = 0x100;
	line[0] = '\0';
	size_t len = 0;
	const auto append = [&](std::string_view text) {
		if (len >= cap - 1 || text.empty()) return;
		const size_t n = std::min(text.size(), cap - 1 - len);
		std::memcpy(line + len, text.data(), n);
		len += n;
		line[len] = '\0';
	};
	append(civ3::bytes_of(::civ3::version_text()).str());
	if (::civ3::version_remark().bytes()[0].get()) {
		append(civ3::Bytes(::civ3::source_literals::str_dash.ptr()).str());
		append(civ3::bytes_of(::civ3::version_remark()).str());
	}
	const std::string_view suffix = platform::version::title_suffix();
	if (!suffix.empty()) {
		while (len > 0 && line[len - 1] == ' ') line[--len] = '\0';
		append(suffix);
	}
	return static_cast<int32_t>(len);
}

int32_t game_start(uint8_t quick) {
	civ3::storage_t<int32_t[5]> result_storage{};
	civ3::storage_t<int32_t[5]> result_value{};
	civ3::storage_t<int32_t[5]> result_value_2{};
	uint8_t game_name_storage[0x104]{};
	uint8_t player_name_storage[0x104]{};
	uint8_t fallback_storage[0x104]{};
	// The text reader, the popup of the choice of the default rules, the
	// scenarios' choices and a hotseat game's names, where the original's
	// frame has them; the calls go below it.
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	civ3::storage_t<GamePopup> rules_popup_storage{};
	const GamePopup rules_popup = civ3::local_view<GamePopup>(rules_popup_storage);
	const uint32_t none = ~0u;
	const auto prefs_int = [&](gaddr<const char> key, int32_t fallback) {
		return civ3::prefs::read_int(key, fallback, 0);
	};
	const auto label = [&](uint32_t offset) {
		return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[(offset) / 4].get());
	};
	// The music's and the effects' volumes, each its setting's share of
	// the main one's (of 127).
	const auto volumes = [&] {
		const double main = static_cast<double>(prefs_int(::source_literals::str_main_volume.ptr(), 0x7f)) * (1.0 / 127.0);
		const int32_t music = prefs_int(::source_literals::str_music_volume.ptr(), 0x7f);
		civ3::engine::sound_mixer_set_volume(civ3::the_sound_wave_manager(), 0, static_cast<uint32_t>(civ3::ftol(static_cast<double>(music) * main)));
		const int32_t effects = prefs_int(::source_literals::str_sfx_volume.ptr(), 0x7f);
		civ3::engine::sound_mixer_set_volume(civ3::the_sound_wave_manager(), 1, static_cast<uint32_t>(civ3::ftol(static_cast<double>(effects) * main)));
	};
	const auto playing = [&](SoundProxy sound) {
		return civ3::engine::sound_is_playing(sound) != 0;
	};
	const auto fade = [&](SoundProxy sound, uint32_t ms) {
		civ3::engine::sound_fade_out(sound, ms);
	};
	const auto end = [&](int32_t result) {
		reader.vtable() = CIV3_VTABLE(text_reader_vtable);
		civ3::engine::text_reader_base_destruct(reader);
		return result;
	};
	civ3::engine::text_reader_construct(reader);
	const bool grand = prefs_int(::source_literals::str_grand_choice.ptr(), 0) == 0xd5b;
	const Popup form = Popup(civ3::ui::get_popup_form());
	const Form screen = civ3::the_main_screen().as<Form>();
	civ3::engine::form_clear(screen, 0x80000000);
	civ3::prefs::read_setup(0);
	volumes();
	civ3::replay::clear(civ3::the_replay());
	unknown_0074cf90() = unknown_0074cf90().get() & ~4u;
	civ3::ui::ui_styles_init();
	// The version ("%d.%02d%c") and the remark of Text\version.txt.
	civ3::crt::format(::civ3::version_text().ptr(), ::source_literals::str_version_number.ptr(), ::civ3::source_literals::version_major.get(), ::civ3::source_literals::version_minor.get(), int32_t{static_cast<int8_t>(::civ3::source_literals::version_letter.get())});
	const gaddr<char> version_file =
	    paths::scenario_resolve(civ3::the_scenario(), ::civ3::source_literals::str_version_txt.ptr().as<const char>(), true);
	if (!static_cast<uint32_t>(civ3::engine::text_open(version_file, ::source_literals::str_remark.ptr())) && civ3::engine::text_read_line())
		platform::cp1252::copy_bounded(civ3::host_buffer(::civ3::version_remark().ptr()), civ3::host_text(civ3::engine::text_read_field()), 0x100);
	civ3::scenario::set_up(civ3::the_scenario());
	civ3::engine::labels_load();
	const NewGame settings = the_new_game();
	const Surface surface = screen.surface();
	const SoundProxy music = menu_music(), credits_track = credits_music();
	for (;;) {
		civ3::the_main_screen().loading() = 0;
		civ3::ui::close_popups(false);
		civ3::prefs::read_setup(0);
		if (!settings.top_menu() && !settings.seed()) settings.top_menu() = 1;
		// The title: its background, the version and remark at the
		// bottom left, and the copyright's four lines under the middle.
		const Sprite title = ::civ3::title_background_sprite();
		const auto screen_w = [&] { return civ3::the_scenario().screen_width().get(); };
		const auto screen_h = [&] { return civ3::the_scenario().screen_height().get(); };
		the_game().is_offline_mp() = 0;
		the_game().is_pbem() = 0;
		civ3::engine::sprite_draw(title, surface, static_cast<uint32_t>((screen_w() - title.width()) / 2), static_cast<uint32_t>((screen_h() - title.height()) / 2), civ3::Palette(0));
		// White and black, RGB555's: the original asks jgl's IsRGB565 (slot
		// 0xb4) for each, which answers 0 (jgl/include/jgl/surface.h,
		// SurfaceFormat).
		const auto style = [&](uint32_t colour) { civ3::engine::surface_set_style0(surface, colour, none, 2, 2); };
		style(0x80007fff);
		{
			const int32_t version_len = format_version_line();
			const int32_t y = screen_h() - 0xd;
			const DrawingFont font = civ3::engine::font_table_get(font_table(), 0xc, 0);
			civ3::engine::surface_draw_text_at(surface, font, ::civ3::version_line().ptr(), 1, static_cast<uint32_t>(y), version_len);
		}
		style(0x80007fff);
		{
			const int32_t x = (screen_w() - title.width()) / 2;
			int32_t y = (screen_h() - title.height()) / 2 + 0x2c3;
			for (const uint32_t line : {labels::copyright_1, labels::copyright_2, labels::copyright_3, labels::copyright_4}) {
				const DrawingFont font = civ3::engine::font_table_get(font_table(), 0xa, 0);
				y = static_cast<int32_t>(
				    civ3::engine::surface_draw_text_lines(surface, font, label(line), x, y, 0x400));
			}
		}
		style(0x80000000);
		civ3::engine::window_blit(screen);
		// The choice: a quick start where asked (2), a game being joined
		// [guess] (8), else the menu's.
		int32_t choice;
		if (quick) {
			choice = 2;
			keys_off() = 0;
		} else if (::civ3::mp_join_pending().get()) {
			choice = 8;
			keys_off() = 0;
		} else {
			::civ3::main_menu_choice() = none;
			::civ3::main_menu_shown() = 1;
			keys_off() = 0;
			if (settings.preferences() & 8) {
				if (playing(credits_track)) fade(credits_track, 0x7d0);
				civ3::game::main_menu_music();
				civ3::engine::sound_play(music);
			}
			civ3::ui::main_menu_choose();
			choice = static_cast<int32_t>(::civ3::main_menu_choice().get());
			::civ3::main_menu_shown() = 0;
			if (choice < 0 || choice == 10) return end(1);
		}
		settings.top_menu() = choice;
		civ3::prefs::write_setup();
		domestic_advisor_reset_for_game(domestic_advisor_state());
		trade_advisor_reset_for_game(the_trade_advisor());
		military_advisor_reset_for_game(military_advisor_state());
		foreign_advisor_reset_for_game(foreign_advisor_state());
		culture_advisor_reset_for_game(culture_advisor_state());
		tutorial::set_on(the_tutorial(), false);
		const auto load_default = [&](bool with_third) { return scenario::load_default(civ3::the_scenario(), with_third) != 0; };
		const auto new_game = [&](int32_t mode) { return main_menu_new_game(mode); };
		// A scenario's choices (five words of -1) and its load.
		const auto load_scenario = [&](Array<Field<int32_t>, 5> choices, gaddr<char> path, uint32_t flag) {
			for (uint32_t k = 0; k < choices.count; ++k) choices[k] = -1;
			return static_cast<uint32_t>(civ3::scenario::load(civ3::the_scenario(), path, nullptr, choices.ptr().as<const uint32_t>(), flag)) != 0;
		};
		const auto mp_end = [&] { civ3::net::host_end(); };
		const auto clear_player_records = [&] { net::player_records_clear(net::the_mp_session()); };
		const auto leave = [&] { platform::sync::destroy(civ3::Bytes(mp_lock().ptr()).host()); };
		// One of the network's messages (kicked, cancelled, full, a bad
		// version) in the game's popup.
		const auto message = [&](int32_t r) {
			const gaddr<const char> texts[] = {::source_literals::str_mp_got_kicked.ptr(), ::source_literals::str_mp_game_cancelled.ptr(), ::source_literals::str_mp_game_full.ptr(),
			                          ::source_literals::str_mp_bad_version.ptr()};
			form.set_script_text(civ3::script_path().ptr(), texts[r - 2], -1, 0, 0u, 0u);
			civ3::ui::popup_show(form, 0, 0);
		};
		// Whether the menu shows again (the choice came back to it), or ends
		// with the game it started.
		bool again = false;
		switch (choice) {
		case 0: again = load_default(true) || new_game(0); break;
		case 1:
			if (grand) {
				construct_game_popup(rules_popup);
				rules_popup.as<Popup>().set_script_text(civ3::script_path().ptr(), ::source_literals::str_choose_default.ptr(), -1, 0, 0, 0);
				const uint32_t r = static_cast<uint32_t>(civ3::ui::popup_show(rules_popup.as<civ3::Popup>(), 0, 0));
				scenario_rules_choice()[0] = r ? 2 : 1;
				destroy_game_popup(rules_popup);
			}
			again = load_default(true) || new_game(1);
			break;
		case 2: {
			settings.seed() = 0;
			const uint8_t rules = civ3::the_scenario().rules_kind().get();
			const bool same = scenario_rules_choice()[2].get() && rules &&
			                  scenario_rules_choice()[1].get() == rules;
			civ3::ui::message_log_begin_progress(civ3::the_main_gui(), same ? 0x23u : 0x16u, 1, DrawingFont(0));
			again = load_default(false) || new_game(2);
			if (civ3::the_main_screen().cursor_busy_flag().get() || civ3::engine::window_shown(civ3::cast<civ3::Window>(civ3::the_main_screen().cursor_object()))) {
				platform::input::set_cursor(civ3::the_main_screen().cursor_handle().get());
				civ3::the_main_screen().cursor_busy_flag() = 0;
			}
			civ3::engine::form_reset(civ3::cast<civ3::Form>(civ3::the_main_screen().cursor_object()));
			break;
		}
		case 3:
			again = static_cast<uint32_t>(civ3::save::load_game_dialog(nullptr)) != 0;
			if (!again) {
				if (start_pending().get()) {
					civ3::ui::input_resume();
					the_game().flags() = settings.rules();
				}
			} else if (!playing(music)) {
				volumes();
				civ3::engine::sound_play(music);
			}
			break;
		case 4: again = load_scenario(civ3::local_view<int32_t[5]>(result_storage), 0, 0) || new_game(3); break;
		case 5: again = load_scenario(civ3::local_view<int32_t[5]>(result_value), 0, 1) || new_game(3); break;
		case 6:
			if (load_default(false) || static_cast<uint32_t>(civ3::hall_of_fame::screen_show(the_campaign_screen(), 1)) != 1 ||
			    !campaign_chosen(the_campaign_screen())) {
				again = true;
					break;
			}
			again = load_scenario(civ3::local_view<int32_t[5]>(result_value_2), the_campaign_screen().next_path().ptr(), 0) || new_game(3);
			break;
		case 7:
			::civ3::main_menu_shown() = 1;
			civ3::ui::main_screen_preferences(screen.as<civ3::MainScreen>());
			::civ3::main_menu_shown() = 0;
			again = true;
			break;
		case 8: {
			// A network game.
			::civ3::mp_hotseat_chosen() = 0;
			::civ3::mp_email_chosen() = 0;
			mp_setup::the_mp_setup().game_rules() = 0;
			if (!sound_opened().get() && prefs_int(::civ3::source_literals::str_no_sound.ptr(), 0)) {
				const uint32_t device = engine::window_graphics()->window_handle();
				civ3::engine::sound_open_device(device, 2);
				game::sound_set_up(game::sound_system().ptr().as<uint16_t>());
				sound_opened() = 1;
			}
			unknown_00b64a00() = 0;
			net::game_type_reset(mp_setup::the_mp_setup(), true);
			mp_session_reset(the_mp_session());
			clear_player_records();
			net::reset_players(the_mp_players());
			net::reset(civ3::the_mp_object());
			load_default(false);
			the_map().civ_count() = mp_setup::slots;
			mp_setup::clear_slots();
			mp_lock_held() = 1;
			platform::sync::initialize(civ3::Bytes(mp_lock().ptr()).host());
			if (!::civ3::mp_join_pending().get()) {
				// The game's type: on the Internet or a LAN (Location 1, 0),
				// hotseat (3) or by e-mail (4).
				form.set_script_text(civ3::script_path().ptr(), ::source_literals::str_mp_choose_gametype.ptr(), -1, 0, 0x40u, 0u);
				const auto r = civ3::ui::popup_show(form, 0, 0);
				if (r < 0 || r > 3) {
					if (civ3::net::net_globals::quit_game().get()) return end(static_cast<int32_t>(civ3::net::net_globals::quit_game().get()));
					continue;
				}
				const int32_t location = r == 0 ? 1 : r == 1 ? 0 : -1;
				if (r == 2) {
					::civ3::mp_hotseat_chosen() = 1;
					mp_setup::the_mp_setup().game_type() = mp_setup::hotseat;
				} else if (r == 3) {
					::civ3::mp_email_chosen() = 1;
					mp_setup::the_mp_setup().game_type() = mp_setup::email;
				}
				if (location != -1) civ3::prefs::write_int(::civ3::source_literals::str_location.ptr(), static_cast<uint32_t>(location), 0);
			}
			civ3::net::host_begin(::source_literals::mp_guid.ptr().as<const uint8_t>(), 0u);
			bool bl = true;
			if (::civ3::mp_join_pending().get()) {
				// A game being joined [guess]: its address, and the player's
				// names or the session's.
				civ3::bytes_of(::civ3::mp_session_address()).strcpy(civ3::bytes_of(mp_join_address()));
				if (::civ3::mp_join_direct().get()) {
					clear_player_records();
					civ3::net::host_session(::civ3::mp_join_name().ptr().as<const char>(), mp_join_address().ptr().as<const char>());
					mp_setup::the_mp_setup().game_type() = mp_join_type().get();
				} else {
					civ3::bytes_of(mp_session_name()).strcpy(civ3::bytes_of(::civ3::mp_join_name()));
					mp_session_name_flag() = 0;
					::civ3::mp_session_joining() = 1;
				}
				const auto r = mp_session_run(the_mp_session());
				if (r == 0) {
					mp_end();
					clear_player_records();
				} else if (r == 1) {
					bl = false;
					mp_setup_screen(0, prefs_int(::source_literals::str_mp_quick.ptr(), 0));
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
				if (!::civ3::mp_email_chosen().get() && !::civ3::mp_hotseat_chosen().get()) {
					lobby = civ3::ui::mp_lobby_run(::civ3::the_mp_lobby());
				} else {
					const gaddr<char> game_name = civ3::local_view<uint8_t[0x104]>(game_name_storage).ptr().as<char>(), player_name = civ3::local_view<uint8_t[0x104]>(player_name_storage).ptr().as<char>(), fallback = civ3::local_view<uint8_t[0x104]>(fallback_storage).ptr().as<char>();
					Bytes(game_name).at<uint8_t>(0).set(0);
					Bytes(player_name).at<uint8_t>(0).set(0);
					Bytes(fallback).at<uint8_t>(0).set(0);
					::civ3::Bytes(fallback).strcpy(::civ3::Bytes(label(0x5c)));
					civ3::prefs::read_string(::civ3::source_literals::str_net_name.ptr(), fallback, 0);
					Bytes(player_name).strcpy(Bytes(civ3::prefs::value()));
					::civ3::Bytes(game_name).strcpy(::civ3::Bytes(player_name));
					civ3::temp_str().bytes()[0] = 0;
					civ3::bytes_of(civ3::temp_str()).strcpy(::civ3::Bytes(label(0x94)));
					::civ3::Bytes(game_name + static_cast<uint32_t>(::civ3::Bytes(game_name).str().size())).strcpy(civ3::bytes_of(civ3::temp_str()));
					civ3::bytes_of(::civ3::mp_session_address()).strcpy(::civ3::Bytes(game_name));
					clear_player_records();
					civ3::net::host_session(player_name, game_name);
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
				::civ3::mp_session_joining() = 0;
				const auto r = mp_session_run(the_mp_session());
				bl = r == 1;
				if (r >= 2 && r <= 5) message(r);
				break;
			}
			mp_setup::clear_slots();
			if (the_game().is_offline_mp()) {
				if (bl) {
					bl = false;
					mp_end();
					leave();
					again = false;
					break;
				}
			} else if (bl) {
				mp_setup_screen(0, prefs_int(::source_literals::str_mp_quick.ptr(), 0));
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
				civ3::engine::sound_play(credits_track);
			}
			civ3::ui::credits_run(credits());
			if (playing(credits_track)) fade(credits_track, 0x7d0);
			again = true;
			break;
		default: break;
		}
		if (!again) {
			if (!civ3::net::net_globals::quit_game().get() && (settings.preferences() & 8)) fade(music, 0x1388);
			return end(static_cast<int32_t>(civ3::net::net_globals::quit_game().get()));
		}
		if (civ3::net::net_globals::quit_game().get()) return end(static_cast<int32_t>(civ3::net::net_globals::quit_game().get()));
	}
}

} // namespace civ3::ui

