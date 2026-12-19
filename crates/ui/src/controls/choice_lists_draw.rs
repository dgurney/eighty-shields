//! What the radio list and the check box share: their measure, a row's
//! place and drawing (its picture, its text with a right-aligned part
//! after '|'), and the radio list's paint and input.

use crate::engine::auto_sound::event;
use civ3_base::x86::checked_div;
use civ3_engine::audio::SoundProxy;
use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_jgl::graphsy::JglSystem;

use crate::check_box::CheckBoxState;
use crate::controls::button_input::draw_sprite;
use crate::controls::list_box::list_box_id_at;
use crate::controls::list_box::list_box_selected_id;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::window_helpers::{surface_height, surface_width};
use crate::list_box::ListBoxBase;
use crate::radio_list::{RadioButtonChoice, RadioButtonState};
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
			Choices::Radio(id) => RadioButtonState::of(&cx.ui.windows, id).images,
			Choices::Check(id) => CheckBoxState::of(&cx.ui.windows, id).images,
		}
	}
}

/// The rows' cursor at row `at` (from the end for a negative one): false
/// where there is no such row.
fn seek(cx: &mut UiCx<'_>, choices: Choices, at: i32) -> bool {
	let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(choices.id()).rows;
	rows.seek(cx.es, at) != 0
}

/// The rows' cursor on to the next row.
fn advance(cx: &mut UiCx<'_>, choices: Choices) {
	let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(choices.id()).rows;
	rows.list.advance(&cx.es.name_nodes);
}

/// The cursor's row's item, where the rows have one.
fn cursor_item(
	cx: &UiCx<'_>,
	choices: Choices,
) -> Option<civ3_base::Handle<civ3_engine::ui::name_list::NameItem>> {
	let rows = &choices.part(cx).rows;
	rows.list.first?;
	rows.list.current(&cx.es.name_nodes)
}

/// The cursor's row's lines, which the radio list's measure keeps in its
/// item (`metadata`): 0 without rows.
fn cursor_lines(cx: &UiCx<'_>, choices: Choices) -> i32 {
	cursor_item(cx, choices).map_or(0, |item| cx.es.name_items[item].metadata as i32)
}

fn line_height(cx: &mut UiCx<'_>, choices: Choices) -> i32 {
	<Buffer as SurfaceTextAlignment>::line_height(cx, choices.surface()) as i32
}

/// The cursor's row's height: the rows', or its lines' where taller.
fn row_height(cx: &mut UiCx<'_>, choices: Choices) -> i32 {
	let row = choices.part(cx).row_height;
	let lines = cursor_lines(cx, choices);
	row.max(line_height(cx, choices) * lines)
}

/// The surface's three text styles and fonts from the list part's.
fn set_styles(cx: &mut UiCx<'_>, choices: Choices) {
	let part = choices.part(cx);
	let (colors, shadows, dx, dy, fonts) = (
		part.text_colors,
		part.shadow_colors,
		part.shadow_dx,
		part.shadow_dy,
		part.fonts,
	);
	let surface = &mut cx
		.ui
		.windows
		.part_mut::<GraphicWindow>(choices.id())
		.surface;
	surface.set_text_color(
		colors[0] as u32,
		shadows[0] as u32,
		dx[0] as u32,
		dy[0] as u32,
	);
	surface.set_text_color2(
		colors[1] as u32,
		shadows[1] as u32,
		dx[1] as u32,
		dy[1] as u32,
	);
	surface.set_text_color3(
		colors[2] as u32,
		shadows[2] as u32,
		dx[2] as u32,
		dy[2] as u32,
	);
	surface.set_font(cx.es, fonts[0], fonts[1], fonts[2], None);
}

/// The most of the three pictures' widths (or heights).
fn most_of_images(cx: &UiCx<'_>, choices: Choices, height: bool) -> i32 {
	let of = |k: usize| {
		let sprite = &cx.es.sprites[choices.images(cx)[k].expect("the control's picture")];
		if height { sprite.height } else { sprite.width }
	};
	of(0).max(of(1)).max(of(2))
}

fn has_images(cx: &UiCx<'_>, choices: Choices) -> bool {
	choices.images(cx).iter().all(Option::is_some)
}

/// The text's indent (the widest picture, where unset) and the rows'
/// height (the tallest picture, or the part's own).
fn measure_images(cx: &mut UiCx<'_>, choices: Choices) {
	if choices.part(cx).text_indent == 0 && has_images(cx, choices) {
		let indent = most_of_images(cx, choices, false);
		choices.part_mut(cx).text_indent = indent;
	}
	let row_height = if choices.part(cx).fixed_row_height == -1 {
		if has_images(cx, choices) {
			most_of_images(cx, choices, true)
		} else {
			0
		}
	} else {
		choices.part(cx).fixed_row_height
	};
	choices.part_mut(cx).row_height = row_height;
}

/// The widest row's text, `each` given each row's width.
fn widest_row(
	cx: &mut UiCx<'_>,
	choices: Choices,
	mut each: impl FnMut(&mut UiCx<'_>, i32),
) -> i32 {
	let mut widest = 0;
	let count = choices.part(cx).rows.list.count;
	for _ in 0..count {
		advance(cx, choices);
		let text = if choices.part(cx).rows.list.cursor.is_some() {
			cursor_item(cx, choices).and_then(|item| cx.es.name_items[item].name.clone())
		} else {
			None
		};
		let width =
			<Buffer as SurfaceTextMarkup>::text_width(cx, choices.surface(), text.as_deref())
				as i32;
		widest = widest.max(width);
		each(cx, width);
	}
	widest
}

/// The part's columns and rows from the widest row: its window's size,
/// kept where its look fixes it.
fn measure_size(cx: &mut UiCx<'_>, choices: Choices, widest: i32) {
	const FUNCTION: &str = "measure_size";
	let p = choices.part_mut(cx);
	p.column_width = p.gap + p.text_indent + widest;
	let row = p.row_height;
	let baseline = <Buffer as SurfaceTextAlignment>::baseline_height(cx, choices.surface()) as i32;
	let p = choices.part_mut(cx);
	p.row_height = row.max(baseline);
	let margins = p.margin + p.margin;
	if p.flags & ListBoxBase::FIXED_WIDTH != 0 && p.width != 0 {
		p.window_width = p.width;
		p.column_width = checked_div(p.width - margins, p.column_count, FUNCTION) - p.gap;
	} else {
		let natural = p.column_width * p.column_count + margins;
		p.window_width = natural.max(margins + p.width);
		p.column_width = checked_div(p.window_width - margins, p.column_count, FUNCTION) - p.gap;
		p.window_width -= p.gap;
	}
	p.columns = p.column_count;
	if p.flags & ListBoxBase::FIXED_HEIGHT != 0 && p.height != 0 {
		p.window_height = p.height;
		p.column_rows = checked_div(p.height, p.row_height, FUNCTION);
		return;
	}
	p.window_height = (p.row_height + p.gap) * p.column_rows;
}

/// A row's place in the control: its corner and its height.
#[derive(Clone, Copy)]
struct RowPlace {
	x: i32,
	y: i32,
	height: i32,
}

/// Row `row`'s place, the rows' cursor on it: none where there is no such
/// row. The rows before it of more than one line push it down, those of
/// the columns before it among them, as the original's.
fn place_row(cx: &mut UiCx<'_>, choices: Choices, row: i32) -> Option<RowPlace> {
	let mut below = 0;
	seek(cx, choices, -1);
	for _ in 0..row {
		advance(cx, choices);
		if choices.part(cx).rows.list.cursor.is_some() && cursor_lines(cx, choices) > 1 {
			below += row_height(cx, choices) - choices.part(cx).row_height;
		}
	}
	let p = choices.part(cx);
	let (column_rows, gap) = (p.column_rows, p.gap);
	let column = row / column_rows;
	let x = (p.column_width + gap) * column + p.margin;
	let y = below + (row - column * column_rows) * (p.row_height + gap) + (gap >> 1);
	if row > p.rows.list.count - 1 || !seek(cx, choices, row) {
		return None;
	}
	let height = row_height(cx, choices);
	Some(RowPlace { x, y, height })
}

/// The row's rectangle, offered to the parent to draw (`how`: 2 chosen, 1
/// hovered, 0 neither); where it declines, its background copied from the
/// parent's surface under it: whether it declined, and the rectangle as
/// the parent leaves it.
fn parent_declines(cx: &mut UiCx<'_>, choices: Choices, row: i32, at: RowPlace) -> (bool, UiRect) {
	let p = choices.part(cx);
	let rect = UiRect {
		left: at.x,
		top: at.y,
		right: p.column_width + at.x,
		bottom: at.height + at.y,
	};
	let (px, py, column_width) = (p.x, p.y, p.column_width);
	let parent = choices
		.parent(cx)
		.expect("a drawn control is in its parent");
	list_box_id_at(cx, choices.id(), row);
	if dispatch::on_dialog_item_back_draw(cx, parent) != 0 {
		return (false, rect);
	}
	cx.with_surfaces(
		SurfaceAt::Form(parent),
		choices.surface(),
		|calls, from, onto| {
			from.copy_area(
				civ3_engine::pcx::BufferOwner::es(calls),
				Some(onto),
				(px + at.x) as u32,
				(py + at.y) as u32,
				at.x as u32,
				at.y as u32,
				column_width as u32,
				at.height as u32,
			);
		},
	);
	(true, rect)
}

/// The row's picture, centred in its height.
fn draw_picture(
	cx: &mut UiCx<'_>,
	choices: Choices,
	sprite: SpriteRef,
	at: RowPlace,
	rect: &UiRect,
) {
	let height = cx.es.sprites[sprite].height;
	let middle = (rect.bottom - height - rect.top) >> 1;
	draw_sprite(cx, sprite, choices.surface(), at.x, at.y + middle);
}

fn set_style0(cx: &mut UiCx<'_>, choices: Choices, color: i32) {
	let surface = &mut cx
		.ui
		.windows
		.part_mut::<GraphicWindow>(choices.id())
		.surface;
	surface.set_text_color(color as u32, -1i32 as u32, 2, 2);
}

/// The cursor's row's text: left in the rectangle (wrapped where it has
/// more than one line), and its part after '|' right-aligned.
fn draw_text(cx: &mut UiCx<'_>, choices: Choices, rect: &mut UiRect) {
	let item = cursor_item(cx, choices);
	let name = item.and_then(|item| cx.es.name_items[item].name.clone());
	let one_line = item.is_some_and(|item| cx.es.name_items[item].metadata == 1);
	let original = name.as_deref().map(civ3_base::text::cstr::view);
	let bar = original.and_then(|text| text.iter().position(|&b| b == b'|'));
	let text = original.map(|text| &text[..bar.unwrap_or(text.len())]);
	let surface = choices.surface();
	if one_line {
		if let Some(text) = text {
			<Buffer as SurfaceTextAlignment>::draw_text_left_in_rect(
				cx,
				surface,
				text,
				rect,
				text.len() as i32,
			);
		}
	} else {
		<Buffer as SurfaceTextFlow>::draw_wrapped_text(cx, surface, text, rect, None, None);
	}
	let (Some(bar), Some(original)) = (bar, original) else {
		return;
	};
	let after = &original[bar + 1..];
	<Buffer as SurfaceTextAlignment>::draw_text_right_in_rect(
		cx,
		surface,
		after,
		rect,
		after.len() as i32,
	);
}

/// Whether a row is under `y`, the rows' cursor left on it.
fn radio_row_at(cx: &mut UiCx<'_>, choices: Choices, y: i32) -> bool {
	let mut first = true;
	seek(cx, choices, -1);
	let mut left = y;
	while left > 0 {
		let rows = &choices.part(cx).rows.list;
		if !first && rows.index == rows.count - 1 {
			return false;
		}
		first = false;
		advance(cx, choices);
		let lines = if choices.part(cx).rows.list.cursor.is_some() {
			cursor_lines(cx, choices)
		} else {
			0
		};
		let height = line_height(cx, choices) * lines;
		let p = choices.part(cx);
		left -= height.max(p.gap + p.row_height);
	}
	true
}

/// The row under `x` in the cursor's row's line: its column's rows before
/// it.
fn radio_row_under(cx: &UiCx<'_>, choices: Choices, x: i32) -> i32 {
	let p = choices.part(cx);
	x / (p.column_width + p.gap) * p.column_rows + p.rows.list.index
}

/// The parent's slot 0xd4 called with -1, where the list's look asks.
fn radio_tell_parent(cx: &mut UiCx<'_>, choices: Choices) {
	if choices.part(cx).flags & ListBoxBase::TELLS_PARENT == 0 {
		return;
	}
	if let Some(parent) = choices.parent(cx) {
		dispatch::on_button_clicked(cx, parent, -1);
	}
}

fn dispatch_to_parent(cx: &mut UiCx<'_>, choices: Choices) {
	cx.ui.window_system.event_window = choices.parent(cx);
}

fn set_sprite_scale(cx: &mut UiCx<'_>) {
	if cx.es.jgl.is_some() {
		JglSystem::set_sprite_scale(&mut cx.es.jgl_state, 1, 1, 1);
	}
}

impl RadioButtonState {
	/// (0x0061c9b0) Its rows measured: their pictures, their columns (as
	/// many as its most rows a column takes asks), each row's lines in its
	/// column's width, then its size: 7 without rows.
	pub fn measure(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		const FUNCTION: &str = "radio_list_measure";
		let l = Choices::Radio(id);
		let count = l.part(cx).rows.list.count;
		if count == 0 {
			return 7;
		}
		measure_images(cx, l);
		let p = l.part_mut(cx);
		p.column_rows = count.min(p.most_column_rows);
		if p.column_rows < count {
			p.column_count = checked_div(count, p.column_rows, FUNCTION) + 1;
			p.column_rows = checked_div(count, p.column_count, FUNCTION);
			if p.column_count * p.column_rows < count {
				p.column_rows += 1;
			}
		}
		let width = if p.flags & ListBoxBase::FIXED_WIDTH != 0 && p.width != 0 {
			checked_div(p.width, p.column_count, FUNCTION) - 2 * p.margin - p.text_indent
		} else {
			100000
		};
		let widest = widest_row(cx, l, |cx, w| {
			let item = cursor_item(cx, l).expect("a row measured has its item");
			cx.es.name_items[item].metadata = (checked_div(w, width, FUNCTION) + 1) as u32;
		});
		measure_size(cx, l, widest);
		0
	}

	/// (0x0061ccf0) Row `row` drawn, chosen or not: in the list part's
	/// styles, its picture (of the chosen row, the row under the pointer or
	/// another) where its parent leaves it, its text, and the chosen row's
	/// dotted frame in the focus colour.
	pub fn draw_radio_row(cx: &mut UiCx<'_>, id: WindowId, row: i32, chosen: bool) {
		let l = Choices::Radio(id);
		if l.parent(cx).is_none() {
			return;
		}
		set_sprite_scale(cx);
		set_styles(cx, l);
		let Some(at) = place_row(cx, l, row) else {
			return;
		};
		let state = RadioButtonState::of(&cx.ui.windows, id);
		let (images, chosen_color, hover_color) =
			(state.images, state.chosen_color, state.hover_color);
		let (declined, mut rect) = parent_declines(cx, l, row, at);
		if declined && let (Some(first), Some(second)) = (images[0], images[1]) {
			if chosen {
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
		if focus != -1 && chosen {
			rect.left -= 2;
			let surface = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
			surface.dotted_box_rect(cx.es, Some(&rect), focus as u32);
		}
	}
}

impl CheckBoxState {
	/// (0x0061e390) Its rows measured: in the list part's styles, their
	/// pictures, one column of all of them, then its size: 7 without rows.
	pub fn calculate_dimensions(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		let l = Choices::Check(id);
		if l.part(cx).rows.list.count == 0 {
			return 7;
		}
		set_styles(cx, l);
		measure_images(cx, l);
		let count = l.part(cx).rows.list.count;
		l.part_mut(cx).column_rows = count;
		let widest = widest_row(cx, l, |_, _| {});
		measure_size(cx, l, widest);
		0
	}

	/// (0x0061e6e0) Row `row` drawn, checked or not: its picture (hovered,
	/// checked or not) where its parent leaves it, then its text below the
	/// font's descent.
	pub fn draw_item(cx: &mut UiCx<'_>, id: WindowId, row: i32, checked: bool) {
		let l = Choices::Check(id);
		if l.parent(cx).is_none() {
			return;
		}
		set_sprite_scale(cx);
		let Some(at) = place_row(cx, l, row) else {
			return;
		};
		let images = CheckBoxState::of(&cx.ui.windows, id).images;
		let (declined, mut rect) = parent_declines(cx, l, row, at);
		if declined && let [Some(unchecked), Some(hover), Some(marked)] = images {
			let sprite = if l.part(cx).hovered_row == row {
				hover
			} else if checked {
				marked
			} else {
				unchecked
			};
			draw_picture(cx, l, sprite, at, &rect);
		}
		let font =
			cx.ui.windows.part::<GraphicWindow>(id).surface.fonts[0].expect("the check box's font");
		rect.top += cx.es.fonts[font].descent;
		rect.left += l.part(cx).text_indent;
		draw_text(cx, l, &mut rect);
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
	if dispatch::on_dialog_back_draw(cx, parent) == 0 {
		let height = surface_height(cx, l.surface());
		let width = surface_width(cx, l.surface());
		let p = l.part(cx);
		let (x, y) = (p.x as u32, p.y as u32);
		cx.with_surfaces(SurfaceAt::Form(parent), l.surface(), |calls, from, onto| {
			from.copy_area(
				civ3_engine::pcx::BufferOwner::es(calls),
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
		let chosen = l.part(cx).selected == row;
		RadioButtonState::draw_radio_row(cx, id, row, chosen);
		row += 1;
	}
	GraphicWindow::blit(cx, id)
}

/// (0x0061d440) A press: on the chosen row its choice told (its callback
/// with its id, and its parent where its look asks); on another row that
/// row chosen, drawn so, the hover forgotten and the list shown.
pub fn radio_list_mouse_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
	let l = Choices::Radio(id);
	dispatch_to_parent(cx, l);
	if !radio_row_at(cx, l, y) {
		return;
	}
	let row = radio_row_under(cx, l, x);
	radio_list_press(cx, id, row);
}

pub(crate) fn radio_list_press(cx: &mut UiCx<'_>, id: WindowId, row: i32) {
	let l = Choices::Radio(id);
	let selected = l.part(cx).selected;
	if selected == row {
		if let Some(callback) = RadioButtonState::of(&cx.ui.windows, id).on_choice {
			let chosen = list_box_selected_id(cx, id);
			match callback {
				RadioButtonChoice::PopupAnswerChoice => {
					crate::popup::popup_setters::popup_answer_choice(cx);
				}
				RadioButtonChoice::EraSplashAnswer => {
					crate::screens::era_splash::era_splash_answer(cx, chosen);
				}
			}
		}
		radio_tell_parent(cx, l);
		return;
	}
	RadioButtonState::draw_radio_row(cx, id, selected, false);
	l.part_mut(cx).selected = row;
	RadioButtonState::draw_radio_row(cx, id, row, true);
	let p = l.part_mut(cx);
	p.hovered_row = -1;
	p.last_hovered_row = -1;
	GraphicWindow::blit(cx, id);
	radio_tell_parent(cx, l);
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
		0x26 | 0x68 => p.selected = (old - 1).max(0),
		// VK_RIGHT, VK_NUMPAD6
		0x27 | 0x66 => {
			p.selected = old - p.column_rows;
			if p.selected < 0 {
				p.selected += p.column_rows;
			}
		}
		// VK_DOWN, VK_NUMPAD2
		0x28 | 0x62 => {
			p.selected = (old + 1).min(p.rows.list.count - 1);
		}
		_ => return 0,
	}
	p.hovered_row = -1;
	p.last_hovered_row = -1;
	if hover != -1 {
		RadioButtonState::draw_radio_row(cx, id, hover, false);
	}
	RadioButtonState::draw_radio_row(cx, id, old, false);
	let selected = l.part(cx).selected;
	RadioButtonState::draw_radio_row(cx, id, selected, true);
	GraphicWindow::blit(cx, id);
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
	let _sound = RadioButtonState::of(&cx.ui.windows, id).sound;
	let p = l.part_mut(cx);
	if row == p.selected {
		if p.hovered_row == -1 {
			return 0;
		}
		p.hovered_row = -1;
		p.last_hovered_row = row;
	} else {
		p.hovered_row = row;
		if row != p.last_hovered_row {
			if let Some(hook) = cx.ui.windows.window(id).event_hooks[event::MOUSE_OVER] {
				SoundProxy::play(cx.es, hook);
			}
			l.part_mut(cx).last_hovered_row = row;
		}
	}
	dispatch::redraw(cx, id)
}
