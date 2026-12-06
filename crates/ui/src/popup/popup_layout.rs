//! The popup's layout of its text and its draw of it, the slots that
//! popup_show calls before it makes the popup's window (ready, 0x184) and
//! after it places it (place, 0x58). The layout measures the text's lines,
//! the picture beside them and the buttons' row, and sizes the popup; the
//! draw fills its background, draws its picture and its text, and leaves
//! where the choices go.

use civ3_base::x86::divide_error;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;
use civ3_jgl::graphsy::Graphsy;

use crate::check_box::{CheckBoxChoose, CheckBoxState};
use crate::choice_grid::ChoiceGridState;
use crate::controls::list_box::list_part_select_id;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::list_box::{ListBox, ListBoxBase, ListBoxChosen};
use crate::picker::Picker;
use crate::popup::popup_setters::{choices_part, popup};
use crate::popup::{Popup, PopupChoices};
use crate::radio_list::{RadioListChoice, RadioListState};
use crate::state::UiCx;
use crate::text_field_group::TextFieldGroupState;

// A line's kind (its item's word +8, popup_add_text's from its leading
// carets): after "^^" a line on its own, which is wrapped, and a lone "^"
// an empty line of a line's height; the others (plain, and after one "^")
// run on with the lines before them.
const line_wrapped: u32 = 2;
const line_blank: u32 = 3;

/// The surface the popup draws its text on: its frame's.
fn drawing_frame(cx: &mut UiCx<'_>, id: WindowId) -> SurfaceAt {
	SurfaceAt::Form(popup(cx, id).frame.expect("a popup has its frame"))
}

fn set_fonts(cx: &mut UiCx<'_>, surface: SurfaceAt, id: WindowId) {
	let fonts = popup(cx, id).fonts;
	let es = &*cx.es;
	match surface {
		SurfaceAt::Form(form) => cx
			.ui
			.windows
			.part_mut::<Form>(form)
			.surface
			.set_font(es, fonts[0], fonts[1], fonts[2], fonts[3]),
		SurfaceAt::Engine(s) => {
			let mut lent = std::mem::take(&mut cx.es.surfaces[s]);
			let r = lent.set_font(cx.es, fonts[0], fonts[1], fonts[2], fonts[3]);
			cx.es.surfaces[s] = lent;
			r
		}
	};
}

/// The text's styles and fonts on the frame's surface.
fn set_styles(cx: &mut UiCx<'_>, id: WindowId) {
	let surface = drawing_frame(cx, id);
	let p = popup(cx, id);
	let (colors, shadows, dx, dy) = (p.text_colors, p.shadow_colors, p.shadow_dx, p.shadow_dy);
	let s = surface.get(cx);
	let style = |k: usize| {
		(
			colors[k] as u32,
			shadows[k] as u32,
			dx[k] as u32,
			dy[k] as u32,
		)
	};
	let (a, b, c, d) = style(0);
	s.set_style0(a, b, c, d);
	let (a, b, c, d) = style(1);
	s.set_style_braces(a, b, c, d);
	let (a, b, c, d) = style(2);
	s.set_style_brackets(a, b, c, d);
	let (a, b, c, d) = style(3);
	s.set_style1(a, b, c, d);
	set_fonts(cx, surface, id);
}

/// The popup in its owner keeps the owner's available space.
fn place_in_owner(cx: &mut UiCx<'_>, id: WindowId, height: i32, spacing: i32) {
	Popup::set_choice_height(cx, id, height);
	Popup::set_choice_spacing(cx, id, spacing);
	let (x, y) = {
		let p = popup(cx, id);
		(p.owner_x, p.owner_y)
	};
	Popup::set_position(cx, id, x, y);
	choices_part(cx, id).flags |= ListBoxBase::fixed_height | ListBoxBase::fixed_width;
}

fn jgl_set_scale(cx: &mut UiCx<'_>, x: u32, y: u32, divisor: u32) {
	if cx.es.jgl.is_some() {
		Graphsy::set_sprite_scale(&mut cx.es.jgl_state, x, y, divisor);
	}
}

fn text_width(cx: &mut UiCx<'_>, surface: SurfaceAt, text: Option<&[u8]>) -> i32 {
	Surface::text_width(cx, surface, text) as i32
}

/// The text's lines: each its text and its kind, by the list's cursor.
fn line_kind(cx: &UiCx<'_>, lines: &civ3_engine::ui::name_list::NameList) -> u32 {
	if lines.list.first.is_none() {
		return 0;
	}
	lines
		.list
		.current(&cx.es.name_nodes)
		.map_or(0, |item| cx.es.name_items[item].unknown_8)
}

fn line_name(cx: &UiCx<'_>, lines: &civ3_engine::ui::name_list::NameList) -> Option<Vec<u8>> {
	if lines.list.first.is_none() {
		return None;
	}
	lines.cursor_name(cx.es).map(<[u8]>::to_vec)
}

impl Popup {
	/// (slot 0x184) The layout: the text's styles, the margins (half again
	/// on a screen 1024 or more wide, unless the popup is big), the
	/// picture's place, the width (the choices', the title's and a
	/// picker's, at the least), the choices' default and notices by their
	/// kind, the text's height, the buttons' size and the popup's. 0, or
	/// the choices' layout's error where the popup in its owner has the
	/// flag 2.
	pub fn prepare(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		set_styles(cx, id);
		let flags = popup(cx, id).flags;
		// The rows of buttons: those before the choices, Cancel's and OK's.
		{
			let p = popup(cx, id);
			p.unknown_1f88 = p.script_button_count;
			if flags & Popup::cancel != 0 {
				p.unknown_1f88 += 1;
			}
			if flags & (Popup::no_ok | Popup::hidden) == 0 {
				p.unknown_1f88 += 1;
			}
		}

		// The margins.
		let has_jgl = cx.es.jgl.is_some();
		let wide = match cx.es.jgl {
			Some(g) => cx.es.jgl_state.graphsy_objects[g].screen_width() >= 0x400,
			None => false,
		};
		let p = popup(cx, id);
		if p.owner.is_some() {
			p.button_bottom = 0;
			p.button_gap = p.text_flags[1] as i32;
		} else if flags & Popup::big == 0 && has_jgl && wide {
			p.button_bottom = (p.text_flags[0] as i32 * 3) / 2;
			p.button_gap = (p.text_flags[1] as i32 * 3) / 2;
		} else {
			p.button_bottom = p.text_flags[0] as i32;
			p.button_gap = p.text_flags[1] as i32;
		}
		p.unknown_1fc0 = p.text_margins[2];
		p.unknown_1fc4 = p.text_margins[3];
		p.unknown_1fc8[0] = p.text_margins[0];
		p.unknown_1fc8[1] = p.text_margins[1];

		// The picture beside the text, scaled, and its gap from the text
		// where there is text.
		if let Some(picture) = p.unknown_13d8 {
			let gap = if p.texts.list.count != 0 {
				p.button_gap
			} else {
				0
			};
			let (num, den) = (p.unknown_1fdc[0], p.unknown_1fdc[1]);
			if den == 0 {
				divide_error("Popup::prepare");
			}
			let (tw, th) = {
				let s = &cx.es.sprites[picture];
				(s.trimmed_width, s.trimmed_height)
			};
			let p = popup(cx, id);
			p.unknown_1fac[1] = (tw * num) / den + p.button_bottom + gap;
			p.unknown_1fac[2] = (th * num) / den;
		} else {
			p.unknown_1fac[1] = 0;
			p.unknown_1fac[2] = 0;
		}
		let button_font = popup(cx, id).button_fonts[0].expect("a popup has its buttons' font");
		let button_font_height = cx.es.fonts[button_font].baseline_height;

		if popup(cx, id).owner.is_some() {
			let p = popup(cx, id);
			let height = p.owner_width
				- (p.button_bottom + p.button_bottom)
				- p.text_margins[1]
				- p.text_margins[0];
			let buttons = if p.unknown_1f88 != 0 {
				p.button_height
			} else {
				0
			};
			let spacing = p.owner_height - p.unknown_1fc4 - p.unknown_1fc0 - buttons;
			place_in_owner(cx, id, height, spacing);
		}
		let choices = popup(cx, id).choices_id();
		PopupChoices::measure_choices(cx, choices);

		// The width: in its owner, the choices'; else the widest of the
		// choices, the picture, the title and a picker's choice, and the
		// margins.
		let own = SurfaceAt::Form(id);
		let choice_width = |cx: &mut UiCx<'_>| {
			let part = cx.ui.windows.part::<ListBoxBase>(choices);
			if part.window_width != 0 {
				part.window_width
			} else {
				part.width
			}
		};
		if popup(cx, id).owner.is_some() {
			let width = choice_width(cx);
			let part = cx.ui.windows.part::<ListBoxBase>(choices);
			let height = if part.window_height != 0 {
				part.window_height
			} else {
				part.height
			};
			let p = popup(cx, id);
			p.width = width;
			p.height = height;
		} else {
			let measured = choice_width(cx);
			let picture_room = popup(cx, id).unknown_1fac[1];
			popup(cx, id).width = if measured > picture_room {
				choice_width(cx)
			} else {
				picture_room
			};
			if let Some(title_font) = cx.ui.windows.window(id).title_font {
				let es = &*cx.es;
				cx.ui.windows.part_mut::<Form>(id).surface.set_font(
					es,
					Some(title_font),
					None,
					None,
					None,
				);
				let title = popup(cx, id).title.clone();
				let width = popup(cx, id).width;
				let measured = text_width(cx, own, title.as_deref());
				popup(cx, id).width = if width > measured {
					width
				} else {
					text_width(cx, own, title.as_deref())
				};
				let frame = drawing_frame(cx, id);
				set_fonts(cx, frame, id);
			}
			let mut least = 0;
			if let Some(picker) = cx.es.text_param_lists[0].picker {
				if let Some(selected) = Picker::selected_text(cx, picker) {
					let mut width = text_width(cx, own, Some(&selected));
					width = if width < 200 {
						200
					} else {
						text_width(cx, own, Some(&selected))
					};
					least = width + popup(cx, id).unknown_1fac[1] + 50;
				}
			}
			let p = popup(cx, id);
			let w = p.width.max(least);
			p.width = if p.text_style == -1 {
				w + p.button_bottom + p.button_bottom
			} else {
				p.button_bottom + p.text_style + w
			};
		}
		let window_height = cx.ui.windows.part::<ListBoxBase>(choices).window_height;
		popup(cx, id).unknown_1f9c[0] = window_height;

		// Each control gives its selected value to the running popup.
		let preset = popup(cx, id).preset;
		match cx.ui.windows.part::<PopupChoices>(choices).kind {
			u32::MAX => {}
			PopupChoices::check_kind => {
				CheckBoxState::of_mut(&mut cx.ui.windows, choices).on_choose =
					Some(CheckBoxChoose::popup_answer_checked);
			}
			PopupChoices::list_kind => {
				if preset != -1 {
					ListBox::select(cx, choices, preset);
				} else {
					ListBox::select_row(cx, choices, 0, 1);
				}
				cx.ui.windows.part_mut::<ListBox>(choices).on_chosen =
					Some(ListBoxChosen::popup_answer_chosen);
			}
			PopupChoices::text_kind => {
				if preset != -1 {
					TextFieldGroupState::set_limits(cx, choices, preset as u32);
				}
			}
			PopupChoices::grid_kind => {
				let (handlers, scale) = {
					let p = popup(cx, id);
					(p.unknown_2038, p.unknown_1fdc)
				};
				let grid = ChoiceGridState::of_mut(&mut cx.ui.windows, choices);
				grid.select_picture = handlers[0];
				grid.press_handlers[5] = handlers[1];
				grid.draw_picture = handlers[2].map(|press| match press {});
				grid.scale_num = scale[0];
				grid.scale_den = scale[1];
			}
			_ => {
				if preset != -1 {
					list_part_select_id(cx, choices, preset);
				} else {
					cx.ui.windows.part_mut::<ListBoxBase>(choices).selected = 0;
				}
				RadioListState::of_mut(&mut cx.ui.windows, choices).on_choice =
					Some(RadioListChoice::popup_answer_choice);
			}
		}

		// The text's height, its lines measured in runs between the lines
		// that wrap or are blank, in the width the margins and the picture
		// leave.
		let mut lines = std::mem::take(&mut popup(cx, id).texts);
		if lines.list.count - 1 >= 0 {
			lines.list.index = 0;
			lines.list.cursor = lines.list.first;
		}
		let p = popup(cx, id);
		let width =
			p.width - (p.button_bottom + p.button_bottom) - p.unknown_1460 - p.unknown_1fac[1];
		let frame = drawing_frame(cx, id);
		popup(cx, id).unknown_1fac[0] = 0;
		let grow = |cx: &mut UiCx<'_>, h: i32| popup(cx, id).unknown_1fac[0] += h;
		let kind = line_kind(cx, &lines);
		if kind == line_blank || kind == line_wrapped {
			let h = if kind == line_blank {
				Surface::line_height(cx, frame) as i32
			} else {
				let name = line_name(cx, &lines);
				Surface::wrap(cx, frame, name.as_deref(), width, None, None) as i32
			};
			grow(cx, h);
			Surface::begin_text_measure(cx, frame, None, width);
		} else {
			let name = line_name(cx, &lines);
			Surface::begin_text_measure(cx, frame, name.as_deref(), width);
		}
		for _ in 0..(lines.list.count - 1).max(0) {
			if lines.list.first.is_some() {
				let cursor = lines.list.cursor.expect("a list with nodes has its cursor");
				lines.list.cursor = cx.es.name_nodes[cursor].next;
				lines.list.index += 1;
				if lines.list.index == lines.list.count {
					lines.list.index = 0;
				}
			}
			let text = if lines.list.cursor.is_some() {
				line_name(cx, &lines)
			} else {
				None
			};
			let k = line_kind(cx, &lines);
			if k == 0 {
				let name = line_name(cx, &lines);
				Surface::append_text_measure(cx, frame, name.as_deref());
				continue;
			}
			let ended = Surface::end_text_measure(cx, frame) as i32;
			grow(cx, ended);
			if k == line_wrapped || k == line_blank {
				let h = if k == line_wrapped {
					Surface::wrap(cx, own, text.as_deref(), width, None, None) as i32
				} else {
					Surface::line_height(cx, frame) as i32
				};
				grow(cx, h);
				Surface::begin_text_measure(cx, frame, None, width);
			} else {
				let name = line_name(cx, &lines);
				Surface::begin_text_measure(cx, frame, name.as_deref(), width);
			}
		}
		popup(cx, id).texts = lines;
		let ended = Surface::end_text_measure(cx, frame) as i32;
		grow(cx, ended);
		let text_height = popup(cx, id).unknown_1fac[0];

		// The buttons: a row's height, and their width in what the margins
		// and the gaps between them leave.
		let p = popup(cx, id);
		let rows = p.unknown_1f88;
		if rows != 0 {
			p.button_height = (button_font_height * 7) / 4;
			let room = -(p.button_bottom + p.button_bottom) + p.width - (rows - 1) * p.button_gap;
			p.button_width = room / rows;
		} else {
			p.button_height = 0;
			p.button_width = 0;
		}
		if p.owner.is_some() && p.flags & 2 != 0 {
			let spacing =
				p.owner_height - (p.button_gap + p.button_gap) - text_height - p.button_height;
			Popup::set_choice_spacing(cx, id, spacing);
			let error = PopupChoices::measure_choices(cx, choices);
			if error != 0 {
				return error;
			}
		}
		crate::dispatch::layout_buttons(cx, id);
		if popup(cx, id).flags & Popup::hidden != 0 {
			popup(cx, id).button_height = 0;
		}

		// The popup's size: its owner's, or the text's (or the picture's,
		// whichever is higher), the choices' and the buttons' with the gaps
		// and the margins.
		let tallest = |p: &Popup| p.unknown_1fac[0].max(p.unknown_1fac[2]);
		if popup(cx, id).owner.is_some() {
			let p = popup(cx, id);
			let height = p.owner_width
				- (p.button_bottom + p.button_bottom)
				- p.unknown_1fc8[1]
				- p.unknown_1fc8[0];
			let text = tallest(p);
			let buttons = if p.unknown_1f88 != 0 {
				p.button_height
			} else {
				0
			};
			let spacing = p.owner_height - p.unknown_1fc4 - buttons - text - p.unknown_1fc0;
			place_in_owner(cx, id, height, spacing);
		}
		if popup(cx, id).owner.is_some() {
			let p = popup(cx, id);
			p.width = p.owner_width;
			p.height = p.owner_height;
			if cx.ui.windows.part::<PopupChoices>(choices).kind == u32::MAX {
				popup(cx, id).unknown_1f9c[0] = 0;
				cx.ui.windows.part_mut::<ListBoxBase>(choices).window_height = 0;
			}
		} else {
			let p = popup(cx, id);
			let h = tallest(p)
				+ p.button_bottom
				+ p.button_bottom
				+ p.unknown_1f9c[0]
				+ p.button_height;
			p.height = h;
			if p.unknown_1f9c[0] != 0 {
				p.height = p.button_gap + h;
			}
			if p.button_height != 0 {
				p.height += p.button_gap;
			}
			p.height = p.height + p.unknown_1fc4 + p.unknown_1fc0;
			p.width = p.width + p.unknown_1fc8[1] + p.unknown_1fc8[0];
		}

		// Where the choices go (popup_show's), in the frame.
		let p = popup(cx, id);
		let framed = p.frame != Some(id);
		let left =
			p.button_bottom + if framed { p.x } else { 0 } + p.unknown_1fc8[0] + p.unknown_1fac[1];
		let top =
			p.unknown_1fac[0] + if framed { p.y } else { 0 } + p.unknown_1fc0 + p.button_bottom;
		cx.ui.popup_choices_left = left;
		cx.ui.popup_choices_top = top;
		crate::dispatch::finish_layout(cx, id);
		0
	}

	/// (slot 0x58) The draw of the text: in its own window, the window moved
	/// to its place and its background tiled (popup_13dc's surface, or the
	/// window's colour where it has none or an owner); in a frame, at its
	/// place in the frame. Then its picture beside the text, scaled, and the
	/// text's lines in their styles, in the width the margins leave; where
	/// the choices go after them.
	pub fn draw_text(cx: &mut UiCx<'_>, id: WindowId) {
		jgl_set_scale(cx, 1, 1, 1);
		let own = SurfaceAt::Form(id);
		cx.engine(|calls, ui| ui.windows.part_mut::<Form>(id).surface.reset_links(calls));
		let p = popup(cx, id);
		let mut x = p.button_bottom + p.unknown_1fc8[0] + p.unknown_1460;
		let mut y = p.button_bottom + p.unknown_1fc0;
		let top = y;
		if p.frame == Some(id) {
			let (px, py) = (p.x, p.y);
			Window::r#move(cx, id, px as u32, py as u32);
			if crate::dispatch::draw_background(cx, id) == 0 {
				// The tiled background; popup_13dc's other two words, which
				// no code sets, are always null.
				let p = popup(cx, id);
				let (background, owner, colour) = (p.unknown_13dc[0], p.owner, p.unknown_1fdc[2]);
				match background {
					Some(background) if owner.is_none() => {
						let (w, h) = match cx.ui.windows.part::<Form>(id).surface.jgl_surface {
							Some(jgl) => {
								let s = &cx.es.jgl_state.surfaces[jgl];
								(s.get_width(), s.get_height())
							}
							None => (0, 0),
						};
						cx.with_surfaces(own, background, |calls, onto, source| {
							let es = civ3_engine::pcx::SurfaceOwner::es(calls);
							onto.tile(es, Some(source), 0, 0, 0, 0, w, h)
						});
					}
					_ => {
						Form::clear(cx, id, colour as u32);
					}
				}
			}
		} else {
			crate::dispatch::draw_background(cx, id);
			let p = popup(cx, id);
			x += p.x;
			y += p.y;
		}
		// The picture, scaled by unknown_1fdc's two words, at its origin;
		// the draw hook (unknown_2038's third word) is always null, as the
		// constructor and the reset leave it.
		if let Some(picture) = popup(cx, id).unknown_13d8 {
			let (num, den) = {
				let p = popup(cx, id);
				(p.unknown_1fdc[0], p.unknown_1fdc[1])
			};
			jgl_set_scale(cx, num as u32, num as u32, den as u32);
			cx.ui.popup_drawing = Some(id);
			let surface = popup(cx, id).frame.map(SurfaceAt::Form);
			if den == 0 {
				divide_error("Popup::draw_text");
			}
			let (ox, oy) = {
				let s = &cx.es.sprites[picture];
				(s.origin_x, s.origin_y)
			};
			let py = y - (oy * num) / den;
			let px = x - (ox * num) / den;
			match surface {
				Some(surface) => {
					crate::art_loader::draw_sprite(
						cx, picture, surface, px as u32, py as u32, None,
					);
				}
				None => {
					let mut lent = std::mem::take(&mut cx.es.sprites[picture]);
					cx.engine(|calls, _| lent.draw(calls, None, px as u32, py as u32, None));
					cx.es.sprites[picture] = lent;
				}
			}
			cx.ui.popup_drawing = None;
			jgl_set_scale(cx, 1, 1, 1);
		}
		x += popup(cx, id).unknown_1fac[1];
		let finish = |cx: &mut UiCx<'_>, bottom: i32| {
			let p = popup(cx, id);
			let left = x - p.unknown_1fac[1] - p.unknown_1460;
			let least = p.unknown_1fac[2] + top;
			cx.ui.popup_choices_left = left;
			cx.ui.popup_choices_top = bottom.max(least);
		};
		if popup(cx, id).unknown_1fac[0] == 0 {
			return finish(cx, y);
		}
		set_styles(cx, id);
		let p = popup(cx, id);
		let width = p.width
			- p.unknown_1fc8[1]
			- (p.button_bottom + p.button_bottom)
			- p.unknown_1fc8[0]
			- p.unknown_1fac[1]
			- p.unknown_1460;
		let frame = drawing_frame(cx, id);
		let mut texts = std::mem::take(&mut popup(cx, id).texts);
		let bottom =
			Surface::draw_paragraphs(cx, frame, &mut texts, x as u32, y, width as u32, 0) as i32;
		popup(cx, id).texts = texts;
		finish(cx, bottom);
	}
}
