//! The scenario in a saved game. A saved game's first record is the
//! scenario's "BIC " record, its bytes 0x124 to 0x32f (biq_size, the folder
//! and the file), and the BIQ data follows it. A save has the writer write
//! the scenario to bic__out.tmp and copies the file into the saved game; a
//! load copies the data out to bic__in_.tmp and has the scenario loader
//! (0x0059b030) load that, keeping the folder the record gave. The files go
//! through the platform's (`civ3_io::file`) instead of the original's
//! CreateFileA and file mappings: the save maps its file read-only and
//! copies biq_size bytes of the view, the load makes its file, sets its end
//! at biq_size, maps it writable and copies the data into the view, which
//! the unmap writes to the file. Both copy as the original's `rep movsd`,
//! which nothing overlaps; where the view or the saved game's bytes are
//! fewer than biq_size, the original copies past them, and here only what
//! they hold is copied.
//!
//! Neither removes its file, nor does the loader: the scenario's
//! constructor removes both at the start, and its destructor at the exit
//! (remove_temp_files), so that bic__out.tmp stays after a save and
//! bic__in_.tmp after a load until the game ends, as in the original; the
//! overlay keeps them out of the install.
//!
//! What else the original's frames hold nothing reads: the read's copy of
//! the folder before the record, which it compares with the new one, the
//! mapping's handle and the flag of a copy made. The debug output (a file
//! that cannot be written, opened, sized or mapped) is to the empty logger
//! (0x005f9920), which is not called.

use civ3_base::crt::strings::same_ignoring_case;
use civ3_base::symbols::globals;
use civ3_engine::state::EngineState;
use civ3_io::file::{self, Disposition, FROM_START, READING, WRITING};

use crate::biq::scenario_file::default_rules_loaded;
use crate::engine::dataio::BlockOwner;
use crate::engine::saved_fields::{read_saved_record, write_saved_record};
use crate::scenario::{SCENARIO_BLOCK, Scenario};
use crate::state::Cx;

const NONE: u32 = 0xffff_ffff;

/// The record's block, the scenario's at its address.
fn owner() -> BlockOwner {
	BlockOwner::Global(globals::SCENARIO)
}

/// The "BIC " record of `scenario` written at `bytes`: its bytes with the header.
fn write_record(scenario: &mut Scenario, bytes: &mut [u8]) -> u32 {
	let mut io = scenario.io;
	let n = write_saved_record(&mut io, owner(), &*scenario, &SCENARIO_BLOCK, bytes);
	scenario.io = io;
	n
}

impl Scenario {
	/// The "BIC " record's write: the record of the scenario's 0x124 to 0x32f
	/// (biq_size, the folder and the file) at `bytes`, the BIQ data after it
	/// (save_to_file_stream), then the record again, with biq_size the data's. The
	/// bytes of both, or 0 where the record cannot be written.
	pub fn write_data(cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		let n = write_record(&mut cx.gs.scenario, bytes);
		if n == 0 {
			return 0;
		}
		let data = Scenario::save_to_file_stream(cx, &mut bytes[n as usize..]);
		// Again, with the data's biq_size.
		write_record(&mut cx.gs.scenario, bytes);
		data + n
	}

	/// The "BIC " record's read: the record at `bytes`, then the BIQ data after
	/// it loaded (load_from_file_stream), with path_changed whether the folder
	/// differs from the one before, without case. The default rules' kind stays
	/// where the record was whole and the scenario had one, or where the load
	/// loaded the default rules again, and is 0 otherwise. The bytes of both.
	pub fn read_data(cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		let scenario = &mut *cx.gs.scenario;
		let folder = scenario.path.view().to_vec();
		let mut io = scenario.io;
		let n = read_saved_record(&mut io, owner(), scenario, &SCENARIO_BLOCK, bytes);
		scenario.io = io;
		// The kind stays only for a whole record.
		let whole = n == scenario.io.block_record_size();
		let mut kind = if whole { scenario.rules_kind } else { 0 };
		let mut keep = kind != 0;
		scenario.rules_kind = kind;
		scenario.path_changed = u8::from(!same_ignoring_case(scenario.path.view(), &folder));
		scenario.from_saved_game = 1;
		let data = Scenario::load_from_file_stream(cx, bytes.get(n as usize..).unwrap_or_default());
		let scenario = &mut *cx.gs.scenario;
		scenario.from_saved_game = 0;
		if !keep && default_rules_loaded(scenario) {
			keep = true;
			kind = scenario.rules_kind;
		}
		scenario.rules_kind = if keep && scenario.rules_kind != 0 {
			kind
		} else {
			0
		};
		data + n
	}

	/// The scenario written to bic__out.tmp (the rules, unless the default
	/// rules are those the scenario loaded last, GAME and LEAD), and biq_size
	/// bytes of the file copied to `to`. biq_size, or 0 where the file cannot
	/// be written, opened or mapped.
	pub fn save_to_file_stream(cx: &mut Cx<'_>, to: &mut [u8]) -> u32 {
		let rules = if default_rules_loaded(&cx.gs.scenario) {
			0
		} else {
			NONE
		};
		let path = cx.es.bic_out_tmp_name.get();
		if !Scenario::write_file(cx.gs, path, [rules, 0, NONE, NONE, NONE]) {
			return 0;
		}
		let Ok(handle) = file::open(path, READING, Disposition::OpenExisting) else {
			return 0;
		};
		let r = match file::map_view(handle, false) {
			Ok(view) => {
				let biq_size = cx.gs.scenario.biq_size;
				let n = (biq_size as usize).min(view.bytes().len()).min(to.len());
				to[..n].copy_from_slice(&view.bytes()[..n]);
				let _ = file::unmap_view(view);
				biq_size
			}
			Err(_) => 0,
		};
		file::close(handle);
		r
	}

	/// biq_size bytes from `from` written to bic__in_.tmp, which the scenario
	/// loader then loads with the same mask, loaded_from_stream set. biq_size, or 0
	/// where the file cannot be made at that size or mapped, or the loader
	/// fails.
	pub fn load_from_file_stream(cx: &mut Cx<'_>, from: &[u8]) -> u32 {
		let path = cx.es.bic_in_tmp_name.get();
		let Ok(handle) = file::open(path, READING | WRITING, Disposition::CreateEmpty) else {
			return 0;
		};
		let biq_size = cx.gs.scenario.biq_size;
		let mut copied = false;
		// SetFilePointer's offset without its high dword is signed. An empty
		// file has no view.
		if file::seek(handle, i64::from(biq_size as i32), FROM_START).is_ok()
			&& file::truncate(handle).is_ok()
			&& let Ok(mut view) = file::map_view(handle, true)
		{
			let n = (biq_size as usize).min(from.len()).min(view.bytes().len());
			view.bytes_mut()[..n].copy_from_slice(&from[..n]);
			let _ = file::unmap_view(view);
			copied = true;
		}
		file::close(handle);
		if !copied {
			return 0;
		}
		let size = cx.gs.scenario.biq_size;
		cx.gs.scenario.loaded_from_stream = 1;
		let mask = [NONE, 0, NONE, NONE, NONE];
		if Scenario::load_custom(cx, Some(path), None, &mask, 0) != 0 {
			return 0;
		}
		size
	}
}

/// bic__in_.tmp and bic__out.tmp removed: the scenario's destructor's, at the
/// game's exit.
pub fn remove_temp_files(es: &EngineState) {
	let _ = file::remove(es.bic_in_tmp_name.get());
	let _ = file::remove(es.bic_out_tmp_name.get());
}
