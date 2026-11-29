#include "civ3/engine/window.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/ui/palace_view.h"
#include "civ3/game/prefs.h"
#include "civ3/ui/front_end.h"
#include "civ3/guest/code.h"
#include "civ3/guest/bytes.h"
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
#include "civ3/guest/frame.h"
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

int32_t screen_w() { return civ3::the_scenario().screen_width(); }
int32_t screen_h() { return civ3::the_scenario().screen_height(); }

// The picture's place on the screen: centred.
int32_t left_of(PalaceView self) { return (screen_w() - self.picture().width()) / 2; }
int32_t top_of(PalaceView self) { return (screen_h() - self.picture().height()) / 2; }

Palace palace_of(PalaceView self) { return Palace(self.palace()); }

// The style shown's array at `field` (part_counts, style_sprites or
// part_needs), read by the style whatever it is, as the original's.
int32_t count_of_style(PalaceView self) {
	return static_cast<int32_t>(self.part_counts()[self.style()].get());
}

// Whether the style shown's part `i` may be built: not built, within the
// style's count (the original allows one past it), and every place it needs
// built.
bool may_build(PalaceView self, uint32_t built, int32_t i) {
	if (built & (1u << (static_cast<uint32_t>(i) & 31))) return false;
	if (i < 0 || i > count_of_style(self)) return false;
	const uint32_t needs = Bytes(self.part_needs()[self.style()]).at<uint32_t>(4 * static_cast<uint32_t>(i)).get();
	return (needs & built) == needs;
}

// A part's place on the picture.
int32_t place_x(PalaceView self, int32_t i) { return Bytes(self.places()).at<int32_t>(8 * static_cast<uint32_t>(i)); }
int32_t place_y(PalaceView self, int32_t i) { return Bytes(self.places()).at<int32_t>(8 * static_cast<uint32_t>(i) + 4); }

// The palace's view drawn with the parts its palace may build next, where it
// has levels to build: its surface cleared (to colour 0xff), then each part
// of the style shown that is not built at its place and whose places to be
// built first all are, at its place on the picture, which is centred on the
// screen. The style and the palace are read anew for each part, and the
// style's arrays by it whatever it is, as the original's.
void draw_choices(PalaceView self) {
	const int32_t sw = civ3::the_scenario().screen_width(), sh = civ3::the_scenario().screen_height();
	const int32_t ox = (sw - self.picture().width()) / 2, oy = (sh - self.picture().height()) / 2;
	if (!Palace(self.palace()).levels_to_build()) return;
	const Surface surface = self.surface();
	engine::surface_fill(surface, 0, 0, static_cast<uint32_t>(sw), static_cast<uint32_t>(sh), 0xff);
	for (int32_t i = 0; i < self.part_counts()[self.style().get()]; ++i) {
		const int32_t count = self.part_counts()[self.style().get()];
		const uint32_t built = Palace(self.palace()).built();
		if (built & (1u << (static_cast<uint32_t>(i) & 31)) || i < 0 || i > count) continue;
		const uint32_t needs = Bytes(self.part_needs()[self.style().get()].get()).at<uint32_t>(4 * static_cast<uint32_t>(i)).get();
		if ((needs & built) != needs) continue;
		const Bytes place = Bytes(self.places().get()) + 8 * static_cast<uint32_t>(i);
		const Sprite sprite(self.style_sprites()[self.style().get()].get().plus(static_cast<uint32_t>(i)));
		engine::sprite_draw_keyed(sprite, surface, static_cast<uint32_t>(place.at<int32_t>(0).get() + ox), static_cast<uint32_t>(place.at<int32_t>(4).get() + oy), static_cast<uint32_t>(i), Palette(0));
	}
}

} // namespace

void palace_view_reset(PalaceView self) { self.style() = -1; }

int32_t palace_view_load(PalaceView self) {
	uint8_t name_storage[0x104]{};
	alignas(uint32_t) uint8_t rect_storage[sizeof(UiRectLayout)]{};
	// Its locals that the original passes on: the surface each picture is
	// read into, the name buffer of the pictures' paths and the text's
	// sections, and the window's rectangle.
	civ3::storage_t<Surface> pictures_storage{};
	const Surface pictures = civ3::local_view<Surface>(pictures_storage);
	const gaddr<char> name = civ3::local_view<uint8_t[0x104]>(name_storage).ptr().as<char>();
	const gaddr<uint8_t> rect = civ3::local_view<uint8_t[sizeof(UiRectLayout)]>(rect_storage).ptr();
	const Scenario scenario = civ3::the_scenario();
	const auto resolve = [&](gaddr<const char> path) {
		return paths::scenario_resolve(scenario, gaddr<const char>(path), true);
	};
	// A section of Text\PalaceView.txt opened: whether it was.
	const auto open = [&](gaddr<const char> key) {
		const gaddr<char> path = resolve(::source_literals::str_palace_view_txt.ptr());
		return civ3::engine::text_open(path, key) == 0;
	};
	const auto set_name = [&](std::string_view a, std::string_view b) {
		Bytes(name).strcpy(std::string(a).append(b).c_str());
	};
	// A picture read into the surface and copied into `sprite`: whether it
	// was read.
	const auto read_picture = [&](Sprite sprite, bool checked) {
		const uint32_t status = civ3::engine::pcx_read(pictures, resolve(name), civ3::Palette::none(), 0, 0x100, 1);
		if (checked && status) return false;
		uint32_t w = 0, h = 0;
		if (const JglSurface jgl = *pictures.jgl_surface()) {
			h = jgl.height();
			if (const JglSurface again = *pictures.jgl_surface()) w = again.width();
		}
		civ3::engine::sprite_copy_surface(sprite, pictures, 0, 0, w, h, 1, 1);
		return true;
	};
	// The next line's first field, as a path under art\PalaceView\ in the
	// name buffer.
	const auto read_path = [&] {
		civ3::engine::text_read_line();
		const gaddr<char> field = civ3::engine::text_read_field();
		Bytes(name).strcpy(art_folder);
		Bytes(name).strcat(Bytes(field));
	};
	const auto failed = [&] {
		civ3::engine::surface_destruct(pictures);
		return 1;
	};

	civ3::engine::surface_construct(pictures);
	self.loaded() = 0;
	const int32_t sw = screen_w(), sh = screen_h();
	civ3::engine::surface_init(self.surface(), static_cast<uint32_t>(sw), static_cast<uint32_t>(sh), 8, 1, 0, 0);
	civ3::engine::surface_fill(self.surface(), 0, 0, static_cast<uint32_t>(screen_w()), static_cast<uint32_t>(screen_h()), no_part);
	for (const auto& [k, v] : {std::pair{0u, 0}, std::pair{1u, 0}, std::pair{2u, screen_w()}, std::pair{3u, screen_h()}})
		Bytes(rect).at<int32_t>(4 * k) = v;
	if (engine::window_set_rect(self.form(), UiRect(rect.as<UiRect>()), nullptr, 0, Window::none(), Window::none(), civ3::engine::WindowFrameMetrics::none())) return failed();
	set_name(art_folder, "bkgr.pcx");
	// The background's read is not checked.
	read_picture(self.picture(), false);
	const int32_t ox = left_of(self), oy = top_of(self);
	self.most_parts() = 0;
	for (uint32_t k = 0; k < PalaceView::styles; ++k) {
		set_name("PVFNAME_", style_names[k]);
		if (!open(name)) return failed();
		civ3::engine::text_read_line();
		int32_t count = static_cast<int32_t>(civ3::engine::text_read_number());
		if (count > parts_most) count = parts_most;
		if (self.most_parts() < count) self.most_parts() = count;
		const gaddr<void> block = crt::operator_new(static_cast<uint32_t>(count) * PalaceView::sprite_size + SpriteArray::header_size);
		gaddr<Sprite> sprites = nullptr;
		if (block) {
			// new[]'s block: the count in the dword before the sprites.
			deref(block.as<int32_t>()) = count;
			sprites = (block.as<uint8_t>() + SpriteArray::header_size).as<Sprite>();
			crt::eh_vector_constructor_iterator(sprites, PalaceView::sprite_size, count, civ3::code_of<&civ3::engine::sprite_construct>(), civ3::code_of<&civ3::engine::sprite_destruct>());
		}
		self.style_sprites()[k] = sprites;
		self.part_counts()[k] = count;
		self.part_needs()[k] = crt::operator_new(static_cast<uint32_t>(count) * 4);
		for (int32_t i = 0; i < count; ++i) {
			read_path();
			if (!read_picture(self.style_sprites()[k][i], true)) return failed();
		}
		set_name("PVRULES_", style_names[k]);
		if (!open(name)) return failed();
		for (int32_t i = 0; i < count; ++i) {
			const auto needs = [&] { return Bytes(self.part_needs()[k]).at<uint32_t>(4 * static_cast<uint32_t>(i)); };
			needs() = 0;
			civ3::engine::text_read_line();
			const gaddr<char> field = civ3::engine::text_read_field();
			if (static_cast<int32_t>(Bytes(field).str().size()) != count) return failed();
			for (int32_t j = 0; j < count; ++j) {
				const uint8_t digit = Bytes(field + static_cast<uint32_t>(j)).at<uint8_t>(0).get();
				if (digit != '0' && digit != '1') return failed();
				if (digit == '1') needs() |= 1u << (static_cast<uint32_t>(j) & 31);
			}
		}
		set_name("PVICONS_", style_names[k]);
		if (!open(name)) return failed();
		for (uint32_t j = 0; j < pictures_per_style; ++j) {
			read_path();
			if (!read_picture(self.style_pictures()[pictures_per_style * k + j], true)) return failed();
		}
	}
	self.places() = crt::operator_new(static_cast<uint32_t>(self.most_parts()) << 3);
	if (!open(::source_literals::str_pv_sprite_xlocs.ptr()) || !self.places().get()) return failed();
	for (int32_t i = 0; i < self.most_parts(); ++i) {
		civ3::engine::text_read_line();
		Bytes(self.places()).at<int32_t>(8 * static_cast<uint32_t>(i)) = static_cast<int32_t>(civ3::engine::text_read_number());
		if (place_x(self, i) < 0) return failed();
	}
	if (!open(::source_literals::str_pv_sprite_ylocs.ptr())) return failed();
	for (int32_t i = 0; i < self.most_parts(); ++i) {
		civ3::engine::text_read_line();
		Bytes(self.places()).at<int32_t>(8 * static_cast<uint32_t>(i) + 4) = static_cast<int32_t>(civ3::engine::text_read_number());
		if (place_y(self, i) < 0) return failed();
	}
	self.loaded() = 1;
	civ3::engine::surface_release(pictures);
	self.close_box()[0] = ox + close_x;
	self.close_box()[1] = oy + close_y;
	self.close_box()[2] = self.close_box()[0] + close_size;
	self.close_box()[3] = self.close_box()[1] + close_size;
	const auto box = [&](uint32_t k) { return int32_t{self.close_box()[k]}; };
	civ3::ui::button_create(self.close_button(), nullptr, PalaceView::close_id, box(0), box(1), box(2) - box(0), box(3) - box(1), self.ptr(), 0);
	for (uint32_t k = 0; k < 3; ++k) self.close_button().images()[k] = art_assets::exit_x_sprites()[k];
	civ3::engine::surface_destruct(pictures);
	return 0;
}

void palace_view_unload(PalaceView self) {
	civ3::engine::surface_release(self.surface());
	self.close_button().as<::civ3::Window>().reset();
	civ3::engine::sprite_release(self.picture());
	for (uint32_t k = 0; k < PalaceView::styles; ++k) {
		for (int32_t i = 0; i < self.part_counts()[k]; ++i)
			civ3::engine::sprite_release(self.style_sprites()[k][i]);
		// The sprites' new[]'s array: its vector deleting destructor, with
		// delete[]'s flags.
		if (const Sprite sprites = *self.style_sprites()[k]) sprites.delete_vector(3);
		self.style_sprites()[k] = nullptr;
		crt::operator_delete(self.part_needs()[k].get());
		self.part_needs()[k] = nullptr;
		self.part_counts()[k] = 0;
		for (uint32_t j = 0; j < pictures_per_style; ++j)
			civ3::engine::sprite_release(self.style_pictures()[pictures_per_style * k + j]);
	}
	civ3::engine::form_reset(self.as<civ3::Form>());
}

void palace_view_paint(PalaceView self) {
	// Its local that the original passes on: the game popup of the
	// instructions.
	const int32_t ox = left_of(self), oy = top_of(self);
	if (!self.loaded()) {
		self.as<::civ3::Window>().close();
		return;
	}
	const Surface surface = self.form().surface();
	civ3::engine::sprite_draw(self.picture(), surface, static_cast<uint32_t>(ox), static_cast<uint32_t>(oy), civ3::Palette::none());
	for (int32_t i = 0; i < parts_most; ++i) {
		const Palace palace = palace_of(self);
		if (!(palace.built() & (1u << (static_cast<uint32_t>(i) & 31)))) continue;
		// The style's sprites by the part's style, whatever it is, as the
		// original reads them.
		const Sprite sprite = self.style_sprites()[palace.parts()[i]][i];
		civ3::engine::sprite_draw(sprite, surface, static_cast<uint32_t>(place_x(self, i) + ox), static_cast<uint32_t>(place_y(self, i) + oy), civ3::Palette::none());
	}
	if (palace_of(self).levels_to_build() && count_of_style(self) > 0) {
		for (int32_t i = 0; i < count_of_style(self); ++i) {
			if (!may_build(self, palace_of(self).built(), i) || self.hover() != i) continue;
			const Sprite sprite = self.style_sprites()[self.style()][i];
			civ3::engine::sprite_draw_tinted(sprite, surface, static_cast<uint32_t>(place_x(self, i) + ox), static_cast<uint32_t>(place_y(self, i) + oy), hover_shade, civ3::Palette::none(), 0);
		}
	}
	const auto box = [&](uint32_t k) { return int32_t{self.close_box()[k]}; };
	civ3::ui::button_create(self.close_button(), nullptr, PalaceView::close_id, box(0), box(1), box(2) - box(0), box(3) - box(1), self.ptr(), 0);
	for (uint32_t k = 0; k < 3; ++k) self.close_button().images()[k] = art_assets::exit_x_sprites()[k];
	self.close_button().as<::civ3::Window>().refresh();
	const Palace palace = palace_of(self);
	if (!palace.levels_to_build() || palace.levels_built() >= self.most_parts()) {
		for (uint32_t k = 0; k < PalaceView::styles; ++k) self.style_buttons()[k].as<::civ3::Window>().close();
		return;
	}
	for (uint32_t k = 0; k < PalaceView::styles; ++k) {
		const Button button = self.style_buttons()[k];
		const Sprite up = self.style_pictures()[pictures_per_style * k];
		const int32_t x = ox + style_x + style_step * static_cast<int32_t>(k), y = oy + style_y;
		civ3::ui::button_create(button, nullptr, static_cast<int32_t>(k), x, y, up.width(), up.height(), self.ptr(), 0);
		const gaddr<const char> label = civ3::text_labels()[style_labels / 4 + k].get();
		civ3::ui::button_set_tooltip(button, civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), label));
		const auto picture = [&](uint32_t j) { return self.style_pictures()[pictures_per_style * k + j]; };
		if (self.style() == static_cast<int32_t>(k)) {
			for (uint32_t j = 0; j < 3; ++j) button.images()[j] = picture(2);
		} else {
			button.images()[0] = picture(0);
			button.images()[1] = picture(1);
			button.images()[2] = picture(1);
		}
		button.as<::civ3::Window>().refresh();
	}
	const Player viewer = player(static_cast<uint32_t>(civ3::the_main_screen().screen_player().get()));
	if (civ3::bytes_of(viewer.flags()).at<uint8_t>(0).get() & instructions_shown) return;
	if (!palace_of(self).levels_to_build()) return;
	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	construct_game_popup(popup);
	net::set_base_script_text(popup.popup(), ::source_literals::str_palace_instructions.ptr());
	civ3::ui::popup_show(popup.as<civ3::Popup>(), 0, 0);
	const Player again = player(static_cast<uint32_t>(civ3::the_main_screen().screen_player().get()));
	again.flags() = again.flags() | instructions_shown;
	game_popup_destruct(popup);
}

void palace_view_hover(PalaceView self, int32_t x, int32_t y) {
	const int32_t was = self.hover();
	self.hover() = static_cast<int32_t>(civ3::engine::surface_get_pixel(self.surface(), static_cast<uint32_t>(x), static_cast<uint32_t>(y)));
	if (self.hover() == static_cast<int32_t>(no_part)) self.hover() = -1;
	if (was == self.hover()) return;
	// The sound of a part under the mouse, where its file is loaded (the
	// interface sound's inner object's slot 0x60).
	const SoundProxy sound = interface_sounds()[sound_hover];
	if (const SoundProxy inner = *sound.inner(); inner && civ3::engine::library_sound(inner).is_loaded()) {
		const Palace palace = palace_of(self);
		if (may_build(self, palace.built(), self.hover()) && palace.levels_to_build())
			civ3::game::play_sound_effect(sound_hover);
	}
	self.as<::civ3::Window>().refresh();
}

void palace_view_click(PalaceView self, int32_t x, int32_t y) {
	const Surface surface = self.surface();
	if (static_cast<int32_t>(civ3::engine::surface_get_pixel(surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y))) != self.hover()) return;
	if (palace_of(self).levels_to_build()) civ3::game::play_sound_effect(sound_build);
	const int32_t style = self.style(), part = self.hover();
	const Palace palace = palace_of(self);
	if (palace.levels_to_build()) {
		palace.levels_to_build() = palace.levels_to_build() - 1;
		palace.parts()[part] = style;
		palace.built() = palace.built() | (1u << (static_cast<uint32_t>(part) & 31));
		palace.levels_built() = palace.levels_built() + 1;
	}
	if (civ3::net::is_multiplayer())
		mp_send_palace(the_mp_object(), civ3::the_main_screen().screen_player().get(), palace.achievements().get(), palace.parts().ptr().as<const int32_t>(), palace.levels_offered().get(), palace.levels_built().get(), palace.built().get());
	draw_choices(self);
	self.hover() = static_cast<int32_t>(civ3::engine::surface_get_pixel(surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y)));
	self.as<::civ3::Window>().refresh();
}

uint32_t palace_view_key(PalaceView self, int32_t, int32_t key) {
	const bool kept = (key >= key_f1 && key <= key_f8) || key == key_f10 || key == key_f11;
	if (key == key_return || key == key_escape || kept) {
		palace_view_unload(self);
		self.as<::civ3::Window>().close();
		if (kept) self.pending_key() = key;
	}
	return 1;
}

void palace_view_command(PalaceView self, int32_t id) {
	if (id == PalaceView::close_id) {
		civ3::game::play_sound_effect(sound_close);
		palace_view_unload(self);
		self.as<::civ3::Window>().close();
		return;
	}
	if (id < 0 || id >= static_cast<int32_t>(PalaceView::styles)) return;
	civ3::game::play_sound_effect(sound_style);
	self.style() = id;
	if (!palace_of(self).levels_to_build()) return;
	draw_choices(self);
	self.as<::civ3::Window>().refresh();
}

void palace_view_show(PalaceView self, Palace palace) {
	if (civ3::net::is_multiplayer() && civ3::engine::window_shown(the_right_click_menu().menu().as<civ3::Window>()))
		window_dismiss(the_right_click_menu().menu().form().window());
	self.pending_key() = 0;
	self.palace() = palace;
	if (self.style() == -1) {
		const Player viewer = player(static_cast<uint32_t>(civ3::the_main_screen().screen_player().get()));
		self.style() = civ3::the_scenario().civilizations()[viewer.race()].culture_group();
	}
	if (palace_view_load(self) == 0) {
		draw_choices(self);
		window_open(self.as<Window>(), 0u);
		civ3::ui::close_popups(0);
		self.as<::civ3::Window>().run(0, 0, 0);
	}
	if (const int32_t key = self.pending_key()) {
		platform::window::post_key_down(static_cast<platform::input::Key>(key));
		self.pending_key() = 0;
	}
}

void mp_send_palace(MpObject self, int32_t player, uint32_t achievements, gaddr<const int32_t> parts, int32_t levels_offered, int32_t levels_built, uint32_t built) {
	// Its local that the original passes on: the message.
	constexpr uint32_t depth = sizeof(PalaceMessageLayout);
	civ3::storage_t<PalaceMessage> message_storage{};
	const PalaceMessage message = civ3::local_view<PalaceMessage>(message_storage);
	net::message_make(message.as<net::MessageHead>(), PalaceMessage::kind, depth, 0u, int32_t{net::to_all});
	civ3::bytes_of(message.parts()).copy(Bytes(parts), Palace::count * sizeof(int32_t));
	message.achievements() = achievements;
	message.levels_built() = levels_built;
	message.levels_offered() = levels_offered;
	message.built() = built;
	message.player() = player;
	// Its kind, which the maker stores in the head (0x0049b007), is none of
	// those the original's switch (0x004758aa) sends in any state of the
	// connection.
	if (self.started()) civ3::net::message_send(static_cast<int32_t>(0), message.as<civ3::net::MessageHead>(), static_cast<uint32_t>(8));
}

} // namespace civ3::ui

// The view's constructor (0x0057b2c0): its form, its close button, its five
// styles' buttons and fifteen pictures (the iterators' arrays), its picture
// and its surface of the parts to choose; then its vtables.
civ3::PalaceView civ3::ui::palace_view_construct(const civ3::PalaceView self) {
	civ3::engine::form_construct(self.as<civ3::Form>());
	civ3::ui::button_construct(self.close_button());
	civ3::crt::eh_vector_constructor_iterator(self.style_buttons()[0].ptr(), civ3::Button::size, int32_t{civ3::PalaceView::styles}, civ3::code_of<&civ3::ui::button_construct>(), civ3::code_of<&civ3::ui::button_destruct>());
	civ3::crt::eh_vector_constructor_iterator(self.style_pictures()[0].ptr(), civ3::Sprite::size, int32_t{3 * civ3::PalaceView::styles}, civ3::code_of<&civ3::engine::sprite_construct>(), civ3::code_of<&civ3::engine::sprite_destruct>());
	civ3::engine::sprite_construct(self.picture());
	civ3::engine::surface_construct(self.surface());
	self.form().window().vtable() = CIV3_VTABLE(palace_view_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(palace_view_part_vtable);
	return self;
}
// Its destructor (0x0057b3a0): its vtables, each style's sprites (their
// new[]'s array's vector deleting destructor) and places to build first, the
// places, then its members' destructors, the last first, the close button's
// inlined.
uint32_t civ3::ui::palace_view_destruct(const civ3::PalaceView self) {
	self.form().window().vtable() = CIV3_VTABLE(palace_view_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(palace_view_part_vtable);
	for (uint32_t k = 0; k < civ3::PalaceView::styles; ++k) {
		if (const civ3::Sprite sprites = *self.style_sprites()[k]) sprites.delete_vector(3);
		if (const civ3::gaddr<void> needs = self.part_needs()[k]) civ3::crt::operator_delete(needs);
	}
	if (const civ3::gaddr<void> places = self.places()) civ3::crt::operator_delete(places);
	civ3::engine::surface_destruct(self.surface());
	self.picture().vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::engine::sprite_release(self.picture());
	civ3::crt::eh_vector_destructor_iterator(self.style_pictures()[0].ptr(), civ3::Sprite::size, int32_t{3 * civ3::PalaceView::styles}, civ3::code_of<&civ3::engine::sprite_destruct>());
	civ3::crt::eh_vector_destructor_iterator(self.style_buttons()[0].ptr(), civ3::Button::size, int32_t{civ3::PalaceView::styles}, civ3::code_of<&civ3::ui::button_destruct>());
	civ3::ui::button_destruct(self.close_button());
	return civ3::engine::form_destruct(self.as<civ3::Form>());
}
// The global view's destroyer at exit (0x0057b2b0), which
// palace_view_initialize registers.
uint32_t civ3::ui::palace_view_destroy() { return civ3::ui::palace_view_destruct(civ3::the_palace_view()); }
// Its scalar deleting destructor, slot 0 of its vtable, and the same from its
// surface's (slot 0xc), which `this` 0x274 into the form is.
civ3::PalaceView civ3::ui::palace_view_delete(civ3::PalaceView self, uint32_t flags) {
	civ3::ui::palace_view_destruct(self);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}
civ3::PalaceView civ3::ui::palace_view_delete_from_surface(civ3::Surface surface, uint32_t flags) {
	return civ3::ui::palace_view_delete(civ3::Form::from_surface(surface).as<civ3::PalaceView>(), flags);
}
