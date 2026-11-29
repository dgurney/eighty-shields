// The preferences screen (civ3/include/civ3/ui/preferences_screen.h): its
// check boxes of the game's preference flags, its volume sliders and its
// animation speed picker, made from the game's settings and written back
// to them where the player accepts.

#include "civ3/engine/audio.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/engine/window.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/game/audio.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tutorial.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/poll.h"
#include "civ3/net/senders.h"
#include "civ3/source_literals.h"
#include "civ3/ui/art_assets.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/preferences_screen.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/ui_styles.h"

namespace {

using civ3::Bytes;
using civ3::SoundProxy;
using civ3::gaddr;
using civ3::the_sound_wave_manager;

namespace source_literals {
CIV3_STRING(str_preferences_background, "art\\interface\\x_pref background.pcx");
} // namespace source_literals

CIV3_GLOBAL(menu_music, menu_music, SoundProxy);
CIV3_GLOBAL(interface_sounds, interface_sounds, civ3::embed<civ3::SoundProxy>[63]);
CIV3_LITERAL(preference_flags, uint32_t[33], {
	0x2u, 0x100000u, 0x1u, 0x80000u, 0xfffffffeu, 0x4000000u, 0x40000u, 0x1000u,
	0x2000000u, 0x10000u, 0x200000u, 0x400000u, 0x8000000u, 0x10000000u, 0x20000000u, 0x40000000u,
	0x100u, 0x200u, 0x800000u, 0x1000000u, 0x2000u, 0x800u, 0x400u, 0x10u,
	0x20u, 0x40u, 0x80u, 0x4000u, 0x8000u, 0x20000u, 0xcu, 0x8u, 0x4u
});
CIV3_LITERAL(preference_box_x, int32_t[33], {
	103, 103, 103, 103, 103, 103, 400, 400, 400, 400, 400, 400, 658, 658, 658, 658,
	103, 103, 103, 103, 103, 103, 400, 400, 400, 400, 400, 658, 658, 658, 103, 103, 103
});
CIV3_LITERAL(preference_box_y, int32_t[33], {
	143, 165, 187, 209, 231, 253, 143, 165, 187, 209, 231, 253, 143, 165, 187, 253,
	346, 368, 390, 412, 434, 456, 346, 368, 390, 412, 434, 346, 368, 390, 555, 585, 615
});
CIV3_GLOBAL(preferences_mp_running, mp_running, uint8_t);

} // namespace

namespace {
void set_check(const civ3::CheckBox& box, uint32_t checked) {
	civ3::ui::check_box_set_checked(box, checked);
}
void refresh_check(const civ3::CheckBox& box) {
	box.window().window().refresh();
}
uint32_t preference_volume(int32_t setting, const civ3::AudioPreferences& prefs) {
	const double value = static_cast<double>(setting) * prefs.main_fraction();
	return static_cast<uint32_t>(civ3::ftol(value));
}
}
uint32_t civ3::ui::preferences_effects(AudioPreferences prefs, uint32_t enabled, bool update_all) {
	if (update_all) civ3::engine::window_set_cursor(prefs.window(), 0x7f02);
	const civ3::Game game = civ3::the_game();
	if (enabled) {
		game.preferences() |= 4;
		if (civ3::engine::sound_mixer_disabled(the_sound_wave_manager(), 1) & 0xff)
			civ3::engine::sound_mixer_enable(the_sound_wave_manager(), 1);
		civ3::engine::sound_mixer_unpause(the_sound_wave_manager(), 1);
		civ3::engine::sound_mixer_set_volume(the_sound_wave_manager(), 1, preference_volume(civ3::sound_volume_setting().get(), prefs));
	} else {
		game.preferences() &= ~4u;
		civ3::engine::sound_mixer_pause(the_sound_wave_manager(), 1);
	}
	set_check(prefs.effects_box(), enabled);
	prefs.effects() = enabled != 0;
	refresh_check(prefs.effects_box());
	if (update_all) {
		set_check(prefs.all_box(), enabled && prefs.music_box().any_checked());
		prefs.all() = enabled && prefs.music_box().any_checked();
		refresh_check(prefs.all_box());
		civ3::engine::window_set_cursor(prefs.window(), 0x7f00);
	}
	return 0;
}
uint32_t civ3::ui::preferences_music(AudioPreferences prefs, uint32_t enabled, bool update_all) {
	if (update_all) civ3::engine::window_set_cursor(prefs.window(), 0x7f02);
	const civ3::Game game = civ3::the_game();
	if (enabled) {
		game.preferences() |= 8;
		civ3::engine::sound_mixer_enable(the_sound_wave_manager(), 0);
		civ3::engine::sound_mixer_set_volume(the_sound_wave_manager(), 0, preference_volume(civ3::music_volume_setting().get(), prefs));
		if (civ3::main_menu_shown()) civ3::engine::sound_play(menu_music());
		else {
			if (!civ3::map_music()) {
				const uint32_t player = static_cast<uint32_t>(civ3::the_main_screen().screen_player().get());
				civ3::game::initialize_map_music(player, static_cast<uint32_t>(civ3::player(player).era().get()), 1);
			}
			const SoundProxy music = *civ3::map_music();
			if (music) music.play();
		}
	} else {
		game.preferences() &= ~8u;
		civ3::engine::sound_mixer_disable(the_sound_wave_manager(), 0);
	}
	set_check(prefs.music_box(), enabled);
	prefs.music() = enabled != 0;
	refresh_check(prefs.music_box());
	if (update_all) {
		set_check(prefs.all_box(), enabled && prefs.effects_box().any_checked());
		prefs.all() = enabled && prefs.effects_box().any_checked();
		refresh_check(prefs.all_box());
		civ3::engine::window_set_cursor(prefs.window(), 0x7f00);
	}
	return 0;
}

uint32_t civ3::ui::preferences_poll(const civ3::AudioPreferences prefs) {
	civ3::net::poll();
	if (!civ3::engine::window_shown(prefs.window())) return 1;
	const bool all = prefs.all_box().any_checked();
	if (all != static_cast<bool>(prefs.all())) {
		civ3::engine::window_set_cursor(prefs.window(), 0x7f02);
		if (prefs.music_box().any_checked() != all)
			preferences_music(prefs, all, false);
		if (prefs.effects_box().any_checked() != all)
			preferences_effects(prefs, all, false);
		prefs.all() = prefs.all_box().any_checked();
		civ3::engine::window_set_cursor(prefs.window(), 0x7f00);
		return 1;
	}
	const bool effects = prefs.effects_box().any_checked();
	if (effects != static_cast<bool>(prefs.effects()))
		preferences_effects(prefs, effects, true);
	const bool music = prefs.music_box().any_checked();
	if (music != static_cast<bool>(prefs.music()))
		preferences_music(prefs, music, true);
	return 1;
}
uint32_t civ3::ui::preferences_close(const civ3::AudioPreferences prefs) {
	const bool shown = civ3::engine::window_shown(prefs.window()) != 0;
	civ3::ui::window_close(prefs.window());
	if (!shown) return 0;
	civ3::game::play_sound_effect(!prefs.accepted());
	if (prefs.accepted()) {
		const civ3::Game game = civ3::the_game();
		for (uint32_t i = 0; i < 33; ++i) {
			const uint32_t flag = preference_flags.get()[i];
			if (static_cast<int32_t>(flag) > 0 && !(flag & (flag - 1))) {
				const bool checked = prefs.box(i).any_checked();
				if (checked) game.preferences() |= flag;
				else game.preferences() &= ~flag;
				if (civ3::net::is_multiplayer() && flag == Game::repeat_unit_production &&
				    preferences_mp_running())
					civ3::net::send_preferences(civ3::the_mp_object(), static_cast<uint32_t>(civ3::the_main_screen().screen_player().get()), checked);
			} else if (flag == 0xfffffffeu)
				tutorial::set_on(the_tutorial(), prefs.box(i).any_checked());
		}
		civ3::scroll_speed_setting() = static_cast<uint32_t>(prefs.animation_speed().get());
		const int32_t main = civ3::ftol(prefs.main_volume());
		prefs.saved_main_volume() = main;
		prefs.saved_effects_volume() = civ3::ftol(prefs.sound_volume());
		prefs.saved_music_volume() = civ3::ftol(prefs.music_volume());
		civ3::main_volume_setting() = static_cast<uint32_t>(main);
		civ3::music_volume_setting() = static_cast<uint32_t>(civ3::ftol(prefs.music_volume()));
		civ3::sound_volume_setting() = static_cast<uint32_t>(civ3::ftol(prefs.sound_volume()));
		civ3::prefs::write_setup();
	} else {
		prefs.animation_speed() = static_cast<int32_t>(civ3::scroll_speed_setting().get());
		const double main = static_cast<double>(static_cast<int32_t>(civ3::main_volume_setting().get()));
		prefs.main_volume() = main;
		civ3::ui::scroll_bar_set_position(prefs.main_slider(), civ3::ftol(main));
		const int32_t effects = prefs.saved_effects_volume();
		prefs.sound_volume() = static_cast<double>(effects);
		civ3::ui::scroll_bar_set_position(prefs.effects_slider(), effects);
		const double effect_volume = static_cast<double>(effects) * prefs.main_fraction();
		civ3::engine::sound_mixer_set_volume(the_sound_wave_manager(), 1, static_cast<uint32_t>(civ3::ftol(effect_volume)));
		prefs.music_volume() = static_cast<double>(static_cast<int32_t>(civ3::music_volume_setting().get()));
		const int32_t music = prefs.saved_music_volume();
		civ3::ui::scroll_bar_set_position(prefs.music_slider(), music);
		const double music_volume = static_cast<double>(music) * prefs.main_fraction();
		civ3::engine::sound_mixer_set_volume(the_sound_wave_manager(), 0, static_cast<uint32_t>(civ3::ftol(music_volume)));
		const bool old_effects = prefs.old_effects();
		if (old_effects != prefs.effects_box().any_checked()) {
			if (old_effects) engine::sound_mixer_enable(the_sound_wave_manager(), 1);
			else engine::sound_mixer_disable(the_sound_wave_manager(), 1);
			preferences_effects(prefs, old_effects, true);
		}
		const bool old_music = prefs.old_music();
		if (old_music != prefs.music_box().any_checked())
			preferences_music(prefs, old_music, true);
	}
	civ3::engine::sprite_release(prefs.background());
	for (uint32_t i = 0; i < 33; ++i) civ3::ui::check_box_reset(prefs.box(i));
	prefs.ok_button().control().form().window().reset();
	prefs.cancel_button().control().form().window().reset();
	civ3::ui::scroll_bar_reset(prefs.main_slider());
	civ3::ui::scroll_bar_reset(prefs.effects_slider());
	civ3::ui::scroll_bar_reset(prefs.music_slider());
	return civ3::engine::form_reset(prefs.form());
}
namespace {
gaddr<const char> preference_label(uint32_t offset) {
	return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[offset / sizeof(uint32_t)].get()).as<const char>();
}
void preference_button(civ3::Button button, const civ3::Array<civ3::Sprite, 3>& sprites, int32_t id, int32_t x, int32_t y, civ3::Window parent, uint32_t label) {
	const civ3::Sprite image = sprites[0];
	civ3::ui::button_create(button, nullptr, id, x, y, image.width().get(), image.height().get(), parent.ptr(), 0);
	for (uint32_t i = 0; i < 3; ++i) button.images()[i] = sprites[i];
	civ3::ui::button_set_tooltip(button, preference_label(label));
	button.unknown_630() = 0;
	button.control().form().window().close();
}
void preference_slider(civ3::ScrollBar slider, civ3::AudioPreferences prefs, int32_t x, int32_t y, uint32_t id) {
	civ3::ui::scroll_bar_create(slider, x, y, 0x196, 0x14, prefs.ptr().as<civ3::Window>(), static_cast<int32_t>(id), 0);
	slider.colors()[1] = civ3::art_assets::slider_track_sprite();
	civ3::ui::scroll_bar_set_range(slider, 0, 127);
}
}
// The preferences screen made from the game's flags and volumes and run
// until it closes (slot 0x110).
void civ3::ui::preferences_run(const civ3::AudioPreferences prefs) {

	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::engine::surface_construct(surface);
	civ3::engine::surface_init(surface, civ3::the_scenario().screen_width().get(), civ3::the_scenario().screen_height().get(), 0, 1, 0, 0);
	const gaddr<char> file = civ3::paths::scenario_resolve(civ3::the_scenario(), ::source_literals::str_preferences_background.ptr(), true);
	civ3::engine::pcx_read(surface, file, Palette::none(), 0, 0x100, 1);
	const engine::WindowSurface canvas = (*surface.jgl_surface()).as<engine::WindowSurface>();
	const uint32_t height = canvas ? canvas.height() : 0;
	const engine::WindowSurface current_canvas = (*surface.jgl_surface()).as<engine::WindowSurface>();
	const uint32_t width = current_canvas ? current_canvas.width() : 0;
	civ3::engine::sprite_copy_surface(prefs.background(), surface, 0, 0, static_cast<int32_t>(width), static_cast<int32_t>(height), 1, 1);
	civ3::engine::surface_release(surface);
	const uint32_t flags = civ3::the_game().preferences();
	prefs.all() = (flags & 12) == 12;
	prefs.effects() = prefs.old_effects() = (flags & 4) != 0;
	prefs.music() = prefs.old_music() = (flags & 8) != 0;
	prefs.accepted() = 0;
	const int32_t x = (static_cast<int32_t>(civ3::the_scenario().screen_width().get()) - prefs.background().width().get()) / 2;
	const int32_t y = (static_cast<int32_t>(civ3::the_scenario().screen_height().get()) - prefs.background().height().get()) / 2;
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	rect.left() = rect.top() = 0;
	rect.right() = static_cast<int32_t>(civ3::the_scenario().screen_width().get());
	rect.bottom() = static_cast<int32_t>(civ3::the_scenario().screen_height().get());
	if (!engine::window_set_rect(prefs.form(), rect, nullptr, 0, Window(0), Window(0), engine::WindowFrameMetrics(0))) {
		engine::form_clear(prefs.form(), 0x80000000u);
		const Sprite checkbox_image = civ3::check_box_sprites()[0];
		for (uint32_t i = 0; i < 33; ++i) {
			const civ3::CheckBox box = prefs.box(i);
			const int32_t bx = x + preference_box_x.get()[i];
			const int32_t by = y + preference_box_y.get()[i];
			civ3::ui::check_box_reset(box);
			civ3::ui::list_part_set_bounds(box.base(), bx - 2, by - 3, checkbox_image.width().get(), checkbox_image.height().get(), 0);
			const uint32_t bit = preference_flags.get()[i];
			civ3::ui::check_box_set_text(box, ::civ3::source_literals::str_none.ptr(), static_cast<int32_t>(bit), 1);
			box.base().attach_to(prefs.window(), bx - 1, by - 3, 0x1000120);
			box.window().window().open(0);
			uint32_t checked;
			if (bit == 0xfffffffeu) checked = static_cast<uint8_t>(civ3::net::is_multiplayer()) ? 0 :
				the_tutorial().on().get();
			else if (bit == 12) checked = (civ3::the_game().preferences().get() & 12) == 12;
			else checked = (bit & civ3::the_game().preferences().get()) != 0;
			civ3::ui::check_box_set_checked(box, checked != 0);
			box.window().window().refresh();
			box.window().window().event_hooks()[3] = interface_sounds()[13].as<civ3::WindowEventHook>();
		}
		preference_button(prefs.ok_button(), civ3::ok_button_sprites(), 0, x + 0x3c0, y + 0x2da, prefs.window(), 0xb84);
		preference_button(prefs.cancel_button(), civ3::close_button_sprites(), -1, x + 0x3de, y + 0x2da, prefs.window(), 0x378);
		civ3::ui::scroll_bar_defaults_large();
		preference_slider(prefs.main_slider(), prefs, x + 0x104, y + 0x228, 2);
		prefs.main_volume() = static_cast<double>(static_cast<int32_t>(civ3::main_volume_setting().get()));
		civ3::ui::scroll_bar_set_position(prefs.main_slider(), civ3::ftol(prefs.main_volume()));
		prefs.saved_main_volume() = civ3::ftol(prefs.main_volume());
		prefs.main_fraction() = static_cast<double>(static_cast<int32_t>(civ3::main_volume_setting().get())) /
			static_cast<double>(prefs.main_slider().maximum().get());
		prefs.main_slider().form().window().open(0);
		preference_slider(prefs.music_slider(), prefs, x + 0x104, y + 0x246, 1);
		prefs.music_volume() = static_cast<double>(static_cast<int32_t>(civ3::music_volume_setting().get()));
		civ3::ui::scroll_bar_set_position(prefs.music_slider(), civ3::ftol(prefs.music_volume()));
		prefs.saved_music_volume() = civ3::ftol(prefs.music_volume());
		civ3::engine::sound_mixer_set_volume(the_sound_wave_manager(), 0, static_cast<uint32_t>(civ3::ftol(prefs.music_volume().get() * prefs.main_fraction())));
		prefs.music_slider().form().window().open(0);
		preference_slider(prefs.effects_slider(), prefs, x + 0x104, y + 0x264, 0);
		prefs.sound_volume() = static_cast<double>(static_cast<int32_t>(civ3::sound_volume_setting().get()));
		civ3::ui::scroll_bar_set_position(prefs.effects_slider(), civ3::ftol(prefs.sound_volume()));
		prefs.saved_effects_volume() = civ3::ftol(prefs.sound_volume());
		civ3::engine::sound_mixer_set_volume(the_sound_wave_manager(), 1, static_cast<uint32_t>(civ3::ftol(prefs.main_fraction().get() * prefs.sound_volume())));
		prefs.effects_slider().form().window().open(0);
		prefs.animation_speed() = static_cast<int32_t>(civ3::scroll_speed_setting().get());
		const civ3::AudioPicker picker = prefs.speed_picker();
		const Picker control = picker.control();
		const int32_t speed = prefs.animation_speed();
		ui::picker_add(control, preference_label(0xc4 + static_cast<uint32_t>(speed) * 4), speed);
		for (uint32_t i = 0; i < 3; ++i)
			if (i != static_cast<uint32_t>(prefs.animation_speed().get()))
				ui::picker_add(control, preference_label(0xc4 + i * 4), static_cast<int32_t>(i));
		picker.owner() = prefs;
		picker.count() = 3;
		picker.x() = x + 0x2cf;
		picker.y() = y + 0xe0;
		picker.width() = 0x96;
		picker.height() = 100;
		ui::picker_create(control, picker.x(), picker.y(), 0x96, 100, prefs.window(), 0);
		const DrawingFont window_font = ui::font_get(14, 0);
		civ3::ui::list_part_set_fonts(control.drop().box().base(), window_font, civ3::DrawingFont(0), civ3::DrawingFont(0));
		const DrawingFont surface_font = ui::font_get(14, 0);
		civ3::engine::surface_set_font(picker.surface(), surface_font, civ3::DrawingFont(0), civ3::DrawingFont(0), civ3::DrawingFont(0));
		civ3::ui::picker_reset(picker.control());
		civ3::ui::window_open(prefs.window(), 0);
		prefs.ok_button().control().form().window().open(0);
		prefs.cancel_button().control().form().window().open(0);
		civ3::ui::close_popups(false);
		prefs.window().run(0, 0, 0);
	}
	civ3::engine::surface_destruct(surface);
}
uint32_t civ3::ui::preferences_scrolled(AudioPreferences prefs, uint32_t id, int32_t scroll_position) {
	const double position = scroll_position;
	const auto volume = [&](double a, double b) {
		return static_cast<uint32_t>(civ3::ftol(a * b));
	};
	const auto set_volume = [&](uint32_t kind, uint32_t value) {
		return civ3::engine::sound_mixer_set_volume(the_sound_wave_manager(), kind, value);
	};
	switch (id) {
	case 0:
		prefs.sound_volume() = position;
		return set_volume(1, volume(position, prefs.main_fraction()));
	case 1:
		prefs.music_volume() = position;
		return set_volume(0, volume(position, prefs.main_fraction()));
	case 2: {
		const double maximum = static_cast<double>(prefs.main_slider().maximum().get());
		prefs.main_fraction() = position / maximum;
		set_volume(1, volume(prefs.main_fraction(), prefs.sound_volume()));
		set_volume(0, volume(prefs.music_volume(), prefs.main_fraction()));
		prefs.main_volume() = position;
		return static_cast<uint32_t>(std::bit_cast<uint64_t>(position));
	}
	case 3: prefs.animation_speed() = scroll_position; return id;
	default: return id;
	}
}

uint32_t civ3::ui::preferences_speed_open(const civ3::AudioPicker picker) {
	const Picker control = picker.control();
	const ListBox drop = control.drop().box();
	const ListBoxBase list = drop.base();
	ui::name_list_clear(list.rows());
	list.selected() = 0;
	drop.top() = 0;
	drop.lines() = 0;
	const auto speed = [&] { return static_cast<uint32_t>(picker.owner()->animation_speed().get()); };
	const auto add = [&](uint32_t k) {
		ui::picker_add(control, preference_label(0xc4 + 4 * k), static_cast<int32_t>(k));
	};
	add(speed());
	for (uint32_t k = 0; k < 3; ++k)
		if (k != speed()) add(k);
	const Surface surface = picker.surface();
	const auto picture_height = [&]() -> int32_t {
		const engine::WindowSurface jgl = (*surface.jgl_surface()).as<engine::WindowSurface>();
		return jgl ? static_cast<int32_t>(jgl.height()) : 0;
	};
	const int32_t low = picture_height() + 0x39;
	const int32_t high = picture_height() + 0x156;
	const int32_t height = picture_height() + (low < high ? 0x39 : 0x156);
	ui::picker_create(control, picker.x(), picker.y(), picker.width(), static_cast<uint32_t>(height), picker.owner()->window(), 0);
	ui::list_part_set_fonts(list, ui::font_get(14, 0), civ3::DrawingFont(0), civ3::DrawingFont(0));
	const DrawingFont absent(0);
	engine::surface_set_font(surface, ui::font_get(14, 0), absent, absent, absent);
	civ3::ui::picker_open(picker.control());
	civ3::ui::picker_reset(picker.control());
	civ3::ui::picker_select(picker.control(), static_cast<int32_t>(speed()));
	return civ3::game::play_sound_effect(0x27);
}
uint32_t civ3::ui::preferences_speed_picked(const civ3::AudioPicker picker) {
	const AudioPreferences prefs = *picker.owner();
	const int32_t chosen = picker.control().chosen().get();
	if (chosen != prefs.animation_speed() && chosen != -1) {
		prefs.animation_speed() = chosen;
		prefs.window().refresh();
	}
	civ3::game::play_sound_effect(0x1b);
	return (civ3::ui::picker_reset(picker.control()), 0u);
}
uint32_t civ3::ui::preferences_command(const civ3::AudioPreferences prefs, const int32_t command) {
	if (command == 0 || command == -1) {
		prefs.accepted() = command == 0;
		prefs.window().close();
	}
	return 0;
}
uint32_t civ3::ui::preferences_key(const civ3::AudioPreferences prefs, uint32_t, const uint32_t key) {
	if (key == 13 || key == 27) {
		prefs.accepted() = key == 13;
		prefs.window().close();
	}
	return 1;
}
civ3::AudioPreferences civ3::ui::preferences_construct(const civ3::AudioPreferences prefs) {
	civ3::engine::form_construct(prefs.form());
	civ3::engine::sprite_construct(prefs.background());
	civ3::ui::button_construct(prefs.ok_button());
	civ3::ui::button_construct(prefs.cancel_button());
	civ3::crt::eh_vector_vb_constructor_iterator(prefs.boxes().ptr(), sizeof(CheckBoxLayout), prefs.boxes().count, civ3::code_of<&civ3::ui::check_box_construct>(), civ3::code_of<&civ3::ui::check_box_complete_destruct>());
	civ3::ui::picker_construct(prefs.speed_picker().control());
	prefs.speed_picker().control().vtable() = CIV3_VTABLE(preferences_picker_vtable);
	civ3::ui::scroll_bar_construct(prefs.effects_slider());
	civ3::ui::scroll_bar_construct(prefs.music_slider());
	civ3::ui::scroll_bar_construct(prefs.main_slider());
	prefs.window().vtable() = CIV3_VTABLE(preferences_vtable);
	prefs.form().surface().vtable() = CIV3_VTABLE(preferences_surface_vtable);
	return prefs;
}
namespace {
void destroy_preference_button(const civ3::Button& button) {
	const civ3::Form form = button.control().form();
	form.window().vtable() = CIV3_VTABLE(button_vtable);
	form.surface().vtable() = CIV3_VTABLE(button_part_vtable);
	civ3::engine::button_destruct_members(button);
	civ3::ui::button_base_destruct(button.as<civ3::Control>());
}
void destroy_preference_slider(const civ3::ScrollBar& slider, bool whole_first_button) {
	slider.form().window().vtable() = CIV3_VTABLE(scroll_bar_vtable);
	slider.form().surface().vtable() = CIV3_VTABLE(scroll_bar_part_vtable);
	civ3::ui::scroll_bar_reset(slider);
	destroy_preference_button(slider.last());
	if (whole_first_button) civ3::ui::button_destruct(slider.first());
	else destroy_preference_button(slider.first());
	civ3::engine::form_destruct(slider.as<civ3::Form>());
}
}
uint32_t civ3::ui::preferences_destruct(const civ3::AudioPreferences prefs) {
	prefs.window().vtable() = CIV3_VTABLE(preferences_vtable);
	prefs.form().surface().vtable() = CIV3_VTABLE(preferences_surface_vtable);
	destroy_preference_slider(prefs.main_slider(), false);
	destroy_preference_slider(prefs.music_slider(), true);
	destroy_preference_slider(prefs.effects_slider(), true);
	civ3::ui::picker_destruct(prefs.speed_picker().control());
	civ3::crt::eh_vector_destructor_iterator(prefs.boxes().ptr(), sizeof(CheckBoxLayout), prefs.boxes().count, civ3::code_of<&civ3::ui::check_box_complete_destruct>());
	destroy_preference_button(prefs.cancel_button());
	destroy_preference_button(prefs.ok_button());
	prefs.background().vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::engine::sprite_release(prefs.background());
	return civ3::engine::form_destruct(prefs.form());
}
civ3::AudioPreferences civ3::ui::preferences_delete(AudioPreferences prefs, uint32_t flags) {
	preferences_destruct(prefs);
	if (flags & 1) crt::operator_delete(prefs.ptr());
	return prefs;
}
// The same deleting destructor through the form's surface (slot 0xc).
civ3::AudioPreferences civ3::ui::preferences_delete_from_surface(Surface surface, uint32_t flags) {
	return preferences_delete(AudioPreferences::from_surface(surface), flags);
}
namespace {
void preference_text(civ3::Surface surface, uint32_t label, int32_t x, int32_t y, bool center = false) {
	const gaddr<const char> text = preference_label(label);
	if (!text) return;
	const int32_t n = static_cast<int32_t>(Bytes(text).str().size());
	if (center) civ3::engine::surface_draw_text_centered_at(surface, text, x, y, n);
	else civ3::engine::surface_draw_text(surface, text, x, y, n);
}
void preference_font(civ3::Surface surface, int32_t size) {
	const civ3::DrawingFont font = civ3::ui::font_get(size, 0);
	const civ3::DrawingFont absent(0);
	civ3::engine::surface_set_font(surface, font, absent, absent, absent);
}
}

uint32_t civ3::ui::preferences_paint(const civ3::AudioPreferences prefs) {
	const int32_t x = (static_cast<int32_t>(civ3::the_scenario().screen_width().get()) - prefs.background().width().get()) / 2;
	const int32_t y = (static_cast<int32_t>(civ3::the_scenario().screen_height().get()) - prefs.background().height().get()) / 2;
	const Surface surface = prefs.form().surface();
	civ3::engine::sprite_draw(prefs.background(), surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y), civ3::Palette(0));
	civ3::engine::surface_set_style0(surface, 0x80000000u, 0xffffffffu, 2, 2);
	preference_font(surface, 24);
	preference_text(surface, 0xb88, x + 0x200, y + 0x1e, true);
	preference_font(surface, 20);
	preference_text(surface, 0xb8c, x + 0x64, y + 0x73);
	preference_text(surface, 0xb90, x + 0x64, y + 0x13d);
	preference_text(surface, 0xb94, x + 0x64, y + 0x20d);
	preference_font(surface, 14);
	const ::civ3::JglSurface canvas = *prefs.speed_picker().surface().jgl_surface();
	const uint32_t width = canvas ? canvas.width() : 0;
	const gaddr<const char> animation_speed = preference_label(0xafc);
	if (animation_speed) civ3::engine::surface_draw_text_centered(surface, animation_speed, static_cast<uint32_t>(x + 0x2cf), static_cast<uint32_t>(y + 0xd0), width, static_cast<int32_t>(Bytes(animation_speed).str().size()));
	for (uint32_t i = 0; i < 33; ++i) {
		preference_text(surface, 0xb00 + i * 4, x + preference_box_x.get()[i] + 20, y + preference_box_y.get()[i]);
		prefs.box(i).window().window().refresh();
	}
	prefs.effects_slider().form().window().refresh();
	prefs.music_slider().form().window().refresh();
	return prefs.main_slider().form().window().refresh();
}
