//! The game's file window: its constructor and window, its vtable's slots
//! (shown, closed, the browser's click and OK, a key, the list's choice,
//! the scroll bar, the paint, the list box's two slots), its destructor and
//! deleting destructors, and the browser's destructor and deleting
//! destructor (its vtable's slot 0).
//!
//! The scratch surfaces of the window's making and showing are made and
//! ended where the original's frame has them.

use civ3_base::literals::source::STR_NONE;
use civ3_engine::pcx::{Buffer, BufferClass};
use civ3_engine::regions::{UiRect, WindowId};

use crate::controls::FlatButton;
use crate::controls::list_box::list_set_normal_text_style;
use crate::controls::scroll_bar::scroll_bar_defaults_large;
use crate::controls::ui_styles::font_get;
use crate::controls::window::{window_hide, window_show};
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::frame_draw::SurfaceSpriteFrame;
use crate::engine::window::window_helpers::surface_bounds;
use crate::file_browser::{FileWindow, FileWindowSettings};
use crate::file_window::AlphaSave;
use crate::list_box::{ListBox, ListBoxBase, ListRowDraw};
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;
use crate::text_field::EditBox;

const STR_FILE_WINDOW_ICONS: &[u8] = b"art\\file.pcx";

/// The window's browser's windows: its list box, its text field, its OK
/// and its Cancel.
fn parts(cx: &UiCx<'_>, id: WindowId) -> (WindowId, WindowId, WindowId, WindowId) {
	let b = &cx.ui.windows.part::<AlphaSave>(id).browser;
	(b.list.id, b.field.id, b.ok_button.id, b.cancel_button.id)
}

fn scroll_bar(cx: &UiCx<'_>, id: WindowId) -> WindowId {
	cx.ui.windows.part::<AlphaSave>(id).scroll_bar.id
}

/// The window's identity: its class's vtables.
fn set_vtables(cx: &mut UiCx<'_>, id: WindowId) {
	cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(ALPHA_SAVE_VTABLE);
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(id)
		.surface
		.buffer_vtable = BufferClass {
		vtable: civ3_base::vtable!(ALPHA_SAVE_SURFACE_VTABLE),
		owner_window: Some(id),
	};
}

impl AlphaSave {
	/// Its constructor (0x004a0110, 0x004a0180), its members': its form, its
	/// browser and its scroll bar.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		set_vtables(cx, id);
		FileWindow::construct(cx, id);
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
		let mut surface = Buffer::new(cx);
		scroll_bar_defaults_large(cx);
		cx.ui.windows.part_mut::<AlphaSave>(id).title.data_mut()[0] = 0;
		let (width, height) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		let main_screen = cx.ui.console.id;
		GraphicWindow::init(
			cx,
			id,
			(width - 0x13c) / 2,
			(height as u32).wrapping_sub(0x25a) as i32,
			0x156,
			0x192,
			Some(STR_NONE),
			0,
			Some(main_screen),
			None,
			None,
		);
		Window::center(cx, id);
		let frame = cx.ui.popup_frame;
		if let Some(rect) = surface_bounds(cx, SurfaceAt::Form(id)) {
			Buffer::draw_sprite_frame(cx, SurfaceAt::Form(id), Some(&rect), Some(frame));
		}
		let ok = cx.es.sprites[cx.ui.ok_button_sprites[0]].trimmed_width as u32;
		let cancel = cx.es.sprites[cx.ui.close_button_sprites[0]].trimmed_width as u32;
		let area = |left: i32, top: i32, right: i32, bottom: i32| UiRect {
			left,
			top,
			right,
			bottom,
		};
		let layout = FileWindowSettings {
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
		FileWindow::open(cx, id, Some(id), Some(&layout), 2);
		let (list, field, ok_button, cancel_button) = parts(cx, id);
		let list_frame = surface_bounds(cx, SurfaceAt::Form(list));
		Buffer::draw_sprite_frame(cx, SurfaceAt::Form(list), list_frame.as_ref(), Some(frame));
		let file =
			civ3_game::scenario::Scenario::resolve(&mut cx.rules(), STR_FILE_WINDOW_ICONS, true)
				.to_vec();
		surface.load_pcx(cx, &file, None, 0, 0x100, 2);
		let icons = [
			(cx.ui.file_browser_up_icon, 1),
			(cx.ui.file_browser_folder_icon, 0x11),
			(cx.ui.file_browser_file_icon, 0x21),
		];
		for (sprite, x) in icons {
			let mut s = std::mem::take(&mut cx.es.sprites[sprite]);
			s.extract(cx.es, Some(&surface), x, 1, 0x10, 0xe, 1, 1);
			cx.es.sprites[sprite] = s;
		}
		let folder = cx.es.sprites[cx.ui.file_browser_folder_icon].width;
		cx.ui.windows.part_mut::<ListBoxBase>(list).text_indent = folder * 3 / 2;
		// The palette values use RGB555 as reported by this JGL surface.
		list_set_normal_text_style(cx, list, 0x80000000_u32 as i32, -1, 1, 1);
		let list_box = cx.ui.windows.part_mut::<ListBox>(list);
		list_box.selected_text = 0x80007c00_u32 as i32;
		list_box.part.fixed_row_height = 0x18;
		list_box.part.column_count = 1;
		list_box.part.frame_width = 0;
		list_box.row_draw = Some(ListRowDraw::AlphaSaveRowIcon);
		list_box.selected_frame_width = 2;
		list_box.row_color = 0xffffffff;
		list_box.selected_tint_percent = 0;
		list_box.part.flags &= !4;
		cx.ui.windows.part_mut::<EditBox>(field).background = 0x80007fdb_u32 as i32;
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(field)
			.surface
			.set_text_color(0x80000000, 0xffffffff, 2, 2);
		EditBox::set_text_limit(cx, field, 0x40);
		let edit = cx.ui.windows.part_mut::<EditBox>(field);
		edit.frame_light = 0x800056b2_u32 as i32;
		edit.frame_dark = 0x800056b2_u32 as i32;
		edit.selected_text = 0x80000000_u32 as i32;
		edit.selected_background = 0x80005b36_u32 as i32;
		dispatch::on_dialog_focus(cx, field, 1);
		let font = cx.ui.fonts[24];
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(field)
			.surface
			.set_font(cx.es, font, None, None, None);
		dispatch::hide(cx, ok_button);
		dispatch::hide(cx, cancel_button);
		surface.destruct(cx);
	}

	/// Shown (its vtable's slot 4, where it is not shown already): opened,
	/// its buttons, scroll bar and list box's window shown and redrawn (slot
	/// 0x124) with the field, the browser traced, the list box's own scroll
	/// bars redrawn, and the window the open file window. A scratch surface
	/// is made and ended in the frame, as the original does.
	pub fn show_file_list(cx: &mut UiCx<'_>, id: WindowId) {
		let mut surface = Buffer::new(cx);
		if Window::shown(cx, id) == 0 {
			window_show(cx, id, 2);
			let (list, field, ok, cancel) = parts(cx, id);
			dispatch::show(cx, ok, 0);
			dispatch::show(cx, cancel, 0);
			let bar = scroll_bar(cx, id);
			dispatch::show(cx, bar, 0);
			dispatch::redraw(cx, list);
			dispatch::redraw(cx, field);
			let window = cx.ui.windows.window(list);
			for bar in [window.scroll_v, window.scroll_h] {
				if let Some(bar) = bar {
					dispatch::redraw(cx, bar);
				}
			}
			cx.ui.file_window_open = Some(id);
		}
		surface.destruct(cx);
	}

	/// Closed (slot 8) where it shows: no open file window.
	pub fn hide_file_list(cx: &mut UiCx<'_>, id: WindowId) {
		if Window::shown(cx, id) == 0 {
			return;
		}
		cx.ui.file_window_open = None;
		window_hide(cx, id);
	}

	/// A key (slot 0x8c): Page Up, Page Down, Up and Down to the list box's
	/// window, the rest to the text field.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, arg: u32, key: u32) {
		let (list, field, _, _) = parts(cx, id);
		if key == 0x21 || key == 0x22 || key == 0x26 || key == 0x28 {
			Window::key_down_event(cx, list, key);
		} else {
			Window::key_click_event(cx, field, arg, key);
		}
	}

	/// The list's chosen row (its selection) put in the text field, and the
	/// field redrawn twice. The field's setter cuts the text it is given to
	/// its length: here the row's own name, as the original's.
	pub fn chosen(cx: &mut UiCx<'_>, id: WindowId) {
		let (list, field, _, _) = parts(cx, id);
		let part = cx.ui.windows.part_mut::<ListBoxBase>(list);
		let selected = part.selected;
		part.rows.seek(cx.es, selected);
		let item = match part.rows.list.first {
			Some(_) => part.rows.list.current(&cx.es.name_nodes),
			None => None,
		};
		let mut name = item.and_then(|item| cx.es.name_items[item].name.take());
		EditBox::set_text(cx, field, name.as_mut());
		if let Some(item) = item {
			cx.es.name_items[item].name = name;
		}
		let edit = cx.ui.windows.part_mut::<EditBox>(field);
		edit.selection = 0;
		edit.caret = edit.text_len() as i32;
		dispatch::redraw(cx, field);
		dispatch::redraw(cx, field);
	}

	/// Its scroll bar made (slot 0x20), after the JGL's rectangle of its
	/// surface is asked (into the frame, which nothing reads).
	pub fn on_listbox_scroll_create(cx: &mut UiCx<'_>, id: WindowId) -> Option<WindowId> {
		scroll_bar_defaults_large(cx);
		surface_bounds(cx, SurfaceAt::Form(id));
		let bar = scroll_bar(cx, id);
		ScrollBar::create(cx, bar, 0x147, 0x15, 0x14, 0xd8, Some(id), -1, 1);
		dispatch::hide(cx, bar);
		Some(bar)
	}

	/// The paint (slot 0x58): its title in a font of 24 in its caption's
	/// box.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let font = font_get(cx, 0x18, 0);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.set_font(cx.es, font, None, None, None);
		let title = cx.ui.windows.part::<AlphaSave>(id).title.view().to_vec();
		Buffer::draw_text_in(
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
	/// GraphicWindow::close), then its members' destructors and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_vtables(cx, id);
		GraphicWindow::close(cx, id);
		let bar = scroll_bar(cx, id);
		ScrollBar::destruct(cx, bar);
		FileWindow::destruct(cx, id);
		GraphicWindow::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		AlphaSave::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// The browser's click (`this` the browser).
	pub fn clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		FileWindow::clicked(cx, id, button);
	}

	/// The browser's OK.
	pub fn ok(cx: &mut UiCx<'_>, id: WindowId) {
		FileWindow::ok_pressed(cx, id);
	}

	/// The list box's window's slot 0xe4.
	pub fn list_scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, how: i32, value: i32) -> u32 {
		let (list, _, _, _) = parts(cx, id);
		dispatch::on_scrolled(cx, list, how, value)
	}

	/// The list box's window's slot 0xe8.
	pub fn list_scroll_moved(cx: &mut UiCx<'_>, id: WindowId, how: i32, value: i32) -> u32 {
		let (list, _, _, _) = parts(cx, id);
		dispatch::on_scrolling(cx, list, how, value)
	}

	/// `void delete_owned(uint32_t)`: the surface part's deleting
	/// destructor, `this` moved back to the window.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		AlphaSave::delete_instance(cx, id, free);
	}
}

impl FileWindow {
	/// Its destructor: its close, then its members' destructors: its
	/// list's, its field's, its buttons' and its sprite's.
	pub fn destruct(cx: &mut UiCx<'_>, window: WindowId) {
		cx.ui.windows.part_mut::<AlphaSave>(window).browser.vtable =
			civ3_base::vtable!(FILE_WINDOW_VTABLE);
		FileWindow::close(cx, window);
		let (list, field, ok, cancel) = parts(cx, window);
		ListBox::destruct(cx, list);
		EditBox::destruct(cx, field);
		FlatButton::destruct(cx, cancel);
		FlatButton::destruct(cx, ok);
		let mut sprite =
			std::mem::take(&mut cx.ui.windows.part_mut::<AlphaSave>(window).browser.sprite);
		sprite.destruct(cx.es);
		cx.ui.windows.part_mut::<AlphaSave>(window).browser.sprite = sprite;
	}

	/// Its vtable's slot 0, the scalar deleting destructor: its destructor;
	/// its storage is the file window's, which frees it.
	pub fn delete_with(cx: &mut UiCx<'_>, window: WindowId) {
		FileWindow::destruct(cx, window);
	}
}
