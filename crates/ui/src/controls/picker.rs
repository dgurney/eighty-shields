//! The picker's methods (its parent, its field's and button's show and
//! hide, the id of its current choice, its draw, placing, opening, choosing
//! and making), the default sprites of every picker's field and button, its
//! field's, popup's and drop list's constructors and destructors, and its
//! choices' slot 0x74.
//!
//! A picker is an entry of the interface's arena of pickers (its handle a
//! `PickerRef`); its popup, field, button and drop list are windows of
//! their own, whose handles it holds.

use civ3_base::Vtable;
use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::{Surface, SurfaceClass};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;
use civ3_engine::timer::Word;
use civ3_engine::ui::name_list::NameList;
use civ3_game::audio_policy::play_sound_effect;

use crate::civilopedia::Civilopedia;
use crate::controls::list_box::list_part_set_fonts;
use crate::controls::list_part::list_part_set_allocation;
use crate::controls::picker_classes;
use crate::controls::{Button, Control};
use crate::dispatch;
use crate::drop_list::DropList;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::window_helpers::{surface_bounds, surface_height, surface_width};
use crate::list_box::{ListBox, ListBoxBase};
use crate::picker::{Picker, PickerField, PickerPopup, PickerRef};
use crate::popup::{Popup, PopupChoices};
use crate::state::UiCx;

/// The picker's base.
fn base<'a>(cx: &'a UiCx<'_>, picker: PickerRef) -> &'a Picker {
	&cx.ui.windows.pickers[picker].picker
}

fn base_mut<'a>(cx: &'a mut UiCx<'_>, picker: PickerRef) -> &'a mut Picker {
	&mut cx.ui.windows.pickers[picker].picker
}

/// The window whose list part holds the picker's choices: its popup's
/// choices', or its drop list's.
fn rows_window(cx: &UiCx<'_>, picker: PickerRef) -> WindowId {
	let p = base(cx, picker);
	if p.flags & Picker::with_popup != 0 {
		Popup::choices(cx, p.popup.id)
	} else {
		p.drop_list.id
	}
}

/// The rows of the picker's list, and the engine's nodes and items beside
/// them.
fn rows<'a>(cx: &'a mut UiCx<'_>, picker: PickerRef) -> (&'a mut NameList, &'a EngineState) {
	let window = rows_window(cx, picker);
	(
		&mut cx.ui.windows.part_mut::<ListBoxBase>(window).rows,
		&*cx.es,
	)
}

/// The id of the node at the list's cursor.
fn cursor_id(cx: &mut UiCx<'_>, picker: PickerRef) -> i32 {
	let (list, es) = rows(cx, picker);
	let node = list
		.list
		.cursor
		.expect("a list with nodes has its cursor on one");
	es.name_nodes[node].id
}

/// The cursor rests on the first row of `id`, or past the last one.
fn seek(cx: &mut UiCx<'_>, picker: PickerRef, id: i32) -> bool {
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
fn cursor_name(cx: &mut UiCx<'_>, picker: PickerRef) -> Option<Vec<u8>> {
	let (list, es) = rows(cx, picker);
	list.list.first?;
	let item = list.list.current(&es.name_nodes)?;
	es.name_items[item].name.clone()
}

/// A sprite's size, or none for no sprite.
fn sprite_size(cx: &UiCx<'_>, sprite: Option<SpriteRef>) -> (i32, i32) {
	match sprite {
		Some(sprite) => {
			let s = &cx.es.sprites[sprite];
			(s.width, s.height)
		}
		None => (0, 0),
	}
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
			let dest = &ui.windows.part::<Form>(form).surface;
			sprite.draw(calls, Some(dest), x, y, None)
		})
	})
}

/// The field's styles: the text's colour and shadow, and the popups'
/// fourth font.
fn style_field(cx: &mut UiCx<'_>, picker: PickerRef) {
	let field = base(cx, picker).field.id;
	let font = cx.ui.popup_fonts[3];
	let es = &*cx.es;
	let surface = &mut cx.ui.windows.part_mut::<Form>(field).surface;
	surface.set_style0(0x8000001f, 0xffffffff, 2, 2);
	surface.set_font(es, font, None, None, None);
}

impl Picker {
	/// The picker's constructor: its popup, its field, its button and its
	/// drop list, then its own fields, the parts given their picker.
	pub fn construct(cx: &mut UiCx<'_>, picker: PickerRef) {
		let (popup, field, button, drop) = {
			let p = base(cx, picker);
			(p.popup.id, p.field.id, p.button.id, p.drop_list.id)
		};
		PickerPopup::construct(cx, popup);
		PickerField::construct(cx, field);
		Button::construct(cx, button);
		DropList::construct(cx, drop);
		let p = base_mut(cx, picker);
		p.vtable = civ3_base::vtable!(engine_picker_vtable);
		p.enabled = 1;
		p.flags = 0;
		p.field_sprites = [None; 3];
		p.button_sprites = [None; 3];
		cx.ui.windows.part_mut::<PickerField>(field).picker = Some(picker);
		cx.ui.windows.part_mut::<DropList>(drop).picker = Some(picker);
		cx.ui.windows.part_mut::<PickerPopup>(popup).picker = Some(picker);
		let p = base_mut(cx, picker);
		p.unknown_20 = 0;
		p.origin_x = 0;
		p.origin_y = 0;
		p.button_width = 0;
		p.drop_offset = 0;
		p.window = None;
		p.chosen = -1;
		p.list_font = None;
		p.unknown_34b8 = 0;
	}

	/// Its destructor (0x00620a30): its field's cursor refreshed and its
	/// drop list emptied, then its members' destructors in the reverse of
	/// their construction.
	pub fn destruct(cx: &mut UiCx<'_>, picker: PickerRef) {
		base_mut(cx, picker).vtable = civ3_base::vtable!(engine_picker_vtable);
		let (popup, field, button, drop) = {
			let p = base(cx, picker);
			(p.popup.id, p.field.id, p.button.id, p.drop_list.id)
		};
		Form::reset_form(cx, field);
		ListBox::clear(cx, drop);
		DropList::destruct(cx, drop);
		Button::destruct(cx, button);
		PickerField::destruct(cx, field);
		PickerPopup::destruct(cx, popup);
	}

	/// Its popup's parent, which makes it show its choices in the popup.
	pub fn set_parent(
		cx: &mut UiCx<'_>,
		picker: PickerRef,
		parent: Option<WindowId>,
	) -> Option<WindowId> {
		let p = base_mut(cx, picker);
		p.flags |= Picker::with_popup;
		p.parent = parent;
		parent
	}

	/// Its field closed (the field's slot 8); the close's result.
	pub fn close_field(cx: &mut UiCx<'_>, picker: PickerRef) -> u32 {
		let field = base(cx, picker).field.id;
		dispatch::close(cx, field)
	}

	/// Its field's cursor refreshed; the refresh's result.
	pub fn refresh_field(cx: &mut UiCx<'_>, picker: PickerRef) -> u32 {
		let field = base(cx, picker).field.id;
		Form::reset_form(cx, field)
	}

	/// Its field's width, its jgl surface's (slot 0xd8), or 0 without one.
	pub fn field_width(cx: &mut UiCx<'_>, picker: PickerRef) -> u32 {
		let field = base(cx, picker).field.id;
		surface_width(cx, SurfaceAt::Form(field))
	}

	/// Its choices closed: its popup or its drop list's form. The original
	/// leaves the new flags in al.
	pub fn close(cx: &mut UiCx<'_>, picker: PickerRef) -> u32 {
		let p = base(cx, picker);
		let (with_popup, popup, drop) = (
			p.flags & Picker::with_popup != 0,
			p.popup.id,
			p.drop_list.id,
		);
		if with_popup {
			dispatch::close(cx, popup);
		} else {
			dispatch::close(cx, drop);
		}
		let p = base_mut(cx, picker);
		let flags = p.flags & !Picker::open;
		p.flags = flags;
		u32::from(flags)
	}

	/// The id of the row its list's cursor is on, or 0 for an empty list.
	pub fn chosen_id(cx: &mut UiCx<'_>, picker: PickerRef) -> i32 {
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
	pub fn selected_text(cx: &mut UiCx<'_>, picker: PickerRef) -> Option<Vec<u8>> {
		if base(cx, picker).flags & Picker::with_popup != 0 {
			let id = Picker::chosen_id(cx, picker);
			let (list, es) = rows(cx, picker);
			if list.list.first.is_some() {
				list.list.index = 0;
				list.list.cursor = list.list.first;
				let mut k = 0;
				while k < list.list.count {
					let node = list
						.list
						.cursor
						.expect("a list with nodes has its cursor on one");
					if es.name_nodes[node].id == id {
						break;
					}
					list.list.index += 1;
					list.list.cursor = es.name_nodes[node].next;
					k += 1;
				}
			}
		}
		cursor_name(cx, picker)
	}

	/// Its button shown and enabled, or hidden (its style's bit 8), and the
	/// picker's `enabled` set as `on`.
	pub fn enable(cx: &mut UiCx<'_>, picker: PickerRef, on: u8) -> u32 {
		let button = base(cx, picker).button.id;
		if on != 0 {
			cx.ui.windows.window_mut(button).style &= !0x8;
			dispatch::open(cx, button, 0);
		} else {
			cx.ui.windows.window_mut(button).style |= 0x8;
			dispatch::close(cx, button);
		}
		base_mut(cx, picker).enabled = on;
		0
	}

	/// Its draw (0x00621050): its chosen id from its list's cursor, its
	/// field's sprites, then its current choice's name in the field (at
	/// (4, 4) where centred, else in the field's area less the button's
	/// width), and the field blitted.
	pub fn draw(cx: &mut UiCx<'_>, picker: PickerRef) -> u32 {
		let text = Picker::selected_text(cx, picker);
		let chosen = Picker::chosen_id(cx, picker);
		base_mut(cx, picker).chosen = chosen;
		Picker::draw_field(cx, picker);
		if base(cx, picker).flags & Picker::draws_background != 0 {
			style_field(cx, picker);
		}
		let (field, button, centred) = {
			let p = base(cx, picker);
			(p.field.id, p.button.id, p.flags & Picker::centred != 0)
		};
		let w = cx.ui.windows.window(field);
		let (left, top, right, bottom) = (w.area_left, w.area_top, w.area_right, w.area_bottom);
		// The button's jgl surface's rectangle (its slot 0xd4); a button
		// without one, which the original reads at address 0, takes none of
		// the field's width.
		let rect = surface_bounds(cx, SurfaceAt::Form(button)).unwrap_or_default();
		let end = right + rect.left - rect.right;
		if let Some(text) = text {
			let length = civ3_base::text::until_nul(&text).len() as i32;
			let surface = SurfaceAt::Form(field);
			if centred {
				Surface::draw_text(cx, surface, &text, 4, 4, length);
			} else {
				Surface::draw_text_in(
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
		Form::blit(cx, field);
		0
	}

	/// Its reset (0x00621010): drawn, its field opened, and its button
	/// where it is enabled. No caller reads what it leaves in eax.
	pub fn reset(cx: &mut UiCx<'_>, picker: PickerRef) {
		Picker::draw(cx, picker);
		let (field, button, enabled) = {
			let p = base(cx, picker);
			(p.field.id, p.button.id, p.enabled)
		};
		dispatch::open(cx, field, 0);
		if enabled != 0 {
			dispatch::open(cx, button, 0);
		}
	}

	/// Its field's sprites drawn (0x006217f0): the defaults where it has
	/// none, the left end at 0, the middle tiled where the field is wider
	/// than the two ends, and the right end at the field's right. A sprite
	/// it lacks (no defaults were read) draws nothing and has no size, where
	/// the original reads through a null pointer.
	pub fn draw_field(cx: &mut UiCx<'_>, picker: PickerRef) -> u32 {
		if base(cx, picker).field_sprites[0].is_none() {
			let defaults = cx.ui.picker_field_defaults;
			base_mut(cx, picker).field_sprites = defaults;
		}
		let (field, sprites) = {
			let p = base(cx, picker);
			(p.field.id, p.field_sprites)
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
					let s = &mut ui.windows.part_mut::<Form>(field).surface;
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
	pub fn set_field_sprites(
		cx: &mut UiCx<'_>,
		picker: PickerRef,
		sprites: [Option<SpriteRef>; 3],
	) -> u32 {
		base_mut(cx, picker).field_sprites = sprites;
		let (field, first) = {
			let p = base(cx, picker);
			(p.field.id, p.field_sprites[0])
		};
		let height = sprite_size(cx, first).1;
		let width = surface_width(cx, SurfaceAt::Form(field)) as i32;
		dispatch::resize(cx, field, width, height, 0, 0);
		Picker::draw_field(cx, picker)
	}

	/// Its button's sprites set (0x006218e0) from `sprites`: the button's
	/// images, the button moved to the field's right end, centred on its
	/// height, and drawn (slot 0x124) where the picker is enabled.
	pub fn set_button_sprites(
		cx: &mut UiCx<'_>,
		picker: PickerRef,
		sprites: [Option<SpriteRef>; 3],
	) -> u32 {
		base_mut(cx, picker).button_sprites = sprites;
		let (field, button, enabled) = {
			let p = base(cx, picker);
			(p.field.id, p.button.id, p.enabled)
		};
		cx.ui.windows.part_mut::<Button>(button).images = sprites;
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
		dispatch::refresh(cx, button);
		0
	}

	/// Its choices placed (0x00621170, `width` and `height` the button's
	/// and the drop list's height its creation gave): its popup under the
	/// field, on the screen, its right edge at the field's, or its drop
	/// list's form there, its list part's size, colours, border and font,
	/// and the picker drawn. 0.
	pub fn place(cx: &mut UiCx<'_>, picker: PickerRef, width: u32, height: u32) -> u32 {
		let (field, popup, drop, window, flags, below, origin_x, list_font) = {
			let p = base(cx, picker);
			(
				p.field.id,
				p.popup.id,
				p.drop_list.id,
				p.window,
				p.flags,
				p.drop_offset,
				p.origin_x,
				p.list_font,
			)
		};
		// The caller passes the point at -4 and -8 through window_to_screen.
		let f = cx.ui.windows.window(field);
		let (mut left, mut bottom) = (f.area_left, f.area_bottom);
		if flags & Picker::with_popup != 0 {
			// Its creation gives it its window before it places it.
			if let Some(window) = window {
				Window::to_screen(cx, window, &mut left, &mut bottom);
			}
			let (x, y) = (left, bottom);
			let right = x + surface_width(cx, SurfaceAt::Form(field)) as i32;
			let choices = Popup::choices(cx, popup);
			let part = cx.ui.windows.part::<ListBoxBase>(choices);
			let own = part.window_width;
			let width = if own != 0 { own } else { part.width };
			Popup::set_position(cx, popup, right - width, y);
			Picker::draw(cx, picker);
			return 0;
		}
		Window::r#move(cx, drop, left as u32, (bottom + below) as u32);
		dispatch::resize(cx, drop, width as i32, (height - below as u32) as i32, 0, 0);
		let field_width = Picker::field_width(cx, picker) as i32;
		let w = cx.ui.windows.window(drop);
		let part_height = w.area_bottom - w.area_top;
		let part = cx.ui.windows.part_mut::<ListBoxBase>(drop);
		part.width = field_width;
		part.height = part_height;
		part.flags |= 3;
		part.gap = 0;
		let list = cx.ui.windows.part_mut::<ListBox>(drop);
		list.unknown_40 = 0;
		list.unknown_3c = 0x80006e31u32 as i32;
		list.unknown_38 = 0x80006e31u32 as i32;
		list.unknown_18 = 0x8000011fu32 as i32;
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
		ListBox::refresh_list(cx, drop);
		Picker::draw(cx, picker);
		0
	}

	/// Its open (slot 0 of its vtable, 0x00621550): with its popup, its
	/// choice selected, its choices placed and the popup shown with the
	/// button its focus; else its drop list's form given its parent's focus
	/// (slot 0x130) and opened. Its flags get `open`; the drop list's path
	/// leaves them in al.
	pub fn open_list(cx: &mut UiCx<'_>, picker: PickerRef) -> u32 {
		let p = base(cx, picker);
		let (with_popup, chosen, button_width, list_height, popup, button, drop) = (
			p.flags & Picker::with_popup != 0,
			p.chosen,
			p.button_width,
			p.list_height,
			p.popup.id,
			p.button.id,
			p.drop_list.id,
		);
		if with_popup {
			Picker::select(cx, picker, chosen);
			Picker::place(cx, picker, button_width as u32, list_height as u32);
			let flags = Popup::flags(cx, popup);
			Popup::set_flags(cx, popup, flags | 0x2210000);
			cx.ui.ui_defaults.modal_other = Some(button);
			base_mut(cx, picker).flags |= Picker::open;
			return Popup::show(cx, popup, 0, None) as u32;
		}
		// A drop list is attached to the picker's window before its button
		// shows, so it has a parent.
		if let Some(parent) = cx.ui.windows.window(drop).parent {
			dispatch::focus(cx, parent, Some(drop));
		}
		let result = dispatch::open(cx, drop, 0);
		let p = base_mut(cx, picker);
		let flags = p.flags | Picker::open;
		p.flags = flags;
		(result & !0xff) | u32::from(flags)
	}

	/// The open of the pickers that put it first in their vtables
	/// (0x0047d760): the replay screen's (replay_picker_vtable),
	/// picker_vtable's of the city's production done and the research's
	/// choice, and that at 0x00666e50: the click's sound, then the picker's
	/// own open.
	pub fn open_with_sound(cx: &mut UiCx<'_>, picker: PickerRef) -> u32 {
		play_sound_effect(&mut cx.rules(), 0x27);
		Picker::open_list(cx, picker)
	}

	/// The choice of `id` (0x00621610), -1 none: the cursor of its list put
	/// on it where its field is shown, and the picker drawn.
	pub fn select(cx: &mut UiCx<'_>, picker: PickerRef, id: i32) -> u32 {
		if id == -1 {
			return 0;
		}
		base_mut(cx, picker).chosen = id;
		let field = base(cx, picker).field.id;
		let shown = Window::shown(cx, field);
		if shown == 0 {
			return shown;
		}
		seek(cx, picker, id);
		Picker::draw(cx, picker)
	}

	/// A choice added (0x00621c50): to its popup's choices, which are first
	/// emptied where its popup has no choices yet (flag 2); or to its drop
	/// list, emptied first and given no allocation where it has no rows.
	pub fn add(cx: &mut UiCx<'_>, picker: PickerRef, text: Option<&[u8]>, id: i32) -> i32 {
		let p = base(cx, picker);
		let (with_popup, popup, drop) = (
			p.flags & Picker::with_popup != 0,
			p.popup.id,
			p.drop_list.id,
		);
		if with_popup {
			if Popup::flags(cx, popup) & 2 == 0 {
				Popup::clear_choices(cx, popup, 2, 0);
			}
			let choices = Popup::choices(cx, popup);
			return PopupChoices::add_choice(cx, choices, text, id);
		}
		if cx.ui.windows.part::<ListBoxBase>(drop).rows.list.count == 0 {
			ListBox::clear(cx, drop);
			list_part_set_allocation(cx, drop, 0);
		}
		ListBox::add(cx, drop, text, id, 0)
	}

	/// Its creation (0x00620c80): at (x, y), `width` wide and as high as
	/// its field's left sprite, in `parent`, with its flags (1
	/// draws_background, 2 with_popup, 4 centred): its field's window, style
	/// and sprites, its button's sprites (the defaults', or a 25 by 25
	/// button without), its button made at the field's right end and
	/// closed, its choices placed, and its drop list's colours and border. 7
	/// where it has no field sprite at all, the field's window's error, or
	/// the place's result.
	#[allow(clippy::too_many_arguments)]
	pub fn create(
		cx: &mut UiCx<'_>,
		picker: PickerRef,
		x: i32,
		y: i32,
		width: i32,
		height: u32,
		parent: Option<WindowId>,
		how: u32,
	) -> u32 {
		let mut flags = base(cx, picker).flags;
		flags = if how & 1 != 0 {
			flags | Picker::draws_background
		} else {
			flags & !Picker::draws_background
		};
		flags = if how & 2 != 0 {
			flags | Picker::with_popup
		} else {
			flags & !Picker::with_popup
		};
		if how & 4 != 0 {
			flags |= Picker::centred;
		}
		base_mut(cx, picker).flags = flags;
		let defaults = cx.ui.picker_field_defaults;
		let Some(first) = defaults[0].or(base(cx, picker).field_sprites[0]) else {
			return 7;
		};
		let (field, button, drop) = {
			let p = base(cx, picker);
			(p.field.id, p.button.id, p.drop_list.id)
		};
		// Form::set_rect may update the rectangle before this code reads it
		// again.
		let mut rect = UiRect {
			left: x,
			top: y,
			right: x + width,
			bottom: y + cx.es.sprites[first].height,
		};
		let error = Form::set_rect(cx, field, Some(&mut rect), None, 0xa0, parent, None, None);
		if error != 0 {
			return error;
		}
		if base(cx, picker).flags & Picker::draws_background != 0 {
			style_field(cx, picker);
		}
		if defaults[0].is_some() {
			Picker::set_field_sprites(cx, picker, defaults);
		}
		let button_defaults = cx.ui.picker_button_defaults;
		let own = base(cx, picker).button_sprites;
		let from = if own[0].is_some() {
			own
		} else {
			button_defaults
		};
		let (mut button_width, mut button_height) = (25, 25);
		if let Some(sprite) = from[0] {
			let s = &cx.es.sprites[sprite];
			button_height = s.height;
			button_width = s.trimmed_width;
			cx.ui.windows.part_mut::<Button>(button).images = from;
		}
		if base(cx, picker).flags & Picker::draws_background != 0 {
			let right = rect.right - button_width - rect.left;
			let bottom = rect.bottom - rect.top;
			rect = UiRect {
				left: 0,
				top: 0,
				right,
				bottom,
			};
			cx.ui.windows.part_mut::<PickerField>(field).text_area = rect;
		}
		let bx = surface_width(cx, SurfaceAt::Form(field)) as i32 - button_width + 5;
		let by = (surface_height(cx, SurfaceAt::Form(field)) as i32 - button_height) / 2;
		Button::create_button(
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
			Picker::set_button_sprites(cx, picker, own);
		} else if button_defaults[0].is_some() {
			cx.ui.windows.part_mut::<Button>(button).images = button_defaults;
			Picker::set_button_sprites(cx, picker, button_defaults);
		}
		dispatch::close(cx, button);
		let p = base_mut(cx, picker);
		p.origin_x = x;
		p.origin_y = y;
		p.drop_offset = button_height;
		p.button_width = button_width;
		p.list_height = height as i32;
		p.window = parent;
		let result = Picker::place(cx, picker, button_width as u32, height);
		if base(cx, picker).flags & Picker::with_popup != 0 {
			let popup = base(cx, picker).popup.id;
			let choices = Popup::choices(cx, popup);
			cx.ui.windows.part_mut::<ListBox>(choices).look |= 1;
		}
		let list = cx.ui.windows.part_mut::<ListBox>(drop);
		list.unknown_40 = 1;
		list.unknown_3c = 0x800056b2u32 as i32;
		list.unknown_38 = 0x800056b2u32 as i32;
		list.unknown_18 = 0x800000c5u32 as i32;
		Window::set_border(cx, drop, 1);
		cx.ui.windows.window_mut(drop).background_sprite = None;
		let list = cx.ui.windows.part_mut::<ListBox>(drop);
		list.row_color = 0x80007eed;
		list.look |= 1;
		result
	}
}

/// The default sprites' three copied into `to`.
fn copy_sprites(to: &mut [Option<SpriteRef>; 3], from: &[Option<SpriteRef>; 3]) {
	*to = *from;
}

/// Each default sprite deleted (its scalar deleting destructor: the
/// front end made them on the heap and handed them over) and forgotten.
fn free_defaults(es: &mut EngineState, defaults: &mut [Option<SpriteRef>; 3]) {
	for slot in defaults.iter_mut() {
		if let Some(sprite) = *slot {
			let mut s = es
				.sprites
				.remove(sprite)
				.expect("a default sprite of the heap");
			s.vector_deleting_destructor(es, 1);
			*slot = None;
		}
	}
}

/// Every picker field's default sprites set from `sprites`. The original
/// returns the place after the three copied pointers, which no caller
/// reads.
pub fn combo_set_topbar(cx: &mut UiCx<'_>, sprites: &[Option<SpriteRef>; 3]) {
	copy_sprites(&mut cx.ui.picker_field_defaults, sprites);
}

/// The height Picker::create gives a field: its default field sprite's,
/// or 0 before the defaults are set. New code with no original address,
/// for layouts that size a window around a picker before making it.
pub fn picker_field_height(cx: &UiCx<'_>) -> i32 {
	match cx.ui.picker_field_defaults[0] {
		Some(sprite) => cx.es.sprites[sprite].height,
		None => 0,
	}
}

pub fn combo_free_topbar(cx: &mut UiCx<'_>) -> u32 {
	free_defaults(cx.es, &mut cx.ui.picker_field_defaults);
	0
}

/// Every picker button's default sprites set from `sprites` (as
/// `combo_set_topbar`).
pub fn combo_set_buttons(cx: &mut UiCx<'_>, sprites: &[Option<SpriteRef>; 3]) {
	copy_sprites(&mut cx.ui.picker_button_defaults, sprites);
}

pub fn combo_free_buttons(cx: &mut UiCx<'_>) -> u32 {
	free_defaults(cx.es, &mut cx.ui.picker_button_defaults);
	0
}

/// The name of the row of `id` in the picker's list (the text snippets'
/// choice of a picker's), the list's cursor left on it; none where no row
/// has it, the cursor then on the first row or past the last.
pub fn snippet_picker_text(cx: &mut UiCx<'_>, picker: PickerRef, id: i32) -> Option<Vec<u8>> {
	if !seek(cx, picker, id) {
		return None;
	}
	cursor_name(cx, picker)
}

/// A window's vtables written: its window's and its form's surface's.
fn write_form_vtables(cx: &mut UiCx<'_>, id: WindowId, window: Vtable, surface: Vtable) {
	cx.ui.windows.window_mut(id).vtable = window;
	cx.ui.windows.part_mut::<Form>(id).surface.surface_vtable = SurfaceClass {
		vtable: surface,
		owner_window: Some(id),
	};
}

impl PickerField {
	/// The field's constructor (0x00621d30): the form's, then its vtables
	/// and fields.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		write_form_vtables(
			cx,
			id,
			civ3_base::vtable!(picker_field_vtable),
			civ3_base::vtable!(picker_field_surface_vtable),
		);
		let field = cx.ui.windows.part_mut::<PickerField>(id);
		field.picker = None;
		field.text_area = UiRect::default();
	}

	/// Its destructor: its vtables back, then the form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		write_form_vtables(
			cx,
			id,
			civ3_base::vtable!(picker_field_vtable),
			civ3_base::vtable!(picker_field_surface_vtable),
		);
		cx.ui.windows.part_mut::<PickerField>(id).picker = None;
		Form::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: its deleting destructor,
	/// through the form's vtable.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		PickerField::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same through the surface's.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		PickerField::delete_instance(cx, id, flags);
	}

	/// Its slot 0xd4 (0x00621db0), its button's press: the button's state at
	/// 0x614 cleared and drawn (slot 0x124), then its choices closed where
	/// they are open, else opened (the picker's slot 0). 0 without a picker.
	pub fn toggle(cx: &mut UiCx<'_>, id: WindowId, unused: u32) -> u32 {
		let Some(picker) = cx.ui.windows.part::<PickerField>(id).picker else {
			return 0;
		};
		let button = base(cx, picker).button.id;
		cx.ui.windows.part_mut::<Control>(button).pressed = 0;
		dispatch::refresh(cx, button);
		if base(cx, picker).flags & Picker::open != 0 {
			return Picker::close(cx, picker);
		}
		picker_classes::open_choices(cx, picker)
	}

	/// Its press (slot 0x74, 0x00621e00) at (x, y): where the picker draws
	/// its background, its slot 4 with its choice where the point is in the
	/// field's own area (0 otherwise); else the field's slot 0xd4 with 1. 0
	/// without a picker.
	pub fn press(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		let Some(picker) = cx.ui.windows.part::<PickerField>(id).picker else {
			return 0;
		};
		if base(cx, picker).flags & Picker::draws_background == 0 {
			return dispatch::invoke_button(cx, id, 1);
		}
		let area = cx.ui.windows.part::<PickerField>(id).text_area;
		if !(x >= area.left && x < area.right && y >= area.top && y < area.bottom) {
			return 0;
		}
		let chosen = base(cx, picker).chosen;
		picker_classes::show_choice_help(cx, picker, chosen)
	}

	/// Its pointer's move (slot 0x68, 0x00621e60): where the picker draws
	/// its background, the arrow cursor (0x7f89) set unless it already has
	/// it with nothing else held (+0x208, +0x214). The original leaves the
	/// picker in eax where it does not, and 0 where the cursor is kept.
	pub fn move_over(
		cx: &mut UiCx<'_>,
		id: WindowId,
		unused_0: u32,
		unused_1: u32,
		unused_2: u32,
	) -> Word {
		let owner = cx
			.ui
			.windows
			.part::<PickerField>(id)
			.picker
			.expect("a picker's field has its picker");
		if base(cx, owner).flags & Picker::draws_background == 0 {
			return Word::Object(owner.cast());
		}
		let w = cx.ui.windows.window(id);
		if w.cursor_214.is_none() && w.cursor_image.is_none() && w.system_cursor == 0x7f89 {
			return Word::Integer(0);
		}
		Word::Integer(Window::set_cursor(cx, id, 0x7f89))
	}
}

impl PickerPopup {
	/// Its constructor: the popup's, then its vtables, and no picker.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Popup::construct(cx, id);
		write_form_vtables(
			cx,
			id,
			civ3_base::vtable!(picker_popup_vtable),
			civ3_base::vtable!(picker_popup_surface_vtable),
		);
		cx.ui.windows.part_mut::<PickerPopup>(id).picker = None;
	}

	/// Its destructor (0x00622010): its vtables back, no picker, then the
	/// popup's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		write_form_vtables(
			cx,
			id,
			civ3_base::vtable!(picker_popup_vtable),
			civ3_base::vtable!(picker_popup_surface_vtable),
		);
		cx.ui.windows.part_mut::<PickerPopup>(id).picker = None;
		Popup::destruct(cx, id);
	}
}

impl DropList {
	/// Its constructor: the list box's, its vtables, and no picker.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		ListBox::construct(cx, id);
		write_form_vtables(
			cx,
			id,
			civ3_base::vtable!(drop_list_form_vtable),
			civ3_base::vtable!(drop_list_surface_vtable),
		);
		cx.ui.windows.part_mut::<ListBoxBase>(id).vtable =
			civ3_base::vtable!(drop_list_part_vtable);
		let list = cx.ui.windows.part_mut::<DropList>(id);
		list.list_box.vtable = civ3_base::vtable!(drop_list_vtable);
		list.picker = None;
	}
}

/// The popup's and the drop list's slot 0x74, a choice made: the picker
/// drawn and its slot 8, then its choices closed (the original reads the
/// picker unchecked for the close; only a picker makes the popup and the
/// drop list, which it gives itself, so neither is without one).
fn chosen(cx: &mut UiCx<'_>, owner: Option<PickerRef>) -> u32 {
	let Some(owner) = owner else {
		return 0;
	};
	Picker::draw(cx, owner);
	picker_classes::choice_changed(cx, owner);
	Picker::close(cx, owner)
}

/// The popup's slot 0x74 (0x00621f40, `this` the popup).
pub fn picker_popup_chosen(cx: &mut UiCx<'_>, popup: WindowId, x: i32, y: i32) -> u32 {
	let owner = cx.ui.windows.part::<PickerPopup>(popup).picker;
	chosen(cx, owner)
}

/// The drop list's form's (0x00621f10, `this` the form, its picker 8
/// below; its vtable's thunk 0x006222b0 takes the vtordisp before the form
/// off first).
pub fn drop_list_form_chosen(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) -> u32 {
	let owner = cx.ui.windows.part::<DropList>(form).picker;
	chosen(cx, owner)
}

/// The drop list's form's slot 0x74: a choice made.
pub fn drop_list_slot_74(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) -> u32 {
	drop_list_form_chosen(cx, form, x, y)
}

/// Its popup's deleting destructor through the form's vtable (0x006221d0).
pub fn picker_popup_delete(cx: &mut UiCx<'_>, popup: WindowId, flags: u32) {
	PickerPopup::destruct(cx, popup);
	if flags & 1 != 0 {
		cx.ui.windows.free(cx.es, popup);
	}
}

/// And through the surface's (0x006221f0, `this` the surface part).
pub fn picker_popup_surface_delete(cx: &mut UiCx<'_>, popup: WindowId, flags: u32) {
	picker_popup_delete(cx, popup, flags);
}

/// The picker base's default slots after its destructor: a choice opens
/// its entry's page of the Civilopedia.
pub fn picker_show_civilopedia(cx: &mut UiCx<'_>, picker: PickerRef, id: i32) -> u32 {
	let civilopedia = cx.ui.civilopedia.id;
	Civilopedia::show_entry(cx, civilopedia, id, 1);
	0
}

/// And a hover plays the click.
pub fn picker_click_sound(cx: &mut UiCx<'_>, unused_self: u32) {
	play_sound_effect(&mut cx.rules(), 0xf);
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::controls::picker_classes::class_vtable;
	use crate::picker::PickerClass;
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
	fn made(cx: &mut UiCx<'_>, class: PickerClass) -> PickerRef {
		let picker = cx.ui.windows.make_picker(cx.es, class);
		let p = base(cx, picker);
		let (field, drop, popup) = (p.field.id, p.drop_list.id, p.popup.id);
		cx.ui.windows.part_mut::<PickerField>(field).picker = Some(picker);
		cx.ui.windows.part_mut::<DropList>(drop).picker = Some(picker);
		cx.ui.windows.part_mut::<PickerPopup>(popup).picker = Some(picker);
		picker
	}

	#[test]
	fn a_picker_holds_its_windows_and_frees_them() {
		let (mut gs, mut es, mut ui) = states();
		let mut cx = UiCx::new(&mut gs, &mut es, &mut ui);
		let picker = made(&mut cx, PickerClass::Picker);
		let p = base(&cx, picker).clone();
		assert_eq!(cx.ui.windows.class(p.popup.id), ClassId::PickerPopup);
		assert_eq!(cx.ui.windows.class(p.field.id), ClassId::PickerField);
		assert_eq!(cx.ui.windows.class(p.button.id), ClassId::Button);
		assert_eq!(cx.ui.windows.class(p.drop_list.id), ClassId::DropList);
		cx.ui.windows.free_picker(cx.es, picker);
		assert!(!cx.ui.windows.pickers.contains(picker));
		for window in [p.popup.id, p.field.id, p.button.id, p.drop_list.id] {
			assert!(!cx.ui.windows.contains(window));
		}
	}

	#[test]
	fn the_classes_are_their_vtables() {
		assert_eq!(
			class_vtable(&PickerClass::Picker),
			civ3_base::vtable!(engine_picker_vtable)
		);
		assert_eq!(
			class_vtable(&PickerClass::CivilopediaPicker),
			civ3_base::vtable!(picker_vtable)
		);
		assert_eq!(
			class_vtable(&PickerClass::RemasterPicker(Box::default())),
			civ3_base::vtable!(engine_picker_vtable)
		);
		assert_eq!(
			class_vtable(&PickerClass::MpSetupSlot(Box::default())),
			civ3_base::vtable!(mp_setup_slot_vtable)
		);
	}

	#[test]
	fn the_defaults_are_set_measured_and_freed() {
		let (mut gs, mut es, mut ui) = states();
		let mut cx = UiCx::new(&mut gs, &mut es, &mut ui);
		assert_eq!(picker_field_height(&cx), 0);
		let sprites: [Option<SpriteRef>; 3] = std::array::from_fn(|k| {
			Some(cx.es.sprites.insert(Sprite {
				height: 20 + k as i32,
				..Sprite::new()
			}))
		});
		let button = Some(cx.es.sprites.insert(Sprite::new()));
		combo_set_topbar(&mut cx, &sprites);
		combo_set_buttons(&mut cx, &[button, None, None]);
		assert_eq!(picker_field_height(&cx), 20);
		assert_eq!(combo_free_buttons(&mut cx), 0);
		assert_eq!(cx.ui.picker_button_defaults, [None; 3]);
		assert!(!cx.es.sprites.contains(button.unwrap()));
		assert!(cx.es.sprites.contains(sprites[0].unwrap()));
		assert_eq!(combo_free_topbar(&mut cx), 0);
		assert!(!cx.es.sprites.contains(sprites[2].unwrap()));
		assert_eq!(cx.ui.picker_field_defaults, [None; 3]);
		assert_eq!(picker_field_height(&cx), 0);
	}

	#[test]
	fn a_drop_lists_rows_are_read_at_its_cursor() {
		let (mut gs, mut es, mut ui) = states();
		let mut cx = UiCx::new(&mut gs, &mut es, &mut ui);
		let picker = made(&mut cx, PickerClass::Picker);
		let drop = base(&cx, picker).drop_list.id;
		// No rows: no id, no text.
		assert_eq!(Picker::chosen_id(&mut cx, picker), 0);
		assert_eq!(Picker::selected_text(&mut cx, picker), None);
		assert_eq!(snippet_picker_text(&mut cx, picker, 1), None);
		for (name, id) in [(&b"alpha"[..], 10), (b"beta", 11), (b"gamma", 12)] {
			let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(drop).rows;
			rows.add_named(cx.es, name, id, 0, 1);
		}
		assert_eq!(
			snippet_picker_text(&mut cx, picker, 11).as_deref(),
			Some(&b"beta"[..])
		);
		assert_eq!(cx.ui.windows.part::<ListBoxBase>(drop).rows.list.index, 1);
		assert_eq!(Picker::chosen_id(&mut cx, picker), 11);
		assert_eq!(
			Picker::selected_text(&mut cx, picker).as_deref(),
			Some(&b"beta"[..])
		);
		// None has it: the cursor goes round to the first, its index past
		// the last.
		assert_eq!(snippet_picker_text(&mut cx, picker, 99), None);
		assert_eq!(cx.ui.windows.part::<ListBoxBase>(drop).rows.list.index, 3);
		assert_eq!(Picker::chosen_id(&mut cx, picker), 10);
	}

	#[test]
	fn the_field_reads_its_picker() {
		let (mut gs, mut es, mut ui) = states();
		let mut cx = UiCx::new(&mut gs, &mut es, &mut ui);
		let picker = made(&mut cx, PickerClass::Picker);
		let field = base(&cx, picker).field.id;
		assert_eq!(
			Picker::set_parent(&mut cx, picker, Some(field)),
			Some(field)
		);
		assert_eq!(base(&cx, picker).flags, Picker::with_popup);
		base_mut(&mut cx, picker).flags = 0;
		// Without its background the move answers the picker.
		assert_eq!(
			PickerField::move_over(&mut cx, field, 0, 0, 0),
			Word::Object(picker.cast())
		);
		// With it, the arrow already shown keeps it, answering 0.
		base_mut(&mut cx, picker).flags = Picker::draws_background;
		cx.ui.windows.window_mut(field).system_cursor = 0x7f89;
		assert_eq!(
			PickerField::move_over(&mut cx, field, 0, 0, 0),
			Word::Integer(0)
		);
		// A press outside the field's own area answers 0.
		cx.ui.windows.part_mut::<PickerField>(field).text_area = UiRect {
			left: 0,
			top: 0,
			right: 10,
			bottom: 10,
		};
		assert_eq!(PickerField::press(&mut cx, field, 10, 5), 0);
		// A field without a picker answers 0 to its press and button.
		cx.ui.windows.part_mut::<PickerField>(field).picker = None;
		assert_eq!(PickerField::press(&mut cx, field, 5, 5), 0);
		assert_eq!(PickerField::toggle(&mut cx, field, 0), 0);
	}
}
