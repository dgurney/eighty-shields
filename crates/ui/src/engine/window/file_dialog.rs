//! The engine's Windows file box (`crate::engine::file_dialog`).
//!
//! The originals fill an OPENFILENAMEA and call GetSaveFileNameA or
//! GetOpenFileNameA, the save dialog's flags OFN_OVERWRITEPROMPT |
//! OFN_HIDEREADONLY | OFN_NOCHANGEDIR, the load dialog's OFN_PATHMUSTEXIST |
//! OFN_FILEMUSTEXIST too. The host's dialogs (`civ3_window::dialog`) ask
//! before they replace a file, and choose only files that are there, as
//! those flags ask; the current directory is left alone either way. A
//! dialog may choose a file anywhere the game can name, and gives it as a
//! path of at most MAX_PATH bytes with its NUL, as the 260 bytes of `file`
//! hold.

use civ3_base::text::cstr;
use civ3_window::dialog::{self, Filter, Kind, Request};

use crate::engine::file_dialog::FileBox;

/// The filter's capacity.
const FILTER_SIZE: usize = 0x104;

/// The filter's pairs, up to the empty string after them; a pattern cut
/// off by the filter's end is empty.
fn filters(file_box: &FileBox) -> Vec<Filter> {
	let mut strings = file_box.filter.data().split(|&c| c == 0);
	let mut out = Vec::new();
	while let Some(description) = strings.next().filter(|s| !s.is_empty()) {
		let patterns = strings.next().unwrap_or_default();
		out.push(Filter {
			description: description.to_vec(),
			patterns: patterns.to_vec(),
		});
	}
	out
}

fn choose(file_box: &mut FileBox, kind: Kind, name: bool) -> Option<Vec<u8>> {
	// A name to start at is the file's too.
	if !file_box.title.is_empty() {
		let title = file_box.title.view().to_vec();
		// A title of all 0x104 bytes (set_title allows one) fills `file`, and
		// strcpy's NUL lands on the title's first byte.
		if title.len() == 0x104 {
			file_box.file.assign_n(&title, title.len());
			file_box.title.data_mut()[0] = 0;
		} else {
			file_box.file.assign(&title);
		}
	}
	let chosen = dialog::choose(&Request {
		kind,
		filters: filters(file_box),
		file: file_box.file.view().to_vec(),
		folder: file_box.folder.view().to_vec(),
		extension: file_box.extension.view().to_vec(),
	})?;
	// At most MAX_PATH bytes with the NUL, as the dialog gives, so both fit.
	file_box.file.assign(&chosen);
	let name_at = chosen
		.iter()
		.rposition(|&c| matches!(c, b'\\' | b'/'))
		.map_or(0, |slash| slash + 1);
	file_box.title.assign(&chosen[name_at..]);
	Some(if name {
		file_box.title.view().to_vec()
	} else {
		file_box.file.view().to_vec()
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

impl FileBox {
	/// The constructor: no file, title, filter, extension or folder.
	pub fn new() -> Self {
		FileBox {
			vtable: civ3_base::vtable!(FILE_BOX_VTABLE),
			..FileBox::default()
		}
	}

	/// The dialog of a file to save to, which asks before it replaces one:
	/// it starts at `title`, where it has one, in `folder`. The chosen
	/// file's path in `file` and its name in `title`, and the one of them
	/// `name` asks for; none where the player cancels. The second argument
	/// nothing reads.
	pub fn save(&mut self, name: bool) -> Option<Vec<u8>> {
		choose(self, Kind::Save, name)
	}

	/// The dialog of a file to load, which must be there, as `save`'s.
	pub fn open(&mut self, name: bool) -> Option<Vec<u8>> {
		choose(self, Kind::Open, name)
	}

	/// Its destructor, which only restores the class; its storage is its
	/// owner's.
	pub fn destruct(&mut self) {
		self.vtable = civ3_base::vtable!(FILE_BOX_VTABLE);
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
			let start = end + cstr::view(&filter[end..]).len();
			for (k, &c) in text.iter().chain(std::iter::once(&0)).enumerate() {
				if let Some(slot) = filter.get_mut(start + k) {
					*slot = c;
				}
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
	/// and its NUL goes on past the field into `unused_path_buffer`'s first byte, as
	/// the original's strcat puts it.
	pub fn set_title(&mut self, title: Option<&[u8]>) -> i32 {
		if let Some(text) = title
			&& cstr::view(text).len() == 0x104
		{
			self.title.assign_n(cstr::view(text), 0x104);
			self.unused_path_buffer[0] = 0;
			return 0;
		}
		set(&mut self.title, title, 0x104)
	}
}
