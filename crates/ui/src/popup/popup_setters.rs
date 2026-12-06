//! The popup's setters (its buttons' texts and tooltips, the default OK
//! and Cancel labels, its title, a line of its list, the choices' row
//! size and selection, its place), the popups' defaults, and its answers.

use civ3_base::text::cstr;
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::flc::SpriteRef;
use civ3_engine::regions::WindowId;
use civ3_engine::ui::map::regions::region_map_at;

use crate::check_box::CheckBoxState;
use crate::controls::list_box::list_box_selected_id;
use crate::engine::form::Window;
use crate::list_box::ListBoxBase;
use crate::popup::{Popup, PopupChoices, PopupDefaults, PopupOwner};
use crate::radio_list::RadioListState;
use crate::state::UiCx;

pub mod source_literals {
	civ3_base::string!(pub str_ok = b"OK");
	civ3_base::string!(pub str_cancel = b"Cancel");
}

/// The popup's part of the window `id`.
pub(crate) fn popup<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut Popup {
	cx.ui.windows.part_mut::<Popup>(id)
}

/// The popup's choices' list part.
pub(crate) fn choices_part<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut ListBoxBase {
	let choices = popup(cx, id).choices_id();
	cx.ui.windows.part_mut::<ListBoxBase>(choices)
}

/// A copy of a text kept as the popup's (a block of the heap): 3 for none,
/// 0 once kept. The original's 5 or 4 where the heap has no room has no
/// counterpart.
fn set_copy(cell: &mut Option<Vec<u8>>, text: Option<&[u8]>) -> u32 {
	let Some(text) = text else {
		return 3;
	};
	*cell = Some(cstr::view(text).to_vec());
	0
}

/// A tooltip's copy (of operator new): a null text clears the old one.
fn set_new_copy(cell: &mut Option<Vec<u8>>, text: Option<&[u8]>) -> u32 {
	*cell = text.map(|t| cstr::view(t).to_vec());
	0
}

/// A row size, half as much again on a screen 1024 or more wide for a
/// popup of its own (no owner) without the flag 0x400.
fn scaled(cx: &mut UiCx<'_>, id: WindowId, value: i32) -> i32 {
	let p = popup(cx, id);
	if p.owner.is_some() || p.flags & 0x400 != 0 {
		return value;
	}
	let Some(graphics) = cx.es.window_graphics() else {
		return value;
	};
	if (cx.es.jgl_state.graphsy_objects[graphics].screen_width() as i32) < 0x400 {
		return value;
	}
	3 * value / 2
}

impl Popup {
	pub fn set_ok_button_text(cx: &mut UiCx<'_>, id: WindowId, text: Option<&[u8]>) -> u32 {
		set_copy(&mut popup(cx, id).ok_text, text)
	}
	pub fn set_cancel_button_text(cx: &mut UiCx<'_>, id: WindowId, text: Option<&[u8]>) -> u32 {
		set_copy(&mut popup(cx, id).cancel_text, text)
	}
	pub fn set_ok_tooltip(cx: &mut UiCx<'_>, id: WindowId, text: Option<&[u8]>) -> u32 {
		set_new_copy(&mut popup(cx, id).ok_tooltip, text)
	}
	pub fn set_cancel_tooltip(cx: &mut UiCx<'_>, id: WindowId, text: Option<&[u8]>) -> u32 {
		set_new_copy(&mut popup(cx, id).cancel_tooltip, text)
	}
	pub fn set_title(cx: &mut UiCx<'_>, id: WindowId, text: Option<&[u8]>) -> u32 {
		set_copy(&mut popup(cx, id).title, text)
	}

	/// (0x0061119f's) A #BUTTON's label, which popup_show makes a button of
	/// and places with OK and Cancel: 3 for none, 1 where the list does not
	/// take it, else 0.
	pub fn add_script_button(cx: &mut UiCx<'_>, id: WindowId, text: Option<&[u8]>) -> u32 {
		let Some(text) = text else {
			return 3;
		};
		let mut list = std::mem::take(&mut popup(cx, id).script_button_labels);
		list.name = Some(cstr::view(text).to_vec());
		list.unknown_20 = civ3_engine::timer::Word::Integer(0);
		list.tag = 0;
		let added = list.add(cx.es, 0);
		popup(cx, id).script_button_labels = list;
		if added != 0 {
			return 1;
		}
		popup(cx, id).script_button_count += 1;
		0
	}

	/// The choices' row spacing (their list part's height), scaled.
	pub fn set_choice_spacing(cx: &mut UiCx<'_>, id: WindowId, value: i32) -> u32 {
		let v = scaled(cx, id, value);
		choices_part(cx, id).height = v;
		v as u32
	}

	/// The choices' row height (their list part's width), scaled.
	pub fn set_choice_height(cx: &mut UiCx<'_>, id: WindowId, value: i32) -> u32 {
		let v = scaled(cx, id, value);
		choices_part(cx, id).width = v;
		v as u32
	}

	/// Where it wants to be shown; 0x2000 keeps a coordinate.
	pub fn set_position(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		let p = popup(cx, id);
		if x != Popup::keep {
			p.want_x = x;
		}
		if y != Popup::keep {
			p.want_y = y;
		}
		y as u32
	}

	/// The check box choices' selection.
	pub fn set_checked(cx: &mut UiCx<'_>, id: WindowId, checked: u32) -> u32 {
		let choices = popup(cx, id).choices_id();
		CheckBoxState::set_checked(cx, choices, checked);
		0
	}

	pub fn is_checked(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		choices_part(cx, id).selected as u32
	}

	/// Whether no popup is being shown (the depth's reset word is 0).
	/// GamePopup::poll restores the popup as the receiver before each tail
	/// jump to this method (0x0049f4a5, 0x0049f4c5, 0x0049f4e5, 0x0049f4f2).
	pub fn none_shown(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		let _ = id;
		u32::from(cx.ui.popup_depth_reset == 0)
	}

	/// Whether the popup can be dragged (no flag 0x4000), as its vtable's
	/// two queries give it, of two arguments and of one.
	pub fn movable2(cx: &mut UiCx<'_>, id: WindowId, unused_arg_0: u32, unused_arg_1: u32) -> u32 {
		let _ = (unused_arg_0, unused_arg_1);
		u32::from(popup(cx, id).flags & movable_flag == 0)
	}
	pub fn movable1(cx: &mut UiCx<'_>, id: WindowId, unused_arg_0: u32) -> u32 {
		let _ = unused_arg_0;
		u32::from(popup(cx, id).flags & movable_flag == 0)
	}

	/// The hit test of a point: nothing for a fixed popup, else the
	/// window's.
	pub fn hit_test(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		if popup(cx, id).flags & fixed_flag != 0 {
			return 0;
		}
		Window::hit_frame(cx, id, x, y) as u32
	}

	/// Its choices' three radio button sprites (+0x14cc).
	pub fn set_choices_radio_sprites(
		cx: &mut UiCx<'_>,
		id: WindowId,
		first: Option<SpriteRef>,
		second: Option<SpriteRef>,
		third: Option<SpriteRef>,
	) -> Option<SpriteRef> {
		let choices = popup(cx, id).choices_id();
		let sprites = &mut RadioListState::of_mut(&mut cx.ui.windows, choices).images;
		*sprites = [first, second, third];
		third
	}

	/// Two more words of its choices' (+0x14e0, +0x14e4), which the game
	/// popup's form passes on: the radio list's colours.
	pub fn set_choices_word_14e0(cx: &mut UiCx<'_>, id: WindowId, value: u32) -> u32 {
		let choices = popup(cx, id).choices_id();
		RadioListState::of_mut(&mut cx.ui.windows, choices).hover_color = value as i32;
		value
	}
	pub fn set_choices_word_14e4(cx: &mut UiCx<'_>, id: WindowId, value: u32) -> u32 {
		let choices = popup(cx, id).choices_id();
		RadioListState::of_mut(&mut cx.ui.windows, choices).chosen_color = value as i32;
		value
	}

	/// A click on the popup's region table (+0x1f1c): a link of detail 0
	/// (not a drop-down's arrow) is chosen through the popup's slot 0xd4.
	/// The id and detail go to the argument slots, as the original's.
	pub fn click_region(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		let mut link = x as u32;
		let mut detail = y as u32;
		let position = region_map_at(&popup(cx, id).table, x, y, &mut link, &mut detail);
		if position == -1 {
			return position as u32;
		}
		if detail != 0 {
			return detail;
		}
		crate::dispatch::invoke_button(cx, id, link as i32)
	}

	/// The answer of a button (its id: -2 Cancel, -1 OK, else a choice's):
	/// the result the selected choice, then the answer noted and the popup
	/// ended.
	pub fn answer(cx: &mut UiCx<'_>, id: WindowId, answer: i32) -> u32 {
		popup(cx, id).result = 0;
		let choices = popup(cx, id).choices_id();
		if PopupChoices::choice_count(cx, choices) != 0 {
			let chosen = chosen(cx, id);
			popup(cx, id).result = chosen;
		}
		let p = popup(cx, id);
		if answer == -2 {
			if p.flags & cancel_flag != 0 {
				p.result = -1;
			} else {
				let kind = cx.ui.windows.part::<PopupChoices>(choices).kind;
				if kind != kind_none {
					return 0;
				}
				popup(cx, id).result = 0;
			}
			popup(cx, id).unknown_1fd8 = 0;
		} else {
			p.unknown_1fd8 = if answer == -1 { 0 } else { answer };
		}
		finish(cx, id, false);
		if popup(cx, id).flags & closes_flag != 0 {
			return crate::dispatch::close(cx, id);
		}
		0
	}

	/// Its vtable's query of the answer: 0 for a popup that closes on one,
	/// else 1 with the result the selected choice (where it has choices).
	pub fn take_answer(cx: &mut UiCx<'_>, id: WindowId, unused_arg_0: u32) -> u32 {
		let _ = unused_arg_0;
		if popup(cx, id).flags & closes_flag != 0 {
			return 0;
		}
		popup(cx, id).result = 0;
		let choices = popup(cx, id).choices_id();
		let kind = cx.ui.windows.part::<PopupChoices>(choices).kind;
		if kind == kind_none || choices_part(cx, id).rows.list.count == 0 {
			return 1;
		}
		let chosen = chosen(cx, id);
		popup(cx, id).result = chosen;
		1
	}

	/// The window's frame drawn (its part, `part`), then the popup's picture
	/// (+0x13d4) inside its border at its surface's top left, for the whole
	/// window (part 0 or -1).
	pub fn draw_picture(cx: &mut UiCx<'_>, id: WindowId, part: i32) -> u32 {
		crate::engine::form::Form::draw_frame_parts(cx, id, part);
		let Some(surface) = cx.ui.windows.window(id).frame_surfaces[0] else {
			return 0;
		};
		if part != -1 && part != 0 {
			return 0;
		}
		let Some(picture) = popup(cx, id).picture else {
			return 0;
		};
		let mut rect = civ3_jgl::rect::Rect::default();
		if let Some(jgl) = cx.es.surfaces[surface].jgl_surface {
			cx.es.jgl_state.surfaces[jgl].get_bounds(&mut rect);
		}
		let border = cx.ui.windows.window(id).frame_margin;
		let (left, top) = (rect.left + border, rect.top + border);
		crate::art_loader::draw_sprite(
			cx,
			picture,
			crate::engine::form::SurfaceAt::Engine(surface),
			left as u32,
			top as u32,
			None,
		)
	}
}

/// The popups' fonts: their text's four (the main one kept where its jgl
/// font is missing). 3 without a main font.
pub fn popup_set_default_fonts(
	cx: &mut UiCx<'_>,
	main: Option<DrawingFontRef>,
	second: Option<DrawingFontRef>,
	third: Option<DrawingFontRef>,
	fourth: Option<DrawingFontRef>,
) -> u32 {
	let Some(main) = main else {
		return 3;
	};
	if cx.es.fonts[main].jgl_font.is_some() {
		cx.ui.popup_fonts[0] = Some(main);
	}
	cx.ui.popup_fonts[1] = second;
	cx.ui.popup_fonts[2] = third;
	cx.ui.popup_fonts[3] = fourth;
	0
}

/// Their buttons' three fonts.
pub fn popup_set_heading_fonts(
	cx: &mut UiCx<'_>,
	main: Option<DrawingFontRef>,
	second: Option<DrawingFontRef>,
	third: Option<DrawingFontRef>,
) -> u32 {
	let Some(main) = main else {
		return 3;
	};
	if cx.es.fonts[main].jgl_font.is_some() {
		cx.ui.popup_button_fonts[0] = Some(main);
	}
	cx.ui.popup_button_fonts[1] = second;
	cx.ui.popup_button_fonts[2] = third;
	0
}

/// Text style `k` of the defaults: (colour, shadow, dx, dy).
fn set_text_style(
	styles: &mut PopupDefaults,
	k: usize,
	color: u32,
	shadow: u32,
	dx: u32,
	dy: u32,
) -> u32 {
	styles.text_colors[k] = color as i32;
	styles.text_shadow_colors[k] = shadow as i32;
	styles.text_shadow_dx[k] = dx as i32;
	styles.text_shadow_dy[k] = dy as i32;
	dy
}

fn set_button_style(
	styles: &mut PopupDefaults,
	k: usize,
	color: u32,
	shadow: u32,
	dx: u32,
	dy: u32,
) -> u32 {
	styles.button_text_colors[k].value = color as u8;
	styles.button_shadow_colors[k] = shadow as i32;
	styles.button_shadow_dx[k] = dx as i32;
	styles.button_shadow_dy[k] = dy as i32;
	dy
}

pub fn popup_set_text_style0(cx: &mut UiCx<'_>, color: u32, shadow: u32, dx: u32, dy: u32) -> u32 {
	set_text_style(&mut cx.ui.popup_defaults, 0, color, shadow, dx, dy)
}
pub fn popup_set_text_style1(cx: &mut UiCx<'_>, color: u32, shadow: u32, dx: u32, dy: u32) -> u32 {
	set_text_style(&mut cx.ui.popup_defaults, 1, color, shadow, dx, dy)
}
pub fn popup_set_text_style2(cx: &mut UiCx<'_>, color: u32, shadow: u32, dx: u32, dy: u32) -> u32 {
	set_text_style(&mut cx.ui.popup_defaults, 2, color, shadow, dx, dy)
}
pub fn popup_set_text_style3(cx: &mut UiCx<'_>, color: u32, shadow: u32, dx: u32, dy: u32) -> u32 {
	set_text_style(&mut cx.ui.popup_defaults, 3, color, shadow, dx, dy)
}
pub fn popup_set_button_style0(
	cx: &mut UiCx<'_>,
	color: u32,
	shadow: u32,
	dx: u32,
	dy: u32,
) -> u32 {
	set_button_style(&mut cx.ui.popup_defaults, 0, color, shadow, dx, dy)
}
pub fn popup_set_button_style1(
	cx: &mut UiCx<'_>,
	color: u32,
	shadow: u32,
	dx: u32,
	dy: u32,
) -> u32 {
	set_button_style(&mut cx.ui.popup_defaults, 1, color, shadow, dx, dy)
}
pub fn popup_set_button_style2(
	cx: &mut UiCx<'_>,
	color: u32,
	shadow: u32,
	dx: u32,
	dy: u32,
) -> u32 {
	set_button_style(&mut cx.ui.popup_defaults, 2, color, shadow, dx, dy)
}

/// The default OK label (a block of the heap): 3 for none.
pub fn popup_set_ok_text(cx: &mut UiCx<'_>, text: Option<&[u8]>) -> u32 {
	set_label(&mut cx.ui.popup_ok_label, text)
}

/// The default Cancel label.
pub fn popup_set_cancel_text(cx: &mut UiCx<'_>, text: Option<&[u8]>) -> u32 {
	set_label(&mut cx.ui.popup_cancel_label, text)
}

fn set_label(cell: &mut Option<Vec<u8>>, text: Option<&[u8]>) -> u32 {
	set_copy(cell, text)
}

/// (popup_defaults_init) The popups' defaults as the start-up gives them:
/// the engine's font, then "Cancel" and "OK".
pub fn popup_defaults_init(cx: &mut UiCx<'_>) -> u32 {
	let font = cx.es.default_font;
	cx.ui.popup_fonts[0] = font;
	cx.ui.popup_button_fonts[0] = font;
	popup_set_cancel_text(cx, Some(source_literals::str_cancel.get()));
	popup_set_ok_text(cx, Some(source_literals::str_ok.get()));
	0
}

/// The popups' fonts and labels let go, at the engine's end.
pub fn popup_defaults_release(cx: &mut UiCx<'_>) {
	cx.ui.popup_fonts[0] = None;
	cx.ui.popup_button_fonts[0] = None;
	cx.ui.popup_ok_label = None;
	cx.ui.popup_cancel_label = None;
}

/// The popup scripts' folder, of up to 0x4f bytes: 0, or 3 for none or a
/// longer one.
pub fn script_set_path(cx: &mut UiCx<'_>, path: Option<&[u8]>) -> u32 {
	let Some(path) = path else {
		return 3;
	};
	let path = cstr::view(path);
	if path.len() > 0x4f {
		return 3;
	}
	cx.ui.script_path.assign(path);
	0
}

const movable_flag: u32 = 0x4000;
const fixed_flag: u32 = 0x2000000;

/// The list part's flag 1, set or cleared.
pub fn list_part_set_flag1(cx: &mut UiCx<'_>, list: WindowId, enabled: u32) -> u32 {
	let part = cx.ui.windows.part_mut::<ListBoxBase>(list);
	part.flags = if enabled != 0 {
		part.flags | 1
	} else {
		part.flags & !1
	};
	part.flags
}

/// Its flag 2.
pub fn list_part_set_flag2(cx: &mut UiCx<'_>, list: WindowId, enabled: u32) -> u32 {
	let part = cx.ui.windows.part_mut::<ListBoxBase>(list);
	part.flags = if enabled != 0 {
		part.flags | 2
	} else {
		part.flags & !2
	};
	part.flags
}

/// The window the popups are shown over, its place and its size.
pub fn popup_set_owner(
	cx: &mut UiCx<'_>,
	window: Option<WindowId>,
	x: i32,
	y: i32,
	width: i32,
	height: i32,
) -> u32 {
	cx.ui.popup_owner = PopupOwner {
		window,
		x: x as u32,
		y: y as u32,
	};
	cx.ui.popup_owner_size = [width as u32, height as u32];
	width as u32
}

/// A new popup of the heap, constructed.
pub fn popup_new(cx: &mut UiCx<'_>) -> Option<WindowId> {
	let id = cx.ui.windows.make::<Popup>(cx.es).id;
	Popup::construct(cx, id);
	Some(id)
}

const hidden_flag: u32 = 0x100;
const closes_flag: u32 = 0x4000;
const cancel_flag: u32 = 0x40;
const kind_check_box: u32 = 1;
const kind_none: u32 = 0xffff_ffff;

/// The selected choice: the check box's checked rows, or the list's
/// selected row's id.
fn chosen(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
	let choices = popup(cx, id).choices_id();
	if cx.ui.windows.part::<PopupChoices>(choices).kind == kind_check_box {
		return choices_part(cx, id).selected;
	}
	list_box_selected_id(cx, choices)
}

/// The popup's modal loop ended where it is shown: its owner's, else its
/// own (refreshed where `redraw` asks).
fn finish(cx: &mut UiCx<'_>, id: WindowId, redraw: bool) {
	let p = popup(cx, id);
	if p.flags & hidden_flag != 0 {
		return;
	}
	if let Some(owner) = p.owner {
		crate::dispatch::end_modal(cx, owner);
	} else {
		crate::dispatch::end_modal(cx, id);
		if redraw {
			crate::dispatch::refresh_answer(cx, id);
		}
	}
}

/// The same as each kind of choices' callback, which passes its value; the
/// popup's answer reads it from the choices.
pub fn popup_answer_checked(cx: &mut UiCx<'_>, mask: u32) -> u32 {
	let _ = mask;
	popup_answer_running(cx)
}
pub fn popup_answer_chosen(cx: &mut UiCx<'_>, row: i32) {
	let _ = row;
	popup_answer_running(cx);
}
pub fn popup_answer_choice(cx: &mut UiCx<'_>, choice: i32) -> u32 {
	let _ = choice;
	popup_answer_running(cx)
}

/// (0x006138a0) The running popup's answer from outside it (a key's): its
/// result, the answer 0, and its end; not for a check box's.
pub fn popup_answer_running(cx: &mut UiCx<'_>) -> u32 {
	let Some(id) = cx.ui.popup_running else {
		return 0;
	};
	let choices = popup(cx, id).choices_id();
	let kind = cx.ui.windows.part::<PopupChoices>(choices).kind;
	let flags = popup(cx, id).flags;
	if kind == kind_check_box {
		return 0;
	}
	if kind != kind_none && choices_part(cx, id).rows.list.count != 0 {
		let chosen = chosen(cx, id);
		popup(cx, id).result = chosen;
	}
	popup(cx, id).unknown_1fd8 = 0;
	finish(cx, id, true);
	if flags & closes_flag != 0 {
		return crate::dispatch::close(cx, id);
	}
	0
}
