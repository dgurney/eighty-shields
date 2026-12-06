//! The game popup's vtable slots, which the six game popup classes' vtables
//! share: its script with the right-click menu closed, its directives
//! ("advisor", "map_center" and the rest at the start of a script's line),
//! its Civilopedia links, its answer, the mouse's cursor over its links, its
//! style and its poll; and the notice popup's own (the screens' statics make
//! it), a game popup with a timer: its deleting destructors and its timer's
//! slots.

use civ3_base::crt::strings::starts_ignoring_case;
use civ3_base::text::cstr;
use civ3_engine::feedback::{feedback_on, feedback_play};
use civ3_engine::files::string_trim;
use civ3_engine::regions::WindowId;
use civ3_engine::ui::map::regions::region_map_at;
use civ3_game::audio_policy::play_sound_effect;

use crate::advisors_form::AdvisorsForm;
use crate::civilopedia::Civilopedia;
use crate::controls::context_menu_items::window_dismiss;
use crate::engine::form::{BackgroundHook, Form, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::game_popup::NoticePopup;
use crate::main_screen::MainScreen;
use crate::popup::popup_setters::popup;
use crate::popup::{GamePopup, Popup, PopupChoices};
use crate::state::UiCx;

mod source_literals {
	civ3_base::string!(pub str_directive_advisor = b"advisor ");
	civ3_base::string!(pub str_directive_civ = b"civ ");
	civ3_base::string!(pub str_directive_power = b"power ");
	civ3_base::string!(pub str_directive_mood = b"mood ");
	civ3_base::string!(pub str_directive_random = b"random ");
	civ3_base::string!(pub str_directive_popup_center = b"popup_center");
	civ3_base::string!(pub str_directive_map_center = b"map_center ");
	civ3_base::string!(pub str_directive_timer = b"timer ");
}

const hand_cursor: i32 = 0x7f89;
const arrow_cursor: i32 = 0x7f00;

/// The game popup's part of the window `id`.
fn game<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut GamePopup {
	cx.ui.windows.part_mut::<GamePopup>(id)
}

/// The advisor's head put away: its window closed (its slot 8), its form
/// reset, the popup's companion and its advisor gone, the cursor kept.
fn hide_head(cx: &mut UiCx<'_>, id: WindowId) {
	let head = game(cx, id).head.id;
	crate::dispatch::close(cx, head);
	Form::reset_form(cx, head);
	cx.ui.windows.window_mut(id).companion = None;
	game(cx, id).with_advisor = 0;
	*crate::animator::keep_cursor(cx) = 1;
}

// The directives a line of a popup's script may start with, in the
// script's order, their texts at directive_texts.
const none: i32 = -1;
const advisor: i32 = 0;
const popup_center: i32 = 5;
const map_center: i32 = 6;
const directive_count: i32 = 8;

/// directive_texts (directive_names): the directives' texts.
fn directive_names() -> [&'static [u8]; directive_count as usize] {
	[
		source_literals::str_directive_advisor.get(),
		source_literals::str_directive_civ.get(),
		source_literals::str_directive_power.get(),
		source_literals::str_directive_mood.get(),
		source_literals::str_directive_random.get(),
		source_literals::str_directive_popup_center.get(),
		source_literals::str_directive_map_center.get(),
		source_literals::str_directive_timer.get(),
	]
}

/// The directive at the text, compared without case (the game's
/// _strnicmp), the text then past it and its spaces (trimmed in place); or
/// none.
fn directive(text: &mut Vec<u8>) -> i32 {
	let mut found = none;
	let mut i = 0;
	while i < directive_count && found == none {
		let name = directive_names()[i as usize];
		let length = name.len() as u32;
		if starts_ignoring_case(text, name, length) {
			found = i;
			let mut rest = text[(length as usize).min(text.len())..].to_vec();
			rest.push(0);
			string_trim(&mut rest);
			*text = cstr::view(&rest).to_vec();
		}
		i += 1;
	}
	found
}

impl GamePopup {
	/// The script read, with the right-click menu put away first unless the
	/// flags have Popup::not_now.
	#[allow(clippy::too_many_arguments)]
	pub fn load_game_script(
		cx: &mut UiCx<'_>,
		id: WindowId,
		path: Option<&[u8]>,
		key: Option<&[u8]>,
		choice: i32,
		text: Option<&[u8]>,
		flags: u32,
		frame: Option<WindowId>,
	) -> u32 {
		let menu = cx.ui.right_click_menu.id;
		if flags & Popup::not_now == 0 && Window::shown(cx, menu) != 0 {
			window_dismiss(cx, menu);
		}
		Popup::load_script(cx, id, path, key, choice, text, flags, frame)
	}

	/// A link of the popup's text to the Civilopedia's entry of `key`: the
	/// head put away and the entry shown with no popup running.
	pub fn open_civilopedia(cx: &mut UiCx<'_>, id: WindowId, category: i32, key: &[u8]) -> u32 {
		let _ = category;
		if game(cx, id).with_advisor != 0 {
			hide_head(cx, id);
		}
		cx.ui.popup_running = None;
		let civilopedia = cx.ui.civilopedia.id;
		Civilopedia::open_entry(cx, civilopedia, key, 1);
		cx.ui.popup_running = Some(id);
		0
	}

	/// The same of the entry `entry`.
	pub fn show_civilopedia_entry(
		cx: &mut UiCx<'_>,
		id: WindowId,
		category: i32,
		entry: i32,
	) -> u32 {
		let _ = category;
		if game(cx, id).with_advisor != 0 {
			hide_head(cx, id);
		}
		cx.ui.popup_running = None;
		let civilopedia = cx.ui.civilopedia.id;
		Civilopedia::show_entry(cx, civilopedia, entry, 1);
		cx.ui.popup_running = Some(id);
		0
	}

	/// An answer: Cancel's sound for -2, OK's for -1, the popup's answer,
	/// and the head put away, but for a -2 of a popup without a Cancel
	/// button whose answer was taken.
	pub fn game_answer(cx: &mut UiCx<'_>, id: WindowId, answer: i32) {
		if answer == -2 {
			play_sound_effect(&mut cx.rules(), 1);
		} else if answer == -1 {
			play_sound_effect(&mut cx.rules(), 0);
		}
		Popup::answer(cx, id, answer);
		let choices = popup(cx, id).choices_id();
		let kind = cx.ui.windows.part::<PopupChoices>(choices).kind;
		if game(cx, id).with_advisor != 0
			&& (answer != -2 || popup(cx, id).flags & Popup::cancel != 0 || kind as i32 == -1)
		{
			hide_head(cx, id);
		}
	}

	/// The popup closed with its head, where its flags have both not_now
	/// and no_ok.
	pub fn close_with_head(cx: &mut UiCx<'_>, id: WindowId, unused_arg_0: u32, unused_arg_1: u32) {
		let _ = (unused_arg_0, unused_arg_1);
		let both = Popup::not_now | Popup::no_ok;
		if game(cx, id).with_advisor != 0 && popup(cx, id).flags & both == both {
			hide_head(cx, id);
			crate::dispatch::close(cx, id);
		}
	}

	/// The mouse at (x, y): the hand over a link of the text or a
	/// drop-down's (whose detail the regions' lookup leaves in the y
	/// argument's slot), with its sound where it was not already shown; the
	/// arrow back elsewhere.
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let mut kind_slot = y as u32;
		let surface = &cx.ui.windows.part::<Form>(id).surface;
		let (mut unused_id, mut unused_detail) = (0, 0);
		let over = region_map_at(
			&surface.link_spots,
			x,
			y,
			&mut unused_id,
			&mut unused_detail,
		) != -1
			|| (region_map_at(
				&surface.dropdown_spots,
				x,
				y,
				&mut unused_id,
				&mut kind_slot,
			) != -1
				&& kind_slot == 1);
		let w = cx.ui.windows.window(id);
		let hand = w.cursor_214.is_none()
			&& w.cursor_image.is_none()
			&& w.system_cursor == hand_cursor as u32;
		if over {
			if hand {
				return;
			}
			if feedback_on(cx.es) != 0 {
				feedback_play(civ3_base::literals::source::str_mouseoverleft.get());
			}
			Window::set_cursor(cx, id, hand_cursor);
		} else if hand {
			Window::set_cursor(cx, id, arrow_cursor);
		}
	}

	/// The popup's style: of its window 1, the radio buttons' sprites for
	/// its choices, the surface's text style, the choices' two colours (of
	/// the screen's pixel format), not centred, and its title's drawer.
	pub fn reset_style(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		popup(cx, id).style = 1;
		let sprites = cx.ui.round_button_sprites;
		// radio_button_sprites: the round buttons' last three.
		Popup::set_choices_radio_sprites(
			cx,
			id,
			Some(sprites[6]),
			Some(sprites[8]),
			Some(sprites[7]),
		);
		// The colours are RGB555's: the original asks jgl's IsRGB565 (slot
		// 0xb4) for each, even black, which answers 0.
		cx.ui
			.windows
			.part_mut::<Form>(id)
			.surface
			.set_style0(0x8000_0000, 0xffff_ffff, 2, 2);
		Popup::set_choices_word_14e0(cx, id, 0x8000_5960);
		let result = Popup::set_choices_word_14e4(cx, id, 0x8000_01d7);
		game(cx, id).centred = 0;
		cx.ui.windows.part_mut::<Form>(id).background_hook =
			Some(BackgroundHook::game_popup_draw_title);
		result
	}

	/// The poll: the modal window registered where this one is it and
	/// shown; then in a network game its messages, outside it the shown one
	/// of the session's, GameSpy's and the lobby's screens polled; then
	/// whether no popup is shown.
	pub fn poll(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		if let Some(modal) = cx.ui.ui_defaults.modal_window {
			if modal == id && Window::shown(cx, modal) != 0 {
				Window::register_window(cx, modal);
			}
		}
		if cx.gs.mp_object.running != 0 {
			crate::net::poll::poll(cx);
		} else {
			let session = cx.ui.mp_session.id;
			let lobby = cx.ui.mp_lobby.id;
			let staging = cx.ui.gamespy_staging.id;
			if Window::shown(cx, session) != 0 {
				crate::mp_setup_screen::MpSession::poll(cx, session);
			} else if Window::shown(cx, staging) == 0 && Window::shown(cx, lobby) != 0 {
				crate::mp_lobby::MpLobby::poll(cx, lobby);
			}
		}
		Popup::none_shown(cx, id)
	}

	/// The head's window closed (its slot 8), where it has one.
	pub fn close_head(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		if game(cx, id).with_advisor == 0 {
			return 0;
		}
		let head = game(cx, id).head.id;
		crate::dispatch::close(cx, head)
	}

	pub fn hide_head(cx: &mut UiCx<'_>, id: WindowId) {
		if game(cx, id).with_advisor != 0 {
			hide_head(cx, id);
		}
	}

	/// The text's lower bound from the surface's width and the first OK
	/// button picture's width (0x0049f570 reads the sprite's field at 0x18).
	pub fn text_limit(
		cx: &mut UiCx<'_>,
		id: WindowId,
		out: &mut i32,
		unused_arg_0: u32,
		unused_arg_1: u32,
	) {
		let _ = (unused_arg_0, unused_arg_1);
		let p = popup(cx, id);
		let (image, flags) = (p.ok_pictures[0], p.flags);
		if let Some(image) = image {
			if flags & Popup::no_ok == 0 {
				let width = crate::popup::popup::form_width(cx, id);
				*out = width - cx.es.sprites[image].width * 3;
			}
		}
	}

	/// The head's window opened (its slot 4, with 0), where it has one.
	pub fn show_head(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		if game(cx, id).with_advisor == 0 {
			return 0;
		}
		let head = game(cx, id).head.id;
		crate::dispatch::open(cx, head, 0)
	}

	/// The popup placed beside its head, where the head is shown: right of
	/// the head's rectangle by the popup's width, level with its bottom.
	pub fn place_beside_head(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		let head = game(cx, id).head.id;
		let style = cx.ui.windows.window(head).style;
		if game(cx, id).with_advisor == 0 || style & Window::open_style == 0 {
			return 0;
		}
		let window = cx.ui.windows.window(head);
		let (left, bottom) = (window.area_left, window.area_bottom);
		let width = crate::popup::popup::form_width(cx, head);
		let popup_width = popup(cx, id).width;
		Popup::set_position(cx, id, width - popup_width + left, bottom)
	}

	/// A directive at the start of the script's line: "advisor", its
	/// advisor and mood and the popup's title, and its head made beside the
	/// text; "civ", "power", "mood", "random" and "timer", nothing here;
	/// "popup_center", the popup centred; "map_center", the map centred on a
	/// city. 0 for a line of none, else 1.
	pub fn game_directive(cx: &mut UiCx<'_>, id: WindowId, text: &[u8]) -> u32 {
		let mut text = cstr::view(text).to_vec();
		match directive(&mut text) {
			none => return 0,
			advisor => {}
			popup_center => {
				game(cx, id).centred = 1;
				return 1;
			}
			map_center => {
				GamePopup::center_on_city(cx, id, &text);
				return 1;
			}
			_ => return 1,
		}
		let advisors = cx.ui.advisors.id;
		let (mut who, mut mood) = (0, 0);
		AdvisorsForm::evaluate(cx, advisors, &text, &mut who, &mut mood);
		let g = game(cx, id);
		g.advisor = who;
		g.mood = mood;
		let name = |cx: &UiCx<'_>, k: i32| {
			cx.ui.windows.part::<AdvisorsForm>(advisors).tab_names[k as u32 as usize]
				.view()
				.to_vec()
		};
		let mut title = Vec::new();
		if cx.es.language == 4 {
			if who < GamePopup::no_advisor {
				title.push(b' ');
				title.extend_from_slice(&name(cx, GamePopup::no_advisor));
				title.extend_from_slice(b":  ");
			}
			title.extend_from_slice(&name(cx, who));
		} else {
			title.extend_from_slice(&name(cx, who));
			if who < GamePopup::no_advisor {
				title.push(b' ');
				title.extend_from_slice(&name(cx, GamePopup::no_advisor));
			}
		}
		// The title, a local of the frame with room for 0x103 letters: two
		// names of the labels' 0x104 each can be longer, which overflows the
		// original's return address; cut to fit.
		title.truncate(0x103);
		Popup::set_title(cx, id, Some(&title));
		if who != GamePopup::no_advisor {
			let screen = cx.ui.main_screen.id;
			let screen_player = cx.ui.windows.part::<MainScreen>(screen).screen_player;
			let era = cx.gs.players[screen_player as u32 as usize].era;
			let mood = game(cx, id).mood;
			let at = ((era + who * 4) * 4 + mood) as u32 as usize;
			let sprite = cx
				.ui
				.windows
				.part::<AdvisorsForm>(advisors)
				.advisor_pictures[at]
				.0;
			let head = game(cx, id).head.id;
			const head_left: i32 = 0x352;
			let (w, h) = {
				let s = &cx.es.sprites[sprite];
				(s.width, s.height)
			};
			let mut rect = civ3_engine::regions::UiRect {
				left: head_left,
				top: 0,
				right: w + head_left,
				bottom: h,
			};
			Form::set_rect(
				cx,
				head,
				Some(&mut rect),
				None,
				0x100_0800,
				None,
				None,
				None,
			);
			cx.ui.windows.window_mut(id).companion = Some(head);
			// The head uses the main interface's transparent colour.
			let gui = cx.ui.windows.part::<MainScreen>(screen).main_gui.id;
			let clear = match cx.ui.windows.part::<Form>(gui).surface.jgl_surface {
				Some(jgl) => cx.es.jgl_state.surfaces[jgl].get_clear_colour(),
				None => 0xff,
			};
			Form::clear(cx, head, clear);
		}
		game(cx, id).with_advisor = 1;
		1
	}
}

/// (0x0049f360) The title's drawer (the form's hook at 0x56c,
/// background_hook, which the style sets and Form::draw_frame_parts calls
/// with the window's title and its frame's top surface for a titled
/// window): the title, as long as it is, at the surface's bottom less 12.
/// Nothing calls it: the original installs this hook only after
/// Popup::reset_popup's Window::reset_window has cleared the child bit and
/// freed the frame surfaces, and Form::create's Form::reset_form overwrites
/// the hook before the child bit is set again.
pub fn game_popup_draw_title(cx: &mut UiCx<'_>, form: WindowId, text: &[u8], surface: SurfaceAt) {
	let _ = form;
	let jgl = surface.get(cx).jgl_surface;
	let height = match jgl {
		Some(jgl) => cx.es.jgl_state.surfaces[jgl].get_height() as i32,
		None => 0,
	};
	let text = cstr::view(text);
	civ3_engine::pcx::Surface::draw_text_at(
		cx,
		surface,
		None,
		text,
		0,
		(height - 12) as u32,
		text.len() as i32,
	);
}

/// The directive that a line of a script starts with (cdecl, the line,
/// which it moves past the directive): its index, or -1.
pub fn script_line_condition(line: &mut Vec<u8>) -> i32 {
	directive(line)
}

/// script_line_skip(line): whether a line of the advisors' scripts is a
/// directive's, which their words skip: 0 for a line of none; for
/// "advisor" (moved past it), the advisor and mood it names evaluated, and
/// the mood the advice's value.
pub fn script_line_skip(cx: &mut UiCx<'_>, text: &[u8]) -> u32 {
	let mut line = cstr::view(text).to_vec();
	let found = script_line_condition(&mut line);
	if found == none {
		return 0;
	}
	if found != advisor {
		return 1;
	}
	let (mut selected, mut mood) = (0, 0);
	let advisors = cx.ui.advisors.id;
	AdvisorsForm::evaluate(cx, advisors, &line, &mut selected, &mut mood);
	cx.ui.windows.part_mut::<AdvisorsForm>(advisors).mood = mood;
	1
}

impl NoticePopup {
	/// `void delete_instance(uint32_t)`, slot 0x0: its destructor (its
	/// timer's, then the game popup's), and its storage freed for flag 1.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		NoticePopup::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// The destructor: its class's vtables, its timer's destructor, then the
	/// game popup's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(notice_popup_vtable);
		cx.ui
			.windows
			.part_mut::<Form>(id)
			.surface
			.surface_vtable
			.vtable = civ3_base::vtable!(notice_popup_part_vtable);
		let graphics = cx.es.window_graphics();
		cx.engine(|calls, ui| {
			ui.windows
				.part_mut::<NoticePopup>(id)
				.timer
				.destruct(graphics, calls)
		});
		GamePopup::destruct(cx, id);
	}

	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		NoticePopup::delete_instance(cx, id, flags);
	}

	/// Its contents reset: its timer's reset, its flag 1 cleared, its head
	/// put away.
	pub fn on_closed(cx: &mut UiCx<'_>, id: WindowId) {
		let graphics = cx.es.window_graphics();
		cx.engine(|calls, ui| {
			ui.windows
				.part_mut::<NoticePopup>(id)
				.timer
				.reset(graphics, calls)
		});
		cx.ui.windows.part_mut::<NoticePopup>(id).flags &= 0xfe;
		if game(cx, id).with_advisor != 0 {
			hide_head(cx, id);
		}
	}

	/// Its closing: its timer stopped, then its head's window closed where
	/// it has one.
	pub fn close_notice_head(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		let graphics = cx.es.window_graphics();
		let result = cx.engine(|calls, ui| {
			ui.windows
				.part_mut::<NoticePopup>(id)
				.timer
				.stop(graphics, calls)
		});
		if game(cx, id).with_advisor != 0 {
			let head = game(cx, id).head.id;
			return crate::dispatch::close(cx, head);
		}
		result
	}
}
