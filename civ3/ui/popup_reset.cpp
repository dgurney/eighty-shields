// The popup's reset and the start of its filling: every popup the game shows
// is reset to its defaults (those of the image and of the startup's setters)
// and its lists emptied, then told what kind of choices it has and in which
// arena they are made. The original inlines the name lists' clears.
#include "civ3/crt/runtime.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/guest/bytes.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/native/choice_grid.h"
#include "civ3/ui/native/popup_choices_parts.h"
#include "civ3/ui/native/popup_defaults.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/ui/native/radio_list.h"
#include "civ3/ui/native/text_field_group.h"
#include "civ3/ui/regions.h"

namespace civ3::ui {
namespace {

constexpr uint32_t owner_size_flags = ListBoxBase::fixed_height | ListBoxBase::fixed_width;

// The popup shown in its owner: its choices' height and spacing and its
// place the owner's, its choices' flags 1 and 2 set.
void place_in_owner(rc::Cpu& c, Popup self) {
	direct<popup_set_choice_height>(c, self, self.owner_width());
	direct<popup_set_choice_spacing>(c, self, self.owner_height());
	direct<popup_set_position>(c, self, self.owner_x(), self.owner_y());
	self.choices_part().flags() |= owner_size_flags;
}

void reset_button_colors(rc::Cpu& c, Popup self) {
	const Array colors = popup_button_colors(c);
	for (uint32_t row = 0; row < 10; ++row)
		for (uint32_t k = 0; k < 3; ++k)
			self.button_colors()[row][k] = colors[row][k].get();
}

// The look that a popup whose byte 0x574 is set keeps (its fonts, its
// text's and its buttons' styles and settings, and three words of its
// sprite's), as the image and the startup's setters left them.
void reset_look(rc::Cpu& c, Popup self) {
	const PopupDefaults defaults = popup_defaults(c);
	// The second word from the first's place, unlike the constructor's.
	self.unknown_1fdc()[0] = defaults.unknown_1fdc()[0].get();
	self.unknown_1fdc()[1] = defaults.unknown_1fdc()[0].get();
	self.unknown_1fdc()[2] = defaults.unknown_1fdc()[2].get();
	for (uint32_t k = 0; k < 4; ++k) {
		self.fonts()[k] = popup_fonts(c)[k].get();
		self.text_colors()[k] = defaults.text_colors()[k].get();
		self.shadow_colors()[k] = defaults.text_shadow_colors()[k].get();
		self.shadow_dx()[k] = defaults.text_shadow_dx()[k].get();
		self.shadow_dy()[k] = defaults.text_shadow_dy()[k].get();
	}
	for (uint32_t k = 0; k < 3; ++k) self.unknown_2038()[k] = 0;
	for (uint32_t k = 0; k < 3; ++k) {
		self.button_fonts()[k] = popup_button_fonts(c)[k].get();
		self.button_text_colors()[k] = defaults.button_text_colors()[k].value().get();
		self.button_shadow_colors()[k] = defaults.button_shadow_colors()[k].get();
		self.button_shadow_dx()[k] = defaults.button_shadow_dx()[k].get();
		self.button_shadow_dy()[k] = defaults.button_shadow_dy()[k].get();
	}
	for (uint32_t k = 0; k < 3; ++k) self.button_settings()[k] = defaults.button_settings()[k].get();
	self.button_settings()[3] = popup_button_settings(c)[0].get();
	self.button_settings()[4] = popup_button_settings(c)[1].get();
	for (uint32_t k = 3; k-- > 0;) self.unknown_13dc()[k] = popup_13dc(c)[k].get();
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
	self.reset_contents(c);
	self.style() = popup_style(c).get();
	self.choices_hook() = popup_choices_hook(c).get();
	civ3::bytes_of(self.choices_shown()).copy(civ3::bytes_of(popup_choices_shown(c)), sizeof(PopupSound::Layout));
	civ3::bytes_of(self.choices_hidden()).copy(civ3::bytes_of(popup_choices_hidden(c)), sizeof(PopupSound::Layout));
	free_text(c, self.ok_text());
	free_text(c, self.cancel_text());
	delete_text(c, self.ok_tooltip());
	delete_text(c, self.cancel_tooltip());
	self.frame().set(self.form());
	reset_button_colors(c, self);
	for (uint32_t k = 0; k < 3; ++k) {
		self.ok_pictures()[k] = popup_button_images(c)[0][k].get();
		self.cancel_pictures()[k] = popup_button_images(c)[1][k].get();
	}
	const PopupChoicesStorage choices = self.choices_storage();
	direct<list_box_clear>(c, choices.list_box());
	civ3::direct<civ3::ui::check_box_reset>(c, choices.check_box());
	civ3::direct<civ3::ui::radio_list_reset>(c, choices.radio_list());
	civ3::direct<civ3::ui::choice_grid_reset>(c, self.picture_grid());
	civ3::direct<civ3::ui::text_field_group_reset>(c, choices.text_fields());
	direct<engine::form_reset>(c, self.form());
	self.script_button_count() = 0;
	const bool keep_look = self.unknown_574() != 0;
	if (!keep_look) {
		direct<engine::sprite_release>(c, self.picture_sprite());
		self.picture() = nullptr;
		self.unknown_13d8() = nullptr;
	}
	self.result() = 0;
	self.preset() = -1;
	if (self.title()) {
		direct<crt::free>(c, self.title().get());
		self.title() = nullptr;
	}
	self.unknown_1460() = 0;
	self.text_style() = -1;
	self.ok_button().control().form().window().reset(c);
	self.cancel_button().control().form().window().reset(c);
	for (const NameList list : {self.texts(), self.script_button_labels()}) name_list_clear_inline(c, list);
	for (uint32_t k = 0; k < 8; ++k) {
		if (const Ptr<Button> button = self.choice_buttons()[k]) {
			button->control().form().window().delete_instance(c, 1);
			self.choice_buttons()[k] = nullptr;
		}
	}
	// The last two the other way round, as in the constructor.
	for (uint32_t k = 0; k < 4; ++k)
		self.text_margins()[k] = popup_text_margins(c)[k < 2 ? k : 5 - k].get();
	self.text_flags()[0] = popup_text_flags(c)[0].get();
	self.text_flags()[1] = popup_text_flags(c)[1].get();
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
	self.default_parent().set(popup_parent(c).get());
	self.button_setting_5fc() = popup_defaults(c).button_setting_5fc().value().get();
	self.owner().set(popup_owner(c).window().get());
	self.owner_x() = static_cast<int32_t>(popup_owner(c).x().get());
	self.owner_y() = static_cast<int32_t>(popup_owner(c).y().get());
	self.owner_width() = static_cast<int32_t>(popup_owner_size(c)[0].get());
	self.owner_height() = static_cast<int32_t>(popup_owner_size(c)[1].get());
	if (self.owner()) place_in_owner(c, self);
	direct<engine::arena_reset>(c, self.choices_arena());
}

// The start of a popup's filling (popup_clear_choices): the reset, then its
// flags (Popup's), the kind of its choices from flags 1, 2 and 4, and its
// lists' and choices' arena of `bytes` (none, the heap, for 0, or with the
// flag 0x40000): 0, or 4 if the arena cannot have them. Every caller
// passes 0 bytes. Without the flag 0x100000 it is not shown in its owner.
uint32_t popup_clear_choices(rc::Cpu& c, Popup self, uint32_t flags, int32_t bytes) {
	direct<popup_reset>(c, self);
	if (!(flags & Popup::in_owner)) self.owner() = 0;
	const PopupChoicesStorage choices = self.choices_storage();
	const uint32_t kind = flags & 1 ? PopupChoicesStorage::check_kind :
	                      flags & 2 ? PopupChoicesStorage::list_kind :
	                      flags & 4 ? PopupChoicesStorage::text_kind : PopupChoicesStorage::radio_kind;
	choices.kind() = kind;
	const Arena arena = self.choices_arena();
	if (bytes && direct<engine::arena_resize>(c, arena, static_cast<uint32_t>(bytes))) return 4;
	if (bytes && !(flags & 0x40000)) {
		for (const NameList list : {self.texts(), self.script_button_labels()}) {
			direct<name_list_clear>(c, list);
			list.index() = 0;
			list.arena() = arena;
		}
		direct<popup_choices_set_arena>(c, choices, arena.ptr().as<Arena>());
	} else {
		for (const NameList list : {self.texts(), self.script_button_labels()}) {
			name_list_clear_inline(c, list);
			list.arena() = 0;
		}
		direct<popup_choices_set_allocation>(c, choices, 0);
	}
	self.flags() = flags;
	if (!self.owner()) {
		self.choices_part().flags() &= ~owner_size_flags;
		direct<popup_set_position>(c, self, Popup::centred, Popup::centred);
	} else {
		place_in_owner(c, self);
	}
	if (flags & 0x1000) direct<popup_set_position>(c, self, Popup::centred, Popup::centred);
	direct<region_map_reset>(c, self.table(), 10);
	self.begin_contents(c);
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
namespace {

CIV3_GLOBAL(main_popup, popup_form, civ3::Popup);
CIV3_GLOBAL(notice_popup, notice_popup, civ3::Popup);
CIV3_GLOBAL(running_popup, popup_running, civ3::gaddr<civ3::Popup>);
CIV3_GLOBAL(tile_info_form, tile_info, civ3::Form);
CIV3_GLOBAL(multiplayer_popup, mp_popup, civ3::gaddr<civ3::Popup>);

} // namespace

void civ3::ui::close_popups(rc::Cpu& c, bool force) {
	constexpr uint32_t depth = 4;
	if (!direct<net::is_multiplayer>(c) && !force) return;
	const auto shown = [&](Window window, uint32_t at) {
		return direct_at<engine::window_shown>(c, at, window) != 0;
	};
	const auto close = [&](Popup popup) {
		if (shown(popup.form().window(), depth) && (popup.flags() & Popup::not_now))
			direct_at<popup_reset>(c, depth, popup);
	};
	close(main_popup(c));
	close(the_main_screen(c).game_popup());
	close(notice_popup(c));
	if (running_popup(c)) close(*running_popup(c));
	const Form tile_info = tile_info_form(c);
	if (shown(tile_info.window(), depth)) direct<engine::form_reset>(c, tile_info);
	const Ptr<Popup> mp = multiplayer_popup(c);
	if (mp && shown(mp->form().window(), 0)) {
		direct<popup_reset>(c, *mp);
		mp.set(0);
	}
}
CIV3_ADAPTER(close_popups, civ3::ui::close_popups);
