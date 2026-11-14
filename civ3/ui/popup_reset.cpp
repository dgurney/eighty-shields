// The popup's reset and the start of its filling: every popup the game shows
// is reset to its defaults (those of the image and of the startup's setters)
// and its lists emptied, then told what kind of choices it has and in which
// arena they are made. The original inlines the name lists' clears.
#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"

#include <cstring>

CIV3_HAND_WRITTEN(list_box_clear);
CIV3_HAND_WRITTEN(check_box_reset);
CIV3_HAND_WRITTEN(radio_list_reset);
CIV3_HAND_WRITTEN(choice_grid_reset);
CIV3_HAND_WRITTEN(text_field_reset);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(popup_set_choice_height);
CIV3_HAND_WRITTEN(popup_set_choice_spacing);
CIV3_HAND_WRITTEN(popup_set_position);
CIV3_HAND_WRITTEN(arena_reset);
CIV3_HAND_WRITTEN(arena_resize);
CIV3_HAND_WRITTEN(name_list_clear);
CIV3_HAND_WRITTEN(popup_choices_set_arena);
CIV3_HAND_WRITTEN(popup_choices_set_allocation);
CIV3_HAND_WRITTEN(region_map_reset);
CIV3_HAND_WRITTEN(popup_reset);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(is_multiplayer);

namespace civ3::ui {
namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
int32_t rdi(const rc::Cpu& c, uint32_t a) { return static_cast<int32_t>(rc::rd32(c.mem, a)); }

// The popup's vtable's slots that the reset and the start call first and
// last [guess: the derived popups' own resets].
constexpr uint32_t slot_reset = 0x1a4, slot_begun = 0x1a8;

// The members of the popup's choices (popup_choices_construct's), from
// the popup: a list's, a check box's, the picture grid and a text field.
constexpr uint32_t choices_list_at = 0x14c8, check_box_at = 0x14ec, text_field_at = 0x15e4;
// The kind of the choices (their virtual base's, Popup's choices' kinds).
constexpr uint32_t choices_kind_at = 0x166c;
// The flags of the choices' list part (popup.cpp's choices_flags): bits 0
// and 1 set while the popup is shown in its owner.
constexpr uint32_t choices_flags = 0x24;
uint32_t choices_flags_at(const rc::Cpu& c, Popup self) {
	const uint32_t choices = self.addr + Popup::choices_at;
	return choices + 4 + rd32(c, rd32(c, choices + 4) + 8) + choices_flags;
}

// Offsets in popup_defaults (0x00730158), the image's: its first words,
// its text's and its buttons' styles, and the buttons' settings.
enum Default : uint32_t {
	first = 0x00,                      // three words, of 0x1fdc
	text_colors = 0x0c,
	shadow_colors = 0x1c,
	shadow_dx = 0x2c,
	shadow_dy = 0x3c,
	button_text_colors = 0x4c,         // a byte each, a word apart
	button_shadow_colors = 0x58,
	button_shadow_dx = 0x64,
	button_shadow_dy = 0x70,
	button_setting_5fc = 0x7c,         // a byte
	button_settings = 0x80,
};

// The popup shown in its owner: its choices' height and spacing and its
// place the owner's, its choices' flags 1 and 2 set.
void place_in_owner(rc::Cpu& c, Popup self) {
	call_method(c, civ3_popup_set_choice_height, self.addr, {u32(self.owner_width())});
	call_method(c, civ3_popup_set_choice_spacing, self.addr, {u32(self.owner_height())});
	call_method(c, civ3_popup_set_position, self.addr, {u32(self.owner_x()), u32(self.owner_y())});
	const uint32_t flags = choices_flags_at(c, self);
	rc::wr32(c.mem, flags, rd32(c, flags) | 3);
}

// The buttons' colours, which the startup's setters left.
void reset_button_colors(rc::Cpu& c, Popup self) {
	for (uint32_t row = 0; row < 10; ++row)
		for (uint32_t k = 0; k < 3; ++k)
			self.button_colors()[row][k] = rdi(c, globals::popup_button_colors + 12 * row + 4 * k);
}

// The look that a popup whose byte 0x574 is set keeps (its fonts, its
// text's and its buttons' styles and settings, and three words of its
// sprite's), as the image and the startup's setters left them.
void reset_look(rc::Cpu& c, Popup self) {
	const auto def = [&](uint32_t at) { return rdi(c, globals::popup_defaults + at); };
	// The second word from the first's place, unlike the constructor's.
	self.unknown_1fdc()[0] = def(Default::first);
	self.unknown_1fdc()[1] = def(Default::first);
	self.unknown_1fdc()[2] = def(Default::first + 8);
	for (uint32_t k = 0; k < 4; ++k) {
		self.fonts()[k] = rd32(c, globals::popup_fonts + 4 * k);
		self.text_colors()[k] = def(Default::text_colors + 4 * k);
		self.shadow_colors()[k] = def(Default::shadow_colors + 4 * k);
		self.shadow_dx()[k] = def(Default::shadow_dx + 4 * k);
		self.shadow_dy()[k] = def(Default::shadow_dy + 4 * k);
	}
	for (uint32_t k = 0; k < 3; ++k) self.unknown_2038()[k] = 0;
	for (uint32_t k = 0; k < 3; ++k) {
		self.button_fonts()[k] = rd32(c, globals::popup_button_fonts + 4 * k);
		self.button_text_colors()[k] = rc::rd8(c.mem, globals::popup_defaults + Default::button_text_colors + 4 * k);
		self.button_shadow_colors()[k] = def(Default::button_shadow_colors + 4 * k);
		self.button_shadow_dx()[k] = def(Default::button_shadow_dx + 4 * k);
		self.button_shadow_dy()[k] = def(Default::button_shadow_dy + 4 * k);
	}
	for (uint32_t k = 0; k < 3; ++k) self.button_settings()[k] = def(Default::button_settings + 4 * k);
	self.button_settings()[3] = rdi(c, globals::popup_button_settings);
	self.button_settings()[4] = rdi(c, globals::popup_button_settings + 4);
	for (uint32_t k = 3; k-- > 0;) self.unknown_13dc()[k] = rdi(c, globals::popup_13dc + 4 * k);
}

void free_text(rc::Cpu& c, Ptr<Field<int8_t>> text) {
	if (!text) return;
	direct<crt::free>(c, gaddr<void>(text.get()));
	text = nullptr;
}

void delete_text(rc::Cpu& c, Ptr<Field<int8_t>> text) {
	if (!text) return;
	direct<crt::operator_delete>(c, gaddr<void>(text.get()));
	text = nullptr;
}

} // namespace

// The reset, which the popups' destructors and popup_begin call: its own
// texts freed, its members and lists emptied, its buttons and place reset
// and its look and owner the defaults'. A popup whose byte 0x574 is set
// keeps its sprite and its look.
void popup_reset(rc::Cpu& c, Popup self) {
	call_virtual(c, self.addr, slot_reset);
	self.style() = rd32(c, globals::popup_style);
	self.choices_hook() = rd32(c, globals::popup_choices_hook);
	std::memcpy(ptr(c, self.addr + offsetof(PopupLayout, choices_shown)), ptr(c, globals::popup_choices_shown), 0x118);
	std::memcpy(ptr(c, self.addr + offsetof(PopupLayout, choices_hidden)), ptr(c, globals::popup_choices_hidden),
	            0x118);
	free_text(c, self.ok_text());
	free_text(c, self.cancel_text());
	delete_text(c, self.ok_tooltip());
	delete_text(c, self.cancel_tooltip());
	self.frame().set(self.addr);
	reset_button_colors(c, self);
	for (uint32_t k = 0; k < 3; ++k) {
		self.ok_pictures()[k] = rdi(c, globals::popup_button_images + 4 * k);
		self.cancel_pictures()[k] = rdi(c, globals::popup_button_images + 12 + 4 * k);
	}
	direct<list_box_clear>(c, ListBox(c, self.addr + Popup::choices_at));
	call_method(c, civ3_check_box_reset, self.addr + check_box_at);
	call_method(c, civ3_radio_list_reset, self.addr + choices_list_at);
	call_method(c, civ3_choice_grid_reset, self.addr + Popup::image_at);
	call_method(c, civ3_text_field_reset, self.addr + text_field_at);
	call_method(c, civ3_form_reset, self.addr);
	self.unknown_1384() = 0;
	const bool keep_look = self.unknown_574() != 0;
	if (!keep_look) {
		call_method(c, civ3_sprite_release, self.addr + Popup::unknown_13a8_at);
		self.picture() = 0;
		self.unknown_13d8() = 0;
	}
	self.result() = 0;
	self.preset() = -1;
	if (self.parent()) {
		direct<crt::free>(c, gaddr<void>(self.parent()));
		self.parent() = 0;
	}
	self.unknown_1460() = 0;
	self.text_style() = -1;
	call_virtual(c, self.ok_button().addr, Popup::text_slot);
	call_virtual(c, self.cancel_button().addr, Popup::text_slot);
	for (const uint32_t at : {Popup::texts_at, Popup::name_list_13e8_at}) {
		const NameList list(c, self.addr + at);
		name_list_clear_inline(c, list);
	}
	for (uint32_t k = 0; k < 8; ++k) {
		if (const uint32_t button = self.choice_buttons()[k].get()) {
			call_virtual(c, button, 0, {1});
			self.choice_buttons()[k] = nullptr;
		}
	}
	// The last two the other way round, as in the constructor.
	for (uint32_t k = 0; k < 4; ++k)
		self.text_margins()[k] = rdi(c, globals::popup_text_margins + 4 * (k < 2 ? k : 5 - k));
	self.text_flags()[0] = rd32(c, globals::popup_text_flags);
	self.text_flags()[1] = rd32(c, globals::popup_text_flags + 4);
	self.want_x() = Popup::centred;
	self.want_y() = Popup::centred;
	self.unknown_1f88() = 0;
	self.x() = 0;
	self.y() = 0;
	self.width() = 0;
	self.height() = 0;
	for (uint32_t k = 0; k < 2; ++k) self.unknown_1f9c()[k] = 0;
	self.button_width() = 0;
	self.button_height() = 0;
	for (uint32_t k = 0; k < 3; ++k) self.unknown_1fac()[k] = 0;
	self.button_bottom() = 0;
	self.button_gap() = 0;
	self.unknown_1fc0() = 0;
	self.unknown_1fc4() = 0;
	for (uint32_t k = 0; k < 2; ++k) self.unknown_1fc8()[k] = 0;
	self.flags() = 0;
	self.unknown_1f84() = 0;
	self.unknown_1fd8() = 0;
	if (!keep_look) reset_look(c, self);
	self.default_parent().set(rd32(c, globals::popup_parent));
	self.button_setting_5fc() = rc::rd8(c.mem, globals::popup_defaults + Default::button_setting_5fc);
	self.owner().set(rd32(c, globals::popup_owner));
	self.owner_x() = rdi(c, globals::popup_owner + 4);
	self.owner_y() = rdi(c, globals::popup_owner + 8);
	self.owner_width() = rdi(c, globals::popup_owner_size);
	self.owner_height() = rdi(c, globals::popup_owner_size + 4);
	if (self.owner()) place_in_owner(c, self);
	call_method(c, civ3_arena_reset, self.addr + Popup::unknown_5a4_at);
}

// The start of a popup's filling (popup_clear_choices): the reset, then its
// flags (Popup's), the kind of its choices from flags 1, 2 and 4, and its
// lists' and choices' arena of `bytes` (none, the heap, for 0, or with the
// flag 0x40000): 0, or 4 if the arena cannot have them. Every caller
// passes 0 bytes. Without the flag 0x100000 it is not shown in its owner.
uint32_t popup_clear_choices(rc::Cpu& c, Popup self, uint32_t flags, int32_t bytes) {
	direct<popup_reset>(c, self);
	if (!(flags & Popup::in_owner)) self.owner() = 0;
	const uint32_t kind = flags & 1 ? 1 : flags & 2 ? 2 : flags & 4 ? 4 : 0x10;
	rc::wr32(c.mem, self.addr + choices_kind_at, kind);
	const uint32_t arena = self.addr + Popup::unknown_5a4_at;
	if (bytes && call_method(c, civ3_arena_resize, arena, {u32(bytes)})) return 4;
	if (bytes && !(flags & 0x40000)) {
		for (const uint32_t at : {Popup::texts_at, Popup::name_list_13e8_at}) {
			const NameList list(c, self.addr + at);
			call_method(c, civ3_name_list_clear, list.addr);
			list.index() = 0;
			list.arena() = arena;
		}
		call_method(c, civ3_popup_choices_set_arena, self.addr + Popup::choices_at, {arena});
	} else {
		for (const uint32_t at : {Popup::texts_at, Popup::name_list_13e8_at}) {
			const NameList list(c, self.addr + at);
			name_list_clear_inline(c, list);
			list.arena() = 0;
		}
		call_method(c, civ3_popup_choices_set_allocation, self.addr + Popup::choices_at, {0});
	}
	self.flags() = flags;
	if (!self.owner()) {
		const uint32_t at = choices_flags_at(c, self);
		rc::wr32(c.mem, at, rd32(c, at) & ~3u);
		call_method(c, civ3_popup_set_position, self.addr, {u32(Popup::centred), u32(Popup::centred)});
	} else {
		place_in_owner(c, self);
	}
	if (flags & 0x1000)
		call_method(c, civ3_popup_set_position, self.addr, {u32(Popup::centred), u32(Popup::centred)});
	call_method(c, civ3_region_map_reset, self.addr + Popup::table_at, {10});
	call_virtual(c, self.addr, slot_begun);
	return 0;
}

} // namespace civ3::ui

CIV3_ADAPTER(popup_reset, civ3::ui::popup_reset);
CIV3_ADAPTER(popup_clear_choices, civ3::ui::popup_clear_choices);

// close_popups(force): where it is a network game or `force`, the popups
// that are shown and close for it (their flag 0x4000) reset: the popup form,
// the main screen's popup, the notice popup and the popup that runs; the
// tile's information box's form reset where it is shown; and the network
// game's popup [guess] reset where shown, and forgotten.
CIV3_CDECL(close_popups) {
	constexpr uint32_t depth = 4;
	if (!static_cast<uint8_t>(civ3::call_at(c, 0, civ3_is_multiplayer)) && !static_cast<uint8_t>(A(0))) return c.eax;
	constexpr uint32_t closes = 0x4000;
	const auto shown = [&](uint32_t window, uint32_t at) { return civ3::method_at(c, at, civ3_window_shown, window) != 0; };
	const auto close = [&](uint32_t popup) {
		if (shown(popup, depth) && (civ3::Popup(c, popup).flags() & closes)) civ3::method_at(c, depth, civ3_popup_reset, popup);
	};
	close(civ3::globals::popup_form);
	close(civ3::globals::main_screen + civ3::MainScreen::popup_at);
	close(civ3::globals::notice_popup);
	if (const uint32_t running = rc::rd32(c.mem, civ3::globals::popup_running)) close(running);
	if (shown(civ3::globals::tile_info, depth)) civ3::method_at(c, 0, civ3_form_reset, civ3::globals::tile_info);
	if (const uint32_t popup = rc::rd32(c.mem, civ3::globals::mp_popup)) {
		if (shown(popup, 0)) {
			civ3::method_at(c, 0, civ3_popup_reset, popup);
			rc::wr32(c.mem, civ3::globals::mp_popup, 0);
		}
	}
	return c.eax;
}
