// The splash of a wonder built (civ3/include/civ3/ui/wonder_splash.h): its
// window made and run, and its key, buttons, idle and pointer.

#include "civ3/image_strings.h"
#include "civ3/engine/snippets.h"
#include "civ3/net/screens.h"
#include "civ3/ui/wonder_splash.h"
#include "civ3/text.h"
#include "civ3/globals.h"
#include "civ3/game/city.h"
#include "civ3/engine/files.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/text.h"
#include "civ3/game/audio.h"
#include "civ3/ui/error_message.h"
#include "civ3/source_literals.h"
#include "civ3/game/biq/government.h"
#include "civ3/ui/aerial_view.h"
#include "civ3/ui/controls.h"
#include "civ3/exe_names.h"
#include "platform/timer.h"
#include "platform/cp1252.h"
#include "civ3/net/poll.h"
#include "civ3/game/biq/building.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/state.h"
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_won_splash, "WON_SPLASH_");
CIV3_STRING(str_wonder_background, "art\\wonder splash\\wonderBackground.pcx");
CIV3_STRING(str_wonders_eye, "art\\interface\\wondersEye.pcx");
CIV3_STRING(str_wondersplash, "WONDERSPLASH");

} // namespace source_literals
} // namespace

namespace {

constexpr uint32_t none = 0xFFFFFFFFu;
constexpr uint32_t sprite_size = sizeof(civ3::Sprite);
// The window's style, the eye's three frames on wondersEye.pcx (0x42 by
// 0x30, from y 1 in steps of 0x30) and the splash's sound.
constexpr uint32_t splash_style = 0x1000020, eye_width = 0x42, eye_height = 0x30, splash_sound = 0x28;
constexpr int32_t splash_w = 0x400, splash_h = 0x300;
constexpr uint32_t line_size = 0x104;

} // namespace

// The splash of wonder `building` built in `city`: a window of 1024 by 768 in
// the middle of the screen, of the background picture, the wonder's icon
// (PediaIcons.txt's WON_SPLASH_<its civilopedia key>, an error where it has
// none), the WONDERSPLASH text of the script with the owner's leader's
// title, the city's and the wonder's names, and the eye's and Close's
// buttons; the map centred on the city, the sound played, the window run.
// The surface, the text reader and the line's buffer are at their places in
// the original's frame.
void civ3::WonderSplash::play(int32_t building, City* city) {
	WonderSplash* self = this;

	ZeroFilled<Surface> surface_storage;
	Surface* surface = surface_storage.get();
	ZeroFilled<TextReader> reader_storage;
	TextReader* reader = reader_storage.get();
	civ3::FixedString<line_size> line{};
	const auto resolve = [&](const char* name) {
		return the_scenario().resolve(civ3::game_state, static_cast<const char*>(name), true);
	};
	// The sprite of the whole surface, as its jgl surface's size gives it,
	// none without one; the original reads the jgl surface again before the
	// width.
	const auto whole = [&](Sprite* sprite) {
		uint32_t width = 0, height = 0;
		if (surface->jgl_surface) {
			height = drawing_surface(surface)->get_height();
			if (surface->jgl_surface) width = drawing_surface(surface)->get_width();
		}
		sprite->copy_surface(surface, 0, 0, static_cast<int32_t>(width), static_cast<int32_t>(height), 1, 1);
	};
	const auto new_sprite = [&] {
		Sprite* at(static_cast<Sprite*>(crt::operator_new(sprite_size)));
		return at ? new (at) civ3::Sprite : nullptr;
	};
	const int32_t sw = civ3::the_scenario().screen_width, sh = civ3::the_scenario().screen_height;
	self->Form::create((sw - splash_w) / 2, (sh - splash_h) / 2, splash_w, splash_h, nullptr, splash_style, static_cast<civ3::Window*>(&civ3::the_main_screen()), nullptr, nullptr);
	self->city = city;
	self->building = building;
	self->fade = 0.0f;
	self->faded = 0;
	self->city_cursor_set = 0;
	surface->Surface::read_pcx(resolve(::source_literals::str_wonder_background.ptr()), nullptr, 0, 0x100, 1);
	self->background = new_sprite();
	whole(self->background);
	reader->init(0x820);
	// The icon's key: WON_SPLASH_ and the wonder's civilopedia entry.
	line[0] = 0;
	line.append((::source_literals::str_won_splash.ptr()));
	line.append(civ3::scenario::building(civ3::game_state, building)->civilopedia);
	self->picture = 0;
	if (static_cast<uint32_t>(reader->open(resolve(::civ3::source_literals::str_pedia_icons.ptr()), line.ptr())) == 0) {
		line[0] = 0;
		char* const text = reader->read_line();
		platform::cp1252::copy_bounded(civ3::host_buffer(line.ptr()), civ3::host_text(text), line_size);
		if (surface->Surface::read_pcx(resolve(line.ptr()), nullptr, 0, 0x100, 1) == 0) {
			self->picture = new_sprite();
			whole(self->picture);
		}
	} else {
		civ3::engine::text_param_string(0, resolve(::civ3::source_literals::str_pedia_icons.ptr()), static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::engine::text_param_string(1, line.ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::ui::error_message(::civ3::source_literals::str_pedia_icons_missing_entry.ptr(), 1);
	}
	const int32_t own = city->owner;
	const int32_t government = civ3::player(civ3::game_state, own)->government;
	const int32_t gender = player(civ3::game_state, own)->leader_gender(civ3::game_state);
	char* const title = civ3::biq::government::leader_title(civ3::game_state, &leader_titles(), government, static_cast<int32_t>(gender));
	civ3::engine::text_param_string(0, title, static_cast<int32_t>(none), static_cast<int32_t>(none));
	civ3::engine::text_param_string(1, city->name.ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
	const uint32_t kind = civ3::biq::building::civilopedia_kind(civ3::game_state, static_cast<uint32_t>(building));
	const uint32_t link = static_cast<uint32_t>(the_civilopedia().linked_entry(building, static_cast<int32_t>(kind)));
	civ3::engine::text_param_link(0, civ3::scenario::building(civ3::game_state, building)->name.ptr(), static_cast<int32_t>(link));
	char* const script = resolve(civ3::image_strings::script_file());
	if (static_cast<uint32_t>(reader->open(script, ::source_literals::str_wondersplash.ptr())) == 0) {
		line[0] = 0;
		char* const text = reader->read_line();
		platform::cp1252::copy_bounded(civ3::host_buffer(line.ptr()), civ3::host_text(text), line_size);
		civ3::temp_str()[0] = 0;
	}
	civ3::engine::process_text_snippet(line.ptr(), civ3::temp_str().ptr());
	self->text[0] = 0;
	self->text.append(civ3::temp_str());
	surface->Surface::read_pcx(resolve(::source_literals::str_wonders_eye.ptr()), nullptr, 0, 0x100, 2);
	for (uint32_t k = 0; k < 3; ++k)
		self->eye[k].from_surface(surface, 1, 1 + k * eye_height, eye_width, eye_height, 1, 1);
	civ3::the_main_screen().center_on(int32_t{city->x}, int32_t{city->y}, 0, 0, 0);
	// Each button made the size of a sprite, its three pictures from
	// `first`, hidden until the window is open.
	const auto make_button = [&](Button* button, int32_t id, int32_t x, int32_t y, Sprite* size, Sprite (&images)[3]) {
		button->create_button(nullptr, id, x, y, size->width, size->height, self, 0);
		for (uint32_t k = 0; k < 3; ++k) button->images[k] = &images[k];
		button->close();
	};
	make_button(&self->eye_button, 0, 0x288, 0x21a, &wonder_splash_eye_sprite(), self->eye);
	auto& close_images = close_button_sprites();
	make_button(&self->close_button, 1, 0x2a6, 0x26c, &close_images[0], close_images);
	self->fade_started = platform::timer::milliseconds();
	civ3::game::play_sound_effect(civ3::game_state, splash_sound);
	civ3::ui::window_open(self, 0);
	if (civ3::the_scenario().game_setup.unknown_1a72) {
		self->eye_button.close();
	} else {
		self->eye_button.open(0);
	}
	self->close_button.open(0);
	ui::close_popups(false);
	self->run(0, 0, 0);
}

namespace civ3::ui {

namespace {

// The splash's pictures deleted (the icon's, then the background's), the
// window closed, its slot 0x114 called and the cursor put back.
void close_splash(WonderSplash* self) {
	for (Sprite** picture : {&self->picture, &self->background}) {
		if (!*picture) continue;
		(*picture)->delete_with(1);
		*picture = nullptr;
	}
	self->close();
	self->end_modal();
	self->Form::reset_form();
}

bool in_movie(WonderSplash* self, int32_t x, int32_t y) {
	UiRect* movie = &self->movie;
	return movie->left <= x && x <= movie->right && y <= movie->bottom && movie->top <= y;
}

} // namespace

} // namespace civ3::ui

// Its key (slot 0x8c): Escape closes it with sound 1, and Enter with sound
// 0; where the start-up's byte 0x1a72 is set Enter closes it with both, the
// second finding nothing left to delete.
int32_t civ3::WonderSplash::on_key(uint32_t, int32_t key) {
	WonderSplash* self = this;
	if (key == 0x1b || (key == 0xd && civ3::the_scenario().game_setup.unknown_1a72)) {
		civ3::game::play_sound_effect(civ3::game_state, 1);
		ui::close_splash(self);
	}
	if (key == 0xd) {
		civ3::game::play_sound_effect(civ3::game_state, 0);
		ui::close_splash(self);
	}
	return 1;
}

// Its button (slot 0xd4): the eye's (0) opens the city's view with sound 7;
// either closes it.
void civ3::WonderSplash::button(int32_t id) {
	WonderSplash* self = this;
	if (id == 0) {
		civ3::game::play_sound_effect(civ3::game_state, 7);
		civ3::the_aerial_view().open_on(self->city);
	}
	ui::close_splash(self);
}

// Its idle (slot 0x118): the network polled, and the picture's fade stepped
// and the window refreshed each 80 ms until the fade is done.
int32_t civ3::WonderSplash::idle() {
	WonderSplash* self = this;
	civ3::net::poll();
	if (!self->faded &&
	    platform::timer::milliseconds() - self->fade_started > 0x50) {
		const float fade = self->fade;
		self->fade = static_cast<float>(static_cast<double>(fade) + 0.0625);
		self->refresh();
		self->fade_started = platform::timer::milliseconds();
	}
	return 1;
}

// The pointer's move (slot 0x6c): the city cursor over the movie where the
// preferences' 0x80000 has it, the arrow off it.
void civ3::WonderSplash::move(int32_t x, int32_t y) {
	WonderSplash* self = this;
	if (ui::in_movie(self, x, y)) {
		if (!(the_game().preferences & 0x80000) || self->city_cursor_set) return;
		self->Window::set_cursor_image(&the_city_cursor(), city_cursor_x(), city_cursor_y());
		self->city_cursor_set = 1;
		return;
	}
	if (!self->city_cursor_set) return;
	self->Window::set_cursor(0x7f00);
	self->city_cursor_set = 0;
}

// A click (slots 0x74 and 0x80) on the movie: the wonder's Civilopedia page.
void civ3::WonderSplash::click(int32_t x, int32_t y) {
	WonderSplash* self = this;
	if (!ui::in_movie(self, x, y)) return;
	const uint32_t building = self->building;
	const uint32_t kind = civ3::biq::building::civilopedia_kind(civ3::game_state, building);
	const uint32_t link = static_cast<uint32_t>(the_civilopedia().linked_entry(static_cast<int32_t>(building), static_cast<int32_t>(kind)));
	the_civilopedia().show_entry(static_cast<int32_t>(link), 1);
}

