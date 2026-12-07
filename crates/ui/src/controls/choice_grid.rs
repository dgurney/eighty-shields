//! The grid of pictures: its construction and reset, its pictures and
//! captions added, its layout in columns of rows, its making with a hit
//! region for each picture, and a picture drawn with its caption and the
//! selection's frame.

use civ3_base::Handle;
use civ3_base::x86::{checked_div, wrapping_abs};
use civ3_engine::arena::ArenaRef;
use civ3_engine::arena_list::ArenaListNode;
use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::{RegionMap, UiRect, WindowId};
use civ3_engine::timer::Word;
use civ3_engine::ui::map::regions::{region_map_add, region_map_clear, region_map_reset};
use civ3_engine::ui::name_list::{PictureItem, PictureList};
use civ3_jgl::graphsy::Graphsy;

use crate::choice_grid::{ChoiceGrid, ChoiceGridState};
use crate::controls::button_input::{draw_sprite, set_class};
use crate::controls::list_part::{
	list_part_construct, list_part_destruct, list_part_reset, list_part_set_allocation,
	list_part_set_arena,
};
use crate::engine::form::{Form, SurfaceAt};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::list_box::ListBoxBase;
use crate::state::UiCx;

type PictureNodes = civ3_base::Arena<ArenaListNode<PictureItem>>;

/// The pictures' cursor at `at` (from the end for a negative one): false
/// where there is no such picture.
fn seek_pictures(nodes: &PictureNodes, list: &mut PictureList, at: i32) -> bool {
	let list = &mut list.list;
	let count = list.count;
	if at > count - 1 {
		return false;
	}
	list.cursor = list.first;
	if at < 0 {
		let mut steps = wrapping_abs(at);
		if steps > count {
			return false;
		}
		while steps > 0 {
			list.cursor = nodes[list.cursor.expect("a circle")].prev;
			steps -= 1;
		}
		list.index = count + at;
	} else {
		for _ in 0..at {
			list.cursor = nodes[list.cursor.expect("a circle")].next;
		}
		list.index = at;
	}
	true
}

fn seek(cx: &mut UiCx<'_>, id: WindowId, at: i32) -> bool {
	let list = &mut ChoiceGridState::of_mut(&mut cx.ui.windows, id).pictures;
	seek_pictures(&cx.es.picture_nodes, list, at)
}

/// The cursor's picture's item, where the list has one.
fn cursor_item(cx: &UiCx<'_>, id: WindowId) -> Option<Handle<PictureItem>> {
	let list = &ChoiceGridState::of(&cx.ui.windows, id).pictures.list;
	list.first?;
	list.current(&cx.es.picture_nodes)
}

/// The cursor's picture: the first field of its item, which the original
/// reads through a null item where the list is empty.
fn sprite_of(cx: &UiCx<'_>, id: WindowId) -> Option<SpriteRef> {
	cursor_item(cx, id).and_then(|item| cx.es.picture_items[item].picture)
}

/// The cursor's node's id, or 0 for an empty list.
fn cursor_id(cx: &UiCx<'_>, id: WindowId) -> i32 {
	let list = &ChoiceGridState::of(&cx.ui.windows, id).pictures.list;
	if list.first.is_none() {
		return 0;
	}
	cx.es.picture_nodes[list.cursor.expect("a list with nodes has its cursor")].id
}

/// The size of the sprite, scaled by the grid's scale.
fn scaled(cx: &UiCx<'_>, id: WindowId, sprite: SpriteRef, function: &str) -> (i32, i32) {
	let state = ChoiceGridState::of(&cx.ui.windows, id);
	let (num, den) = (state.scale_num, state.scale_den);
	let sprite = &cx.es.sprites[sprite];
	(
		checked_div(sprite.width * num, den, function),
		checked_div(sprite.height * num, den, function),
	)
}

/// The surface's text styles and fonts from the list part's.
fn styles_from_part(cx: &mut UiCx<'_>, id: WindowId) {
	let part = cx.ui.windows.part::<ListBoxBase>(id);
	let (colors, shadows, dx, dy, fonts) = (
		part.text_colors,
		part.shadow_colors,
		part.shadow_dx,
		part.shadow_dy,
		part.fonts,
	);
	let surface = &mut cx.ui.windows.part_mut::<Form>(id).surface;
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

/// The surface's text styles from the list parts' defaults, and their
/// fonts with `font_too`.
fn styles_from_defaults(cx: &mut UiCx<'_>, id: WindowId, font_too: bool) {
	let image = &cx.ui.list_part_image_defaults;
	let (colors, shadows, dx, dy) = (image.colors, image.shadows, image.dx, image.dy);
	let fonts = cx.ui.list_part_live_defaults.fonts;
	let surface = &mut cx.ui.windows.part_mut::<Form>(id).surface;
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
	if !font_too {
		return;
	}
	surface.set_font(cx.es, fonts[0], fonts[1], fonts[2], None);
}

fn reset_picture_settings(state: &mut ChoiceGridState) {
	state.selected_frame = 0;
	state.scale_num = 1;
	state.scale_den = 1;
	state.cell_width = 0;
	state.cell_height = 0;
	state.caption_width = 0;
	state.line_height = 0;
	state.draw_picture = None;
	state.select_picture = None;
	state.press_handlers = [None; 7];
}

impl ChoiceGridState {
	/// The constructor, after its virtual bases where it is the most
	/// derived class: its regions, its pictures (a complete picture list,
	/// whose virtual base takes the arena of the object being made) and its
	/// settings, its frame's colour and the defaults' text styles and fonts.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		cx.engine(|calls, ui| {
			let graphics = civ3_engine::pcx::SurfaceOwner::es(calls).jgl;
			ChoiceGridState::of_mut(&mut ui.windows, id).regions = RegionMap::new(graphics, calls);
		});
		let base_arena = cx.es.object_arena.take();
		let state = ChoiceGridState::of_mut(&mut cx.ui.windows, id);
		let list = &mut state.pictures.list;
		list.base_arena = base_arena;
		list.vtable = PictureList::LIST_CLASS;
		list.first = None;
		list.cursor = None;
		list.count = 0;
		list.index = 0;
		list.arena = None;
		reset_picture_settings(state);
		state.frame_color = cx.ui.choice_grid_frame_color;
		styles_from_defaults(cx, id, true);
	}

	/// The destructor: its reset, then its pictures' destructor (the list's
	/// clear, which frees no item, and its virtual base's) and its regions'.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		ChoiceGridState::reset_control(cx, id);
		let list = &mut ChoiceGridState::of_mut(&mut cx.ui.windows, id)
			.pictures
			.list;
		list.destruct(cx.es);
		cx.es.object_arena = list.base_arena;
		cx.engine(|calls, ui| {
			let graphics = civ3_engine::pcx::SurfaceOwner::es(calls).jgl;
			ChoiceGridState::of_mut(&mut ui.windows, id)
				.regions
				.destruct(graphics, calls);
		});
	}

	/// Its reset: its form and list part reset, its settings, its pictures
	/// cleared, its regions cleared, its frame's colour and the defaults'
	/// text styles, and no fonts.
	pub fn reset_control(cx: &mut UiCx<'_>, id: WindowId) {
		Form::reset_form(cx, id);
		list_part_reset(cx, id);
		let state = ChoiceGridState::of_mut(&mut cx.ui.windows, id);
		reset_picture_settings(state);
		let pictures = &mut state.pictures;
		let arena = pictures.list.arena;
		pictures.list.clear(cx.es, |es, item| {
			let item = item.expect("a picture list's node has an item");
			if arena.is_none() {
				es.picture_items[item].text = None;
			}
		});
		pictures.list.index = 0;
		cx.engine(|calls, ui| {
			let graphics = civ3_engine::pcx::SurfaceOwner::es(calls).jgl;
			let regions = &mut ChoiceGridState::of_mut(&mut ui.windows, id).regions;
			region_map_clear(regions, graphics, calls);
		});
		let color = cx.ui.choice_grid_frame_color;
		ChoiceGridState::of_mut(&mut cx.ui.windows, id).frame_color = color;
		styles_from_defaults(cx, id, false);
		let surface = &mut cx.ui.windows.part_mut::<Form>(id).surface;
		surface.set_font(cx.es, None, None, None, None);
	}

	/// The grid laid out: the widest and tallest scaled picture and the
	/// widest caption give its cells; its columns of the part's most rows
	/// (or of its height, where its look fixes it) give its window's size:
	/// 7 without pictures.
	pub fn layout(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		const FUNCTION: &str = "ChoiceGrid::layout";
		if ChoiceGridState::of(&cx.ui.windows, id).pictures.list.count as u32 == 0 {
			return 7;
		}
		styles_from_part(cx, id);
		let state = ChoiceGridState::of_mut(&mut cx.ui.windows, id);
		state.caption_width = 0;
		state.cell_width = 0;
		state.cell_height = 0;
		let mut left = state.pictures.list.count;
		while left > 0 {
			let state = ChoiceGridState::of_mut(&mut cx.ui.windows, id);
			state.pictures.list.advance(&cx.es.picture_nodes);
			let sprite = if state.pictures.list.cursor.is_some() {
				sprite_of(cx, id)
			} else {
				None
			};
			let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(id).rows;
			rows.list.advance(&cx.es.name_nodes);
			let caption = if rows.list.cursor.is_some() {
				// The original reads the cursor's item's name through a
				// null item where the rows are empty; the rows of a grid's
				// pictures are its captions.
				rows.list
					.first
					.and_then(|_| rows.list.current(&cx.es.name_nodes))
					.and_then(|item| cx.es.name_items[item].name.clone())
			} else {
				None
			};
			let sprite = sprite.expect("a grid's picture");
			let (w, h) = scaled(cx, id, sprite, FUNCTION);
			let state = ChoiceGridState::of_mut(&mut cx.ui.windows, id);
			if state.cell_width <= w {
				state.cell_width = w;
			}
			if state.cell_height <= h {
				state.cell_height = h;
			}
			let tw = <Surface as SurfaceTextMarkup>::text_width(
				cx,
				SurfaceAt::Form(id),
				caption.as_deref(),
			) as i32;
			let state = ChoiceGridState::of_mut(&mut cx.ui.windows, id);
			if state.caption_width <= tw {
				state.caption_width = tw;
			}
			left -= 1;
		}
		let lh = <Surface as SurfaceTextAlignment>::line_height(cx, SurfaceAt::Form(id)) as i32;
		let state = ChoiceGridState::of_mut(&mut cx.ui.windows, id);
		state.line_height = lh;
		let tall = if lh > state.cell_height {
			lh
		} else {
			state.cell_height
		};
		let (cell_width, caption_width, n) = (
			state.cell_width,
			state.caption_width,
			state.pictures.list.count,
		);
		let part = cx.ui.windows.part_mut::<ListBoxBase>(id);
		part.row_height = part.gap + tall;
		part.column_width = cell_width + 2 * part.margin + caption_width;
		part.column_rows = if n < part.most_column_rows {
			n
		} else {
			part.most_column_rows
		};
		if part.flags & 1 != 0 && part.height != 0 {
			part.column_rows = checked_div(part.height, part.row_height, FUNCTION);
			part.window_height = part.height;
		} else {
			part.window_height = part.row_height * part.column_rows + part.gap;
		}
		if part.flags & 2 != 0 && part.width != 0 {
			part.columns = checked_div(part.width, part.column_width, FUNCTION);
			part.window_width = part.width;
			return 0;
		}
		let per = part.column_rows;
		part.columns = checked_div(per + n - 1, per, FUNCTION);
		let wide = (part.column_width + part.gap) * part.columns - part.gap;
		part.window_width = if part.width > wide { part.width } else { wide };
		0
	}

	/// The picture at `at` drawn: its cell's background copied from the
	/// parent, the picture centred in its cell at the grid's scale (or by
	/// its drawing hook), the selected one framed where the grid frames it,
	/// and its caption beside it.
	pub fn draw_item(cx: &mut UiCx<'_>, id: WindowId, at: i32) {
		const FUNCTION: &str = "ChoiceGrid::draw_item";
		let Some(parent) = cx.ui.windows.window(id).parent else {
			return;
		};
		let state = ChoiceGridState::of(&cx.ui.windows, id);
		let (num, den) = (state.scale_num, state.scale_den);
		if cx.es.jgl.is_some() {
			Graphsy::set_sprite_scale(&mut cx.es.jgl_state, num as u32, num as u32, den as u32);
		}
		let part = cx.ui.windows.part::<ListBoxBase>(id);
		let per = part.column_rows;
		let col = checked_div(at, per, FUNCTION);
		let mut x = col * (part.column_width + part.gap);
		let mut y = (at - per * col) * part.row_height + (part.gap >> 1);
		if !seek(cx, id, at) {
			return;
		}
		let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(id).rows;
		if rows.seek(cx.es, at) == 0 {
			return;
		}
		let cell_width = ChoiceGridState::of(&cx.ui.windows, id).cell_width;
		let part = cx.ui.windows.part::<ListBoxBase>(id);
		let mut rect = UiRect {
			left: x + cell_width + 4,
			top: y,
			right: part.column_width + x,
			bottom: part.row_height + y,
		};
		let (px, py, column_width, row_height) =
			(part.x, part.y, part.column_width, part.row_height);
		cx.with_surfaces(
			SurfaceAt::Form(parent),
			SurfaceAt::Form(id),
			|calls, from, onto| {
				from.copy_area(
					civ3_engine::pcx::SurfaceOwner::es(calls),
					Some(onto),
					(px + x) as u32,
					(py + y) as u32,
					x as u32,
					y as u32,
					column_width as u32,
					row_height as u32,
				);
			},
		);
		let sprite = sprite_of(cx, id).expect("a grid's picture");
		let (_, h) = scaled(cx, id, sprite, FUNCTION);
		y += (row_height - h) / 2;
		let sprite = sprite_of(cx, id).expect("a grid's picture");
		let (w, _) = scaled(cx, id, sprite, FUNCTION);
		x += (cell_width - w) / 2;
		match ChoiceGridState::of(&cx.ui.windows, id).draw_picture {
			Some(hook) => match hook {},
			None => {
				let picture = sprite_of(cx, id).expect("a grid's picture");
				draw_sprite(cx, picture, SurfaceAt::Form(id), x, y);
			}
		}
		let selected = cx.ui.windows.part::<ListBoxBase>(id).selected;
		let state = ChoiceGridState::of(&cx.ui.windows, id);
		if selected == at && state.selected_frame != 0 {
			let color = state.frame_color;
			let picture = sprite_of(cx, id).expect("a grid's picture");
			let (fw, _) = scaled(cx, id, picture, FUNCTION);
			let row_height = cx.ui.windows.part::<ListBoxBase>(id).row_height;
			let surface = &mut cx.ui.windows.part_mut::<Form>(id).surface;
			surface.draw_frame_at(
				cx.es,
				x as u32,
				(y + 1) as u32,
				(fw + x - 1) as u32,
				(row_height + y + 1 - 3) as u32,
				color,
				color,
			);
		}
		let rows = &cx.ui.windows.part::<ListBoxBase>(id).rows;
		if rows.list.first.is_none() {
			return;
		}
		let Some(text) = rows
			.list
			.current(&cx.es.name_nodes)
			.and_then(|item| cx.es.name_items[item].name.clone())
		else {
			return;
		};
		let text = civ3_base::text::cstr::view(&text).to_vec();
		<Surface as SurfaceTextAlignment>::draw_text_left_in_rect(
			cx,
			SurfaceAt::Form(id),
			&text,
			&mut rect,
			text.len() as i32,
		);
	}

	/// The index of the picture of `picture_id`, the cursor on it (past the
	/// last without one); an empty list's cursor index as it is.
	pub fn find(cx: &mut UiCx<'_>, id: WindowId, picture_id: i32) -> i32 {
		let list = &mut ChoiceGridState::of_mut(&mut cx.ui.windows, id)
			.pictures
			.list;
		let Some(first) = list.first else {
			return list.index;
		};
		list.index = 0;
		list.cursor = Some(first);
		for _ in 0..list.count {
			let node = &cx.es.picture_nodes[list.cursor.expect("a circle")];
			if node.id == picture_id {
				break;
			}
			list.index += 1;
			list.cursor = node.next;
		}
		list.index
	}

	/// The id of the picture at `at`, or 0 for an empty list.
	pub fn id_at(cx: &mut UiCx<'_>, id: WindowId, at: i32) -> i32 {
		seek(cx, id, at);
		cursor_id(cx, id)
	}
}

/// The grid reset and its list part's allocation set.
pub fn choice_grid_prepare(cx: &mut UiCx<'_>, id: WindowId, bytes: i32) -> u32 {
	ChoiceGridState::reset_control(cx, id);
	styles_from_defaults(cx, id, true);
	list_part_set_allocation(cx, id, bytes)
}

/// The grid reset and its list part's rows made in `arena`.
pub fn choice_grid_set_arena(cx: &mut UiCx<'_>, id: WindowId, arena: Option<ArenaRef>) -> u32 {
	ChoiceGridState::reset_control(cx, id);
	list_part_set_arena(cx, id, arena)
}

/// A picture of `picture_id` added with its caption: 3 without a picture,
/// 4 where either is not added.
pub fn popup_picture_set(
	cx: &mut UiCx<'_>,
	id: WindowId,
	picture: Option<SpriteRef>,
	caption: Option<&[u8]>,
	picture_id: i32,
) -> u32 {
	if picture.is_none() {
		return 3;
	}
	let list = &mut ChoiceGridState::of_mut(&mut cx.ui.windows, id).pictures;
	list.picture = picture;
	list.text = None;
	list.kind = 0;
	if list.add(cx.es, picture_id as u32) != 0 {
		return 4;
	}
	let Some(caption) = caption else {
		return 0;
	};
	let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(id).rows;
	rows.name = Some(civ3_base::text::cstr::view(caption).to_vec());
	rows.unknown_20 = Word::Integer(0);
	rows.tag = 0;
	if rows.add(cx.es, picture_id) != 0 {
		4
	} else {
		0
	}
}

/// The grid made in `parent` at (x, y): laid out, its window made, a hit
/// region for each picture by its id, column by column, and its text
/// styles the part's: 3 without a parent, or the window's making's error.
pub fn choice_grid_attach(
	cx: &mut UiCx<'_>,
	id: WindowId,
	parent: Option<WindowId>,
	x: i32,
	y: i32,
	style: u32,
) -> u32 {
	let Some(parent_id) = parent else {
		return 3;
	};
	ChoiceGridState::layout(cx, id);
	let part = cx.ui.windows.part_mut::<ListBoxBase>(id);
	part.x = x;
	part.y = y;
	let mut style = style;
	if cx.ui.windows.window(parent_id).flags & 0x1000 == 0 {
		style |= 0x100000;
	}
	let part = cx.ui.windows.part::<ListBoxBase>(id);
	let (width, height) = (part.window_width, part.window_height);
	let error = Form::create(cx, id, x, y, width, height, None, style, parent, None, None);
	if error != 0 {
		return error;
	}
	let count = ChoiceGridState::of(&cx.ui.windows, id).pictures.list.count;
	cx.engine(|calls, ui| {
		let graphics = civ3_engine::pcx::SurfaceOwner::es(calls).jgl;
		let regions = &mut ChoiceGridState::of_mut(&mut ui.windows, id).regions;
		region_map_reset(regions, graphics, calls, count as u32);
	});
	let state = ChoiceGridState::of(&cx.ui.windows, id);
	let (cell_width, cell_height) = (state.cell_width, state.cell_height);
	let part = cx.ui.windows.part::<ListBoxBase>(id);
	let (row_height, columns, column_rows, gap, column_width) = (
		part.row_height,
		part.columns,
		part.column_rows,
		part.gap,
		part.column_width,
	);
	let (mut left, mut right) = (0, cell_width);
	let mut top = wrapping_abs(row_height - cell_height) >> 1;
	let mut bottom = row_height + top;
	seek(cx, id, -1);
	let at_end = |cx: &UiCx<'_>| {
		let list = &ChoiceGridState::of(&cx.ui.windows, id).pictures.list;
		list.index == list.count - 1
	};
	for _ in 0..columns {
		for _ in 0..column_rows {
			let mut picture_id = 0;
			let list = &mut ChoiceGridState::of_mut(&mut cx.ui.windows, id)
				.pictures
				.list;
			if list.first.is_some() {
				list.advance(&cx.es.picture_nodes);
				picture_id = cx.es.picture_nodes[list.cursor.expect("a circle")].id;
			}
			let regions = &mut ChoiceGridState::of_mut(&mut cx.ui.windows, id).regions;
			region_map_add(
				cx.es,
				regions,
				picture_id,
				0,
				left,
				top,
				right - left,
				bottom - top,
				None,
			);
			top += row_height;
			bottom += row_height;
			if at_end(cx) {
				break;
			}
		}
		if at_end(cx) {
			break;
		}
		// The original resets the bottom to the cell's height, not the
		// top's and a row's.
		bottom = cell_height;
		top = wrapping_abs(row_height - bottom) >> 1;
		let step = gap + column_width;
		left += step;
		right += step;
	}
	styles_from_part(cx, id);
	0
}

/// The list part's slot 4, which the original's thunk reaches from the
/// part's entry.
pub fn choice_grid_attach_thunk(
	cx: &mut UiCx<'_>,
	entry: WindowId,
	parent: Option<WindowId>,
	x: i32,
	y: i32,
	style: u32,
) -> u32 {
	choice_grid_attach(cx, entry, parent, x, y, style)
}

impl ChoiceGrid {
	/// The constructor: its form, its list part, its state, then its
	/// vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		list_part_construct(cx, id);
		ChoiceGridState::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(CHOICE_GRID_FORM_VTABLE),
			civ3_base::vtable!(CHOICE_GRID_SURFACE_VTABLE),
		);
		cx.ui.windows.part_mut::<ListBoxBase>(id).vtable =
			civ3_base::vtable!(CHOICE_GRID_PART_VTABLE);
	}

	/// The destructor: its vtables, its state's destructor, then its list
	/// part's and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(CHOICE_GRID_FORM_VTABLE),
			civ3_base::vtable!(CHOICE_GRID_SURFACE_VTABLE),
		);
		cx.ui.windows.part_mut::<ListBoxBase>(id).vtable =
			civ3_base::vtable!(CHOICE_GRID_PART_VTABLE);
		ChoiceGridState::destruct(cx, id);
		list_part_destruct(cx, id);
		Form::destruct(cx, id);
	}
}
