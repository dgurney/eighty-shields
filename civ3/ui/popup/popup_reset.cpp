// The popup's reset and the start of its filling: every popup the game shows
// is reset to its defaults (those of the image and of the startup's setters)
// and its lists emptied, then told what kind of choices it has and in which
// arena they are made. The original inlines the name lists' clears.
#include "civ3/crt/runtime.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/raw.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/radio_list.h"
#include "civ3/ui/state.h"
#include "civ3/ui/text_field_group.h"
#include "civ3/ui/regions.h"

#include <cstring>

namespace civ3::ui {
namespace {

constexpr uint32_t owner_size_flags = ListBoxBase::fixed_height | ListBoxBase::fixed_width;

// The popup shown in its owner: its choices' height and spacing and its
// place the owner's, its choices' flags 1 and 2 set.
void place_in_owner(Popup* self) {
	self->set_choice_height(self->owner_width);
	self->set_choice_spacing(self->owner_height);
	self->set_position(self->owner_x, self->owner_y);
	self->choices_part()->flags |= owner_size_flags;
}

void reset_button_art(Popup* self) {
	ButtonArt* art = &popup_button_art();
	for (uint32_t k = 0; k < 3; ++k) self->button_art.state_fills[k] = art->state_fills[k];
	for (uint32_t kind = 0; kind < 9; ++kind)
		for (uint32_t k = 0; k < 3; ++k)
			self->button_art.piece_sprites[kind][k] = art->piece_sprites[kind][k];
}

// The look that a popup whose byte 0x574 is set keeps (its fonts, its
// text's and its buttons' styles and settings, and three words of its
// sprite's), as the image and the startup's setters left them.
void reset_look(Popup* self) {
	PopupDefaults* defaults = &popup_defaults();
	// The second word from the first's place, unlike the constructor's.
	self->unknown_1fdc[0] = defaults->unknown_1fdc[0];
	self->unknown_1fdc[1] = defaults->unknown_1fdc[0];
	self->unknown_1fdc[2] = defaults->unknown_1fdc[2];
	for (uint32_t k = 0; k < 4; ++k) {
		self->fonts[k] = popup_fonts()[k];
		self->text_colors[k] = defaults->text_colors[k];
		self->shadow_colors[k] = defaults->text_shadow_colors[k];
		self->shadow_dx[k] = defaults->text_shadow_dx[k];
		self->shadow_dy[k] = defaults->text_shadow_dy[k];
	}
	for (uint32_t k = 0; k < 3; ++k) self->unknown_2038[k] = 0;
	for (uint32_t k = 0; k < 3; ++k) {
		self->button_fonts[k] = popup_button_fonts()[k];
		self->button_text_colors[k] = defaults->button_text_colors[k].value;
		self->button_shadow_colors[k] = defaults->button_shadow_colors[k];
		self->button_shadow_dx[k] = defaults->button_shadow_dx[k];
		self->button_shadow_dy[k] = defaults->button_shadow_dy[k];
	}
	for (uint32_t k = 0; k < 3; ++k) self->button_settings[k] = defaults->button_settings[k];
	self->button_settings[3] = popup_button_settings()[0];
	self->button_settings[4] = popup_button_settings()[1];
	for (uint32_t k = 3; k-- > 0;) self->unknown_13dc[static_cast<int32_t>(k)] = popup_13dc()[static_cast<int32_t>(k)];
}

void free_text(int8_t*& text) {
	if (!text) return;
	crt::free(static_cast<void*>(text));
	text = nullptr;
}

void delete_text(int8_t*& text) {
	if (!text) return;
	crt::operator_delete(static_cast<void*>(text));
	text = nullptr;
}

} // namespace

} // namespace civ3::ui

// The reset, which the popups' destructors and popup_begin call: its own
// texts freed, its members and lists emptied, its buttons and place reset
// and its look and owner the defaults'. A popup whose byte 0x574 is set
// keeps its sprite and its look.
void civ3::Popup::reset_popup() {
	Popup* self = this;
	self->reset_contents();
	self->style = ui::popup_style();
	self->choices_hook = popup_choices_hook();
	std::memmove(raw_bytes(&self->choices_shown), raw_bytes(&ui::popup_choices_shown()), sizeof(PopupSound));
	std::memmove(raw_bytes(&self->choices_hidden), raw_bytes(&ui::popup_choices_hidden()), sizeof(PopupSound));
	ui::free_text(self->ok_text);
	ui::free_text(self->cancel_text);
	ui::delete_text(self->ok_tooltip);
	ui::delete_text(self->cancel_tooltip);
	self->frame = self;
	ui::reset_button_art(self);
	for (uint32_t k = 0; k < 3; ++k) {
		self->ok_pictures[k] = ui::popup_button_images()[0][k];
		self->cancel_pictures[k] = ui::popup_button_images()[1][k];
	}
	PopupChoices* choices = &self->choices_storage;
	choices->list_box()->clear();
	choices->check_box()->reset_control();
	choices->radio_list()->reset_list();
	self->picture_grid()->reset_control();
	choices->text_fields()->reset_fields();
	engine::form_reset(self);
	self->script_button_count = 0;
	const bool keep_look = self->unknown_574 != 0;
	if (!keep_look) {
		engine::sprite_release(&self->picture_sprite);
		self->picture = nullptr;
		self->unknown_13d8 = nullptr;
	}
	self->result = 0;
	self->preset = -1;
	if (self->title) {
		crt::free(self->title);
		self->title = nullptr;
	}
	self->unknown_1460 = 0;
	self->text_style = -1;
	self->ok_button.reset();
	self->cancel_button.reset();
	for (NameList* list : {&self->texts, &self->script_button_labels}) list->clear_inline();
	for (uint32_t k = 0; k < 8; ++k) {
		if (Button*& button = self->choice_buttons[k]) {
			button->delete_instance(1);
			self->choice_buttons[k] = nullptr;
		}
	}
	// The last two the other way round, as in the constructor.
	for (uint32_t k = 0; k < 4; ++k)
		self->text_margins[k] = ui::popup_text_margins()[static_cast<int32_t>(k < 2 ? k : 5 - k)];
	self->text_flags[0] = ui::popup_text_flags()[0];
	self->text_flags[1] = ui::popup_text_flags()[1];
	self->want_x = Popup::centred;
	self->want_y = Popup::centred;
	self->unknown_1f88 = 0;
	self->x = 0;
	self->y = 0;
	self->width = 0;
	self->height = 0;
	for (uint32_t k = 0; k < 2; ++k) self->unknown_1f9c[k] = 0;
	self->button_width = 0;
	self->button_height = 0;
	for (uint32_t k = 0; k < 3; ++k) self->unknown_1fac[k] = 0;
	self->button_bottom = 0;
	self->button_gap = 0;
	self->unknown_1fc0 = 0;
	self->unknown_1fc4 = 0;
	for (uint32_t k = 0; k < 2; ++k) self->unknown_1fc8[k] = 0;
	self->flags = 0;
	self->unknown_1f84 = 0;
	self->unknown_1fd8 = 0;
	if (!keep_look) ui::reset_look(self);
	self->default_parent = ui::popup_parent();
	self->button_setting_5fc = popup_defaults().button_setting_5fc.value;
	self->owner = popup_owner().window;
	self->owner_x = static_cast<int32_t>(popup_owner().x);
	self->owner_y = static_cast<int32_t>(popup_owner().y);
	self->owner_width = static_cast<int32_t>(popup_owner_size()[0]);
	self->owner_height = static_cast<int32_t>(popup_owner_size()[1]);
	if (self->owner) ui::place_in_owner(self);
	engine::arena_reset(&self->choices_arena);
}

// The start of a popup's filling (popup_clear_choices): the reset, then its
// flags (Popup's), the kind of its choices from flags 1, 2 and 4, and its
// lists' and choices' arena of `bytes` (none, the heap, for 0, or with the
// flag 0x40000): 0, or 4 if the arena cannot have them. Every caller
// passes 0 bytes. Without the flag 0x100000 it is not shown in its owner.
uint32_t civ3::Popup::clear_choices(uint32_t flags, int32_t bytes) {
	Popup* self = this;
	self->reset_popup();
	if (!(flags & Popup::in_owner)) self->owner = 0;
	PopupChoices* choices = &self->choices_storage;
	const uint32_t kind = flags & 1 ? PopupChoices::check_kind :
	                      flags & 2 ? PopupChoices::list_kind :
	                      flags & 4 ? PopupChoices::text_kind : PopupChoices::radio_kind;
	choices->kind = kind;
	Arena* arena = &self->choices_arena;
	if (bytes && engine::arena_resize(arena, static_cast<uint32_t>(bytes))) return 4;
	if (bytes && !(flags & 0x40000)) {
		for (NameList* list : {&self->texts, &self->script_button_labels}) {
			list->clear_names();
			list->index = 0;
			list->arena = arena;
		}
		choices->set_arena(static_cast<Arena*>(arena));
	} else {
		for (NameList* list : {&self->texts, &self->script_button_labels}) {
			list->clear_inline();
			list->arena = 0;
		}
		choices->set_allocation(0);
	}
	self->flags = flags;
	if (!self->owner) {
		self->choices_part()->flags &= ~ui::owner_size_flags;
		self->set_position(Popup::centred, Popup::centred);
	} else {
		ui::place_in_owner(self);
	}
	if (flags & 0x1000) self->set_position(Popup::centred, Popup::centred);
	ui::region_map_reset(&self->table, 10);
	self->begin_contents();
	return 0;
}

// close_popups(force): where it is a network game or `force`, the popups
// that are shown and close for it (their flag 0x4000) reset: the popup form,
// the main screen's popup, the notice popup and the popup that runs; the
// tile's information box's form reset where it is shown; and the network
// game's popup [guess] reset where shown, and forgotten.

void civ3::ui::close_popups(bool force) {
	if (!net::is_multiplayer() && !force) return;
	const auto shown = [&](Window* window) {
		return engine::window_shown(window) != 0;
	};
	const auto close = [&](Popup* popup) {
		if (shown(popup) && (popup->flags & Popup::not_now))
			popup->reset_popup();
	};
	close(&civ3::the_popup_form());
	close(the_main_screen().game_popup());
	close(&civ3::the_notice_popup());
	if (civ3::popup_running()) close(civ3::popup_running());
	Form* tile_info = &civ3::the_tile_info();
	if (shown(tile_info)) engine::form_reset(tile_info);
	Popup*& mp = civ3::mp_popup();
	if (mp && shown(mp)) {
		mp->reset_popup();
		mp = 0;
	}
}
