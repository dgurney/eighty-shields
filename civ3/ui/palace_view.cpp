// The palace's view (civ3/include/civ3/ui/palace_view.h): its lifetime, its
// load and unload, its paint and input, its showing, and the palace's rules
// of the levels it offers.

#include "civ3/ui/palace_view.h"
#include "civ3/net/layer.h"

#include "platform/timer.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/files.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/game_popup.h"

#include <cstring>
#include <string>
#include <string_view>

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(close_popups);
CIV3_HAND_WRITTEN(palace_view_draw_choices);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(surface_fill);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_get_pixel);
CIV3_HAND_WRITTEN(window_set_rect);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(sprite_draw_tinted);
CIV3_HAND_WRITTEN(text_open);
CIV3_HAND_WRITTEN(text_read_line);
CIV3_HAND_WRITTEN(text_read_field);
CIV3_HAND_WRITTEN(text_read_number);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(button_create);
CIV3_HAND_WRITTEN(button_set_tooltip);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(palace_view_destruct);
CIV3_HAND_WRITTEN(palace_view_delete);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

constexpr uint32_t none = 0xffffffffu;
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
// WM_KEYDOWN, which posts a kept key on.
constexpr uint32_t key_down_message = 0x100;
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

int32_t screen_w(rc::Cpu& c) { return Field<int32_t>(c.mem, globals::screen_width); }
int32_t screen_h(rc::Cpu& c) { return Field<int32_t>(c.mem, globals::screen_height); }

// The picture's place on the screen: centred.
int32_t left_of(rc::Cpu& c, PalaceView self) { return (screen_w(c) - self.picture().width()) / 2; }
int32_t top_of(rc::Cpu& c, PalaceView self) { return (screen_h(c) - self.picture().height()) / 2; }

Palace palace_of(rc::Cpu& c, PalaceView self) { return Palace(c, self.palace()); }

// The style shown's array at `field` (part_counts, style_sprites or
// part_needs), read by the style whatever it is, as the original's.
uint32_t of_style(rc::Cpu& c, PalaceView self, uint32_t field) {
	return rc::rd32(c.mem, self.addr + field + 4 * u32(self.style()));
}
int32_t count_of_style(rc::Cpu& c, PalaceView self) {
	return static_cast<int32_t>(of_style(c, self, offsetof(PalaceViewLayout, part_counts)));
}

// Whether the style shown's part `i` may be built: not built, within the
// style's count (the original allows one past it), and every place it needs
// built.
bool may_build(rc::Cpu& c, PalaceView self, uint32_t built, int32_t i) {
	if (built & (1u << (u32(i) & 31))) return false;
	if (i < 0 || i > count_of_style(c, self)) return false;
	const uint32_t needs = rc::rd32(c.mem, of_style(c, self, offsetof(PalaceViewLayout, part_needs)) + 4 * u32(i));
	return (needs & built) == needs;
}

// A part's place on the picture.
int32_t place_x(rc::Cpu& c, PalaceView self, int32_t i) { return Field<int32_t>(c.mem, self.places() + 8 * u32(i)); }
int32_t place_y(rc::Cpu& c, PalaceView self, int32_t i) { return Field<int32_t>(c.mem, self.places() + 8 * u32(i) + 4); }

} // namespace

void palace_view_reset(rc::Cpu&, PalaceView self) { self.style() = -1; }

int32_t palace_view_load(rc::Cpu& c, PalaceView self) {
	// Its locals that the original passes on: the surface each picture is
	// read into, the name buffer of the pictures' paths and the text's
	// sections, and the window's rectangle.
	constexpr uint32_t depth = 0x37c;
	const Surface pictures(c, c.esp - 0x2c4);
	const uint32_t name = c.esp - 0x344, rect = c.esp - 0x354;
	const Scenario scenario(c, globals::scenario);
	const auto resolve = [&](uint32_t path) {
		return direct_at<paths::scenario_resolve>(c, depth, scenario, gaddr<const char>(path), true).addr;
	};
	// A section of Text\PalaceView.txt opened: whether it was.
	const auto open = [&](uint32_t key) {
		const uint32_t path = resolve(globals::str_palace_view_txt);
		return call_at(c, depth, civ3_text_open, {path, key}) == 0;
	};
	const auto set_name = [&](std::string_view a, std::string_view b) {
		guest_strcpy(c, name, std::string(a).append(b).c_str());
	};
	// A picture read into the surface and copied into `sprite`: whether it
	// was read.
	const auto read_picture = [&](uint32_t sprite, bool checked) {
		const uint32_t status = method_at(c, depth, civ3_pcx_read, pictures.addr, {resolve(name), 0, 0, 0x100, 1});
		if (checked && status) return false;
		uint32_t w = 0, h = 0;
		if (const uint32_t jgl = pictures.jgl_surface()) {
			h = virtual_at(c, depth, jgl, jgl_surface::height);
			if (const uint32_t again = pictures.jgl_surface()) w = virtual_at(c, depth, again, jgl_surface::width);
		}
		method_at(c, depth, civ3_sprite_copy_surface, sprite, {pictures.addr, 0, 0, w, h, 1, 1});
		return true;
	};
	// The next line's first field, as a path under art\PalaceView\ in the
	// name buffer.
	const auto read_path = [&] {
		call_at(c, depth, civ3_text_read_line);
		const uint32_t field = call_at(c, depth, civ3_text_read_field);
		guest_strcpy(c, name, art_folder);
		guest_strcat(c, name, field);
	};
	const auto failed = [&] {
		method_at(c, depth, civ3_surface_destruct, pictures.addr);
		return 1;
	};

	method_at(c, depth, civ3_surface_construct, pictures.addr);
	self.loaded() = 0;
	const int32_t sw = screen_w(c), sh = screen_h(c);
	method_at(c, depth, civ3_surface_init, self.surface().addr, {u32(sw), u32(sh), 8, 1, 0, 0});
	method_at(c, depth, civ3_surface_fill, self.surface().addr, {0, 0, u32(screen_w(c)), u32(screen_h(c)), no_part});
	for (const auto& [k, v] : {std::pair{0u, 0}, std::pair{1u, 0}, std::pair{2u, screen_w(c)}, std::pair{3u, screen_h(c)}})
		rc::wr32(c.mem, rect + 4 * k, u32(v));
	if (method_at(c, depth, civ3_window_set_rect, self.addr, {rect, 0, 0, 0, 0, 0})) return failed();
	set_name(art_folder, "bkgr.pcx");
	// The background's read is not checked.
	read_picture(self.picture().addr, false);
	const int32_t ox = left_of(c, self), oy = top_of(c, self);
	self.most_parts() = 0;
	for (uint32_t k = 0; k < PalaceView::styles; ++k) {
		set_name("PVFNAME_", style_names[k]);
		if (!open(name)) return failed();
		call_at(c, depth, civ3_text_read_line);
		int32_t count = static_cast<int32_t>(call_at(c, depth, civ3_text_read_number));
		if (count > parts_most) count = parts_most;
		if (self.most_parts() < count) self.most_parts() = count;
		const uint32_t block = direct_at<crt::operator_new>(c, depth, u32(count) * PalaceView::sprite_size + 4).addr;
		uint32_t sprites = 0;
		if (block) {
			rc::wr32(c.mem, block, u32(count));
			sprites = block + 4;
			direct_at<crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(sprites), PalaceView::sprite_size, count,
			                                               entries::sprite_construct, entries::sprite_destruct);
		}
		self.style_sprites()[k] = sprites;
		self.part_counts()[k] = count;
		self.part_needs()[k] = direct_at<crt::operator_new>(c, depth, u32(count) * 4).addr;
		for (int32_t i = 0; i < count; ++i) {
			read_path();
			if (!read_picture(self.style_sprites()[k] + PalaceView::sprite_size * u32(i), true)) return failed();
		}
		set_name("PVRULES_", style_names[k]);
		if (!open(name)) return failed();
		for (int32_t i = 0; i < count; ++i) {
			const auto needs = [&] { return Field<uint32_t>(c.mem, self.part_needs()[k] + 4 * u32(i)); };
			needs() = 0;
			call_at(c, depth, civ3_text_read_line);
			const uint32_t field = call_at(c, depth, civ3_text_read_field);
			if (static_cast<int32_t>(std::strlen(ptr(c, field))) != count) return failed();
			for (int32_t j = 0; j < count; ++j) {
				const uint8_t digit = rc::rd8(c.mem, field + u32(j));
				if (digit != '0' && digit != '1') return failed();
				if (digit == '1') needs() |= 1u << (u32(j) & 31);
			}
		}
		set_name("PVICONS_", style_names[k]);
		if (!open(name)) return failed();
		for (uint32_t j = 0; j < pictures_per_style; ++j) {
			read_path();
			if (!read_picture(self.style_pictures()[pictures_per_style * k + j].addr, true)) return failed();
		}
	}
	self.places() = direct_at<crt::operator_new>(c, depth, u32(self.most_parts()) << 3).addr;
	if (!open(globals::str_pv_sprite_xlocs) || !self.places()) return failed();
	for (int32_t i = 0; i < self.most_parts(); ++i) {
		call_at(c, depth, civ3_text_read_line);
		Field<int32_t>(c.mem, self.places() + 8 * u32(i)) = static_cast<int32_t>(call_at(c, depth, civ3_text_read_number));
		if (place_x(c, self, i) < 0) return failed();
	}
	if (!open(globals::str_pv_sprite_ylocs)) return failed();
	for (int32_t i = 0; i < self.most_parts(); ++i) {
		call_at(c, depth, civ3_text_read_line);
		Field<int32_t>(c.mem, self.places() + 8 * u32(i) + 4) = static_cast<int32_t>(call_at(c, depth, civ3_text_read_number));
		if (place_y(c, self, i) < 0) return failed();
	}
	self.loaded() = 1;
	method_at(c, depth, civ3_surface_release, pictures.addr);
	self.close_box()[0] = ox + close_x;
	self.close_box()[1] = oy + close_y;
	self.close_box()[2] = self.close_box()[0] + close_size;
	self.close_box()[3] = self.close_box()[1] + close_size;
	const auto box = [&](uint32_t k) { return int32_t{self.close_box()[k]}; };
	method_at(c, depth, civ3_button_create, self.close_button().addr,
	          {0, u32(PalaceView::close_id), u32(box(0)), u32(box(1)), u32(box(2) - box(0)), u32(box(3) - box(1)), self.addr, 0});
	for (uint32_t k = 0; k < 3; ++k) self.close_button().images()[k] = globals::exit_x_sprites + Sprite::size * k;
	method_at(c, depth, civ3_surface_destruct, pictures.addr);
	return 0;
}

void palace_view_unload(rc::Cpu& c, PalaceView self) {
	constexpr uint32_t depth = 0x18;
	method_at(c, depth, civ3_surface_release, self.surface().addr);
	virtual_at(c, depth, self.close_button().addr, Window::reset_slot);
	method_at(c, depth, civ3_sprite_release, self.picture().addr);
	for (uint32_t k = 0; k < PalaceView::styles; ++k) {
		for (int32_t i = 0; i < self.part_counts()[k]; ++i)
			method_at(c, depth, civ3_sprite_release, self.style_sprites()[k] + PalaceView::sprite_size * u32(i));
		// The sprites' new[]'s array: its vector deleting destructor, with
		// delete[]'s flags.
		if (const uint32_t sprites = self.style_sprites()[k]) virtual_at(c, depth, sprites, 0, {3});
		self.style_sprites()[k] = 0;
		direct_at<crt::operator_delete>(c, depth, gaddr<void>(self.part_needs()[k]));
		self.part_needs()[k] = 0;
		self.part_counts()[k] = 0;
		for (uint32_t j = 0; j < pictures_per_style; ++j)
			method_at(c, depth, civ3_sprite_release, self.style_pictures()[pictures_per_style * k + j].addr);
	}
	// The original's tail jump, from its entry esp.
	method_at(c, 0, civ3_form_reset, self.addr);
}

void palace_view_paint(rc::Cpu& c, PalaceView self) {
	// Its local that the original passes on: the game popup of the
	// instructions.
	constexpr uint32_t depth = 0x26e0, popup_at = 0x26c0;
	const int32_t ox = left_of(c, self), oy = top_of(c, self);
	if (!self.loaded()) {
		virtual_at(c, depth, self.addr, Window::close_slot);
		return;
	}
	const uint32_t surface = self.addr + Form::surface_at;
	method_at(c, depth, civ3_sprite_draw, self.picture().addr, {surface, u32(ox), u32(oy), 0});
	for (int32_t i = 0; i < parts_most; ++i) {
		const Palace palace = palace_of(c, self);
		if (!(palace.built() & (1u << (u32(i) & 31)))) continue;
		// The style's sprites by the part's style, whatever it is, as the
		// original reads them.
		const uint32_t sprites = rc::rd32(c.mem, self.style_sprites().addr + 4 * u32(palace.parts()[u32(i)]));
		const uint32_t sprite = sprites + PalaceView::sprite_size * u32(i);
		method_at(c, depth, civ3_sprite_draw, sprite, {surface, u32(place_x(c, self, i) + ox), u32(place_y(c, self, i) + oy), 0});
	}
	if (palace_of(c, self).levels_to_build() && count_of_style(c, self) > 0) {
		for (int32_t i = 0; i < count_of_style(c, self); ++i) {
			if (!may_build(c, self, palace_of(c, self).built(), i) || self.hover() != i) continue;
			const uint32_t sprite = of_style(c, self, offsetof(PalaceViewLayout, style_sprites)) + PalaceView::sprite_size * u32(i);
			method_at(c, depth, civ3_sprite_draw_tinted, sprite,
			          {surface, u32(place_x(c, self, i) + ox), u32(place_y(c, self, i) + oy), hover_shade, 0, 0});
		}
	}
	const auto box = [&](uint32_t k) { return int32_t{self.close_box()[k]}; };
	method_at(c, depth, civ3_button_create, self.close_button().addr,
	          {0, u32(PalaceView::close_id), u32(box(0)), u32(box(1)), u32(box(2) - box(0)), u32(box(3) - box(1)), self.addr, 0});
	for (uint32_t k = 0; k < 3; ++k) self.close_button().images()[k] = globals::exit_x_sprites + Sprite::size * k;
	virtual_at(c, depth, self.close_button().addr, Window::refresh_slot);
	const Palace palace = palace_of(c, self);
	if (!palace.levels_to_build() || palace.levels_built() >= self.most_parts()) {
		for (uint32_t k = 0; k < PalaceView::styles; ++k) virtual_at(c, depth, self.style_buttons()[k].addr, Window::close_slot);
		return;
	}
	for (uint32_t k = 0; k < PalaceView::styles; ++k) {
		const Button button = self.style_buttons()[k];
		const Sprite up = self.style_pictures()[pictures_per_style * k];
		const int32_t x = ox + style_x + style_step * static_cast<int32_t>(k), y = oy + style_y;
		method_at(c, depth, civ3_button_create, button.addr, {0, k, u32(x), u32(y), u32(up.width()), u32(up.height()), self.addr, 0});
		const uint32_t label = rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + style_labels + 4 * k);
		method_at(c, depth, civ3_button_set_tooltip, button.addr,
		          {method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer, {label})});
		const auto picture = [&](uint32_t j) { return self.style_pictures()[pictures_per_style * k + j].addr; };
		if (self.style() == static_cast<int32_t>(k)) {
			for (uint32_t j = 0; j < 3; ++j) button.images()[j] = picture(2);
		} else {
			button.images()[0] = picture(0);
			button.images()[1] = picture(1);
			button.images()[2] = picture(1);
		}
		virtual_at(c, depth, button.addr, Window::refresh_slot);
	}
	const Player viewer = player(c, Field<uint32_t>(c.mem, globals::screen_player));
	if (rc::rd8(c.mem, viewer.flags().addr) & instructions_shown) return;
	if (!palace_of(c, self).levels_to_build()) return;
	const GamePopup popup(c, c.esp - popup_at);
	construct_game_popup(c, depth, popup);
	c.ecx = popup.addr;
	call_indirect_at(c, depth, Field<uint32_t>(c.mem, globals::popup_vtable + Popup::text_slot),
	                 {globals::script_path, globals::str_palace_instructions, none, 0, 0, 0});
	method_at(c, depth, civ3_popup_show, popup.addr, {0, 0});
	const Player again = player(c, Field<uint32_t>(c.mem, globals::screen_player));
	again.flags() = again.flags() | instructions_shown;
	destruct_game_popup<GamePopupInlines{Inline::once, Inline::whole, Inline::all, Inline::once, Inline::once}>(c, depth, popup);
}

void palace_view_hover(rc::Cpu& c, PalaceView self, int32_t x, int32_t y) {
	constexpr uint32_t depth = 8;
	const int32_t was = self.hover();
	self.hover() = static_cast<int32_t>(method_at(c, depth, civ3_surface_get_pixel, self.surface().addr, {u32(x), u32(y)}));
	if (self.hover() == static_cast<int32_t>(no_part)) self.hover() = -1;
	if (was == self.hover()) return;
	// The sound of a part under the mouse, where its file is loaded (the
	// interface sound's inner object's slot 0x60).
	const SoundProxy sound(c, globals::interface_sounds + sound_hover * uint32_t{sizeof(SoundProxyLayout)});
	if (const uint32_t inner = sound.inner(); inner && virtual_at(c, depth, inner, 0x60)) {
		const Palace palace = palace_of(c, self);
		if (may_build(c, self, palace.built(), self.hover()) && palace.levels_to_build())
			call_at(c, depth, civ3_play_sound_effect, {sound_hover});
	}
	virtual_at(c, depth, self.addr, Window::refresh_slot);
}

void palace_view_click(rc::Cpu& c, PalaceView self, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0xc;
	const uint32_t surface = self.surface().addr;
	if (static_cast<int32_t>(method_at(c, depth, civ3_surface_get_pixel, surface, {u32(x), u32(y)})) != self.hover()) return;
	if (palace_of(c, self).levels_to_build()) call_at(c, depth, civ3_play_sound_effect, {sound_build});
	const int32_t style = self.style(), part = self.hover();
	const Palace palace = palace_of(c, self);
	if (palace.levels_to_build()) {
		palace.levels_to_build() = palace.levels_to_build() - 1;
		palace.parts()[u32(part)] = style;
		palace.built() = palace.built() | (1u << (u32(part) & 31));
		palace.levels_built() = palace.levels_built() + 1;
	}
	if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)))
		direct_at<mp_send_palace>(c, depth, the_mp_object(c), Field<int32_t>(c.mem, globals::screen_player).get(),
		                          palace.achievements().get(), gaddr<const int32_t>(palace.parts().addr), palace.levels_offered().get(),
		                          palace.levels_built().get(), palace.built().get());
	direct_at<palaces::draw_choices>(c, depth, self);
	self.hover() = static_cast<int32_t>(method_at(c, depth, civ3_surface_get_pixel, surface, {u32(x), u32(y)}));
	virtual_at(c, depth, self.addr, Window::refresh_slot);
}

uint32_t palace_view_key(rc::Cpu& c, PalaceView self, int32_t, int32_t key) {
	constexpr uint32_t depth = 8;
	const bool kept = (key >= key_f1 && key <= key_f8) || key == key_f10 || key == key_f11;
	if (key == key_return || key == key_escape || kept) {
		direct_at<palace_view_unload>(c, depth, self);
		virtual_at(c, depth, self.addr, Window::close_slot);
		if (kept) self.pending_key() = key;
	}
	return 1;
}

void palace_view_command(rc::Cpu& c, PalaceView self, int32_t id) {
	constexpr uint32_t depth = 8;
	if (id == PalaceView::close_id) {
		call_at(c, depth, civ3_play_sound_effect, {sound_close});
		direct_at<palace_view_unload>(c, depth, self);
		virtual_at(c, depth, self.addr, Window::close_slot);
		return;
	}
	if (id < 0 || id >= static_cast<int32_t>(PalaceView::styles)) return;
	call_at(c, depth, civ3_play_sound_effect, {sound_style});
	self.style() = id;
	if (!palace_of(c, self).levels_to_build()) return;
	direct_at<palaces::draw_choices>(c, depth, self);
	virtual_at(c, depth, self.addr, Window::refresh_slot);
}

void palace_view_show(rc::Cpu& c, PalaceView self, Palace palace) {
	constexpr uint32_t depth = 4;
	if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) && method_at(c, depth, civ3_window_shown, globals::right_click_menu))
		direct_at<window_dismiss>(c, depth, Window(c, globals::right_click_menu));
	self.pending_key() = 0;
	self.palace() = palace.addr;
	if (self.style() == -1) {
		const Player viewer = player(c, Field<uint32_t>(c.mem, globals::screen_player));
		self.style() = Ptr<biq::Civilization>(c.mem, globals::scenario_civilizations)[u32(viewer.race())].culture_group();
	}
	if (direct_at<palace_view_load>(c, depth, self) == 0) {
		direct_at<palaces::draw_choices>(c, depth, self);
		direct_at<window_open>(c, depth, Window(c, self.addr), 0u);
		call_at(c, depth, civ3_close_popups, {0});
		virtual_at(c, depth, self.addr, Window::run_slot, {0, 0, 0});
	}
	if (const int32_t key = self.pending_key()) {
		const uint32_t window = virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), jgl_object::window);
		platform_at<platform::timer::post>(c, depth, window, key_down_message, u32(key), 0u);
		self.pending_key() = 0;
	}
}

void mp_send_palace(rc::Cpu& c, MpObject self, int32_t player, uint32_t achievements, gaddr<const int32_t> parts,
                    int32_t levels_offered, int32_t levels_built, uint32_t built) {
	// Its local that the original passes on: the message.
	constexpr uint32_t depth = sizeof(PalaceMessageLayout);
	const PalaceMessage message(c, c.esp - depth);
	direct_at<net::message_make>(c, depth, net::MessageHead(c, message.addr), PalaceMessage::kind, depth, 0u, int32_t{net::to_all});
	guest_copy(c, message.parts().addr, parts.addr, Palace::count * 4);
	message.achievements() = achievements;
	message.levels_built() = levels_built;
	message.levels_offered() = levels_offered;
	message.built() = built;
	message.player() = player;
	// Its kind, which the maker stores in the head (0x0049b007), is none of
	// those the original's switch (0x004758aa) sends in any state of the
	// connection.
	if (self.started()) direct_at<civ3::net::message_send>(c, depth, static_cast<int32_t>(0), civ3::net::MessageHead(c, message.addr), static_cast<uint32_t>(8));
}

} // namespace civ3::ui

namespace civ3::palaces {

void upgrade(rc::Cpu&, Palace self) {
	self.levels_offered() = static_cast<int32_t>(static_cast<uint32_t>(self.levels_to_build().get()) +
	                                             static_cast<uint32_t>(self.levels_built().get()));
}

bool can_upgrade(rc::Cpu& c, Palace self) {
	// The original adds them as the machine's integers wrap.
	const int32_t earned = static_cast<int32_t>(static_cast<uint32_t>(self.levels_to_build().get()) +
	                                            static_cast<uint32_t>(self.levels_built().get()));
	if (self.levels_offered() >= earned) return false;
	// The view's places, the most parts of a style its last load read, but
	// at least 17: they are 0 until it first loads (palace_view_init,
	// 0x0057b524), and the game's Text\PalaceView.txt has 17 of each style.
	constexpr int32_t least_places = 0x11;
	int32_t places = PalaceView(c, globals::palace_view).most_parts();
	if (places <= least_places) places = least_places;
	return self.levels_offered() < places;
}

void reset(rc::Cpu&, Palace self) {
	self.achievements() = 0;
	for (uint32_t k = 0; k < Palace::count; ++k) self.parts()[k] = -1;
	self.levels_built() = 0;
	self.levels_to_build() = 0;
	self.built() = 0;
}

} // namespace civ3::palaces

CIV3_ADAPTER(palace_view_show, civ3::ui::palace_view_show);
CIV3_ADAPTER(palace_view_reset, civ3::ui::palace_view_reset);
CIV3_ADAPTER(palace_view_load, civ3::ui::palace_view_load);
CIV3_ADAPTER(palace_view_unload, civ3::ui::palace_view_unload);
CIV3_ADAPTER(palace_view_paint, civ3::ui::palace_view_paint);
CIV3_ADAPTER(palace_view_hover, civ3::ui::palace_view_hover);
CIV3_ADAPTER(palace_view_click, civ3::ui::palace_view_click);
CIV3_ADAPTER(palace_view_key, civ3::ui::palace_view_key);
CIV3_ADAPTER(palace_view_command, civ3::ui::palace_view_command);
CIV3_ADAPTER(mp_send_palace, civ3::ui::mp_send_palace);
CIV3_ADAPTER(palace_upgrade, civ3::palaces::upgrade);
CIV3_ADAPTER(palace_can_upgrade, civ3::palaces::can_upgrade);
CIV3_ADAPTER(palace_reset, civ3::palaces::reset);

// The view's constructor (0x0057b2c0): its form, its close button, its five
// styles' buttons and fifteen pictures (the iterators' arrays), its picture
// and its surface of the parts to choose; then its vtables.
CIV3_THISCALL(palace_view_construct, 0) {
	const civ3::PalaceView self(c, c.ecx);
	civ3::call_method(c, civ3_form_construct, self.addr);
	civ3::direct<civ3::ui::button_construct>(c, self.close_button());
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, civ3::gaddr<void>(self.style_buttons()[0].addr), civ3::Button::size,
	                                                        int32_t{civ3::PalaceView::styles}, civ3::entries::button_construct,
	                                                        civ3::entries::button_destruct);
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, civ3::gaddr<void>(self.style_pictures()[0].addr), civ3::Sprite::size,
	                                                        int32_t{3 * civ3::PalaceView::styles}, civ3::entries::sprite_construct,
	                                                        civ3::entries::sprite_destruct);
	civ3::call_method(c, civ3_sprite_construct, self.picture().addr);
	civ3::call_method(c, civ3_surface_construct, self.surface().addr);
	self.form().window().vtable() = civ3::globals::palace_view_vtable;
	self.form().surface().vtable() = civ3::globals::palace_view_part_vtable;
	return self.addr;
}

// Its destructor (0x0057b3a0): its vtables, each style's sprites (their
// new[]'s array's vector deleting destructor) and places to build first, the
// places, then its members' destructors, the last first, the close button's
// inlined.
CIV3_THISCALL(palace_view_destruct, 0) {
	const civ3::PalaceView self(c, c.ecx);
	self.form().window().vtable() = civ3::globals::palace_view_vtable;
	self.form().surface().vtable() = civ3::globals::palace_view_part_vtable;
	for (uint32_t k = 0; k < civ3::PalaceView::styles; ++k) {
		if (const uint32_t sprites = self.style_sprites()[k]) civ3::call_virtual(c, sprites, 0, {3});
		if (const uint32_t needs = self.part_needs()[k]) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(needs));
	}
	if (const uint32_t places = self.places()) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(places));
	civ3::call_method(c, civ3_surface_destruct, self.surface().addr);
	self.picture().vtable() = civ3::globals::sprite_vtable;
	civ3::call_method(c, civ3_sprite_release, self.picture().addr);
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>(self.style_pictures()[0].addr), civ3::Sprite::size,
	                                                       int32_t{3 * civ3::PalaceView::styles}, civ3::entries::sprite_destruct);
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>(self.style_buttons()[0].addr), civ3::Button::size,
	                                                       int32_t{civ3::PalaceView::styles}, civ3::entries::button_destruct);
	civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, 0, self.close_button());
	return civ3::call_method(c, civ3_form_destruct, self.addr);
}

// The global view's destroyer at exit (0x0057b2b0), which
// palace_view_initialize registers.
CIV3_CDECL(palace_view_destroy) { return civ3::call_method(c, civ3_palace_view_destruct, civ3::globals::palace_view); }

// Its scalar deleting destructor, slot 0 of its vtable, and the same from its
// surface's (slot 0xc), which `this` 0x274 into the form is.
CIV3_THISCALL(palace_view_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_palace_view_destruct, self);
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
}
CIV3_THISCALL(palace_view_delete_from_surface, 1) {
	return civ3::call_method(c, civ3_palace_view_delete, c.ecx - civ3::Form::surface_at, {A(0)});
}
