//! The edit field's small methods and the text field group's accessors:
//! the field's limit, its line under an offset, its redraws and its
//! caret's blink; the group's fields' texts, limits and defaults; and the
//! field's construction, destruction, making, focus and Tab.

use civ3_engine::regions::WindowId;
use civ3_engine::timer::{EngineTimer, TimerCallback, Word};

use crate::controls::button_input::set_class;
use crate::controls::text_field::surface_set_markup;
use crate::dispatch;
use crate::edit_group::EditGroupState;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::window::event_sink::{TimerAt, reset_timer};
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;
use crate::text_field::EditBox;

/// The system's I-beam cursor.
const IBEAM: i32 = 0x7f01;
/// Its caret's blink: every 500 ms, at a resolution of 5.
const BLINK_INTERVAL: u32 = 500;
const BLINK_RESOLUTION: u32 = 5;
/// The window's style for a field in a parent of flag 0x1000, and for the
/// others.
const PARENT_FLAG: u32 = 0x1000;
const STYLE_IN_FLAGGED: u32 = 0x2020;
const PLAIN_STYLE: u32 = 0x102020;
/// Its making's error without a parent.
const NO_PARENT: u32 = 3;

impl EditBox {
	/// The field's limit set to `limit` characters: a new buffer of the
	/// limit and a byte, where the old one's first min(old limit, limit) +
	/// 1 bytes are copied (cutting a longer text without its NUL) before it
	/// is freed. The original's result is the limit where it does not
	/// change, else what no caller reads.
	pub fn set_text_limit(cx: &mut UiCx<'_>, id: WindowId, limit: u32) -> Word {
		let edit = cx.ui.windows.part_mut::<EditBox>(id);
		let old_limit = edit.length;
		if limit == old_limit {
			return Word::Integer(limit);
		}
		let old = edit.text.take();
		edit.length = limit;
		let mut buffer = vec![0u8; limit as usize + 1];
		let Some(old) = old else {
			edit.text = Some(buffer);
			return Word::Window(id);
		};
		let kept = if (old_limit as i32) < (edit.length as i32) {
			old_limit
		} else {
			edit.length
		} as usize;
		buffer[..kept + 1].copy_from_slice(&old[..kept + 1]);
		edit.text = Some(buffer);
		Word::Integer(0)
	}

	/// The index, from the first line shown, of the line of `lines` (the
	/// starts of `count` of them, offsets into the text, ascending) that
	/// the text's `offset` is in, less one: the first start past it,
	/// counted from 0.
	pub fn line_at(cx: &UiCx<'_>, id: WindowId, offset: i32, lines: &[usize], count: i32) -> i32 {
		let f = cx.ui.windows.part::<EditBox>(id);
		let mut k = 0;
		while k < count && lines[k as usize] as i64 <= i64::from(offset) {
			k += 1;
		}
		let position = cx.ui.windows.part::<ScrollBar>(f.scroll_bar.id).position;
		k - position - 1
	}
}

/// Its caret's timer: the blink turned over and the field redrawn.
pub fn caret_callback(cx: &mut UiCx<'_>, field: Word) -> u32 {
	let Word::Window(id) = field else {
		unreachable!("a field's blink is given its field")
	};
	let edit = cx.ui.windows.part_mut::<EditBox>(id);
	edit.blink = i32::from(edit.blink == 0);
	dispatch::redraw(cx, id)
}

impl EditGroupState {
	/// The text of the group's field `index`, or none.
	pub fn text(cx: &UiCx<'_>, id: WindowId, index: u32) -> Option<Vec<u8>> {
		let field = EditGroupState::of(&cx.ui.windows, id).fields[index as usize]?;
		cx.ui
			.windows
			.part::<EditBox>(field)
			.text
			.as_ref()
			.map(|_| cx.ui.windows.part::<EditBox>(field).text_bytes().to_vec())
	}

	/// The limit of every field of the group.
	pub fn set_text_limits(cx: &mut UiCx<'_>, id: WindowId, limit: u32) -> u32 {
		let state = EditGroupState::of_mut(&mut cx.ui.windows, id);
		for k in 0..EditGroupState::COUNT as usize {
			state.limits[k] = limit;
		}
		limit
	}

	/// The default text of the group's field `index`: a copy of `text`, or (`text`
	/// none) the old one emptied. 0; the original's 4 where the copy's
	/// block is not had never happens.
	pub fn set_default(cx: &mut UiCx<'_>, id: WindowId, text: Option<&[u8]>, index: u32) {
		let slot = &mut EditGroupState::of_mut(&mut cx.ui.windows, id).default_text[index as usize];
		let Some(text) = text else {
			if let Some(default_text) = slot {
				default_text.clear();
			}
			return;
		};
		*slot = Some(civ3_base::text::cstr::view(text).to_vec());
	}
}

/// Its colours, frame and padding from the interface's defaults, and the
/// rest of its state cleared, as its constructor and destructor leave
/// them.
fn defaults(cx: &mut UiCx<'_>, id: WindowId) {
	let style = cx.ui.ui_colors_a.clone();
	let colors = cx.ui.ui_colors_b.clone();
	let edit = cx.ui.windows.part_mut::<EditBox>(id);
	edit.frame_light = colors.frame_light;
	edit.frame_dark = colors.frame_dark;
	edit.frame_width = style.frame_width;
	edit.padding = style.padding;
	edit.background = style.background;
	edit.selected_text = style.selected_text;
	edit.selected_background = style.selected_background;
	edit.modifiers = 0;
	edit.selection = 0;
	edit.caret = 0;
	edit.blink = 0;
	edit.first_shown = 0;
	edit.flags = 0;
	edit.changed = 0;
}

fn blink_timer(
	cx: &mut UiCx<'_>,
	id: WindowId,
	f: impl FnOnce(
		&mut EngineTimer,
		Option<civ3_jgl::graphsy::JglSystemRef>,
		&mut crate::state::EngineCalls<'_>,
	),
) {
	cx.engine(|calls, ui| {
		let graphics = civ3_engine::pcx::BufferOwner::es(calls).jgl;
		f(
			&mut ui.windows.part_mut::<EditBox>(id).blink_timer,
			graphics,
			calls,
		);
	});
}

impl EditBox {
	/// The constructor (0x00623700): the form's, its scroll bar's and its
	/// caret timer's, then its vtables, no text and the defaults.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		let bar = cx.ui.windows.part::<EditBox>(id).scroll_bar.id;
		ScrollBar::construct(cx, bar);
		cx.ui.windows.part_mut::<EditBox>(id).blink_timer = EngineTimer::new();
		set_class(
			cx,
			id,
			civ3_base::vtable!(EDIT_BOX_VTABLE),
			civ3_base::vtable!(EDIT_BOX_SURFACE_VTABLE),
		);
		let edit = cx.ui.windows.part_mut::<EditBox>(id);
		edit.text = None;
		edit.length = 0;
		defaults(cx, id);
	}

	/// Its text freed and its state the constructor's again (0x006237f0),
	/// its timer reset and the form reset.
	pub fn close(cx: &mut UiCx<'_>, id: WindowId) {
		let edit = cx.ui.windows.part_mut::<EditBox>(id);
		edit.text = None;
		edit.length = 0;
		defaults(cx, id);
		reset_timer(cx, TimerAt::Window(id, EditBox::BLINK_TIMER_AT));
		GraphicWindow::close(cx, id);
	}

	/// Its making (0x006238b0) at (x, y) of `width` by `height` in
	/// `parent`, `tab_out` its flag of that name: 3 without a parent, else
	/// the window's making's error or 0. An odd width above 1 is made one
	/// less. It starts with a limit of 10, its surface's markup off, its
	/// text style the defaults', the I-beam, its caret at its text's end and
	/// its blink's timer.
	pub fn init(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: u32,
		y: u32,
		width: i32,
		height: u32,
		parent: Option<WindowId>,
		tab_out: u32,
	) -> u32 {
		EditBox::close(cx, id);
		let Some(parent_id) = parent else {
			return NO_PARENT;
		};
		EditBox::set_text_limit(cx, id, 10);
		let window_style = if cx.ui.windows.window(parent_id).flags & PARENT_FLAG != 0 {
			STYLE_IN_FLAGGED
		} else {
			PLAIN_STYLE
		};
		let mut width = width;
		if width > 1 && width & 1 != 0 {
			width -= 1;
		}
		let error = GraphicWindow::init(
			cx,
			id,
			x as i32,
			y as i32,
			width,
			height as i32,
			None,
			window_style,
			parent,
			None,
			None,
		);
		if error != 0 {
			return error;
		}
		surface_set_markup(cx, SurfaceAt::Form(id), 0);
		let (styles, colors) = (cx.ui.ui_colors_a.clone(), cx.ui.ui_colors_b.clone());
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.set_text_color(
				colors.text as u32,
				styles.text_shadow as u32,
				styles.shadow_dx as u32,
				styles.shadow_dy as u32,
			);
		Window::set_cursor(cx, id, IBEAM);
		let edit = cx.ui.windows.part_mut::<EditBox>(id);
		edit.selection = 0;
		edit.caret = edit.text_len() as i32;
		dispatch::redraw(cx, id);
		reset_timer(cx, TimerAt::Window(id, EditBox::BLINK_TIMER_AT));
		cx.ui
			.windows
			.part_mut::<EditBox>(id)
			.blink_timer
			.configure_callback_fields(
				Some(TimerCallback::EditBoxBlink),
				Word::Window(id),
				BLINK_INTERVAL,
				BLINK_RESOLUTION,
			);
		dispatch::redraw(cx, id);
		let edit = cx.ui.windows.part_mut::<EditBox>(id);
		if tab_out != 0 {
			edit.flags |= EditBox::TAB_OUT;
		} else {
			edit.flags &= !EditBox::TAB_OUT;
		}
		0
	}

	/// `void on_dialog_focus(uint32_t)`, slot 0xf0 (0x00625890), as it takes or
	/// loses the focus: its caret's blink started, or stopped and hidden;
	/// redrawn.
	pub fn on_dialog_focus(cx: &mut UiCx<'_>, id: WindowId, has_focus: u32) {
		if has_focus != 0 {
			let tick = TimerAt::Window(id, EditBox::BLINK_TIMER_AT).tick_object(cx);
			cx.ui
				.windows
				.part_mut::<EditBox>(id)
				.blink_timer
				.start_periodic(tick);
		} else {
			blink_timer(cx, id, |timer, graphics, calls| {
				timer.stop(graphics, calls);
			});
			cx.ui.windows.part_mut::<EditBox>(id).blink = 0;
		}
		dispatch::redraw(cx, id);
	}

	/// Whether it has the focus (0x00625f30).
	pub fn focused(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		Window::is_focused(cx, id) != 0
	}

	/// Its Tab (slot 0x12c, 0x00625ed0): the focus to the next control of
	/// its parent, but for a field that goes on in its parent's parent from
	/// the parent's last control, whose parent's list starts again at its
	/// first and which moves the focus from the parent; nothing without a
	/// parent.
	pub fn focus_next(cx: &mut UiCx<'_>, id: WindowId) {
		let Some(parent) = cx.ui.windows.window(id).parent else {
			return;
		};
		let mut from = id;
		if cx.ui.windows.part::<EditBox>(id).flags & EditBox::TAB_OUT != 0 {
			let controls = &mut cx.ui.windows.window_mut(parent).controls;
			if controls.index == controls.count - 1 {
				if controls.count - 1 >= 0 {
					controls.index = 0;
					controls.cursor = controls.first;
				}
				from = parent;
			}
		}
		Window::pass_dialog_focus(cx, from);
	}

	/// The destructor (0x00483df0): its clear, then its timer's, its scroll
	/// bar's and its form's destructors.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(EDIT_BOX_VTABLE),
			civ3_base::vtable!(EDIT_BOX_SURFACE_VTABLE),
		);
		EditBox::close(cx, id);
		// Its timer's destructor: a reset.
		reset_timer(cx, TimerAt::Window(id, EditBox::BLINK_TIMER_AT));
		let bar = cx.ui.windows.part::<EditBox>(id).scroll_bar.id;
		ScrollBar::destruct(cx, bar);
		GraphicWindow::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0 (0x00483f00): the
	/// destructor, and the storage freed where `free`.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		EditBox::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)` (0x00483f20): its surface's slot 3,
	/// which reaches the field's.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		EditBox::delete_instance(cx, id, free);
	}
}
