//! The game's popup form, the setters of a popup's text and its list of
//! choices, its constructor, and its show, which lays it out and runs its
//! modal loop. The original inlines the getters and setters of one field
//! each, the name lists' constructors, the engine's string copies and heap,
//! and the button's setters of its colours and settings.

use civ3_base::FixedString;
use civ3_base::literals::source::STR_SPACE;
use civ3_base::text::cstr;
use civ3_engine::arena::Arena;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::BufferClass;
use civ3_engine::regions::{Spot, WindowId};
use civ3_engine::snippets::text_param_string;
use civ3_engine::timer::Word;
use civ3_engine::ui::name_list::NameList;
use civ3_game::audio_policy::play_civ_sound;
use civ3_game::game::Game;
use civ3_game::net::multiplayer::is_multiplayer;

use crate::art_loader::draw_sprite;
use crate::choice_grid::SpriteBoxState;
use crate::controls::BaseButton;
use crate::controls::FlatButton;
use crate::controls::list_part::choice_list_add;
use crate::edit_group::EditGroupState;
use crate::engine::form::{GraphicWindow, ModalPoll, SurfaceAt, Window};
use crate::engine::window::WindowFrameMetrics;
use crate::engine::window::window_skin::window_frame_set_defaults;
use crate::list_box::{ListBox, ListBoxBase};
use crate::main_screen::GameInterface;
use crate::popup::popup_setters::{choices_part, popup, source_literals};
use crate::popup::{BasePopup, Dialogs, GamePopup, PopupSound};
use crate::state::UiCx;

// The window's style bits that BasePopup::exec adds to the popup's.
/// without an owner, unless its frame has no top
const FRAMED: u32 = 0x1;
/// with an owner
const OWNED: u32 = 0x400000;
/// where the windows' frame has its first sprite [guess: topmost]
const TOPMOST: u32 = 0x10000000;
/// with a picture
const PICTURED: u32 = 0x10000;
/// a hidden or not-now popup's
const HIDDEN_STYLE: u32 = 0x1000;
/// no_frame, or with an owner
const UNFRAMED: u32 = 0x80000;
/// always
const POPUP_STYLE_BIT: u32 = 0x800;

/// The colour white (an inlined getter's with 255, 255, 255), RGB555's,
/// with bit 31 marking the colour as RGB. The originals ask `JGLSys::screen_mask`
/// (slot 0xb4) for it and for the list's frame, which answers 0.
const WHITE: u32 = 0x8000_7fff;

/// The name list's cursor before its first node (its last).
pub(crate) fn list_seek_last(cx: &mut UiCx<'_>, list: &mut NameList) {
	list.seek(cx.es, -1);
}

/// The list's next node's name, or none past the list's end.
pub(crate) fn list_next_name(cx: &mut UiCx<'_>, list: &mut NameList) -> Option<Vec<u8>> {
	list.next(cx.es);
	list.list.cursor?;
	list.cursor_name(cx.es).map(<[u8]>::to_vec)
}

/// A form's surface's width as its jgl surface has it.
pub(crate) fn form_width(cx: &UiCx<'_>, form: WindowId) -> i32 {
	match cx.ui.windows.part::<GraphicWindow>(form).surface.jgl_buffer {
		Some(jgl) => cx.es.jgl_state.surfaces[jgl].width() as i32,
		None => 0,
	}
}

pub(crate) fn form_height(cx: &UiCx<'_>, form: WindowId) -> i32 {
	match cx.ui.windows.part::<GraphicWindow>(form).surface.jgl_buffer {
		Some(jgl) => cx.es.jgl_state.surfaces[jgl].height() as i32,
		None => 0,
	}
}

/// The text of an OK or Cancel button: the popup's own, made from the
/// label (or the built-in text where the game sets none) where it has
/// none, freed where the popup wants no texts.
fn button_text(cx: &mut UiCx<'_>, id: WindowId, ok: bool) {
	let none = popup(cx, id).flags & BasePopup::NO_TEXTS != 0;
	let label = if ok {
		cx.ui.popup_ok_label.clone()
	} else {
		cx.ui.popup_cancel_label.clone()
	};
	let builtin = if ok {
		source_literals::STR_OK
	} else {
		source_literals::STR_CANCEL
	};
	let p = popup(cx, id);
	let text = if ok {
		&mut p.ok_text
	} else {
		&mut p.cancel_text
	};
	if text.is_none() && !none {
		*text = Some(label.unwrap_or_else(|| builtin.to_vec()));
	} else if text.is_some() && none {
		*text = None;
	}
}

/// A button's look from the popup's: its colours (or pictures, where it
/// has all three), its fonts, its text's styles and its settings.
fn style_button(
	cx: &mut UiCx<'_>,
	id: WindowId,
	button: WindowId,
	pictures: Option<[Option<SpriteRef>; 3]>,
) {
	let p = popup(cx, id).clone_look();
	let b = cx.ui.windows.part_mut::<FlatButton>(button);
	match pictures {
		Some(pictures) if pictures.iter().all(Option::is_some) => b.images = pictures,
		_ => {
			for k in 0..3 {
				b.state_fills[k] = p.button_art.state_fills[k];
				for kind in 0..9 {
					b.piece_sprites[kind][k] = p.button_art.piece_sprites[kind][k];
				}
			}
		}
	}
	let es = &*cx.es;
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(button)
		.surface
		.set_font(
			es,
			p.button_fonts[0],
			p.button_fonts[1],
			p.button_fonts[2],
			None,
		);
	crate::dispatch::redraw(cx, button);
	for k in 0..3 {
		let (colour, shadow, dx, dy) = (
			u32::from(p.button_text_colors[k]),
			p.button_shadow_colors[k] as u32,
			p.button_shadow_dx[k],
			p.button_shadow_dy[k],
		);
		match k {
			0 => BaseButton::set_text_color(cx, button, colour, shadow, dx, dy),
			1 => BaseButton::set_text_color2(cx, button, colour, shadow, dx, dy),
			_ => BaseButton::set_text_color3(cx, button, colour, shadow, dx, dy),
		};
	}
	let control = cx.ui.windows.part_mut::<BaseButton>(button);
	control.back_color = i32::from(p.button_back_color);
	control.upper_bevel_color = p.button_upper_bevel_color;
	control.lower_bevel_color = p.button_lower_bevel_color;
	control.bevel_thickness = p.button_bevel_thickness;
	control.border_color = p.button_border_color;
	control.focus_box_color = p.button_focus_box_color;
}

/// What `style_button` reads of the popup.
struct ButtonLook {
	button_art: civ3_engine::state::ButtonArt,
	button_fonts: [Option<civ3_engine::drawing::FontRef>; 3],
	button_text_colors: [u8; 3],
	button_shadow_colors: [i32; 3],
	button_shadow_dx: [i32; 3],
	button_shadow_dy: [i32; 3],
	button_back_color: u8,
	button_upper_bevel_color: i32,
	button_lower_bevel_color: i32,
	button_bevel_thickness: i32,
	button_border_color: i32,
	button_focus_box_color: i32,
}

impl BasePopup {
	fn clone_look(&self) -> ButtonLook {
		ButtonLook {
			button_art: self.button_art,
			button_fonts: self.button_fonts,
			button_text_colors: self.button_text_colors,
			button_shadow_colors: self.button_shadow_colors,
			button_shadow_dx: self.button_shadow_dx,
			button_shadow_dy: self.button_shadow_dy,
			button_back_color: self.button_back_color,
			button_upper_bevel_color: self.button_upper_bevel_color,
			button_lower_bevel_color: self.button_lower_bevel_color,
			button_bevel_thickness: self.button_bevel_thickness,
			button_border_color: self.button_border_color,
			button_focus_box_color: self.button_focus_box_color,
		}
	}
}

/// The game's popup form (popup): what most of the game's messages and
/// questions are shown on.
pub fn popup_form(cx: &mut UiCx<'_>) -> WindowId {
	cx.ui.popup_form.id
}

impl BasePopup {
	/// The popup's picture (its 0x13d8) dropped where it is `picture`, a
	/// sprite of its caller's frame that is about to go, so that no later
	/// show draws a sprite gone.
	pub fn drop_picture(cx: &mut UiCx<'_>, id: WindowId, picture: SpriteRef) {
		let p = popup(cx, id);
		if p.inline_picture == Some(picture) {
			p.inline_picture = None;
		}
	}

	/// The popup's text through its vtable's slot 0x170 (Popup's text
	/// slot), from the script `script`'s entry `key`, with its flags, and 0
	/// for the slot's last argument: what the slot returns.
	pub fn set_text_key(
		cx: &mut UiCx<'_>,
		id: WindowId,
		script: &[u8],
		key: &[u8],
		a: i32,
		b: Option<&[u8]>,
		flags: u32,
	) -> i32 {
		crate::dispatch::start_popup(cx, id, script, key, a, b, flags, None)
	}

	/// The same with all six of the slot's arguments.
	#[allow(clippy::too_many_arguments)]
	pub fn form_set_text(
		cx: &mut UiCx<'_>,
		id: WindowId,
		script: &[u8],
		key: &[u8],
		a: i32,
		b: Option<&[u8]>,
		flags: u32,
		c6: Option<WindowId>,
	) -> i32 {
		crate::dispatch::start_popup(cx, id, script, key, a, b, flags, c6)
	}

	/// A line of the popup's text, its alignment from a leading "^" (alone
	/// 3, before another byte 1, "^^" 2), first (`first`) or last in its
	/// list: 0, or 3 for no text.
	pub fn add_text(cx: &mut UiCx<'_>, id: WindowId, text: Option<&[u8]>, first: bool) -> i32 {
		let Some(text) = text else {
			return 3;
		};
		let text = cstr::view(text);
		let at = |k: usize| text.get(k).copied().unwrap_or(0);
		let mut skip = 0;
		let mut align = 0;
		if at(0) == b'^' {
			let next = at(1);
			if next == 0 {
				align = 3;
				skip = 1;
			} else if next != b'^' {
				align = 1;
				skip = 1;
			} else {
				align = 2;
				skip = if at(2) == b'^' { 3 } else { 2 };
			}
		}
		let t = &text[skip..];
		let mut texts = std::mem::take(&mut popup(cx, id).texts);
		if first {
			texts.add_first(cx.es, t, 0, align, 0);
		} else {
			texts.name = Some(t.to_vec());
			texts.pending_metadata = Word::Integer(align);
			texts.tag = 0;
			texts.add(cx.es, 0);
		}
		popup(cx, id).texts = texts;
		0
	}

	/// The popup's constructor: its form, its choices' arena, its buttons,
	/// its picture, its lists of the script's buttons and of its text, its
	/// choices and its table, then its own fields from the popups'
	/// defaults.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		let (arena, ok, cancel, picture, choices) = {
			let p = popup(cx, id);
			(
				p.choices_arena.0,
				p.ok_button.id,
				p.cancel_button.id,
				p.picture_sprite.0,
				p.choices_id(),
			)
		};
		cx.es.arenas[arena] = Arena::new();
		FlatButton::construct(cx, ok);
		FlatButton::construct(cx, cancel);
		cx.es.sprites[picture] = Sprite::new();
		let p = popup(cx, id);
		for list in [&mut p.script_button_labels, &mut p.texts] {
			*list = NameList::default();
			list.list.vtable = NameList::LIST_CLASS;
		}
		Dialogs::construct(cx, choices);
		let graphics = cx.es.window_graphics();
		cx.engine(|calls, ui| {
			ui.windows.part_mut::<BasePopup>(id).table = Spot::new(graphics, calls)
		});
		BasePopup::set_class(cx, id);

		let style = cx.ui.popup_window_style;
		let hook = cx.gs.popup_choices_hook;
		let shown = PopupSound::from_bytes(&cx.gs.popup_choices_shown.0);
		let hidden = PopupSound::from_bytes(&cx.ui.popup_choices_hidden);
		let button_art = cx.ui.popup_button_art;
		let margins = cx.ui.popup_edge_padding;
		let margin_padding = cx.ui.popup_margin_padding;
		let object_padding = cx.ui.popup_object_padding;
		let popup_backgrounds = cx.ui.popup_backgrounds;
		let defaults = cx.ui.popup_defaults;
		let fonts = cx.ui.popup_fonts;
		let button_fonts = cx.ui.popup_button_fonts;
		let button_border_color = cx.ui.popup_button_border_color;
		let button_focus_box_color = cx.ui.popup_button_focus_box_color;
		let parent = cx.ui.popup_parent;
		let owner = cx.ui.popup_owner;
		let owner_size = cx.ui.popup_owner_size;
		let p = popup(cx, id);
		p.keep_look = 0;
		p.style = style;
		p.choices_hook = hook;
		p.choices_shown = shown;
		p.choices_hidden = hidden;
		p.button_art.state_fills = button_art.state_fills;
		p.button_art.piece_sprites = button_art.piece_sprites;
		p.content_indent = 0;
		p.text_style = -1;
		p.ok_text = None;
		p.cancel_text = None;
		p.ok_tooltip = None;
		p.cancel_tooltip = None;
		p.frame = Some(id);
		p.script_button_count = 0;
		p.result = 0;
		p.flags = 0;
		p.script_extra = 0;
		p.preset = -1;
		p.choice_buttons = [None; 8];
		p.title = None;
		// The last two the other way round.
		for k in 0..4 {
			p.edge_padding[k] = margins[if k < 2 { k } else { 5 - k }];
		}
		p.margin_padding = margin_padding;
		p.object_padding = object_padding;
		let mut picture_sprite = std::mem::take(&mut cx.es.sprites[picture]);
		picture_sprite.close(cx.es);
		cx.es.sprites[picture] = picture_sprite;
		let p = popup(cx, id);
		p.picture = None;
		p.inline_picture = None;
		p.backgrounds = popup_backgrounds;
		p.button_count = 0;
		p.x = 0;
		p.y = 0;
		p.width = 0;
		p.height = 0;
		p.choices_height = 0;
		p.reserved_choice_metric = 0;
		p.button_width = 0;
		p.button_height = 0;
		p.text_height = 0;
		p.picture_space = 0;
		p.picture_height = 0;
		p.scaled_margin_padding = 0;
		p.scaled_object_padding = 0;
		p.margin_top = 0;
		p.margin_bottom = 0;
		p.margin_left = 0;
		p.margin_right = 0;
		p.want_x = BasePopup::CENTRED;
		p.want_y = BasePopup::CENTRED;
		p.answer_button = 0;
		p.sprite_scale_num = defaults.sprite_scale_num;
		p.sprite_scale_den = defaults.sprite_scale_den;
		p.background_color = defaults.background_color;
		for k in 0..4 {
			p.fonts[k] = fonts[k];
			p.text_colors[k] = defaults.text_colors[k];
			p.shadow_colors[k] = defaults.text_shadow_colors[k];
			p.shadow_dx[k] = defaults.text_shadow_dx[k];
			p.shadow_dy[k] = defaults.text_shadow_dy[k];
		}
		p.grid_handlers = [None; 3];
		for k in 0..3 {
			p.button_fonts[k] = button_fonts[k];
			p.button_text_colors[k] = defaults.button_text_colors[k].value;
			p.button_shadow_colors[k] = defaults.button_shadow_colors[k];
			p.button_shadow_dx[k] = defaults.button_shadow_dx[k];
			p.button_shadow_dy[k] = defaults.button_shadow_dy[k];
		}
		p.button_back_color = defaults.button_back_color.value;
		p.button_upper_bevel_color = defaults.button_upper_bevel_color;
		p.button_lower_bevel_color = defaults.button_lower_bevel_color;
		p.button_bevel_thickness = defaults.button_bevel_thickness;
		p.button_border_color = button_border_color;
		p.button_focus_box_color = button_focus_box_color;

		p.default_parent = parent;
		p.owner = owner.window;
		p.owner_x = owner.x as i32;
		p.owner_y = owner.y as i32;
		p.owner_width = owner_size[0] as i32;
		p.owner_height = owner_size[1] as i32;
		if p.owner.is_some() {
			let (w, h, x, y) = (p.owner_width, p.owner_height, p.owner_x, p.owner_y);
			BasePopup::set_choice_height(cx, id, w);
			BasePopup::set_choice_spacing(cx, id, h);
			BasePopup::set_position(cx, id, x, y);
			choices_part(cx, id).flags |= 3;
		}
	}

	/// The popup's class's identities: its window's and its surface's
	/// vtables.
	fn set_class(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(BASE_POPUP_VTABLE);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.buffer_vtable = BufferClass {
			vtable: civ3_base::vtable!(BASE_POPUP_PART_VTABLE),
			owner_window: Some(id),
		};
	}

	/// (0x00611530) Lays the popup out and runs it, unless it is quiet or
	/// `no_run`: its window, its OK, Cancel and choices' buttons, its
	/// texts' and buttons' styles, then its modal loop with `poll`. The
	/// result: the popup's `result`, or the loop's own (popup_cancelled)
	/// where it was cancelled, -1 with a Cancel button; -1 if it cannot be
	/// shown, 0 if it is not, or the error of one of its steps.
	pub fn exec(cx: &mut UiCx<'_>, id: WindowId, no_run: i32, poll: Option<ModalPoll>) -> i32 {
		let _wait_site = civ3_autotest::WaitSite::enter(0x0061_1530 /* popup_show */);
		if crate::dispatch::on_exec(cx, id) == 0 {
			return -1;
		}
		let choices = popup(cx, id).choices_id();
		// The choices' list of lines (in its second virtual base) and of
		// their buttons [guess], by their counts.
		if choices_part(cx, id).rows.list.count == 0 {
			cx.ui.windows.part_mut::<Dialogs>(choices).kind = u32::MAX;
		}
		let pictures = SpriteBoxState::of(&cx.ui.windows, choices)
			.pictures
			.list
			.count;
		if pictures > 1 && popup(cx, id).owner.is_none() {
			cx.ui.windows.part_mut::<Dialogs>(choices).kind = 8;
		}
		let owner_shown = match popup(cx, id).owner {
			Some(owner) => Window::shown(cx, owner) != 0,
			None => false,
		};
		if owner_shown {
			let p = popup(cx, id);
			let (w, h, x, y) = (p.owner_width, p.owner_height, p.owner_x, p.owner_y);
			BasePopup::set_choice_height(cx, id, w);
			BasePopup::set_choice_spacing(cx, id, h);
			BasePopup::set_position(cx, id, x, y);
			choices_part(cx, id).flags |= 3;
		} else {
			let p = popup(cx, id);
			p.owner = None;
			p.flags &= !BasePopup::IN_OWNER;
		}
		let error = crate::dispatch::calculate_dimensions(cx, id);
		if error != 0 {
			return error as i32;
		}
		if no_run != 0 || popup(cx, id).flags & BasePopup::QUIET != 0 {
			return 0;
		}

		let p = popup(cx, id);
		let parent = p.owner.or(p.default_parent);
		let flags = p.flags;
		let mut style = p.style;
		if flags & Window::OVER_SIBLINGS != 0 {
			style |= Window::OVER_SIBLINGS;
		}
		style |= if p.owner.is_some() { OWNED } else { FRAMED };
		let has_owner = p.owner.is_some();
		let has_picture = p.picture.is_some();
		if cx.ui.window_frame_defaults[0].is_some() {
			style |= TOPMOST;
		}
		if has_picture {
			style |= PICTURED;
		}
		if flags & (BasePopup::HIDDEN | BasePopup::NONBLOCKING) != 0 {
			style |= HIDDEN_STYLE;
		}
		if flags & BasePopup::NO_FRAME != 0 || has_owner {
			style |= UNFRAMED;
		}
		let own_frame = popup(cx, id).frame == Some(id);
		if own_frame {
			crate::dispatch::on_pre_window_init(cx, id);
			let window = cx.ui.windows.window(id);
			let mut width = window.frame_width;
			let (frame_top, frame_bottom, margin) =
				(window.frame_top, window.frame_bottom, window.frame_margin);
			if let Some(picture) = popup(cx, id).picture {
				let pw = cx.es.sprites[picture].height;
				if width < pw + 2 * margin {
					width = pw + 2 * margin;
				}
			}
			// The frame's sizes, which GraphicWindow::init reads through their
			// address.
			let rect = WindowFrameMetrics {
				title_height: width,
				border: frame_top,
				bottom_border: frame_bottom,
			};
			if frame_top == 0 {
				style &= !FRAMED;
			}
			let (w, h, title) = {
				let p = popup(cx, id);
				(p.width, p.height, p.title.clone())
			};
			let error = GraphicWindow::init(
				cx,
				id,
				0,
				0,
				w,
				h,
				title.as_deref(),
				style | POPUP_STYLE_BIT,
				parent,
				None,
				Some(&rect),
			);
			if error != 0 {
				return error as i32;
			}
			let p = popup(cx, id);
			let (shadow_colors, shadow_dx, shadow_dy, fonts) =
				(p.shadow_colors, p.shadow_dx, p.shadow_dy, p.fonts);
			let es = &*cx.es;
			let surface = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
			for k in 0..4 {
				surface.text_colors[k] = WHITE as i32;
				surface.shadow_colors[k] = shadow_colors[k];
				surface.shadow_dx[k] = shadow_dx[k];
				surface.shadow_dy[k] = shadow_dy[k];
			}
			surface.set_font(es, fonts[0], fonts[1], fonts[2], fonts[3]);
			if let Some(title) = popup(cx, id).title.clone() {
				Window::set_title(cx, id, Some(&title));
			}
			crate::dispatch::on_post_window_init(cx, id);
		}
		// Its place: centred, from the right or bottom, or where it is
		// asked to be, on the screen (or in the window it is drawn in) or
		// in its frame.
		let place_x = |want: i32, room: i32, size: i32| {
			if want == BasePopup::CENTRED {
				(room - size) >> 1
			} else if want < 0 {
				room + want - size
			} else {
				want
			}
		};
		let place_y = |want: i32, room: i32, size: i32| {
			if want == BasePopup::CENTRED {
				100
			} else if want < 0 {
				room + want - size
			} else {
				want
			}
		};
		// The sizes it is placed by are its frame's (itself, unless it is
		// drawn in another).
		let frame = popup(cx, id).frame.expect("a popup has its frame");
		let (want_x, want_y) = {
			let p = popup(cx, id);
			(p.want_x, p.want_y)
		};
		let (x, y);
		if own_frame {
			let child = cx.ui.windows.window(frame).style & Window::CHILD != 0;
			let (fw, fh) = if !child {
				(form_width(cx, frame), form_height(cx, frame))
			} else {
				let w = cx.ui.windows.window(frame);
				(w.right - w.left, w.bottom - w.top)
			};
			x = if want_x == BasePopup::CENTRED || want_x < 0 {
				place_x(want_x, crate::controls::window::screen_width(cx), fw)
			} else {
				want_x
			};
			y = if want_y != BasePopup::CENTRED && want_y < 0 {
				place_y(want_y, crate::controls::window::screen_height(cx), fh)
			} else {
				place_y(want_y, 0, 0)
			};
		} else {
			let (w, h) = {
				let p = popup(cx, id);
				(p.width, p.height)
			};
			x = if want_x == BasePopup::CENTRED || want_x < 0 {
				place_x(want_x, form_width(cx, frame), w)
			} else {
				want_x
			};
			y = if want_y != BasePopup::CENTRED && want_y < 0 {
				place_y(want_y, form_height(cx, frame), h)
			} else {
				place_y(want_y, 0, 0)
			};
		}
		popup(cx, id).x = x;
		popup(cx, id).y = y;
		crate::dispatch::on_redraw(cx, id);

		// The choices' list, of its kind, in the frame, at its line's place.
		let mut top = cx.ui.popup_choices_top;
		let p = popup(cx, id);
		if p.text_height != 0 {
			top += p.scaled_object_padding;
		}
		let left = if p.text_style < 0 {
			cx.ui.popup_choices_left
		} else {
			p.text_style
		};
		let kind = cx.ui.windows.part::<Dialogs>(choices).kind;
		if kind as i32 != -1 {
			let flags = popup(cx, id).flags;
			if flags & BasePopup::MASK_INPUT != 0 {
				choices_part(cx, id).flags |= ListBoxBase::MASK_INPUT;
			}
			SpriteBoxState::of_mut(&mut cx.ui.windows, choices).selected_frame = flags & 0x800;
			Dialogs::set_kind(cx, choices, kind, Some(frame), left, top, 0x80000);
			crate::dispatch::show(cx, choices, 0);
		}

		// The buttons, along their row from the left, or from the right
		// where x is negative.
		let p = popup(cx, id);
		let step = p.button_width + p.scaled_object_padding;
		let first_x = p.scaled_margin_padding;
		let at_y = p.height - p.scaled_margin_padding - p.button_height - p.margin_bottom;
		let mut at_x = first_x;
		let toggle = 0u32;
		let ok_pictures = p.ok_pictures;
		let cancel_pictures = p.cancel_pictures;
		if ok_pictures.iter().all(Option::is_some) && p.flags & BasePopup::NO_OK == 0 {
			let fw = form_width(cx, id);
			let width = cx.es.sprites[ok_pictures[0].expect("all three")].width;
			at_x = fw - 3 * width;
		}
		crate::dispatch::on_adjust_button_placement(cx, id, &mut at_x);
		let placed_x = at_x;
		let y = at_y;
		let toggled = toggle;
		let flags = popup(cx, id).flags;
		if flags & (BasePopup::HIDDEN | BasePopup::BUTTONS_HIDDEN) == 0 && own_frame {
			if flags & BasePopup::NO_OK == 0 {
				let mut bx = at_x;
				if bx < 0 {
					bx -= step;
				} else if ok_pictures[0].is_none() {
					bx += popup(cx, id).script_button_count * step;
				}
				button_text(cx, id, true);
				let (mut bw, mut bh) = {
					let p = popup(cx, id);
					(p.button_width, p.button_height)
				};
				if let Some(first) = ok_pictures[0] {
					bw = cx.es.sprites[first].width;
					bh = cx.es.sprites[first].height;
				}
				let ok = popup(cx, id).ok_button.id;
				let text = popup(cx, id).ok_text.clone();
				FlatButton::create_button(
					cx,
					ok,
					text.as_deref(),
					-1,
					bx,
					y,
					bw,
					bh,
					Some(id),
					toggled,
				);
				style_button(cx, id, ok, Some(ok_pictures));
				let p = popup(cx, id);
				let tip = p
					.ok_tooltip
					.clone()
					.or_else(|| p.ok_text.clone())
					.or_else(|| cx.ui.popup_ok_label.clone());
				FlatButton::set_bubble_text(cx, ok, tip.as_deref());
				crate::dispatch::hide(cx, ok);
			}
			let mut bx = first_x;
			if first_x < 0 {
				bx = first_x - (popup(cx, id).button_count - 1) * step;
			}
			let mut names = std::mem::take(&mut popup(cx, id).script_button_labels);
			list_seek_last(cx, &mut names);
			let count = names.list.count;
			let (bw, bh) = {
				let p = popup(cx, id);
				(p.button_width, p.button_height)
			};
			for k in 0..count.max(0) {
				let made = cx.ui.windows.make::<FlatButton>(cx.es).id;
				FlatButton::construct(cx, made);
				popup(cx, id).choice_buttons[k as usize] = Some(made);
				let text = list_next_name(cx, &mut names);
				FlatButton::create_button(
					cx,
					made,
					text.as_deref(),
					k + 1,
					bx,
					y,
					bw,
					bh,
					Some(id),
					toggled,
				);
				style_button(cx, id, made, None);
				crate::dispatch::hide(cx, made);
				bx += step;
			}
			popup(cx, id).script_button_labels = names;
			if popup(cx, id).flags & BasePopup::CANCEL != 0 {
				bx = placed_x;
				if bx >= 0 {
					bx += (popup(cx, id).button_count - 1) * step;
				}
				button_text(cx, id, false);
				let (mut bw, mut bh) = {
					let p = popup(cx, id);
					(p.button_width, p.button_height)
				};
				if let Some(first) = cancel_pictures[0] {
					let fw = form_width(cx, id);
					bx = fw - 2 * cx.es.sprites[first].width;
					bw = cx.es.sprites[first].width;
					bh = cx.es.sprites[first].height;
				}
				let cancel = popup(cx, id).cancel_button.id;
				let text = popup(cx, id).cancel_text.clone();
				FlatButton::create_button(
					cx,
					cancel,
					text.as_deref(),
					-2,
					bx,
					y,
					bw,
					bh,
					Some(id),
					toggled,
				);
				style_button(cx, id, cancel, Some(cancel_pictures));
				let p = popup(cx, id);
				let tip = p
					.cancel_tooltip
					.clone()
					.or_else(|| p.cancel_text.clone())
					.or_else(|| cx.ui.popup_cancel_label.clone());
				FlatButton::set_bubble_text(cx, cancel, tip.as_deref());
				crate::dispatch::hide(cx, cancel);
			}
		}

		// Shown, with its buttons, and run.
		BasePopup::call_hook(cx, id, true);
		crate::dispatch::show(cx, id, 3);
		if popup(cx, id).flags & BasePopup::BUTTONS_HIDDEN == 0 {
			if popup(cx, id).flags & BasePopup::NO_OK == 0 {
				let ok = popup(cx, id).ok_button.id;
				crate::dispatch::show(cx, ok, 0);
			}
			let mut names = std::mem::take(&mut popup(cx, id).script_button_labels);
			list_seek_last(cx, &mut names);
			let count = names.list.count;
			popup(cx, id).script_button_labels = names;
			for k in 0..count.max(0) {
				if let Some(button) = popup(cx, id).choice_buttons[k as usize] {
					crate::dispatch::show(cx, button, 0);
				}
			}
			if popup(cx, id).flags & BasePopup::CANCEL != 0 {
				let cancel = popup(cx, id).cancel_button.id;
				crate::dispatch::show(cx, cancel, 0);
			}
		}
		let mut ran = 0;
		let running = cx.ui.popup_running;
		let flags = popup(cx, id).flags;
		let run_flag = u32::from(flags & BasePopup::MODAL_FLAGS != 0);
		if flags & (BasePopup::HIDDEN | BasePopup::NONBLOCKING) == 0 && own_frame {
			cx.ui.popup_depth = cx.ui.popup_depth.wrapping_add(1);
			cx.ui.popup_running = Some(id);
			let runner = popup(cx, id).owner.unwrap_or(id);
			ran = crate::dispatch::set_modal(cx, runner, run_flag, poll, None);
			cx.ui.popup_running = running;
			let window = cx.ui.windows.window(id);
			cx.ui.popup_last_place = [window.left, window.top];
		}
		if popup(cx, id).flags & BasePopup::NONBLOCKING != 0
			&& cx.ui.window_system.modal_window.is_some()
			&& cx.ui.popup_running.is_none()
		{
			crate::dispatch::set_modal(cx, id, run_flag | 2, poll, None);
		}
		let flags = popup(cx, id).flags;
		if flags & (BasePopup::HIDDEN | BasePopup::NONBLOCKING | BasePopup::STAYS_OPEN) == 0
			&& own_frame
		{
			let d = cx.ui.popup_depth.wrapping_sub(1);
			cx.ui.popup_depth = d;
			if d == 0 {
				cx.ui.popup_depth_reset = 0;
			}
			crate::dispatch::on_release_modal(cx, id);
			crate::dispatch::hide(cx, id);
			BasePopup::call_hook(cx, id, false);
		}
		// A list of names [guess]: its values as the texts' parameters.
		let kind = cx.ui.windows.part::<Dialogs>(choices).kind;
		if kind as i32 == 4 {
			for k in 0..8 {
				let text = EditGroupState::text(cx, choices, k).unwrap_or_default();
				text_param_string(cx.es, k, &text, -1, -1);
			}
		}
		let p = popup(cx, id);
		if ran == 0 {
			return p.result;
		}
		if p.flags & BasePopup::CANCEL != 0 {
			-1
		} else {
			cx.ui.popup_cancelled
		}
	}

	/// The choices' hook, as the popup is shown and hidden, but for a popup
	/// that asks for none: given the transition's sound record.
	fn call_hook(cx: &mut UiCx<'_>, id: WindowId, shown: bool) {
		let p = popup(cx, id);
		if p.flags & BasePopup::NO_HOOK != 0 {
			return;
		}
		let Some(hook) = p.choices_hook else {
			return;
		};
		let sound = if shown {
			p.choices_shown
		} else {
			p.choices_hidden
		};
		match hook {
			civ3_game::state::DialogsHook::UnitSoundEvent => {
				// The record read as an audio event: its number and volume
				// where the event has its sound and its flag.
				let event = civ3_game::audio::AudioEvent {
					sound: sound.number,
					enabled: sound.volume,
				};
				civ3_game::audio_policy::unit_sound_event(&mut cx.rules(), &[event]);
			}
		}
	}
}

impl Dialogs {
	/// A choice in the popup's list, `text` with its `value`, as the list's
	/// kind takes one: 0 for a kind that takes none. The original checks
	/// the kind at 0x204 to tell the list box's wrapped rows from the single
	/// lines of the other controls.
	pub fn add_choice(cx: &mut UiCx<'_>, id: WindowId, text: Option<&[u8]>, value: i32) -> i32 {
		match cx.ui.windows.part::<Dialogs>(id).kind {
			Dialogs::LIST_KIND => ListBox::add_item(cx, id, text, value, 0),
			Dialogs::CHECK_KIND | Dialogs::TEXT_KIND | Dialogs::GRID_KIND | Dialogs::RADIO_KIND => {
				choice_list_add(cx, id, text, value) as i32
			}
			_ => 0,
		}
	}
}

impl GamePopup {
	/// The original Popup::on_exec redirects nonblocking notices to the message log
	/// when multiplayer screens are busy or the player chose fewer popups.
	/// Returning zero prevents the popup from opening as well.
	pub fn begin_showing(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		let screens_taken = |cx: &mut UiCx<'_>| {
			cx.gs.game.preferences & Game::FEWER_MULTIPLAYER_POPUPS != 0
				|| !crate::net::mp_screens::screens_free(cx, true, true)
		};
		if is_multiplayer(cx.gs)
			&& screens_taken(cx)
			&& popup(cx, id).flags & BasePopup::NONBLOCKING != 0
		{
			// Its lines, a space between them, as far as 0x100 bytes take
			// them.
			let mut line = FixedString::<0x100>::new();
			let mut texts = std::mem::take(&mut popup(cx, id).texts);
			list_seek_last(cx, &mut texts);
			let count = texts.list.count;
			for k in 0..count {
				let name = list_next_name(cx, &mut texts).unwrap_or_default();
				let used = line.size();
				if name.len() + 1 >= 0x100 - used {
					break;
				}
				line.append(&name);
				if k < count - 1 {
					line.append(STR_SPACE.get());
				}
			}
			popup(cx, id).texts = texts;
			let gui = cx
				.ui
				.windows
				.part::<crate::main_screen::Console>(cx.ui.console.id)
				.game_interface
				.id;
			GameInterface::add_message(cx, gui, line.view(), -1, -1);
			return 0;
		}
		let initial = cx.ui.window_frame_initial;
		window_frame_set_defaults(cx, Some(&initial));
		popup(cx, id).flags |= BasePopup::NO_TEXTS;
		let color = 0x8000_56b2u32;
		let list = popup(cx, id).choices_id();
		Window::set_margin(cx, list, 1);
		let window = cx.ui.windows.window_mut(list);
		window.frame_light = color;
		window.frame_dark = color;
		let game = cx.ui.windows.part::<GamePopup>(id);
		let (with_advisor, advisor, mood, centred, head) = (
			game.with_advisor,
			game.advisor,
			game.mood,
			game.centred,
			game.head.id,
		);
		if with_advisor != 0 {
			play_civ_sound(&mut cx.rules(), 0x16);
			if advisor == GamePopup::NO_ADVISOR {
				return 1;
			}
			let screen_player = cx
				.ui
				.windows
				.part::<crate::main_screen::Console>(cx.ui.console.id)
				.screen_player;
			let era = civ3_game::state::player(cx.gs, screen_player as u32).era;
			let at = ((era + advisor * 4) * 4 + mood) as u32 as usize;
			let advisors = cx.ui.advisors.id;
			let sprite = cx
				.ui
				.windows
				.part::<crate::advisors_form::AdvisorWindow>(advisors)
				.advisor_pictures[at]
				.0;
			crate::dispatch::show(cx, head, 0);
			draw_sprite(cx, sprite, SurfaceAt::Form(head), 0, 0, None);
			crate::dispatch::update(cx, head);
			return 1;
		}
		play_civ_sound(&mut cx.rules(), 0x18);
		if centred != 0 {
			crate::dispatch::calculate_dimensions(cx, id);
			let (w, h) = {
				let p = popup(cx, id);
				(p.width, p.height)
			};
			let y = (cx.gs.scenario.screen_height - h) / 2;
			let x = (cx.gs.scenario.screen_width - w) / 2;
			BasePopup::set_position(cx, id, x, y);
		}
		1
	}
}
