#include "civ3/engine/window.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/ui/palace_view.h"
#include "civ3/game/prefs.h"
#include "civ3/ui/front_end.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/files.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/game/audio.h"
// The palace's view (civ3/include/civ3/ui/palace_view.h): its lifetime, its
// load and unload, its paint and input, its showing, and the palace's rules
// of the levels it offers.

#include "civ3/game/labels.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/global.h"
#include "civ3/ui/popup.h"
#include "civ3/guest/override.h"

namespace {

namespace source_literals {

CIV3_STRING(str_palace_instructions, "PALACE_INSTRUCTIONS");
CIV3_STRING(str_palace_view_txt, "text\\PalaceView.txt");
CIV3_STRING(str_pv_sprite_xlocs, "PV_SPRITE_XLOCS");
CIV3_STRING(str_pv_sprite_ylocs, "PV_SPRITE_YLOCS");

} // namespace source_literals
} // namespace

#include "civ3/net/layer.h"
#include "civ3/net/popup_text.h"

#include "civ3/net/screen_views.h"
#include "civ3/ui/art_assets.h"
#include "civ3/ui/state.h"
#include "platform/timer.h"
#include "platform/window.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/audio.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/game_popup.h"
#include "civ3/game/state.h"

#include <cstring>
#include <string>
#include <string_view>

namespace civ3::ui {

namespace {

// The parts to choose's colour where there is none.
constexpr uint32_t no_part = 0xff;
// A style's most parts, and its button's pictures.
constexpr int32_t parts_most = 32;
constexpr uint32_t pictures_per_style = 3;
// The sounds played (play_sound_effect's interface sounds): the close
// button's, a style's button's, a part under the mouse that may be built and
// a level built.
constexpr uint32_t sound_close = 1, sound_style = 0x1c, sound_hover = 0x12, sound_build = 0x1d;
// The keys that close it, and the range of its switch over them
// (0x0057c7c8): Return to F11.
constexpr int32_t key_return = 0xd, key_escape = 0x1b, key_f1 = 0x70, key_f8 = 0x77, key_f10 = 0x79, key_f11 = 0x7a;
// A player's flag that PALACE_INSTRUCTIONS has been shown to it.
constexpr uint32_t instructions_shown = 0x80;
// The label of each style's button's tooltip (its name, "Native American
// Architecture" first).
constexpr uint32_t style_labels = 0x7f4;
// The pictures' and the buttons' places on the picture, and the size of the
// close button.
constexpr int32_t close_x = 0x3cc, close_y = 0xf, close_size = 0x2a;
constexpr int32_t style_x = 0x1d6, style_step = 0x6c, style_y = 0x2af;
// The shade of the part under the mouse: sprite_draw_tinted's 0.75f, as its
// bits.
constexpr uint32_t hover_shade = 0x3f400000u;
// Each style's sections in Text\PalaceView.txt, by style.
constexpr std::string_view style_names[PalaceView::styles] = {"AMERICAN", "EUROPEAN", "MEDITERRANEAN", "MIDEAST", "ASIAN"};
constexpr const char* art_folder = "art\\PalaceView\\";

int32_t screen_w() { return civ3::the_scenario().screen_width; }
int32_t screen_h() { return civ3::the_scenario().screen_height; }

// The picture's place on the screen: centred.
int32_t left_of(PalaceView* self) { return (screen_w() - self->picture.width) / 2; }
int32_t top_of(PalaceView* self) { return (screen_h() - self->picture.height) / 2; }

Palace* palace_of(PalaceView* self) { return static_cast<Palace*>(self->palace); }

// The style shown's array at `field` (part_counts, style_sprites or
// part_needs), read by the style whatever it is, as the original's.
int32_t count_of_style(PalaceView* self) {
	return static_cast<int32_t>(self->part_counts[self->style]);
}

// Whether the style shown's part `i` may be built: not built, within the
// style's count (the original allows one past it), and every place it needs
// built.
bool may_build(PalaceView* self, uint32_t built, int32_t i) {
	if (built & (1u << (static_cast<uint32_t>(i) & 31))) return false;
	if (i < 0 || i > count_of_style(self)) return false;
	const uint32_t needs = self->part_needs[self->style][i];
	return (needs & built) == needs;
}

// A part's place on the picture.
PalacePlace* place(PalaceView* self, int32_t i) { return &self->places[i]; }

// The palace's view drawn with the parts its palace may build next, where it
// has levels to build: its surface cleared (to colour 0xff), then each part
// of the style shown that is not built at its place and whose places to be
// built first all are, at its place on the picture, which is centred on the
// screen. The style and the palace are read anew for each part, and the
// style's arrays by it whatever it is, as the original's.
void draw_choices(PalaceView* self) {
	const int32_t sw = civ3::the_scenario().screen_width, sh = civ3::the_scenario().screen_height;
	const int32_t ox = (sw - self->picture.width) / 2, oy = (sh - self->picture.height) / 2;
	if (!static_cast<Palace*>(self->palace)->levels_to_build) return;
	Surface* surface = &self->surface;
	engine::surface_fill(surface, 0, 0, static_cast<uint32_t>(sw), static_cast<uint32_t>(sh), 0xff);
	for (int32_t i = 0; i < self->part_counts[self->style]; ++i) {
		const int32_t count = self->part_counts[self->style];
		const uint32_t built = static_cast<Palace*>(self->palace)->built;
		if (built & (1u << (static_cast<uint32_t>(i) & 31)) || i < 0 || i > count) continue;
		const uint32_t needs = self->part_needs[self->style][i];
		if ((needs & built) != needs) continue;
		PalacePlace* place = &self->places[i];
		Sprite* sprite((self->style_sprites[self->style] + i));
		engine::sprite_draw_keyed(sprite, surface, static_cast<uint32_t>(place->x + ox), static_cast<uint32_t>(place->y + oy), static_cast<uint32_t>(i), nullptr);
	}
}

} // namespace

} // namespace civ3::ui

void civ3::PalaceView::reset_style() { style = -1; }

int32_t civ3::PalaceView::load() {
	PalaceView* self = this;
	civ3::FixedString<0x104> name{};
	UiRect rect_storage{};
	// Its locals that the original passes on: the surface each picture is
	// read into, the name buffer of the pictures' paths and the text's
	// sections, and the window's rectangle.
	Surface pictures_storage{};
	Surface* pictures = &pictures_storage;
	UiRect* rect = &rect_storage;
	Scenario* scenario = &civ3::the_scenario();
	const auto resolve = [&](const char* path) {
		return scenario->resolve(static_cast<const char*>(path), true);
	};
	// A section of Text\PalaceView.txt opened: whether it was.
	const auto open = [&](const char* key) {
		char* const path = resolve(::source_literals::str_palace_view_txt.ptr());
		return civ3::engine::text_open(path, key) == 0;
	};
	const auto set_name = [&](std::string_view a, std::string_view b) {
		name.assign(a);
		name.append(b);
	};
	// A picture read into the surface and copied into `sprite`: whether it
	// was read.
	const auto read_picture = [&](Sprite* sprite, bool checked) {
		const uint32_t status = civ3::engine::pcx_read(pictures, resolve(name.ptr()), nullptr, 0, 0x100, 1);
		if (checked && status) return false;
		uint32_t w = 0, h = 0;
		if (JglSurface* jgl = pictures->jgl_surface) {
			h = jgl->get_height();
			if (JglSurface* again = pictures->jgl_surface) w = again->get_width();
		}
		civ3::engine::sprite_copy_surface(sprite, pictures, 0, 0, w, h, 1, 1);
		return true;
	};
	// The next line's first field, as a path under art\PalaceView\ in the
	// name buffer.
	const auto read_path = [&] {
		civ3::engine::text_read_line();
		char* const field = civ3::engine::text_read_field();
		name.assign(ui::art_folder);
		name.append(cstr::view(field));
	};
	const auto failed = [&] {
		civ3::engine::surface_destruct(pictures);
		return 1;
	};

	civ3::engine::surface_construct(pictures);
	self->loaded = 0;
	const int32_t sw = ui::screen_w(), sh = ui::screen_h();
	civ3::engine::surface_init(&self->surface, static_cast<uint32_t>(sw), static_cast<uint32_t>(sh), 8, 1, 0, 0);
	civ3::engine::surface_fill(&self->surface, 0, 0, static_cast<uint32_t>(ui::screen_w()), static_cast<uint32_t>(ui::screen_h()), ui::no_part);
	rect->left = 0;
	rect->top = 0;
	rect->right = ui::screen_w();
	rect->bottom = ui::screen_h();
	if (engine::window_set_rect(self, rect, nullptr, 0, nullptr, nullptr, nullptr)) return failed();
	set_name(ui::art_folder, "bkgr.pcx");
	// The background's read is not checked.
	read_picture(&self->picture, false);
	const int32_t ox = ui::left_of(self), oy = ui::top_of(self);
	self->most_parts = 0;
	for (uint32_t k = 0; k < PalaceView::styles; ++k) {
		set_name("PVFNAME_", ui::style_names[k]);
		if (!open(name.ptr())) return failed();
		civ3::engine::text_read_line();
		int32_t count = static_cast<int32_t>(civ3::engine::text_read_number());
		if (count > ui::parts_most) count = ui::parts_most;
		if (self->most_parts < count) self->most_parts = count;
		void* const block = crt::operator_new(static_cast<uint32_t>(count) * PalaceView::sprite_size + SpriteArray::header_size);
		Sprite* sprites = nullptr;
		if (block) {
			// new[]'s block: the count in the dword before the sprites.
			(static_cast<civ3::crt::ArrayHeader*>(block))->count = static_cast<int32_t>(count);
			sprites = reinterpret_cast<Sprite*>((static_cast<uint8_t*>(block) + static_cast<int32_t>(SpriteArray::header_size)));
			crt::eh_vector_constructor_iterator(sprites, PalaceView::sprite_size, count, &civ3::engine::sprite_construct, &civ3::engine::sprite_destruct);
		}
		self->style_sprites[k] = sprites;
		self->part_counts[k] = count;
		self->part_needs[k] = static_cast<uint32_t*>(crt::operator_new(static_cast<uint32_t>(count) * 4));
		for (int32_t i = 0; i < count; ++i) {
			read_path();
			if (!read_picture(&self->style_sprites[k][i], true)) return failed();
		}
		set_name("PVRULES_", ui::style_names[k]);
		if (!open(name.ptr())) return failed();
		for (int32_t i = 0; i < count; ++i) {
			const auto needs = [&]() -> auto& { return self->part_needs[k][i]; };
			needs() = 0;
			civ3::engine::text_read_line();
			char* const field = civ3::engine::text_read_field();
			const std::string_view digits = cstr::view(field);
			if (static_cast<int32_t>(digits.size()) != count) return failed();
			for (int32_t j = 0; j < count; ++j) {
				const uint8_t digit = static_cast<uint8_t>(digits[static_cast<uint32_t>(j)]);
				if (digit != '0' && digit != '1') return failed();
				if (digit == '1') needs() |= 1u << (static_cast<uint32_t>(j) & 31);
			}
		}
		set_name("PVICONS_", ui::style_names[k]);
		if (!open(name.ptr())) return failed();
		for (uint32_t j = 0; j < ui::pictures_per_style; ++j) {
			read_path();
			if (!read_picture(&self->style_pictures[static_cast<int32_t>(ui::pictures_per_style * k + j)], true)) return failed();
		}
	}
	self->places = static_cast<PalacePlace*>(crt::operator_new(static_cast<uint32_t>(self->most_parts) << 3));
	if (!open(::source_literals::str_pv_sprite_xlocs.ptr()) || !self->places) return failed();
	for (int32_t i = 0; i < self->most_parts; ++i) {
		civ3::engine::text_read_line();
		ui::place(self, i)->x = static_cast<int32_t>(civ3::engine::text_read_number());
		if (ui::place(self, i)->x < 0) return failed();
	}
	if (!open(::source_literals::str_pv_sprite_ylocs.ptr())) return failed();
	for (int32_t i = 0; i < self->most_parts; ++i) {
		civ3::engine::text_read_line();
		ui::place(self, i)->y = static_cast<int32_t>(civ3::engine::text_read_number());
		if (ui::place(self, i)->y < 0) return failed();
	}
	self->loaded = 1;
	civ3::engine::surface_release(pictures);
	self->close_box[0] = ox + ui::close_x;
	self->close_box[1] = oy + ui::close_y;
	self->close_box[2] = self->close_box[0] + ui::close_size;
	self->close_box[3] = self->close_box[1] + ui::close_size;
	const auto box = [&](uint32_t k) { return int32_t{self->close_box[static_cast<int32_t>(k)]}; };
	self->close_button.create_button(nullptr, PalaceView::close_id, box(0), box(1), box(2) - box(0), box(3) - box(1), self, 0);
	for (uint32_t k = 0; k < 3; ++k) self->close_button.images[k] = &art_assets::exit_x_sprites()[k];
	civ3::engine::surface_destruct(pictures);
	return 0;
}

void civ3::PalaceView::unload() {
	PalaceView* self = this;
	civ3::engine::surface_release(&self->surface);
	static_cast<::civ3::Window*>(&self->close_button)->reset();
	civ3::engine::sprite_release(&self->picture);
	for (uint32_t k = 0; k < PalaceView::styles; ++k) {
		for (int32_t i = 0; i < self->part_counts[k]; ++i)
			civ3::engine::sprite_release(&self->style_sprites[k][i]);
		// The sprites' new[]'s array: its vector deleting destructor, with
		// delete[]'s flags.
		if (Sprite* sprites = self->style_sprites[k]) sprites->delete_with(3);
		self->style_sprites[k] = nullptr;
		crt::operator_delete(self->part_needs[k]);
		self->part_needs[k] = nullptr;
		self->part_counts[k] = 0;
		for (uint32_t j = 0; j < ui::pictures_per_style; ++j)
			civ3::engine::sprite_release(&self->style_pictures[static_cast<int32_t>(ui::pictures_per_style * k + j)]);
	}
	civ3::engine::form_reset(static_cast<civ3::Form*>(self));
}

// (0x0057c0d0, its slot 0x58) Its paint: unless it loaded, closed; else the
// picture centred on the screen, the parts built at their places in their
// styles, the part under the mouse shaded over its place where it may be
// built, the close button made; with levels to build and places left, the
// styles' buttons made (the style shown's pictured as pressed) and the first
// time for the screen player PALACE_INSTRUCTIONS on a game popup on the
// frame; else the styles' buttons closed.
void civ3::PalaceView::paint() {
	PalaceView* self = this;
	// Its local that the original passes on: the game popup of the
	// instructions.
	const int32_t ox = ui::left_of(self), oy = ui::top_of(self);
	if (!self->loaded) {
		static_cast<::civ3::Window*>(self)->close();
		return;
	}
	Surface* surface = static_cast<Surface*>(self);
	civ3::engine::sprite_draw(&self->picture, surface, static_cast<uint32_t>(ox), static_cast<uint32_t>(oy), nullptr);
	for (int32_t i = 0; i < ui::parts_most; ++i) {
		Palace* palace = ui::palace_of(self);
		if (!(palace->built & (1u << (static_cast<uint32_t>(i) & 31)))) continue;
		// The style's sprites by the part's style, whatever it is, as the
		// original reads them.
		Sprite* sprite = &self->style_sprites[palace->parts[i]][i];
		civ3::engine::sprite_draw(sprite, surface, static_cast<uint32_t>(ui::place(self, i)->x + ox), static_cast<uint32_t>(ui::place(self, i)->y + oy), nullptr);
	}
	if (ui::palace_of(self)->levels_to_build && ui::count_of_style(self) > 0) {
		for (int32_t i = 0; i < ui::count_of_style(self); ++i) {
			if (!ui::may_build(self, ui::palace_of(self)->built, i) || self->hover != i) continue;
			Sprite* sprite = &self->style_sprites[self->style][i];
			civ3::engine::sprite_draw_tinted(sprite, surface, static_cast<uint32_t>(ui::place(self, i)->x + ox), static_cast<uint32_t>(ui::place(self, i)->y + oy), ui::hover_shade, nullptr, 0);
		}
	}
	const auto box = [&](uint32_t k) { return int32_t{self->close_box[static_cast<int32_t>(k)]}; };
	self->close_button.create_button(nullptr, PalaceView::close_id, box(0), box(1), box(2) - box(0), box(3) - box(1), self, 0);
	for (uint32_t k = 0; k < 3; ++k) self->close_button.images[k] = &art_assets::exit_x_sprites()[k];
	static_cast<::civ3::Window*>(&self->close_button)->refresh();
	Palace* palace = ui::palace_of(self);
	if (!palace->levels_to_build || palace->levels_built >= self->most_parts) {
		for (uint32_t k = 0; k < PalaceView::styles; ++k) static_cast<::civ3::Window*>(&self->style_buttons[k])->close();
		return;
	}
	for (uint32_t k = 0; k < PalaceView::styles; ++k) {
		Button* button = &self->style_buttons[k];
		Sprite* up = &self->style_pictures[static_cast<int32_t>(ui::pictures_per_style * k)];
		const int32_t x = ox + ui::style_x + ui::style_step * static_cast<int32_t>(k), y = oy + ui::style_y;
		button->create_button(nullptr, static_cast<int32_t>(k), x, y, up->width, up->height, self, 0);
		const char* const label = civ3::text_labels()[static_cast<int32_t>(ui::style_labels / 4 + k)];
		button->set_tooltip(civ3::engine::text_buffer_check_ptr(&civ3::the_text_buffer(), label));
		const auto picture = [&](uint32_t j) -> auto& { return self->style_pictures[static_cast<int32_t>(ui::pictures_per_style * k + j)]; };
		if (self->style == static_cast<int32_t>(k)) {
			for (uint32_t j = 0; j < 3; ++j) button->images[j] = &picture(2);
		} else {
			button->images[0] = &picture(0);
			button->images[1] = &picture(1);
			button->images[2] = &picture(1);
		}
		static_cast<::civ3::Window*>(button)->refresh();
	}
	Player* viewer = player(static_cast<uint32_t>(civ3::the_main_screen().screen_player));
	if (viewer->flags & ui::instructions_shown) return;
	if (!ui::palace_of(self)->levels_to_build) return;
	GamePopup popup_storage{};
	GamePopup* popup = &popup_storage;
	ui::construct_game_popup(popup);
	net::set_base_script_text(popup, ::source_literals::str_palace_instructions.ptr());
	static_cast<civ3::Popup*>(popup)->show(0, 0);
	Player* again = player(static_cast<uint32_t>(civ3::the_main_screen().screen_player));
	again->flags = again->flags | ui::instructions_shown;
	popup->GamePopup::destruct();
}

void civ3::PalaceView::hover_at(int32_t x, int32_t y) {
	PalaceView* self = this;
	const int32_t was = self->hover;
	self->hover = static_cast<int32_t>(civ3::engine::surface_get_pixel(&self->surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y)));
	if (self->hover == static_cast<int32_t>(ui::no_part)) self->hover = -1;
	if (was == self->hover) return;
	// The sound of a part under the mouse, where its file is loaded (the
	// interface sound's inner object's slot 0x60).
	SoundProxy* sound = &interface_sounds()[static_cast<int32_t>(ui::sound_hover)];
	if (SoundProxy* inner = sound->inner; inner && civ3::engine::library_sound(inner).is_loaded()) {
		Palace* palace = ui::palace_of(self);
		if (ui::may_build(self, palace->built, self->hover) && palace->levels_to_build)
			civ3::game::play_sound_effect(ui::sound_hover);
	}
	static_cast<::civ3::Window*>(self)->refresh();
}

void civ3::PalaceView::click(int32_t x, int32_t y) {
	PalaceView* self = this;
	Surface* surface = &self->surface;
	if (static_cast<int32_t>(civ3::engine::surface_get_pixel(surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y))) != self->hover) return;
	if (ui::palace_of(self)->levels_to_build) civ3::game::play_sound_effect(ui::sound_build);
	const int32_t style = self->style, part = self->hover;
	Palace* palace = ui::palace_of(self);
	if (palace->levels_to_build) {
		palace->levels_to_build = palace->levels_to_build - 1;
		palace->parts[part] = style;
		palace->built = palace->built | (1u << (static_cast<uint32_t>(part) & 31));
		palace->levels_built = palace->levels_built + 1;
	}
	if (civ3::net::is_multiplayer())
		ui::mp_send_palace(&the_mp_object(), civ3::the_main_screen().screen_player, palace->achievements, reinterpret_cast<const int32_t*>(&palace->parts), palace->levels_offered, palace->levels_built, palace->built);
	ui::draw_choices(self);
	self->hover = static_cast<int32_t>(civ3::engine::surface_get_pixel(surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y)));
	static_cast<::civ3::Window*>(self)->refresh();
}

uint32_t civ3::PalaceView::on_key(int32_t, int32_t key) {
	PalaceView* self = this;
	const bool kept = (key >= ui::key_f1 && key <= ui::key_f8) || key == ui::key_f10 || key == ui::key_f11;
	if (key == ui::key_return || key == ui::key_escape || kept) {
		self->unload();
		static_cast<::civ3::Window*>(self)->close();
		if (kept) self->pending_key = key;
	}
	return 1;
}

void civ3::PalaceView::command(int32_t id) {
	PalaceView* self = this;
	if (id == PalaceView::close_id) {
		civ3::game::play_sound_effect(ui::sound_close);
		self->unload();
		static_cast<::civ3::Window*>(self)->close();
		return;
	}
	if (id < 0 || id >= static_cast<int32_t>(PalaceView::styles)) return;
	civ3::game::play_sound_effect(ui::sound_style);
	self->style = id;
	if (!ui::palace_of(self)->levels_to_build) return;
	ui::draw_choices(self);
	static_cast<::civ3::Window*>(self)->refresh();
}

void civ3::PalaceView::show(Palace* palace) {
	PalaceView* self = this;
	if (civ3::net::is_multiplayer() && civ3::engine::window_shown(static_cast<civ3::Window*>(&the_right_click_menu())))
		window_dismiss(&the_right_click_menu());
	self->pending_key = 0;
	self->palace = palace;
	if (self->style == -1) {
		Player* viewer = player(static_cast<uint32_t>(civ3::the_main_screen().screen_player));
		self->style = civ3::the_scenario().civilizations[viewer->race].culture_group;
	}
	if (self->load() == 0) {
		ui::draw_choices(self);
		ui::window_open(static_cast<Window*>(self), 0u);
		civ3::ui::close_popups(0);
		static_cast<::civ3::Window*>(self)->run(0, 0, 0);
	}
	if (const int32_t key = self->pending_key) {
		platform::window::post_key_down(static_cast<platform::input::Key>(key));
		self->pending_key = 0;
	}
}

namespace civ3::ui {

void mp_send_palace(MpObject* self, int32_t player, uint32_t achievements, const int32_t* parts, int32_t levels_offered, int32_t levels_built, uint32_t built) {
	// Its local that the original passes on: the message.
	constexpr uint32_t depth = sizeof(PalaceMessage);
	PalaceMessage message_storage{};
	PalaceMessage* message = &message_storage;
	net::message_make(reinterpret_cast<net::MessageHead*>(message), PalaceMessage::kind, depth, 0u, int32_t{net::to_all});
	for (uint32_t k = 0; k < Palace::count; ++k) message->parts[k] = (*(parts + static_cast<int32_t>(k)));
	message->achievements = achievements;
	message->levels_built = levels_built;
	message->levels_offered = levels_offered;
	message->built = built;
	message->player = player;
	// Its kind, which the maker stores in the head (0x0049b007), is none of
	// those the original's switch (0x004758aa) sends in any state of the
	// connection.
	if (self->started()) civ3::net::message_send(static_cast<int32_t>(0), reinterpret_cast<civ3::net::MessageHead*>(message), static_cast<uint32_t>(8));
}

} // namespace civ3::ui

// The view's constructor (0x0057b2c0): its form, its close button, its five
// styles' buttons and fifteen pictures (the iterators' arrays), its picture
// and its surface of the parts to choose; then its vtables.
civ3::PalaceView* civ3::ui::palace_view_construct(civ3::PalaceView* self) {
	civ3::engine::form_construct(static_cast<civ3::Form*>(self));
	civ3::ui::button_construct(&self->close_button);
	civ3::crt::eh_vector_constructor_iterator(&self->style_buttons[0], civ3::Button::size, int32_t{civ3::PalaceView::styles}, &civ3::ui::button_construct, &civ3::ui::button_destruct);
	civ3::crt::eh_vector_constructor_iterator(&self->style_pictures[0], civ3::Sprite::size, int32_t{3 * civ3::PalaceView::styles}, &civ3::engine::sprite_construct, &civ3::engine::sprite_destruct);
	civ3::engine::sprite_construct(&self->picture);
	civ3::engine::surface_construct(&self->surface);
	new (self) civ3::PalaceView;
	return self;
}
// Its destructor (0x0057b3a0): its vtables, each style's sprites (their
// new[]'s array's vector deleting destructor) and places to build first, the
// places, then its members' destructors, the last first, the close button's
// inlined.
uint32_t civ3::PalaceView::destruct() {
	PalaceView* self = this;
	new (self) civ3::PalaceView;
	for (uint32_t k = 0; k < civ3::PalaceView::styles; ++k) {
		if (civ3::Sprite* sprites = self->style_sprites[k]) sprites->delete_with(3);
		if (uint32_t* const needs = self->part_needs[k]) civ3::crt::operator_delete(needs);
	}
	if (civ3::PalacePlace* places = self->places) civ3::crt::operator_delete(places);
	civ3::engine::surface_destruct(&self->surface);
	civ3::engine::sprite_release(&self->picture);
	civ3::crt::eh_vector_destructor_iterator(&self->style_pictures[0], civ3::Sprite::size, int32_t{3 * civ3::PalaceView::styles}, &civ3::engine::sprite_destruct);
	civ3::crt::eh_vector_destructor_iterator(&self->style_buttons[0], civ3::Button::size, int32_t{civ3::PalaceView::styles}, &civ3::ui::button_destruct);
	civ3::ui::button_destruct(&self->close_button);
	return civ3::engine::form_destruct(static_cast<civ3::Form*>(self));
}
// The global view's destroyer at exit (0x0057b2b0), which
// palace_view_initialize registers.
uint32_t civ3::ui::palace_view_destroy() { return civ3::the_palace_view().destruct(); }
// Its scalar deleting destructor, slot 0 of its vtable, and the same from its
// surface's (slot 0xc), which `this` 0x274 into the form is.
void civ3::PalaceView::delete_instance(uint32_t a0) {
	PalaceView* self = this;
	uint32_t flags = a0;
	destruct();
	if (flags & 1) civ3::crt::operator_delete(self);
}
void civ3::PalaceView::delete_owned(uint32_t a0) {
	civ3::Surface* surface = static_cast<civ3::Surface*>(this);
	static_cast<PalaceView*>(Form::from_surface(surface))->PalaceView::delete_instance(a0);
}
