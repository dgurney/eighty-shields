// The production popups and wonders (#331): the confirmation of a switch of
// production, another player's wonder begun, as the travelers report it on
// the main screen, and a player's golden age once its great wonders cover
// every trait of its civilization.
//
// The original reads the players' fields at their players_ globals, indexed
// by the player, as the tester keeps them.

#include "civ3/image_strings.h"
#include "civ3/engine/snippets.h"
#include "civ3/ui/native/choice_grid.h"
#include "civ3/net/screen_views.h"
#include "civ3/ui/wonder_splash.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/game/native/city.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/game/audio.h"
#include "civ3/ui/native/error_message.h"
#include "civ3/ui/native/picker.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/engine/files.h"
#include "civ3/source_literals.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/unit.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/aerial_view.h"
#include "civ3/ui/controls.h"
#include "civ3/guest/override.h"
#include "platform/timer.h"
#include "platform/cp1252.h"
#include "civ3/net/poll.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/city.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/ui/city_citizens.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/popup.h"

namespace {
namespace source_literals {

CIV3_STRING(str_confirmswitch, "CONFIRMSWITCH");
CIV3_STRING(str_improvement_complete, "IMPROVEMENT_COMPLETE");
CIV3_STRING(str_summary_travelers_report, "SUMMARY_TRAVELERS_REPORT");
CIV3_STRING(str_verbose_travelers_report, "VERBOSE_TRAVELERS_REPORT");
CIV3_STRING(str_won_splash, "WON_SPLASH_");
CIV3_STRING(str_wonder_background, "art\\wonder splash\\wonderBackground.pcx");
CIV3_STRING(str_wonders_eye, "art\\interface\\wondersEye.pcx");
CIV3_STRING(str_wondersplash, "WONDERSPLASH");

} // namespace source_literals
} // namespace

namespace {

constexpr uint32_t none = 0xFFFFFFFFu;
// The game's preference of the travelers' reports (Game::preferences [likely]).
constexpr uint32_t travelers_reports = 0x4000000;
// The main screen's popup, at 0x1668c, whose text slot the report uses, and
// its message log, at 0x5450 (globals::main_gui).

// The culture advisor's index among the advisors [likely].
constexpr uint32_t foreign_advisor = 3, culture_advisor = 4;
// The civilization's traits (its vtable's slot 0 asks of each) and the
// great wonders' characteristic each needs.
constexpr uint32_t trait_count = 8;
constexpr uint32_t trait_wonder_kind[trait_count] = {2, 0x40, 0x80, 0x20, 0x100, 0x200, 0x400, 0x800};

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }
civ3::biq::Building building(int32_t b) {
	return civ3::the_scenario().buildings()[u32(b)];
}

} // namespace

// The summary's callback of a travelers' report: the culture advisor opened
// unless the summary was closed [likely].
void civ3::game::summary_open_culture_advisor(int32_t closed) {
	if (!closed) civ3::ui::advisors_open(civ3::the_advisors(), static_cast<int32_t>(culture_advisor));
}

// The same of a civilization destroyed (main_screen_civ_destroyed's): the
// foreign advisor.
void civ3::game::summary_open_foreign_advisor(int32_t closed) {
	if (!closed) civ3::ui::advisors_open(civ3::the_advisors(), static_cast<int32_t>(foreign_advisor));
}

namespace civ3::cities {

// Whether the city switches its production to (type, id): not to what it
// builds, nor to what it cannot build; for another than the screen's
// player, or with no more shields toward its order than the new one costs,
// yes; else as the screen's player answers the popup of the shields it
// loses (CONFIRMSWITCH), a game popup on the frame (the unit's with its
// destructor inlined).
bool confirm_production_switch(City city, int32_t type, int32_t id) {
	civ3::storage_t<GamePopup> game_popup_storage{};
	civ3::storage_t<GamePopup> game_popup_value{};

	civ3::storage_t<int32_t> first_id_storage{};
	civ3::storage_t<int32_t> first_type_storage{};
	const auto first_type = civ3::local_view<int32_t>(first_type_storage), first_id = civ3::local_view<int32_t>(first_id_storage);
	civ3::storage_t<int32_t> unit_id_at_storage{};
	civ3::storage_t<int32_t> unit_type_at_storage{};
	const auto unit_type_at = civ3::local_view<int32_t>(unit_type_at_storage), unit_id_at = civ3::local_view<int32_t>(unit_id_at_storage);
	if (type == city.order().type() && id == city.order().id()) return false;
	if (int32_t{city.owner()} != civ3::the_main_screen().screen_player()) return true;
	const Player owner = player(city.owner());
	const auto toward = [&](Local<int32_t> t, Local<int32_t> i) {
		const int32_t shields = city.shields();
		get_order(city, t.ptr(), i.ptr());
		const int32_t extra = t == City::improvement ? city.extra_shields().get() : 0;
		const int32_t sum = static_cast<int32_t>(u32(extra) + u32(shields));
		return sum < 0 ? 0 : sum;
	};
	const auto ask = [&](GamePopup popup, gaddr<char> name, Local<int32_t> t, Local<int32_t> i, auto cost, auto destroy) {
		ui::construct_game_popup(popup);
		civ3::engine::text_param_string(0, name, static_cast<int32_t>(none), static_cast<int32_t>(none));
		const int32_t lost = static_cast<int32_t>(u32(toward(t, i)) - u32(cost()));
		civ3::engine::text_param_int(0, lost);
		popup.popup().set_script_text(civ3::script_path().ptr().as<const char>(), ::source_literals::str_confirmswitch.ptr(), -1, 0, 0, 0);
		const bool yes = static_cast<uint32_t>(civ3::ui::popup_show(popup.popup(), 0, 0)) == 0;
		destroy(popup);
		return yes;
	};
	if (type == City::unit) {
		if (!can_build_unit(city, id, true, 1, false)) return false;
		const auto cost = [&] { return civ3::players::unit_cost(owner, id, false); };
		if (toward(first_type, first_id) <= cost()) return true;
		const gaddr<char> name = civ3::the_scenario().unit_types()[u32(id)].name().ptr();
		return ask(civ3::local_view<GamePopup>(game_popup_storage), name, unit_type_at, unit_id_at, cost,
		           [&](GamePopup p) { ui::destruct_game_popup<ui::GamePopupInlines{}>(p); });
	}
	if (type == City::improvement) {
		if (!can_build_improvement(city, id, 1u)) return false;
		const auto cost = [&] { return civ3::players::improvement_cost(owner, id, false); };
		if (toward(first_type, first_id) <= cost()) return true;
		return ask(civ3::local_view<GamePopup>(game_popup_value), ::building(id).name().ptr(), first_type, first_id, cost,
		           [&](GamePopup p) { ui::destroy_game_popup(p); });
	}
	return false;
}

// The popup of the city's (type, id) done (IMPROVEMENT_COMPLETE, with the
// owner's leader's title, the city's name and a link to what it built) and
// its picture, a unit's icon or an improvement's small one, over the map
// centred on the city; its picker of the city's next production
// (city_production_picker), which the city takes as the person leaves it.
// Closed by OK, the map zooms to the city. The game popup and the picker
// are at their places in the original's frame.
void show_production_done(City city, int32_t type, int32_t id) {
	constexpr int32_t unit_link = 9;

	civ3::storage_t<Picker> picker_storage{};
	const Picker picker = civ3::local_view<Picker>(picker_storage);
	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	civ3::ui::picker_construct(picker);
	picker.vtable() = CIV3_VTABLE(picker_vtable);
	ui::construct_game_popup(popup);
	ui::picker_set_parent(picker, the_main_screen().ptr().as<Window>());
	ui::city_production_picker(city, picker);
	const uint8_t own = city.owner();
	const int32_t government = civ3::player(own).government();
	const int32_t gender = civ3::players::leader_gender(player(own));
	const gaddr<char> title = civ3::biq::government::leader_title(civ3::biq::government::leader_title_receiver().ptr(), government, static_cast<int32_t>(gender));
	civ3::engine::text_param_string(0, title, static_cast<int32_t>(none), static_cast<int32_t>(none));
	civ3::engine::text_param_string(1, city.name().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
	const Civilopedia pedia = civ3::net::screens::civilopedia();
	const auto link = [&](int32_t t, int32_t k) { return ui::civilopedia_link(pedia, t, k); };
	const auto improvement_link = [&](int32_t b) { return link(b, s32(civ3::biq::building::civilopedia_kind(u32(b)))); };
	const gaddr<char> unit_name = type == City::unit ? civ3::the_scenario().unit_types()[u32(id)].name().ptr() : 0;
	if (type == City::improvement) {
		const gaddr<char> name = ::building(id).name().ptr();
		civ3::engine::text_param_link(0, name, improvement_link(id));
	} else if (type == City::unit) {
		civ3::engine::text_param_link(0, unit_name, link(id, unit_link));
	}
	const int32_t next_type = city.order().type(), next = city.order().id();
	if (next_type == City::improvement) civ3::engine::text_param_list(0, picker.ptr(), improvement_link(next));
	else if (next_type == City::unit) civ3::engine::text_param_list(0, picker.ptr(), link(next, unit_link));
	civ3::ui::scroll_bar_defaults_large();
	popup.popup().set_script_text(civ3::script_path().ptr().as<const char>(), ::source_literals::str_improvement_complete.ptr(), -1, 0, 0, 0);
	const auto picture = [&](Sprite icon) {
		const ChoiceGrid grid = popup.popup().picture_grid();
		popup.popup().unknown_13d8() = grid.pictures().count() == 0 ? icon.ptr() : nullptr;
		ui::popup_picture_set(grid, icon.ptr(), gaddr<const char>(nullptr), 0);
	};
	if (type == City::improvement) {
		const ImprovementArt art = the_improvement_art()[u32(id)];
		picture(ui::improvement_art_load_icon(art, int32_t{own}, false));
	} else if (type == City::unit) {
		const uint32_t index = static_cast<uint32_t>(civ3::units::icon_index(id, static_cast<int32_t>(own), 0));
		picture(the_unit_icons()[index]);
	}
	civ3::ui::main_screen_show_tile(civ3::the_main_screen(), int32_t{city.x()}, int32_t{city.y()});
	const uint32_t shown = static_cast<uint32_t>(civ3::ui::popup_show(popup.popup(), 0, 0));
	const int32_t chosen = picker.chosen();
	const int32_t record = ui::civilopedia_link_record(pedia, chosen);
	const int32_t kind = ui::civilopedia_link_kind(pedia, chosen);
	set_production(city, kind == unit_link ? int32_t{City::unit} : int32_t{City::improvement}, record, 1u);
	if (shown == 0) civ3::zoom_to_city() = 1;
	// The first text parameter's list, the picker, dropped.
	snippet_state::lists()[0].picker().set(0);
	ui::destruct_game_popup<ui::GamePopupInlines{.choices = ui::Inline::once, .texts = ui::Inline::once, .name_list = ui::Inline::once}>(popup);
	civ3::ui::picker_destruct(picker);
}

} // namespace civ3::cities

namespace civ3::ui {

// Another `player` in contact with the screen's player begun wonder
// `building` (its absolute value): the travelers' report shown and summed up,
// where the game reports them and the screen's player's turn does not wait.
void main_screen_wonder_started(MainScreen self, int32_t player, int32_t building) {
	const int32_t b = building < 0 ? static_cast<int32_t>(0u - u32(building)) : building;
	if (!(the_game().preferences() & travelers_reports)) return;
	const int32_t screen = self.screen_player();
	if (player == screen || self.turn_waiting()) return;
	if (!(civ3::player(screen).contact()[u32(player)] & 1)) return;
	const gaddr<char> noun = civ3::players::civ_noun(civ3::player(u32(player)));
	civ3::engine::text_param_string(0, noun, static_cast<int32_t>(none), static_cast<int32_t>(none));
	const gaddr<char> name = ::building(b).name().ptr();
	civ3::engine::text_param_string(1, name, static_cast<int32_t>(none), static_cast<int32_t>(none));
	const uint32_t kind = civ3::biq::building::civilopedia_kind(u32(b));
	const uint32_t link = static_cast<uint32_t>(civ3::ui::civilopedia_link(civ3::net::screens::civilopedia(), b, static_cast<int32_t>(kind)));
	civ3::engine::text_param_link(0, name, static_cast<int32_t>(link));
	self.game_popup().set_script_text(civ3::script_path().ptr().as<const char>(), ::source_literals::str_verbose_travelers_report.ptr(), -1, 0, 0, 0);
	civ3::ui::main_gui_show_notice(civ3::cast<MainGui>(self.main_gui()), ::source_literals::str_summary_travelers_report.ptr(), code_of<&game::summary_open_culture_advisor>());
}

} // namespace civ3::ui

namespace civ3::players {

// Without a golden age begun: one begun where each trait of its civilization
// has a great wonder of its kind in one of its cities.
void wonder_golden_age(Player p) {
	if (p.golden_age_end() != -1) return;
	const biq::Civilization civ = the_scenario().civilizations()[u32(p.race())];
	int32_t traits = 0, met = 0;
	for (uint32_t t = 0; t < trait_count; ++t) {
		if (!static_cast<uint8_t>(civ.has_trait(static_cast<int32_t>(t)))) continue;
		++traits;
		const int32_t count = civ3::the_scenario().building_count();
		for (int32_t b = 0; b < count; ++b) {
			const uint32_t kinds = building(b).characteristics();
			if ((kinds & biq::Building::wonder) != biq::Building::wonder) continue;
			const City city = find_city(the_city_list(), game::wonder_city(the_game(), b));
			if (!city || u32(int32_t{city.owner()}) != u32(p.id())) continue;
			if ((kinds & trait_wonder_kind[t]) == trait_wonder_kind[t]) {
				++met;
				break;
			}
		}
	}
	if (met == traits) start_golden_age(p);
}

} // namespace civ3::players

namespace {

constexpr uint32_t sprite_size = sizeof(civ3::SpriteLayout);
// The window's style, the eye's three frames on wondersEye.pcx (0x42 by
// 0x30, from y 1 in steps of 0x30) and the splash's sound.
constexpr uint32_t splash_style = 0x1000020, eye_width = 0x42, eye_height = 0x30, splash_sound = 0x28;
constexpr int32_t splash_w = 0x400, splash_h = 0x300;
constexpr uint32_t line_size = 0x104;
CIV3_GLOBAL(wonder_splash_eye_sprite, wonder_splash_eye_sprite, civ3::Sprite);
CIV3_GLOBAL(close_button_sprites, close_button_sprites, civ3::embed<civ3::Sprite>[3]);
CIV3_GLOBAL(city_cursor_sprite, city_cursor, civ3::Sprite);
CIV3_GLOBAL(city_cursor_x, city_cursor_x, int32_t);
CIV3_GLOBAL(city_cursor_y, city_cursor_y, int32_t);

} // namespace

namespace civ3::cities {

// The splash of wonder `building` built in `city`: a window of 1024 by 768 in
// the middle of the screen, of the background picture, the wonder's icon
// (PediaIcons.txt's WON_SPLASH_<its civilopedia key>, an error where it has
// none), the WONDERSPLASH text of the script with the owner's leader's
// title, the city's and the wonder's names, and the eye's and Close's
// buttons; the map centred on the city, the sound played, the window run.
// The surface, the text reader and the line's buffer are at their places in
// the original's frame.
void wonder_movie_play(WonderSplash self, int32_t building, City city) {

	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	civ3::storage_t<char[line_size]> line_storage{};
	const Text<line_size> line = civ3::local_view<char[line_size]>(line_storage);
	const auto resolve = [&](gaddr<const char> name) {
		return paths::scenario_resolve(the_scenario(), gaddr<const char>(name), true);
	};
	// The sprite of the whole surface, as its jgl surface's size gives it,
	// none without one; the original reads the jgl surface again before the
	// width.
	const auto whole = [&](Sprite sprite) {
		uint32_t width = 0, height = 0;
		if (surface.jgl_surface()) {
			height = drawing_surface(surface).height();
			if (surface.jgl_surface()) width = drawing_surface(surface).width();
		}
		engine::sprite_copy_surface(sprite, surface, 0, 0, static_cast<int32_t>(width), static_cast<int32_t>(height), 1, 1);
	};
	const auto new_sprite = [&] {
		const Sprite at(crt::operator_new(sprite_size).as<Sprite>());
		return at ? civ3::engine::sprite_construct(at) : Sprite::none();
	};
	civ3::engine::surface_construct(surface);
	civ3::engine::text_reader_construct(reader);
	const int32_t sw = civ3::the_scenario().screen_width(), sh = civ3::the_scenario().screen_height();
	civ3::engine::window_create(self.form(), (sw - splash_w) / 2, (sh - splash_h) / 2, splash_w, splash_h, nullptr, splash_style, civ3::the_main_screen().as<civ3::Window>(), civ3::Window(0), civ3::engine::WindowFrameMetrics(0));
	self.city() = city;
	self.building() = building;
	self.fade() = 0.0f;
	self.faded() = 0;
	self.city_cursor_set() = 0;
	civ3::engine::pcx_read(surface, resolve(::source_literals::str_wonder_background.ptr()), Palette::none(), 0, 0x100, 1);
	self.background().set(new_sprite());
	whole(*self.background());
	engine::text_reader_init(reader, 0x820);
	// The icon's key: WON_SPLASH_ and the wonder's civilopedia entry.
	line.bytes()[0] = 0;
	civ3::bytes_of(line).strcat(Bytes(::source_literals::str_won_splash.ptr()));
	civ3::bytes_of(line).strcat(civ3::bytes_of(::building(building).civilopedia()));
	self.picture().set(0);
	if (static_cast<uint32_t>(civ3::engine::text_reader_open(reader, resolve(::civ3::source_literals::str_pedia_icons.ptr()), line.ptr())) == 0) {
		line.bytes()[0] = 0;
		const gaddr<char> text = civ3::engine::text_reader_read_line(reader);
		platform::cp1252::copy_bounded(civ3::host_buffer(line.ptr()), civ3::host_text(text), line_size);
		if (civ3::engine::pcx_read(surface, resolve(line.ptr()), Palette::none(), 0, 0x100, 1) == 0) {
			self.picture().set(new_sprite());
			whole(*self.picture());
		}
	} else {
		civ3::engine::text_param_string(0, resolve(::civ3::source_literals::str_pedia_icons.ptr()), static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::engine::text_param_string(1, line.ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::ui::error_message(::civ3::source_literals::str_pedia_icons_missing_entry.ptr(), 1);
	}
	const int32_t own = city.owner();
	const int32_t government = civ3::player(own).government();
	const int32_t gender = civ3::players::leader_gender(player(u32(own)));
	const gaddr<char> title = civ3::biq::government::leader_title(civ3::biq::government::leader_title_receiver().ptr(), government, static_cast<int32_t>(gender));
	civ3::engine::text_param_string(0, title, static_cast<int32_t>(none), static_cast<int32_t>(none));
	civ3::engine::text_param_string(1, city.name().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
	const uint32_t kind = civ3::biq::building::civilopedia_kind(u32(building));
	const uint32_t link = static_cast<uint32_t>(civ3::ui::civilopedia_link(civ3::net::screens::civilopedia(), building, static_cast<int32_t>(kind)));
	civ3::engine::text_param_link(0, ::building(building).name().ptr(), static_cast<int32_t>(link));
	const gaddr<char> script = resolve(civ3::image_strings::script_file().get());
	if (static_cast<uint32_t>(civ3::engine::text_reader_open(reader, script, ::source_literals::str_wondersplash.ptr())) == 0) {
		line.bytes()[0] = 0;
		const gaddr<char> text = civ3::engine::text_reader_read_line(reader);
		platform::cp1252::copy_bounded(civ3::host_buffer(line.ptr()), civ3::host_text(text), line_size);
		civ3::temp_str().bytes()[0] = 0;
	}
	civ3::engine::process_text_snippet(line.ptr(), civ3::temp_str().ptr());
	self.text().bytes()[0] = 0;
	civ3::bytes_of(self.text()).strcat(civ3::bytes_of(civ3::temp_str()));
	civ3::engine::pcx_read(surface, resolve(::source_literals::str_wonders_eye.ptr()), Palette::none(), 0, 0x100, 2);
	for (uint32_t k = 0; k < 3; ++k)
		engine::sprite_from_surface(self.eye()[k], surface, 1, 1 + k * eye_height, eye_width, eye_height, 1, 1);
	civ3::ui::main_screen_center_on(civ3::the_main_screen(), int32_t{city.x()}, int32_t{city.y()}, 0, 0, 0);
	// Each button made the size of a sprite, its three pictures from
	// `first`, hidden until the window is open.
	const auto make_button = [&](Button button, int32_t id, int32_t x, int32_t y, Sprite size, const Array<Sprite, 3>& images) {
		civ3::ui::button_create(button, nullptr, id, x, y, size.width(), size.height(), self.ptr(), 0);
		for (uint32_t k = 0; k < 3; ++k) button.images()[k] = images[k];
		button.control().form().window().close();
	};
	make_button(self.eye_button(), 0, 0x288, 0x21a, wonder_splash_eye_sprite(), self.eye());
	const Array<Sprite, 3> close_images = close_button_sprites();
	make_button(self.close_button(), 1, 0x2a6, 0x26c, close_images[0], close_images);
	self.fade_started() = platform::timer::milliseconds();
	civ3::game::play_sound_effect(splash_sound);
	civ3::ui::window_open(self.form().window(), 0);
	if (civ3::the_scenario().game_setup().unknown_1a72().get()) {
		self.eye_button().control().form().window().close();
	} else {
		self.eye_button().control().form().window().open(0);
	}
	self.close_button().control().form().window().open(0);
	ui::close_popups(false);
	self.form().window().run(0, 0, 0);
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	civ3::engine::text_reader_base_destruct(reader);
	civ3::engine::surface_destruct(surface);
}

} // namespace civ3::cities

namespace civ3::cities {

namespace {

// The splash's pictures deleted (the icon's, then the background's), the
// window closed, its slot 0x114 called and the cursor put back.
void close_splash(WonderSplash self) {
	for (const Ptr<Sprite>& picture : {self.picture(), self.background()}) {
		if (!picture) continue;
		picture->scalar_deleting_destructor(1);
		picture.set(0);
	}
	self.form().window().close();
	self.form().window().end_modal();
	civ3::engine::form_reset(self.form());
}

bool in_movie(WonderSplash self, int32_t x, int32_t y) {
	const UiRect movie = self.movie();
	return movie.left() <= x && x <= movie.right() && y <= movie.bottom() && movie.top() <= y;
}

} // namespace

// Its key (slot 0x8c): Escape closes it with sound 1, and Enter with sound
// 0; where the start-up's byte 0x1a72 is set Enter closes it with both, the
// second finding nothing left to delete.
int32_t wonder_movie_key(WonderSplash self, uint32_t, int32_t key) {
	if (key == 0x1b || (key == 0xd && civ3::the_scenario().game_setup().unknown_1a72().get())) {
		civ3::game::play_sound_effect(1);
		close_splash(self);
	}
	if (key == 0xd) {
		civ3::game::play_sound_effect(0);
		close_splash(self);
	}
	return 1;
}

// Its button (slot 0xd4): the eye's (0) opens the city's view with sound 7;
// either closes it.
void wonder_movie_button(WonderSplash self, int32_t id) {
	if (id == 0) {
		civ3::game::play_sound_effect(7);
		civ3::ui::aerial_view_open(civ3::the_aerial_view(), self.city().get());
	}
	close_splash(self);
}

// Its idle (slot 0x118): the network polled, and the picture's fade stepped
// and the window refreshed each 80 ms until the fade is done.
int32_t wonder_movie_idle(WonderSplash self) {
	civ3::net::poll();
	if (!self.faded() &&
	    platform::timer::milliseconds() - self.fade_started() > 0x50) {
		const float fade = self.fade();
		self.fade() = static_cast<float>(static_cast<double>(fade) + 0.0625);
		self.form().window().refresh();
		self.fade_started() = platform::timer::milliseconds();
	}
	return 1;
}

// The pointer's move (slot 0x6c): the city cursor over the movie where the
// preferences' 0x80000 has it, the arrow off it.
void wonder_movie_mouse_move(WonderSplash self, int32_t x, int32_t y) {
	if (in_movie(self, x, y)) {
		if (!(the_game().preferences() & 0x80000) || self.city_cursor_set()) return;
		engine::window_set_cursor_image(self.form().window(), city_cursor_sprite().ptr().as<Sprite>(), city_cursor_x().get(), city_cursor_y().get());
		self.city_cursor_set() = 1;
		return;
	}
	if (!self.city_cursor_set()) return;
	civ3::engine::window_set_cursor(self.form().window(), 0x7f00);
	self.city_cursor_set() = 0;
}

// A click (slots 0x74 and 0x80) on the movie: the wonder's Civilopedia page.
void wonder_movie_click(WonderSplash self, int32_t x, int32_t y) {
	if (!in_movie(self, x, y)) return;
	const uint32_t building = self.building();
	const uint32_t kind = civ3::biq::building::civilopedia_kind(building);
	const uint32_t link = static_cast<uint32_t>(civ3::ui::civilopedia_link(civ3::net::screens::civilopedia(), static_cast<int32_t>(building), static_cast<int32_t>(kind)));
	civ3::ui::civilopedia_show_entry(civ3::net::screens::civilopedia(), static_cast<int32_t>(link), 1);
}

} // namespace civ3::cities

