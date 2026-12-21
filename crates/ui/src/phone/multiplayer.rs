//! Slot labels come from the setup screen. The same row can belong to
//! a picker, a named player, or an unassigned leader in a saved game.
use civ3_engine::regions::UiRect;
use civ3_game::net::{mp_player, multiplayer::is_multiplayer_host};
use civ3_window::{Rect, input::key};

use super::dialog::{self, Choice};
use super::label as name;
use super::paint::{Align, INK, UMBER};
use super::pieces::inset;
use super::{Action, Focus, Layout, Phone, setup};
use crate::classes::ClassId;
use crate::gamespy_connecting::GameSpyWindow;
use crate::labels::text;
use crate::mp::{human_leader, local_slot, offline};
use crate::mp_filters::FiltersWindow;
use crate::mp_joining::ConnectionWindow;
use crate::mp_lobby::NetLobbyWindow as Lobby;
use crate::mp_setup_screen::{NetSetupComboBox, NetSetupWindow};
use crate::mp_waiting::LinkLossWindow;
use crate::picker::{ComboBox, ComboBoxRef};
use crate::source_literals::MP_SETUP_RULES;
use crate::state::UiCx;

#[derive(Default, Debug, Clone, Copy, PartialEq, Eq)]
pub(super) enum Tab {
	#[default]
	Players,
	Settings,
	Rules,
	Messages,
}

#[derive(Default)]
pub(crate) struct Multiplayer {
	pub slots: [[String; 2]; 8],
	pub settings: [String; 11],
	pub waiting: String,
	tab: Tab,
}

impl Multiplayer {
	pub fn clear_labels(&mut self) {
		for s in self.slots.iter_mut().flatten().chain(&mut self.settings) {
			s.clear();
		}
	}
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(super) enum Command {
	Tab(Tab),
	Rule(i32),
	Session(i32),
}

pub fn handle(cx: &mut UiCx<'_>, cmd: Command) {
	let id = cx.ui.net_setup_window.id;
	let phone = cx.ui.phone.as_mut().unwrap();
	match cmd {
		Command::Tab(tab) => {
			phone.multiplayer.tab = tab;
			phone.offset = 0;
		}
		Command::Rule(k) => NetSetupWindow::toggle_rule(cx, id, k),
		Command::Session(index) => Lobby::select_game(cx, cx.ui.net_lobby.id, index),
	}
}

// Rebuild the list at the moment it opens. Other players may have
// claimed civilizations since the screen was last drawn.
pub fn prepare(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
	let id = cx.ui.net_setup_window.id;
	if !cx
		.ui
		.phone
		.as_ref()
		.is_some_and(|p| p.focus.is_some_and(|f| f.id == id))
	{
		return;
	}
	let w = cx.ui.windows.part::<NetSetupWindow>(id);
	if let Some(row) = w.civs.iter().position(|c| c.picker == picker) {
		let selected = cx.ui.windows.pickers[picker].picker.selected_id;
		NetSetupComboBox::fill_civilizations(cx, picker, row as i32 + 1);
		ComboBox::set_selected_id(cx, picker, selected);
	}
}

fn cmd(command: Command) -> Action {
	Action::Multiplayer(command)
}
fn click(r: UiRect) -> Action {
	Action::Click((r.left + r.right) / 2, (r.top + r.bottom) / 2)
}
fn field(cx: &UiCx<'_>, page: &mut Layout, r: Rect, picker: ComboBoxRef, caption: &str) {
	if dialog::open(cx, cx.ui.windows.pickers[picker].picker.top_bar.id) {
		page.picker(cx, r, picker);
	} else if !caption.is_empty() {
		page.center(inset(r, 5, 0), caption, 16, INK);
	}
}

pub fn draw(cx: &UiCx<'_>, f: Focus, phone: &mut Phone, page: &mut Layout) -> bool {
	match f.class {
		ClassId::NetLobbyWindow => {
			lobby(cx, phone, page);
			return true;
		}
		ClassId::FiltersWindow => {
			filters(cx, phone, page);
			return true;
		}
		ClassId::GameSpyWindow | ClassId::ConnectionWindow | ClassId::LinkLossWindow => {
			waiting(cx, f, phone, page);
			return true;
		}
		ClassId::NetSetupWindow => (),
		_ => return false,
	}
	let w = cx.ui.windows.part::<NetSetupWindow>(f.id);
	let tab = phone.multiplayer.tab;
	let local = local_slot(cx);
	let host = is_multiplayer_host(cx.gs);
	let ready = cx.ui.net.record(local as u32).ready != 0;
	let edit = host && !ready;
	let online = !offline(cx);
	// Until our own record comes back the other rows arrive one by
	// one. A save supplies its own complete roster in the meantime.
	let joined = !online || host || w.has_joined(local);
	let awaiting_roster = !joined && w.from_save == 0;
	let safe = page.device.safe;
	setup::ground(page, None);
	if joined {
		let close = Action::Dialog(Choice::Control(w.close_button.id));
		page.confirm(Rect::sized(safe.right - 48, safe.top, 48, 46), false, close);
	}
	let title = Rect::sized(safe.left, safe.top, (safe.width() - 48) / 2, 46);
	page.center(title, name(cx, 0x3c8), 20, INK);
	let session = Rect::sized(title.right, safe.top, title.width(), 46);
	let address = text(cx.ui.net.mp_setup.session_address.view());
	if host {
		page.button(
			session,
			&address,
			click(w.hit_boxes[NetSetupWindow::SESSION_NAME_BOX]),
		);
	} else {
		page.center(session, address, 16, UMBER);
	}
	let frame = Rect::sized(
		safe.left + 3,
		safe.top + 47,
		safe.width() - 6,
		safe.height() - 99,
	);
	page.paper(frame);
	let mut body = inset(frame, 6, 5);
	let tabs = [
		(Tab::Players, 0x1c4),
		(Tab::Settings, 0x1fc),
		(Tab::Rules, 0x160),
		(Tab::Messages, 0x15c),
	];
	let width = body.width() / tabs.len() as i32;
	for (i, (entry, idx)) in tabs.into_iter().enumerate() {
		page.tab(
			Rect::sized(body.left + i as i32 * width, body.top, width, 46),
			&name(cx, idx),
			tab == entry,
			cmd(Command::Tab(entry)),
		);
	}
	body.top += 48;
	if awaiting_roster && tab != Tab::Messages {
		page.center(
			body,
			name(cx, civ3_game::labels::CONNECTING_TO_GAME),
			17,
			INK,
		);
		return true;
	}
	let mut buttons = Vec::new();
	if !awaiting_roster && w.from_save == 0 {
		let rename = if ready {
			Action::None
		} else {
			click(w.hit_boxes[NetSetupWindow::LEADER_NAME_BOX])
		};
		buttons.push((name(cx, 0x7f0), rename));
	}
	if !awaiting_roster && dialog::open(cx, w.limits_button.id) {
		buttons.push((
			name(cx, 0x8c),
			Action::Dialog(Choice::Control(w.limits_button.id)),
		));
	}
	if online && !awaiting_roster {
		buttons.push((
			name(cx, if ready { 0x488 } else { 0x484 }),
			click(w.own_row),
		));
	}
	if host {
		let launch = if w.counting_down != 0 {
			let seconds = (crate::net::session_poll::COUNTDOWN_MS as i32 / 1000
				- w.countdown_seconds.max(0))
			.max(0);
			(
				if seconds == 1 {
					"Game starts in 1 second".into()
				} else {
					format!("Game starts in {seconds} seconds")
				},
				Action::None,
			)
		} else {
			(
				name(cx, 0x48c),
				click(w.hit_boxes[NetSetupWindow::LAUNCH_BOX]),
			)
		};
		buttons.push(launch);
	}
	let width = safe.width() / buttons.len().max(1) as i32;
	for (i, (title, action)) in buttons.into_iter().enumerate() {
		page.button(
			Rect::sized(safe.left + i as i32 * width, frame.bottom + 2, width, 48),
			&title,
			action,
		);
	}
	let clip = page.clip;
	match tab {
		Tab::Players => {
			let numbered = human_leader(cx) || (online && w.from_save != 0);
			let cols = if !online && body.width() >= 676 { 2 } else { 1 };
			let h = if cols == 2 {
				(body.height() / 4).max(44)
			} else {
				body.height() / (body.height() / 44)
			};
			let (b, offset) = page.list(body, phone.offset, 8 / cols * h);
			page.clip = b;
			for i in 0..8 {
				let k = i as i32;
				let slot = k + 1;
				let row = Rect::sized(
					b.left + k % cols * (b.width() / cols),
					b.top + k / cols * h - offset,
					b.width() / cols,
					h,
				);
				if row.intersect(b).empty() {
					continue;
				}
				let player = cx.ui.net.record(slot as u32);
				let own = local == slot;
				if own {
					page.fill(inset(row, 1, 1), 0x3791b6ab);
				}
				let n = Rect::sized(row.left, row.top, 45, h);
				if numbered && player.player > 0 {
					let action = if !ready
						&& (own || host && matches!(player.kind, mp_player::PERSON | mp_player::AI))
					{
						click(w.number_spots[i])
					} else {
						Action::None
					};
					page.button(n, &player.player.to_string(), action);
				} else {
					page.center(n, slot.to_string(), 17, UMBER);
				}
				let end = row.right - if online { 103 } else { 0 };
				let mid = (end + n.right) / 2;
				let fixed = &phone.multiplayer.slots[i];
				let who = Rect::sized(n.right, row.top, mid - n.right, h);
				// Changing a hotseat name recreates every slot picker, even
				// the one hidden underneath the local player's name.
				let remote = player.kind == mp_player::REMOTE && w.from_save == 0;
				if remote {
					let caption = if w.has_joined(slot) {
						text(player.name.view())
					} else {
						name(cx, 0x14)
					};
					page.center(inset(who, 4, 0), caption, 16, INK);
				} else {
					field(cx, page, who, w.players[i].picker, &fixed[0]);
				}
				let civ = Rect::sized(mid, row.top, end - mid, h);
				// A civilization number from the previous scenario can
				// identify a different nation under the new rules.
				let receiving = remote
					&& !own
					&& (!w.has_joined(slot)
						|| w.sends_scenario != 0 && w.ready[slot as usize] == 0);
				if receiving
					|| edit
						&& matches!(player.kind, mp_player::OPEN | mp_player::CLOSED)
						&& w.from_save == 0
				{
					page.center(civ, "–", 16, UMBER);
				} else {
					field(cx, page, civ, w.civs[i].picker, &fixed[1]);
				}
				if online && player.kind == mp_player::REMOTE {
					let mark = if player.ready != 0 { 2 } else { 0 };
					page.sprite(
						cx,
						Rect::sized(end + 4, row.top + (h - 32) / 2, 32, 32),
						w.ready_mark_sprites[mark].0,
					);
					if own {
						page.hit(Rect::sized(end, row.top, 44, h), click(w.own_row));
					} else if host && dialog::open(cx, w.ready_buttons[i].id) {
						page.button(
							Rect::sized(end + 44, row.top, 59, h),
							&name(cx, 0x58),
							Action::Dialog(Choice::Control(w.ready_buttons[i].id)),
						);
					}
				}
			}
		}
		Tab::Settings => {
			let cols = if body.width() >= 616 { 2 } else { 1 };
			let h = body.height() / (body.height() / 44);
			let (b, offset) = page.list(body, phone.offset, ((11 + cols - 1) / cols) * h);
			page.clip = b;
			for k in 0..11 {
				let row = Rect::sized(
					b.left + k % cols * (b.width() / cols),
					b.top + k / cols * h - offset,
					b.width() / cols,
					h,
				);
				if row.intersect(b).empty() {
					continue;
				}
				let x = row.left + row.width() * 43 / 100;
				page.label(
					Rect::sized(row.left + 7, row.top, x - row.left - 9, h),
					name(cx, 0x200 + k as u32 * 4),
					15,
					true,
					UMBER,
					Align::Left,
				);
				field(
					cx,
					page,
					Rect::sized(x, row.top, row.right - x, h),
					w.settings[k as usize].picker,
					&phone.multiplayer.settings[k as usize],
				);
			}
		}
		Tab::Rules => {
			let (b, offset, h) = page.rows(body, phone.offset, 9, 44);
			page.clip = b;
			for (i, &rule) in MP_SETUP_RULES.iter().enumerate() {
				let k = i as i32;
				let row = Rect::sized(
					b.left + k / 9 * (b.width() / 2),
					b.top + k % 9 * h - offset,
					b.width() / 2,
					h,
				);
				let allowed = NetSetupWindow::allows_rule(cx, k);
				let action = if edit && allowed {
					cmd(Command::Rule(k))
				} else {
					Action::None
				};
				let label = name(cx, 0x89c + i as u32 * 4);
				page.rule(
					cx,
					row,
					&label,
					cx.ui.net.mp_setup.rules & rule as u32 != 0,
					action,
					if allowed {
						setup::RuleControl::Checkbox
					} else {
						setup::RuleControl::Locked
					},
				);
			}
		}
		Tab::Messages => {
			if local > 0 && dialog::open(cx, w.chat_field.id) {
				body.bottom -= 48;
				page.field(
					cx,
					Rect::sized(body.left, body.bottom, body.width() - 100, 48),
					w.chat_field.id,
				);
				page.button(
					Rect::sized(body.right - 100, body.bottom, 100, 48),
					&name(cx, civ3_game::labels::SEND),
					Action::Key(key::ENTER),
				);
			}
			let count = w.messages_scroll;
			let messages = (0..count).map(|k| {
				text(w.messages[(w.last_message - count + k).rem_euclid(256) as usize].view())
			});
			chat(phone, page, body, messages);
		}
	}
	page.clip = clip;
	true
}

pub(super) fn chat(
	phone: &mut Phone,
	page: &mut Layout,
	area: Rect,
	messages: impl Iterator<Item = String>,
) {
	let mut lines = Vec::new();
	for message in messages {
		lines.extend(phone.assets.wrap(&message, area.width() - 57, 16, false));
	}
	let h = lines.len() as i32 * 23;
	// Keep following the last line until the reader scrolls back.
	if phone
		.layout
		.as_ref()
		.is_none_or(|old| !old.chat || phone.offset >= old.max_offset)
	{
		phone.offset = (h - area.height()).max(0);
	}
	page.chat = true;
	let (b, offset) = page.list(area, phone.offset, h);
	page.clip = b;
	for (i, line) in lines.into_iter().enumerate() {
		let row = Rect::sized(
			b.left + 6,
			b.bottom - h + i as i32 * 23 + page.max_offset - offset,
			b.width() - 12,
			23,
		);
		page.label(row, line, 16, false, INK, Align::Left);
	}
	if h == 0 {
		page.center(b, "No recent messages", 16, UMBER);
	}
}
fn waiting(cx: &UiCx<'_>, f: Focus, phone: &mut Phone, page: &mut Layout) {
	use civ3_game::labels;
	let (title, time, button, caption) = match f.class {
		ClassId::GameSpyWindow => {
			let w = cx.ui.windows.part::<GameSpyWindow>(f.id);
			(
				name(cx, labels::CONNECTING_TO_GAMESPY),
				GameSpyWindow::TIMEOUT - w.seconds,
				w.cancel_button.id,
				labels::CANCEL,
			)
		}
		ClassId::ConnectionWindow => {
			let w = cx.ui.windows.part::<ConnectionWindow>(f.id);
			(
				name(cx, labels::CONNECTING_TO_GAME),
				ConnectionWindow::TIMEOUT - w.seconds,
				w.cancel_button.id,
				labels::CANCEL,
			)
		}
		_ => {
			let w = cx.ui.windows.part::<LinkLossWindow>(f.id);
			(
				phone.multiplayer.waiting.clone(),
				LinkLossWindow::TIMEOUT - w.seconds,
				w.drop_button.id,
				labels::DROP_PLAYER,
			)
		}
	};
	dialog::backdrop(cx, phone, page);
	let enabled = dialog::open(cx, button);
	let lines = phone.assets.wrap(&title, 402, 17, true);
	let text_h = lines.len() as i32 * 24;
	let body = page.window(
		"",
		440,
		text_h + 70 + if enabled { 49 } else { 0 },
		Action::None,
	);
	for (i, line) in lines.into_iter().enumerate() {
		page.center(
			Rect::sized(body.left, body.top + i as i32 * 24, body.width(), 24),
			line,
			17,
			INK,
		);
	}
	page.center(
		Rect::sized(body.left, body.top + text_h, body.width(), 44),
		format!("{} {}", time.max(0), name(cx, labels::SECONDS)),
		17,
		UMBER,
	);
	if enabled {
		page.button(
			Rect::sized(body.left + 42, body.bottom - 48, body.width() - 84, 48),
			&name(cx, caption),
			Action::Dialog(Choice::Control(button)),
		);
	}
}

fn filters(cx: &UiCx<'_>, phone: &Phone, page: &mut Layout) {
	let f = cx.ui.windows.part::<FiltersWindow>(cx.ui.filters_window.id);
	setup::ground(page, None);
	let safe = page.device.safe;
	page.center(
		Rect::sized(safe.left + 49, safe.top, safe.width() - 98, 46),
		name(cx, 0xd8),
		19,
		INK,
	);
	page.confirm(
		Rect::sized(safe.left, safe.top, 48, 46),
		true,
		Action::Dialog(Choice::Control(f.ok_button.id)),
	);
	page.confirm(
		Rect::sized(safe.right - 48, safe.top, 48, 46),
		false,
		Action::Dialog(Choice::Control(f.cancel_button.id)),
	);
	let frame = Rect::sized(
		safe.left + 3,
		safe.top + 47,
		safe.width() - 6,
		safe.height() - 52,
	);
	page.paper(frame);
	let mut body = inset(frame, 8, 6);
	let mid = (body.left + body.right) / 2;
	page.center(
		Rect::sized(body.left, body.top, mid - body.left, 46),
		name(cx, 0xdc),
		15,
		UMBER,
	);
	page.picker(
		cx,
		Rect::sized(mid, body.top, body.right - mid, 46),
		f.ping_picker.picker,
	);
	body.top += 48;
	page.divider(body);
	let cols = if body.width() >= 648 { 3 } else { 2 };
	let h = body.height() / (body.height() / 44);
	let (b, offset) = page.list(body, phone.offset, ((14 + cols - 1) / cols) * h);
	page.clip = b;
	for (i, (k, spot, checked)) in crate::mp::mp_filters::choices(f).enumerate() {
		let col = i as i32 % cols;
		let row = Rect::sized(
			b.left + col * (b.width() / cols),
			b.top + i as i32 / cols * h - offset,
			b.width() / cols,
			h,
		);
		page.check(cx, row, &name(cx, k), checked, click(spot));
	}
	page.clip = page.device.bounds();
}

fn lobby(cx: &UiCx<'_>, phone: &mut Phone, page: &mut Layout) {
	let w = cx.ui.windows.part::<Lobby>(cx.ui.net_lobby.id);
	let spot = |k: i32| click(w.spots[k as usize]);
	setup::ground(page, None);
	let safe = page.device.safe;
	let width = (safe.width() - 48) / 2;
	let top = |i| Rect::sized(safe.left + i * width, safe.top, width, 46);
	// The lobby's room messages required GameSpy. LAN chat becomes
	// available after joining a game.
	page.center(
		top(0),
		name(cx, if w.location == 0 { 0x114 } else { 0x144 }),
		20,
		INK,
	);
	page.button(
		top(1),
		&format!("Nickname  ·  {}", text(w.nick.view())),
		spot(Lobby::NICK_SPOT),
	);
	page.confirm(
		Rect::sized(safe.right - 48, safe.top, 48, 46),
		false,
		Action::Dialog(Choice::Control(w.exit_button.id)),
	);
	let frame = Rect::sized(
		safe.left + 3,
		safe.top + 48,
		safe.width() - 6,
		safe.height() - 99,
	);
	page.paper(frame);
	let mut body = inset(frame, 6, 6);
	let filters = w.player_filters != 0
		|| w.type_filters != 0
		|| w.rules_filters != 0
		|| w.state_filters != 0
		|| w.ping_filter < 2;
	let width = safe.width() / 5;
	let foot = |i| Rect::sized(safe.left + i * width, frame.bottom + 2, width, 47);
	page.button(foot(0), &name(cx, 0x134), spot(Lobby::HOST));
	page.button(
		foot(1),
		&name(cx, 0x138),
		if w.selected >= 0 {
			spot(Lobby::JOIN)
		} else {
			Action::None
		},
	);
	page.button(
		foot(2),
		&name(cx, if w.refreshing != 0 { 0xd4 } else { 0x13c }),
		spot(Lobby::REFRESH),
	);
	page.tab(foot(3), &name(cx, 0x148), filters, spot(Lobby::FILTERS));
	page.button(
		foot(4),
		&name(cx, civ3_game::labels::DIRECT_IP),
		Action::Dialog(Choice::Control(w.direct_ip_button.id)),
	);
	if w.location == 1 {
		page.check(
			cx,
			Rect::sized(body.left, body.top, body.width(), 46),
			&name(cx, 0x9c),
			w.password != 0,
			spot(Lobby::PASSWORD_SPOT),
		);
		body.top += 46;
	}
	let heading = body.top;
	body.top += 47;
	let h = body.height() / (body.height() / 46).max(1);
	let (b, offset) = page.list(body, phone.offset, w.games_count * h);
	let column = |k: usize, y, h| {
		// In the local lobby "Simultaneous Moves" needs a whole line
		// for its first word, even when the list also has a scrollbar.
		let stops = if b.width() < 535 {
			[0, 21, 44, 64, 77, 91, 100]
		} else {
			[0, 26, 45, 63, 76, 90, 100]
		};
		let x = |i: usize| b.left + stops[i] * b.width() / 100;
		Rect::sized(x(k), y, x(k + 1) - x(k), h)
	};
	for (i, &label) in crate::mp::mp_lobby_draw::HEADINGS.iter().enumerate() {
		let area = column(i, heading, 46);
		let sorted = w.sort_column == i as i32;
		page.tab(
			area,
			&name(cx, label),
			sorted,
			spot(Lobby::SORT_NAME + i as i32),
		);
		if sorted {
			let icon = if w.ascending != 0 {
				w.arrow_ascending
			} else {
				w.arrow_descending
			};
			page.sprite(
				cx,
				Rect::sized((area.left + area.right) / 2 - 11, area.bottom - 12, 22, 9),
				icon.0,
			);
		}
	}
	page.clip = b;
	if w.games_count == 0 {
		page.center(
			b,
			if w.refreshing != 0 {
				"Searching for games…"
			} else if filters {
				"No games match the filters."
			} else {
				"No local games found."
			},
			17,
			UMBER,
		);
	}
	let mut row = 0;
	for k in 0..Lobby::GAMES_MAX as usize {
		if row == w.games_count {
			break;
		}
		let g = &w.games[k];
		if g.name.is_empty() {
			continue;
		}
		let area = Rect::sized(b.left, b.top + row * h - offset, b.width(), h);
		row += 1;
		if area.intersect(b).empty() {
			continue;
		}
		let pressed = page.hit(area, cmd(Command::Session(k as i32)));
		if pressed || w.selected == k as i32 {
			page.fill(
				inset(area, 1, 1),
				if pressed { 0x8befb637 } else { 0x5b62a0b1 },
			);
		}
		page.divider(area);
		let fields = [
			text(g.name.view()),
			name(cx, 0x1e8 + 4 * g.turns.clamp(0, 5) as u32),
			name(
				cx,
				if g.rules == 0 {
					0x194
				} else {
					0x198 + 4 * g.rules.clamp(0, 10) as u32
				},
			),
			name(cx, 0x14c + 4 * g.state.clamp(0, 4) as u32),
			format!("{}/{}", g.players, g.most_players),
			g.ping.to_string(),
		];
		for (i, s) in fields.into_iter().enumerate() {
			page.center(inset(column(i, area.top, h), 3, 0), s, 15, INK);
		}
	}
	page.clip = page.device.bounds();
}
