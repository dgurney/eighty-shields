// The Civilopedia's form (civ3/include/civ3/ui/civilopedia_form.h).

#include "civ3/ui/civilopedia_form.h"

#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/engine/drawing.h"
#include "civ3/game/labels.h"
#include "civ3/override.h"
#include "civ3/ui/civilopedia_entry.h"
#include "civ3/ui/civilopedia_section.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/regions.h"

CIV3_HAND_WRITTEN(button_construct);
CIV3_HAND_WRITTEN(cursor_refresh);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(play_named_sound);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(popup_part_construct);
CIV3_HAND_WRITTEN(popup_part_destruct);
CIV3_HAND_WRITTEN(scroll_bar_reset);
CIV3_HAND_WRITTEN(sounds_on);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_draw_text_at);
CIV3_HAND_WRITTEN(surface_draw_text_centered_at_with_font);
CIV3_HAND_WRITTEN(surface_draw_text_right_with_font);
CIV3_HAND_WRITTEN(surface_get_pixel);
CIV3_HAND_WRITTEN(surface_reset_links);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(window_blit);
CIV3_HAND_WRITTEN(window_set_cursor);
CIV3_RECOMPILED(civilopedia_clear);

namespace civ3::ui {

namespace {

using Entry = CivilopediaEntry;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t length(const rc::Cpu& c, uint32_t text) { return static_cast<uint32_t>(std::strlen(ptr(c, text))); }

uint32_t rgb565(rc::Cpu& c) { return call_virtual(c, rc::rd32(c.mem, globals::jgl), 0xb4); }

uint32_t label(rc::Cpu& c, uint32_t offset) {
	return call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer,
	                   {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
}

// The labels the form draws.
constexpr uint32_t title_label = 0x590;         // "CIVILOPEDIA"
constexpr uint32_t invalid_entry_label = 0x5d8; // "Invalid Entry"
constexpr uint32_t effects_label = 0x5e4;       // "Effects"
constexpr uint32_t previous_label = 0x5e8;      // "Previous"
constexpr uint32_t more_label = 0x4a0;          // "More"

// A button's slots that show it, hide it and take it down.
constexpr uint32_t button_show = 0x124, button_hide = 0x8, button_remove = 0x170;
// A jgl surface's slot that gives its background colour [guess].
constexpr uint32_t jgl_background = 0xc0;
// The cursors: the arrow and the hand.
constexpr uint32_t arrow_cursor = 0x7f00, hand_cursor = 0x7f89;

// The section of an entry's kind: the index for the invalid entry's.
uint32_t section_of(int32_t kind) {
	static constexpr uint8_t sections[] = {Civilopedia::concepts,      Civilopedia::bonus_resources, Civilopedia::luxury_resources,
	                                       Civilopedia::strategic_resources, Civilopedia::governments, Civilopedia::improvements,
	                                       Civilopedia::advances,      Civilopedia::worker_jobs,     Civilopedia::terrains,
	                                       Civilopedia::units,         Civilopedia::great_wonders,   Civilopedia::small_wonders,
	                                       Civilopedia::tribes};
	return u32(kind) < std::size(sections) ? sections[kind] : uint32_t{Civilopedia::everything};
}

// The alphabet's letter at a point, or 0 off it: four letters of 20 pixels
// in a row of 32. Those past 'Z' are of its last row's empty places.
int8_t letter_at(int32_t x, int32_t y, bool& on) {
	on = x >= 0x224 && x < 0x274 && y - 0x77 >= 0x109 && y - 0x77 < 0x1e9;
	return on ? static_cast<int8_t>((y - 0x180) / 32 * 4 + (x - 0x224) / 20 + 'A') : 0;
}

// The lit letter put out, and the alphabet shown again.
void unlight(rc::Cpu& c, Civilopedia self) {
	if (self.hover_letter() == -1) return;
	self.hover_letter() = -1;
	direct<civilopedia_draw_alphabet>(c, self);
	call_method(c, civ3_window_blit, self.addr);
}

// A step of the history taken, where there is one.
void go(rc::Cpu& c, Civilopedia self, uint32_t step) {
	if (!step) return;
	self.step().set(step);
	direct<civilopedia_show_entry>(c, self, CivilopediaStep(c, step).entry().get(), uint8_t{0});
}

} // namespace

void civilopedia_next(rc::Cpu& c, Civilopedia self) {
	int32_t i = self.current();
	if (i == -1) {
		direct<civilopedia_show_entry>(c, self, self.section(Civilopedia::main), uint8_t{1});
		return;
	}
	const int32_t kind = self.entry(i).kind();
	if (kind == Entry::main_section) return;
	do {
		if (++i == self.count()) i = 0;
	} while (self.entry(i).kind() != kind);
	direct<civilopedia_show_entry>(c, self, i, uint8_t{1});
}

void civilopedia_up(rc::Cpu& c, Civilopedia self) {
	uint32_t section = Civilopedia::main;
	if (self.current() != -1) {
		const int32_t kind = self.entry(self.current()).kind();
		if (kind == Entry::resource_section) section = Civilopedia::resources;
		else if (kind != Entry::section && kind != Entry::main_section) section = section_of(kind);
	}
	direct<civilopedia_show_entry>(c, self, self.section(section), uint8_t{1});
}

void civilopedia_paint(rc::Cpu& c, Civilopedia self) {
	const uint32_t surface = self.surface();
	call_method(c, civ3_surface_reset_links, surface);
	const uint32_t jgl = Surface(c, surface).jgl_surface();
	call_method(c, civ3_form_clear, self.addr, {jgl ? call_virtual(c, jgl, jgl_background) : 0xff});
	// The background of the entry's kind; the first for none and for a
	// second page.
	uint32_t look = 0;
	if (self.current() != -1) {
		const Entry e = self.entry(self.current());
		if (!e.shown_more()) look = rc::rd32(c.mem, globals::civilopedia_kind_backgrounds + 4 * u32(e.kind()));
	}
	call_method(c, civ3_sprite_draw, self.backgrounds()[look].addr, {surface, 0, 0, 0});
	if (const uint32_t title = label(c, title_label))
		call_method(c, civ3_surface_draw_text_right_with_font, surface, {self.fonts()[0], title, 0xd0, 0x17, length(c, title)});
	direct<civilopedia_draw_alphabet>(c, self);

	const auto create = [&](Button button, uint32_t text, int32_t id, int32_t x, int32_t y, int32_t width, int32_t height) {
		direct<button_create>(c, button, gaddr<const char>(text), id, x, y, width, height, gaddr<void>(self.addr), 0u);
	};
	const auto show = [&](Button button) { call_virtual(c, button.addr, button_show); };
	const auto pictures = [&](Button button, uint32_t normal, uint32_t lit, uint32_t pressed) {
		button.images()[0] = normal;
		button.images()[1] = lit;
		button.images()[2] = pressed;
	};
	const Sprite close(c, globals::close_button_sprites);
	create(self.close_button(), 0, Civilopedia::close_id, 0x24c - close.width() / 2, 0x2ac, close.width(), close.height());
	pictures(self.close_button(), close.addr, close.addr + Sprite::size, close.addr + 2 * Sprite::size);
	show(self.close_button());
	// The arrows among the entries, which the main section shows unlit.
	const auto arrow = [&](Button button, const Array<Sprite, 3>& sprites, int32_t id, int32_t x, int32_t y) {
		const Sprite first = sprites[0];
		create(button, 0, id, x, y, first.width(), first.height());
		if (self.current() == self.section(Civilopedia::main)) {
			pictures(button, first.addr, first.addr, first.addr);
			button.sound().set(globals::str_mouseoverleft);
		} else {
			pictures(button, first.addr, sprites[1].addr, sprites[2].addr);
			button.sound().set(0);
		}
		show(button);
	};
	const int32_t up_width = self.up_arrows()[0].width(), back_width = self.back_arrows()[0].width();
	arrow(self.up_button(), self.up_arrows(), Civilopedia::up_id, 0x24c - up_width / 2, 0x14b);
	arrow(self.back_button(), self.back_arrows(), Civilopedia::back_id, 0x243 - back_width / 2 - back_width, 0x15b);
	arrow(self.next_button(), self.next_arrows(), Civilopedia::next_id, self.next_arrows()[0].width() / 2 + 0x256, 0x15b);
	// The history's arrows, unlit where it has no step that way.
	const auto history = [&](Button button, const Array<Sprite, 3>& sprites, int32_t id, int32_t x, uint32_t step) {
		create(button, 0, id, x, 0x17, 0x10, 0x18);
		if (step) {
			pictures(button, sprites[0].addr, sprites[1].addr, sprites[2].addr);
			button.sound().set(globals::str_mouseoverleft);
		} else {
			pictures(button, sprites[2].addr, sprites[2].addr, sprites[2].addr);
			button.sound().set(0);
		}
		show(button);
	};
	history(self.forward_button(), self.forward_arrows(), Civilopedia::forward_id, 0x10c, self.step()->next());
	history(self.backward_button(), self.backward_arrows(), Civilopedia::backward_id, 0xf0, self.step()->previous());

	const Button more = self.more_button();
	if (self.current() == -1) {
		call_virtual(c, more.addr, button_hide);
		call_method(c, civ3_sprite_draw, self.bars()[Entry::invalid].addr, {surface, 0x1a, 0x3b, 0});
		if (const uint32_t text = label(c, invalid_entry_label))
			call_method(c, civ3_surface_draw_text_at, surface, {self.fonts()[1], text, 0x33, 0x41, length(c, text)});
		return;
	}
	call_virtual(c, self.entry(self.current()).addr, Entry::page_slot);
	const Entry e = self.entry(self.current());
	if (e.more_count() <= 0) {
		call_virtual(c, more.addr, button_hide);
		return;
	}
	// The second page's button: a concept's and a civilization's have more
	// text, the others a description.
	const bool text_only = e.kind() == Entry::concept_kind || e.kind() == Entry::civilization;
	const uint32_t name = text_only ? (e.shown_more() ? previous_label : more_label)
	                                : (e.shown_more() ? effects_label : labels::description);
	create(more, label(c, name), Civilopedia::more_id, 0x217, 0xde, 0x66, 0x11);
	pictures(more, self.more_pictures()[0].addr, self.more_pictures()[1].addr, self.more_pictures()[2].addr);
	show(more);
}

void civilopedia_draw_alphabet(rc::Cpu& c, Civilopedia self) {
	// The shown entry's letter: a head's is its list's chosen row's.
	int8_t marked = -1;
	if (self.current() != -1) {
		const Entry e = self.entry(self.current());
		uint32_t name = e.name().addr;
		if (e.is_section()) {
			const ListBox list = CivilopediaSection(c, e.addr).list().box();
			const int32_t id = direct<list_box_selected_id>(c, list.base());
			name = id == -1 ? 0 : self.entry(id).name().addr;
		}
		if (name) marked = civilopedia::first_letter(c, name);
	}
	const uint32_t surface = self.surface(), temp = globals::temp_str;
	const int32_t down = (0x20 - DrawingFont(c, self.fonts()[2]).baseline_height()) / 2;
	for (int32_t i = 0; i < 26; ++i) {
		rc::wr8(c.mem, temp + 1, 0);
		rc::wr8(c.mem, temp, static_cast<uint8_t>('A' + i));
		uint32_t colour = 0x80000000;
		const uint32_t format = rgb565(c);
		if (self.hover_letter() - 'A' == i) colour = format == 1 ? 0x8000b2e0 : 0x80005960;
		else if (marked - 'A' == i) colour = format == 1 ? 0x80000397 : 0x800001d7;
		call_method(c, civ3_surface_set_style0, surface, {colour, ~0u, 2, 2});
		call_method(c, civ3_surface_draw_text_centered_at_with_font, surface,
		            {self.fonts()[2], temp, u32(i % 4 * 20 + 0x22e), u32((i / 4 + 0xc) * 32 + down), length(c, temp)});
	}
	rgb565(c);
	call_method(c, civ3_surface_set_style0, surface, {0x80000000, ~0u, 2, 2});
}

uint32_t civilopedia_key(rc::Cpu& c, Civilopedia self, uint32_t, int32_t key) {
	switch (key) {
	case 0x1b: direct<civilopedia_close>(c, self); break;
	case 0x25:
	case 0x64: go(c, self, self.step()->previous()); break;
	case 0x26:
	case 0x68: direct<civilopedia_up>(c, self); break;
	case 0x27:
	case 0x66: go(c, self, self.step()->next()); break;
	}
	return 1;
}

void civilopedia_click(rc::Cpu& c, Civilopedia self, int32_t x, int32_t y) {
	bool on;
	const int8_t letter = letter_at(x, y, on);
	if (!on) {
		unlight(c, self);
		return;
	}
	if (self.current() == -1 || letter > 'Z') return;
	self.hover_letter() = letter;
	const Entry e = self.entry(self.current());
	const CivilopediaSection head(c, e.is_section() ? e.addr : self.entry(self.section(section_of(e.kind()))).addr);
	head.page() = letter;
	head.paged() = 1;
	// The game's one Civilopedia, whichever this is.
	direct<civilopedia_show_entry>(c, Civilopedia(c, globals::civilopedia), head.entry().place().get(), uint8_t{1});
}

void civilopedia_move(rc::Cpu& c, Civilopedia self, int32_t x, int32_t y) {
	const uint32_t pixel = call_method(c, civ3_surface_get_pixel, self.hit_surface().addr, {u32(x), u32(y)});
	const auto sound = [&] {
		if (call(c, civ3_sounds_on)) call(c, civ3_play_named_sound, {globals::str_mouseoverleft});
	};
	bool on;
	const int8_t letter = letter_at(x, y, on);
	if (on) {
		if (letter > 'Z') {
			unlight(c, self);
		} else if (self.hover_letter() != letter) {
			sound();
			self.hover_letter() = letter;
			direct<civilopedia_draw_alphabet>(c, self);
			call_method(c, civ3_window_blit, self.addr);
		}
		call_method(c, civ3_window_set_cursor, self.addr, {arrow_cursor});
		self.hover() = static_cast<int32_t>(pixel);
		return;
	}
	unlight(c, self);
	// The link of the page's text under the pointer.
	const RegionMap links(c, self.surface() + static_cast<uint32_t>(offsetof(SurfaceLayout, link_spots)));
	const int32_t link = direct<region_map_at>(c, links, x, y, gaddr<uint32_t>(0), gaddr<uint32_t>(0));
	if (link != -1 && link != self.hover()) sound();
	call_method(c, civ3_window_set_cursor, self.addr, {link != -1 ? hand_cursor : arrow_cursor});
	self.hover() = link;
}

uint32_t civilopedia_follow_key(rc::Cpu& c, Civilopedia self, uint32_t, gaddr<const char> key) {
	int32_t found = -1;
	for (int32_t i = 0; i < self.count(); ++i)
		if (!std::strcmp(ptr(c, key.addr), ptr(c, self.entry(i).key().addr))) {
			found = i;
			break;
		}
	direct<civilopedia_show_entry>(c, self, found, uint8_t{1});
	return 0;
}

uint32_t civilopedia_follow(rc::Cpu& c, Civilopedia self, uint32_t, int32_t index) {
	direct<civilopedia_show_entry>(c, self, index, uint8_t{1});
	return 0;
}

void civilopedia_button(rc::Cpu& c, Civilopedia self, int32_t id) {
	const auto sound = [&](uint32_t effect, bool turns) {
		if (turns) self.page_sound() = 0;
		call(c, civ3_play_sound_effect, {effect});
	};
	switch (id) {
	case Civilopedia::close_id:
		sound(1, false);
		direct<civilopedia_close>(c, self);
		break;
	case Civilopedia::next_id:
		sound(0x20, true);
		direct<civilopedia_next>(c, self);
		break;
	case Civilopedia::back_id: {
		// The entry before of the shown one's kind, around from the first
		// to the last.
		sound(0x20, true);
		int32_t i = self.current();
		if (i == -1) {
			direct<civilopedia_show_entry>(c, self, self.section(Civilopedia::main), uint8_t{1});
			break;
		}
		const int32_t kind = self.entry(i).kind();
		if (kind == Entry::main_section) break;
		do {
			if (i <= 0) i = self.count();
			--i;
		} while (self.entry(i).kind() != kind);
		direct<civilopedia_show_entry>(c, self, i, uint8_t{1});
		break;
	}
	case Civilopedia::up_id:
		sound(0x20, true);
		direct<civilopedia_up>(c, self);
		break;
	case Civilopedia::forward_id:
		sound(0x1f, true);
		go(c, self, self.step()->next());
		break;
	case Civilopedia::backward_id:
		sound(0x1f, true);
		go(c, self, self.step()->previous());
		break;
	case Civilopedia::more_id: {
		sound(0x1a, false);
		const Entry e = self.entry(self.current());
		e.shown_more() = !e.shown_more();
		call_virtual(c, self.addr, Civilopedia::refresh_slot);
		break;
	}
	}
}

uint32_t civilopedia_scrolled(rc::Cpu& c, Civilopedia self, int32_t which, int32_t position) {
	Field<int32_t>(c.mem, self.row().addr + 4 * u32(which)) = position;
	return call_virtual(c, self.addr, Civilopedia::refresh_slot);
}

void civilopedia_close(rc::Cpu& c, Civilopedia self) {
	const auto release = [&](uint32_t sprite) { call_method(c, civ3_sprite_release, sprite); };
	for (const Button button : {self.close_button(), self.up_button(), self.back_button(), self.next_button(),
	                            self.forward_button(), self.backward_button()})
		call_virtual(c, button.addr, button_remove);
	for (uint32_t k = 0; k < 3; ++k) {
		release(self.forward_arrows()[k].addr);
		release(self.backward_arrows()[k].addr);
		release(self.more_pictures()[k].addr);
	}
	for (uint32_t k = 0; k < 8; ++k) release(self.advance_boxes()[k].addr);
	// The history, from its first step.
	if (self.step().get()) {
		while (const uint32_t previous = self.step()->previous()) self.step().set(previous);
		while (const uint32_t step = self.step().get()) {
			self.step().set(CivilopediaStep(c, step).next());
			direct<crt::operator_delete>(c, gaddr<void>(step));
		}
	}
	for (uint32_t k = 0; k < 8; ++k) release(globals::civilopedia_covers + Sprite::size * k);
	for (uint32_t k = 0; k < 8; ++k) release(self.backgrounds()[k].addr);
	for (uint32_t k = 0; k < 17; ++k) release(self.bars()[k].addr);
	// The game's one Civilopedia's scroll bars, whichever this is.
	call_method(c, civ3_scroll_bar_reset, globals::civilopedia_text_scroll);
	call_method(c, civ3_scroll_bar_reset, globals::civilopedia_list_scroll);
	call_virtual(c, self.addr, Civilopedia::close_slot);
	if (self.current() != -1) call_virtual(c, self.entry(self.current()).addr, Entry::leave_slot);
	call_method(c, civ3_cursor_refresh, self.addr);
}

namespace {

// Its arrays of sprites, as its constructor makes them, and its popup.
struct SpriteArray {
	uint32_t at;
	int32_t count;
};
constexpr SpriteArray sprite_arrays[] = {
    {offsetof(CivilopediaLayout, backgrounds), 8},     {offsetof(CivilopediaLayout, advance_boxes), 8},
    {offsetof(CivilopediaLayout, bars), 17},           {offsetof(CivilopediaLayout, forward_arrows), 3},
    {offsetof(CivilopediaLayout, backward_arrows), 3}, {offsetof(CivilopediaLayout, more_pictures), 3},
    {offsetof(CivilopediaLayout, back_arrows), 9}};
constexpr uint32_t scroll_bar_size = 0x13c0;
GamePopup popup_of(Civilopedia self) { return {self.mem, self.addr + static_cast<uint32_t>(offsetof(CivilopediaLayout, popup))}; }

} // namespace

Civilopedia civilopedia_construct(rc::Cpu& c, Civilopedia self) {
	call_method(c, civ3_popup_part_construct, self.addr);
	construct_game_popup(c, 0, popup_of(self));
	for (const SpriteArray& a : sprite_arrays)
		direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(self.addr + a.at), Sprite::size, a.count,
		                                            entries::sprite_construct, entries::sprite_destruct);
	for (const Button button : {self.close_button(), self.up_button(), self.next_button(), self.back_button(),
	                            self.forward_button(), self.backward_button(), self.more_button()})
		call_method(c, civ3_button_construct, button.addr);
	call_method(c, civ3_surface_construct, self.hit_surface().addr);
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(self.text_scroll().addr), scroll_bar_size, 2,
	                                            entries::scroll_bar_construct, entries::scroll_bar_destruct);
	self.form().window().vtable() = globals::civilopedia_vtable;
	self.form().surface().vtable() = globals::civilopedia_surface_vtable;
	self.entries() = 0;
	self.count() = 0;
	rc::wr8(c.mem, self.texts().addr, 0);
	rc::wr8(c.mem, self.icons().addr, 0);
	return self;
}

void civilopedia_destruct(rc::Cpu& c, Civilopedia self) {
	self.form().window().vtable() = globals::civilopedia_vtable;
	self.form().surface().vtable() = globals::civilopedia_surface_vtable;
	call_method(c, civ3_civilopedia_clear, self.addr);
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.text_scroll().addr), scroll_bar_size, 2,
	                                           entries::scroll_bar_destruct);
	call_method(c, civ3_surface_destruct, self.hit_surface().addr);
	for (const Button button : {self.more_button(), self.backward_button(), self.forward_button(), self.back_button(),
	                            self.next_button(), self.up_button(), self.close_button()})
		destruct_popup_button<Inline::once>(c, 0, button);
	for (size_t k = std::size(sprite_arrays); k-- > 0;)
		direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.addr + sprite_arrays[k].at), Sprite::size,
		                                           sprite_arrays[k].count, entries::sprite_destruct);
	constexpr GamePopupInlines inlines{Inline::once, Inline::once, Inline::once, Inline::once, Inline::once};
	destruct_game_popup<inlines>(c, 0, popup_of(self));
	call_method(c, civ3_popup_part_destruct, self.addr);
}

Civilopedia civilopedia_delete(rc::Cpu& c, Civilopedia self, uint32_t flags) {
	direct<civilopedia_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

Civilopedia civilopedia_delete_from_surface(rc::Cpu& c, uint32_t surface, uint32_t flags) {
	return direct<civilopedia_delete>(c, Civilopedia(c, surface - Form::surface_at), flags);
}

} // namespace civ3::ui

CIV3_ADAPTER(civilopedia_construct, civ3::ui::civilopedia_construct);
CIV3_ADAPTER(civilopedia_destruct, civ3::ui::civilopedia_destruct);
CIV3_ADAPTER(civilopedia_delete, civ3::ui::civilopedia_delete);
CIV3_ADAPTER(civilopedia_delete_from_surface, civ3::ui::civilopedia_delete_from_surface);
CIV3_ADAPTER(civilopedia_next, civ3::ui::civilopedia_next);
CIV3_ADAPTER(civilopedia_up, civ3::ui::civilopedia_up);
CIV3_ADAPTER(civilopedia_paint, civ3::ui::civilopedia_paint);
CIV3_ADAPTER(civilopedia_draw_alphabet, civ3::ui::civilopedia_draw_alphabet);
CIV3_ADAPTER(civilopedia_key, civ3::ui::civilopedia_key);
CIV3_ADAPTER(civilopedia_click, civ3::ui::civilopedia_click);
CIV3_ADAPTER(civilopedia_move, civ3::ui::civilopedia_move);
CIV3_ADAPTER(civilopedia_follow_key, civ3::ui::civilopedia_follow_key);
CIV3_ADAPTER(civilopedia_follow, civ3::ui::civilopedia_follow);
CIV3_ADAPTER(civilopedia_button, civ3::ui::civilopedia_button);
CIV3_ADAPTER(civilopedia_scrolled, civ3::ui::civilopedia_scrolled);
CIV3_ADAPTER(civilopedia_close, civ3::ui::civilopedia_close);
