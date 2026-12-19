//! The file browser's run, its folder's listing, its acceptance of a name
//! and its buttons.
//!
//! It moves between folders as the original does, by the platform's
//! current directory (SetCurrentDirectoryA's and GetCurrentDirectoryA's):
//! it takes the current directory as it opens (`opened_in`) and sets it
//! back as it closes, keeps a copy of it before each move (`folder`) to go
//! back to where the move fails, and lists and looks up the names it is
//! given relative to it. The searches, `_access` and the last errors they
//! leave are those of the original's calls, one for one.
//!
//! A browser is a field of the file window that holds it, so its functions
//! take that window.

use civ3_base::crt::strings::same_ignoring_case;
use civ3_base::literals::source::STR_DOT;
use civ3_base::{FixedString, text::cstr};
use civ3_engine::files::string_trim;
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::regions::WindowId;
use civ3_engine::ui::name_list::NameList;
use civ3_io::file;

use crate::controls::list_box::{list_box_selected, list_box_selected_id};
use crate::controls::list_part::name_list_construct;
use crate::controls::text_field::{control_list_current, control_list_has, surface_set_markup};
use crate::controls::window::focus_lost_writes;
use crate::dispatch;
use crate::engine::form::SurfaceAt;
use crate::engine::window::window_helpers::jgl_surface_of;
use crate::file_browser::FileWindow;
use crate::file_window::AlphaSave;
use crate::list_box::{ListBox, ListBoxBase};
use crate::popup::BasePopup;
use crate::state::UiCx;
use crate::text_field::EditBox;

const STR_DOT_DOT: &[u8] = b"..";
const STR_FILEWIN_ILLEGALCHAR: &[u8] = b"FILEWIN_ILLEGALCHAR";
const STR_FILEWIN_LOAD: &[u8] = b"FILEWIN_LOAD";
const STR_FILEWIN_SAVEEXISTS: &[u8] = b"FILEWIN_SAVEEXISTS";

/// The list box's window's flags where the browser's settings give none.
const DEFAULT_LIST_FLAGS: u32 = 0x80060;

/// What a popup's text says, from jackal.txt (in `opened_in`), with its
/// flags.
const TEXT_FLAGS: u32 = 0x1200000;
const ASK_FLAGS: u32 = 0x1200040;
const ILLEGAL_FLAGS: u32 = 0x200040;

/// The characters a file's name cannot have.
const ILLEGAL_CHARACTERS: &[u8] = b"\\\"/[]:;=";

fn browser<'a>(cx: &'a UiCx<'_>, window: WindowId) -> &'a FileWindow {
	&cx.ui.windows.part::<AlphaSave>(window).browser
}

fn browser_mut<'a>(cx: &'a mut UiCx<'_>, window: WindowId) -> &'a mut FileWindow {
	&mut cx.ui.windows.part_mut::<AlphaSave>(window).browser
}

/// The search of `name` from the current directory: its first entry, or
/// none where it finds nothing.
fn find(name: &[u8]) -> Option<file::Entry> {
	file::find(cstr::view(name)).ok()?.into_iter().next()
}

/// The search of `name`, all its entries.
fn find_all(name: &[u8]) -> Option<Vec<file::Entry>> {
	file::find(cstr::view(name)).ok()
}

/// The current directory moved to `to` (SetCurrentDirectoryA's).
fn move_to(to: &[u8]) -> bool {
	file::set_current_directory(cstr::view(to))
}

fn current_directory() -> Vec<u8> {
	civ3_io::vfs::current_directory()
}

/// The last '.' of the string but its first byte (a search back from its
/// end), or none.
fn last_dot(s: &[u8]) -> Option<usize> {
	let view = cstr::view(s);
	(1..=view.len()).rev().find(|&p| view.get(p) == Some(&b'.'))
}

/// strcpy's, as the original's string_clear leaves a field: the bytes and
/// the NUL.
fn put<const N: usize>(to: &mut FixedString<N>, s: &[u8]) {
	to.assign(cstr::view(s));
}

/// Opens the browser for `state` and runs it (AlphaSave::save and
/// _load, which differ in what they do with the file they open on): the
/// path chosen, or none where it is cancelled.
fn run(cx: &mut UiCx<'_>, window: WindowId, state: i32) -> Option<Vec<u8>> {
	let b = browser(cx, window);
	let form = b.window?;
	let (list, field) = (b.list.id, b.field.id);
	let b = browser_mut(cx, window);
	b.state = state;
	put(&mut b.opened_in, &current_directory());
	let opened_in = b.opened_in.view().to_vec();
	put(&mut b.folder, &opened_in);
	let start = b.start_folder.view().to_vec();
	FileWindow::list_folder(cx, window, Some(&start));
	if browser(cx, window).file.data()[0] != 0 {
		let mut name = browser(cx, window).file.view().to_vec();
		match last_dot(&name) {
			Some(dot) => {
				let b = browser(cx, window);
				let shown = (0..b.extension_count)
					.any(|k| same_ignoring_case(&name[dot..], b.extension(k)));
				if !shown {
					name.clear();
				}
			}
			None => {
				let extension = browser(cx, window).extension(0).to_vec();
				name.extend_from_slice(&extension);
			}
		}
		put(&mut browser_mut(cx, window).file, &name);
		match find(&name) {
			None => {
				if state == FileWindow::SAVING {
					let mut text = name.clone();
					EditBox::set_text(cx, field, Some(&mut text));
					// The text cut in its caller's string, the browser's file.
					put(&mut browser_mut(cx, window).file, &text);
					EditBox::caret_to_end(cx, field);
				}
			}
			Some(entry) => {
				let row = ListBox::find_entry(cx, list, Some(&entry.name));
				if row >= 0 {
					ListBox::set_selected_pos(cx, list, row, 1);
					if state == FileWindow::SAVING {
						dispatch::redraw(cx, list);
					}
				}
			}
		}
	}
	cx.ui.file_browser_running = Some(window);
	let outer = cx.ui.file_browser_run_writes;
	cx.ui.file_browser_run_writes = Some(focus_lost_writes(cx));
	dispatch::set_modal(cx, form, 1, None, None);
	cx.ui.file_browser_run_writes = outer;
	dispatch::hide(cx, form);
	if browser(cx, window).state != FileWindow::CANCELLED {
		put(&mut browser_mut(cx, window).folder, &current_directory());
		let folder = browser(cx, window).folder.view().to_vec();
		FileWindow::set_start_folder(cx, window, Some(&folder));
	}
	move_to(browser(cx, window).opened_in.view());
	if browser(cx, window).state == FileWindow::CANCELLED {
		return None;
	}
	Some(browser(cx, window).path.view().to_vec())
}

/// The browser's path, its file's name and its first file, as the
/// original lays them out one after another in the browser: a name too long
/// for its field goes on into the next.
struct Names {
	bytes: Vec<u8>,
}

impl Names {
	const PATH: usize = 0;
	const NAME: usize = 0x104;
	const FILE: usize = 0x208;

	fn of(b: &FileWindow) -> Self {
		let mut bytes = Vec::with_capacity(0x30c);
		bytes.extend_from_slice(b.path.data());
		bytes.extend_from_slice(b.name.data());
		bytes.extend_from_slice(b.file.data());
		Self { bytes }
	}

	fn write_back(&self, b: &mut FileWindow) {
		b.path
			.data_mut()
			.copy_from_slice(&self.bytes[Self::PATH..Self::NAME]);
		b.name
			.data_mut()
			.copy_from_slice(&self.bytes[Self::NAME..Self::FILE]);
		b.file.data_mut().copy_from_slice(&self.bytes[Self::FILE..]);
	}

	/// The string at `at`, up to its NUL.
	fn text(&self, at: usize) -> Vec<u8> {
		cstr::view(&self.bytes[at..]).to_vec()
	}

	/// strcpy's of `view` at `at`.
	fn put(&mut self, at: usize, s: &[u8]) {
		let view = cstr::view(s);
		self.bytes[at..at + view.len()].copy_from_slice(view);
		self.bytes[at + view.len()] = 0;
	}

	/// strcat's of `s` to the string at `at`.
	fn append(&mut self, at: usize, s: &[u8]) {
		let end = at + cstr::view(&self.bytes[at..]).len();
		self.put(end, s);
	}
}

impl FileWindow {
	/// The browser run to save: the path chosen, or none.
	pub fn save(cx: &mut UiCx<'_>, window: WindowId) -> Option<Vec<u8>> {
		run(cx, window, FileWindow::SAVING)
	}

	/// The browser run to load: the path chosen, or none.
	pub fn load(cx: &mut UiCx<'_>, window: WindowId) -> Option<Vec<u8>> {
		run(cx, window, FileWindow::LOADING)
	}

	/// The folder `to` listed: moved to (else the one the browser shows
	/// listed again, where it can be moved back to), its folders (but the
	/// one above, which is a row of its own) and files sorted without case
	/// into the list box, which is set up the first time and drawn anew
	/// after: 1, 0 where the move failed, 1 where the box fails.
	pub fn list_folder(cx: &mut UiCx<'_>, window: WindowId, to: Option<&[u8]>) -> i32 {
		// The lists of the folders and of the files, where the original's
		// frame has them: the files' list is made first, and ends last.
		let mut files = NameList::default();
		let mut folders = NameList::default();
		name_list_construct(cx.es, &mut files);
		name_list_construct(cx.es, &mut folders);
		let result = list_folder_into(cx, window, to, &mut files, &mut folders);
		folders.destruct(cx.es);
		files.destruct(cx.es);
		result
	}

	/// The name typed (or chosen) accepted: a folder is moved to, a file
	/// chosen (where it is there to load, or saved to unless the player
	/// keeps one there or its name has a character a file's cannot), or a
	/// popup says why not; then the focus back where it was.
	pub fn accept(cx: &mut UiCx<'_>, window: WindowId) {
		// The popup, where the original's frame has it.
		let popup = cx.ui.windows.make::<BasePopup>(cx.es).id;
		BasePopup::construct(cx, popup);
		accept_with(cx, window, popup);
		// The popup's destructor, which the original inlines at each end:
		// here the choices' list, its members and the name lists whole, the
		// buttons a level (0x0062a817); above, the choices' list a level
		// alone (0x0062a153).
		BasePopup::destruct(cx, popup);
		cx.ui.windows.free(cx.es, popup);
	}

	/// A button of the browser's clicked: Cancel ends it cancelled, OK
	/// accepts its name, and Up lists the folder above.
	pub fn clicked(cx: &mut UiCx<'_>, window: WindowId, id: i32) {
		match id {
			FileWindow::CANCEL => {
				browser_mut(cx, window).state = FileWindow::CANCELLED;
				if let Some(form) = browser(cx, window).window {
					dispatch::release_modal(cx, form);
				}
			}
			FileWindow::OK => {
				// The focus goes back to the text field only where it lost
				// it while this browser ran: an earlier focus_lost may be a
				// window since ended, or another at the same place.
				let field = browser(cx, window).field.id;
				let writes = cx.ui.file_browser_run_writes;
				if (writes.is_none() || Some(focus_lost_writes(cx)) != writes)
					&& cx.ui.focus_lost == Some(field)
				{
					let form = browser(cx, window)
						.window
						.expect("a running browser's window");
					control_list_has(cx, form, Some(field));
				}
				FileWindow::accept(cx, window);
			}
			FileWindow::UP => {
				move_to(STR_DOT_DOT);
				FileWindow::list_folder(cx, window, Some(STR_DOT.get()));
			}
			_ => {}
		}
	}
}

fn list_folder_into(
	cx: &mut UiCx<'_>,
	window: WindowId,
	to: Option<&[u8]>,
	files: &mut NameList,
	folders: &mut NameList,
) -> i32 {
	let Some(to) = to else {
		return 0;
	};
	// The folder that `to` names, moved to; else the one the browser shows
	// is listed again, where it can be moved back to.
	let mut result = 1;
	put(&mut browser_mut(cx, window).folder, &current_directory());
	if !move_to(to) {
		result = 0;
		if !move_to(browser(cx, window).folder.view()) {
			return 0;
		}
	}
	let found = find_all(b".\\*");
	let (list, form) = (browser(cx, window).list.id, browser(cx, window).window);
	let base = cx.ui.windows.part_mut::<ListBoxBase>(list);
	base.rows.clear_names(cx.es);
	base.selected = 0;
	let box_ = cx.ui.windows.part_mut::<ListBox>(list);
	box_.top = 0;
	box_.lines = 0;
	let mut above = false;
	if let Some(entries) = found {
		for e in entries {
			let name = cstr::view(&e.name).to_vec();
			if e.directory {
				if name == b".." {
					above = true;
				} else if name != b"." {
					folders.add_named(cx.es, &name, 0, 0, 0);
				}
			} else if !FileWindow::hides(cx, window, &name) {
				files.add_named(cx.es, &name, 1, 0, 0);
			}
		}
	}
	let surface = SurfaceAt::Form(list);
	surface_set_markup(cx, surface, 0);
	// Each list's rows, sorted without case, their ids the lists' (0 for a
	// folder, 1 for a file, 2 for the folder above).
	let add_rows = |cx: &mut UiCx<'_>, rows: &mut NameList| {
		rows.sort(cx.es, 1);
		rows.seek(cx.es, -1);
		for _ in 0..rows.list.count {
			rows.next(cx.es);
			let id = rows.cursor_id(cx.es);
			let name = rows.cursor_name(cx.es).map(<[u8]>::to_vec);
			ListBox::add_item(cx, list, name.as_deref(), id, 0);
		}
	};
	if browser(cx, window).flags & FileWindow::FILES_ONLY == 0 {
		if above {
			ListBox::add_item(cx, list, Some(STR_DOT_DOT), 2, 0);
			let field = browser(cx, window).field.id;
			let mut dots = STR_DOT_DOT.to_vec();
			EditBox::set_text(cx, field, Some(&mut dots));
		}
		add_rows(cx, folders);
	}
	add_rows(cx, files);

	// The box set up in the window the first time, while its surface has
	// no pixels, and drawn anew after.
	let locked = match jgl_surface_of(cx, surface) {
		Some(jgl) => cx.es.jgl_state.surfaces[jgl]
			.get_data()
			.is_some()
			.then_some(jgl),
		None => None,
	};
	let error = match locked {
		None => {
			let settings = cx.ui.file_browser_settings.flags;
			let flags = if settings != 0 {
				settings
			} else {
				DEFAULT_LIST_FLAGS
			};
			ListBox::set_up(cx, list, form, flags)
		}
		Some(jgl) => {
			cx.es.jgl_state.surfaces[jgl].release_data(1);
			ListBox::update_changes(cx, list)
		}
	};
	if error != 0 {
		return 1;
	}
	dispatch::show(cx, list, 0);
	result
}

fn accept_with(cx: &mut UiCx<'_>, window: WindowId, popup: WindowId) {
	let say = |cx: &mut UiCx<'_>, key: &[u8], flags: u32| {
		let mut script = browser(cx, window).opened_in.view().to_vec();
		script.extend_from_slice(b"\\jackal");
		BasePopup::set_text_key(cx, popup, &script, key, -1, None, flags);
		BasePopup::exec(cx, popup, 0, None)
	};
	let b = browser(cx, window);
	let form = b.window.expect("an accepting browser runs in its window");
	let (list, field) = (b.list.id, b.field.id);
	// On a phone tapping a directory navigates directly. The separate
	// Open and Save buttons always submit the visible file name.
	let typed = cx.ui.phone.is_some() || control_list_current(cx, form) == Some(field);

	// The name: the text field's (trimmed), or the chosen row's, and what
	// the row is (its id: 0 for a folder, 1 for a file, 2 for the folder
	// above). A name typed is a folder until it is known to be a file.
	let mut kind;
	let name: Vec<u8> = if typed
		|| browser(cx, window).state != FileWindow::SAVING
		|| list_box_selected_id(cx, list) == 1
	{
		kind = 0;
		EditBox::caret_to_end(cx, field);
		// The trim is of the field's own text, in its buffer.
		let buffer =
			EditBox::text_mut(cx, field).expect("the browser's field has its text's buffer");
		string_trim(buffer);
		cx.ui.windows.part::<EditBox>(field).text_bytes().to_vec()
	} else {
		let row = list_box_selected(cx, list);
		kind = list_box_selected_id(cx, list);
		let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(list).rows;
		rows.seek(cx.es, row);
		rows.cursor_name(cx.es)
			.map(<[u8]>::to_vec)
			.unwrap_or_default()
	};
	if name.is_empty() {
		say(cx, STR_FILEWIN_ILLEGALCHAR, TEXT_FLAGS);
		return;
	}
	if name == b".." {
		kind = 2;
	}

	// A name with an extension is a folder where it names one, else a
	// file; one without is a file with the first extension it is found
	// with. The original copies the name into a frame's buffer of a path's
	// size, which a name of the field's most characters runs past; here it
	// is whole.
	let mut checked = name.clone();
	if kind != 2 {
		let dot = last_dot(&checked);
		let mut folder = false;
		if civ3_io::file::attributes(civ3_base::text::until_nul(&checked)).is_ok()
			&& let Some(entry) = find(&checked)
			&& entry.directory
		{
			folder = true;
			kind = 0;
		}
		if !folder {
			kind = 0;
			for k in 0..browser(cx, window).extension_count {
				if dot.is_none() {
					if let Some(d) = last_dot(&checked) {
						checked.truncate(d);
					}
					checked.extend_from_slice(browser(cx, window).extension(k));
				}
				if find(&checked).is_some() {
					kind = 1;
					break;
				}
			}
		}
	}

	// A file: its path and name, then the browser closed with it, or a
	// popup that says why not.
	let choose = |cx: &mut UiCx<'_>| {
		let mut names = Names::of(browser(cx, window));
		names.put(Names::PATH, b"");
		names.put(Names::NAME, b"");
		if checked.contains(&b'\\') || checked.contains(&b'/') {
			if checked.get(1) != Some(&b':') && checked.first() != Some(&b'/') {
				let cwd = current_directory();
				let sep = if cwd.starts_with(b"/") {
					b"/".as_slice()
				} else {
					b"\\"
				};
				names.put(Names::PATH, &cwd);
				if !matches!(checked.first(), Some(b'\\' | b'/')) {
					names.append(Names::PATH, sep);
				}
			}
			names.append(Names::PATH, &checked);
			let full = names.text(Names::PATH);
			let slash = full
				.iter()
				.rposition(|&b| matches!(b, b'\\' | b'/'))
				.expect("a path's separator");
			names.put(Names::NAME, &full[slash + 1..]);
		} else {
			names.put(Names::PATH, &current_directory());
			let path = names.text(Names::PATH);
			// The last byte of the path, which an empty one has before it.
			let last = if path.is_empty() {
				browser(cx, window).opened_in.data()[0x103]
			} else {
				path[path.len() - 1]
			};
			let sep = if path.starts_with(b"/") {
				b"/".as_slice()
			} else {
				b"\\"
			};
			if !matches!(checked.first(), Some(b'\\' | b'/')) && !matches!(last, b'\\' | b'/') {
				names.append(Names::PATH, sep);
			}
			names.append(Names::PATH, &checked);
			names.put(Names::NAME, &checked);
		}
		names.write_back(browser_mut(cx, window));
		let exists = find(&checked).is_some();
		let state = browser(cx, window).state;
		if state == FileWindow::LOADING {
			if exists {
				dispatch::release_modal(cx, form);
			} else {
				text_param_string(cx.es, 0, &checked, -1, -1);
				say(cx, STR_FILEWIN_LOAD, TEXT_FLAGS);
			}
		} else if state == FileWindow::SAVING {
			let alone = names.text(Names::NAME);
			if exists {
				text_param_string(cx.es, 0, &checked, -1, -1);
				if say(cx, STR_FILEWIN_SAVEEXISTS, ASK_FLAGS) == 0 {
					dispatch::release_modal(cx, form);
				}
			} else if !alone.iter().any(|c| ILLEGAL_CHARACTERS.contains(c)) {
				dispatch::release_modal(cx, form);
			} else {
				say(cx, STR_FILEWIN_ILLEGALCHAR, ILLEGAL_FLAGS);
			}
		}
	};
	match kind {
		0 => {
			// A folder, unless the browser shows none or the name is no
			// folder to move to.
			if browser(cx, window).flags & FileWindow::FILES_ONLY == 0
				&& FileWindow::list_folder(cx, window, Some(&name)) == 0
			{
				choose(cx);
			}
		}
		1 => choose(cx),
		2 if browser(cx, window).flags & FileWindow::FILES_ONLY == 0 => {
			FileWindow::list_folder(cx, window, Some(STR_DOT_DOT));
		}
		_ => {}
	}
	dispatch::set_dialog_focus(cx, form, Some(if typed { field } else { list }));
}
