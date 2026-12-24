//! Network turns keep running underneath the players panel. Its clock,
//! scores, and active-player markers follow the game's original draw.
use super::paint::{Align, Caption, INK, MESSAGE_SHADE, UMBER, WHITE};
use super::pieces::inset;
use super::{Action, Layout, Panel, Phone};
use crate::labels::text;
use crate::main_screen::GameInterface;
use crate::net::{mp_keys, mp_setup};
use crate::state::UiCx;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_window::{Rect, phone::View};

#[derive(Default)]
pub(crate) struct Row {
	pub name: String,
	pub civ: String,
	pub colour: u16,
	pub moving: bool,
	pub score: i32,
}

#[derive(Default)]
pub(crate) struct Players {
	pub rows: [Row; 9],
	pub clock: String,
	pub progress: i32,
	pub awaiting_upkeep: bool,
	messages_on_right: Option<bool>,
	preview_order: Vec<Caption>,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) enum Command {
	Chat,
	Mark(usize),
	Pause,
	Event,
}

pub fn handle(cx: &mut UiCx<'_>, cmd: Command) {
	let id = cx.ui.game_interface();
	if let Command::Mark(row) = cmd {
		let b = cx.ui.windows.part::<GameInterface>(id).players_marks[row];
		GameInterface::click_players_panel(cx, id, (b[0] + b[2]) / 2, (b[1] + b[3]) / 2);
		return;
	}
	let phone = cx.ui.phone.as_mut().unwrap();
	phone.panel = Panel::Closed;
	phone.offset = 0;
	match cmd {
		Command::Event => GameInterface::goto_next_event(cx, id),
		Command::Chat => mp_keys::chat(cx),
		Command::Pause => mp_keys::key_down(cx, 0, 0x13),
		Command::Mark(_) => unreachable!(),
	}
}

impl Players {
	fn turn_ended(&self, cx: &UiCx<'_>, player: usize) -> bool {
		self.awaiting_upkeep || cx.gs.mp_peer.turn_done[player] != 0
	}

	pub fn can_end(&self, cx: &UiCx<'_>, local: bool) -> bool {
		if !is_multiplayer(cx.gs) {
			return local;
		}
		let mp = &cx.gs.mp_peer;
		if mp.waiting != 0 || mp.paused != 0 {
			return false;
		}
		match civ3_game::interface::Network::game_type(cx.ui) {
			mp_setup::TURN_BASED => mp.turn_player == cx.ui.screen_player() && mp.turn_begun != 0,
			mp_setup::SIMULTANEOUS_MOVES => !self.turn_ended(cx, cx.ui.screen_player() as usize),
			_ => false,
		}
	}
}

fn cmd(c: Command) -> Action {
	Action::Players(c)
}

fn current<'a>(cx: &'a UiCx<'_>) -> impl Iterator<Item = usize> + 'a {
	(1..=8)
		.filter(|&k| cx.gs.game.active_players & (1u32 << (cx.gs.players[k].id as u32 & 31)) != 0)
}

// The game's chat renderer skips the next write slot when it clears
// expired lines. Once the log wraps, that slot still contains text.
fn recent(g: &GameInterface) -> impl DoubleEndedIterator<Item = (i32, &[u8])> {
	let now = civ3_core::timer::tick_count();
	let n = g.message_time.len();
	(0..n).filter_map(move |i| {
		let k = (g.next_message as usize + i) % n;
		(g.message_from[k] != -1
			&& !g.messages[k].is_empty()
			&& !GameInterface::log_line_expired(
				g.message_from[k],
				now.wrapping_sub(g.message_time[k]),
			))
		.then(|| (g.message_from[k], g.messages[k].view()))
	})
}

pub(super) fn messages<'a>(
	players: &'a Players,
	g: &'a GameInterface,
	participants: Option<[i32; 2]>,
) -> impl DoubleEndedIterator<Item = Caption> + 'a {
	recent(g).filter_map(move |(from, line)| {
		if participants.is_some_and(|pair| !pair.contains(&from)) {
			return None;
		}
		// The message log uses the same three fonts for reports and sent chat.
		// The edit box still shows the player's text literally.
		let mut message = Caption::default();
		if let Some(p) = players.rows.get(from as usize)
			&& !p.name.is_empty()
		{
			message.push_script(&p.name);
			message.push_plain(": ");
		}
		message.push_script(&text(line));
		Some(message)
	})
}

pub(super) fn has_report(g: &GameInterface, text: &[u8]) -> bool {
	recent(g).any(|(from, msg)| from == GameInterface::SYSTEM_MESSAGE && msg == text)
}

pub(super) fn preview(players: &mut Players, g: &GameInterface) -> Vec<(usize, Caption)> {
	// Several reports can arrive in one network step. Keep repeated
	// results on the same line, with the full sequence in Messages.
	let mut rows = Vec::<(Caption, usize)>::new();
	for message in messages(players, g, None).rev() {
		let count = if let Some(i) = rows.iter().position(|(text, _)| *text == message) {
			rows.remove(i).1 + 1
		} else if rows.len() == 3 {
			break;
		} else {
			1
		};
		rows.insert(0, (message, count));
	}
	// Only arriving lines can move an existing one. Otherwise two
	// alternating reports can swap places on every expiry.
	let order = &mut players.preview_order;
	if rows.is_empty() || rows.iter().any(|(line, _)| !order.contains(line)) {
		order.retain(|old| rows.iter().any(|(line, _)| line == old));
		for (line, _) in &rows {
			if !order.contains(line) {
				order.push(line.clone());
			}
		}
	}
	order
		.iter()
		.enumerate()
		.filter_map(|(i, line)| {
			let (_, n) = rows.iter().find(|(text, _)| text == line)?;
			let mut label = line.clone();
			if *n > 1 {
				label.push_plain(&format!("  ×{n}"));
			}
			Some((i, label))
		})
		.collect()
}

pub fn status(cx: &UiCx<'_>, phone: &Phone, page: &mut Layout) {
	let online = is_multiplayer(cx.gs);
	if !online && cx.gs.game.is_offline_mp == 0 {
		return;
	}
	let safe = page.device.safe;
	let width = super::map::empire_width(cx, safe);
	let area = Rect::sized(
		safe.left + 148,
		safe.top + 1,
		(safe.width() - width - 150).min(187),
		54,
	);
	let players = &phone.players;
	let clock = if online { &*players.clock } else { "" };
	let status = if online && !players.can_end(cx, true) {
		"Waiting".to_owned()
	} else {
		super::label(cx, 0x3cc)
	};
	let time = if clock.starts_with(':') {
		format!("0{clock}")
	} else {
		clock.to_owned()
	};
	let label = if clock.is_empty() {
		status
	} else if area.width() < 142 || cx.gs.mp_peer.paused != 0 {
		time
	} else {
		format!("{status}   {time}")
	};
	page.scroll(area);
	if page.hit(area, Action::Panel(Panel::Players)) {
		page.fill(inset(area, 17, 9), 0x66cc9033);
	}
	page.center(inset(area, 18, 8), label, 15, INK);
	if online {
		let w = area.width() - 41;
		let bar = Rect::sized(area.left + 20, area.bottom - 13, w, 3);
		page.fill(bar, 0xff71522b);
		page.fill(
			Rect::sized(bar.left, bar.top, w * players.progress / 48, 3),
			0xff308897,
		);
	}
}

pub fn message_strip(
	cx: &UiCx<'_>,
	phone: &mut Phone,
	page: &mut Layout,
	g: &GameInterface,
	view: View,
) -> Option<Rect> {
	if phone.panel != Panel::Closed {
		return None;
	}
	let online = is_multiplayer(cx.gs);
	let lines = if online {
		preview(&mut phone.players, g)
	} else {
		// Offline, reports already appear over their tiles. Only save
		// confirmations need the strip, and there's no chat panel to open.
		match recent(g).rfind(|&(from, _)| from == GameInterface::SAVE_CONFIRMATION) {
			Some((_, line)) => vec![(0, text(line).into())],
			None => Vec::new(),
		}
	};
	let safe = page.device.safe;
	let Some(longest) = lines
		.iter()
		.map(|(_, line)| line.measure(&mut phone.assets, 16, false))
		.max()
	else {
		phone.players.messages_on_right = None;
		return None;
	};
	let width = (longest + 24).clamp(44, (safe.width() * 2 / 3).min(410));
	let first = lines[0].0;
	let height = 18 * (lines.last().unwrap().0 - first + 1) as i32 + 18;
	let top = safe.top + 57 + 18 * first as i32;
	// Choose a corner for the first line. Moving the map or
	// adding a line must not move the button under a finger.
	let right = *phone.players.messages_on_right.get_or_insert_with(|| {
		let covered = |left| {
			let (x0, y0) = view.point(left, top);
			let (x1, y1) = view.point(left + width, top + height.max(44));
			phone
				.city_labels
				.iter()
				.filter(|b| (x0..x1).contains(&b.x) && b.y < y1 && b.bounds.top >= y0)
				.count()
		};
		covered(safe.right - width) < covered(safe.left)
	});
	let left = if right { safe.right - width } else { safe.left };
	let area = Rect::sized(left, top, width, height.max(44));
	let pressed = online && page.hit(area, Action::Panel(Panel::Messages));
	// Keep the tap target larger than the shading around the text.
	page.fill(
		inset(Rect::sized(left, top, width, height), 8, 8),
		if pressed { 0x90000000 } else { MESSAGE_SHADE },
	);
	let align = if right { Align::Right } else { Align::Left };
	for (i, line) in lines {
		let row = Rect::sized(left + 12, top + 9 + (i - first) as i32 * 18, width - 24, 18);
		page.label(row, line, 16, false, WHITE, align);
	}
	Some(area)
}

pub fn draw(cx: &UiCx<'_>, phone: &mut Phone, page: &mut Layout, g: &GameInterface) {
	let online = is_multiplayer(cx.gs);
	let count = current(cx).count() as i32;
	let log = phone.panel == Panel::Messages;
	let h = if log {
		412
	} else {
		count * 49 + if online { 166 } else { 70 }
	};
	let players = super::label(cx, 0x3cc);
	let mut body = page.dialog(if online { "Multiplayer" } else { &players }, 590, h);
	if online {
		let half = body.width() / 2;
		page.tab(
			Rect::sized(body.left, body.top, half, 46),
			&players,
			!log,
			Action::Panel(Panel::Players),
		);
		page.tab(
			Rect::sized(body.left + half, body.top, half, 46),
			"Messages",
			log,
			Action::Panel(Panel::Messages),
		);
		body.top += 49;
		body.bottom -= 50;
		page.button(
			Rect::sized(body.left, body.bottom + 2, half, 48),
			if cx.gs.mp_peer.paused != 0 {
				"Resume"
			} else {
				"Pause"
			},
			cmd(Command::Pause),
		);
		page.button(
			Rect::sized(body.left + half, body.bottom + 2, half, 48),
			"Send Message",
			cmd(Command::Chat),
		);
	}
	let clip = page.clip;
	if log {
		let recent: Vec<_> = messages(&phone.players, g, None).collect();
		super::multiplayer::chat(phone, page, body, recent.into_iter());
	} else {
		let (area, offset, h) = page.rows(body, phone.offset, count, 46);
		page.clip = area;
		let score = super::label(cx, civ3_game::labels::SCORE);
		let computer = super::label(cx, 0x1e4);
		for (index, k) in current(cx).enumerate() {
			let p = &phone.players.rows[k];
			let row = Rect::sized(
				area.left,
				area.top + index as i32 * h - offset,
				area.width(),
				h,
			);
			let local = k as i32 == cx.ui.screen_player();
			if local {
				page.fill(row, 0x3e428899);
			}
			let colour = 0xff000000 | civ3_render2d::rgb555_to_rgb(p.colour);
			page.fill(Rect::sized(row.left + 4, row.top + 6, 9, h - 12), colour);
			let caption = format!("{} ({})", p.name, p.civ);
			let human = cx.gs.game.human_players & (1u32 << (cx.gs.players[k].id as u32 & 31)) != 0;
			let done = online
				&& human
				&& civ3_game::interface::Network::game_type(cx.ui) == mp_setup::SIMULTANEOUS_MOVES
				&& phone.players.turn_ended(cx, k);
			// A hotseat save can carry simultaneous readiness flags.
			// Only the player who has the device can move.
			let playing = if online {
				p.moving && (!human || cx.gs.mp_peer.waiting == 0)
			} else {
				local
			};
			let status = if online && cx.gs.mp_peer.dropped[k] != 0 {
				"Left the game"
			} else if done {
				"Turn ended"
			} else if playing {
				"Playing"
			} else if !human {
				&computer
			} else {
				"Waiting"
			};
			let right = row.right - if online { 96 } else { 0 };
			page.label(
				Rect::sized(row.left + 21, row.top, right - row.left - 177, h),
				caption,
				16,
				true,
				INK,
				Align::Left,
			);
			page.center(
				Rect::sized(right - 154, row.top, 62, h),
				format!("{score} {}", p.score),
				15,
				INK,
			);
			page.center(Rect::sized(right - 92, row.top, 92, h), status, 14, UMBER);
			if online && human {
				page.check(
					cx,
					Rect::sized(right, row.top, 96, h),
					"Chat",
					cx.gs.mp_peer.player_marks[index + 1] != 0,
					cmd(Command::Mark(index)),
				);
			}
			page.divider(row);
		}
	}
	page.clip = clip;
}
