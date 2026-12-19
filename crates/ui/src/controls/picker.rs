//! The picker's methods (its parent, its field's and button's show and
//! hide, the id of its current choice, its draw, placing, opening, choosing
//! and making), the default sprites of every picker's field and button, its
//! field's, popup's and drop list's constructors and destructors, and its
//! choices' slot 0x74.
//!
//! A picker is an entry of the interface's arena of pickers (its handle a
//! `ComboBoxRef`); its popup, field, button and drop list are windows of
//! their own, whose handles it holds.

use civ3_base::Vtable;
use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::{Buffer, BufferClass};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;
use civ3_engine::timer::Word;
use civ3_engine::ui::map::regions::rect_contains;
use civ3_engine::ui::name_list::NameList;
use civ3_game::audio_policy::play_civ_sound;

use crate::civilopedia::Civilopedia;
use crate::controls::list_box::list_part_set_fonts;
use crate::controls::list_part::list_part_set_allocation;
use crate::controls::picker_classes;
use crate::controls::{BaseButton, FlatButton};
use crate::dispatch;
use crate::drop_list::ComboBoxListBox;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::window_helpers::{surface_bounds, surface_height, surface_width};
use crate::list_box::{ListBox, ListBoxBase};
use crate::picker::{ComboBox, ComboBoxListPopup, ComboBoxRef, ComboBoxTopBar};
use crate::popup::{BasePopup, Dialogs};
use crate::state::UiCx;

/// The picker's base.
fn base<'a>(cx: &'a UiCx<'_>, picker: ComboBoxRef) -> &'a ComboBox {
	&cx.ui.windows.pickers[picker].picker
}

fn base_mut<'a>(cx: &'a mut UiCx<'_>, picker: ComboBoxRef) -> &'a mut ComboBox {
	&mut cx.ui.windows.pickers[picker].picker
}

/// The window whose list part holds the picker's choices: its popup's
/// choices', or its drop list's.
pub(crate) fn rows_window(cx: &UiCx<'_>, picker: ComboBoxRef) -> WindowId {
	let p = base(cx, picker);
	if p.flags & ComboBox::WITH_POPUP != 0 {
		BasePopup::choices(cx, p.popup.id)
	} else {
		p.list_box.id
	}
}

/// The rows of the picker's list, and the engine's nodes and items beside
/// them.
fn rows<'a>(cx: &'a mut UiCx<'_>, picker: ComboBoxRef) -> (&'a mut NameList, &'a EngineState) {
	let window = rows_window(cx, picker);
	(
		&mut cx.ui.windows.part_mut::<ListBoxBase>(window).rows,
		&*cx.es,
	)
}

/// The id of the node at the list's cursor.
fn cursor_id(cx: &mut UiCx<'_>, picker: ComboBoxRef) -> i32 {
	let (list, es) = rows(cx, picker);
	let node = list
		.list
		.cursor
		.expect("a list with nodes has its cursor on one");
	es.name_nodes[node].id
}

/// The cursor rests on the first row of `id`, or past the last one.
fn seek(cx: &mut UiCx<'_>, picker: ComboBoxRef, id: i32) -> bool {
	let (list, es) = rows(cx, picker);
	if list.list.first.is_none() {
		return false;
	}
	list.list.index = 0;
	list.list.cursor = list.list.first;
	for _ in 0..list.list.count {
		let node = list
			.list
			.cursor
			.expect("a list with nodes has its cursor on one");
		if es.name_nodes[node].id == id {
			return true;
		}
		list.list.index += 1;
		list.list.cursor = es.name_nodes[node].next;
	}
	false
}

/// The name of the row the list's cursor is on: none where the list has no
/// row, or the row no name.
fn cursor_name(cx: &mut UiCx<'_>, picker: ComboBoxRef) -> Option<Vec<u8>> {
	let (list, es) = rows(cx, picker);
	list.list.first?;
	let item = list.list.current(&es.name_nodes)?;
	es.name_items[item].name.clone()
}

/// A sprite's size, or none for no sprite.
fn sprite_size(cx: &UiCx<'_>, sprite: Option<SpriteRef>) -> (i32, i32) {
	sprite.map_or((0, 0), |sprite| {
		let s = &cx.es.sprites[sprite];
		(s.width, s.height)
	})
}

/// `sprite` drawn onto the form's surface at (x, y), without a palette: the
/// draw's result, or 0 for no sprite.
fn draw_sprite(
	cx: &mut UiCx<'_>,
	sprite: Option<SpriteRef>,
	form: WindowId,
	x: u32,
	y: u32,
) -> u32 {
	let Some(sprite) = sprite else {
		return 0;
	};
	cx.engine(|calls, ui| {
		calls.with_sprite(sprite, |calls, sprite| {
			let dest = &ui.windows.part::<GraphicWindow>(form).surface;
			sprite.draw(calls, Some(dest), x, y, None)
		})
	})
}

/// The field's styles: the text's colour and shadow, and the popups'
/// fourth font.
fn style_field(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
	let field = base(cx, picker).top_bar.id;
	let font = cx.ui.popup_fonts[3];
	let es = &*cx.es;
	let surface = &mut cx.ui.windows.part_mut::<GraphicWindow>(field).surface;
	surface.set_text_color(0x8000001f, 0xffffffff, 2, 2);
	surface.set_font(es, font, None, None, None);
}

impl ComboBox {
	/// The picker's constructor: its popup, its field, its button and its
	/// drop list, then its own fields, the parts given their picker.
	pub fn construct(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
		let (popup, field, button, drop) = {
			let p = base(cx, picker);
			(p.popup.id, p.top_bar.id, p.button.id, p.list_box.id)
		};
		ComboBoxListPopup::construct(cx, popup);
		ComboBoxTopBar::construct(cx, field);
		FlatButton::construct(cx, button);
		ComboBoxListBox::construct(cx, drop);
		let p = base_mut(cx, picker);
		p.vtable = civ3_base::vtable!(COMBO_BOX_VTABLE);
		p.enabled = 1;
		p.flags = 0;
		p.top_bar_sprites = [None; 3];
		p.button_sprites = [None; 3];
		cx.ui.windows.part_mut::<ComboBoxTopBar>(field).picker = Some(picker);
		cx.ui.windows.part_mut::<ComboBoxListBox>(drop).picker = Some(picker);
		cx.ui.windows.part_mut::<ComboBoxListPopup>(popup).picker = Some(picker);
		let p = base_mut(cx, picker);
		p.reserved_before_popup = 0;
		p.origin_x = 0;
		p.origin_y = 0;
		p.button_width = 0;
		p.drop_offset = 0;
		p.window = None;
		p.selected_id = -1;
		p.list_font = None;
		p.reserved_tail = 0;
	}

	/// Its destructor (0x00620a30): its field's cursor refreshed and its
	/// drop list emptied, then its members' destructors in the reverse of
	/// their construction.
	pub fn destruct(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
		base_mut(cx, picker).vtable = civ3_base::vtable!(COMBO_BOX_VTABLE);
		let (popup, field, button, drop) = {
			let p = base(cx, picker);
			(p.popup.id, p.top_bar.id, p.button.id, p.list_box.id)
		};
		GraphicWindow::close(cx, field);
		ListBox::close(cx, drop);
		ComboBoxListBox::destruct(cx, drop);
		FlatButton::destruct(cx, button);
		ComboBoxTopBar::destruct(cx, field);
		ComboBoxListPopup::destruct(cx, popup);
	}

	/// Its popup's parent, which makes it show its choices in the popup.
	pub fn set_list_overlap(
		cx: &mut UiCx<'_>,
		picker: ComboBoxRef,
		parent: Option<WindowId>,
	) -> Option<WindowId> {
		let p = base_mut(cx, picker);
		p.flags |= ComboBox::WITH_POPUP;
		p.list_overlap = parent;
		parent
	}

	/// Hide the top bar through its window's slot 8.
	pub fn hide(cx: &mut UiCx<'_>, picker: ComboBoxRef) -> u32 {
		let field = base(cx, picker).top_bar.id;
		dispatch::hide(cx, field)
	}

	/// Close the top bar's graphic window.
	pub fn close(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
		let field = base(cx, picker).top_bar.id;
		GraphicWindow::close(cx, field);
	}

	/// Its field's width, its jgl surface's (slot 0xd8), or 0 without one.
	pub fn width(cx: &mut UiCx<'_>, picker: ComboBoxRef) -> u32 {
		let field = base(cx, picker).top_bar.id;
		surface_width(cx, SurfaceAt::Form(field))
	}

	/// Its choices closed: its popup or its drop list's form. The original
	/// leaves the new flags in al.
	pub fn hide_list_box(cx: &mut UiCx<'_>, picker: ComboBoxRef) -> u32 {
		let p = base(cx, picker);
		let (with_popup, popup, drop) = (
			p.flags & ComboBox::WITH_POPUP != 0,
			p.popup.id,
			p.list_box.id,
		);
		if with_popup {
			dispatch::hide(cx, popup);
		} else {
			dispatch::hide(cx, drop);
		}
		let p = base_mut(cx, picker);
		let flags = p.flags & !ComboBox::OPEN;
		p.flags = flags;
		u32::from(flags)
	}

	/// The id of the row its list's cursor is on, or 0 for an empty list.
	pub fn current_id(cx: &mut UiCx<'_>, picker: ComboBoxRef) -> i32 {
		if rows(cx, picker).0.list.first.is_none() {
			return 0;
		}
		cursor_id(cx, picker)
	}

	/// The name of the row its list's cursor is on. With its popup, the
	/// cursor is first put back on the first row of its own id (the
	/// choices' list may have moved it). None for an empty list, where the
	/// original reads address 4 through its null item (the game draws no
	/// picker without choices), or a row without a name.
	pub fn current_string(cx: &mut UiCx<'_>, picker: ComboBoxRef) -> Option<Vec<u8>> {
		if base(cx, picker).flags & ComboBox::WITH_POPUP != 0 {
			let id = ComboBox::current_id(cx, picker);
			seek(cx, picker, id);
		}
		cursor_name(cx, picker)
	}

	/// Its button shown and enabled, or hidden (its style's bit 8), and the
	/// picker's `enabled` set as `on`.
	pub fn enable(cx: &mut UiCx<'_>, picker: ComboBoxRef, on: u8) {
		let button = base(cx, picker).button.id;
		if on != 0 {
			cx.ui.windows.window_mut(button).style &= !0x8;
			dispatch::show(cx, button, 0);
		} else {
			cx.ui.windows.window_mut(button).style |= 0x8;
			dispatch::hide(cx, button);
		}
		base_mut(cx, picker).enabled = on;
	}

	/// Its draw (0x00621050): its chosen id from its list's cursor, its
	/// field's sprites, then its current choice's name in the field (at
	/// (4, 4) where centred, else in the field's area less the button's
	/// width), and the field blitted.
	pub fn update_top_bar_text(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
		let text = ComboBox::current_string(cx, picker);
		let chosen = ComboBox::current_id(cx, picker);
		base_mut(cx, picker).selected_id = chosen;
		ComboBox::draw_top_bar_sprites(cx, picker);
		if base(cx, picker).flags & ComboBox::DRAWS_BACKGROUND != 0 {
			style_field(cx, picker);
		}
		let (field, button, centred) = {
			let p = base(cx, picker);
			(p.top_bar.id, p.button.id, p.flags & ComboBox::CENTRED != 0)
		};
		let window = cx.ui.windows.window(field);
		let (left, top, right, bottom) = (
			window.area_left,
			window.area_top,
			window.area_right,
			window.area_bottom,
		);
		// The button's jgl surface's rectangle (its slot 0xd4); a button
		// without one, which the original reads at address 0, takes none of
		// the field's width.
		let rect = surface_bounds(cx, SurfaceAt::Form(button)).unwrap_or_default();
		let end = right + rect.left - rect.right;
		if let Some(text) = text {
			let length = civ3_base::text::until_nul(&text).len() as i32;
			let surface = SurfaceAt::Form(field);
			if centred {
				Buffer::draw_text(cx, surface, &text, 4, 4, length);
			} else {
				Buffer::draw_text_in(
					cx,
					surface,
					&text,
					0,
					0,
					(end - left) as u32,
					(bottom - top) as u32,
					length,
				);
			}
		}
		GraphicWindow::blit(cx, field);
	}

	/// Show the updated top bar (0x00621010) and the button
	/// where it is enabled. No caller reads what it leaves in eax.
	pub fn show(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
		ComboBox::update_top_bar_text(cx, picker);
		let (field, button, enabled) = {
			let p = base(cx, picker);
			(p.top_bar.id, p.button.id, p.enabled)
		};
		dispatch::show(cx, field, 0);
		if enabled != 0 {
			dispatch::show(cx, button, 0);
		}
	}

	/// Its field's sprites drawn (0x006217f0): the defaults where it has
	/// none, the left end at 0, the middle tiled where the field is wider
	/// than the two ends, and the right end at the field's right. A sprite
	/// it lacks (no defaults were read) draws nothing and has no size, where
	/// the original reads through a null pointer.
	pub fn draw_top_bar_sprites(cx: &mut UiCx<'_>, picker: ComboBoxRef) -> u32 {
		if base(cx, picker).top_bar_sprites[0].is_none() {
			let defaults = cx.ui.combo_default_top_bar_sprites;
			base_mut(cx, picker).top_bar_sprites = defaults;
		}
		let (field, sprites) = {
			let p = base(cx, picker);
			(p.top_bar.id, p.top_bar_sprites)
		};
		let surface = SurfaceAt::Form(field);
		draw_sprite(cx, sprites[0], field, 0, 0);
		let ends = sprite_size(cx, sprites[2]).0 + sprite_size(cx, sprites[0]).0;
		if surface_width(cx, surface) as i32 > ends
			&& let Some(middle) = sprites[1]
		{
			let height = cx.es.sprites[middle].height;
			let width = surface_width(cx, surface) as i32;
			cx.engine(|calls, ui| {
				calls.with_sprite(middle, |calls, sprite| {
					let s = &mut ui.windows.part_mut::<GraphicWindow>(field).surface;
					s.tile_sprite(
						calls,
						Some(sprite),
						0,
						0,
						2,
						0,
						(width - 4) as u32,
						height as u32,
					)
				})
			});
		}
		let width = surface_width(cx, surface) as i32;
		let right = sprite_size(cx, sprites[2]).0;
		draw_sprite(cx, sprites[2], field, (width - right) as u32, 0)
	}

	/// Its field's sprites set (0x00621790) from `sprites`: the field
	/// resized (slot 0xc) to its width by the left end's height, then
	/// drawn.
	pub fn set_top_bar_sprites(
		cx: &mut UiCx<'_>,
		picker: ComboBoxRef,
		sprites: [Option<SpriteRef>; 3],
	) -> u32 {
		base_mut(cx, picker).top_bar_sprites = sprites;
		let (field, first) = {
			let p = base(cx, picker);
			(p.top_bar.id, p.top_bar_sprites[0])
		};
		let height = sprite_size(cx, first).1;
		let width = surface_width(cx, SurfaceAt::Form(field)) as i32;
		dispatch::resize(cx, field, width, height, 0, 0);
		ComboBox::draw_top_bar_sprites(cx, picker)
	}

	/// Its button's sprites set (0x006218e0) from `sprites`: the button's
	/// images, the button moved to the field's right end, centred on its
	/// height, and drawn (slot 0x124) where the picker is enabled.
	pub fn set_button_sprites(
		cx: &mut UiCx<'_>,
		picker: ComboBoxRef,
		sprites: [Option<SpriteRef>; 3],
	) -> u32 {
		base_mut(cx, picker).button_sprites = sprites;
		let (field, button, enabled) = {
			let p = base(cx, picker);
			(p.top_bar.id, p.button.id, p.enabled)
		};
		cx.ui.windows.part_mut::<FlatButton>(button).images = sprites;
		let height = surface_height(cx, SurfaceAt::Form(field)) as i32;
		let (first_width, button_height) = sprite_size(cx, sprites[0]);
		let width = surface_width(cx, SurfaceAt::Form(field)) as i32;
		let result = Window::r#move(
			cx,
			button,
			(width - first_width - 4) as u32,
			((height - button_height) / 2) as u32,
		);
		if enabled == 0 {
			return result;
		}
		dispatch::redraw(cx, button);
		0
	}

	/// Its choices placed (0x00621170, `width` and `height` the button's
	/// and the drop list's height its creation gave): its popup under the
	/// field, on the screen, its right edge at the field's, or its drop
	/// list's form there, its list part's size, colours, border and font,
	/// and the picker drawn. 0.
	pub fn update_list_box_position_and_size(
		cx: &mut UiCx<'_>,
		picker: ComboBoxRef,
		width: u32,
		height: u32,
	) {
		let (field, popup, drop, window, flags, below, origin_x, list_font) = {
			let p = base(cx, picker);
			(
				p.top_bar.id,
				p.popup.id,
				p.list_box.id,
				p.window,
				p.flags,
				p.drop_offset,
				p.origin_x,
				p.list_font,
			)
		};
		// The caller passes the point at -4 and -8 through window_to_screen.
		let window_data = cx.ui.windows.window(field);
		let (mut left, mut bottom) = (window_data.area_left, window_data.area_bottom);
		if flags & ComboBox::WITH_POPUP != 0 {
			// Its creation gives it its window before it places it.
			if let Some(window) = window {
				Window::to_screen(cx, window, &mut left, &mut bottom);
			}
			let (x, y) = (left, bottom);
			let right = x + surface_width(cx, SurfaceAt::Form(field)) as i32;
			let choices = BasePopup::choices(cx, popup);
			let part = cx.ui.windows.part::<ListBoxBase>(choices);
			let own = part.window_width;
			let width = if own != 0 { own } else { part.width };
			BasePopup::set_position(cx, popup, right - width, y);
			ComboBox::update_top_bar_text(cx, picker);
			return;
		}
		Window::r#move(cx, drop, left as u32, (bottom + below) as u32);
		dispatch::resize(cx, drop, width as i32, (height - below as u32) as i32, 0, 0);
		let field_width = ComboBox::width(cx, picker) as i32;
		let w = cx.ui.windows.window(drop);
		let part_height = w.area_bottom - w.area_top;
		let part = cx.ui.windows.part_mut::<ListBoxBase>(drop);
		part.width = field_width;
		part.height = part_height;
		part.flags |= 3;
		part.gap = 0;
		let list = cx.ui.windows.part_mut::<ListBox>(drop);
		list.selected_frame_width = 0;
		list.selected_frame_dark = 0x80006e31u32 as i32;
		list.selected_frame_light = 0x80006e31u32 as i32;
		list.selected_text = 0x8000011fu32 as i32;
		Window::set_border(cx, drop, 0);
		let w = cx.ui.windows.window_mut(drop);
		w.background_sprite = None;
		w.background_color = 0x80000200;
		cx.ui.windows.part_mut::<ListBox>(drop).row_color = 0x80007fd1;
		let w = cx.ui.windows.window_mut(drop);
		w.frame_dark = 0x80000200;
		w.frame_light = 0x80000200;
		let field_bottom = cx.ui.windows.window(field).area_bottom;
		dispatch::attach_to(cx, drop, window, origin_x, field_bottom, 0);
		if let Some(font) = list_font {
			list_part_set_fonts(cx, drop, Some(font), None, None);
		}
		ListBox::update_changes(cx, drop);
		ComboBox::update_top_bar_text(cx, picker);
	}

	/// Its open (slot 0 of its vtable, 0x00621550): with its popup, its
	/// choice selected, its choices placed and the popup shown with the
	/// button its focus; else its drop list's form given its parent's focus
	/// (slot 0x130) and opened. Its flags get `open`; the drop list's path
	/// leaves them in al.
	pub fn show_list_box(cx: &mut UiCx<'_>, picker: ComboBoxRef) -> u32 {
		let p = base(cx, picker);
		let (with_popup, chosen, button_width, list_height, popup, button, drop) = (
			p.flags & ComboBox::WITH_POPUP != 0,
			p.selected_id,
			p.button_width,
			p.list_height,
			p.popup.id,
			p.button.id,
			p.list_box.id,
		);
		if with_popup {
			ComboBox::set_selected_id(cx, picker, chosen);
			ComboBox::update_list_box_position_and_size(
				cx,
				picker,
				button_width as u32,
				list_height as u32,
			);
			let flags = BasePopup::flags(cx, popup);
			BasePopup::set_flags(cx, popup, flags | 0x2210000);
			cx.ui.window_system.co_modal = Some(button);
			base_mut(cx, picker).flags |= ComboBox::OPEN;
			return BasePopup::exec(cx, popup, 0, None) as u32;
		}
		// A drop list is attached to the picker's window before its button
		// shows, so it has a parent.
		if let Some(parent) = cx.ui.windows.window(drop).parent {
			dispatch::set_dialog_focus(cx, parent, Some(drop));
		}
		let result = dispatch::show(cx, drop, 0);
		let p = base_mut(cx, picker);
		let flags = p.flags | ComboBox::OPEN;
		p.flags = flags;
		(result & !0xff) | u32::from(flags)
	}

	/// The open of the pickers that put it first in their vtables
	/// (0x0047d760): the replay screen's (replay_combo_box_vtable),
	/// linked_combo_box_vtable's of the city's production done and the research's
	/// choice, and that at 0x00666e50: the click's sound, then the picker's
	/// own open.
	pub fn show_list_box_with_sound(cx: &mut UiCx<'_>, picker: ComboBoxRef) -> u32 {
		play_civ_sound(&mut cx.rules(), 0x27);
		ComboBox::show_list_box(cx, picker)
	}

	/// The choice of `id` (0x00621610), -1 none: the cursor of its list put
	/// on it where its field is shown, and the picker drawn.
	pub fn set_selected_id(cx: &mut UiCx<'_>, picker: ComboBoxRef, id: i32) {
		if id == -1 {
			return;
		}
		base_mut(cx, picker).selected_id = id;
		let field = base(cx, picker).top_bar.id;
		if Window::shown(cx, field) == 0 {
			return;
		}
		seek(cx, picker, id);
		ComboBox::update_top_bar_text(cx, picker);
	}

	/// A choice added (0x00621c50): to its popup's choices, which are first
	/// emptied where its popup has no choices yet (flag 2); or to its drop
	/// list, emptied first and given no allocation where it has no rows.
	pub fn add_item(cx: &mut UiCx<'_>, picker: ComboBoxRef, text: Option<&[u8]>, id: i32) -> i32 {
		let p = base(cx, picker);
		let (with_popup, popup, drop) = (
			p.flags & ComboBox::WITH_POPUP != 0,
			p.popup.id,
			p.list_box.id,
		);
		if with_popup {
			if BasePopup::flags(cx, popup) & 2 == 0 {
				BasePopup::clear_choices(cx, popup, 2, 0);
			}
			let choices = BasePopup::choices(cx, popup);
			return Dialogs::add_choice(cx, choices, text, id);
		}
		if cx.ui.windows.part::<ListBoxBase>(drop).rows.list.count == 0 {
			ListBox::close(cx, drop);
			list_part_set_allocation(cx, drop, 0);
		}
		ListBox::add_item(cx, drop, text, id, 0)
	}

	/// Its creation (0x00620c80): at (x, y), `width` wide and as high as
	/// its field's left sprite, in `parent`, with its flags (1
	/// draws_background, 2 with_popup, 4 centred): its field's window, style
	/// and sprites, its button's sprites (the defaults', or a 25 by 25
	/// button without), its button made at the field's right end and
	/// closed, its choices placed, and its drop list's colours and border. 7
	/// where it has no field sprite at all, the field's window's error, or 0.
	#[allow(clippy::too_many_arguments)]
	pub fn init(
		cx: &mut UiCx<'_>,
		picker: ComboBoxRef,
		x: i32,
		y: i32,
		width: i32,
		height: u32,
		parent: Option<WindowId>,
		how: u32,
	) -> u32 {
		let mut flags = base(cx, picker).flags;
		flags = if how & 1 != 0 {
			flags | ComboBox::DRAWS_BACKGROUND
		} else {
			flags & !ComboBox::DRAWS_BACKGROUND
		};
		flags = if how & 2 != 0 {
			flags | ComboBox::WITH_POPUP
		} else {
			flags & !ComboBox::WITH_POPUP
		};
		if how & 4 != 0 {
			flags |= ComboBox::CENTRED;
		}
		base_mut(cx, picker).flags = flags;
		let defaults = cx.ui.combo_default_top_bar_sprites;
		let Some(first) = defaults[0].or(base(cx, picker).top_bar_sprites[0]) else {
			return 7;
		};
		let (field, button, drop) = {
			let p = base(cx, picker);
			(p.top_bar.id, p.button.id, p.list_box.id)
		};
		// GraphicWindow::set_rect may update the rectangle before this code reads it
		// again.
		let mut rect = UiRect {
			left: x,
			top: y,
			right: x + width,
			bottom: y + cx.es.sprites[first].height,
		};
		let error =
			GraphicWindow::set_rect(cx, field, Some(&mut rect), None, 0xa0, parent, None, None);
		if error != 0 {
			return error;
		}
		if base(cx, picker).flags & ComboBox::DRAWS_BACKGROUND != 0 {
			style_field(cx, picker);
		}
		if defaults[0].is_some() {
			ComboBox::set_top_bar_sprites(cx, picker, defaults);
		}
		let button_defaults = cx.ui.combo_default_button_sprites;
		let own = base(cx, picker).button_sprites;
		let from = if own[0].is_some() {
			own
		} else {
			button_defaults
		};
		let (button_width, button_height) = match from[0] {
			Some(sprite) => {
				let s = &cx.es.sprites[sprite];
				let size = (s.trimmed_width, s.height);
				cx.ui.windows.part_mut::<FlatButton>(button).images = from;
				size
			}
			None => (25, 25),
		};
		if base(cx, picker).flags & ComboBox::DRAWS_BACKGROUND != 0 {
			cx.ui.windows.part_mut::<ComboBoxTopBar>(field).text_area = UiRect {
				left: 0,
				top: 0,
				right: rect.right - button_width - rect.left,
				bottom: rect.bottom - rect.top,
			};
		}
		let bx = surface_width(cx, SurfaceAt::Form(field)) as i32 - button_width + 5;
		let by = (surface_height(cx, SurfaceAt::Form(field)) as i32 - button_height) / 2;
		FlatButton::create_button(
			cx,
			button,
			None,
			1,
			bx,
			by,
			button_width + 5,
			button_height,
			Some(field),
			0,
		);
		let own = base(cx, picker).button_sprites;
		if own[0].is_some() {
			ComboBox::set_button_sprites(cx, picker, own);
		} else if button_defaults[0].is_some() {
			cx.ui.windows.part_mut::<FlatButton>(button).images = button_defaults;
			ComboBox::set_button_sprites(cx, picker, button_defaults);
		}
		dispatch::hide(cx, button);
		let p = base_mut(cx, picker);
		p.origin_x = x;
		p.origin_y = y;
		p.drop_offset = button_height;
		p.button_width = button_width;
		p.list_height = height as i32;
		p.window = parent;
		ComboBox::update_list_box_position_and_size(cx, picker, button_width as u32, height);
		if base(cx, picker).flags & ComboBox::WITH_POPUP != 0 {
			let popup = base(cx, picker).popup.id;
			let choices = BasePopup::choices(cx, popup);
			cx.ui.windows.part_mut::<ListBox>(choices).look |= 1;
		}
		let list = cx.ui.windows.part_mut::<ListBox>(drop);
		list.selected_frame_width = 1;
		list.selected_frame_dark = 0x800056b2u32 as i32;
		list.selected_frame_light = 0x800056b2u32 as i32;
		list.selected_text = 0x800000c5u32 as i32;
		Window::set_border(cx, drop, 1);
		cx.ui.windows.window_mut(drop).background_sprite = None;
		let list = cx.ui.windows.part_mut::<ListBox>(drop);
		list.row_color = 0x80007eed;
		list.look |= 1;
		0
	}
}

/// Each default sprite deleted (the front end made them on the heap and
/// handed them over) and forgotten.
fn free_defaults(es: &mut EngineState, defaults: &mut [Option<SpriteRef>; 3]) {
	for slot in defaults.iter_mut() {
		if let Some(sprite) = slot.take() {
			let mut s = es
				.sprites
				.remove(sprite)
				.expect("a default sprite of the heap");
			s.destruct(es);
		}
	}
}

/// Every picker field's default sprites set from `sprites`. The original
/// returns the place after the three copied pointers, which no caller
/// reads.
pub fn combo_set_default_top_bar_sprites(cx: &mut UiCx<'_>, sprites: &[Option<SpriteRef>; 3]) {
	cx.ui.combo_default_top_bar_sprites = *sprites;
}

/// The height ComboBox::init gives a field: its default field sprite's,
/// or 0 before the defaults are set. New code with no original address,
/// for layouts that size a window around a picker before making it.
pub fn combo_top_bar_height(cx: &UiCx<'_>) -> i32 {
	cx.ui.combo_default_top_bar_sprites[0].map_or(0, |sprite| cx.es.sprites[sprite].height)
}

pub fn combo_delete_default_top_bar_sprites(cx: &mut UiCx<'_>) {
	free_defaults(cx.es, &mut cx.ui.combo_default_top_bar_sprites);
}

/// Every picker button's default sprites set from `sprites` (as
/// `combo_set_default_top_bar_sprites`).
pub fn combo_set_default_button_sprites(cx: &mut UiCx<'_>, sprites: &[Option<SpriteRef>; 3]) {
	cx.ui.combo_default_button_sprites = *sprites;
}

pub fn combo_delete_default_button_sprites(cx: &mut UiCx<'_>) {
	free_defaults(cx.es, &mut cx.ui.combo_default_button_sprites);
}

/// The name of the row of `id` in the picker's list (the text snippets'
/// choice of a picker's), the list's cursor left on it; none where no row
/// has it, the cursor then on the first row or past the last.
pub fn combo_item_string(cx: &mut UiCx<'_>, picker: ComboBoxRef, id: i32) -> Option<Vec<u8>> {
	if !seek(cx, picker, id) {
		return None;
	}
	cursor_name(cx, picker)
}

/// A window's vtables written: its window's and its form's surface's.
fn write_form_vtables(cx: &mut UiCx<'_>, id: WindowId, window: Vtable, surface: Vtable) {
	cx.ui.windows.window_mut(id).vtable = window;
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(id)
		.surface
		.buffer_vtable = BufferClass {
		vtable: surface,
		owner_window: Some(id),
	};
}

impl ComboBoxTopBar {
	/// The field's constructor (0x00621d30): the form's, then its vtables
	/// and fields.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		write_form_vtables(
			cx,
			id,
			civ3_base::vtable!(COMBO_BOX_TOP_BAR_VTABLE),
			civ3_base::vtable!(COMBO_BOX_TOP_BAR_SURFACE_VTABLE),
		);
		let field = cx.ui.windows.part_mut::<ComboBoxTopBar>(id);
		field.picker = None;
		field.text_area = UiRect::default();
	}

	/// Its destructor: its vtables back, then the form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		write_form_vtables(
			cx,
			id,
			civ3_base::vtable!(COMBO_BOX_TOP_BAR_VTABLE),
			civ3_base::vtable!(COMBO_BOX_TOP_BAR_SURFACE_VTABLE),
		);
		cx.ui.windows.part_mut::<ComboBoxTopBar>(id).picker = None;
		GraphicWindow::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: its deleting destructor,
	/// through the form's vtable.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		ComboBoxTopBar::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same through the surface's.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		ComboBoxTopBar::delete_instance(cx, id, free);
	}

	/// Its slot 0xd4 (0x00621db0), its button's press: the button's state at
	/// 0x614 cleared and drawn (slot 0x124), then its choices closed where
	/// they are open, else opened (the picker's slot 0). 0 without a picker.
	pub fn toggle(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		let Some(picker) = cx.ui.windows.part::<ComboBoxTopBar>(id).picker else {
			return 0;
		};
		let button = base(cx, picker).button.id;
		cx.ui.windows.part_mut::<BaseButton>(button).pressed = 0;
		dispatch::redraw(cx, button);
		if base(cx, picker).flags & ComboBox::OPEN != 0 {
			return ComboBox::hide_list_box(cx, picker);
		}
		picker_classes::open_choices(cx, picker)
	}

	/// Its press (slot 0x74, 0x00621e00) at (x, y): where the picker draws
	/// its background, its slot 4 with its choice where the point is in the
	/// field's own area (0 otherwise); else the field's slot 0xd4 with 1. 0
	/// without a picker.
	pub fn press(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		let Some(picker) = cx.ui.windows.part::<ComboBoxTopBar>(id).picker else {
			return 0;
		};
		if base(cx, picker).flags & ComboBox::DRAWS_BACKGROUND == 0 {
			return dispatch::on_button_clicked(cx, id, 1);
		}
		let area = cx.ui.windows.part::<ComboBoxTopBar>(id).text_area;
		if rect_contains(x, y, &area) {
			let chosen = base(cx, picker).selected_id;
			picker_classes::show_choice_help(cx, picker, chosen);
		}
		0
	}

	/// Its pointer's move (slot 0x68, 0x00621e60): where the picker draws
	/// its background, the hand cursor (0x7f89) set unless it already has
	/// it with nothing else held (+0x208, +0x214). The original leaves the
	/// picker in eax where it does not, and 0 where the cursor is kept.
	pub fn move_over(cx: &mut UiCx<'_>, id: WindowId) -> Word {
		let owner = cx
			.ui
			.windows
			.part::<ComboBoxTopBar>(id)
			.picker
			.expect("a picker's field has its picker");
		if base(cx, owner).flags & ComboBox::DRAWS_BACKGROUND == 0 {
			return Word::Object(owner.cast());
		}
		let window = cx.ui.windows.window(id);
		if window.cursor_handle.is_none()
			&& window.cursor_image.is_none()
			&& window.system_cursor == Window::HAND_CURSOR as u32
		{
			return Word::Integer(0);
		}
		Word::Integer(Window::set_cursor(cx, id, Window::HAND_CURSOR))
	}
}

impl ComboBoxListPopup {
	/// Its constructor: the popup's, then its vtables, and no picker.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		BasePopup::construct(cx, id);
		write_form_vtables(
			cx,
			id,
			civ3_base::vtable!(COMBO_BOX_LIST_POPUP_VTABLE),
			civ3_base::vtable!(COMBO_BOX_LIST_POPUP_SURFACE_VTABLE),
		);
		cx.ui.windows.part_mut::<ComboBoxListPopup>(id).picker = None;
	}

	/// Its destructor (0x00622010): its vtables back, no picker, then the
	/// popup's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		write_form_vtables(
			cx,
			id,
			civ3_base::vtable!(COMBO_BOX_LIST_POPUP_VTABLE),
			civ3_base::vtable!(COMBO_BOX_LIST_POPUP_SURFACE_VTABLE),
		);
		cx.ui.windows.part_mut::<ComboBoxListPopup>(id).picker = None;
		BasePopup::destruct(cx, id);
	}
}

impl ComboBoxListBox {
	/// Its constructor: the list box's, its vtables, and no picker.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		ListBox::construct(cx, id);
		write_form_vtables(
			cx,
			id,
			civ3_base::vtable!(COMBO_BOX_LIST_BOX_FORM_VTABLE),
			civ3_base::vtable!(COMBO_BOX_LIST_BOX_SURFACE_VTABLE),
		);
		cx.ui.windows.part_mut::<ListBoxBase>(id).vtable =
			civ3_base::vtable!(COMBO_BOX_LIST_BOX_PART_VTABLE);
		let list = cx.ui.windows.part_mut::<ComboBoxListBox>(id);
		list.list_box.vtable = civ3_base::vtable!(COMBO_BOX_LIST_BOX_VTABLE);
		list.picker = None;
	}
}

/// The popup's and the drop list's slot 0x74, a choice made: the picker
/// drawn and its slot 8, then its choices closed (the original reads the
/// picker unchecked for the close; only a picker makes the popup and the
/// drop list, which it gives itself, so neither is without one).
fn chosen(cx: &mut UiCx<'_>, owner: Option<ComboBoxRef>) -> u32 {
	let Some(owner) = owner else {
		return 0;
	};
	ComboBox::update_top_bar_text(cx, owner);
	picker_classes::choice_changed(cx, owner);
	ComboBox::hide_list_box(cx, owner)
}

/// The popup's slot 0x74 (0x00621f40, `this` the popup).
pub fn picker_popup_chosen(cx: &mut UiCx<'_>, popup: WindowId) -> u32 {
	let owner = cx.ui.windows.part::<ComboBoxListPopup>(popup).picker;
	chosen(cx, owner)
}

/// The drop list's form's slot 0x74 (0x00621f10, `this` the form, its
/// picker 8 below; its vtable's thunk 0x006222b0 takes the vtordisp before
/// the form off first).
pub fn drop_list_form_chosen(cx: &mut UiCx<'_>, form: WindowId) -> u32 {
	let owner = cx.ui.windows.part::<ComboBoxListBox>(form).picker;
	chosen(cx, owner)
}

/// Its popup's deleting destructor (0x006221d0 through the form's vtable,
/// 0x006221f0 through the surface's).
pub fn picker_popup_delete(cx: &mut UiCx<'_>, popup: WindowId, free: bool) {
	ComboBoxListPopup::destruct(cx, popup);
	if free {
		cx.ui.windows.free(cx.es, popup);
	}
}

/// The picker base's default slots after its destructor: a choice opens
/// its entry's page of the Civilopedia.
pub fn picker_show_civilopedia(cx: &mut UiCx<'_>, id: i32) {
	let civilopedia = cx.ui.civilopedia.id;
	Civilopedia::view_entry(cx, civilopedia, id, true);
}

/// And a hover plays the click.
pub fn picker_click_sound(cx: &mut UiCx<'_>) {
	play_civ_sound(&mut cx.rules(), 0xf);
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::picker::ComboBoxClass;
	use crate::state::InterfaceState;
	use crate::windows::ClassId;
	use civ3_engine::flc::Sprite;
	use civ3_game::state::GameState;

	fn states() -> (Box<GameState>, Box<EngineState>, Box<InterfaceState>) {
		let mut es = Box::new(EngineState::new());
		let gs = GameState::new(&mut es);
		let ui = Box::new(InterfaceState::new(&mut es));
		(gs, es, ui)
	}

	/// A picker made zero-filled in the arena, its parts given it as its
	/// constructor gives them.
	fn made(cx: &mut UiCx<'_>, class: ComboBoxClass) -> ComboBoxRef {
		let picker = cx.ui.windows.make_picker(cx.es, class);
		let p = base(cx, picker);
		let (field, drop, popup) = (p.top_bar.id, p.list_box.id, p.popup.id);
		cx.ui.windows.part_mut::<ComboBoxTopBar>(field).picker = Some(picker);
		cx.ui.windows.part_mut::<ComboBoxListBox>(drop).picker = Some(picker);
		cx.ui.windows.part_mut::<ComboBoxListPopup>(popup).picker = Some(picker);
		picker
	}

	#[test]
	fn a_picker_holds_its_windows_and_frees_them() {
		let (mut gs, mut es, mut ui) = states();
		let mut cx = UiCx::new(&mut gs, &mut es, &mut ui);
		let picker = made(&mut cx, ComboBoxClass::ComboBox);
		let p = base(&cx, picker).clone();
		assert_eq!(cx.ui.windows.class(p.popup.id), ClassId::ComboBoxListPopup);
		assert_eq!(cx.ui.windows.class(p.top_bar.id), ClassId::ComboBoxTopBar);
		assert_eq!(cx.ui.windows.class(p.button.id), ClassId::FlatButton);
		assert_eq!(cx.ui.windows.class(p.list_box.id), ClassId::ComboBoxListBox);
		cx.ui.windows.free_picker(cx.es, picker);
		assert!(!cx.ui.windows.pickers.contains(picker));
		for window in [p.popup.id, p.top_bar.id, p.button.id, p.list_box.id] {
			assert!(!cx.ui.windows.contains(window));
		}
	}

	#[test]
	fn the_defaults_are_set_measured_and_freed() {
		let (mut gs, mut es, mut ui) = states();
		let mut cx = UiCx::new(&mut gs, &mut es, &mut ui);
		assert_eq!(combo_top_bar_height(&cx), 0);
		let sprites: [Option<SpriteRef>; 3] = std::array::from_fn(|k| {
			Some(cx.es.sprites.insert(Sprite {
				height: 20 + k as i32,
				..Sprite::new()
			}))
		});
		let button = cx.es.sprites.insert(Sprite::new());
		combo_set_default_top_bar_sprites(&mut cx, &sprites);
		combo_set_default_button_sprites(&mut cx, &[Some(button), None, None]);
		assert_eq!(combo_top_bar_height(&cx), 20);
		combo_delete_default_button_sprites(&mut cx);
		assert_eq!(cx.ui.combo_default_button_sprites, [None; 3]);
		assert!(!cx.es.sprites.contains(button));
		assert!(cx.es.sprites.contains(sprites[0].unwrap()));
		combo_delete_default_top_bar_sprites(&mut cx);
		assert!(!cx.es.sprites.contains(sprites[2].unwrap()));
		assert_eq!(cx.ui.combo_default_top_bar_sprites, [None; 3]);
		assert_eq!(combo_top_bar_height(&cx), 0);
	}

	#[test]
	fn a_drop_lists_rows_are_read_at_its_cursor() {
		let (mut gs, mut es, mut ui) = states();
		let mut cx = UiCx::new(&mut gs, &mut es, &mut ui);
		let picker = made(&mut cx, ComboBoxClass::ComboBox);
		let drop = base(&cx, picker).list_box.id;
		// No rows: no id, no text.
		assert_eq!(ComboBox::current_id(&mut cx, picker), 0);
		assert_eq!(ComboBox::current_string(&mut cx, picker), None);
		assert_eq!(combo_item_string(&mut cx, picker, 1), None);
		for (name, id) in [(&b"alpha"[..], 10), (b"beta", 11), (b"gamma", 12)] {
			let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(drop).rows;
			rows.add_named(cx.es, name, id, 0, 1);
		}
		assert_eq!(
			combo_item_string(&mut cx, picker, 11).as_deref(),
			Some(&b"beta"[..])
		);
		assert_eq!(cx.ui.windows.part::<ListBoxBase>(drop).rows.list.index, 1);
		assert_eq!(ComboBox::current_id(&mut cx, picker), 11);
		assert_eq!(
			ComboBox::current_string(&mut cx, picker).as_deref(),
			Some(&b"beta"[..])
		);
		// None has it: the cursor goes round to the first, its index past
		// the last.
		assert_eq!(combo_item_string(&mut cx, picker, 99), None);
		assert_eq!(cx.ui.windows.part::<ListBoxBase>(drop).rows.list.index, 3);
		assert_eq!(ComboBox::current_id(&mut cx, picker), 10);
	}

	#[test]
	fn the_field_reads_its_picker() {
		let (mut gs, mut es, mut ui) = states();
		let mut cx = UiCx::new(&mut gs, &mut es, &mut ui);
		let picker = made(&mut cx, ComboBoxClass::ComboBox);
		let field = base(&cx, picker).top_bar.id;
		assert_eq!(
			ComboBox::set_list_overlap(&mut cx, picker, Some(field)),
			Some(field)
		);
		assert_eq!(base(&cx, picker).flags, ComboBox::WITH_POPUP);
		base_mut(&mut cx, picker).flags = 0;
		// Without its background the move answers the picker.
		assert_eq!(
			ComboBoxTopBar::move_over(&mut cx, field),
			Word::Object(picker.cast())
		);
		// With it, the arrow already shown keeps it, answering 0.
		base_mut(&mut cx, picker).flags = ComboBox::DRAWS_BACKGROUND;
		cx.ui.windows.window_mut(field).system_cursor = Window::HAND_CURSOR as u32;
		assert_eq!(ComboBoxTopBar::move_over(&mut cx, field), Word::Integer(0));
		// A press outside the field's own area answers 0.
		cx.ui.windows.part_mut::<ComboBoxTopBar>(field).text_area = UiRect {
			left: 0,
			top: 0,
			right: 10,
			bottom: 10,
		};
		assert_eq!(ComboBoxTopBar::press(&mut cx, field, 10, 5), 0);
		// A field without a picker answers 0 to its press and button.
		cx.ui.windows.part_mut::<ComboBoxTopBar>(field).picker = None;
		assert_eq!(ComboBoxTopBar::press(&mut cx, field, 5, 5), 0);
		assert_eq!(ComboBoxTopBar::toggle(&mut cx, field), 0);
	}
}
