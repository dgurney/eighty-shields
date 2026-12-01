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
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/text.h"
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
#include "civ3/ui/remaster_settings.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/state.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace {

using civ3::SoundProxy;
using civ3::the_sound_wave_manager;

namespace source_literals {
CIV3_STRING(str_preferences_background, "art\\interface\\x_pref background.pcx");
} // namespace source_literals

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

} // namespace

namespace {
struct RemasterButtonState {
	bool hovered = false;
	bool pressed = false;
} remaster_button;

civ3::UiRect remaster_button_rect(const civ3::AudioPreferences* prefs) {
	const int32_t x = (static_cast<int32_t>(civ3::the_scenario().screen_width) - prefs->background.width) / 2;
	const int32_t y = (static_cast<int32_t>(civ3::the_scenario().screen_height) - prefs->background.height) / 2;
	return {x + 56, y + 724, x + 56 + 176, y + 724 + 28};
}

bool in_rect(const civ3::UiRect& r, int32_t px, int32_t py) {
	return px >= r.left && px < r.right && py >= r.top && py < r.bottom;
}

void draw_remaster_button(civ3::AudioPreferences* prefs) {
	civ3::UiRect rect = remaster_button_rect(prefs);
	civ3::Surface* surface = prefs;
	const int32_t state = remaster_button.pressed ? 2 : remaster_button.hovered ? 1 : 0;
	if (civ3::SurfaceFrame* frame = civ3::ui::popup_button_art().state_fills[state])
		surface->Surface::draw_sprite_frame(static_cast<civ3::Clip*>(&rect), frame);
	surface->Surface::set_style0(0x80000000u, 0xffffffffu, 2, 2);
	surface->Surface::set_font(civ3::ui::font_get(14, 0), nullptr, nullptr, nullptr);
	constexpr const char* label = "Remaster Settings";
	surface->Surface::draw_text_in(label, static_cast<uint32_t>(rect.left), static_cast<uint32_t>(rect.top),
	                               static_cast<uint32_t>(rect.right - rect.left),
	                               static_cast<uint32_t>(rect.bottom - rect.top), 17);
}

void set_check(civ3::CheckBox* box, uint32_t checked) {
	box->set_checked(checked);
}
void refresh_check(civ3::CheckBox* box) {
	box->window()->refresh();
}
uint32_t preference_volume(int32_t setting, civ3::AudioPreferences* prefs) {
	const double value = static_cast<double>(setting) * prefs->main_fraction;
	return static_cast<uint32_t>(civ3::ftol(value));
}
}
uint32_t civ3::AudioPreferences::enable_effects(uint32_t enabled, bool update_all) {
	AudioPreferences* prefs = this;
	if (update_all) prefs->window()->Window::set_cursor(0x7f02);
	civ3::Game* game = &civ3::the_game();
	if (enabled) {
		game->preferences |= 4;
		if (civ3::the_sound_wave_manager().mixer_disabled(1) & 0xff)
			the_sound_wave_manager().mixer_enable(1);
		civ3::the_sound_wave_manager().mixer_unpause(1);
		the_sound_wave_manager().mixer_set_volume(1, preference_volume(civ3::sound_volume_setting(), prefs));
	} else {
		game->preferences &= ~4u;
		civ3::the_sound_wave_manager().mixer_pause(1);
	}
	set_check(prefs->effects_box(), enabled);
	prefs->effects = enabled != 0;
	refresh_check(prefs->effects_box());
	if (update_all) {
		set_check(prefs->all_box(), enabled && prefs->music_box()->any_checked());
		prefs->all = enabled && prefs->music_box()->any_checked();
		refresh_check(prefs->all_box());
		prefs->window()->Window::set_cursor(0x7f00);
	}
	return 0;
}
uint32_t civ3::AudioPreferences::enable_music(uint32_t enabled, bool update_all) {
	AudioPreferences* prefs = this;
	if (update_all) prefs->window()->Window::set_cursor(0x7f02);
	civ3::Game* game = &civ3::the_game();
	if (enabled) {
		game->preferences |= 8;
		civ3::the_sound_wave_manager().mixer_enable(0);
		the_sound_wave_manager().mixer_set_volume(0, preference_volume(civ3::music_volume_setting(), prefs));
		if (civ3::main_menu_shown()) civ3::menu_music().wave_play();
		else {
			if (!civ3::map_music()) {
				const uint32_t player = static_cast<uint32_t>(civ3::the_main_screen().screen_player);
				civ3::game::initialize_map_music(civ3::game_state, player, static_cast<uint32_t>(civ3::player(civ3::game_state, player)->era), 1);
			}
			SoundProxy* music = civ3::map_music();
			if (music) music->play();
		}
	} else {
		game->preferences &= ~8u;
		civ3::the_sound_wave_manager().mixer_disable(0);
	}
	set_check(prefs->music_box(), enabled);
	prefs->music = enabled != 0;
	refresh_check(prefs->music_box());
	if (update_all) {
		set_check(prefs->all_box(), enabled && prefs->effects_box()->any_checked());
		prefs->all = enabled && prefs->effects_box()->any_checked();
		refresh_check(prefs->all_box());
		prefs->window()->Window::set_cursor(0x7f00);
	}
	return 0;
}

uint32_t civ3::AudioPreferences::poll() {
	AudioPreferences* prefs = this;
	civ3::net::poll();
	if (!prefs->window()->Window::shown()) return 1;
	const bool all = prefs->all_box()->any_checked();
	if (all != static_cast<bool>(prefs->all)) {
		prefs->window()->Window::set_cursor(0x7f02);
		if (prefs->music_box()->any_checked() != all)
			prefs->enable_music(all, false);
		if (prefs->effects_box()->any_checked() != all)
			prefs->enable_effects(all, false);
		prefs->all = prefs->all_box()->any_checked();
		prefs->window()->Window::set_cursor(0x7f00);
		return 1;
	}
	const bool effects = prefs->effects_box()->any_checked();
	if (effects != static_cast<bool>(prefs->effects))
		prefs->enable_effects(effects, true);
	const bool music = prefs->music_box()->any_checked();
	if (music != static_cast<bool>(prefs->music))
		prefs->enable_music(music, true);
	return 1;
}
uint32_t civ3::AudioPreferences::close_prefs() {
	AudioPreferences* prefs = this;
	const bool shown = prefs->window()->Window::shown() != 0;
	civ3::ui::window_close(prefs->window());
	if (!shown) return 0;
	civ3::game::play_sound_effect(civ3::game_state, !prefs->accepted);
	if (prefs->accepted) {
		civ3::Game* game = &civ3::the_game();
		for (uint32_t i = 0; i < 33; ++i) {
			const uint32_t flag = preference_flags.get()[i];
			if (static_cast<int32_t>(flag) > 0 && !(flag & (flag - 1))) {
				const bool checked = prefs->box(i)->any_checked();
				if (checked) game->preferences |= flag;
				else game->preferences &= ~flag;
				if (civ3::net::is_multiplayer() && flag == Game::repeat_unit_production &&
				    civ3::mp_running())
					civ3::the_mp_object().MpObject::send_preferences(static_cast<uint32_t>(civ3::the_main_screen().screen_player), checked);
			} else if (flag == 0xfffffffeu)
				civ3::the_tutorial().set_on(civ3::game_state, prefs->box(i)->any_checked());
		}
		civ3::scroll_speed() = static_cast<uint32_t>(prefs->animation_speed);
		const int32_t main = civ3::ftol(prefs->main_volume);
		prefs->saved_main_volume = main;
		prefs->saved_effects_volume = civ3::ftol(prefs->sound_volume);
		prefs->saved_music_volume = civ3::ftol(prefs->music_volume);
		civ3::main_volume_setting() = static_cast<uint32_t>(main);
		civ3::music_volume_setting() = static_cast<uint32_t>(civ3::ftol(prefs->music_volume));
		civ3::sound_volume_setting() = static_cast<uint32_t>(civ3::ftol(prefs->sound_volume));
		civ3::prefs::write_setup(civ3::game_state);
	} else {
		prefs->animation_speed = static_cast<int32_t>(civ3::scroll_speed());
		const double main = static_cast<double>(static_cast<int32_t>(civ3::main_volume_setting()));
		prefs->main_volume = main;
		prefs->main_slider.set_position(civ3::ftol(main));
		const int32_t effects = prefs->saved_effects_volume;
		prefs->sound_volume = static_cast<double>(effects);
		prefs->effects_slider.set_position(effects);
		const double effect_volume = static_cast<double>(effects) * prefs->main_fraction;
		civ3::the_sound_wave_manager().mixer_set_volume(1, static_cast<uint32_t>(civ3::ftol(effect_volume)));
		prefs->music_volume = static_cast<double>(static_cast<int32_t>(civ3::music_volume_setting()));
		const int32_t music = prefs->saved_music_volume;
		prefs->music_slider.set_position(music);
		const double music_volume = static_cast<double>(music) * prefs->main_fraction;
		the_sound_wave_manager().mixer_set_volume(0, static_cast<uint32_t>(civ3::ftol(music_volume)));
		const bool old_effects = prefs->old_effects;
		if (old_effects != prefs->effects_box()->any_checked()) {
			if (old_effects) the_sound_wave_manager().mixer_enable(1);
			else the_sound_wave_manager().mixer_disable(1);
			prefs->enable_effects(old_effects, true);
		}
		const bool old_music = prefs->old_music;
		if (old_music != prefs->music_box()->any_checked())
			prefs->enable_music(old_music, true);
	}
	prefs->background.release();
	for (uint32_t i = 0; i < 33; ++i) prefs->box(i)->reset_control();
	prefs->ok_button.reset();
	prefs->cancel_button.reset();
	remaster_button = {};
	prefs->main_slider.reset_bar();
	prefs->effects_slider.reset_bar();
	prefs->music_slider.reset_bar();
	return prefs->Form::reset_form();
}
namespace {
const char* preference_label(uint32_t offset) {
	return static_cast<const char*>(civ3::the_text_buffer().check_ptr(civ3::text_labels()[offset / sizeof(uint32_t)]));
}
void preference_button(civ3::Button* button, civ3::Sprite (&sprites)[3], int32_t id, int32_t x, int32_t y, civ3::Window* parent, uint32_t label) {
	civ3::Sprite* image = &sprites[0];
	button->create_button(nullptr, id, x, y, image->width, image->height, parent, 0);
	for (uint32_t i = 0; i < 3; ++i) button->images[i] = &sprites[i];
	button->set_tooltip(preference_label(label));
	button->unknown_630 = 0;
	button->close();
}
void preference_slider(civ3::ScrollBar* slider, civ3::AudioPreferences* prefs, int32_t x, int32_t y, uint32_t id) {
	slider->create(x, y, 0x196, 0x14, static_cast<civ3::Window*>(prefs), static_cast<int32_t>(id), 0);
	slider->colors[1] = &civ3::art_assets::slider_track_sprite();
	slider->set_range(0, 127);
}
}
// The preferences screen made from the game's flags and volumes and run
// until it closes (slot 0x110).
void civ3::AudioPreferences::run_prefs() {
	AudioPreferences* prefs = this;

	ZeroFilled<Surface> surface_storage;
	Surface* surface = surface_storage.get();
	surface->Surface::init(civ3::the_scenario().screen_width, civ3::the_scenario().screen_height, 0, 1, 0, 0);
	char* const file = civ3::the_scenario().resolve(civ3::game_state, ::source_literals::str_preferences_background.ptr(), true);
	surface->Surface::read_pcx(file, nullptr, 0, 0x100, 1);
	engine::WindowSurface* canvas = static_cast<engine::WindowSurface*>(surface->jgl_surface);
	const uint32_t height = canvas ? canvas->get_height() : 0;
	engine::WindowSurface* current_canvas = static_cast<engine::WindowSurface*>(surface->jgl_surface);
	const uint32_t width = current_canvas ? current_canvas->get_width() : 0;
	prefs->background.copy_surface(surface, 0, 0, static_cast<int32_t>(width), static_cast<int32_t>(height), 1, 1);
	surface->Surface::release_surface();
	const uint32_t flags = civ3::the_game().preferences;
	prefs->all = (flags & 12) == 12;
	prefs->effects = prefs->old_effects = (flags & 4) != 0;
	prefs->music = prefs->old_music = (flags & 8) != 0;
	prefs->accepted = 0;
	const int32_t x = (static_cast<int32_t>(civ3::the_scenario().screen_width) - prefs->background.width) / 2;
	const int32_t y = (static_cast<int32_t>(civ3::the_scenario().screen_height) - prefs->background.height) / 2;
	UiRect rect_storage{};
	UiRect* rect = &rect_storage;
	rect->left = rect->top = 0;
	rect->right = static_cast<int32_t>(civ3::the_scenario().screen_width);
	rect->bottom = static_cast<int32_t>(civ3::the_scenario().screen_height);
	if (!prefs->Form::set_rect(rect, nullptr, 0, nullptr, nullptr, nullptr)) {
		prefs->Form::clear(0x80000000u);
		Sprite* checkbox_image = &civ3::check_box_sprites()[0];
		for (uint32_t i = 0; i < 33; ++i) {
			civ3::CheckBox* box = prefs->box(i);
			const int32_t bx = x + preference_box_x.get()[i];
			const int32_t by = y + preference_box_y.get()[i];
			box->reset_control();
			civ3::ui::list_part_set_bounds(box->base(), bx - 2, by - 3, checkbox_image->width, checkbox_image->height, 0);
			const uint32_t bit = preference_flags.get()[i];
			box->set_text(::civ3::source_literals::str_none.ptr(), static_cast<int32_t>(bit), 1);
			box->base()->attach_to(prefs->window(), bx - 1, by - 3, 0x1000120);
			box->window()->open(0);
			uint32_t checked;
			if (bit == 0xfffffffeu) checked = static_cast<uint8_t>(civ3::net::is_multiplayer()) ? 0 :
				civ3::the_tutorial().on;
			else if (bit == 12) checked = (civ3::the_game().preferences & 12) == 12;
			else checked = (bit & civ3::the_game().preferences) != 0;
			box->set_checked(checked != 0);
			box->window()->refresh();
			box->window()->event_hooks[3] = &civ3::interface_sounds()[13];
		}
		preference_button(&prefs->ok_button, civ3::ok_button_sprites(), 0, x + 0x3c0, y + 0x2da, prefs->window(), 0xb84);
		preference_button(&prefs->cancel_button, civ3::close_button_sprites(), -1, x + 0x3de, y + 0x2da, prefs->window(), 0x378);
		remaster_button = {};
		civ3::ui::scroll_bar_defaults_large();
		preference_slider(&prefs->main_slider, prefs, x + 0x104, y + 0x228, 2);
		prefs->main_volume = static_cast<double>(static_cast<int32_t>(civ3::main_volume_setting()));
		prefs->main_slider.set_position(civ3::ftol(prefs->main_volume));
		prefs->saved_main_volume = civ3::ftol(prefs->main_volume);
		prefs->main_fraction = static_cast<double>(static_cast<int32_t>(civ3::main_volume_setting())) /
			static_cast<double>(prefs->main_slider.maximum);
		prefs->main_slider.open(0);
		preference_slider(&prefs->music_slider, prefs, x + 0x104, y + 0x246, 1);
		prefs->music_volume = static_cast<double>(static_cast<int32_t>(civ3::music_volume_setting()));
		prefs->music_slider.set_position(civ3::ftol(prefs->music_volume));
		prefs->saved_music_volume = civ3::ftol(prefs->music_volume);
		civ3::the_sound_wave_manager().mixer_set_volume(0, static_cast<uint32_t>(civ3::ftol(prefs->music_volume * prefs->main_fraction)));
		prefs->music_slider.open(0);
		preference_slider(&prefs->effects_slider, prefs, x + 0x104, y + 0x264, 0);
		prefs->sound_volume = static_cast<double>(static_cast<int32_t>(civ3::sound_volume_setting()));
		prefs->effects_slider.set_position(civ3::ftol(prefs->sound_volume));
		prefs->saved_effects_volume = civ3::ftol(prefs->sound_volume);
		the_sound_wave_manager().mixer_set_volume(1, static_cast<uint32_t>(civ3::ftol(prefs->main_fraction * prefs->sound_volume)));
		prefs->effects_slider.open(0);
		prefs->animation_speed = static_cast<int32_t>(civ3::scroll_speed());
		civ3::AudioPicker* picker = &prefs->speed_picker;
		Picker* control = picker;
		const int32_t speed = prefs->animation_speed;
		control->add(preference_label(0xc4 + static_cast<uint32_t>(speed) * 4), speed);
		for (uint32_t i = 0; i < 3; ++i)
			if (i != static_cast<uint32_t>(prefs->animation_speed))
				control->add(preference_label(0xc4 + i * 4), static_cast<int32_t>(i));
		picker->owner = prefs;
		picker->count = 3;
		picker->x = x + 0x2cf;
		picker->y = y + 0xe0;
		picker->width = 0x96;
		picker->height = 100;
		control->create(picker->x, picker->y, 0x96, 100, prefs->window(), 0);
		DrawingFont* window_font = ui::font_get(14, 0);
		civ3::ui::list_part_set_fonts(control->drop()->box()->base(), window_font, nullptr, nullptr);
		DrawingFont* surface_font = ui::font_get(14, 0);
		picker->surface()->Surface::set_font(surface_font, nullptr, nullptr, nullptr);
		picker->reset();
		civ3::ui::window_open(prefs->window(), 0);
		prefs->ok_button.open(0);
		prefs->cancel_button.open(0);
		civ3::ui::close_popups(false);
		prefs->window()->run(0, 0, 0);
	}
}
uint32_t civ3::AudioPreferences::scrolled(uint32_t id, int32_t scroll_position) {
	AudioPreferences* prefs = this;
	const double position = scroll_position;
	const auto volume = [&](double a, double b) {
		return static_cast<uint32_t>(civ3::ftol(a * b));
	};
	const auto set_volume = [&](uint32_t kind, uint32_t value) {
		return civ3::the_sound_wave_manager().mixer_set_volume(kind, value);
	};
	switch (id) {
	case 0:
		prefs->sound_volume = position;
		return set_volume(1, volume(position, prefs->main_fraction));
	case 1:
		prefs->music_volume = position;
		return set_volume(0, volume(position, prefs->main_fraction));
	case 2: {
		const double maximum = static_cast<double>(prefs->main_slider.maximum);
		prefs->main_fraction = position / maximum;
		set_volume(1, volume(prefs->main_fraction, prefs->sound_volume));
		set_volume(0, volume(prefs->music_volume, prefs->main_fraction));
		prefs->main_volume = position;
		return static_cast<uint32_t>(std::bit_cast<uint64_t>(position));
	}
	case 3: prefs->animation_speed = scroll_position; return id;
	default: return id;
	}
}

uint32_t civ3::ui::preferences_speed_open(civ3::AudioPicker* picker) {
	Picker* control = picker;
	ListBox* drop = control->drop()->box();
	ListBoxBase* list = drop->base();
	list->rows.clear_names();
	list->selected = 0;
	drop->top = 0;
	drop->lines = 0;
	const auto speed = [&] { return static_cast<uint32_t>(picker->owner->animation_speed); };
	const auto add = [&](uint32_t k) {
		control->add(preference_label(0xc4 + 4 * k), static_cast<int32_t>(k));
	};
	add(speed());
	for (uint32_t k = 0; k < 3; ++k)
		if (k != speed()) add(k);
	Surface* surface = picker->surface();
	const auto picture_height = [&]() -> int32_t {
		engine::WindowSurface* jgl = static_cast<engine::WindowSurface*>(surface->jgl_surface);
		return jgl ? static_cast<int32_t>(jgl->get_height()) : 0;
	};
	const int32_t low = picture_height() + 0x39;
	const int32_t high = picture_height() + 0x156;
	const int32_t height = picture_height() + (low < high ? 0x39 : 0x156);
	control->create(picker->x, picker->y, picker->width, static_cast<uint32_t>(height), picker->owner->window(), 0);
	ui::list_part_set_fonts(list, ui::font_get(14, 0), nullptr, nullptr);
	DrawingFont* absent(0);
	surface->Surface::set_font(ui::font_get(14, 0), absent, absent, absent);
	picker->open_list();
	picker->reset();
	picker->select(static_cast<int32_t>(speed()));
	return civ3::game::play_sound_effect(civ3::game_state, 0x27);
}
uint32_t civ3::ui::preferences_speed_picked(civ3::AudioPicker* picker) {
	AudioPreferences* prefs = picker->owner;
	const int32_t chosen = picker->chosen;
	if (chosen != prefs->animation_speed && chosen != -1) {
		prefs->animation_speed = chosen;
		prefs->window()->refresh();
	}
	civ3::game::play_sound_effect(civ3::game_state, 0x1b);
	return (picker->reset(), 0u);
}
uint32_t civ3::AudioPreferences::command(const int32_t command) {
	AudioPreferences* prefs = this;
	if (command == 0 || command == -1) {
		prefs->accepted = command == 0;
		prefs->window()->close();
	}
	return 0;
}
void civ3::AudioPreferences::mouse_move(uint32_t x, uint32_t y) {
	const bool over = in_rect(remaster_button_rect(this), static_cast<int32_t>(x), static_cast<int32_t>(y));
	if (over == remaster_button.hovered) return;
	remaster_button.hovered = over;
	if (!over) remaster_button.pressed = false;
	draw_remaster_button(this);
	civ3::UiRect rect = remaster_button_rect(this);
	Form::blit_rect(&rect);
}
void civ3::AudioPreferences::input_leave(int32_t, int32_t) {
	if (!remaster_button.hovered && !remaster_button.pressed) return;
	remaster_button = {};
	draw_remaster_button(this);
	civ3::UiRect rect = remaster_button_rect(this);
	Form::blit_rect(&rect);
}
uint32_t civ3::AudioPreferences::left_button_down(int32_t x, int32_t y) {
	if (!in_rect(remaster_button_rect(this), x, y)) return 0;
	remaster_button.hovered = true;
	remaster_button.pressed = true;
	draw_remaster_button(this);
	civ3::UiRect rect = remaster_button_rect(this);
	Form::blit_rect(&rect);
	return 0;
}
uint32_t civ3::AudioPreferences::left_button_up(int32_t x, int32_t y) {
	const bool was_pressed = remaster_button.pressed;
	remaster_button.pressed = false;
	const bool over = in_rect(remaster_button_rect(this), x, y);
	remaster_button.hovered = over;
	if (was_pressed) {
		draw_remaster_button(this);
		civ3::UiRect rect = remaster_button_rect(this);
		Form::blit_rect(&rect);
		if (over) {
			remaster_button = {};
			civ3::ui::remaster_settings_show();
		}
	}
	return 0;
}
uint32_t civ3::AudioPreferences::on_key(uint32_t, const uint32_t key) {
	AudioPreferences* prefs = this;
	if (key == 13 || key == 27) {
		prefs->accepted = key == 13;
		prefs->window()->close();
	}
	return 1;
}
void civ3::AudioPreferences::delete_instance(uint32_t a0) {
	AudioPreferences* prefs = this;
	uint32_t flags = a0;
	prefs->~AudioPreferences();
	if (flags & 1) crt::operator_delete(prefs);
}
// The same deleting destructor through the form's surface (slot 0xc).
void civ3::AudioPreferences::delete_owned(uint32_t a0) {
	Surface* surface = static_cast<civ3::Surface*>(this);
	AudioPreferences::from_surface(surface)->AudioPreferences::delete_instance(a0);
}
namespace {
void preference_text(civ3::Surface* surface, uint32_t label, int32_t x, int32_t y, bool center = false) {
	const char* const text = preference_label(label);
	if (!text) return;
	const int32_t n = static_cast<int32_t>(civ3::cstr::view(text).size());
	if (center) surface->Surface::draw_text_centered_at(text, x, y, n);
	else surface->Surface::draw_text(text, x, y, n);
}
void preference_font(civ3::Surface* surface, int32_t size) {
	civ3::DrawingFont* font = civ3::ui::font_get(size, 0);
	civ3::DrawingFont* absent(0);
	surface->Surface::set_font(font, absent, absent, absent);
}
}

uint32_t civ3::AudioPreferences::paint_prefs() {
	AudioPreferences* prefs = this;
	const int32_t x = (static_cast<int32_t>(civ3::the_scenario().screen_width) - prefs->background.width) / 2;
	const int32_t y = (static_cast<int32_t>(civ3::the_scenario().screen_height) - prefs->background.height) / 2;
	Surface* surface = prefs;
	prefs->background.draw(surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y), nullptr);
	surface->Surface::set_style0(0x80000000u, 0xffffffffu, 2, 2);
	preference_font(surface, 24);
	preference_text(surface, 0xb88, x + 0x200, y + 0x1e, true);
	preference_font(surface, 20);
	preference_text(surface, 0xb8c, x + 0x64, y + 0x73);
	preference_text(surface, 0xb90, x + 0x64, y + 0x13d);
	preference_text(surface, 0xb94, x + 0x64, y + 0x20d);
	preference_font(surface, 14);
	::civ3::JglSurface* canvas = prefs->speed_picker.surface()->jgl_surface;
	const uint32_t width = canvas ? canvas->get_width() : 0;
	const char* const animation_speed = preference_label(0xafc);
	if (animation_speed) surface->Surface::draw_text_centered(animation_speed, static_cast<uint32_t>(x + 0x2cf), static_cast<uint32_t>(y + 0xd0), width, static_cast<int32_t>(civ3::cstr::view(animation_speed).size()));
	for (uint32_t i = 0; i < 33; ++i) {
		preference_text(surface, 0xb00 + i * 4, x + preference_box_x.get()[i] + 20, y + preference_box_y.get()[i]);
		prefs->box(i)->window()->refresh();
	}
	prefs->effects_slider.refresh();
	prefs->music_slider.refresh();
	draw_remaster_button(prefs);
	return prefs->main_slider.refresh();
}
