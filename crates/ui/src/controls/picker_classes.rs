//! The pickers' classes: each class's identity, its original vtable, and
//! the methods called through it, each the function its vtable's slot
//! holds. A picker's class is its arena entry's (`ComboBoxClass`); these
//! match it.

use civ3_base::Vtable;
use civ3_base::diagnostics::vtable_dropped_trap;

use crate::controls::picker::{picker_click_sound, picker_show_civilopedia};
use crate::governor::GovernorComboBox;
use crate::mp::mp_filters::mp_filters_ping_chosen;
use crate::mp_setup_screen::NetSetupComboBox;
use crate::picker::{ComboBox, ComboBoxClass, ComboBoxRef};
use crate::player_setup::PlayerSetupComboBox;
use crate::screens::preferences_screen::{preferences_speed_open, preferences_speed_picked};
use crate::screens::remaster_settings::RemasterComboBox;
use crate::screens::replay_screen::replay_picker_choose;
use crate::state::UiCx;
use crate::victory_status::HistographComboBox;

/// A picker's class without its fields: what the slots match.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum Kind {
	ComboBox,
	ReplayComboBox,
	LinkedComboBox,
	FiltersComboBox,
	PreferencesComboBox,
	PlayerSetupComboBox,
	NetSetupComboBox,
	HistographComboBox,
	GovernorComboBox,
	NetStagingComboBox,
	RemasterComboBox,
}

fn kind(class: &ComboBoxClass) -> Kind {
	match class {
		ComboBoxClass::ComboBox => Kind::ComboBox,
		ComboBoxClass::ReplayComboBox => Kind::ReplayComboBox,
		ComboBoxClass::LinkedComboBox => Kind::LinkedComboBox,
		ComboBoxClass::FiltersComboBox => Kind::FiltersComboBox,
		ComboBoxClass::PreferencesComboBox(_) => Kind::PreferencesComboBox,
		ComboBoxClass::PlayerSetupComboBox(_) => Kind::PlayerSetupComboBox,
		ComboBoxClass::NetSetupComboBox(_) => Kind::NetSetupComboBox,
		ComboBoxClass::HistographComboBox(_) => Kind::HistographComboBox,
		ComboBoxClass::GovernorComboBox(_) => Kind::GovernorComboBox,
		ComboBoxClass::NetStagingComboBox(_) => Kind::NetStagingComboBox,
		ComboBoxClass::RemasterComboBox(_) => Kind::RemasterComboBox,
	}
}

fn kind_of(cx: &UiCx<'_>, picker: ComboBoxRef) -> Kind {
	kind(&cx.ui.windows.pickers[picker].class)
}

/// The class's vtable, its identity (`class_vtable`): what its
/// constructors write. The remaster's picker keeps the picker's.
pub fn class_vtable(class: &ComboBoxClass) -> Vtable {
	match kind(class) {
		// combo_box_vtable, 0x00671f9c
		Kind::ComboBox | Kind::RemasterComboBox => civ3_base::vtable!(COMBO_BOX_VTABLE),
		// governor_combo_box_vtable, 0x0066d000
		Kind::GovernorComboBox => civ3_base::vtable!(GOVERNOR_COMBO_BOX_VTABLE),
		// net_setup_combo_box_vtable, 0x006676b0
		Kind::NetSetupComboBox => civ3_base::vtable!(NET_SETUP_COMBO_BOX_VTABLE),
		// player_setup_combo_box_vtable, 0x0066e460
		Kind::PlayerSetupComboBox => civ3_base::vtable!(PLAYER_SETUP_COMBO_BOX_VTABLE),
		// preferences_combo_box_vtable, 0x0066e798
		Kind::PreferencesComboBox => civ3_base::vtable!(PREFERENCES_COMBO_BOX_VTABLE),
		// replay_combo_box_vtable, 0x0066e9a8
		Kind::ReplayComboBox => civ3_base::vtable!(REPLAY_COMBO_BOX_VTABLE),
		// histograph_combo_box_vtable, 0x0066d4f0
		Kind::HistographComboBox => civ3_base::vtable!(HISTOGRAPH_COMBO_BOX_VTABLE),
		// filters_combo_box_vtable, 0x00666e50
		Kind::FiltersComboBox => civ3_base::vtable!(FILTERS_COMBO_BOX_VTABLE),
		// net_staging_combo_box_vtable, 0x00667848
		Kind::NetStagingComboBox => civ3_base::vtable!(NET_STAGING_COMBO_BOX_VTABLE),
		// linked_combo_box_vtable, 0x00669064
		Kind::LinkedComboBox => civ3_base::vtable!(LINKED_COMBO_BOX_VTABLE),
	}
}

/// Slot 0: its choices opened.
pub fn open_choices(cx: &mut UiCx<'_>, picker: ComboBoxRef) -> u32 {
	match kind_of(cx, picker) {
		Kind::ComboBox => ComboBox::show_list_box(cx, picker),
		Kind::GovernorComboBox => GovernorComboBox::open_choices(cx, picker),
		Kind::NetSetupComboBox => {
			NetSetupComboBox::open_slot(cx, picker);
			0
		}
		Kind::PlayerSetupComboBox => {
			PlayerSetupComboBox::open_picker(cx, picker);
			0
		}
		Kind::PreferencesComboBox => preferences_speed_open(cx, picker),
		Kind::ReplayComboBox | Kind::FiltersComboBox | Kind::LinkedComboBox => {
			ComboBox::show_list_box_with_sound(cx, picker)
		}
		Kind::HistographComboBox => {
			HistographComboBox::open_picker(cx, picker);
			0
		}
		Kind::NetStagingComboBox => {
			vtable_dropped_trap("net_staging_combo_box_vtable", 0x0, "gamespy_staging")
		}
		Kind::RemasterComboBox => RemasterComboBox::open_choices(cx, picker),
	}
}

/// Slot 4: the help of choice `id`, which only the Civilopedia's picker
/// gives.
pub fn show_choice_help(cx: &mut UiCx<'_>, picker: ComboBoxRef, id: i32) {
	if kind_of(cx, picker) == Kind::LinkedComboBox {
		picker_show_civilopedia(cx, id);
	}
}

/// Slot 8: a choice taken.
pub fn choice_changed(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
	match kind_of(cx, picker) {
		Kind::ComboBox => {}
		Kind::GovernorComboBox => GovernorComboBox::choice_changed(cx, picker),
		Kind::NetSetupComboBox => NetSetupComboBox::choice_changed(cx, picker),
		Kind::PlayerSetupComboBox => PlayerSetupComboBox::choice_changed(cx, picker),
		Kind::PreferencesComboBox => {
			preferences_speed_picked(cx, picker);
		}
		Kind::ReplayComboBox => replay_picker_choose(cx, picker),
		Kind::HistographComboBox => HistographComboBox::choice_changed(cx, picker),
		Kind::FiltersComboBox => {
			mp_filters_ping_chosen(cx);
		}
		Kind::NetStagingComboBox => {
			vtable_dropped_trap("net_staging_combo_box_vtable", 0x8, "gamespy_staging")
		}
		Kind::LinkedComboBox => picker_click_sound(cx),
		Kind::RemasterComboBox => RemasterComboBox::choice_changed(cx, picker),
	}
}
