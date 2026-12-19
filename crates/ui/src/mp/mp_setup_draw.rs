//! The setup screen's drawing: the paint (slot 0x58 of net_setup_window_vtable,
//! 0x00486990): the frame, the settings as the host or the others see them,
//! and the messages; the frame (0x00486a70): the background, the titles and
//! headings, the game's name, the buttons' texts, the local row's mark and
//! the other hosts', the rules and the players' numbers; the players'
//! numbers (0x0048a500); the rules' list, five rows of it from the scroll
//! bar's place (0x0048a820); and the messages, the newest at the foot
//! (0x00492df0).

use civ3_base::crt::strings::write_decimal;
use civ3_base::literals::source::STR_ELLIPSIS;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::text::text_helpers::text_spread;
use civ3_game::biq::world_size::WorldSize;
use civ3_game::net::mp_player;
use civ3_game::net::multiplayer::is_multiplayer_host;
use civ3_game::player::Leader;

use crate::controls::ui_styles::font_get;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::window_helpers::surface_clip;
use crate::mp::{
	draw_sprite, has_local_slot, human_leader, label, leader, line_height, local_slot, offline,
	session, set_font, set_style, text_width,
};
use crate::mp_setup_screen::NetSetupWindow;
use crate::net::layer_state::layer_local_id;
use crate::picker::{ComboBox, ComboBoxRef};
use crate::source_literals::MP_SETUP_RULES;
use crate::state::UiCx;

// RGB555's colours.
const BLACK: u32 = 0x80000000;
const PLAIN: u32 = 0x80007ff9;
const LIT: u32 = 0x80005960;
const MARK: u32 = 0x80007c00;
const CHECKED: u32 = 0x8000039e;
const MESSAGE: u32 = 0x80007fd9;

/// The screen's text.
fn text(cx: &mut UiCx<'_>, id: WindowId) -> Vec<u8> {
	session(cx, id).text.view().to_vec()
}

/// The screen's text set to `t`.
fn set_text(cx: &mut UiCx<'_>, id: WindowId, t: &[u8]) {
	crate::mp::set_screen_text(cx, id, t);
}

fn clear(cx: &mut UiCx<'_>, id: WindowId) {
	session(cx, id).text.data_mut()[0] = 0;
}

fn append(cx: &mut UiCx<'_>, id: WindowId, t: &[u8]) {
	session(cx, id).text.append(civ3_base::text::cstr::view(t));
}

/// The screen's text spread out (text_spread's), as the headings are.
fn spread(cx: &mut UiCx<'_>, id: WindowId) {
	text_spread(session(cx, id).text.data_mut(), 0x20, 2);
}

fn text_at(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
	let t = text(cx, id);
	Buffer::draw_text(
		cx,
		SurfaceAt::Form(id),
		&t,
		x as u32,
		y as u32,
		t.len() as i32,
	);
}

fn centred(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, width: i32) {
	let t = text(cx, id);
	Buffer::draw_text_centered(
		cx,
		SurfaceAt::Form(id),
		&t,
		x as u32,
		y as u32,
		width as u32,
		t.len() as i32,
	);
}

fn in_rect(cx: &mut UiCx<'_>, id: WindowId, mut rect: UiRect) {
	let t = text(cx, id);
	Buffer::draw_text_in_rect(cx, SurfaceAt::Form(id), &t, &mut rect, t.len() as i32);
}

fn in_box(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, w: i32, h: i32) {
	let t = text(cx, id);
	if let Some(phone) = &mut cx.ui.phone {
		let row = (y - 0x7e) / NetSetupWindow::ROW_HEIGHT;
		phone.multiplayer.slots[row as usize][usize::from(x == 0x2ae)] = crate::labels::text(&t);
	}
	Buffer::draw_text_in(
		cx,
		SurfaceAt::Form(id),
		&t,
		x as u32,
		y as u32,
		w as u32,
		h as u32,
		t.len() as i32,
	);
}

fn fill(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, w: i32, h: i32, colour: u32) {
	GraphicWindow::fill_rect(cx, id, x as u32, y as u32, w as u32, h as u32, colour);
}

/// The screen's text cut to `room` pixels with "..." after it where it is
/// wider.
fn fit(cx: &mut UiCx<'_>, id: WindowId, room: i32) {
	let fits = |cx: &mut UiCx<'_>| {
		let left = room - text_width(cx, id, STR_ELLIPSIS);
		let t = text(cx, id);
		text_width(cx, id, &t) <= left
	};
	if fits(cx) {
		return;
	}
	if !fits(cx) {
		loop {
			let session_data = session(cx, id);
			let length = session_data.text.size();
			session_data.text.data_mut()[length - 1] = 0;
			if fits(cx) {
				break;
			}
		}
	}
	append(cx, id, STR_ELLIPSIS);
}

/// Whether this machine's record is found, by the screen player where the
/// network object does not match machines (its screen player not 0).
fn found_local_slot(cx: &UiCx<'_>) -> bool {
	if cx.gs.mp_peer.use_network_player_id == 0 {
		return cx.ui.screen_player() != 0;
	}
	let local = layer_local_id(cx);
	(1..=mp_player::MACHINES).any(|k| cx.ui.net.record(k).id == local)
}

fn hosts(cx: &UiCx<'_>) -> bool {
	is_multiplayer_host(cx.gs)
}

/// Whether the player's id is among the game's players.
fn in_game(cx: &UiCx<'_>, player: i32) -> bool {
	let id = cx.gs.players[player as usize].id as u32;
	(cx.gs.game.active_players >> (id & 31)) & 1 != 0
}

/// A civilization's name appended, after the AI's mark of each of the
/// scenario's leaders of it that no person plays where the scenario has
/// human leaders.
fn add_civilization(cx: &mut UiCx<'_>, id: WindowId, civ: i32) {
	if human_leader(cx) {
		for i in 0..cx.gs.scenario.leader_count {
			let l = leader(cx, i);
			if l.civ == civ && l.human == 0 {
				let ai = label(cx, 0xd80);
				append(cx, id, &ai);
			}
		}
	}
	let name = civ3_game::state::scenario::civilization(cx.gs, civ)
		.name(cx.es)
		.to_vec();
	append(cx, id, &name);
}

/// The waiting label, blinking every three seconds.
fn waiting(cx: &UiCx<'_>) -> Vec<u8> {
	let offset = if civ3_core::timer::milliseconds() % 6000 < 3000 {
		0x10
	} else {
		0
	};
	label(cx, offset)
}

/// A player's leader's name.
fn leader_name(cx: &mut UiCx<'_>, player: i32) -> Vec<u8> {
	Leader::leader_name(&mut cx.rules(), player)
}

fn close(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
	ComboBox::hide(cx, picker);
}

fn select(cx: &mut UiCx<'_>, picker: ComboBoxRef, choice: i32) {
	ComboBox::set_selected_id(cx, picker, choice);
}

fn reset(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
	ComboBox::show(cx, picker);
}

fn rect_empty(rect: &UiRect) -> bool {
	rect.right <= rect.left || rect.bottom <= rect.top
}

impl NetSetupWindow {
	/// The screen drawn (slot 0x58).
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		if let Some(phone) = &mut cx.ui.phone {
			phone.multiplayer.clear_labels();
		}
		set_style(cx, id, BLACK);
		NetSetupWindow::draw_standard(cx, id);
		set_font(cx, id, 0xe);
		let local = local_slot(cx);
		if !hosts(cx) || cx.ui.net.record(local as u32).ready != 0 {
			NetSetupWindow::draw_settings(cx, id);
		} else {
			NetSetupWindow::draw_host_settings(cx, id);
		}
		NetSetupWindow::draw_chat(cx, id);
	}

	/// The frame (0x00486a70).
	pub fn draw_standard(cx: &mut UiCx<'_>, id: WindowId) {
		let background = session(cx, id).background;
		draw_sprite(cx, background.0, id, 0, 0);
		set_style(cx, id, BLACK);
		set_font(cx, id, 0x18);
		let title = label(cx, 0x3c8);
		set_text(cx, id, &title);
		spread(cx, id);
		centred(cx, id, 0, 0x19, 0x400);
		set_font(cx, id, 0x14);
		for (heading, x, y) in [
			(0x1fc, 0x28, 0x4e),
			(0x1c4, 0x17e, 0x4e),
			(0x160, 0x17e, 0x1b5),
			(0x15c, 0x17e, 0x24f),
		] {
			let t = label(cx, heading);
			set_text(cx, id, &t);
			spread(cx, id);
			text_at(cx, id, x, y);
		}
		set_font(cx, id, 0x10);
		set_style(cx, id, PLAIN);
		for k in 0..11 {
			let t = label(cx, 0x200 + 4 * k as u32);
			set_text(cx, id, &t);
			text_at(cx, id, 0x2c, 0x99 + 0x2d * k);
		}
		let t = label(cx, 0x3cc);
		set_text(cx, id, &t);
		text_at(cx, id, 0x17e, 0x67);
		let t = label(cx, 0x720);
		set_text(cx, id, &t);
		text_at(cx, id, 0x2ae, 0x67);
		if !offline(cx) {
			let t = label(cx, 0x54);
			set_text(cx, id, &t);
			set_font(cx, id, 0xa);
			centred(cx, id, 0x3c9, 0x69, 0x18);
		}
		let name_lit = hosts(cx) && session(cx, id).session_name_hovered != 0;
		set_style(cx, id, if name_lit { LIT } else { PLAIN });
		set_font(cx, id, 0x10);
		let address = cx.ui.net.mp_setup.session_address;
		set_text(cx, id, address.view());
		fit(cx, id, 0x10a);
		centred(cx, id, 0x2e, 0x7b, 0x10a);
		set_style(cx, id, PLAIN);
		if hosts(cx) {
			if session(cx, id).launch_hovered != 0 {
				set_style(cx, id, LIT);
			}
			let t = label(cx, 0x188);
			set_text(cx, id, &t);
			let r = session(cx, id).hit_boxes[Self::LAUNCH_BOX];
			in_rect(cx, id, r);
		}
		if session(cx, id).from_save == 0 {
			set_style(cx, id, PLAIN);
			if session(cx, id).leader_name_hovered != 0 {
				set_style(cx, id, LIT);
			}
			let t = label(cx, 0x7f0);
			set_text(cx, id, &t);
			let r = session(cx, id).hit_boxes[Self::LEADER_NAME_BOX];
			in_rect(cx, id, r);
		}
		set_style(cx, id, BLACK);
		if !offline(cx) {
			let own = session(cx, id).own_row;
			let sprites = session(cx, id).ready_mark_sprites;
			if session(cx, id).ready_hovered != 0 {
				if has_local_slot(cx) && !rect_empty(&own) {
					fill(
						cx,
						id,
						own.left - 2,
						own.top - 2,
						own.right - own.left + 4,
						own.bottom - own.top + 4,
						MARK,
					);
				}
				draw_sprite(cx, sprites[1].0, id, own.left as u32, own.top as u32);
			}
			for k in 1..=8 {
				let (kind, ready) = {
					let record = cx.ui.net.record(k as u32);
					(record.kind, record.ready)
				};
				let hovered = session(cx, id).ready_hovered != 0;
				if k == local_slot(cx) && hovered {
					continue;
				}
				if kind != mp_player::REMOTE {
					continue;
				}
				if k == local_slot(cx) && !rect_empty(&own) {
					fill(
						cx,
						id,
						0x3c7,
						0x79 + NetSetupWindow::ROW_HEIGHT * (k - 1) - 2,
						own.right - own.left + 4,
						own.bottom - own.top + 4,
						MARK,
					);
				}
				let sprite = if ready != 0 { sprites[2] } else { sprites[0] };
				let y = 0x79 + NetSetupWindow::ROW_HEIGHT * (k - 1);
				draw_sprite(cx, sprite.0, id, 0x3c9, y as u32);
			}
		}
		NetSetupWindow::draw_rules(cx, id);
		if human_leader(cx) || (!offline(cx) && session(cx, id).from_save != 0) {
			NetSetupWindow::draw_player_numbers(cx, id);
		}
		set_style(cx, id, BLACK);
	}

	/// The players' numbers (0x0048a500). The original's loop goes to nine,
	/// past the eight rows, the ninth's spot the screen's following fields
	/// (`number_spot`).
	pub fn draw_player_numbers(cx: &mut UiCx<'_>, id: WindowId) {
		if has_local_slot(cx) {
			let local = local_slot(cx);
			let session_data = session(cx, id).number_spot(local - 1);
			let (left, top, right, bottom) = (
				session_data.left - 2,
				session_data.top - 2,
				session_data.right + 2,
				session_data.bottom + 2,
			);
			fill(cx, id, left, top, right - left + 2, bottom - top + 1, MARK);
		}
		for k in 0..9 {
			let (kind, player) = {
				let record = cx.ui.net.record(k as u32 + 1);
				(record.kind, record.player)
			};
			let session_data = session(cx, id).number_spot(k);
			let mut shown = kind == mp_player::REMOTE
				|| ((kind == mp_player::AI || kind == mp_player::PERSON) && offline(cx));
			if !shown && (session(cx, id).from_save != 0 || human_leader(cx)) {
				shown = kind == mp_player::AI;
			}
			if !shown {
				continue;
			}
			set_style(cx, id, BLACK);
			let local = local_slot(cx);
			let (number_lit, number_row, sprites) = {
				let s = session(cx, id);
				(
					s.own_number_hovered,
					s.hovered_number_row,
					s.player_number_sprites,
				)
			};
			let lit_row = (k == local - 1 && number_lit != 0) || k == number_row;
			let sprite = if lit_row { sprites[1] } else { sprites[0] };
			draw_sprite(
				cx,
				sprite.0,
				id,
				session_data.left as u32,
				session_data.top as u32,
			);
			let s = session(cx, id);
			s.text.data_mut()[0] = 0;
			write_decimal(s.text.data_mut(), player);
			in_rect(cx, id, session_data);
		}
	}

	/// The rules' list (0x0048a820), five rows of it from the scroll bar's
	/// place: a rule's box drawn where it may be changed (where the
	/// scenario allows or in the tournament's mode, never the random
	/// victory's (0x20000) nor in a saved game), and its label.
	pub fn draw_rules(cx: &mut UiCx<'_>, id: WindowId) {
		set_font(cx, id, 0xe);
		let (victory_default, rules_default) = {
			let setup = &cx.gs.scenario.game_setup;
			(setup.default_victory_conditions, setup.use_default_rules)
		};
		let global = cx.ui.net_setup_window.id;
		for k in 0..18 {
			let rule = MP_SETUP_RULES[k as usize] as u32;
			let row = k % 9 - session(cx, id).rules_scroll;
			let mut editable = if victory_default != 0 {
				rules_default != 0 || rule & 0x1001f != 0
			} else {
				rules_default != 0 && rule & 0x6ffe0 != 0
			};
			if !editable {
				editable = cx.ui.net.mp_setup.game_kind == 3;
			}
			if editable && rule == 0x20000 {
				editable = false;
			}
			if session(cx, global).from_save != 0 {
				editable = false;
			}
			if !(0..5).contains(&row) {
				continue;
			}
			let y = 0x1d3 + 23 * (row % 5);
			let x = if k < 9 { 0x17e } else { 0x2a0 };
			let check = cx.ui.check_box_sprites;
			let sprite = if cx.ui.net.mp_setup.rules & rule != 0 {
				set_style(cx, id, CHECKED);
				check[2]
			} else if session(cx, id).hovered_rule == k {
				set_style(cx, id, LIT);
				check[1]
			} else {
				set_style(cx, id, BLACK);
				check[0]
			};
			if editable {
				draw_sprite(cx, sprite, id, x as u32, y as u32);
			}
			let t = label(cx, 0x89c + 4 * k as u32);
			set_text(cx, id, &t);
			text_at(cx, id, x + 0x14, y);
		}
		set_font(cx, id, 0x10);
	}

	/// The settings as the host sees them while not ready (0x00487590): the
	/// settings' pickers, or a scenario's or saved game's texts for the
	/// map's; the players' and civilizations' pickers, the hosts' rows as
	/// texts, and a saved game's players.
	pub fn draw_host_settings(cx: &mut UiCx<'_>, id: WindowId) {
		let (settings, players, civs) = {
			let session_data = session(cx, id);
			(
				session_data.settings.map(|p| p.picker),
				session_data.players.map(|p| p.picker),
				session_data.civs.map(|p| p.picker),
			)
		};
		let reset_shown = |cx: &mut UiCx<'_>, combo: ComboBoxRef| {
			if cx.ui.windows.pickers[combo].picker.enabled != 0 {
				reset(cx, combo);
			}
		};
		set_font(cx, id, 0xe);
		let game = cx.ui.net.mp_setup.clone();
		let map_loaded = cx.gs.scenario.sections_loaded[1] != 0;
		let (use_random_map, from_save) = {
			let session_data = session(cx, id);
			(session_data.use_random_map, session_data.from_save)
		};
		if (!map_loaded || use_random_map != 0) && from_save == 0 {
			select(cx, settings[3], game.world_size);
			select(cx, settings[4], game.barbarians + 1);
			select(cx, settings[5], game.landmass);
			select(cx, settings[6], game.ocean_coverage);
			select(cx, settings[7], game.aridity);
			select(cx, settings[8], game.temperature);
			select(cx, settings[9], game.age);
			select(cx, settings[10], game.difficulty);
			for &setting in &settings[3..=10] {
				reset_shown(cx, setting);
			}
		} else {
			for &setting in &settings[3..=10] {
				close(cx, setting);
			}
			for k in 3..=10 {
				let mut offset = 0x1c0;
				if k == 4 {
					let barbarians = cx.gs.scenario.map.world.chosen_barbarian_activity;
					offset = if barbarians == 4 {
						0x884
					} else {
						0x81c_u32.wrapping_add(4u32.wrapping_mul(barbarians as u32))
					};
				}
				let t = label(cx, offset);
				set_text(cx, id, &t);
				if let Some(phone) = &mut cx.ui.phone {
					phone.multiplayer.settings[k as usize] = crate::labels::text(&t);
				}
				centred(cx, id, 0x2c, 0x137 + 0x2d * (k - 3), 0xfb);
			}
		}
		let game = cx.ui.net.mp_setup.clone();
		select(cx, settings[0], game.game_type);
		reset_shown(cx, settings[0]);
		select(cx, settings[1], game.game_kind);
		reset_shown(cx, settings[1]);
		select(cx, settings[2], game.turn_timer);
		reset_shown(cx, settings[2]);
		if !offline(cx) {
			let t = label(cx, 0x58);
			set_text(cx, id, &t);
			set_font(cx, id, 0xa);
			set_style(cx, id, PLAIN);
			centred(cx, id, 0x3a7, 0x69, 0x18);
			set_font(cx, id, 0xe);
			set_style(cx, id, BLACK);
		}
		if session(cx, id).from_save != 0 {
			for k in 0..8i32 {
				let y = 0x7e + 0x23 * k;
				let kind = cx.ui.net.record(k as u32 + 1).kind;
				if !offline(cx) {
					if kind == mp_player::REMOTE {
						close(cx, players[k as usize]);
					} else if in_game(cx, k + 1) {
						reset(cx, players[k as usize]);
					} else {
						close(cx, players[k as usize]);
					}
				} else {
					close(cx, players[k as usize]);
					if in_game(cx, k + 1) {
						clear(cx, id);
						let ready = session(cx, id).ready[(k + 1) as usize];
						if ready == 0 && kind == mp_player::REMOTE && k != 0 {
							set_style(cx, id, MARK);
							let t = waiting(cx);
							append(cx, id, &t);
						} else {
							let t = leader_name(cx, k + 1);
							append(cx, id, &t);
						}
						in_box(cx, id, 0x17e, y, 0x125, 0xc);
						set_style(cx, id, BLACK);
					}
				}
				close(cx, civs[k as usize]);
				let civ_text = |cx: &mut UiCx<'_>| {
					clear(cx, id);
					let player = cx.ui.net.record(k as u32 + 1).player;
					let race = cx.gs.players[player as usize].race;
					if race > 0 {
						add_civilization(cx, id, race);
					}
					in_box(cx, id, 0x2ae, y, 0xd2, 0xc);
				};
				let kind = cx.ui.net.record(k as u32 + 1).kind;
				if kind == mp_player::REMOTE || kind == mp_player::AI {
					if !offline(cx) {
						clear(cx, id);
						// A player out of the game is given the first in it
						// (the original marks owes_record by that player).
						let player = cx.ui.net.record(k as u32 + 1).player;
						if !in_game(cx, player) {
							for p in 1..32 {
								if !civ3_game::player::player::in_game(cx.gs, p) {
									continue;
								}
								cx.ui.net.record_mut(k as u32 + 1).player = p;
								session(cx, id).set_owes_record(p as usize);
								break;
							}
						}
						let ready = session(cx, id).ready[(k + 1) as usize];
						if ready == 0 && k != 0 {
							set_style(cx, id, MARK);
							let t = waiting(cx);
							append(cx, id, &t);
						} else {
							let player = cx.ui.net.record(k as u32 + 1).player;
							let t = leader_name(cx, player);
							append(cx, id, &t);
							fit(cx, id, 0xfb);
						}
						in_box(cx, id, 0x17e, y, 0x125, 0xc);
						set_style(cx, id, BLACK);
					}
					civ_text(cx);
				} else {
					let player = cx.ui.net.record(k as u32 + 1).player;
					if offline(cx) && in_game(cx, player) {
						civ_text(cx);
					}
				}
			}
			return;
		}
		let count = |cx: &UiCx<'_>| cx.gs.scenario.civilization_count;
		for k in 0..8i32 {
			let y = 0x7e + 0x23 * k;
			let slot = k as u32 + 1;
			let civ_slot = civs[k as usize];
			let civ_text = |cx: &mut UiCx<'_>, civ: i32, none_shown: bool| {
				close(cx, civ_slot);
				clear(cx, id);
				if civ >= count(cx) {
					let t = label(cx, 0x884);
					append(cx, id, &t);
				} else if if none_shown { civ <= 0 } else { civ == -1 } {
					let t = label(cx, 0x1e0);
					append(cx, id, &t);
				} else if civ > 0 {
					add_civilization(cx, id, civ);
				}
				in_box(cx, id, 0x2ae, y, 0xd2, 0xc);
			};
			let random = |cx: &mut UiCx<'_>| {
				let mut civ = cx.ui.net.record(slot).civ;
				if civ == -3 || civ == -2 {
					civ = count(cx);
					cx.ui.net.record_mut(slot).civ = civ;
				}
				civ
			};
			let leader_random = |cx: &UiCx<'_>| {
				let player = cx.ui.net.record(slot).player;
				leader(cx, player - 1).civ == -3
			};
			let kind = cx.ui.net.record(slot).kind;
			if kind == mp_player::REMOTE && session(cx, id).joined[slot as usize] != 0 {
				close(cx, players[k as usize]);
				clear(cx, id);
				let local = local_slot(cx);
				let named = found_local_slot(cx) && session(cx, id).has_joined(local);
				if named {
					let name = cx.ui.net.record(slot).name;
					append(cx, id, name.view());
					fit(cx, id, 0xfb);
				} else {
					let t = label(cx, 0x14);
					append(cx, id, &t);
				}
				in_box(cx, id, 0x17e, y, 0x125, 0xc);
				if k != 0 {
					close(cx, civ_slot);
					clear(cx, id);
					let civ = cx.ui.net.record(slot).civ;
					if civ <= 0 {
						continue;
					}
					if civ >= count(cx) {
						let t = label(cx, 0x884);
						append(cx, id, &t);
					} else {
						add_civilization(cx, id, civ);
					}
					in_box(cx, id, 0x2ae, y, 0xd2, 0xc);
				} else if human_leader(cx) {
					if leader_random(cx) {
						if cx.ui.net.record(slot).civ < 0 {
							let civ = count(cx);
							cx.ui.net.record_mut(slot).civ = civ;
						}
						let civ = cx.ui.net.record(slot).civ;
						select(cx, civ_slot, civ);
						reset(cx, civ_slot);
					} else {
						let civ = random(cx);
						civ_text(cx, civ, true);
					}
				} else {
					if cx.ui.net.record(slot).civ <= 0 {
						let civ = count(cx);
						cx.ui.net.record_mut(slot).civ = civ;
					}
					let civ = cx.ui.net.record(slot).civ;
					select(cx, civ_slot, civ);
					reset(cx, civ_slot);
				}
				continue;
			}
			select(cx, players[k as usize], kind);
			reset(cx, players[k as usize]);
			if kind != mp_player::AI && kind != mp_player::PERSON {
				if human_leader(cx) {
					close(cx, civ_slot);
				} else {
					if cx.ui.net.record(slot).civ <= 0 {
						let civ = count(cx);
						cx.ui.net.record_mut(slot).civ = civ;
					}
					let civ = cx.ui.net.record(slot).civ;
					select(cx, civ_slot, civ);
					reset(cx, civ_slot);
				}
				continue;
			}
			if cx.ui.net.record(slot).civ <= 0 {
				let civ = count(cx);
				cx.ui.net.record_mut(slot).civ = civ;
			}
			if human_leader(cx) && !leader_random(cx) {
				let civ = random(cx);
				civ_text(cx, civ, false);
			} else {
				let civ = cx.ui.net.record(slot).civ;
				select(cx, civ_slot, civ);
				reset(cx, civ_slot);
			}
		}
	}

	/// The settings as texts (0x00488ca0), as the other machines and a ready
	/// host see them, with the players' rows: a hotseat or e-mail game's, a
	/// saved network game's, or a new network game's, whose own row keeps
	/// its civilization's picker while it is not ready.
	pub fn draw_settings(cx: &mut UiCx<'_>, id: WindowId) {
		let (settings, players, civs) = {
			let session_data = session(cx, id);
			(
				session_data.settings.map(|p| p.picker),
				session_data.players.map(|p| p.picker),
				session_data.civs.map(|p| p.picker),
			)
		};
		for setting in settings {
			close(cx, setting);
		}
		set_font(cx, id, 0xe);
		let setting = |cx: &mut UiCx<'_>, t: &[u8], y: i32| {
			if let Some(phone) = &mut cx.ui.phone {
				let row = (y - 0xb0) / 0x2d;
				phone.multiplayer.settings[row as usize] = crate::labels::text(t);
			}
			set_text(cx, id, t);
			centred(cx, id, 0x2c, y, 0xfb);
		};
		let game = cx.ui.net.mp_setup.clone();
		let t = label(
			cx,
			0x1e8_u32.wrapping_add(4u32.wrapping_mul(game.game_type as u32)),
		);
		setting(cx, &t, 0xb0);
		let t = label(
			cx,
			0x198_u32.wrapping_add(4u32.wrapping_mul(game.game_kind as u32)),
		);
		setting(cx, &t, 0xdd);
		let timer = game.turn_timer;
		let t = label(
			cx,
			if timer == -1 || timer == 3 {
				0x1e0
			} else {
				0xc4_u32.wrapping_add(4u32.wrapping_mul(timer as u32))
			},
		);
		setting(cx, &t, 0x10a);
		let fixed = |cx: &mut UiCx<'_>| {
			let session_data = session(cx, id);
			let (use_random_map, from_save) = (session_data.use_random_map, session_data.from_save);
			(cx.gs.scenario.sections_loaded[1] != 0 && use_random_map == 0) || from_save != 0
		};
		let chosen = |cx: &UiCx<'_>, value: i32, names: u32| {
			label(
				cx,
				if value == 3 {
					0x884
				} else {
					names.wrapping_add(4u32.wrapping_mul(value as u32))
				},
			)
		};
		let fixed_label = |cx: &UiCx<'_>| label(cx, 0x1c0);
		if fixed(cx) {
			let t = fixed_label(cx);
			setting(cx, &t, 0x137);
		} else {
			// A peer may still be receiving the scenario for this choice.
			let t = if let Some(size) = WorldSize::index(game.world_size)
				&& size < cx.gs.scenario.size_choices()
			{
				civ3_game::state::scenario::record(cx.gs.scenario.world_sizes.as_deref(), size)
					.name
					.view()
					.to_vec()
			} else {
				label(cx, 0x884)
			};
			setting(cx, &t, 0x137);
		}
		let barbarians = if fixed(cx) {
			cx.gs.scenario.map.world.chosen_barbarian_activity
		} else {
			game.barbarians
		};
		let t = label(
			cx,
			if barbarians == 4 {
				0x884
			} else {
				0x81c_u32.wrapping_add(4u32.wrapping_mul(barbarians as u32))
			},
		);
		setting(cx, &t, 0x164);
		let t = if fixed(cx) {
			fixed_label(cx)
		} else {
			label(
				cx,
				if game.landmass == 3 {
					0x884
				} else {
					0x844_u32.wrapping_sub(4u32.wrapping_mul(game.landmass as u32))
				},
			)
		};
		setting(cx, &t, 0x191);
		let t = if fixed(cx) {
			fixed_label(cx)
		} else {
			chosen(cx, game.ocean_coverage, 0x830)
		};
		setting(cx, &t, 0x1be);
		let t = if fixed(cx) {
			fixed_label(cx)
		} else {
			chosen(cx, game.aridity, 0x84c)
		};
		setting(cx, &t, 0x1eb);
		let t = if fixed(cx) {
			fixed_label(cx)
		} else {
			label(
				cx,
				if game.temperature == 3 {
					0x884
				} else {
					0x864_u32.wrapping_sub(4u32.wrapping_mul(game.temperature as u32))
				},
			)
		};
		setting(cx, &t, 0x218);
		let t = if fixed(cx) {
			fixed_label(cx)
		} else {
			chosen(cx, game.age, 0x86c)
		};
		setting(cx, &t, 0x245);
		let t = if fixed(cx) {
			fixed_label(cx)
		} else {
			civ3_game::state::scenario::difficulty(cx.gs, game.difficulty)
				.name
				.view()
				.to_vec()
		};
		setting(cx, &t, 0x272);
		let count = |cx: &UiCx<'_>| cx.gs.scenario.civilization_count;
		if offline(cx) {
			for k in 0..8i32 {
				let slot = k as u32 + 1;
				let y = 0x7e + 0x23 * k;
				close(cx, players[k as usize]);
				close(cx, civs[k as usize]);
				clear(cx, id);
				let loaded = session(cx, id).from_save != 0;
				let kind = cx.ui.net.record(slot).kind;
				if loaded && in_game(cx, k + 1) {
					let ready = session(cx, id).ready[slot as usize];
					if ready == 0 && kind == mp_player::REMOTE && k != 0 {
						let t = leader_name(cx, k + 1);
						append(cx, id, &t);
					} else {
						set_style(cx, id, MARK);
						let t = waiting(cx);
						append(cx, id, &t);
					}
				} else if kind == mp_player::PERSON || kind == mp_player::REMOTE {
					let name = cx.ui.net.record(slot).name;
					append(cx, id, name.view());
					fit(cx, id, 0xfb);
				} else if kind == mp_player::AI {
					let t = label(cx, 0x1e4);
					append(cx, id, &t);
				} else if kind == mp_player::CLOSED {
					let t = label(cx, 0x190);
					append(cx, id, &t);
				} else if !loaded {
					let t = label(cx, 0x18c);
					append(cx, id, &t);
				}
				in_box(cx, id, 0x17e, y, 0xfb, 0xc);
				set_style(cx, id, BLACK);
				clear(cx, id);
				let row_id = cx.gs.players[(k + 1) as usize].id;
				if session(cx, id).from_save != 0 && in_game(cx, k + 1) && row_id != 0 {
					let race = cx.gs.players[(k + 1) as usize].race;
					add_civilization(cx, id, race);
				} else {
					let civ = cx.ui.net.record(slot).civ;
					if civ >= count(cx) {
						let t = label(cx, 0x884);
						append(cx, id, &t);
					} else if civ > 0 {
						add_civilization(cx, id, civ);
					}
				}
				in_box(cx, id, 0x2ae, y, 0xd2, 0xc);
			}
			return;
		}
		if session(cx, id).from_save != 0 {
			for k in 0..8i32 {
				let slot = k as u32 + 1;
				let y = 0x7e + 0x23 * k;
				close(cx, players[k as usize]);
				close(cx, civs[k as usize]);
				let kind = cx.ui.net.record(slot).kind;
				if kind != mp_player::REMOTE && kind != mp_player::AI {
					continue;
				}
				clear(cx, id);
				let player = cx.ui.net.record(slot).player;
				if !in_game(cx, player) {
					for p in 1..32 {
						if !civ3_game::player::player::in_game(cx.gs, p) {
							continue;
						}
						cx.ui.net.record_mut(slot).player = p;
						session(cx, id).set_owes_record(p as usize);
						break;
					}
				}
				let ready = session(cx, id).ready[slot as usize];
				let kind = cx.ui.net.record(slot).kind;
				if ready == 0 && kind != mp_player::AI && k != 0 {
					set_style(cx, id, MARK);
					let t = waiting(cx);
					append(cx, id, &t);
				} else {
					let player = cx.ui.net.record(slot).player;
					let t = leader_name(cx, player);
					append(cx, id, &t);
				}
				in_box(cx, id, 0x17e, y, 0x125, 0xc);
				set_style(cx, id, BLACK);
				clear(cx, id);
				let player = cx.ui.net.record(slot).player;
				let race = cx.gs.players[player as usize].race;
				if race > 0 {
					add_civilization(cx, id, race);
				}
				in_box(cx, id, 0x2ae, y, 0xd2, 0xc);
			}
			return;
		}
		for k in 0..8i32 {
			let slot = k as u32 + 1;
			let y = 0x7e + 0x23 * k;
			let civ_slot = civs[k as usize];
			close(cx, players[k as usize]);
			clear(cx, id);
			// The original reads an unset local where the scenario has no
			// human leaders; the record's civilization is taken instead.
			let civ_text = |cx: &mut UiCx<'_>| {
				let mut shown = cx.ui.net.record(slot).civ;
				if human_leader(cx) && (shown == -3 || shown == -2) {
					shown = count(cx);
					cx.ui.net.record_mut(slot).civ = shown;
				}
				clear(cx, id);
				let civ = cx.ui.net.record(slot).civ;
				if civ >= count(cx) {
					let t = label(cx, 0x884);
					append(cx, id, &t);
				} else if shown == -1 {
					let t = label(cx, 0x1e0);
					append(cx, id, &t);
				} else if civ > 0 {
					add_civilization(cx, id, civ);
				}
				in_box(cx, id, 0x2ae, y, 0xd2, 0xc);
			};
			let kind = cx.ui.net.record(slot).kind;
			if kind != mp_player::REMOTE {
				let offset = if kind == mp_player::OPEN {
					0x18c
				} else if kind == mp_player::CLOSED {
					0x190
				} else {
					0x1e4
				};
				let t = label(cx, offset);
				append(cx, id, &t);
				in_box(cx, id, 0x17e, y, 0x125, 0xc);
				close(cx, civ_slot);
				if cx.ui.net.record(slot).kind == mp_player::AI {
					civ_text(cx);
				}
				continue;
			}
			let joined = session(cx, id).joined[slot as usize] != 0;
			let local = local_slot(cx);
			if joined && has_local_slot(cx) && session(cx, id).has_joined(local) {
				let name = cx.ui.net.record(slot).name;
				append(cx, id, name.view());
				fit(cx, id, 0xfb);
			} else {
				let t = label(cx, 0x14);
				append(cx, id, &t);
			}
			in_box(cx, id, 0x17e, y, 0x125, 0xc);
			let local = local_slot(cx);
			if (found_local_slot(cx) && k + 1 != local)
				|| cx.ui.net.record(local as u32).ready != 0
				|| (human_leader(cx) && leader(cx, cx.ui.net.record(slot).player - 1).civ != -3)
			{
				close(cx, civ_slot);
				civ_text(cx);
			} else {
				if cx.ui.net.record(slot).civ < 0 {
					let civ = count(cx);
					cx.ui.net.record_mut(slot).civ = civ;
				}
				let civ = cx.ui.net.record(slot).civ;
				select(cx, civ_slot, civ);
				reset(cx, civ_slot);
			}
		}
	}

	/// The messages (0x00492df0), the newest at the foot: each in its
	/// colour (the default's where it has none), the lines of a message not
	/// yet measured counted as it is drawn on the last line.
	pub fn draw_chat(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let saved = surface_clip(cx, surface).unwrap_or_default();
		let field = session(cx, id).chat_field.id;
		dispatch::redraw(cx, field);
		let f2 = font_get(cx, 0x10, 2);
		let f1 = font_get(cx, 0x10, 1);
		let f0 = font_get(cx, 0x10, 0);
		let es = &*cx.es;
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.set_font(es, f0, f1, f2, None);
		let ring = |v: i32| v % 256;
		let (first, last, scroll) = {
			let session_data = session(cx, id);
			(
				session_data.first_message,
				session_data.last_message,
				session_data.messages_scroll,
			)
		};
		let shown = ring(last - first + 0x100);
		let mut k = ring(scroll - shown + last + 0xff);
		if session(cx, id).messages[k as usize].is_empty() {
			return;
		}
		let line = |cx: &mut UiCx<'_>| line_height(cx, id);
		let five = 5 * line(cx);
		let top = 0x2c0 - 5 * line(cx);
		let clip = UiRect {
			left: 0x17e,
			top,
			right: 0x3c2,
			bottom: top + five,
		};
		set_clip(cx, id, &clip);
		let colour = |cx: &mut UiCx<'_>, m: i32| {
			let own = session(cx, id).message_colors[m as usize];
			set_style(cx, id, if own != 0 { own as u32 } else { MESSAGE });
		};
		let draw = |cx: &mut UiCx<'_>, m: i32, y: i32| {
			let t = session(cx, id).messages[m as usize].view().to_vec();
			Buffer::draw_wrapped_at(cx, surface, Some(&t), 0x17e, y, 0x244) as i32
		};
		let lines = session(cx, id).message_lines[k as usize];
		if lines == -1 {
			// A message not yet measured: drawn on the last line, and its
			// lines past it counted.
			colour(cx, k);
			let y = 0x2c0 - line(cx);
			let bottom = draw(cx, k, y);
			if bottom > 0x2c0 {
				let over = line(cx) + bottom - 0x2c0;
				let n = over / line(cx);
				let session_data = session(cx, id);
				session_data.message_lines[k as usize] = n;
				session_data.redraw = 1;
				set_clip(cx, id, &saved);
				return;
			}
			session(cx, id).message_lines[k as usize] = 1;
		} else {
			colour(cx, k);
			let y = 0x2c0 - line(cx) * lines;
			draw(cx, k, y);
		}
		let lines = session(cx, id).message_lines[k as usize];
		let mut y = 0x2c0 - line(cx) * lines;
		while y > 0x266 {
			k = if k - 1 == -1 { 0xff } else { k - 1 };
			let n = session(cx, id).message_lines[k as usize];
			if n == -1 {
				break;
			}
			colour(cx, k);
			let at = y - line(cx) * n;
			draw(cx, k, at);
			y -= line(cx) * session(cx, id).message_lines[k as usize];
		}
		set_clip(cx, id, &saved);
	}
}

/// The form's surface's clip set to `rect`.
fn set_clip(cx: &mut UiCx<'_>, id: WindowId, rect: &UiRect) {
	let rect = *rect;
	cx.with_surface(SurfaceAt::Form(id), |calls, s| {
		s.set_clip(civ3_engine::pcx::BufferOwner::es(calls), Some(&rect))
	});
}
