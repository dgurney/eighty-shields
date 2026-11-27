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

void delete_sprite(rc::Cpu& c, uint32_t depth, Ptr<Sprite> picture) {
	if (const Sprite sprite = *picture) {
		sprite.delete_with_at(c, depth, 1u);
		picture = nullptr;
	}
}

// The choice taken: the science advisor (choice 0) sets the screen
// player's research to its era's free tech and opens the advisor; the
// global splash's pictures go and it closes.
void take(rc::Cpu& c, uint32_t depth, bool advisor) {
	if (advisor) {
		const Player p = player(c, u32(the_main_screen(c).screen_player()));
		const int32_t tech = direct_at<players::era_free_tech>(c, depth, p, true);
		const Player again = player(c, u32(the_main_screen(c).screen_player()));
		direct_at<players::set_research>(c, depth, again, tech);
		civ3::direct_at<civ3::ui::advisors_open>(c, depth, civ3::the_advisors(c),
			static_cast<int32_t>(science_advisor));
	}
	const EraSplash g = the_era_splash(c);
	delete_sprite(c, depth, g.next_picture());
	delete_sprite(c, depth, g.picture());
	g.form().window().close_at(c, depth);
	g.form().window().end_modal_at(c, depth);
}
void take_and_clear(rc::Cpu& c, uint32_t depth, bool advisor) {
	take(c, depth, advisor);
	civ3::direct_at<civ3::engine::form_reset>(c, depth, the_era_splash(c).form());
}
bool advisor_chosen(rc::Cpu& c, uint32_t depth, EraSplash self) {
	const RadioList list = self.choices();
	return static_cast<uint32_t>(civ3::direct_at<civ3::ui::list_box_selected_id>(c, depth, list.base())) == 0;
}

// A picture read into the surface and copied into a new sprite, put at
// `at`; whether it was read.
bool picture(rc::Cpu& c, uint32_t depth, Surface surface, gaddr<const char> name, Ptr<Sprite> at) {
	const gaddr<char> path = direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), name, true);
	if (direct_at<engine::pcx_read>(c, depth, surface, path, civ3::Palette::none(c), 0, 0x100, 1)) return false;
	const Sprite sprite = Sprite(c, direct_at<crt::operator_new>(c, depth, sizeof(SpriteLayout)).as<Sprite>());
	at = sprite ? direct_at<engine::sprite_construct>(c, depth, sprite) : sprite;
	int32_t w = 0, h = 0;
	if (const JglSurface drawing(c, surface.jgl_surface()); drawing) {
		h = drawing.height_at(c, depth);
		if (const JglSurface again(c, surface.jgl_surface()); again) w = again.width_at(c, depth);
	}
	direct_at<engine::sprite_copy_surface>(c, depth, *at, surface, 0, 0, w, h, 1, 1);
	return true;
}

} // namespace

void era_splash_show(rc::Cpu& c, EraSplash self, int32_t era) {
	constexpr uint32_t depth = 0x74c;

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
	direct_at<engine::text_reader_construct>(c, depth, reader);
	direct_at<engine::surface_construct>(c, depth, surface);
	self.era() = era - 1;
	self.faded() = 0;
	self.alpha() = 1.0f;
	const int32_t sw = civ3::the_scenario(c).screen_width(), sh = civ3::the_scenario(c).screen_height();
	civ3::direct_at<civ3::engine::window_create>(c, depth, self.form(), (sw - 0x29e) / 2,
		(sh - 0x280) / 2, 0x29e, 0x280, nullptr, 0x1000020, civ3::the_main_screen(c).as<civ3::Window>(),
		civ3::Window(c, 0), civ3::engine::WindowFrameMetrics(c, 0));
	const Surface canvas = self.form().surface();
	const JglSurface drawing(c, canvas.jgl_surface());
	const Clip bounds = drawing ? drawing.bounds_at(c, depth) : Clip(c, 0);
	direct_at<engine::surface_draw_sprite_frame>(c, depth, canvas, bounds, popup_border(c));
	direct_at<engine::text_reader_init>(c, depth, reader, 0x820);

	const Scenario scenario = the_scenario(c);
	const auto key_of = [&](int32_t k) {
		name.at<uint8_t>(0) = 0;
		name.strcpy(Bytes(c, ::source_literals::str_era_splash_prefix.ptr()));
		name.strcat(civ3::bytes_of(scenario.eras()[u32(k)].civilopedia_entry()));
	};
	const auto icons = [&] {
		return direct_at<paths::scenario_resolve>(c, depth, scenario, civ3::source_literals::str_pedia_icons.ptr(), true).as<const char>();
	};
	const auto read_name = [&] {
		name.at<uint8_t>(0) = 0;
		copy_line(name, Bytes(c, direct_at<engine::text_reader_read_line>(c, depth, reader)), 0x104);
	};
	key_of(era - 1);
	self.next_picture() = nullptr;
	self.picture() = nullptr;
	const gaddr<const char> first = icons();
	if (direct_at<engine::text_reader_open>(c, depth, reader, first, name.ptr<const char>())) {
		direct_at<engine::text_param_string>(c, depth, 0, icons(), -1, -1);
		direct_at<engine::text_param_string>(c, depth, 1, name.ptr<const char>(), -1, -1);
		direct_at<ui::error_message>(c, depth, civ3::source_literals::str_pedia_icons_missing_entry.ptr(), 1);
	} else {
		read_name();
		copy_line(first_path, name, 0x104);
		picture(c, depth, surface, name.ptr<const char>(), self.picture());
		bool next = false;
		if (era < scenario.era_count()) {
			key_of(era);
			if (!direct_at<engine::text_reader_open>(c, depth, reader, icons(), name.ptr<const char>())) {
				read_name();
				next = picture(c, depth, surface, name.ptr<const char>(), self.next_picture());
			}
		}
		if (!next) {
			// Use the current era's picture again when the next one is unavailable.
			name.at<uint8_t>(0) = 0;
			copy_line(name, first_path, 0x104);
			picture(c, depth, surface, name.ptr<const char>(), self.next_picture());
		}
	}

	// The text: the screen player's title and era, the script's
	// TECH_NEW_ERA1 or 2.
	const int32_t s = civ3::the_main_screen(c).screen_player();
	const Player p = player(c, u32(s));
	const int32_t gov = p.government();
	const int32_t gender = direct_at<players::leader_gender>(c, depth + 8, p);
	const gaddr<char> title = direct_at<biq::government::leader_title>(c, depth + 8, leader_titles(c).ptr(), gov, gender);
	direct_at<engine::text_param_string>(c, depth, 0u, title.as<const char>(), -1, -1);
	const int32_t own_era = player(c, u32(the_main_screen(c).screen_player())).era();
	const gaddr<char> era_name = direct_at<biq::researcher_name>(c, depth + 8, scenario, u32(own_era));
	direct_at<engine::text_param_string>(c, depth, 1u, era_name.as<const char>(), -1, -1);
	const Bytes text = civ3::bytes_of(temp_str(c));
	text.at<uint8_t>(0) = 0;
	text.strcpy(Bytes(c, ::source_literals::str_tech_new_era.ptr()));
	const int32_t r = static_cast<int32_t>(direct_at<crt::rand>(c, depth)) % 2;
	crt::write_decimal(c, number.ptr().as<char>(), (r & 0xffff) + 1);
	text.strcat(number);
	const gaddr<const char> script = direct_at<paths::scenario_resolve>(c, depth, scenario,
		civ3::image_strings::script_file(c).get(), true).as<const char>();
	if (!direct_at<engine::text_reader_open>(c, depth, reader, script, text.ptr<const char>())) {
		read_name();
		text.at<uint8_t>(0) = 0;
	}
	direct_at<engine::process_text_snippet>(c, depth, name.ptr<const char>(), text.ptr<char>());
	self.text().bytes()[0].set(0);
	civ3::bytes_of(self.text()).strcpy(text);

	// The choices: the science advisor's label and the other's.
	const RadioList list = self.choices();
	direct_at<ui::radio_list_reset>(c, depth, list);
	direct_at<ui::list_part_set_bounds>(c, depth, list.base(), 0xf, 0x22b,
		0x118, 0x50, 0);
	const auto label = [&](uint32_t at) {
		civ3::temp_str(c).bytes()[0] = 0;
		const gaddr<char> text = civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::the_text_buffer(c), gaddr<const char>(text_labels(c)[at / 4].get()));
		civ3::bytes_of(temp_str(c)).strcpy(Bytes(c, text));
	};
	label(0x2c0);
	civ3::direct_at<civ3::ui::choice_list_add>(c, depth, list.base(),
		civ3::temp_str(c).ptr(), 0);
	label(0x2bc);
	civ3::direct_at<civ3::ui::choice_list_add>(c, depth, list.base(),
		civ3::temp_str(c).ptr(), 1);
	const Array<Sprite, 3> radio_sprites = radio_button_sprites_art(c);
	list.images()[0] = radio_sprites[0];
	list.images()[1] = radio_sprites[2];
	list.images()[2] = radio_sprites[1];
	civ3::direct_at<civ3::ui::list_part_select_id>(c, depth, list.base(), 1);
	list.on_choice() = civ3::code_of<&era_splash_answer>();
	list.base().attach_to_at(c, depth, self.form().window(), 0xf, 0x22b, 0x20);
	list.window().window().close_at(c, depth);

	// The buttons, OK (0) and close (1), with their sprites.
	const auto button = [&](Button control, int32_t id, int32_t x, const Array<Sprite, 3>& sprites) {
		const Sprite normal = sprites[0];
		direct_at<ui::button_create>(c, depth, control, gaddr<const char>(nullptr), id, x, 0x262, normal.width(), normal.height(),
			self.ptr(), 0);
		for (uint32_t i = 0; i < 3; ++i) control.images()[i] = sprites[i];
		control.control().form().window().close_at(c, depth);
	};
	button(self.ok(), 0, 0x26c, ok_button_sprites_art(c));
	button(self.close(), 1, 0x285, close_button_sprites_art(c));

	self.last_step() = civ3::platform_at<platform::timer::milliseconds>(c, depth);
	self.opened() = civ3::platform_at<platform::timer::milliseconds>(c, depth);
	civ3::direct_at<civ3::game::play_sound_effect>(c, depth, 0x28);
	civ3::direct_at<civ3::ui::window_open>(c, depth, self.form().window(), 0);
	self.ok().control().form().window().open_at(c, depth, 0u);
	self.close().control().form().window().open_at(c, depth, 0u);
	list.window().window().open_at(c, depth, 0u);
	direct_at<ui::close_popups>(c, depth, false);
	self.form().window().run_at(c, depth, 0, 0, 0);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	civ3::direct_at<civ3::engine::text_reader_base_destruct>(c, depth, reader);
}

void era_splash_draw(rc::Cpu& c, EraSplash self) {
	constexpr uint32_t depth = 8;
	const Surface surface = self.form().surface();
	const JglSurface drawing(c, surface.jgl_surface());
	const Clip bounds = drawing ? drawing.bounds_at(c, depth) : Clip(c, 0);
	direct_at<engine::surface_draw_sprite_frame>(c, depth, surface, bounds, popup_border(c));
	if (self.picture() && civ3::platform_at<platform::timer::milliseconds>(c, depth) - self.opened() < EraSplash::hold_ms)
		civ3::direct_at<civ3::engine::sprite_draw_direct>(c, depth, *self.picture(),
			surface, 0xf, 0xf, civ3::Palette(c, 0));
	if (self.faded() != 1 && self.picture() && self.next_picture()) {
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, *self.picture(),
			surface, 0xf, 0xf, civ3::Palette(c, 0));
		// The next picture's share, 1 less the era's, held to its bounds.
		double share = 1.0 - static_cast<double>(self.alpha().get());
		if (!(share_most < share)) {
			if (share <= fade_end || std::isnan(share)) share = fade_end;
		} else {
			share = share_most;
		}
		const float tint = static_cast<float>(share);
		civ3::direct_at<civ3::engine::sprite_draw_tinted>(c, depth, *self.next_picture(),
			surface, 0xf, 0xf, std::bit_cast<uint32_t>(tint), civ3::Palette(c, 0), 0);
	} else if (self.next_picture()) {
		civ3::direct_at<civ3::engine::sprite_draw_direct>(c, depth, *self.next_picture(),
			surface, 0xf, 0xf, civ3::Palette(c, 0));
	}
	const DrawingFont font = civ3::ui::font_get_at(c, depth, 0x10, 0, 0);
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, surface, font,
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	direct_at<engine::surface_draw_wrapped_at>(c, depth, surface, self.text().ptr().as<const char>(), 0xf, 0x1fe, 0x280);
}

uint32_t era_splash_key(rc::Cpu& c, EraSplash self, int32_t, int32_t key) {
	constexpr uint32_t depth = 4;
	if (key == key_escape) {
		delete_sprite(c, depth, self.next_picture());
		delete_sprite(c, depth, self.picture());
		self.form().window().close_at(c, depth);
		self.form().window().end_modal_at(c, depth);
		civ3::direct_at<civ3::engine::form_reset>(c, depth, self.form());
	} else if (key == key_return) {
		take_and_clear(c, depth, advisor_chosen(c, depth, self));
	}
	return 1;
}

void era_splash_command(rc::Cpu& c, EraSplash self, int32_t id) {
	constexpr uint32_t depth = 4;
	if (id == 1) civ3::direct_at<civ3::ui::list_part_select_id>(c, depth,
		self.choices().base(), 1);
	take_and_clear(c, depth, advisor_chosen(c, depth, self));
}

uint32_t era_splash_tick(rc::Cpu& c, EraSplash self) {
	constexpr uint32_t depth = 8;
	civ3::direct_at<civ3::net::poll>(c, depth);
	if (civ3::platform_at<platform::timer::milliseconds>(c, depth) - self.opened() <= EraSplash::hold_ms || self.faded() == 1) return 1;
	if (civ3::platform_at<platform::timer::milliseconds>(c, depth) - self.last_step() <= EraSplash::step_ms) return 1;
	const double alpha = static_cast<double>(self.alpha().get()) - fade_step;
	self.alpha() = static_cast<float>(alpha);
	if (alpha == fade_end) {
		self.alpha() = 1.0f;
		self.faded() = self.faded() + 1;
	}
	self.form().window().refresh_at(c, depth);
	self.last_step() = civ3::platform_at<platform::timer::milliseconds>(c, depth);
	return 1;
}

void era_splash_answer(rc::Cpu& c, int32_t choice) {
	constexpr uint32_t depth = 0;
	take(c, depth, choice == 0);
	// The original's tail jump, from its entry esp.
	civ3::direct_at<civ3::engine::form_reset>(c, 0, the_era_splash(c).form());
}

} // namespace civ3::ui

CIV3_ADAPTER(era_splash_show, civ3::ui::era_splash_show);
CIV3_ADAPTER(era_splash_draw, civ3::ui::era_splash_draw);
CIV3_ADAPTER(era_splash_key, civ3::ui::era_splash_key);
CIV3_ADAPTER(era_splash_command, civ3::ui::era_splash_command);
CIV3_ADAPTER(era_splash_tick, civ3::ui::era_splash_tick);
CIV3_ADAPTER(era_splash_answer, civ3::ui::era_splash_answer);


// The splash's constructor: its form, its choices and its two buttons, the
// vtables of its window and surface, and no pictures.
civ3::EraSplash civ3::ui::era_splash_construct(rc::Cpu& c, const civ3::EraSplash self) {
	civ3::direct<civ3::engine::form_construct>(c, self.form());
	civ3::direct<civ3::ui::radio_list_construct>(c, self.choices(), 1);
	civ3::direct<civ3::ui::button_construct>(c, self.ok());
	civ3::direct<civ3::ui::button_construct>(c, self.close());
	self.form().window().vtable() = CIV3_VTABLE(era_splash_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(era_splash_part_vtable);
	self.picture() = nullptr;
	self.next_picture() = nullptr;
	return self;
}
CIV3_ADAPTER(era_splash_construct, civ3::ui::era_splash_construct);
// Its destructor (0x00522f50): its vtables, its buttons (their destructors
// inlined, the last first), then its choices' (the radio list's own, its
// list part's and its form's) and its form.
uint32_t civ3::ui::era_splash_destruct(rc::Cpu& c, const civ3::EraSplash self) {
	self.form().window().vtable() = CIV3_VTABLE(era_splash_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(era_splash_part_vtable);
	for (const Button button : {self.close(), self.ok()})
		civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, 0, button);
	const RadioList choices = self.choices();
	civ3::ui::radio_list_destruct(c, choices.complete_form());
	civ3::direct<civ3::ui::list_part_destruct>(c, choices.complete_list());
	civ3::direct<civ3::engine::form_destruct>(c, choices.complete_form());
	return civ3::direct<civ3::engine::form_destruct>(c, self.form());
}
CIV3_ADAPTER(era_splash_destruct, civ3::ui::era_splash_destruct);
// Its scalar deleting destructor, slot 0 of its vtable, and the same from
// its surface's (slot 0xc), which `this` 0x274 into the form is.
civ3::EraSplash civ3::ui::era_splash_delete(rc::Cpu& c, EraSplash self, uint32_t flags) {
	civ3::direct<era_splash_destruct>(c, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, self.ptr());
	return self;
}
civ3::EraSplash civ3::ui::era_splash_delete_from_surface(rc::Cpu& c, Surface surface, uint32_t flags) {
	return civ3::direct<era_splash_delete>(c, Form::from_surface(surface).as<EraSplash>(), flags);
}

CIV3_ADAPTER(era_splash_delete, civ3::ui::era_splash_delete);
CIV3_ADAPTER(era_splash_delete_from_surface, civ3::ui::era_splash_delete_from_surface);
