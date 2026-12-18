//! The popup's layout of its text and its draw of it, the slots that
//! popup_show calls before it makes the popup's window (ready, 0x184) and
//! after it places it (place, 0x58). The layout measures the text's lines,
//! the picture beside them and the buttons' row, and sizes the popup; the
//! draw fills its background, draws its picture and its text, and leaves
//! where the choices go.

use civ3_base::x86::divide_error;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::WindowId;
use civ3_jgl::graphsy::JglSystem;

use crate::check_box::{CheckBoxChoose, CheckBoxState};
use crate::choice_grid::SpriteBoxState;
use crate::controls::list_box::list_part_select_id;
use crate::edit_group::EditGroupState;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::list_box::{ListBox, ListBoxBase, ListBoxChosen};
use crate::picker::ComboBox;
use crate::popup::popup_setters::{choices_part, popup};
use crate::popup::{BasePopup, Dialogs};
use crate::radio_list::{RadioButtonChoice, RadioButtonState};
use crate::state::UiCx;

// A line's kind (its item's word +8, popup_add_text's from its leading
// carets): after "^^" a line on its own, which is wrapped, and a lone "^"
// an empty line of a line's height; the others (plain, and after one "^")
// run on with the lines before them.
const LINE_WRAPPED: u32 = 2;
const LINE_BLANK: u32 = 3;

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
			.part_mut::<GraphicWindow>(form)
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
	let popup_data = popup(cx, id);
	let (colors, shadows, dx, dy) = (
		popup_data.text_colors,
		popup_data.shadow_colors,
		popup_data.shadow_dx,
		popup_data.shadow_dy,
	);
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
	s.set_text_color(a, b, c, d);
	let (a, b, c, d) = style(1);
	s.set_text_color2(a, b, c, d);
	let (a, b, c, d) = style(2);
	s.set_text_color3(a, b, c, d);
	let (a, b, c, d) = style(3);
	s.set_text_color_hyper(a, b, c, d);
	set_fonts(cx, surface, id);
}

/// The popup in its owner keeps the owner's available space.
fn place_in_owner(cx: &mut UiCx<'_>, id: WindowId, height: i32, spacing: i32) {
	BasePopup::set_choice_height(cx, id, height);
	BasePopup::set_choice_spacing(cx, id, spacing);
	let (x, y) = {
		let popup_data = popup(cx, id);
		(popup_data.owner_x, popup_data.owner_y)
	};
	BasePopup::set_position(cx, id, x, y);
	choices_part(cx, id).flags |= ListBoxBase::FIXED_HEIGHT | ListBoxBase::FIXED_WIDTH;
}

fn jgl_set_scale(cx: &mut UiCx<'_>, x: u32, y: u32, divisor: u32) {
	if cx.es.jgl.is_some() {
		JglSystem::set_sprite_scale(&mut cx.es.jgl_state, x, y, divisor);
	}
}

fn text_width(cx: &mut UiCx<'_>, surface: SurfaceAt, text: Option<&[u8]>) -> i32 {
	Buffer::text_width(cx, surface, text) as i32
}

/// The text's lines: each its text and its kind, by the list's cursor.
fn line_kind(cx: &UiCx<'_>, lines: &civ3_engine::ui::name_list::NameList) -> u32 {
	if lines.list.first.is_none() {
		return 0;
	}
	lines
		.list
		.current(&cx.es.name_nodes)
		.map_or(0, |item| cx.es.name_items[item].metadata)
}

fn line_name(cx: &UiCx<'_>, lines: &civ3_engine::ui::name_list::NameList) -> Option<Vec<u8>> {
	lines.list.first?;
	lines.cursor_name(cx.es).map(<[u8]>::to_vec)
}

impl BasePopup {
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
		// OK and Cancel share the row with the script's buttons.
		{
			let popup_data = popup(cx, id);
			popup_data.button_count = popup_data.script_button_count;
			if flags & BasePopup::CANCEL != 0 {
				popup_data.button_count += 1;
			}
			if flags & (BasePopup::NO_OK | BasePopup::HIDDEN) == 0 {
				popup_data.button_count += 1;
			}
		}

		// The margins.
		let has_jgl = cx.es.jgl.is_some();
		let wide = match cx.es.jgl {
			Some(g) => cx.es.jgl_state.graphsy_objects[g].screen_width() >= 0x400,
			None => false,
		};
		let popup_data = popup(cx, id);
		if popup_data.owner.is_some() {
			popup_data.scaled_margin_padding = 0;
			popup_data.scaled_object_padding = popup_data.object_padding as i32;
		} else if flags & BasePopup::BIG == 0 && has_jgl && wide {
			popup_data.scaled_margin_padding = (popup_data.margin_padding as i32 * 3) / 2;
			popup_data.scaled_object_padding = (popup_data.object_padding as i32 * 3) / 2;
		} else {
			popup_data.scaled_margin_padding = popup_data.margin_padding as i32;
			popup_data.scaled_object_padding = popup_data.object_padding as i32;
		}
		popup_data.margin_top = popup_data.edge_padding[2];
		popup_data.margin_bottom = popup_data.edge_padding[3];
		popup_data.margin_left = popup_data.edge_padding[0];
		popup_data.margin_right = popup_data.edge_padding[1];

		// The picture beside the text, scaled, and its gap from the text
		// where there is text.
		if let Some(picture) = popup_data.inline_picture {
			let gap = if popup_data.texts.list.count != 0 {
				popup_data.scaled_object_padding
			} else {
				0
			};
			let (num, den) = (popup_data.sprite_scale_num, popup_data.sprite_scale_den);
			if den == 0 {
				divide_error("Popup::prepare");
			}
			let (tw, th) = {
				let s = &cx.es.sprites[picture];
				(s.trimmed_width, s.trimmed_height)
			};
			let popup_data = popup(cx, id);
			popup_data.picture_space = (tw * num) / den + popup_data.scaled_margin_padding + gap;
			popup_data.picture_height = (th * num) / den;
		} else {
			popup_data.picture_space = 0;
			popup_data.picture_height = 0;
		}
		let button_font = popup(cx, id).button_fonts[0].expect("a popup has its buttons' font");
		let button_font_height = cx.es.fonts[button_font].baseline_height;

		if popup(cx, id).owner.is_some() {
			let popup_data = popup(cx, id);
			let height = popup_data.owner_width
				- (popup_data.scaled_margin_padding + popup_data.scaled_margin_padding)
				- popup_data.edge_padding[1]
				- popup_data.edge_padding[0];
			let buttons = if popup_data.button_count != 0 {
				popup_data.button_height
			} else {
				0
			};
			let spacing = popup_data.owner_height
				- popup_data.margin_bottom
				- popup_data.margin_top
				- buttons;
			place_in_owner(cx, id, height, spacing);
		}
		let choices = popup(cx, id).choices_id();
		Dialogs::measure_choices(cx, choices);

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
			let popup_data = popup(cx, id);
			popup_data.width = width;
			popup_data.height = height;
		} else {
			let measured = choice_width(cx);
			let picture_room = popup(cx, id).picture_space;
			popup(cx, id).width = if measured > picture_room {
				choice_width(cx)
			} else {
				picture_room
			};
			if let Some(title_font) = cx.ui.windows.window(id).title_font {
				let es = &*cx.es;
				cx.ui
					.windows
					.part_mut::<GraphicWindow>(id)
					.surface
					.set_font(es, Some(title_font), None, None, None);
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
			if let Some(picker) = cx.es.text_param_lists[0].picker
				&& let Some(selected) = ComboBox::current_string(cx, picker)
			{
				let mut width = text_width(cx, own, Some(&selected));
				width = if width < 200 {
					200
				} else {
					text_width(cx, own, Some(&selected))
				};
				least = width + popup(cx, id).picture_space + 50;
			}
			let popup_data = popup(cx, id);
			let w = popup_data.width.max(least);
			popup_data.width = if popup_data.text_style == -1 {
				w + popup_data.scaled_margin_padding + popup_data.scaled_margin_padding
			} else {
				popup_data.scaled_margin_padding + popup_data.text_style + w
			};
		}
		let window_height = cx.ui.windows.part::<ListBoxBase>(choices).window_height;
		popup(cx, id).choices_height = window_height;

		// Each control gives its selected value to the running popup.
		let preset = popup(cx, id).preset;
		match cx.ui.windows.part::<Dialogs>(choices).kind {
			u32::MAX => {}
			Dialogs::CHECK_KIND => {
				CheckBoxState::of_mut(&mut cx.ui.windows, choices).on_choose =
					Some(CheckBoxChoose::PopupAnswerChecked);
			}
			Dialogs::LIST_KIND => {
				if preset != -1 {
					ListBox::set_selected_id(cx, choices, preset);
				} else {
					ListBox::set_selected_pos(cx, choices, 0, 1);
				}
				cx.ui.windows.part_mut::<ListBox>(choices).on_chosen =
					Some(ListBoxChosen::PopupAnswerChosen);
			}
			Dialogs::TEXT_KIND => {
				if preset != -1 {
					EditGroupState::set_text_limits(cx, choices, preset as u32);
				}
			}
			Dialogs::GRID_KIND => {
				let (handlers, scale_num, scale_den) = {
					let popup_data = popup(cx, id);
					(
						popup_data.grid_handlers,
						popup_data.sprite_scale_num,
						popup_data.sprite_scale_den,
					)
				};
				let grid = SpriteBoxState::of_mut(&mut cx.ui.windows, choices);
				grid.select_picture = handlers[0];
				grid.press_handlers[5] = handlers[1];
				grid.draw_picture = handlers[2].map(|press| match press {});
				grid.scale_num = scale_num;
				grid.scale_den = scale_den;
			}
			_ => {
				if preset != -1 {
					list_part_select_id(cx, choices, preset);
				} else {
					cx.ui.windows.part_mut::<ListBoxBase>(choices).selected = 0;
				}
				RadioButtonState::of_mut(&mut cx.ui.windows, choices).on_choice =
					Some(RadioButtonChoice::PopupAnswerChoice);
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
		let popup_data = popup(cx, id);
		let width = popup_data.width
			- (popup_data.scaled_margin_padding + popup_data.scaled_margin_padding)
			- popup_data.content_indent
			- popup_data.picture_space;
		let frame = drawing_frame(cx, id);
		popup(cx, id).text_height = 0;
		let grow = |cx: &mut UiCx<'_>, h: i32| popup(cx, id).text_height += h;
		let kind = line_kind(cx, &lines);
		if kind == LINE_BLANK || kind == LINE_WRAPPED {
			let h = if kind == LINE_BLANK {
				Buffer::line_height(cx, frame) as i32
			} else {
				let name = line_name(cx, &lines);
				Buffer::wrap(cx, frame, name.as_deref(), width, None, None) as i32
			};
			grow(cx, h);
			Buffer::begin_text_measure(cx, frame, None, width);
		} else {
			let name = line_name(cx, &lines);
			Buffer::begin_text_measure(cx, frame, name.as_deref(), width);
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
				Buffer::append_text_measure(cx, frame, name.as_deref());
				continue;
			}
			let ended = Buffer::end_text_measure(cx, frame) as i32;
			grow(cx, ended);
			if k == LINE_WRAPPED || k == LINE_BLANK {
				let h = if k == LINE_WRAPPED {
					Buffer::wrap(cx, own, text.as_deref(), width, None, None) as i32
				} else {
					Buffer::line_height(cx, frame) as i32
				};
				grow(cx, h);
				Buffer::begin_text_measure(cx, frame, None, width);
			} else {
				let name = line_name(cx, &lines);
				Buffer::begin_text_measure(cx, frame, name.as_deref(), width);
			}
		}
		popup(cx, id).texts = lines;
		let ended = Buffer::end_text_measure(cx, frame) as i32;
		grow(cx, ended);
		let text_height = popup(cx, id).text_height;

		// The buttons: a row's height, and their width in what the margins
		// and the gaps between them leave.
		let popup_data = popup(cx, id);
		let button_count = popup_data.button_count;
		if button_count != 0 {
			popup_data.button_height = (button_font_height * 7) / 4;
			let room = -(popup_data.scaled_margin_padding + popup_data.scaled_margin_padding)
				+ popup_data.width
				- (button_count - 1) * popup_data.scaled_object_padding;
			popup_data.button_width = room / button_count;
		} else {
			popup_data.button_height = 0;
			popup_data.button_width = 0;
		}
		if popup_data.owner.is_some() && popup_data.flags & 2 != 0 {
			let spacing = popup_data.owner_height
				- (popup_data.scaled_object_padding + popup_data.scaled_object_padding)
				- text_height
				- popup_data.button_height;
			BasePopup::set_choice_spacing(cx, id, spacing);
			let error = Dialogs::measure_choices(cx, choices);
			if error != 0 {
				return error;
			}
		}
		crate::dispatch::on_adjust_button_width(cx, id);
		if popup(cx, id).flags & BasePopup::HIDDEN != 0 {
			popup(cx, id).button_height = 0;
		}

		// The popup's size: its owner's, or the text's (or the picture's,
		// whichever is higher), the choices' and the buttons' with the gaps
		// and the margins.
		let tallest = |p: &BasePopup| p.text_height.max(p.picture_height);
		if popup(cx, id).owner.is_some() {
			let popup_data = popup(cx, id);
			let height = popup_data.owner_width
				- (popup_data.scaled_margin_padding + popup_data.scaled_margin_padding)
				- popup_data.margin_right
				- popup_data.margin_left;
			let text = tallest(popup_data);
			let buttons = if popup_data.button_count != 0 {
				popup_data.button_height
			} else {
				0
			};
			let spacing = popup_data.owner_height
				- popup_data.margin_bottom
				- buttons
				- text
				- popup_data.margin_top;
			place_in_owner(cx, id, height, spacing);
		}
		if popup(cx, id).owner.is_some() {
			let popup_data = popup(cx, id);
			popup_data.width = popup_data.owner_width;
			popup_data.height = popup_data.owner_height;
			if cx.ui.windows.part::<Dialogs>(choices).kind == u32::MAX {
				popup(cx, id).choices_height = 0;
				cx.ui.windows.part_mut::<ListBoxBase>(choices).window_height = 0;
			}
		} else {
			let popup_data = popup(cx, id);
			let h = tallest(popup_data)
				+ popup_data.scaled_margin_padding
				+ popup_data.scaled_margin_padding
				+ popup_data.choices_height
				+ popup_data.button_height;
			popup_data.height = h;
			if popup_data.choices_height != 0 {
				popup_data.height = popup_data.scaled_object_padding + h;
			}
			if popup_data.button_height != 0 {
				popup_data.height += popup_data.scaled_object_padding;
			}
			popup_data.height =
				popup_data.height + popup_data.margin_bottom + popup_data.margin_top;
			popup_data.width = popup_data.width + popup_data.margin_right + popup_data.margin_left;
		}

		// Where the choices go (popup_show's), in the frame.
		let popup_data = popup(cx, id);
		let framed = popup_data.frame != Some(id);
		let left = popup_data.scaled_margin_padding
			+ if framed { popup_data.x } else { 0 }
			+ popup_data.margin_left
			+ popup_data.picture_space;
		let top = popup_data.text_height
			+ if framed { popup_data.y } else { 0 }
			+ popup_data.margin_top
			+ popup_data.scaled_margin_padding;
		cx.ui.popup_choices_left = left;
		cx.ui.popup_choices_top = top;
		crate::dispatch::on_post_calculate_dimensions(cx, id);
		0
	}

	/// (slot 0x58) The draw of the text: in its own window, the window moved
	/// to its place and its background tiled (the first background surface, or the
	/// window's colour where it has none or an owner); in a frame, at its
	/// place in the frame. Then its picture beside the text, scaled, and the
	/// text's lines in their styles, in the width the margins leave; where
	/// the choices go after them.
	pub fn draw_text(cx: &mut UiCx<'_>, id: WindowId) {
		jgl_set_scale(cx, 1, 1, 1);
		let own = SurfaceAt::Form(id);
		cx.engine(|calls, ui| {
			ui.windows
				.part_mut::<GraphicWindow>(id)
				.surface
				.clear_links(calls)
		});
		let popup_data = popup(cx, id);
		let mut x =
			popup_data.scaled_margin_padding + popup_data.margin_left + popup_data.content_indent;
		let mut y = popup_data.scaled_margin_padding + popup_data.margin_top;
		let top = y;
		if popup_data.frame == Some(id) {
			let (px, py) = (popup_data.x, popup_data.y);
			Window::r#move(cx, id, px as u32, py as u32);
			if crate::dispatch::on_draw_background(cx, id) == 0 {
				// Only the first background is ever set.
				let popup_data = popup(cx, id);
				let (background, owner, colour) = (
					popup_data.backgrounds[0],
					popup_data.owner,
					popup_data.background_color,
				);
				match background {
					Some(background) if owner.is_none() => {
						let (w, h) =
							match cx.ui.windows.part::<GraphicWindow>(id).surface.jgl_buffer {
								Some(jgl) => {
									let s = &cx.es.jgl_state.surfaces[jgl];
									(s.width(), s.height())
								}
								None => (0, 0),
							};
						cx.with_surfaces(own, background, |calls, onto, source| {
							let es = civ3_engine::pcx::BufferOwner::es(calls);
							onto.tile(es, Some(source), 0, 0, 0, 0, w, h)
						});
					}
					_ => {
						GraphicWindow::fill(cx, id, colour as u32);
					}
				}
			}
		} else {
			crate::dispatch::on_draw_background(cx, id);
			let popup_data = popup(cx, id);
			x += popup_data.x;
			y += popup_data.y;
		}
		// The draw hook stays null, so the scaled picture uses its own origin.
		if let Some(picture) = popup(cx, id).inline_picture {
			let (num, den) = {
				let popup_data = popup(cx, id);
				(popup_data.sprite_scale_num, popup_data.sprite_scale_den)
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
		x += popup(cx, id).picture_space;
		let finish = |cx: &mut UiCx<'_>, bottom: i32| {
			let popup_data = popup(cx, id);
			let left = x - popup_data.picture_space - popup_data.content_indent;
			let least = popup_data.picture_height + top;
			cx.ui.popup_choices_left = left;
			cx.ui.popup_choices_top = bottom.max(least);
		};
		if popup(cx, id).text_height == 0 {
			return finish(cx, y);
		}
		set_styles(cx, id);
		let popup_data = popup(cx, id);
		let width = popup_data.width
			- popup_data.margin_right
			- (popup_data.scaled_margin_padding + popup_data.scaled_margin_padding)
			- popup_data.margin_left
			- popup_data.picture_space
			- popup_data.content_indent;
		let frame = drawing_frame(cx, id);
		let mut texts = std::mem::take(&mut popup(cx, id).texts);
		let bottom =
			Buffer::draw_paragraphs(cx, frame, &mut texts, x as u32, y, width as u32, 0) as i32;
		popup(cx, id).texts = texts;
		finish(cx, bottom);
	}
}
