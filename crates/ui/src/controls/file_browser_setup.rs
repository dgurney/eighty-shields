//! The file browser's setting up: what the Save and Load screens set
//! before they open it, its icons, and its OK and Cancel.
//!
//! The compiler inlines strlen, strcpy and strcat as string instructions,
//! which copy forwards a dword at a time; the setters copy as they do, a
//! copy's NUL past its field going on into the field after it.
//!
//! A browser is reached by the file window that holds it (`window`, its
//! `FileWindow::browser`).

use civ3_base::crt::strings::same_ignoring_case;
use civ3_base::literals::source::{str_backslash, str_dot, str_jackal_pcx};
use civ3_base::text::until_nul;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::Surface;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_jgl::graphsy::Graphsy;

use crate::controls::Button;
use crate::controls::list_part::list_part_set_bounds_rect;
use crate::dispatch;
use crate::engine::form::Form;
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::file_browser::{FileBrowser, FileBrowserSettings};
use crate::file_window::FileWindow;
use crate::list_box::{ListBox, ListBoxBase, ListRowDraw};
use crate::state::UiCx;
use crate::text_field::TextField;

/// The longest file and folder the browser takes, without the NUL.
const path_max: usize = 0x104;

/// The browser of the file window `window`.
fn browser<'a>(cx: &'a mut UiCx<'_>, window: WindowId) -> &'a mut FileBrowser {
	&mut cx.ui.windows.part_mut::<FileWindow>(window).browser
}

/// strcpy as the compiler inlines it, into a field just emptied: `s` and its
/// NUL copied forwards from the field's start, a byte past the field going
/// on into `spill`, the field after it.
fn copy_spilling(to: &mut [u8], spill: &mut [u8], s: &[u8]) {
	for (k, &byte) in s.iter().chain(std::iter::once(&0)).enumerate() {
		match to.get_mut(k) {
			Some(at) => *at = byte,
			None => spill[k - to.len()] = byte,
		}
	}
}

/// The browser's three icons, each a static sprite with a bit of its own in
/// the guard of their exit destructors: a folder's, a file's and the folder
/// above's, in jackal.pcx's first row from x = 1, 18 and 35.
#[derive(Clone, Copy)]
enum Icon {
	Folder,
	File,
	Up,
}

impl Icon {
	const all: [Icon; 3] = [Icon::Folder, Icon::File, Icon::Up];

	fn sprite(self, cx: &UiCx<'_>) -> SpriteRef {
		match self {
			Icon::Folder => cx.ui.file_browser_folder_icon,
			Icon::File => cx.ui.file_browser_file_icon,
			Icon::Up => cx.ui.file_browser_up_icon,
		}
	}

	fn bit(self) -> u8 {
		match self {
			Icon::Folder => 1,
			Icon::File => 2,
			Icon::Up => 4,
		}
	}
}

fn construct_icon(cx: &mut UiCx<'_>, icon: Icon) -> SpriteRef {
	let sprite = icon.sprite(cx);
	cx.es.sprites[sprite] = Sprite::new();
	sprite
}

/// The icon's sprite released.
fn release_icon(cx: &mut UiCx<'_>, icon: Icon) {
	let sprite = icon.sprite(cx);
	let mut s = std::mem::take(&mut cx.es.sprites[sprite]);
	s.release(cx.es);
	cx.es.sprites[sprite] = s;
}

/// The icon's exit destructor: its sprite released once.
fn destroy_icon(cx: &mut UiCx<'_>, icon: Icon) -> u32 {
	let old = cx.ui.file_browser_icons_destructed;
	if old & icon.bit() != 0 {
		return 0;
	}
	cx.ui.file_browser_icons_destructed = old | icon.bit();
	release_icon(cx, icon);
	0
}

/// What the constructor and the close leave of its strings: no file, no
/// extensions, and "." to start in.
fn clear_strings(cx: &mut UiCx<'_>, window: WindowId) {
	let b = browser(cx, window);
	b.path.data_mut()[0] = 0;
	b.name.data_mut()[0] = 0;
	b.file.data_mut()[0] = 0;
	b.extension_count = 0;
	b.start_folder.data_mut()[0] = 0;
	copy_spilling(b.start_folder.data_mut(), &mut b.pad2, str_dot.get());
}

impl FileBrowser {
	/// Its constructor: its sprite, its buttons, its text field and its
	/// list, then no strings, window or list window.
	pub fn construct(cx: &mut UiCx<'_>, window: WindowId) {
		let b = browser(cx, window);
		b.vtable = civ3_base::vtable!(file_browser_vtable);
		b.sprite = Sprite::new();
		let (ok, cancel, field, list) = (b.ok_button.id, b.cancel_button.id, b.field.id, b.list.id);
		Button::construct(cx, ok);
		Button::construct(cx, cancel);
		TextField::construct(cx, field);
		ListBox::construct(cx, list);
		clear_strings(cx, window);
		let b = browser(cx, window);
		b.window = None;
		b.list_window = 0;
	}

	/// Its close (0x00628cf0): its buttons reset, its field and list
	/// emptied, its strings cleared, its icons released and no window.
	pub fn close(cx: &mut UiCx<'_>, window: WindowId) {
		let b = browser(cx, window);
		let (ok, cancel, field, list) = (b.ok_button.id, b.cancel_button.id, b.field.id, b.list.id);
		dispatch::reset(cx, ok);
		dispatch::reset(cx, cancel);
		TextField::clear_field(cx, field);
		ListBox::clear(cx, list);
		clear_strings(cx, window);
		for icon in Icon::all {
			release_icon(cx, icon);
		}
		browser(cx, window).window = None;
	}

	/// An extension (0x00629620), with its leading '.', of at most 4
	/// characters: 1 where it has 4 already, 0x10 for none, 3 for a longer
	/// one.
	pub fn add_extension(cx: &mut UiCx<'_>, window: WindowId, extension: Option<&[u8]>) -> i32 {
		let b = browser(cx, window);
		if b.extension_count == 4 {
			return 1;
		}
		let Some(extension) = extension else {
			return 0x10;
		};
		let at = (FileBrowser::extension_size as i32 * b.extension_count) as usize;
		let slot = &mut b.extensions.data_mut()[at..at + FileBrowser::extension_size as usize];
		slot[0] = 0;
		let extension = until_nul(extension);
		if extension.len() as u32 > FileBrowser::extension_size - 1 {
			return 3;
		}
		copy_spilling(slot, &mut [], extension);
		b.extension_count += 1;
		0
	}

	/// The folder to start in (0x006297f0): none empties it; 3 for one
	/// longer than a path.
	pub fn set_start_folder(cx: &mut UiCx<'_>, window: WindowId, folder: Option<&[u8]>) -> i32 {
		let b = browser(cx, window);
		let Some(folder) = folder else {
			b.start_folder.data_mut()[0] = 0;
			return 0;
		};
		let folder = until_nul(folder);
		if folder.len() > path_max {
			return 3;
		}
		b.start_folder.data_mut()[0] = 0;
		copy_spilling(b.start_folder.data_mut(), &mut b.pad2, folder);
		0
	}

	/// The file to start with (0x006296c0): its name after its last '\'
	/// (but its first byte), and its folder the folder to start in, a
	/// drive's with its '\' again; none empties the name. 3 for a path
	/// longer than a path.
	pub fn set_file(cx: &mut UiCx<'_>, window: WindowId, path: Option<&[u8]>) -> i32 {
		let Some(path) = path else {
			browser(cx, window).file.data_mut()[0] = 0;
			return 0;
		};
		let path = until_nul(path);
		if path.len() > path_max {
			return 3;
		}
		// The path's copy, cut at its last '\'. The original's is a frame
		// buffer of a path's size, which a path of the most characters
		// overruns with its NUL (and a drive's folder with its '\'): here
		// it holds the whole path.
		let mut copy = path.to_vec();
		let mut slash = copy.len();
		while slash != 0 && copy.get(slash).copied().unwrap_or(0) != b'\\' {
			slash -= 1;
		}
		let (name, folder) = if slash != 0 {
			let name = copy[slash + 1..].to_vec();
			copy.truncate(slash);
			(name, Some(copy))
		} else {
			(copy, None)
		};
		let b = browser(cx, window);
		b.file.data_mut()[0] = 0;
		let mut count = b.extension_count.to_le_bytes();
		copy_spilling(b.file.data_mut(), &mut count, &name);
		b.extension_count = i32::from_le_bytes(count);
		// A drive's folder ends with its '\' again.
		let folder = folder.map(|mut folder| {
			if folder.get(1) == Some(&b':') {
				folder.extend_from_slice(str_backslash.get());
			}
			folder
		});
		FileBrowser::set_start_folder(cx, window, folder.as_deref());
		0
	}

	/// Whether `name` is hidden (0x00629860): it has none of the browser's
	/// extensions, where it has some.
	pub fn hides(cx: &mut UiCx<'_>, window: WindowId, name: &[u8]) -> bool {
		let b = browser(cx, window);
		if b.extension_count == 0 {
			return false;
		}
		let name = until_nul(name);
		let Some(dot) = name.iter().rposition(|&c| c == b'.') else {
			return true;
		};
		for k in 0..b.extension_count {
			if same_ignoring_case(&name[dot..], b.extension(k)) {
				return false;
			}
		}
		true
	}

	/// Cancel (0x0062abc0): cancelled, and its window's modal run ended.
	pub fn cancel_pressed(cx: &mut UiCx<'_>, window: WindowId) -> u32 {
		let b = browser(cx, window);
		b.state = FileBrowser::cancelled;
		let open = b.window.expect("an open browser has its window");
		dispatch::end_modal(cx, open)
	}

	/// OK (0x0062ac80): the file accepted.
	pub fn ok_pressed(cx: &mut UiCx<'_>, window: WindowId, unused: u32) {
		FileBrowser::accept(cx, window);
	}

	/// open(_, parent, layout, flags): the browser made in `parent` (the
	/// file window's form) from the layout its one caller passes (0x004a034c:
	/// the settings word, which it keeps at file_browser_settings with the
	/// rest, and the list box's, the text field's, OK's and Cancel's
	/// rectangles), after its close: its icons read where flags has 1, its
	/// text field of up to 0x104 characters, its buttons with the popups'
	/// images, its list box in its rectangle with the row icons, and its
	/// LISTBOX. 0x10 without a parent or layout, a part's error, or 1 where
	/// the LISTBOX cannot be made.
	pub fn open(
		cx: &mut UiCx<'_>,
		window: WindowId,
		unused: u32,
		parent: Option<WindowId>,
		settings: Option<&FileBrowserSettings>,
		flags: u32,
	) -> u32 {
		// The scratch surface the original constructs (and nothing uses).
		let mut scratch = Surface::new(cx);
		let result = open_with(cx, window, parent, settings, flags);
		scratch.destruct(cx);
		result
	}
}

/// The rectangle's left, top, width and height, as the open passes them.
fn place(rect: &UiRect) -> [u32; 4] {
	let (left, top) = (rect.left as u32, rect.top as u32);
	[
		left,
		top,
		rect.right as u32 - left,
		rect.bottom as u32 - top,
	]
}

fn open_with(
	cx: &mut UiCx<'_>,
	window: WindowId,
	parent: Option<WindowId>,
	settings: Option<&FileBrowserSettings>,
	flags: u32,
) -> u32 {
	let (Some(layout), Some(_)) = (settings, parent) else {
		return 0x10;
	};
	let layout = *layout;
	FileBrowser::close(cx, window);
	cx.ui.file_browser_settings = layout;
	browser(cx, window).window = parent;
	if cx.es.jgl.is_some() {
		Graphsy::set_sprite_scale(&mut cx.es.jgl_state, 1, 1, 1);
	}
	if flags & FileBrowser::own_icons != 0 {
		let error = file_browser_load_icons(cx) as u32;
		if error != 0 {
			return error;
		}
	}
	let b = browser(cx, window);
	b.flags = flags;
	b.field_rect = layout.field;
	b.list_rect = layout.list;
	let (field, ok, cancel, list) = (b.field.id, b.ok_button.id, b.cancel_button.id, b.list.id);
	let [fx, fy, fw, fh] = place(&layout.field);
	TextField::create(cx, field, fx, fy, fw as i32, fh, parent, 0);
	TextField::set_limit(cx, field, 0x104);
	dispatch::open(cx, field, 0);
	let button = |cx: &mut UiCx<'_>, button: WindowId, id: i32, rect: &UiRect| {
		let [x, y, w, h] = place(rect);
		Button::create_button(
			cx, button, None, id, x as i32, y as i32, w as i32, h as i32, parent, 0,
		) as u32
	};
	let images = |cx: &mut UiCx<'_>, button: WindowId, first: usize| {
		let images = cx.ui.popup_button_images[first / 3];
		cx.ui.windows.part_mut::<Button>(button).images = images;
	};
	let error = button(cx, ok, FileBrowser::ok, &layout.ok);
	if error != 0 {
		return error;
	}
	images(cx, ok, 0);
	let error = button(cx, cancel, FileBrowser::cancel, &layout.cancel);
	images(cx, cancel, 3);
	if error != 0 {
		return error;
	}
	ListBox::clear(cx, list);
	let list_rect = browser(cx, window).list_rect;
	let e = list_part_set_bounds_rect(cx, list, Some(&list_rect), 0);
	if e != 0 {
		return e;
	}
	// The rows' text starts one and a half file icons in.
	let icon = cx.es.sprites[cx.ui.file_browser_file_icon].width;
	cx.ui.windows.part_mut::<ListBoxBase>(list).text_indent = icon * 3 / 2;
	cx.ui.windows.part_mut::<ListBox>(list).row_draw = Some(ListRowDraw::file_browser_row_icon);
	// The original makes a hidden LISTBOX window here, which it only keeps
	// (list_window) and destroys on closing; it fails only where that window
	// cannot be made.
	0
}

/// (0x006290d0) The icons read from jackal.pcx, 16 by 16 pixels each, from
/// its first row at x 1, 18 and 35; blank icons where the file cannot be
/// read. The first error, or 0.
pub fn file_browser_load_icons(cx: &mut UiCx<'_>) -> i32 {
	// The scratch surface jackal.pcx is read into.
	let mut surface = Surface::new(cx);
	let error = surface.read_pcx(cx, str_jackal_pcx.get(), None, 10, 0xec, 0);
	let mut result = 0;
	if error != 0 {
		for icon in Icon::all {
			let sprite = icon.sprite(cx);
			let mut s = std::mem::take(&mut cx.es.sprites[sprite]);
			result = s.create_screen(cx.es, 16, 16);
			cx.es.sprites[sprite] = s;
			if result != 0 {
				break;
			}
		}
	} else {
		let mut x = 1;
		for icon in Icon::all {
			let sprite = icon.sprite(cx);
			let mut s = std::mem::take(&mut cx.es.sprites[sprite]);
			result = s.from_surface(cx.es, Some(&surface), x, 1, 16, 16, 1, 1);
			cx.es.sprites[sprite] = s;
			if result != 0 {
				break;
			}
			x += 17;
		}
	}
	surface.destruct(cx);
	result as i32
}

// The icons' static constructors, the exit destructors they register and
// those destructors, which release each icon once.

pub fn file_browser_folder_icon_initialize(cx: &mut UiCx<'_>) -> u32 {
	file_browser_folder_icon_construct(cx);
	file_browser_folder_icon_register(cx)
}

pub fn file_browser_folder_icon_construct(cx: &mut UiCx<'_>) -> SpriteRef {
	construct_icon(cx, Icon::Folder)
}

pub fn file_browser_folder_icon_register(cx: &mut UiCx<'_>) -> u32 {
	at_exit(cx, ExitDestroyer::file_browser_folder_icon_destroy)
}

pub fn file_browser_folder_icon_destroy(cx: &mut UiCx<'_>) -> u32 {
	destroy_icon(cx, Icon::Folder)
}

pub fn file_browser_file_icon_initialize(cx: &mut UiCx<'_>) -> u32 {
	file_browser_file_icon_construct(cx);
	file_browser_file_icon_register(cx)
}

pub fn file_browser_file_icon_construct(cx: &mut UiCx<'_>) -> SpriteRef {
	construct_icon(cx, Icon::File)
}

pub fn file_browser_file_icon_register(cx: &mut UiCx<'_>) -> u32 {
	at_exit(cx, ExitDestroyer::file_browser_file_icon_destroy)
}

pub fn file_browser_file_icon_destroy(cx: &mut UiCx<'_>) -> u32 {
	destroy_icon(cx, Icon::File)
}

pub fn file_browser_up_icon_initialize(cx: &mut UiCx<'_>) -> u32 {
	file_browser_up_icon_construct(cx);
	file_browser_up_icon_register(cx)
}

pub fn file_browser_up_icon_construct(cx: &mut UiCx<'_>) -> SpriteRef {
	construct_icon(cx, Icon::Up)
}

pub fn file_browser_up_icon_register(cx: &mut UiCx<'_>) -> u32 {
	at_exit(cx, ExitDestroyer::file_browser_up_icon_destroy)
}

pub fn file_browser_up_icon_destroy(cx: &mut UiCx<'_>) -> u32 {
	destroy_icon(cx, Icon::Up)
}

/// row_icon(form, kind, _, x, y, height) (0x0062ac90): the list box's row
/// callback, while a list box draws a row: the icon of a folder (0), a file
/// (1) or the folder above (2) into the form's surface, a quarter of the
/// folder icon's width into the row and centred in the row's height by its
/// own, after jgl's slot 0x9c.
pub fn file_browser_row_icon(
	cx: &mut UiCx<'_>,
	form: Option<WindowId>,
	kind: i32,
	row: i32,
	x: i32,
	y: i32,
	height: i32,
) {
	if cx.ui.list_box_drawing.is_none() {
		return;
	}
	if cx.es.jgl.is_some() {
		Graphsy::set_sprite_scale(&mut cx.es.jgl_state, 1, 1, 1);
	}
	let icon = match kind as u32 {
		0 => Icon::Folder,
		1 => Icon::File,
		2 => Icon::Up,
		_ => return,
	};
	let sprite = icon.sprite(cx);
	let left = cx.es.sprites[cx.ui.file_browser_folder_icon].width / 4 + x;
	let top = (height - cx.es.sprites[sprite].height) / 2 + y;
	cx.engine(|calls, ui| {
		calls.with_sprite(sprite, |calls, s| {
			let dest = form.map(|form| &ui.windows.part::<Form>(form).surface);
			s.draw(calls, dest, left as u32, top as u32, None);
		});
	});
}

/// (0x004a00f0) The game's file window's row callback: the browser's while
/// the window is open.
pub fn file_window_row_icon(
	cx: &mut UiCx<'_>,
	form: Option<WindowId>,
	kind: i32,
	row: i32,
	x: i32,
	y: i32,
	height: i32,
) {
	if cx.ui.list_box_drawing.is_some() && cx.ui.file_window_open.is_some() {
		file_browser_row_icon(cx, form, kind, row, x, y, height);
	}
}

#[cfg(test)]
mod tests;
