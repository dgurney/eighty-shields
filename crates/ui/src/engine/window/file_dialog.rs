//! The engine's Windows file box (`crate::engine::file_dialog`).
//!
//! The originals fill an OPENFILENAMEA and call GetSaveFileNameA or
//! GetOpenFileNameA, the save dialog's flags OFN_OVERWRITEPROMPT |
//! OFN_HIDEREADONLY | OFN_NOCHANGEDIR, the load dialog's OFN_PATHMUSTEXIST |
//! OFN_FILEMUSTEXIST too. The host's dialogs (`civ3_window::dialog`) ask
//! before they replace a file, and choose only files that are there, as
//! those flags ask; the current directory is left alone either way. A
//! dialog may choose a file anywhere the guest can name, and gives it as a
//! path of at most MAX_PATH bytes with its NUL, as the 260 bytes of `file`
//! hold.

use civ3_base::text::cstr;
use civ3_window::dialog::{self, Filter, Kind, Request};

use crate::engine::file_dialog::FileDialog;

/// The filter's capacity.
const FILTER_SIZE: usize = 0x104;

/// The filter's string at `at`, and `at` moved past its NUL.
fn next_string(filter: &[u8], at: &mut usize) -> Vec<u8> {
	let mut text = Vec::new();
	while *at < FILTER_SIZE {
		let ch = filter[*at];
		if ch == 0 {
			break;
		}
		text.push(ch);
		*at += 1;
	}
	*at += 1;
	text
}

/// The filter's pairs, up to the empty string after them.
fn filters(d: &FileDialog) -> Vec<Filter> {
	let mut out = Vec::new();
	let filter = d.filter.data();
	let mut at = 0;
	while at < FILTER_SIZE {
		let description = next_string(filter, &mut at);
		if description.is_empty() {
			break;
		}
		let patterns = next_string(filter, &mut at);
		out.push(Filter {
			description,
			patterns,
		});
	}
	out
}

fn choose(d: &mut FileDialog, kind: Kind, name: bool) -> Option<Vec<u8>> {
	// A name to start at is the file's too.
	if !d.title.is_empty() {
		let title = d.title.view().to_vec();
		// A title of all 0x104 bytes (set_title allows one) fills `file`, and
		// strcpy's NUL lands on the title's first byte.
		if title.len() == 0x104 {
			d.file.assign_n(&title, title.len());
			d.title.data_mut()[0] = 0;
		} else {
			d.file.assign(&title);
		}
	}
	let chosen = dialog::choose(&Request {
		kind,
		filters: filters(d),
		file: d.file.view().to_vec(),
		folder: d.folder.view().to_vec(),
		extension: d.extension.view().to_vec(),
	})?;
	// At most MAX_PATH bytes with the NUL, as the dialog gives, so both fit.
	d.file.assign(&chosen);
	let name_at = chosen
		.iter()
		.rposition(|&c| c == b'\\')
		.map_or(0, |slash| slash + 1);
	d.title.assign(&chosen[name_at..]);
	Some(if name {
		d.title.view().to_vec()
	} else {
		d.file.view().to_vec()
	})
}

/// The text, of at most `max` characters, strcat onto the emptied field: 0,
/// or 3 where it is longer.
fn set<const N: usize>(
	field: &mut civ3_base::FixedString<N>,
	text: Option<&[u8]>,
	max: usize,
) -> i32 {
	if let Some(text) = text
		&& cstr::view(text).len() > max
	{
		return 3;
	}
	field.data_mut()[0] = 0;
	if let Some(text) = text {
		field.append(text);
	}
	0
}

impl FileDialog {
	/// The constructor: no file, title, filter, extension or folder.
	pub fn new() -> Self {
		let mut dialog = FileDialog {
			vtable: civ3_base::vtable!(FILE_DIALOG_VTABLE),
			..FileDialog::default()
		};
		dialog.filter_end = 0;
		let filter = dialog.filter.data_mut();
		filter[1] = 0;
		filter[0] = 0;
		dialog.file.data_mut()[0] = 0;
		dialog.title.data_mut()[0] = 0;
		dialog.unknown_20c[0] = 0;
		dialog.extension.data_mut()[0] = 0;
		dialog.folder.data_mut()[0] = 0;
		dialog
	}

	/// The dialog of a file to save to, which asks before it replaces one:
	/// it starts at `title`, where it has one, in `folder`. The chosen
	/// file's path in `file` and its name in `title`, and the one of them
	/// `name` asks for; none where the player cancels. The second argument
	/// nothing reads.
	pub fn save(&mut self, name: bool, unused: u32) -> Option<Vec<u8>> {
		choose(self, Kind::Save, name)
	}

	/// The dialog of a file to load, which must be there, as `save`'s.
	pub fn open(&mut self, name: bool, unused: u32) -> Option<Vec<u8>> {
		choose(self, Kind::Open, name)
	}

	/// The deleting destructor: the destructor, which only restores the
	/// class; its storage is its owner's to free where `flags` has bit 0.
	pub fn scalar_deleting_destructor(&mut self, flags: u32) {
		self.vtable = civ3_base::vtable!(FILE_DIALOG_VTABLE);
	}

	/// A pair of the filter added, its description first: 0, or 3 where
	/// either string is null, or 4 where the filter has no room for them.
	/// Each string goes after the last, the end moved past its NUL and an
	/// empty string left there. The room check lets the pair's two NULs
	/// and the empty string after them run up to three bytes past the
	/// filter, which the original writes into the field after it; no caller
	/// adds a pair that long, so writes stay within the filter buffer.
	pub fn add_filter(&mut self, patterns: Option<&[u8]>, description: Option<&[u8]>) -> i32 {
		let (Some(description), Some(patterns)) = (description, patterns) else {
			return 3;
		};
		let description = cstr::view(description);
		let patterns = cstr::view(patterns);
		let room = 0x104 - description.len() as i32 - patterns.len() as i32;
		if room < self.filter_end as i32 {
			return 4;
		}
		for text in [description, patterns] {
			let filter = self.filter.data_mut();
			let end = self.filter_end as usize;
			let length = cstr::view(&filter[end..]).len();
			let mut at = end + length;
			for &c in text.iter().chain(std::iter::once(&0)) {
				if at < FILTER_SIZE {
					filter[at] = c;
				}
				at += 1;
			}
			let length = if end < FILTER_SIZE {
				cstr::view(&filter[end..]).len()
			} else {
				0
			};
			self.filter_end = (end + length + 1) as u32;
			if (self.filter_end as usize) < FILTER_SIZE {
				filter[self.filter_end as usize] = 0;
			}
		}
		0
	}

	/// The extension set, or cleared where none: 0, or 3 where it is longer
	/// than 3 bytes.
	pub fn set_extension(&mut self, extension: Option<&[u8]>) -> i32 {
		set(&mut self.extension, extension, 3)
	}

	/// The name to start at set, or cleared where none: 0, or 3 where it is
	/// longer than 0x104 bytes. A title of all 0x104 bytes passes the check,
	/// and its NUL goes on past the field into `unknown_20c`'s first byte, as
	/// the original's strcat puts it.
	pub fn set_title(&mut self, title: Option<&[u8]>) -> i32 {
		if let Some(text) = title
			&& cstr::view(text).len() == 0x104
		{
			self.title.assign_n(cstr::view(text), 0x104);
			self.unknown_20c[0] = 0;
			return 0;
		}
		set(&mut self.title, title, 0x104)
	}
}
