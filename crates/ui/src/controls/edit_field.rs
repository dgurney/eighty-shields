//! The edit field's small methods and the text field group's accessors:
//! the field's limit, its line under an offset, its redraws and its
//! caret's blink; the group's fields' texts, limits and labels; and the
//! field's construction, destruction, making, focus and Tab.

use civ3_engine::regions::WindowId;
use civ3_engine::timer::{EngineTimer, TimerCallback, Word};

use crate::controls::button_input::set_class;
use crate::controls::text_field::surface_set_markup;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::window::event_sink::{TimerAt, reset_timer};
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;
use crate::text_field::TextField;
use crate::text_field_group::TextFieldGroupState;

/// The system's I-beam cursor.
const ibeam: i32 = 0x7f01;
/// Its caret's blink: every 500 ms, at a resolution of 5.
const blink_interval: u32 = 500;
const blink_resolution: u32 = 5;
/// The window's style for a field in a parent of flag 0x1000, and for the
/// others.
const parent_flag: u32 = 0x1000;
const style_in_flagged: u32 = 0x2020;
const plain_style: u32 = 0x102020;
/// Its making's error without a parent.
const no_parent: u32 = 3;

impl TextField {
	/// The field's limit set to `limit` characters: a new buffer of the
	/// limit and a byte, where the old one's first min(old limit, limit) +
	/// 1 bytes are copied (cutting a longer text without its NUL) before it
	/// is freed. The original's result is the limit where it does not
	/// change, else what no caller reads.
	pub fn set_limit(cx: &mut UiCx<'_>, id: WindowId, limit: u32) -> Word {
		let f = cx.ui.windows.part_mut::<TextField>(id);
		let old_limit = f.length;
		if limit == old_limit {
			return Word::Integer(limit);
		}
		let old = f.text.take();
		f.length = limit;
		let mut buffer = vec![0u8; limit as usize + 1];
		let Some(old) = old else {
			f.text = Some(buffer);
			return Word::Window(id);
		};
		let kept = if (old_limit as i32) < (f.length as i32) {
			old_limit
		} else {
			f.length
		} as usize;
		buffer[..kept + 1].copy_from_slice(&old[..kept + 1]);
		f.text = Some(buffer);
		Word::Integer(0)
	}

	/// The index, from the first line shown, of the line of `lines` (the
	/// starts of `count` of them, offsets into the text, ascending) that
	/// the text's `offset` is in, less one: the first start past it,
	/// counted from 0.
	pub fn line_at(cx: &UiCx<'_>, id: WindowId, offset: i32, lines: &[usize], count: i32) -> i32 {
		let f = cx.ui.windows.part::<TextField>(id);
		let mut k = 0;
		while k < count && lines[k as usize] as i64 <= offset as i64 {
			k += 1;
		}
		let position = cx.ui.windows.part::<ScrollBar>(f.scroll_bar.id).position;
		k - position - 1
	}

	/// The field redrawn, for its vtable's slot that takes two arguments.
	pub fn redraw_2(cx: &mut UiCx<'_>, id: WindowId, unused_arg_0: u32, unused_arg_1: u32) -> u32 {
		dispatch::refresh(cx, id)
	}
}

/// Its caret's timer: the blink turned over and the field redrawn.
pub fn text_field_blink(cx: &mut UiCx<'_>, field: Word) -> u32 {
	let Word::Window(id) = field else {
		unreachable!("a field's blink is given its field")
	};
	let f = cx.ui.windows.part_mut::<TextField>(id);
	f.blink = i32::from(f.blink == 0);
	dispatch::refresh(cx, id)
}

impl TextFieldGroupState {
	/// The text of the group's field `index`, or none.
	pub fn field_text(cx: &UiCx<'_>, id: WindowId, index: u32) -> Option<Vec<u8>> {
		let field = TextFieldGroupState::of(&cx.ui.windows, id).fields[index as usize]?;
		cx.ui
			.windows
			.part::<TextField>(field)
			.text
			.as_ref()
			.map(|_| cx.ui.windows.part::<TextField>(field).text_bytes().to_vec())
	}

	/// The limit of every field of the group.
	pub fn set_limits(cx: &mut UiCx<'_>, id: WindowId, limit: u32) -> u32 {
		let state = TextFieldGroupState::of_mut(&mut cx.ui.windows, id);
		for k in 0..TextFieldGroupState::count as usize {
			state.limits[k] = limit;
		}
		limit
	}

	/// The label of the group's field `index`: a copy of `text`, or (`text`
	/// none) the old one emptied. 0; the original's 4 where the copy's
	/// block is not had never happens.
	pub fn set_label(cx: &mut UiCx<'_>, id: WindowId, text: Option<&[u8]>, index: u32) -> u32 {
		let slot = &mut TextFieldGroupState::of_mut(&mut cx.ui.windows, id).labels[index as usize];
		let Some(text) = text else {
			if let Some(label) = slot {
				label.clear();
			}
			return 0;
		};
		*slot = Some(civ3_base::text::cstr::view(text).to_vec());
		0
	}
}

/// Its colours, frame and padding from the interface's defaults, and the
/// rest of its state cleared, as its constructor and destructor leave
/// them.
fn defaults(cx: &mut UiCx<'_>, id: WindowId) {
	let style = cx.ui.ui_colors_a.clone();
	let colors = cx.ui.ui_colors_b.clone();
	let f = cx.ui.windows.part_mut::<TextField>(id);
	f.frame_light = colors.frame_light;
	f.frame_dark = colors.frame_dark;
	f.frame_width = style.frame_width;
	f.padding = style.padding;
	f.background = style.background;
	f.selected_text = style.selected_text;
	f.selected_background = style.selected_background;
	f.modifiers = 0;
	f.selection = 0;
	f.caret = 0;
	f.blink = 0;
	f.first_shown = 0;
	f.flags = 0;
	f.changed = 0;
}

fn blink_timer(
	cx: &mut UiCx<'_>,
	id: WindowId,
	f: impl FnOnce(
		&mut EngineTimer,
		Option<civ3_jgl::graphsy::GraphsyRef>,
		&mut crate::state::EngineCalls<'_>,
	),
) {
	cx.engine(|calls, ui| {
		let graphics = civ3_engine::pcx::SurfaceOwner::es(calls).jgl;
		f(
			&mut ui.windows.part_mut::<TextField>(id).blink_timer,
			graphics,
			calls,
		);
	});
}

impl TextField {
	/// The constructor (0x00623700): the form's, its scroll bar's and its
	/// caret timer's, then its vtables, no text and the defaults.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		let bar = cx.ui.windows.part::<TextField>(id).scroll_bar.id;
		ScrollBar::construct(cx, bar);
		cx.ui.windows.part_mut::<TextField>(id).blink_timer = EngineTimer::new();
		set_class(
			cx,
			id,
			civ3_base::vtable!(edit_field_vtable),
			civ3_base::vtable!(edit_field_surface_vtable),
		);
		let f = cx.ui.windows.part_mut::<TextField>(id);
		f.text = None;
		f.length = 0;
		defaults(cx, id);
	}

	/// Its text freed and its state the constructor's again (0x006237f0),
	/// its timer reset and the form reset.
	pub fn clear_field(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		let f = cx.ui.windows.part_mut::<TextField>(id);
		f.text = None;
		f.length = 0;
		defaults(cx, id);
		reset_timer(cx, TimerAt::Window(id, TextField::blink_timer_at));
		Form::reset_form(cx, id)
	}

	/// Its making (0x006238b0) at (x, y) of `width` by `height` in
	/// `parent`, `tab_out` its flag of that name: 3 without a parent, else
	/// the window's making's error or 0. An odd width above 1 is made one
	/// less. It starts with a limit of 10, its surface's markup off, its
	/// text style the defaults', the I-beam, its caret at its text's end and
	/// its blink's timer.
	pub fn create(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: u32,
		y: u32,
		width: i32,
		height: u32,
		parent: Option<WindowId>,
		tab_out: u32,
	) -> u32 {
		TextField::clear_field(cx, id);
		let Some(parent_id) = parent else {
			return no_parent;
		};
		TextField::set_limit(cx, id, 10);
		let window_style = if cx.ui.windows.window(parent_id).flags & parent_flag != 0 {
			style_in_flagged
		} else {
			plain_style
		};
		let mut width = width;
		if width > 1 && width & 1 != 0 {
			width -= 1;
		}
		let error = Form::create(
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
		cx.ui.windows.part_mut::<Form>(id).surface.set_style0(
			colors.text as u32,
			styles.text_shadow as u32,
			styles.shadow_dx as u32,
			styles.shadow_dy as u32,
		);
		Window::set_cursor(cx, id, ibeam);
		let f = cx.ui.windows.part_mut::<TextField>(id);
		f.selection = 0;
		f.caret = f.text_len() as i32;
		dispatch::refresh(cx, id);
		reset_timer(cx, TimerAt::Window(id, TextField::blink_timer_at));
		cx.ui
			.windows
			.part_mut::<TextField>(id)
			.blink_timer
			.configure_callback_fields(
				Some(TimerCallback::text_field_blink),
				Word::Window(id),
				blink_interval,
				blink_resolution,
			);
		dispatch::refresh(cx, id);
		let f = cx.ui.windows.part_mut::<TextField>(id);
		if tab_out != 0 {
			f.flags |= TextField::tab_out;
		} else {
			f.flags &= !TextField::tab_out;
		}
		0
	}

	/// `void set_focus(uint32_t)`, slot 0xf0 (0x00625890), as it takes or
	/// loses the focus: its caret's blink started, or stopped and hidden;
	/// redrawn.
	pub fn set_focus(cx: &mut UiCx<'_>, id: WindowId, has_focus: u32) {
		if has_focus != 0 {
			let tick = TimerAt::Window(id, TextField::blink_timer_at).tick_object(cx);
			cx.ui
				.windows
				.part_mut::<TextField>(id)
				.blink_timer
				.start_periodic(tick);
		} else {
			blink_timer(cx, id, |timer, graphics, calls| {
				timer.stop(graphics, calls);
			});
			cx.ui.windows.part_mut::<TextField>(id).blink = 0;
		}
		dispatch::refresh(cx, id);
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
	pub fn focus_next(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		let Some(parent) = cx.ui.windows.window(id).parent else {
			return 0;
		};
		let mut from = id;
		if cx.ui.windows.part::<TextField>(id).flags & TextField::tab_out != 0 {
			let controls = &mut cx.ui.windows.window_mut(parent).controls;
			if controls.index == controls.count - 1 {
				if controls.count - 1 >= 0 {
					controls.index = 0;
					controls.cursor = controls.first;
				}
				from = parent;
			}
		}
		Window::advance_focus(cx, from);
		0
	}

	/// The destructor (0x00483df0): its clear, then its timer's, its scroll
	/// bar's and its form's destructors.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(edit_field_vtable),
			civ3_base::vtable!(edit_field_surface_vtable),
		);
		TextField::clear_field(cx, id);
		// Its timer's destructor: a reset.
		reset_timer(cx, TimerAt::Window(id, TextField::blink_timer_at));
		let bar = cx.ui.windows.part::<TextField>(id).scroll_bar.id;
		ScrollBar::destruct(cx, bar);
		Form::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0 (0x00483f00): the
	/// destructor, and the storage freed for flag 1.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		TextField::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)` (0x00483f20): its surface's slot 3,
	/// which reaches the field's.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		TextField::delete_instance(cx, id, flags);
	}
}
