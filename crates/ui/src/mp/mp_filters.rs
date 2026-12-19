//! The lobby's filters screen: its life, set-up and run, the choices
//! kept, its drawing and its input.

use civ3_engine::pcx::Buffer;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::text::text_helpers::text_spread;
use civ3_game::audio_policy::play_civ_sound;
use civ3_game::labels;

use crate::controls::FlatButton;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::libs::gamespy;
use crate::list_box::{ListBox, ListBoxBase};
use crate::mp::{
	construct_sprite, destruct_sprite, draw_sprite, end, label, read_art, release_sprite, set_font,
	set_images, set_style, set_temp, set_vtables, temp, whole,
};
use crate::mp_filters::FiltersWindow;
use crate::mp_lobby::NetLobbyWindow;
use crate::picker::{ComboBox, ComboBoxRef};
use crate::popup::popup_reset::close_popups;
use crate::source_literals::{
	STR_PING_FILTERS, STR_PLAYER_FILTERS, STR_RULES_FILTERS, STR_STATE_FILTERS, STR_TYPE_FILTERS,
};
use crate::state::UiCx;

const STR_FILTERS_BACKGROUND: &[u8] = b"art\\Multiplayer\\x_filters background.pcx";

/// A box's label (its offset in labels.txt) and its rectangle's index in
/// `boxes`, which the set-up stores out of order (0x0047b8ba).
struct BoxRow {
	label: u32,
	rect: u32,
}

/// "Turnless" is never drawn; hovering or clicking its rectangle is a no-op
/// (0x0047ced3, 0x0047d2d7).
const TURNLESS: u32 = 2;

const ROWS: [BoxRow; FiltersWindow::BOXES_COUNT as usize] = [
	// "Non-Empty Games"
	BoxRow {
		label: 0xf4,
		rect: 0,
	},
	// "Non-Full Games"
	BoxRow {
		label: 0xf8,
		rect: 1,
	},
	// "Turnless", not drawn
	BoxRow {
		label: 0xfc,
		rect: 4,
	},
	// "Simultaneous"
	BoxRow {
		label: 0x100,
		rect: 3,
	},
	// "Turn Based"
	BoxRow {
		label: 0x1ec,
		rect: 2,
	},
	// "Open"
	BoxRow {
		label: 0x18c,
		rect: 5,
	},
	// "Locked"
	BoxRow {
		label: 0xe0,
		rect: 6,
	},
	// "Passworded"
	BoxRow {
		label: 0xe4,
		rect: 7,
	},
	// "Classic"
	BoxRow {
		label: 0x194,
		rect: 8,
	},
	// "Elimination"
	BoxRow {
		label: 0x1a8,
		rect: 9,
	},
	// "Regicide"
	BoxRow {
		label: 0x1ac,
		rect: 10,
	},
	// "Mass Regicide"
	BoxRow {
		label: 0x1b0,
		rect: 11,
	},
	// "Victory Point Scoring"
	BoxRow {
		label: 0x1b4,
		rect: 12,
	},
	// "Capture the Princess"
	BoxRow {
		label: 0x1b8,
		rect: 13,
	},
	// "Scenario"
	BoxRow {
		label: 0x19c,
		rect: 14,
	},
];

fn filters<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut FiltersWindow {
	cx.ui.windows.part_mut::<FiltersWindow>(id)
}

fn lobby<'a>(cx: &'a mut UiCx<'_>) -> &'a mut NetLobbyWindow {
	let id = cx.ui.net_lobby.id;
	cx.ui.windows.part_mut::<NetLobbyWindow>(id)
}

fn box_rect(f: &FiltersWindow, row: u32) -> UiRect {
	f.boxes[ROWS[row as usize].rect as usize]
}

pub(crate) fn choices(f: &FiltersWindow) -> impl Iterator<Item = (u32, UiRect, bool)> + '_ {
	(0..FiltersWindow::BOXES_COUNT)
		.filter(|&k| k != TURNLESS)
		.map(|k| {
			(
				ROWS[k as usize].label,
				box_rect(f, k),
				f.checked[k as usize] != 0,
			)
		})
}

/// The box under (x, y), or -1.
fn box_at(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> i32 {
	let f = filters(cx, id);
	for k in 0..FiltersWindow::BOXES_COUNT {
		let r = box_rect(f, k);
		if x >= r.left && x <= r.right && y <= r.bottom && y >= r.top {
			return k as i32;
		}
	}
	-1
}

/// The checks of `count` boxes from `first` as the bits of a filter.
fn bits(f: &FiltersWindow, first: u32, count: u32) -> u32 {
	let mut v = 0;
	for k in 0..count {
		if f.checked[(first + k) as usize] != 0 {
			v |= 1 << k;
		}
	}
	v
}

fn vtables(cx: &mut UiCx<'_>, id: WindowId) {
	set_vtables(
		cx,
		id,
		civ3_base::vtable!(FILTERS_WINDOW_VTABLE),
		civ3_base::vtable!(FILTERS_WINDOW_SURFACE_VTABLE),
	);
}

/// Its members.
fn members(
	cx: &mut UiCx<'_>,
	id: WindowId,
) -> (
	crate::windows::Held<civ3_engine::flc::Sprite>,
	WindowId,
	WindowId,
	ComboBoxRef,
) {
	let f = filters(cx, id);
	(
		f.background,
		f.ok_button.id,
		f.cancel_button.id,
		f.ping_picker.picker,
	)
}

impl FiltersWindow {
	/// The constructor (0x0047b5c0): its form's, its background's, its
	/// buttons' and its picker's, the picker's vtable and its dword, and its
	/// own.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		let (background, ok, cancel, picker) = members(cx, id);
		construct_sprite(cx, background);
		FlatButton::construct(cx, ok);
		FlatButton::construct(cx, cancel);
		ComboBox::construct(cx, picker);
		cx.ui.windows.pickers[picker].picker.vtable = civ3_base::vtable!(FILTERS_COMBO_BOX_VTABLE);
		filters(cx, id).ping_picker_index = 0;
		vtables(cx, id);
	}

	/// The destructor (0x0047b680): its vtables, the picker's dword cleared
	/// and its picker's, its buttons', its background's and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		vtables(cx, id);
		filters(cx, id).ping_picker_index = 0;
		let (background, ok, cancel, picker) = members(cx, id);
		cx.ui.windows.pickers[picker].picker.vtable = civ3_base::vtable!(FILTERS_COMBO_BOX_VTABLE);
		ComboBox::destruct(cx, picker);
		FlatButton::destruct(cx, cancel);
		FlatButton::destruct(cx, ok);
		destruct_sprite(cx, background);
		GraphicWindow::destruct(cx, id);
	}

	/// The background read (0x0047b780), from the scenario's art or the
	/// game's, into a surface of the frame.
	pub fn initialize_art(cx: &mut UiCx<'_>, id: WindowId) {
		let mut surface = Buffer::new(cx);
		read_art(cx, &mut surface, STR_FILTERS_BACKGROUND, 2);
		let background = filters(cx, id).background;
		whole(cx, &surface, background);
		surface.close(cx.es);
		surface.destruct(cx);
	}

	/// The set-up (0x0047b850): its window, centred on the screen over the
	/// main screen; the boxes' places, their checks from the filters'
	/// globals and none under the pointer; the ping's picker's choices,
	/// emptied first; the OK and Cancel buttons.
	pub fn initialize_variables(cx: &mut UiCx<'_>, id: WindowId) {
		let (sw, sh) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		let main = cx.ui.console.id;
		GraphicWindow::init(
			cx,
			id,
			(sw - 0x400) / 2,
			(sh - 0x300) / 2,
			0x400,
			0x300,
			None,
			0x20,
			Some(main),
			None,
			None,
		);
		const TOPS: [i32; FiltersWindow::BOXES_COUNT as usize] = [
			0xb5, 0xcc, 0x13c, 0x124, 0x10c, 0x181, 0x198, 0x1af, 0x1f9, 0x211, 0x229, 0x240,
			0x257, 0x26e, 0x285,
		];
		let (players, types, states, rules, ping) = {
			let lobby_data = lobby(cx);
			(
				lobby_data.player_filters,
				lobby_data.type_filters,
				lobby_data.state_filters,
				lobby_data.rules_filters,
				lobby_data.ping_filter,
			)
		};
		let f = filters(cx, id);
		for (k, top) in TOPS.into_iter().enumerate() {
			f.boxes[k] = UiRect {
				left: 0xf8,
				top,
				right: 0x1de,
				bottom: top + 0xe,
			};
		}
		f.checked = [0; 15];
		f.hovered = -1;
		let mut from = |v: u32, first: u32, count: u32| {
			for k in 0..count {
				if v & (1 << k) != 0 {
					f.checked[(first + k) as usize] = 1;
				}
			}
		};
		from(players, FiltersWindow::PLAYERS_FIRST, 2);
		from(types, FiltersWindow::TYPES_FIRST, 3);
		from(states, FiltersWindow::STATES_FIRST, 3);
		from(rules, FiltersWindow::RULES_FIRST, 7);
		f.ping = ping;
		let picker = f.ping_picker.picker;
		let drop = cx.ui.windows.pickers[picker].picker.list_box.id;
		let base = cx.ui.windows.part_mut::<ListBoxBase>(drop);
		base.rows.clear_names(cx.es);
		base.selected = 0;
		let list = cx.ui.windows.part_mut::<ListBox>(drop);
		list.top = 0;
		list.lines = 0;
		// "< 200", "< 400", "All"
		for (k, ping) in [0xe8, 0xec, 0xf0].into_iter().enumerate() {
			let text = set_temp(cx, ping);
			ComboBox::add_item(cx, picker, Some(&text), k as i32);
		}
		ComboBox::init(cx, picker, 0xfb, 0x6f, 0x55, 0x56, Some(id), 0);
		filters(cx, id).ping_picker_index = 0;
		ComboBox::show(cx, picker);
		let (ok, cancel) = {
			let f = filters(cx, id);
			(f.ok_button.id, f.cancel_button.id)
		};
		let ok_sprites = cx.ui.ok_button_sprites;
		let close_sprites = cx.ui.close_button_sprites;
		FiltersWindow::make_button(cx, id, ok, 0, 0x3c0, ok_sprites, true, labels::OK);
		FiltersWindow::make_button(
			cx,
			id,
			cancel,
			1,
			0x3de,
			close_sprites,
			false,
			labels::CANCEL,
		);
	}

	/// A button of the set-up's: made at (x, 0x2da) as large as its first
	/// image, its images and its tooltip (a label copied into the screen's
	/// tip of it), opened and drawn.
	#[allow(clippy::too_many_arguments)]
	fn make_button(
		cx: &mut UiCx<'_>,
		id: WindowId,
		button: WindowId,
		button_id: i32,
		x: i32,
		sprites: [civ3_engine::flc::SpriteRef; 3],
		ok: bool,
		text: u32,
	) {
		let (w, h) = {
			let first = &cx.es.sprites[sprites[0]];
			(first.width, first.height)
		};
		FlatButton::create_button(cx, button, None, button_id, x, 0x2da, w, h, Some(id), 0);
		set_images(cx, button, sprites);
		let text = label(cx, text);
		let f = filters(cx, id);
		let tip = if ok { &mut f.ok_tip } else { &mut f.cancel_tip };
		tip.data_mut()[0] = 0;
		tip.append(&text);
		let tip = tip.view().to_vec();
		FlatButton::set_bubble_text(cx, button, Some(&tip));
		dispatch::show(cx, button, 0);
		dispatch::redraw(cx, button);
	}

	/// The screen run (0x0047beb0): read, set up, opened with the ping
	/// chosen, the popups closed, its modal loop, and the background let
	/// go.
	pub fn run_screen(cx: &mut UiCx<'_>, id: WindowId) {
		FiltersWindow::initialize_art(cx, id);
		FiltersWindow::initialize_variables(cx, id);
		dispatch::show(cx, id, 0);
		let (picker, ping) = {
			let f = filters(cx, id);
			(f.ping_picker.picker, f.ping)
		};
		ComboBox::set_selected_id(cx, picker, ping);
		close_popups(cx, false);
		dispatch::set_modal(cx, id, 0, None, None);
		let background = filters(cx, id).background;
		release_sprite(cx, background);
	}

	/// The choices kept (0x0047d580): the boxes' checks as the ini's keys
	/// and the filters' globals, and the ping.
	pub fn save_filters(cx: &mut UiCx<'_>, id: WindowId) {
		let f = filters(cx, id);
		let types = bits(f, FiltersWindow::TYPES_FIRST, 3);
		let players = bits(f, FiltersWindow::PLAYERS_FIRST, 2);
		let rules = bits(f, FiltersWindow::RULES_FIRST, 7);
		let states = bits(f, FiltersWindow::STATES_FIRST, 3);
		let ping = f.ping;
		let mut rules_cx = cx.rules();
		civ3_game::prefs::write_int(&mut rules_cx, STR_TYPE_FILTERS, types, 1);
		civ3_game::prefs::write_int(&mut rules_cx, STR_PLAYER_FILTERS, players, 1);
		civ3_game::prefs::write_int(&mut rules_cx, STR_RULES_FILTERS, rules, 1);
		civ3_game::prefs::write_int(&mut rules_cx, STR_STATE_FILTERS, states, 1);
		civ3_game::prefs::write_int(&mut rules_cx, STR_PING_FILTERS, ping as u32, 0);
		let lobby_data = lobby(cx);
		lobby_data.player_filters = players;
		lobby_data.type_filters = types;
		lobby_data.rules_filters = rules;
		lobby_data.state_filters = states;
		lobby_data.ping_filter = ping;
	}

	/// The screen drawn (slot 0x58): the background, the headings and the
	/// boxes.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let background = filters(cx, id).background;
		draw_sprite(cx, background.0, id, 0, 0);
		FiltersWindow::draw_standard(cx, id);
		FiltersWindow::draw_checkboxes(cx, id);
	}

	/// Its title and headings (0x0047bf90), and its buttons drawn.
	pub fn draw_standard(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		set_style(cx, id, 0x80000000);
		set_font(cx, id, 0x18);
		let (ok, cancel) = {
			let f = filters(cx, id);
			(f.ok_button.id, f.cancel_button.id)
		};
		dispatch::redraw(cx, ok);
		dispatch::redraw(cx, cancel);
		// "FILTERS"
		set_temp(cx, 0xd8);
		text_spread(cx.es.temp_str.data_mut(), 0x20, 2);
		let text = temp(cx);
		Buffer::draw_text_centered(cx, surface, &text, 0, 0x1a, 0x400, text.len() as i32);
		// "HOST PERFORMANCE", "PLAYERS", "TYPE", "STATE", "MODE"
		for (heading, y) in [
			(0xdc, 0x55),
			(0x12c, 0x9d),
			(0x120, 0xf7),
			(0x128, 0x16c),
			(0x124, 0x1e3),
		] {
			let text = set_temp(cx, heading);
			Buffer::draw_text(cx, surface, &text, 100, y, text.len() as i32);
		}
	}

	/// Its boxes (0x0047c280), each checked, unchecked or under the
	/// pointer, with its label, in RGB555's colour (`JGLSys::screen_mask` is always
	/// false).
	pub fn draw_checkboxes(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		set_font(cx, id, 0xe);
		set_style(cx, id, 0x80007ff9);
		for k in 0..FiltersWindow::BOXES_COUNT {
			if k == TURNLESS {
				continue;
			}
			let text = set_temp(cx, ROWS[k as usize].label);
			let (hovered, checked, r) = {
				let f = filters(cx, id);
				(f.hovered, f.checked[k as usize], box_rect(f, k))
			};
			let sprite = if hovered == k as i32 {
				cx.ui.check_box_sprites[1]
			} else if checked != 0 {
				cx.ui.check_box_sprites[2]
			} else {
				cx.ui.check_box_sprites[0]
			};
			draw_sprite(cx, sprite, id, r.left as u32, r.top as u32);
			Buffer::draw_text(
				cx,
				surface,
				&text,
				(r.left + 0x16) as u32,
				r.top as u32,
				text.len() as i32,
			);
		}
	}

	/// The pointer's move (slot 0x6c): the box under it, drawn with a sound
	/// where it changes. The box of TypeFilters' first bit is never drawn
	/// and takes the pointer without a change.
	pub fn handle_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let at = box_at(cx, id, x, y);
		if at == TURNLESS as i32 {
			return;
		}
		if filters(cx, id).hovered == at {
			return;
		}
		filters(cx, id).hovered = at;
		dispatch::redraw(cx, id);
	}

	/// A click (slot 0x74): the box under it checked or unchecked, with a
	/// click and the screen drawn.
	pub fn handle_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let at = box_at(cx, id, x, y);
		if at == -1 {
			return;
		}
		if at != TURNLESS as i32 {
			let checked = &mut filters(cx, id).checked[at as usize];
			*checked = u8::from(*checked == 0);
		}
		play_civ_sound(&mut cx.rules(), 0xd);
		dispatch::redraw(cx, id);
	}

	/// A key (slot 0x8c): ESC ends the screen, RETURN keeps the choices and
	/// ends it. 1.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> i32 {
		if key == 0x1b || key == 0xd {
			if key == 0xd {
				FiltersWindow::save_filters(cx, id);
			}
			end(cx, id);
		}
		1
	}

	/// A button's press (slot 0xd4): OK (0) keeps the choices and Cancel (1)
	/// does not; either ends the screen, with the sound of its button.
	pub fn on_button(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button != 0 && button != 1 {
			return;
		}
		if button == 0 {
			FiltersWindow::save_filters(cx, id);
		}
		dispatch::hide(cx, id);
		play_civ_sound(&mut cx.rules(), button as u32);
		dispatch::release_modal(cx, id);
	}

	/// A poll (slot 0x118): the GameSpy peer's think, where there is one.
	/// 1.
	pub fn poll(cx: &mut UiCx<'_>) -> i32 {
		let peer = cx.ui.gamespy_peer;
		if peer != 0 {
			gamespy::peer_think(cx, peer);
		}
		1
	}

	/// The deleting destructor (its vtable's slot 0): the destructor, and
	/// the storage freed where `flags` has 1. The same from its surface's
	/// vtable (0x00666cc8, slot 0xc), the object 0x274 before the surface.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		FiltersWindow::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		FiltersWindow::delete_instance(cx, id, free);
	}
}

/// The ping's picker's choice (its vtable's slot 8), with the sound of a
/// pick: the choice kept as the ping where it changed. It reads the
/// global's picker and ping, not its own, as the original does. The choice.
pub fn mp_filters_ping_chosen(cx: &mut UiCx<'_>) -> i32 {
	play_civ_sound(&mut cx.rules(), 0x1b);
	let id = cx.ui.filters_window.id;
	let own = filters(cx, id).ping_picker.picker;
	let chosen = cx.ui.windows.pickers[own].picker.selected_id;
	let f = filters(cx, id);
	if chosen != f.ping {
		f.ping = chosen;
	}
	chosen
}

/// The static constructor of the global (0x0047b5a0), in the C runtime's
/// table of initialisers: the constructor, and atexit given the static
/// destructor (0x0047b770), whose result it returns.
pub fn mp_filters_static_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.filters_window.id;
	FiltersWindow::construct(cx, id);
	at_exit(cx, ExitDestroyer::FiltersWindowStaticDestroy);
}

pub fn mp_filters_static_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.filters_window.id;
	FiltersWindow::destruct(cx, id);
}
