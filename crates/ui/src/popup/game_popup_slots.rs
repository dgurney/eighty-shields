//! The game popup's vtable slots, which the six game popup classes' vtables
//! share: its script with the right-click menu closed, its directives
//! ("advisor", "map_center" and the rest at the start of a script's line),
//! its Civilopedia links, its answer, the mouse's cursor over its links, its
//! style and its poll; and the notice popup's own (the screens' statics make
//! it), a game popup with a timer: its deleting destructors and its timer's
//! slots.

use civ3_base::crt::strings::starts_ignoring_case;
use civ3_base::text::cstr;
use civ3_engine::files::string_trim;
use civ3_engine::regions::WindowId;
use civ3_engine::ui::map::regions::spot_check;
use civ3_game::audio_policy::play_civ_sound;

use crate::advisors_form::AdvisorWindow;
use crate::civilopedia::Civilopedia;
use crate::controls::context_menu_items::window_dismiss;
use crate::engine::form::{BackgroundHook, GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::game_popup::AdvisorMessagePopup;
use crate::main_screen::Console;
use crate::popup::popup_setters::popup;
use crate::popup::{BasePopup, Dialogs, GamePopup};
use crate::state::UiCx;

mod source_literals {
	pub const STR_DIRECTIVE_ADVISOR: &[u8] = b"advisor ";
	pub const STR_DIRECTIVE_CIV: &[u8] = b"civ ";
	pub const STR_DIRECTIVE_POWER: &[u8] = b"power ";
	pub const STR_DIRECTIVE_MOOD: &[u8] = b"mood ";
	pub const STR_DIRECTIVE_RANDOM: &[u8] = b"random ";
	pub const STR_DIRECTIVE_POPUP_CENTER: &[u8] = b"popup_center";
	pub const STR_DIRECTIVE_MAP_CENTER: &[u8] = b"map_center ";
	pub const STR_DIRECTIVE_TIMER: &[u8] = b"timer ";
}

/// The game popup's part of the window `id`.
fn game<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut GamePopup {
	cx.ui.windows.part_mut::<GamePopup>(id)
}

/// The advisor's head put away: its window closed (its slot 8), its form
/// reset, the popup's companion and its advisor gone, the cursor kept.
fn hide_head(cx: &mut UiCx<'_>, id: WindowId) {
	let head = game(cx, id).head.id;
	crate::dispatch::hide(cx, head);
	GraphicWindow::close(cx, head);
	cx.ui.windows.window_mut(id).companion = None;
	game(cx, id).with_advisor = 0;
	*crate::animator::keep_cursor(cx) = 1;
}

// The directives a line of a popup's script may start with, in the
// script's order, their texts at directive_texts.
const NONE: i32 = -1;
const ADVISOR: i32 = 0;
const POPUP_CENTER: i32 = 5;
const MAP_CENTER: i32 = 6;
const DIRECTIVE_COUNT: i32 = 8;

/// directive_texts (directive_names): the directives' texts.
fn directive_names() -> [&'static [u8]; DIRECTIVE_COUNT as usize] {
	[
		source_literals::STR_DIRECTIVE_ADVISOR,
		source_literals::STR_DIRECTIVE_CIV,
		source_literals::STR_DIRECTIVE_POWER,
		source_literals::STR_DIRECTIVE_MOOD,
		source_literals::STR_DIRECTIVE_RANDOM,
		source_literals::STR_DIRECTIVE_POPUP_CENTER,
		source_literals::STR_DIRECTIVE_MAP_CENTER,
		source_literals::STR_DIRECTIVE_TIMER,
	]
}

/// The directive at the text, compared without case (the game's
/// _strnicmp), the text then past it and its spaces (trimmed in place); or
/// none.
fn directive(text: &mut Vec<u8>) -> i32 {
	let mut found = NONE;
	let mut i = 0;
	while i < DIRECTIVE_COUNT && found == NONE {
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
	/// flags have BasePopup::NONBLOCKING.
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
		if flags & BasePopup::NONBLOCKING == 0 && Window::shown(cx, menu) != 0 {
			window_dismiss(cx, menu);
		}
		BasePopup::load_script(cx, id, path, key, choice, text, flags, frame)
	}

	/// A link of the popup's text to the Civilopedia's entry of `key`: the
	/// head put away and the entry shown with no popup running.
	pub fn open_civilopedia(cx: &mut UiCx<'_>, id: WindowId, key: &[u8]) {
		if game(cx, id).with_advisor != 0 {
			hide_head(cx, id);
		}
		cx.ui.popup_running = None;
		let civilopedia = cx.ui.civilopedia.id;
		Civilopedia::view_entry_by_key(cx, civilopedia, key, true);
		cx.ui.popup_running = Some(id);
	}

	/// The same of the entry `entry`.
	pub fn show_civilopedia_entry(cx: &mut UiCx<'_>, id: WindowId, entry: i32) {
		if game(cx, id).with_advisor != 0 {
			hide_head(cx, id);
		}
		cx.ui.popup_running = None;
		let civilopedia = cx.ui.civilopedia.id;
		Civilopedia::view_entry(cx, civilopedia, entry, true);
		cx.ui.popup_running = Some(id);
	}

	/// An answer: Cancel's sound for -2, OK's for -1, the popup's answer,
	/// and the head put away, but for a -2 of a popup without a Cancel
	/// button whose answer was taken.
	pub fn game_answer(cx: &mut UiCx<'_>, id: WindowId, answer: i32) {
		if answer == -2 {
			play_civ_sound(&mut cx.rules(), 1);
		} else if answer == -1 {
			play_civ_sound(&mut cx.rules(), 0);
		}
		BasePopup::answer(cx, id, answer);
		let choices = popup(cx, id).choices_id();
		let kind = cx.ui.windows.part::<Dialogs>(choices).kind;
		if game(cx, id).with_advisor != 0
			&& (answer != -2 || popup(cx, id).flags & BasePopup::CANCEL != 0 || kind as i32 == -1)
		{
			hide_head(cx, id);
		}
	}

	/// The popup closed with its head, where its flags have both NONBLOCKING
	/// and no_ok.
	pub fn close_with_head(cx: &mut UiCx<'_>, id: WindowId, unused_arg_0: u32, unused_arg_1: u32) {
		let _ = (unused_arg_0, unused_arg_1);
		let both = BasePopup::NONBLOCKING | BasePopup::NO_OK;
		if game(cx, id).with_advisor != 0 && popup(cx, id).flags & both == both {
			hide_head(cx, id);
			crate::dispatch::hide(cx, id);
		}
	}

	/// The mouse at (x, y): the hand over a link of the text or a
	/// drop-down's (whose detail the regions' lookup leaves in the y
	/// argument's slot), with its sound where it was not already shown; the
	/// arrow back elsewhere.
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let surface = &cx.ui.windows.part::<GraphicWindow>(id).surface;
		let over = spot_check(&surface.link_spots, x, y).is_some()
			|| spot_check(&surface.dropdown_spots, x, y).is_some_and(|hit| hit.detail == 1);
		let window = cx.ui.windows.window(id);
		let hand = window.cursor_handle.is_none()
			&& window.cursor_image.is_none()
			&& window.system_cursor == Window::HAND_CURSOR as u32;
		if over {
			if hand {
				return;
			}
			Window::set_cursor(cx, id, Window::HAND_CURSOR);
		} else if hand {
			Window::set_cursor(cx, id, Window::ARROW_CURSOR);
		}
	}

	/// The popup's style: of its window 1, the radio buttons' sprites for
	/// its choices, the surface's text style, the choices' two colours (of
	/// the screen's pixel format), not centred, and its title's drawer.
	pub fn reset_style(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		popup(cx, id).style = 1;
		let sprites = cx.ui.round_button_sprites;
		// radio_button_sprites: the round buttons' last three.
		BasePopup::set_choices_radio_sprites(
			cx,
			id,
			Some(sprites[6]),
			Some(sprites[8]),
			Some(sprites[7]),
		);
		// The colours are RGB555's: the original asks `JGLSys::screen_mask` (slot
		// 0xb4) for each, even black, which answers 0.
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.set_text_color(0x8000_0000, 0xffff_ffff, 2, 2);
		BasePopup::set_choice_hover_color(cx, id, 0x8000_5960);
		let result = BasePopup::set_choice_chosen_color(cx, id, 0x8000_01d7);
		game(cx, id).centred = 0;
		cx.ui.windows.part_mut::<GraphicWindow>(id).background_hook =
			Some(BackgroundHook::GamePopupDrawTitle);
		result
	}

	/// The poll: the modal window registered where this one is it and
	/// shown; then in a network game its messages, outside it the shown one
	/// of the session's, GameSpy's and the lobby's screens polled; then
	/// whether no popup is shown.
	pub fn poll(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		if let Some(modal) = cx.ui.window_system.modal_window
			&& modal == id
			&& Window::shown(cx, modal) != 0
		{
			Window::register_window(cx, modal);
		}
		if cx.gs.mp_peer.running != 0 {
			crate::net::poll::poll(cx);
		} else {
			let session = cx.ui.net_setup_window.id;
			let lobby = cx.ui.net_lobby.id;
			let staging = cx.ui.net_staging_window.id;
			if Window::shown(cx, session) != 0 {
				crate::mp_setup_screen::NetSetupWindow::poll(cx, session);
			} else if Window::shown(cx, staging) == 0 && Window::shown(cx, lobby) != 0 {
				crate::mp_lobby::NetLobbyWindow::poll(cx, lobby);
			}
		}
		BasePopup::none_shown(cx)
	}

	/// The head's window closed (its slot 8), where it has one.
	pub fn close_head(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		if game(cx, id).with_advisor == 0 {
			return 0;
		}
		let head = game(cx, id).head.id;
		crate::dispatch::hide(cx, head)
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
		let popup_data = popup(cx, id);
		let (image, flags) = (popup_data.ok_pictures[0], popup_data.flags);
		if let Some(image) = image
			&& flags & BasePopup::NO_OK == 0
		{
			let width = crate::popup::popup::form_width(cx, id);
			*out = width - cx.es.sprites[image].width * 3;
		}
	}

	/// The head's window opened (its slot 4, with 0), where it has one.
	pub fn show_head(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		if game(cx, id).with_advisor == 0 {
			return 0;
		}
		let head = game(cx, id).head.id;
		crate::dispatch::show(cx, head, 0)
	}

	/// The popup placed beside its head, where the head is shown: right of
	/// the head's rectangle by the popup's width, level with its bottom.
	pub fn place_beside_head(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		let head = game(cx, id).head.id;
		let style = cx.ui.windows.window(head).style;
		if game(cx, id).with_advisor == 0 || style & Window::OPEN_STYLE == 0 {
			return 0;
		}
		let window = cx.ui.windows.window(head);
		let (left, bottom) = (window.area_left, window.area_bottom);
		let width = crate::popup::popup::form_width(cx, head);
		let popup_width = popup(cx, id).width;
		BasePopup::set_position(cx, id, width - popup_width + left, bottom)
	}

	/// A directive at the start of the script's line: "advisor", its
	/// advisor and mood and the popup's title, and its head made beside the
	/// text; "civ", "power", "mood", "random" and "timer", nothing here;
	/// "popup_center", the popup centred; "map_center", the map centred on a
	/// city. 0 for a line of none, else 1.
	pub fn game_directive(cx: &mut UiCx<'_>, id: WindowId, text: &[u8]) -> u32 {
		let mut text = cstr::view(text).to_vec();
		match directive(&mut text) {
			NONE => return 0,
			ADVISOR => {}
			POPUP_CENTER => {
				game(cx, id).centred = 1;
				return 1;
			}
			MAP_CENTER => {
				GamePopup::center_on_city(cx, &text);
				return 1;
			}
			_ => return 1,
		}
		let advisors = cx.ui.advisors.id;
		let (who, mood) = AdvisorWindow::evaluate(cx, advisors, &text);
		let g = game(cx, id);
		g.advisor = who;
		g.mood = mood;
		let name = |cx: &UiCx<'_>, k: i32| {
			cx.ui.windows.part::<AdvisorWindow>(advisors).tab_names[k as u32 as usize]
				.view()
				.to_vec()
		};
		let mut title = Vec::new();
		if cx.es.language == 4 {
			if who < GamePopup::NO_ADVISOR {
				title.push(b' ');
				title.extend_from_slice(&name(cx, GamePopup::NO_ADVISOR));
				title.extend_from_slice(b":  ");
			}
			title.extend_from_slice(&name(cx, who));
		} else {
			title.extend_from_slice(&name(cx, who));
			if who < GamePopup::NO_ADVISOR {
				title.push(b' ');
				title.extend_from_slice(&name(cx, GamePopup::NO_ADVISOR));
			}
		}
		// The title, a local of the frame with room for 0x103 letters: two
		// names of the labels' 0x104 each can be longer, which overflows the
		// original's return address; cut to fit.
		title.truncate(0x103);
		BasePopup::set_title(cx, id, Some(&title));
		if who != GamePopup::NO_ADVISOR {
			let screen = cx.ui.console.id;
			let screen_player = cx.ui.windows.part::<Console>(screen).screen_player;
			let era = cx.gs.players[screen_player as u32 as usize].era;
			let mood = game(cx, id).mood;
			let at = ((era + who * 4) * 4 + mood) as u32 as usize;
			let sprite = cx
				.ui
				.windows
				.part::<AdvisorWindow>(advisors)
				.advisor_pictures[at]
				.0;
			let head = game(cx, id).head.id;
			const HEAD_LEFT: i32 = 0x352;
			let (w, h) = {
				let s = &cx.es.sprites[sprite];
				(s.width, s.height)
			};
			let mut rect = civ3_engine::regions::UiRect {
				left: HEAD_LEFT,
				top: 0,
				right: w + HEAD_LEFT,
				bottom: h,
			};
			GraphicWindow::set_rect(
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
			let gui = cx.ui.windows.part::<Console>(screen).game_interface.id;
			let clear = match cx.ui.windows.part::<GraphicWindow>(gui).surface.jgl_buffer {
				Some(jgl) => cx.es.jgl_state.surfaces[jgl].clear_colour(),
				None => 0xff,
			};
			GraphicWindow::fill(cx, head, clear);
		}
		game(cx, id).with_advisor = 1;
		1
	}
}

/// (0x0049f360) The title's drawer (the form's hook at 0x56c,
/// background_hook, which the style sets and GraphicWindow::draw_frame_parts calls
/// with the window's title and its frame's top surface for a titled
/// window): the title, as long as it is, at the surface's bottom less 12.
/// Nothing calls it: the original installs this hook only after
/// BasePopup::reset_popup's Window::reset_window has cleared the child bit and
/// freed the frame surfaces, and GraphicWindow::init's GraphicWindow::close overwrites
/// the hook before the child bit is set again.
pub fn game_popup_draw_title(cx: &mut UiCx<'_>, text: &[u8], surface: SurfaceAt) {
	let jgl = surface.get(cx).jgl_buffer;
	let height = match jgl {
		Some(jgl) => cx.es.jgl_state.surfaces[jgl].height() as i32,
		None => 0,
	};
	let text = cstr::view(text);
	civ3_engine::pcx::Buffer::draw_text_at(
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
	if found == NONE {
		return 0;
	}
	if found != ADVISOR {
		return 1;
	}
	let advisors = cx.ui.advisors.id;
	let (_, mood) = AdvisorWindow::evaluate(cx, advisors, &line);
	cx.ui.windows.part_mut::<AdvisorWindow>(advisors).mood = mood;
	1
}

impl AdvisorMessagePopup {
	/// `void delete_instance(uint32_t)`, slot 0x0: its destructor (its
	/// timer's, then the game popup's), and its storage freed where `free`.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		AdvisorMessagePopup::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// The destructor: its class's vtables, its timer's destructor, then the
	/// game popup's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(ADVISOR_MESSAGE_POPUP_VTABLE);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.buffer_vtable
			.vtable = civ3_base::vtable!(ADVISOR_MESSAGE_POPUP_PART_VTABLE);
		let graphics = cx.es.window_graphics();
		cx.engine(|calls, ui| {
			ui.windows
				.part_mut::<AdvisorMessagePopup>(id)
				.timer
				.destruct(graphics, calls)
		});
		GamePopup::destruct(cx, id);
	}

	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		AdvisorMessagePopup::delete_instance(cx, id, free);
	}

	/// Its contents reset: its timer's reset, its flag 1 cleared, its head
	/// put away.
	pub fn on_closed(cx: &mut UiCx<'_>, id: WindowId) {
		let graphics = cx.es.window_graphics();
		cx.engine(|calls, ui| {
			ui.windows
				.part_mut::<AdvisorMessagePopup>(id)
				.timer
				.reset(graphics, calls)
		});
		cx.ui.windows.part_mut::<AdvisorMessagePopup>(id).flags &= 0xfe;
		if game(cx, id).with_advisor != 0 {
			hide_head(cx, id);
		}
	}

	/// Its closing: its timer stopped, then its head's window closed where
	/// it has one.
	pub fn close_notice_head(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		let graphics = cx.es.window_graphics();
		cx.engine(|calls, ui| {
			ui.windows
				.part_mut::<AdvisorMessagePopup>(id)
				.timer
				.stop(graphics, calls);
		});
		if game(cx, id).with_advisor != 0 {
			let head = game(cx, id).head.id;
			return crate::dispatch::hide(cx, head);
		}
		0
	}
}
