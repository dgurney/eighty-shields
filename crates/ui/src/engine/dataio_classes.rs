//! The interface's part of the save codec: the two records that the
//! interface holds, the main screen's CNSL and the foreign advisor's FAXX,
//! as the codec's `DataIO` records. The codec reaches the interface's state
//! through the rules' context, whose interface is the interface's state
//! (`InterfaceState::of`).

use civ3_game::engine::dataio::{DataIO, DataIOBase, Transfer};
use civ3_game::engine::saved_fields::SavedFields;
use civ3_game::state::Cx;

use crate::advisor_foreign::{FOREIGN_BLOCK, ForeignAdvisor};
use crate::main_screen::MainScreen;
use crate::state::{InterfaceState, UiCx};

/// The main screen's CNSL record (main_screen_cnsl_vtable), which the save
/// reaches through `Interface::console_record`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct TheConsoleRecord;

/// The foreign advisor's FAXX record (foreign_advisor_dataio_vtable), which
/// the save reaches through `Interface::foreign_advisor_record`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct TheForeignRecord;

impl DataIO for TheConsoleRecord {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		let ui = InterfaceState::of(cx);
		let screen = ui.main_screen.id;
		&mut ui.windows.part_mut::<MainScreen>(screen).cnsl.io
	}
	/// Slot 0: the main screen's DataIO part's deleting destructor.
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		let ui: &mut dyn std::any::Any = &mut *cx.ui;
		let ui = ui
			.downcast_mut::<InterfaceState>()
			.expect("the rules' interface is the interface's state");
		crate::main::main_screen_slots::main_screen_dataio_delete(
			&mut UiCx::new(cx.gs, cx.es, ui),
			flags,
		);
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		let io = *self.io(cx);
		crate::main::main_screen_slots::main_screen_record_size(&io)
	}
	/// The block's fields one by one (ui::console_fields).
	fn transfer_object_fields(&mut self, cx: &mut Cx<'_>, transfer: Transfer<'_>) -> bool {
		let ui = InterfaceState::of(cx);
		match transfer {
			Transfer::Write(payload) => {
				let size = payload.len() as u32;
				let mut fields = SavedFields::new(payload, size, true);
				crate::main::main_screen_ends::console_fields(ui, &mut fields);
			}
			Transfer::Read(payload) => {
				let mut copy = payload.to_vec();
				let size = copy.len() as u32;
				let mut fields = SavedFields::new(&mut copy, size, false);
				crate::main::main_screen_ends::console_fields(ui, &mut fields);
			}
		}
		true
	}
}

impl DataIO for TheForeignRecord {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		let ui = InterfaceState::of(cx);
		let advisor = ui.foreign_advisor.id;
		&mut ui.windows.part_mut::<ForeignAdvisor>(advisor).record.io
	}
	/// Slot 0: the foreign advisor's deleting destructor, reached through
	/// its DataIO base (foreign_advisor_dataio_delete).
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		let ui: &mut dyn std::any::Any = &mut *cx.ui;
		let ui = ui
			.downcast_mut::<InterfaceState>()
			.expect("the rules' interface is the interface's state");
		crate::advisors::advisor_foreign::foreign_advisor_dataio_delete(
			&mut UiCx::new(cx.gs, cx.es, ui),
			flags,
		);
	}
	/// The block's size with the record's header (block_record_size).
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		self.io(cx).block_record_size()
	}
	/// The block, from `mode` to `people` (foreign_block), a field at a
	/// time; the record keeps the base's write and read.
	fn transfer_object_fields(&mut self, cx: &mut Cx<'_>, transfer: Transfer<'_>) -> bool {
		let ui = InterfaceState::of(cx);
		let advisor = ui.foreign_advisor.id;
		let record = &mut ui.windows.part_mut::<ForeignAdvisor>(advisor).record;
		transfer.block(record, &FOREIGN_BLOCK);
		true
	}
}

#[cfg(test)]
mod tests;
