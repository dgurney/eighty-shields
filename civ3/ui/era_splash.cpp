// The splash of a new era (civ3/include/civ3/ui/era_splash.h).

#include "civ3/game/unit_state.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/frame_draw.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/ui/popup.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/game/audio.h"
#include "civ3/ui/native/error_message.h"
#include "civ3/image_strings.h"
#include "civ3/engine/files.h"
#include "civ3/game/labels.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/native/era_splash.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/native/radio_list.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_era_splash_prefix, "ERA_SPLASH_");
CIV3_STRING(str_tech_new_era, "TECH_NEW_ERA");

} // namespace source_literals
} // namespace

#include "platform/timer.h"
#include "civ3/net/poll.h"
#include "civ3/ui/era_splash.h"

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/era.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/radio_list.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/controls.h"

#include <cstring>

namespace civ3::ui {

namespace {

CIV3_GLOBAL(close_button_sprites_art, close_button_sprites, civ3::embed<civ3::Sprite>[3]);
CIV3_GLOBAL(ok_button_sprites_art, ok_button_sprites, civ3::embed<civ3::Sprite>[3]);
CIV3_GLOBAL(radio_button_sprites_art, radio_button_sprites, civ3::embed<civ3::Sprite>[3]);

CIV3_GLOBAL(popup_border, popup_frame, civ3::SurfaceFrame);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The science advisor, which choice 0 opens.
constexpr uint32_t science_advisor = 5;
// The keys that close it and take the choice.
constexpr int32_t key_escape = 0x1b, key_return = 0xd;
// The fade's step and its end, and the next picture's share's bounds.
constexpr double fade_step = 0.0625, fade_end = 0.0, share_most = 0.9375;

// lstrcpynA's: at most n - 1 bytes, and a NUL after them.
void copy_line(const Bytes& to, const Bytes& from, uint32_t n) {
	uint32_t k = 0;
	for (; k + 1 < n; ++k) {
		const uint8_t byte = from.at<uint8_t>(k);
		if (!byte) break;
		to.at<uint8_t>(k) = byte;
	}
	to.at<uint8_t>(k) = 0;
}

void delete_sprite(Ptr<Sprite> picture) {
	if (const Sprite sprite = *picture) {
		sprite.delete_with(1u);
		picture = nullptr;
	}
}

// The choice taken: the science advisor (choice 0) sets the screen
// player's research to its era's free tech and opens the advisor; the
// global splash's pictures go and it closes.
void take(bool advisor) {
	if (advisor) {
		const Player p = player(u32(the_main_screen().screen_player()));
		const int32_t tech = players::era_free_tech(p, true);
		const Player again = player(u32(the_main_screen().screen_player()));
		players::set_research(again, tech);
		civ3::ui::advisors_open(civ3::the_advisors(), static_cast<int32_t>(science_advisor));
	}
	const EraSplash g = the_era_splash();
	delete_sprite(g.next_picture());
	delete_sprite(g.picture());
	g.form().window().close();
	g.form().window().end_modal();
}
void take_and_clear(bool advisor) {
	take(advisor);
	civ3::engine::form_reset(the_era_splash().form());
}
bool advisor_chosen(EraSplash self) {
	const RadioList list = self.choices();
	return static_cast<uint32_t>(civ3::ui::list_box_selected_id(list.base())) == 0;
}

// A picture read into the surface and copied into a new sprite, put at
// `at`; whether it was read.
bool picture(Surface surface, gaddr<const char> name, Ptr<Sprite> at) {
	const gaddr<char> path = paths::scenario_resolve(the_scenario(), name, true);
	if (engine::pcx_read(surface, path, civ3::Palette::none(), 0, 0x100, 1)) return false;
	const Sprite sprite = Sprite(crt::operator_new(sizeof(SpriteLayout)).as<Sprite>());
	at = sprite ? engine::sprite_construct(sprite) : sprite;
	int32_t w = 0, h = 0;
	if (const JglSurface drawing(surface.jgl_surface()); drawing) {
		h = drawing.height();
		if (const JglSurface again(surface.jgl_surface()); again) w = again.width();
	}
	engine::sprite_copy_surface(*at, surface, 0, 0, w, h, 1, 1);
	return true;
}

} // namespace

void era_splash_show(EraSplash self, int32_t era) {

	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<char[0x104]> name_storage{};
	const Bytes name = civ3::bytes_of(civ3::local_view<char[0x104]>(name_storage));
	civ3::storage_t<char[0x104]> first_path_storage{};
	const Bytes first_path = civ3::bytes_of(civ3::local_view<char[0x104]>(first_path_storage));
	civ3::storage_t<char[16]> number_storage{};
	const Bytes number = civ3::bytes_of(civ3::local_view<char[16]>(number_storage));
	engine::text_reader_construct(reader);
	engine::surface_construct(surface);
	self.era() = era - 1;
	self.faded() = 0;
	self.alpha() = 1.0f;
	const int32_t sw = civ3::the_scenario().screen_width(), sh = civ3::the_scenario().screen_height();
	civ3::engine::window_create(self.form(), (sw - 0x29e) / 2, (sh - 0x280) / 2, 0x29e, 0x280, nullptr, 0x1000020, civ3::the_main_screen().as<civ3::Window>(), civ3::Window(0), civ3::engine::WindowFrameMetrics(0));
	const Surface canvas = self.form().surface();
	const JglSurface drawing(canvas.jgl_surface());
	const Clip bounds = drawing ? drawing.bounds() : Clip(0);
	engine::surface_draw_sprite_frame(canvas, bounds, popup_border());
	engine::text_reader_init(reader, 0x820);

	const Scenario scenario = the_scenario();
	const auto key_of = [&](int32_t k) {
		name.at<uint8_t>(0) = 0;
		name.strcpy(Bytes(::source_literals::str_era_splash_prefix.ptr()));
		name.strcat(civ3::bytes_of(scenario.eras()[u32(k)].civilopedia_entry()));
	};
	const auto icons = [&] {
		return paths::scenario_resolve(scenario, civ3::source_literals::str_pedia_icons.ptr(), true).as<const char>();
	};
	const auto read_name = [&] {
		name.at<uint8_t>(0) = 0;
		copy_line(name, Bytes(engine::text_reader_read_line(reader)), 0x104);
	};
	key_of(era - 1);
	self.next_picture() = nullptr;
	self.picture() = nullptr;
	const gaddr<const char> first = icons();
	if (engine::text_reader_open(reader, first, name.ptr<const char>())) {
		engine::text_param_string(0, icons(), -1, -1);
		engine::text_param_string(1, name.ptr<const char>(), -1, -1);
		ui::error_message(civ3::source_literals::str_pedia_icons_missing_entry.ptr(), 1);
	} else {
		read_name();
		copy_line(first_path, name, 0x104);
		picture(surface, name.ptr<const char>(), self.picture());
		bool next = false;
		if (era < scenario.era_count()) {
			key_of(era);
			if (!engine::text_reader_open(reader, icons(), name.ptr<const char>())) {
				read_name();
				next = picture(surface, name.ptr<const char>(), self.next_picture());
			}
		}
		if (!next) {
			// Use the current era's picture again when the next one is unavailable.
			name.at<uint8_t>(0) = 0;
			copy_line(name, first_path, 0x104);
			picture(surface, name.ptr<const char>(), self.next_picture());
		}
	}

	// The text: the screen player's title and era, the script's
	// TECH_NEW_ERA1 or 2.
	const int32_t s = civ3::the_main_screen().screen_player();
	const Player p = player(u32(s));
	const int32_t gov = p.government();
	const int32_t gender = players::leader_gender(p);
	const gaddr<char> title = biq::government::leader_title(leader_titles().ptr(), gov, gender);
	engine::text_param_string(0u, title.as<const char>(), -1, -1);
	const int32_t own_era = player(u32(the_main_screen().screen_player())).era();
	const gaddr<char> era_name = biq::researcher_name(scenario, u32(own_era));
	engine::text_param_string(1u, era_name.as<const char>(), -1, -1);
	const Bytes text = civ3::bytes_of(temp_str());
	text.at<uint8_t>(0) = 0;
	text.strcpy(Bytes(::source_literals::str_tech_new_era.ptr()));
	const int32_t r = static_cast<int32_t>(crt::rand()) % 2;
	crt::write_decimal(number.ptr().as<char>(), (r & 0xffff) + 1);
	text.strcat(number);
	const gaddr<const char> script = paths::scenario_resolve(scenario, civ3::image_strings::script_file().get(), true).as<const char>();
	if (!engine::text_reader_open(reader, script, text.ptr<const char>())) {
		read_name();
		text.at<uint8_t>(0) = 0;
	}
	engine::process_text_snippet(name.ptr<const char>(), text.ptr<char>());
	self.text().bytes()[0].set(0);
	civ3::bytes_of(self.text()).strcpy(text);

	// The choices: the science advisor's label and the other's.
	const RadioList list = self.choices();
	ui::radio_list_reset(list);
	ui::list_part_set_bounds(list.base(), 0xf, 0x22b, 0x118, 0x50, 0);
	const auto label = [&](uint32_t at) {
		civ3::temp_str().bytes()[0] = 0;
		const gaddr<char> text = civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), gaddr<const char>(text_labels()[at / 4].get()));
		civ3::bytes_of(temp_str()).strcpy(Bytes(text));
	};
	label(0x2c0);
	civ3::ui::choice_list_add(list.base(), civ3::temp_str().ptr(), 0);
	label(0x2bc);
	civ3::ui::choice_list_add(list.base(), civ3::temp_str().ptr(), 1);
	const Array<Sprite, 3> radio_sprites = radio_button_sprites_art();
	list.images()[0] = radio_sprites[0];
	list.images()[1] = radio_sprites[2];
	list.images()[2] = radio_sprites[1];
	civ3::ui::list_part_select_id(list.base(), 1);
	list.on_choice() = civ3::code_of<&era_splash_answer>();
	list.base().attach_to(self.form().window(), 0xf, 0x22b, 0x20);
	list.window().window().close();

	// The buttons, OK (0) and close (1), with their sprites.
	const auto button = [&](Button control, int32_t id, int32_t x, const Array<Sprite, 3>& sprites) {
		const Sprite normal = sprites[0];
		ui::button_create(control, gaddr<const char>(nullptr), id, x, 0x262, normal.width(), normal.height(), self.ptr(), 0);
		for (uint32_t i = 0; i < 3; ++i) control.images()[i] = sprites[i];
		control.control().form().window().close();
	};
	button(self.ok(), 0, 0x26c, ok_button_sprites_art());
	button(self.close(), 1, 0x285, close_button_sprites_art());

	self.last_step() = platform::timer::milliseconds();
	self.opened() = platform::timer::milliseconds();
	civ3::game::play_sound_effect(0x28);
	civ3::ui::window_open(self.form().window(), 0);
	self.ok().control().form().window().open(0u);
	self.close().control().form().window().open(0u);
	list.window().window().open(0u);
	ui::close_popups(false);
	self.form().window().run(0, 0, 0);
	civ3::engine::surface_destruct(surface);
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	civ3::engine::text_reader_base_destruct(reader);
}

void era_splash_draw(EraSplash self) {
	const Surface surface = self.form().surface();
	const JglSurface drawing(surface.jgl_surface());
	const Clip bounds = drawing ? drawing.bounds() : Clip(0);
	engine::surface_draw_sprite_frame(surface, bounds, popup_border());
	if (self.picture() && platform::timer::milliseconds() - self.opened() < EraSplash::hold_ms)
		civ3::engine::sprite_draw_direct(*self.picture(), surface, 0xf, 0xf, civ3::Palette(0));
	if (self.faded() != 1 && self.picture() && self.next_picture()) {
		civ3::engine::sprite_draw(*self.picture(), surface, 0xf, 0xf, civ3::Palette(0));
		// The next picture's share, 1 less the era's, held to its bounds.
		double share = 1.0 - static_cast<double>(self.alpha().get());
		if (!(share_most < share)) {
			if (share <= fade_end || std::isnan(share)) share = fade_end;
		} else {
			share = share_most;
		}
		const float tint = static_cast<float>(share);
		civ3::engine::sprite_draw_tinted(*self.next_picture(), surface, 0xf, 0xf, std::bit_cast<uint32_t>(tint), civ3::Palette(0), 0);
	} else if (self.next_picture()) {
		civ3::engine::sprite_draw_direct(*self.next_picture(), surface, 0xf, 0xf, civ3::Palette(0));
	}
	const DrawingFont font = civ3::ui::font_get(0x10, 0);
	civ3::engine::surface_set_font(surface, font, civ3::DrawingFont(0), civ3::DrawingFont(0), civ3::DrawingFont(0));
	engine::surface_draw_wrapped_at(surface, self.text().ptr().as<const char>(), 0xf, 0x1fe, 0x280);
}

uint32_t era_splash_key(EraSplash self, int32_t, int32_t key) {
	if (key == key_escape) {
		delete_sprite(self.next_picture());
		delete_sprite(self.picture());
		self.form().window().close();
		self.form().window().end_modal();
		civ3::engine::form_reset(self.form());
	} else if (key == key_return) {
		take_and_clear(advisor_chosen(self));
	}
	return 1;
}

void era_splash_command(EraSplash self, int32_t id) {
	if (id == 1) civ3::ui::list_part_select_id(self.choices().base(), 1);
	take_and_clear(advisor_chosen(self));
}

uint32_t era_splash_tick(EraSplash self) {
	civ3::net::poll();
	if (platform::timer::milliseconds() - self.opened() <= EraSplash::hold_ms || self.faded() == 1) return 1;
	if (platform::timer::milliseconds() - self.last_step() <= EraSplash::step_ms) return 1;
	const double alpha = static_cast<double>(self.alpha().get()) - fade_step;
	self.alpha() = static_cast<float>(alpha);
	if (alpha == fade_end) {
		self.alpha() = 1.0f;
		self.faded() = self.faded() + 1;
	}
	self.form().window().refresh();
	self.last_step() = platform::timer::milliseconds();
	return 1;
}

void era_splash_answer(int32_t choice) {
	take(choice == 0);
	// The original's tail jump, from its entry esp.
	civ3::engine::form_reset(the_era_splash().form());
}

} // namespace civ3::ui

// The splash's constructor: its form, its choices and its two buttons, the
// vtables of its window and surface, and no pictures.
civ3::EraSplash civ3::ui::era_splash_construct(const civ3::EraSplash self) {
	civ3::engine::form_construct(self.form());
	civ3::ui::radio_list_construct(self.choices(), 1);
	civ3::ui::button_construct(self.ok());
	civ3::ui::button_construct(self.close());
	self.form().window().vtable() = CIV3_VTABLE(era_splash_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(era_splash_part_vtable);
	self.picture() = nullptr;
	self.next_picture() = nullptr;
	return self;
}
// Its destructor (0x00522f50): its vtables, its buttons (their destructors
// inlined, the last first), then its choices' (the radio list's own, its
// list part's and its form's) and its form.
uint32_t civ3::ui::era_splash_destruct(const civ3::EraSplash self) {
	self.form().window().vtable() = CIV3_VTABLE(era_splash_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(era_splash_part_vtable);
	for (const Button button : {self.close(), self.ok()})
		civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(button);
	const RadioList choices = self.choices();
	civ3::ui::radio_list_destruct(choices.complete_form());
	civ3::ui::list_part_destruct(choices.complete_list());
	civ3::engine::form_destruct(choices.complete_form());
	return civ3::engine::form_destruct(self.form());
}
// Its scalar deleting destructor, slot 0 of its vtable, and the same from
// its surface's (slot 0xc), which `this` 0x274 into the form is.
civ3::EraSplash civ3::ui::era_splash_delete(EraSplash self, uint32_t flags) {
	era_splash_destruct(self);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}
civ3::EraSplash civ3::ui::era_splash_delete_from_surface(Surface surface, uint32_t flags) {
	return era_splash_delete(Form::from_surface(surface).as<EraSplash>(), flags);
}

