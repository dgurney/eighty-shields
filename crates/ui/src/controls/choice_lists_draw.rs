//! What the radio list and the check box share: their measure, a row's
//! place and drawing (its picture, its text with a right-aligned part
//! after '|'), and the radio list's paint and input.

use civ3_base::literals::Text;
use civ3_base::x86::checked_div;
use civ3_engine::audio::SoundProxy;
use civ3_engine::feedback::{feedback_on, feedback_play};
use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_jgl::graphsy::Graphsy;

use crate::check_box::CheckBoxState;
use crate::controls::button_input::draw_sprite;
use crate::controls::list_box::list_box_id_at;
use crate::controls::list_box::list_box_selected_id;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::window_helpers::{surface_height, surface_width};
use crate::list_box::ListBoxBase;
use crate::radio_list::{RadioListChoice, RadioListState};
use crate::state::UiCx;

/// The control whose rows are drawn: a radio list's or a check box's
/// state, in the window that holds it (its form and its list part).
#[derive(Clone, Copy)]
enum Choices {
	Radio(WindowId),
	Check(WindowId),
}

impl Choices {
	fn id(self) -> WindowId {
		match self {
			Choices::Radio(id) | Choices::Check(id) => id,
		}
	}
	fn surface(self) -> SurfaceAt {
		SurfaceAt::Form(self.id())
	}
	fn parent(self, cx: &UiCx<'_>) -> Option<WindowId> {
		cx.ui.windows.window(self.id()).parent
	}
	fn part<'a>(self, cx: &'a UiCx<'_>) -> &'a ListBoxBase {
		cx.ui.windows.part::<ListBoxBase>(self.id())
	}
	fn part_mut<'a>(self, cx: &'a mut UiCx<'_>) -> &'a mut ListBoxBase {
		cx.ui.windows.part_mut::<ListBoxBase>(self.id())
	}
	fn images(self, cx: &UiCx<'_>) -> [Option<SpriteRef>; 3] {
		match self {
			Choices::Radio(id) => RadioListState::of(&cx.ui.windows, id).images,
			Choices::Check(id) => CheckBoxState::of(&cx.ui.windows, id).images,
		}
	}
}

/// The rows' cursor at row `at` (from the end for a negative one): false
/// where there is no such row.
fn seek(cx: &mut UiCx<'_>, l: Choices, at: i32) -> bool {
	let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(l.id()).rows;
	rows.seek(cx.es, at) != 0
}

/// The rows' cursor on to the next row.
fn advance(cx: &mut UiCx<'_>, l: Choices) {
	let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(l.id()).rows;
	rows.list.advance(&cx.es.name_nodes);
}

/// The cursor's row's item, where the rows have one.
fn cursor_item(
	cx: &UiCx<'_>,
	l: Choices,
) -> Option<civ3_base::Handle<civ3_engine::ui::name_list::NameItem>> {
	let rows = &l.part(cx).rows;
	rows.list.first?;
	rows.list.current(&cx.es.name_nodes)
}

/// The cursor's row's lines, which the radio list's measure keeps in its
/// item (`unknown_8`): 0 without rows.
fn cursor_lines(cx: &UiCx<'_>, l: Choices) -> i32 {
	match cursor_item(cx, l) {
		Some(item) => cx.es.name_items[item].unknown_8 as i32,
		None => 0,
	}
}

fn line_height(cx: &mut UiCx<'_>, l: Choices) -> i32 {
	<Surface as SurfaceTextAlignment>::line_height(cx, l.surface()) as i32
}

/// The cursor's row's height: the rows', or its lines' where taller.
fn row_height(cx: &mut UiCx<'_>, l: Choices) -> i32 {
	let row = l.part(cx).row_height;
	let lines = cursor_lines(cx, l);
	if row > line_height(cx, l) * lines {
		return row;
	}
	line_height(cx, l) * cursor_lines(cx, l)
}

/// The surface's three text styles and fonts from the list part's.
fn set_styles(cx: &mut UiCx<'_>, l: Choices) {
	let part = l.part(cx);
	let (colors, shadows, dx, dy, fonts) = (
		part.text_colors,
		part.shadow_colors,
		part.shadow_dx,
		part.shadow_dy,
		part.fonts,
	);
	let surface = &mut cx.ui.windows.part_mut::<Form>(l.id()).surface;
	surface.set_style0(
		colors[0] as u32,
		shadows[0] as u32,
		dx[0] as u32,
		dy[0] as u32,
	);
	surface.set_style_braces(
		colors[1] as u32,
		shadows[1] as u32,
		dx[1] as u32,
		dy[1] as u32,
	);
	surface.set_style_brackets(
		colors[2] as u32,
		shadows[2] as u32,
		dx[2] as u32,
		dy[2] as u32,
	);
	surface.set_font(cx.es, fonts[0], fonts[1], fonts[2], None);
}

/// The most of the three pictures' widths (or heights).
fn most_of_images(cx: &UiCx<'_>, l: Choices, height: bool) -> i32 {
	let of = |k: usize| {
		let sprite = &cx.es.sprites[l.images(cx)[k].expect("the control's picture")];
		if height { sprite.height } else { sprite.width }
	};
	let (a, b, k) = (of(0), of(1), of(2));
	let ab = if a > b { a } else { b };
	if k > ab { k } else { ab }
}

fn has_images(cx: &UiCx<'_>, l: Choices) -> bool {
	l.images(cx).iter().all(Option::is_some)
}

/// The text's indent (the widest picture, where unset) and the rows'
/// height (the tallest picture, or the part's own).
fn measure_images(cx: &mut UiCx<'_>, l: Choices) {
	if l.part(cx).text_indent == 0 && has_images(cx, l) {
		let indent = most_of_images(cx, l, false);
		l.part_mut(cx).text_indent = indent;
	}
	let row_height = if l.part(cx).unknown_4c == -1 {
		if has_images(cx, l) {
			most_of_images(cx, l, true)
		} else {
			0
		}
	} else {
		l.part(cx).unknown_4c
	};
	l.part_mut(cx).row_height = row_height;
}

/// The widest row's text, `each` given each row's width.
fn widest_row(cx: &mut UiCx<'_>, l: Choices, mut each: impl FnMut(&mut UiCx<'_>, i32)) -> i32 {
	let mut widest = 0;
	let count = l.part(cx).rows.list.count;
	for _ in 0..count {
		advance(cx, l);
		let text = if l.part(cx).rows.list.cursor.is_some() {
			cursor_item(cx, l).and_then(|item| cx.es.name_items[item].name.clone())
		} else {
			None
		};
		let width =
			<Surface as SurfaceTextMarkup>::text_width(cx, l.surface(), text.as_deref()) as i32;
		if width > widest {
			widest = width;
		}
		each(cx, width);
	}
	widest
}

/// The part's columns and rows from the widest row: its window's size,
/// kept where its look fixes it.
fn measure_size(cx: &mut UiCx<'_>, l: Choices, widest: i32) -> u32 {
	const function: &str = "measure_size";
	let p = l.part_mut(cx);
	p.column_width = p.gap + p.text_indent + widest;
	let row = p.row_height;
	let baseline = <Surface as SurfaceTextAlignment>::baseline_height(cx, l.surface()) as i32;
	let row_height = if row > baseline {
		row
	} else {
		<Surface as SurfaceTextAlignment>::baseline_height(cx, l.surface()) as i32
	};
	let p = l.part_mut(cx);
	p.row_height = row_height;
	let margins = p.margin + p.margin;
	if p.flags & ListBoxBase::fixed_width != 0 && p.width != 0 {
		p.window_width = p.width;
		p.column_width = checked_div(p.width - margins, p.column_count, function) - p.gap;
	} else {
		let natural = p.column_width * p.column_count + margins;
		let asked = margins + p.width;
		p.window_width = if asked > natural { asked } else { natural };
		p.column_width = checked_div(p.window_width - margins, p.column_count, function) - p.gap;
		p.window_width -= p.gap;
	}
	p.columns = p.column_count;
	if p.flags & ListBoxBase::fixed_height != 0 && p.height != 0 {
		p.window_height = p.height;
		p.column_rows = checked_div(p.height, p.row_height, function);
		return 0;
	}
	p.window_height = (p.row_height + p.gap) * p.column_rows;
	0
}

/// A row's place in the control: its corner and its height.
#[derive(Clone, Copy, Default)]
struct RowPlace {
	x: i32,
	y: i32,
	height: i32,
}

/// Row `row`'s place, the rows' cursor on it: false where there is no
/// such row. The rows before it of more than one line push it down, those
/// of the columns before it among them, as the original's.
fn place_row(cx: &mut UiCx<'_>, l: Choices, row: i32, at: &mut RowPlace) -> bool {
	let mut below = 0;
	seek(cx, l, -1);
	let mut k = row;
	while k > 0 {
		advance(cx, l);
		k -= 1;
		if l.part(cx).rows.list.cursor.is_none() || cursor_lines(cx, l) <= 1 {
			continue;
		}
		below += row_height(cx, l) - l.part(cx).row_height;
	}
	let p = l.part(cx);
	let (column_rows, gap) = (p.column_rows, p.gap);
	let column = row / column_rows;
	at.x = (p.column_width + gap) * column + p.margin;
	at.y = below + (row - column * column_rows) * (p.row_height + gap) + (gap >> 1);
	if row > p.rows.list.count - 1 {
		return false;
	}
	if !seek(cx, l, row) {
		return false;
	}
	at.height = row_height(cx, l);
	true
}

/// The row's rectangle, offered to the parent to draw (`how`: 2 chosen, 1
/// hovered, 0 neither); where it declines, its background copied from the
/// parent's surface under it: whether it declined.
fn parent_declines(
	cx: &mut UiCx<'_>,
	l: Choices,
	row: i32,
	at: RowPlace,
	how: u32,
	rect: &mut UiRect,
) -> bool {
	let p = l.part(cx);
	rect.left = at.x;
	rect.top = at.y;
	rect.right = p.column_width + at.x;
	rect.bottom = at.height + at.y;
	let (px, py, column_width) = (p.x, p.y, p.column_width);
	let parent = l.parent(cx).expect("a drawn control is in its parent");
	let row_id = list_box_id_at(cx, l.id(), row);
	if dispatch::draw_control_row(cx, parent, Some(l.id()), row_id, how, rect) != 0 {
		return false;
	}
	cx.with_surfaces(SurfaceAt::Form(parent), l.surface(), |calls, from, onto| {
		from.copy_area(
			civ3_engine::pcx::SurfaceOwner::es(calls),
			Some(onto),
			(px + at.x) as u32,
			(py + at.y) as u32,
			at.x as u32,
			at.y as u32,
			column_width as u32,
			at.height as u32,
		);
	});
	true
}

/// The row's picture, centred in its height.
fn draw_picture(cx: &mut UiCx<'_>, l: Choices, sprite: SpriteRef, at: RowPlace, rect: &UiRect) {
	let height = cx.es.sprites[sprite].height;
	let middle = (rect.bottom - height - rect.top) >> 1;
	draw_sprite(cx, sprite, l.surface(), at.x, at.y + middle);
}

fn set_style0(cx: &mut UiCx<'_>, l: Choices, color: i32) {
	let surface = &mut cx.ui.windows.part_mut::<Form>(l.id()).surface;
	surface.set_style0(color as u32, -1i32 as u32, 2, 2);
}

/// The cursor's row's text: left in the rectangle (wrapped where it has
/// more than one line), and its part after '|' right-aligned.
fn draw_text(cx: &mut UiCx<'_>, l: Choices, rect: &mut UiRect) {
	let item = cursor_item(cx, l);
	let name = item.and_then(|item| cx.es.name_items[item].name.clone());
	let one_line = item.is_some_and(|item| cx.es.name_items[item].unknown_8 == 1);
	let original = name.as_deref().map(civ3_base::text::cstr::view);
	let bar = original.and_then(|text| text.iter().position(|&b| b == b'|'));
	let text = original.map(|text| &text[..bar.unwrap_or(text.len())]);
	let surface = l.surface();
	if one_line {
		if let Some(text) = text {
			<Surface as SurfaceTextAlignment>::draw_text_left_in_rect(
				cx,
				surface,
				text,
				rect,
				text.len() as i32,
			);
		}
	} else {
		<Surface as SurfaceTextFlow>::draw_wrapped_text(cx, surface, text, rect, None, None);
	}
	let (Some(bar), Some(original)) = (bar, original) else {
		return;
	};
	let after = &original[bar + 1..];
	<Surface as SurfaceTextAlignment>::draw_text_right_in_rect(
		cx,
		surface,
		after,
		rect,
		after.len() as i32,
	);
}

/// Whether a row is under `y`, the rows' cursor left on it.
fn radio_row_at(cx: &mut UiCx<'_>, l: Choices, y: i32) -> bool {
	let mut first = true;
	seek(cx, l, -1);
	let mut left = y;
	while left > 0 {
		let rows = &l.part(cx).rows.list;
		if !first && rows.index == rows.count - 1 {
			return false;
		}
		first = false;
		advance(cx, l);
		let lines = if l.part(cx).rows.list.cursor.is_some() {
			cursor_lines(cx, l)
		} else {
			0
		};
		let mut height = line_height(cx, l) * lines;
		let p = l.part(cx);
		let least = p.gap + p.row_height;
		if least > height {
			height = least;
		}
		left -= height;
	}
	true
}

/// The row under `x` in the cursor's row's line: its column's rows before
/// it.
fn radio_row_under(cx: &UiCx<'_>, l: Choices, x: i32) -> i32 {
	let p = l.part(cx);
	x / (p.column_width + p.gap) * p.column_rows + p.rows.list.index
}

/// The parent's slot 0xd4 called with -1, where the list's look asks.
fn radio_tell_parent(cx: &mut UiCx<'_>, l: Choices) {
	if l.part(cx).flags & ListBoxBase::tells_parent == 0 {
		return;
	}
	if let Some(parent) = l.parent(cx) {
		dispatch::invoke_button(cx, parent, -1);
	}
}

/// The radio list's callback of its chosen row, which nothing sets.
fn radio_on_row(cx: &mut UiCx<'_>, l: Choices) {
	if let Some(callback) = RadioListState::of(&cx.ui.windows, l.id()).on_row {
		match callback {}
	}
}

fn play(cx: &mut UiCx<'_>, sound: Option<Text>) {
	if feedback_on(cx.es) != 0 {
		feedback_play(sound.map_or(&[][..], |sound| sound.get()));
	}
}

fn dispatch_to_parent(cx: &mut UiCx<'_>, l: Choices) {
	cx.ui.ui_defaults.handling = l.parent(cx);
}

fn set_sprite_scale(cx: &mut UiCx<'_>) {
	if cx.es.jgl.is_some() {
		Graphsy::set_sprite_scale(&mut cx.es.jgl_state, 1, 1, 1);
	}
}

impl RadioListState {
	/// (0x0061c9b0) Its rows measured: their pictures, their columns (as
	/// many as its most rows a column takes asks), each row's lines in its
	/// column's width, then its size: 7 without rows.
	pub fn measure(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		const function: &str = "radio_list_measure";
		let l = Choices::Radio(id);
		let count = l.part(cx).rows.list.count;
		if count == 0 {
			return 7;
		}
		measure_images(cx, l);
		let p = l.part_mut(cx);
		p.column_rows = if count < p.most_column_rows {
			count
		} else {
			p.most_column_rows
		};
		if p.column_rows < count {
			p.column_count = checked_div(count, p.column_rows, function) + 1;
			p.column_rows = checked_div(count, p.column_count, function);
			if p.column_count * p.column_rows < count {
				p.column_rows += 1;
			}
		}
		let mut width = 100000;
		if p.flags & ListBoxBase::fixed_width != 0 && p.width != 0 {
			width = checked_div(p.width, p.column_count, function) - 2 * p.margin - p.text_indent;
		}
		let widest = widest_row(cx, l, |cx, w| {
			let item = cursor_item(cx, l).expect("a row measured has its item");
			cx.es.name_items[item].unknown_8 = (checked_div(w, width, function) + 1) as u32;
		});
		measure_size(cx, l, widest)
	}

	/// (0x0061ccf0) Row `row` drawn, chosen or not: in the list part's
	/// styles, its picture (of the chosen row, the row under the pointer or
	/// another) where its parent leaves it, its text, and the chosen row's
	/// dotted frame in the focus colour.
	pub fn draw_radio_row(cx: &mut UiCx<'_>, id: WindowId, row: i32, chosen: u32) {
		let l = Choices::Radio(id);
		if l.parent(cx).is_none() {
			return;
		}
		set_sprite_scale(cx);
		set_styles(cx, l);
		let mut at = RowPlace::default();
		if !place_row(cx, l, row, &mut at) {
			return;
		}
		let mut rect = UiRect::default();
		let hovered = l.part(cx).hovered_row == row;
		let how = if chosen != 0 {
			2
		} else if hovered {
			1
		} else {
			0
		};
		let state = RadioListState::of(&cx.ui.windows, id);
		let (images, chosen_color, hover_color) =
			(state.images, state.chosen_color, state.hover_color);
		if parent_declines(cx, l, row, at, how, &mut rect)
			&& let (Some(first), Some(second)) = (images[0], images[1])
		{
			if chosen != 0 {
				draw_picture(cx, l, second, at, &rect);
				set_style0(cx, l, chosen_color);
			} else if l.part(cx).hovered_row != row {
				draw_picture(cx, l, first, at, &rect);
			} else {
				let third = images[2].expect("the radio list's picture of the row under the mouse");
				draw_picture(cx, l, third, at, &rect);
				set_style0(cx, l, hover_color);
			}
		}
		rect.left += l.part(cx).text_indent;
		draw_text(cx, l, &mut rect);
		let focus = l.part(cx).focus_color;
		if focus != -1 && chosen != 0 {
			rect.left -= 2;
			let surface = &mut cx.ui.windows.part_mut::<Form>(id).surface;
			surface.draw_dotted_frame_rect(cx.es, Some(&rect), focus as u32);
		}
	}
}

impl CheckBoxState {
	/// (0x0061e390) Its rows measured: in the list part's styles, their
	/// pictures, one column of all of them, then its size: 7 without rows.
	pub fn measure(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		let l = Choices::Check(id);
		if l.part(cx).rows.list.count == 0 {
			return 7;
		}
		set_styles(cx, l);
		measure_images(cx, l);
		let count = l.part(cx).rows.list.count;
		l.part_mut(cx).column_rows = count;
		let widest = widest_row(cx, l, |_, _| {});
		measure_size(cx, l, widest)
	}

	/// (0x0061e6e0) Row `row` drawn, checked or not: its picture (hovered,
	/// checked or not) where its parent leaves it, then its text below the
	/// font's descent.
	pub fn draw_row(cx: &mut UiCx<'_>, id: WindowId, row: i32, checked: u32, unused: u32) -> u32 {
		let l = Choices::Check(id);
		if l.parent(cx).is_none() {
			return 0;
		}
		set_sprite_scale(cx);
		let mut at = RowPlace::default();
		if !place_row(cx, l, row, &mut at) {
			return 0;
		}
		let mut rect = UiRect::default();
		let hovered = l.part(cx).hovered_row == row;
		let how = if checked != 0 {
			2
		} else if hovered {
			1
		} else {
			0
		};
		let images = CheckBoxState::of(&cx.ui.windows, id).images;
		if parent_declines(cx, l, row, at, how, &mut rect)
			&& let [Some(unchecked), Some(hover), Some(marked)] = images
		{
			let sprite = if l.part(cx).hovered_row == row {
				hover
			} else if checked != 0 {
				marked
			} else {
				unchecked
			};
			draw_picture(cx, l, sprite, at, &rect);
		}
		let font = cx.ui.windows.part::<Form>(id).surface.fonts[0].expect("the check box's font");
		rect.top += cx.es.fonts[font].descent;
		rect.left += l.part(cx).text_indent;
		draw_text(cx, l, &mut rect);
		0
	}
}

/// (0x0061d890) The radio list's paint: its parent's background under it
/// (unless the parent draws its own), then each row, the chosen one
/// chosen, and the list shown.
pub fn radio_list_paint(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	let l = Choices::Radio(id);
	dispatch_to_parent(cx, l);
	let Some(parent) = l.parent(cx) else {
		return 0;
	};
	if dispatch::draw_control_background(cx, parent, Some(id)) == 0 {
		let height = surface_height(cx, l.surface());
		let width = surface_width(cx, l.surface());
		let p = l.part(cx);
		let (x, y) = (p.x as u32, p.y as u32);
		cx.with_surfaces(SurfaceAt::Form(parent), l.surface(), |calls, from, onto| {
			from.copy_area(
				civ3_engine::pcx::SurfaceOwner::es(calls),
				Some(onto),
				x,
				y,
				0,
				0,
				width,
				height,
			);
		});
	}
	let mut row = 0;
	while row < l.part(cx).rows.list.count {
		let chosen = u32::from(l.part(cx).selected == row);
		RadioListState::draw_radio_row(cx, id, row, chosen);
		row += 1;
	}
	Form::blit(cx, id)
}

/// (0x0061d440) A press: on the chosen row its choice told (its callback
/// with its id, and its parent where its look asks); on another row that
/// row chosen, drawn so, the hover forgotten and the list shown.
pub fn radio_list_mouse_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
	let l = Choices::Radio(id);
	dispatch_to_parent(cx, l);
	if !radio_row_at(cx, l, y) {
		return 0;
	}
	let row = radio_row_under(cx, l, x);
	let selected = l.part(cx).selected;
	if selected == row {
		if let Some(callback) = RadioListState::of(&cx.ui.windows, id).on_choice {
			let chosen = list_box_selected_id(cx, id);
			match callback {
				RadioListChoice::popup_answer_choice => {
					crate::popup::popup_setters::popup_answer_choice(cx, chosen);
				}
				RadioListChoice::era_splash_answer => {
					crate::screens::era_splash::era_splash_answer(cx, chosen);
				}
			}
		}
		radio_tell_parent(cx, l);
		return 0;
	}
	RadioListState::draw_radio_row(cx, id, selected, 0);
	l.part_mut(cx).selected = row;
	radio_on_row(cx, l);
	RadioListState::draw_radio_row(cx, id, row, 1);
	let p = l.part_mut(cx);
	p.hovered_row = -1;
	p.unknown_f8 = -1;
	Form::blit(cx, id);
	radio_tell_parent(cx, l);
	0
}

/// (0x0061d660) A key: the arrows (and the keypad's) move the chosen row,
/// Left a column on and Right a column back as the original's, the hover
/// forgotten and the rows drawn again; 1 for those, 0 for the others.
pub fn radio_list_key_down(cx: &mut UiCx<'_>, id: WindowId, key: u32) -> u32 {
	let l = Choices::Radio(id);
	dispatch_to_parent(cx, l);
	let p = l.part_mut(cx);
	let (hover, old) = (p.hovered_row, p.selected);
	match key {
		// VK_LEFT, VK_NUMPAD4
		0x25 | 0x64 => {
			p.selected = old + p.column_rows;
			if p.selected >= p.rows.list.count {
				p.selected -= p.column_rows;
			}
		}
		// VK_UP, VK_NUMPAD8
		0x26 | 0x68 => p.selected = if old - 1 > 0 { old - 1 } else { 0 },
		// VK_RIGHT, VK_NUMPAD6
		0x27 | 0x66 => {
			p.selected = old - p.column_rows;
			if p.selected < 0 {
				p.selected += p.column_rows;
			}
		}
		// VK_DOWN, VK_NUMPAD2
		0x28 | 0x62 => {
			let last = p.rows.list.count - 1;
			p.selected = if old + 1 < last { old + 1 } else { last };
		}
		_ => return 0,
	}
	p.hovered_row = -1;
	p.unknown_f8 = -1;
	if hover != -1 {
		RadioListState::draw_radio_row(cx, id, hover, 0);
	}
	RadioListState::draw_radio_row(cx, id, old, 0);
	radio_on_row(cx, l);
	let selected = l.part(cx).selected;
	RadioListState::draw_radio_row(cx, id, selected, 1);
	Form::blit(cx, id);
	1
}

/// (0x0061d9e0) The pointer's move: the row under it hovered (none on the
/// chosen row), the parent's sound and the list's played as it comes onto
/// a new row, and the list redrawn.
pub fn radio_list_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
	let l = Choices::Radio(id);
	if !radio_row_at(cx, l, y) {
		return 0;
	}
	let row = radio_row_under(cx, l, x);
	let sound = RadioListState::of(&cx.ui.windows, id).sound;
	let p = l.part_mut(cx);
	if row == p.selected {
		if p.hovered_row == -1 {
			return 0;
		}
		p.hovered_row = -1;
		p.unknown_f8 = row;
		play(cx, sound);
	} else {
		p.hovered_row = row;
		if row != p.unknown_f8 {
			if let Some(hook) = cx.ui.windows.window(id).event_hooks[14] {
				SoundProxy::play(cx.es, hook);
			}
			play(cx, sound);
			l.part_mut(cx).unknown_f8 = row;
		}
	}
	dispatch::refresh(cx, id)
}
