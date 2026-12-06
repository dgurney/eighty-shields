//! The pickers' classes: each class's identity, its original vtable, and
//! the methods called through it, each the function its vtable's slot
//! holds. A picker's class is its arena entry's (`PickerClass`); these
//! match it.

use civ3_base::Vtable;
use civ3_base::diagnostics::vtable_dropped_trap;
use civ3_engine::biq_record_destruct::biq_record_destruct;
use civ3_engine::game::folded_methods::method_noop_1;
use civ3_engine::timer::Word;

use crate::controls::picker::{picker_click_sound, picker_show_civilopedia};
use crate::governor::GovernorPicker;
use crate::mp::mp_filters::mp_filters_ping_chosen;
use crate::mp_setup_screen::MpSetupSlot;
use crate::picker::{Picker, PickerClass, PickerRef};
use crate::player_setup::PlayerSetupPicker;
use crate::screens::preferences_screen::{preferences_speed_open, preferences_speed_picked};
use crate::screens::remaster_settings::RemasterPicker;
use crate::screens::replay_screen::replay_picker_choose;
use crate::state::UiCx;
use crate::victory_status::VictoryStatusPicker;

/// A picker's class without its fields: what the slots match.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum Kind {
	Picker,
	ReplayPicker,
	CivilopediaPicker,
	MpFiltersPicker,
	AudioPicker,
	PlayerSetupPicker,
	MpSetupSlot,
	VictoryStatusPicker,
	GovernorPicker,
	GamespyPicker,
	RemasterPicker,
}

fn kind(class: &PickerClass) -> Kind {
	match class {
		PickerClass::Picker => Kind::Picker,
		PickerClass::ReplayPicker => Kind::ReplayPicker,
		PickerClass::CivilopediaPicker => Kind::CivilopediaPicker,
		PickerClass::MpFiltersPicker => Kind::MpFiltersPicker,
		PickerClass::AudioPicker(_) => Kind::AudioPicker,
		PickerClass::PlayerSetupPicker(_) => Kind::PlayerSetupPicker,
		PickerClass::MpSetupSlot(_) => Kind::MpSetupSlot,
		PickerClass::VictoryStatusPicker(_) => Kind::VictoryStatusPicker,
		PickerClass::GovernorPicker(_) => Kind::GovernorPicker,
		PickerClass::GamespyPicker(_) => Kind::GamespyPicker,
		PickerClass::RemasterPicker(_) => Kind::RemasterPicker,
	}
}

fn kind_of(cx: &UiCx<'_>, picker: PickerRef) -> Kind {
	kind(&cx.ui.windows.pickers[picker].class)
}

/// The class's vtable, its identity (`class_vtable`): what its
/// constructors write. The remaster's picker keeps the picker's.
pub fn class_vtable(class: &PickerClass) -> Vtable {
	match kind(class) {
		// engine_picker_vtable, 0x00671f9c
		Kind::Picker | Kind::RemasterPicker => civ3_base::vtable!(engine_picker_vtable),
		// governor_picker_vtable, 0x0066d000
		Kind::GovernorPicker => civ3_base::vtable!(governor_picker_vtable),
		// mp_setup_slot_vtable, 0x006676b0
		Kind::MpSetupSlot => civ3_base::vtable!(mp_setup_slot_vtable),
		// player_setup_picker_vtable, 0x0066e460
		Kind::PlayerSetupPicker => civ3_base::vtable!(player_setup_picker_vtable),
		// preferences_picker_vtable, 0x0066e798
		Kind::AudioPicker => civ3_base::vtable!(preferences_picker_vtable),
		// replay_picker_vtable, 0x0066e9a8
		Kind::ReplayPicker => civ3_base::vtable!(replay_picker_vtable),
		// victory_status_picker_vtable, 0x0066d4f0
		Kind::VictoryStatusPicker => civ3_base::vtable!(victory_status_picker_vtable),
		// mp_filters_picker_vtable, 0x00666e50
		Kind::MpFiltersPicker => civ3_base::vtable!(mp_filters_picker_vtable),
		// gamespy_picker_vtable, 0x00667848
		Kind::GamespyPicker => civ3_base::vtable!(gamespy_picker_vtable),
		// picker_vtable, 0x00669064
		Kind::CivilopediaPicker => civ3_base::vtable!(picker_vtable),
	}
}

/// Slot 0: its choices opened.
pub fn open_choices(cx: &mut UiCx<'_>, picker: PickerRef) -> u32 {
	match kind_of(cx, picker) {
		Kind::Picker => Picker::open_list(cx, picker),
		Kind::GovernorPicker => GovernorPicker::open_choices(cx, picker),
		Kind::MpSetupSlot => {
			MpSetupSlot::open_slot(cx, picker);
			0
		}
		Kind::PlayerSetupPicker => {
			PlayerSetupPicker::open_picker(cx, picker);
			0
		}
		Kind::AudioPicker => preferences_speed_open(cx, picker),
		Kind::ReplayPicker | Kind::MpFiltersPicker | Kind::CivilopediaPicker => {
			Picker::open_with_sound(cx, picker)
		}
		Kind::VictoryStatusPicker => {
			VictoryStatusPicker::open_picker(cx, picker);
			0
		}
		Kind::GamespyPicker => vtable_dropped_trap("gamespy_picker_vtable", 0x0, "gamespy_staging"),
		Kind::RemasterPicker => RemasterPicker::open_choices(cx, picker),
	}
}

/// Slot 4: the help of choice `id`.
pub fn show_choice_help(cx: &mut UiCx<'_>, picker: PickerRef, id: i32) -> u32 {
	match kind_of(cx, picker) {
		Kind::CivilopediaPicker => picker_show_civilopedia(cx, picker, id),
		_ => {
			method_noop_1(Word::Integer(id as u32));
			0
		}
	}
}

/// Slot 8: a choice taken.
pub fn choice_changed(cx: &mut UiCx<'_>, picker: PickerRef) {
	match kind_of(cx, picker) {
		Kind::Picker => {
			biq_record_destruct();
		}
		Kind::GovernorPicker => GovernorPicker::choice_changed(cx, picker),
		Kind::MpSetupSlot => MpSetupSlot::choice_changed(cx, picker),
		Kind::PlayerSetupPicker => PlayerSetupPicker::choice_changed(cx, picker),
		Kind::AudioPicker => {
			preferences_speed_picked(cx, picker);
		}
		Kind::ReplayPicker => replay_picker_choose(cx, picker),
		Kind::VictoryStatusPicker => VictoryStatusPicker::choice_changed(cx, picker),
		Kind::MpFiltersPicker => {
			mp_filters_ping_chosen(cx, picker);
		}
		Kind::GamespyPicker => vtable_dropped_trap("gamespy_picker_vtable", 0x8, "gamespy_staging"),
		// The original passes the picker's address, which the sound does
		// not read.
		Kind::CivilopediaPicker => picker_click_sound(cx, picker.index()),
		Kind::RemasterPicker => RemasterPicker::choice_changed(cx, picker),
	}
}
