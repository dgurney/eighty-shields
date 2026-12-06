//! The game's file window: its constructor and window, its vtable's slots
//! (shown, closed, the browser's click and OK, a key, the list's choice,
//! the scroll bar, the paint, the list box's two slots), its destructor and
//! deleting destructors, and the browser's destructor and deleting
//! destructor (its vtable's slot 0).
//!
//! The scratch surfaces of the window's making and showing are made and
//! ended where the original's frame has them.

use civ3_base::literals::source::str_none;
use civ3_engine::debug_trace::debug_trace;
use civ3_engine::pcx::{Surface, SurfaceClass};
use civ3_engine::regions::{UiRect, WindowId};

use crate::controls::Button;
use crate::controls::list_box::list_set_normal_text_style;
use crate::controls::scroll_bar::scroll_bar_defaults_large;
use crate::controls::ui_styles::font_get;
use crate::controls::window::{window_close, window_open};
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::frame_draw::SurfaceSpriteFrame;
use crate::engine::window::window_helpers::surface_bounds;
use crate::file_browser::{FileBrowser, FileBrowserSettings};
use crate::file_window::FileWindow;
use crate::list_box::{ListBox, ListBoxBase, ListRowDraw};
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;
use crate::text_field::TextField;

civ3_base::string!(str_file_window_icons = b"art\\file.pcx");

/// The window's browser's windows: its list box, its text field, its OK
/// and its Cancel.
fn parts(cx: &UiCx<'_>, id: WindowId) -> (WindowId, WindowId, WindowId, WindowId) {
	let b = &cx.ui.windows.part::<FileWindow>(id).browser;
	(b.list.id, b.field.id, b.ok_button.id, b.cancel_button.id)
}

fn scroll_bar(cx: &UiCx<'_>, id: WindowId) -> WindowId {
	cx.ui.windows.part::<FileWindow>(id).scroll_bar.id
}

/// The window's identity: its class's vtables.
fn set_vtables(cx: &mut UiCx<'_>, id: WindowId) {
	cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(file_window_vtable);
	cx.ui.windows.part_mut::<Form>(id).surface.surface_vtable = SurfaceClass {
		vtable: civ3_base::vtable!(file_window_surface_vtable),
		owner_window: Some(id),
	};
}

impl FileWindow {
	/// Its constructor (0x004a0110, 0x004a0180), its members': its form, its
	/// browser and its scroll bar.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		set_vtables(cx, id);
		FileBrowser::construct(cx, id);
		let bar = scroll_bar(cx, id);
		ScrollBar::construct(cx, bar);
	}

	/// The window over the main screen, centred, framed with the popups'
	/// frame; the browser opened in it with its layout (the list box's, the
	/// text field's, OK's and Cancel's rectangles, OK's and Cancel's widths
	/// by their sprites' trimmed widths) and the icons of Art\file.pcx; then
	/// its list's and text field's looks and its buttons shown. The frame
	/// is drawn in the rectangle the surface's JGL surface gives, and
	/// skipped without one (where the original uses an unset stack
	/// rectangle).
	pub fn create(cx: &mut UiCx<'_>, id: WindowId) {
		let mut surface = Surface::new(cx);
		scroll_bar_defaults_large(cx);
		cx.ui.windows.part_mut::<FileWindow>(id).title.data_mut()[0] = 0;
		let (width, height) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		let main_screen = cx.ui.main_screen.id;
		Form::create(
			cx,
			id,
			(width - 0x13c) / 2,
			(height as u32).wrapping_sub(0x25a) as i32,
			0x156,
			0x192,
			Some(str_none.get()),
			0,
			Some(main_screen),
			None,
			None,
		);
		Window::center(cx, id);
		let frame = cx.ui.popup_frame;
		if let Some(rect) = surface_bounds(cx, SurfaceAt::Form(id)) {
			Surface::draw_sprite_frame(cx, SurfaceAt::Form(id), Some(&rect), Some(frame));
		}
		let ok = cx.es.sprites[cx.ui.ok_button_sprites[0]].trimmed_width as u32;
		let cancel = cx.es.sprites[cx.ui.close_button_sprites[0]].trimmed_width as u32;
		let area = |left: i32, top: i32, right: i32, bottom: i32| UiRect {
			left,
			top,
			right,
			bottom,
		};
		let layout = FileBrowserSettings {
			flags: 0x80020,
			list: area(0xe, 0x2a, 0x13f, 0x14a),
			field: area(0x11, 0x14c, 0x13d, 0x160),
			ok: area(0x110, 0x16a, (ok + 0x110) as i32, 0x184),
			cancel: area(
				(ok + 0x116) as i32,
				0x16a,
				(ok + cancel + 0x116) as i32,
				0x184,
			),
		};
		FileBrowser::open(cx, id, 0, Some(id), Some(&layout), 2);
		let (list, field, ok_button, cancel_button) = parts(cx, id);
		let list_frame = surface_bounds(cx, SurfaceAt::Form(list));
		Surface::draw_sprite_frame(cx, SurfaceAt::Form(list), list_frame.as_ref(), Some(frame));
		let file = civ3_game::scenario::Scenario::resolve(
			&mut cx.rules(),
			str_file_window_icons.get(),
			true,
		)
		.to_vec();
		surface.read_pcx(cx, &file, None, 0, 0x100, 2);
		let icons = [
			(cx.ui.file_browser_up_icon, 1),
			(cx.ui.file_browser_folder_icon, 0x11),
			(cx.ui.file_browser_file_icon, 0x21),
		];
		for (sprite, x) in icons {
			let mut s = std::mem::take(&mut cx.es.sprites[sprite]);
			s.from_surface(cx.es, Some(&surface), x, 1, 0x10, 0xe, 1, 1);
			cx.es.sprites[sprite] = s;
		}
		let folder = cx.es.sprites[cx.ui.file_browser_folder_icon].width;
		cx.ui.windows.part_mut::<ListBoxBase>(list).text_indent = folder * 3 / 2;
		// The palette values use RGB555 as reported by this JGL surface.
		list_set_normal_text_style(cx, list, 0x80000000_u32 as i32, -1, 1, 1);
		let b = cx.ui.windows.part_mut::<ListBox>(list);
		b.unknown_18 = 0x80007c00_u32 as i32;
		b.part.unknown_4c = 0x18;
		b.part.column_count = 1;
		b.part.unknown_b8 = 0;
		b.row_draw = Some(ListRowDraw::file_window_row_icon);
		b.unknown_40 = 2;
		b.row_color = 0xffffffff;
		b.unknown_20 = 0;
		b.part.flags &= !4;
		cx.ui.windows.part_mut::<TextField>(field).background = 0x80007fdb_u32 as i32;
		cx.ui
			.windows
			.part_mut::<Form>(field)
			.surface
			.set_style0(0x80000000, 0xffffffff, 2, 2);
		TextField::set_limit(cx, field, 0x40);
		let f = cx.ui.windows.part_mut::<TextField>(field);
		f.frame_light = 0x800056b2_u32 as i32;
		f.frame_dark = 0x800056b2_u32 as i32;
		f.selected_text = 0x80000000_u32 as i32;
		f.selected_background = 0x80005b36_u32 as i32;
		dispatch::set_focus(cx, field, 1);
		let font = cx.ui.fonts[24];
		cx.ui
			.windows
			.part_mut::<Form>(field)
			.surface
			.set_font(cx.es, font, None, None, None);
		dispatch::close(cx, ok_button);
		dispatch::close(cx, cancel_button);
		surface.destruct(cx);
	}

	/// Shown (its vtable's slot 4, where it is not shown already): opened,
	/// its buttons, scroll bar and list box's window shown and redrawn (slot
	/// 0x124) with the field, the browser traced, the list box's own scroll
	/// bars redrawn, and the window the open file window. A scratch surface
	/// is made and ended in the frame, as the original does.
	pub fn show(cx: &mut UiCx<'_>, id: WindowId, unused: u32) {
		let mut surface = Surface::new(cx);
		if Window::shown(cx, id) == 0 {
			window_open(cx, id, 2);
			let (list, field, ok, cancel) = parts(cx, id);
			dispatch::open(cx, ok, 0);
			dispatch::open(cx, cancel, 0);
			let bar = scroll_bar(cx, id);
			dispatch::open(cx, bar, 0);
			dispatch::refresh(cx, list);
			dispatch::refresh(cx, field);
			debug_trace();
			let w = cx.ui.windows.window(list);
			for bar in [w.scroll_v, w.scroll_h] {
				if let Some(bar) = bar {
					dispatch::refresh(cx, bar);
				}
			}
			cx.ui.file_window_open = Some(id);
		}
		surface.destruct(cx);
	}

	/// Closed (slot 8) where it shows: no open file window.
	pub fn hide(cx: &mut UiCx<'_>, id: WindowId) {
		if Window::shown(cx, id) == 0 {
			return;
		}
		cx.ui.file_window_open = None;
		window_close(cx, id);
	}

	/// A key (slot 0x8c): Page Up, Page Down, Up and Down to the list box's
	/// window, the rest to the text field.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, arg: u32, key: u32) {
		let (list, field, _, _) = parts(cx, id);
		if key == 0x21 || key == 0x22 || key == 0x26 || key == 0x28 {
			Window::raw_key_down(cx, list, key);
		} else {
			Window::dispatch_key_down(cx, field, arg, key);
		}
	}

	/// The list's chosen row (its selection) put in the text field, and the
	/// field redrawn twice. The field's setter cuts the text it is given to
	/// its length: here the row's own name, as the original's.
	pub fn chosen(cx: &mut UiCx<'_>, id: WindowId, unused: u32) {
		let (list, field, _, _) = parts(cx, id);
		let part = cx.ui.windows.part_mut::<ListBoxBase>(list);
		let selected = part.selected;
		part.rows.seek(cx.es, selected);
		let item = match part.rows.list.first {
			Some(_) => part.rows.list.current(&cx.es.name_nodes),
			None => None,
		};
		let mut name = item.and_then(|item| cx.es.name_items[item].name.take());
		TextField::set_text(cx, field, name.as_mut());
		if let Some(item) = item {
			cx.es.name_items[item].name = name;
		}
		let f = cx.ui.windows.part_mut::<TextField>(field);
		f.selection = 0;
		f.caret = f.text_len() as i32;
		dispatch::refresh(cx, field);
		dispatch::refresh(cx, field);
	}

	/// Its scroll bar made (slot 0x20), after the JGL's rectangle of its
	/// surface is asked (into the frame, which nothing reads).
	pub fn make_scroll_bar(cx: &mut UiCx<'_>, id: WindowId) -> Option<WindowId> {
		scroll_bar_defaults_large(cx);
		surface_bounds(cx, SurfaceAt::Form(id));
		let bar = scroll_bar(cx, id);
		ScrollBar::create(cx, bar, 0x147, 0x15, 0x14, 0xd8, Some(id), -1, 1);
		dispatch::close(cx, bar);
		Some(bar)
	}

	/// The paint (slot 0x58): its title in a font of 24 in its caption's
	/// box.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		let font = font_get(cx, 0x18, 0);
		cx.ui
			.windows
			.part_mut::<Form>(id)
			.surface
			.set_font(cx.es, font, None, None, None);
		let title = cx.ui.windows.part::<FileWindow>(id).title.view().to_vec();
		Surface::draw_text_in(
			cx,
			SurfaceAt::Form(id),
			&title,
			0,
			4,
			0x156,
			0x16,
			title.len() as i32,
		);
	}

	/// Its destructor (0x004a0c60 and the inlined ones of the Save and Load
	/// dialogs' ends): its form reset (0x004a0640, a jmp to
	/// Form::reset_form), then its members' destructors and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_vtables(cx, id);
		Form::reset_form(cx, id);
		let bar = scroll_bar(cx, id);
		ScrollBar::destruct(cx, bar);
		FileBrowser::destruct(cx, id);
		Form::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		FileWindow::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// The browser's click (`this` the browser).
	pub fn clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		FileBrowser::clicked(cx, id, button);
	}

	/// The browser's OK.
	pub fn ok(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		FileBrowser::ok_pressed(cx, id, flags);
	}

	/// The list box's window's slot 0xe4.
	pub fn list_slot_e4(cx: &mut UiCx<'_>, id: WindowId, how: i32, value: i32) -> u32 {
		let (list, _, _, _) = parts(cx, id);
		dispatch::scroll_tracked(cx, list, how, value)
	}

	/// The list box's window's slot 0xe8.
	pub fn list_slot_e8(cx: &mut UiCx<'_>, id: WindowId, how: i32, value: i32) -> u32 {
		let (list, _, _, _) = parts(cx, id);
		dispatch::scroll_moved(cx, list, how, value)
	}

	/// `void delete_owned(uint32_t)`: the surface part's deleting
	/// destructor, `this` moved back to the window.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		FileWindow::delete_instance(cx, id, flags);
	}
}

impl FileBrowser {
	/// Its destructor: its close, then its members' destructors: its
	/// list's, its field's, its buttons' and its sprite's.
	pub fn destruct(cx: &mut UiCx<'_>, window: WindowId) {
		cx.ui.windows.part_mut::<FileWindow>(window).browser.vtable =
			civ3_base::vtable!(file_browser_vtable);
		FileBrowser::close(cx, window);
		let (list, field, ok, cancel) = parts(cx, window);
		ListBox::destruct(cx, list);
		TextField::destruct(cx, field);
		Button::destruct(cx, cancel);
		Button::destruct(cx, ok);
		let mut sprite =
			std::mem::take(&mut cx.ui.windows.part_mut::<FileWindow>(window).browser.sprite);
		sprite.destruct(cx.es);
		cx.ui.windows.part_mut::<FileWindow>(window).browser.sprite = sprite;
	}

	/// Its vtable's slot 0, the scalar deleting destructor: its destructor;
	/// its storage is the file window's, which frees it.
	pub fn delete_with(cx: &mut UiCx<'_>, window: WindowId, flags: u32) {
		FileBrowser::destruct(cx, window);
	}
}
