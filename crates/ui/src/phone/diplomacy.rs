//! Use the game's actual lines and available trades. The leader's animation
//! stays live in the original portrait frame while the rest of the table
//! gets as much space as the current conversation needs.
use civ3_engine::regions::WindowId;
use civ3_game::diplomacy::diplomacy::is_annual_offer;
use civ3_game::labels as l;
use civ3_game::player::Leader;
use civ3_window::Rect;
use civ3_window::phone::View;

use crate::advisors_form::AdvisorWindow;
use crate::civilopedia::PediaItem;
use crate::diplomacy::diplomacy_form::buffer_text;
use crate::diplomacy::diplomacy_table::{duration_label, not_accepted};
use crate::diplomacy_form::DiplomacyWindow as TalkWindow;
use crate::diplomacy_text::{deals, form, has_deals, items_of, offers, with_person};
use crate::labels::text;
use crate::main::main_screen::label_at;
use crate::state::UiCx;

use super::paint::{Align, Caption, Face, INK, Paint, UMBER};
use super::pieces::{centered, inset};
use super::{Action, Layout, Phone, advisors, book, dialog, trade};

#[derive(Default)]
pub(crate) struct Talk {
	pub leader: String,
	pub message: String,
	pub replies: Vec<(i32, String)>,
	side: Option<bool>,
	category: Option<usize>,
	gold_title: String,
	advice: bool,
	chat: bool,
}

impl Talk {
	pub(super) fn gold_title(&self, popup: &crate::popup::BasePopup) -> Option<&str> {
		(popup.script_key.as_deref() == Some(crate::source_literals::STR_ASKGOLD))
			.then_some(self.gold_title.as_str())
	}

	pub fn close(&mut self) {
		self.chat = false;
		self.advice = false;
		self.side = None;
		self.category = None;
	}
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) enum Command {
	Reply(i32),
	Advice(bool),
	Chat(bool),
	Send,
	Side(Option<bool>),
	Category(Option<usize>),
	Gold(bool, i32),
	Select(bool, Option<usize>, i32),
}

fn cmd(command: Command) -> Action {
	Action::Diplomacy(command)
}

pub fn handle(cx: &mut UiCx<'_>, command: Command) {
	let id = cx.ui.diplomacy_window.id;
	let phone = cx.ui.phone.as_mut().unwrap();
	if !matches!(command, Command::Advice(_) | Command::Gold(..)) {
		phone.offset = 0;
	}
	let d = &mut phone.diplomacy;
	match command {
		Command::Advice(open) => d.advice = open,
		Command::Reply(choice) => TalkWindow::select_reply(cx, id, choice),
		Command::Chat(open) => d.chat = open,
		Command::Send => TalkWindow::send_chat(cx, id),
		Command::Side(side) => {
			d.side = side;
			d.category = None;
		}
		Command::Category(k) => d.category = k,
		Command::Gold(ours, row) => {
			let f = form(cx, id);
			if f.mode == 2
				&& f.trade_state == TalkWindow::NEW_DEAL
				&& (ours || !with_person(cx, id))
			{
				TalkWindow::edit_gold(cx, id, ours, row);
				crate::dispatch::on_redraw(cx, id);
			}
		}
		Command::Select(ours, category, row) => {
			d.close();
			TalkWindow::select_trade_row(cx, id, ours, category, row);
		}
	}
}

// The amount prompt replaces the goods picker. Compose the uncovered
// trade table for its backdrop without presenting it as a separate frame.
pub(crate) fn prepare_gold_prompt(cx: &mut UiCx<'_>, payer: i32, lump_sum: bool) {
	let Some(device) = civ3_window::display::phone_device() else {
		return;
	};
	let name = trade::nation(cx, payer);
	let title = if lump_sum {
		format!("{name}  ·  Lump sum")
	} else {
		format!("{name}  ·  Gold per turn")
	};
	cx.ui.phone.as_mut().unwrap().diplomacy.gold_title = title;
	if super::refresh(cx, device) {
		cx.ui.phone.as_mut().unwrap().release_views();
	}
}

const RED: u32 = 0xff971d0c;
const BLUE: u32 = 0xff143d81;

pub fn draw(cx: &mut UiCx<'_>, id: WindowId, phone: &mut Phone, page: &mut Layout) {
	dialog::backdrop(cx, phone, page);
	page.fill(page.device.bounds(), 0x42160d07);
	let safe = inset(page.device.safe, 4, 4);
	let height = (safe.height() * 61 / 100).min(safe.height() - 124).min(264);
	let width = height * 222 / 264;
	let col = Rect::sized(safe.left, safe.top, width, safe.height());
	let portrait = Rect::sized(col.left, col.top, width, height);
	let area = Rect::sized(
		col.right + 6,
		safe.top,
		safe.right - col.right - 6,
		safe.height(),
	);
	page.paper(area);
	let person = with_person(cx, id);
	let f = form(cx, id);
	let other = f.other;
	let me = cx.ui.screen_player();
	let active = f.mode == 2 && f.trade_state == TalkWindow::DEALS_IN_FORCE;
	let proposal = f.mode == 3 && f.outcome == 0;
	let show_table = matches!(f.mode, 2 | 3) || person;
	let can_edit = f.mode == 2 && f.trade_state == TalkWindow::NEW_DEAL;
	let can_switch = f.mode == 2 && (has_deals(cx, me, other) || has_deals(cx, other, me));
	let name = if person {
		trade::nation(cx, other)
	} else {
		phone.diplomacy.leader.clone()
	};

	// Only the portrait is live, so a blink or a change of expression
	// can't make a pressed trade item jump or reset the scroll position.
	page.paint(portrait, Paint::Cutout);
	page.views.push(View {
		source: Rect::sized(400, 48, 222, 264),
		target: portrait,
	});
	let below = Rect::sized(
		col.left,
		portrait.bottom + 4,
		col.width(),
		safe.bottom - portrait.bottom - 4,
	);
	if person {
		multiplayer(cx, id, page, below);
	} else {
		advice(cx, phone, page, below);
	}

	let mut band = Rect::sized(area.left + 9, area.top + 4, area.width() - 17, 44);
	if can_switch {
		let t = Rect::sized(band.right - 102, band.top, 102, 44);
		page.button(
			t,
			if active { "New Deal" } else { "Active Deals" },
			Action::Click(if active { 511 } else { 603 }, 735),
		);
		band.right = t.left;
	}
	let nonempty = offers(cx, id, true).count > 0 || offers(cx, id, false).count > 0;
	if can_edit && nonempty {
		let t = Rect::sized(band.right - 78, band.top, 78, 44);
		page.button(
			t,
			&super::label(cx, l::CLEAR_TABLE),
			Action::Click(424, 735),
		);
		band.right = t.left;
	}
	page.center(inset(band, 4, 0), name, 19, UMBER);
	let mut body = Rect::sized(
		area.left + 9,
		band.bottom,
		area.width() - 18,
		area.bottom - band.bottom - 6,
	);
	page.divider(Rect::sized(body.left, body.top, body.width(), 2));
	if person && civ3_game::net::multiplayer::is_multiplayer(cx.gs) {
		let g = cx.ui.windows.part(cx.ui.game_interface());
		let mut log = super::players::messages(&phone.players, g, Some([me, other]));
		if phone.diplomacy.chat {
			let recent: Vec<_> = log.collect();
			conversation(cx, id, phone, page, body, recent);
			return;
		}
		body.bottom -= 48;
		let r = Rect::sized(body.left, body.bottom, body.width(), 48);
		let action = cmd(Command::Chat(true));
		page.button(Rect::sized(r.left, r.top, 92, 48), "Chat", action);
		let area = Rect::sized(r.left + 98, r.top, r.width() - 104, 48);
		let last = log
			.next_back()
			.unwrap_or_else(|| "Send a private message".into());
		page.label(area, last, 15, false, UMBER, Align::Left);
		page.hit(area, action);
	}
	let mut rows = Vec::new();
	let duration = if show_table {
		table(cx, id, &mut rows, active)
	} else {
		None
	};
	let talk = &phone.diplomacy;
	let mut content = |w: i32| {
		let message = if person || active {
			vec![]
		} else {
			phone
				.assets
				.wrap(&dialog::clean(&talk.message), w - 14, 16, false)
		};
		let replies: Vec<_> = if active || person {
			vec![]
		} else {
			talk.replies
				.iter()
				.map(|(code, s)| {
					let lines = phone.assets.wrap(&dialog::clean(s), w - 41, 16, false);
					(*code, lines)
				})
				.collect()
		};
		let message_height = if message.is_empty() {
			4
		} else {
			message.len() as i32 * 21 + 8
		};
		let table_height = if show_table {
			50 + rows.len() as i32 * 44 + if duration.is_some() { 36 } else { 0 }
		} else {
			0
		};
		let height = message_height
			+ table_height
			+ replies.iter().map(|(_, s)| reply_height(s)).sum::<i32>();
		(height, message, replies, message_height)
	};
	let mut flow = content(body.width());
	if flow.0 > body.height() {
		flow = content(body.width() - 46);
	}
	let (height, message, replies, message_height) = flow;
	// Keep an entire reply on at least one page, including its last
	// line. The price or the object of a demand can come at the end.
	let longest = replies
		.iter()
		.map(|(_, lines)| reply_height(lines))
		.max()
		.unwrap_or(0);
	let step = (body.height() - longest.max(46)).max(22);
	let (list, off) = page.list_step(body, phone.offset, height, step);
	page.clip = list;
	let mut y = list.top - off;
	for (i, line) in message.iter().enumerate() {
		page.label(
			Rect::sized(list.left + 7, y + 4 + 21 * i as i32, list.width() - 14, 21),
			line,
			16,
			false,
			INK,
			Align::Left,
		);
	}
	y += message_height;
	if show_table {
		let half = list.width() / 2;
		for ours in [false, true] {
			let head = Rect::sized(list.left + if ours { half } else { 0 }, y, half, 46);
			if head.intersect(list) == head {
				let caption = trade_heading(cx, id, ours, active, person);
				if can_edit && (!person || ours) {
					page.button(
						head,
						&format!("+  {caption}"),
						cmd(Command::Side(Some(ours))),
					);
				} else {
					page.fill(inset(head, 2, 2), 0x38ba8e4a);
					page.center(inset(head, 4, 0), caption, 16, BLUE);
				}
			}
			for (i, row) in rows.iter().enumerate() {
				let entry = Rect::sized(head.left, y + 46 + 44 * i as i32, half, 44);
				if entry.intersect(list) != entry {
					continue;
				}
				if let Some(offer) = &row.values[ours as usize] {
					let value = &offer.name;
					let editable = can_edit && (!person || ours);
					let gold = editable && offer.gold;
					let action = if editable || active && row.remaining == 0 {
						cmd(Command::Select(ours, None, i as i32))
					} else if proposal {
						Action::Click(455, 466)
					} else {
						Action::None
					};
					let mut label = inset(entry, 7, 0);
					let mut item = entry;
					let tap = if gold {
						item.right -= 44;
						let remove = Rect::sized(item.right, entry.top, 44, 44);
						if page.hit(remove, action) {
							page.fill(inset(remove, 1, 1), 0x70d99029);
						}
						cmd(Command::Gold(ours, i as i32))
					} else {
						action
					};
					if page.hit(item, tap) {
						page.fill(inset(item, 1, 1), 0x70d99029);
					}
					if editable {
						let width = if gold { 44 } else { 29 };
						label.right = entry.right - width;
						page.center(Rect::sized(label.right, entry.top, width, 44), "–", 20, RED);
					}
					let line = if row.remaining > 0 {
						let turns = if row.remaining == 1 {
							l::TURN
						} else {
							l::TURNS
						};
						format!("{value}  ({} {})", row.remaining, super::label(cx, turns))
					} else {
						value.clone()
					};
					page.label(
						label,
						line,
						16,
						false,
						if gold {
							BLUE
						} else if row.remaining > 0 {
							UMBER
						} else {
							INK
						},
						Align::Left,
					);
				}
				page.divider(Rect::sized(
					entry.left + 3,
					entry.bottom - 2,
					entry.width() - 6,
					2,
				));
			}
		}
		y += 50 + rows.len() as i32 * 44;
		if let Some(label) = duration {
			page.center(Rect::sized(list.left, y, list.width(), 36), label, 14, RED);
			y += 36;
		}
	}
	if !replies.is_empty() {
		y += (list.height() - height).max(0);
	}
	for (code, lines) in replies {
		let row = Rect::sized(list.left, y, list.width(), reply_height(&lines));
		y = row.bottom;
		if row.intersect(list).height() < row.height().min((list.height() - step).max(44)) {
			continue;
		}
		page.divider(Rect::sized(row.left, row.top, row.width(), 2));
		let pressed = page.hit(row, cmd(Command::Reply(code)));
		if pressed {
			page.fill(inset(row, 1, 1), 0x73dd9833);
		}
		page.jewel(
			Rect::sized(row.left, row.top, 34, row.height()),
			false,
			pressed,
		);
		let color = if matches!(code, 0x4c | 0x38) {
			RED
		} else if pressed {
			BLUE
		} else {
			INK
		};
		let mut top = row.top + (row.height() - lines.len() as i32 * 21) / 2;
		for line in lines {
			page.label(
				Rect::sized(row.left + 35, top, row.width() - 40, 21),
				line,
				16,
				false,
				color,
				Align::Left,
			);
			top += 21;
		}
	}
	page.clip = page.device.bounds();
	if let Some(ours) = phone.diplomacy.side.filter(|_| can_edit) {
		choices(cx, id, phone, page, ours);
	} else if phone.diplomacy.advice {
		advisors::advice(
			cx,
			page,
			phone,
			3,
			dialog::clean(&text(cx.ui.advisor_ai.diplo_message.view())).into(),
			cmd(Command::Advice(false)),
			Action::Click(966, 186),
		);
	}
}

// The two columns always have the same owners. The words depend on
// whose proposal is on the table and whether the deal has been made.
fn trade_heading(cx: &UiCx<'_>, id: WindowId, ours: bool, active: bool, person: bool) -> String {
	let f = form(cx, id);
	let we = || super::label(cx, l::WE);
	// Reading the name for a redraw must not change the gender used
	// for pronouns in the next line of dialogue.
	let leader = || {
		let p = &cx.gs.players[f.other as usize];
		if p.custom_leader_name.is_empty() {
			text(
				civ3_game::state::scenario::civilization(cx.gs, p.race)
					.leader_name
					.view(),
			)
		} else {
			text(p.custom_leader_name.view())
		}
	};
	let (who, verb) = if active {
		if ours {
			(we(), l::GIVE)
		} else {
			(leader(), l::GIVES)
		}
	} else if f.outcome == 3 {
		let who = if ours {
			we()
		} else if person {
			trade::nation(cx, f.other)
		} else {
			super::label(cx, l::THEY)
		};
		(who, l::GAVE)
	} else if person {
		if ours {
			(we(), l::OFFER)
		} else {
			(leader(), l::OFFERS)
		}
	} else if f.their_proposal != 0 {
		(leader(), if ours { l::WANTS } else { l::OFFERS })
	} else {
		(we(), if ours { l::OFFER } else { l::WANT })
	};
	format!("{who} {}", super::label(cx, verb))
}

fn reply_height(lines: &[String]) -> i32 {
	(lines.len() as i32 * 21 + 6).max(44)
}

fn advice(cx: &UiCx<'_>, phone: &mut Phone, page: &mut Layout, r: Rect) {
	let form = cx.ui.windows.part::<AdvisorWindow>(cx.ui.advisors.id);
	page.paper(r);
	let head = centered(Rect::sized(r.left, r.top + 3, r.width(), 46), 69, 46);
	advisors::portrait(cx, form, page, 3, head);
	page.hit(head, Action::Click(907, 62));
	let advice = Rect::sized(r.left, head.bottom, r.width(), r.bottom - head.bottom);
	let msg = dialog::clean(&text(cx.ui.advisor_ai.diplo_message.view()));
	let mut size = 14;
	let width = r.width() - 16;
	let mut lines = phone.assets.wrap(&msg, width, size, false);
	let height = advice.height() - 29;
	while size > 12 && lines.len() as i32 * (size + 2) > height {
		size -= 1;
		lines = phone.assets.wrap(&msg, width, size, false);
	}
	let footer = Rect::sized(r.left + 8, advice.bottom - 29, width, 24);
	let action = if lines.len() as i32 * (size + 2) > height {
		// A full explanation of a refused trade can be longer than the
		// entire column on a small phone. Keep its opening lines readable.
		lines.truncate((height / (size + 2)) as usize);
		page.label(footer, "Read more", 14, Face::Italic, BLUE, Align::Center);
		cmd(Command::Advice(true))
	} else {
		advisors::more_label(cx, page, footer);
		Action::Click(966, 186)
	};
	if page.hit(advice, action) {
		page.fill(inset(advice, 3, 3), 0x66e8a034);
	}
	let height = (height / (lines.len() as i32).max(1)).min(size + 4);
	for (i, line) in lines.into_iter().enumerate() {
		page.label(
			Rect::sized(
				r.left + 8,
				advice.top + height * i as i32,
				r.width() - 16,
				height,
			),
			line,
			size,
			false,
			INK,
			Align::Left,
		);
	}
}

fn multiplayer(cx: &UiCx<'_>, id: WindowId, page: &mut Layout, r: Rect) {
	let other = form(cx, id).other;
	let me = cx.ui.screen_player();
	let accept = not_accepted(cx, true, me, other);
	let wait = not_accepted(cx, false, other, me);
	let proposal = offers(cx, id, true).count != 0 || offers(cx, id, false).count != 0;
	let send = cx.gs.game.is_offline_mp != 0 && proposal;
	let active = form(cx, id).trade_state == TalkWindow::DEALS_IN_FORCE;
	let status = if active {
		"Active Deals".to_owned()
	} else if !proposal {
		"Make an offer".to_owned()
	} else if !wait {
		super::label(cx, l::THEY_ACCEPTED)
	} else if !accept {
		super::label(cx, l::WE_ACCEPTED)
	} else {
		"Negotiating".to_owned()
	};
	page.paper(r);
	// At the minimum height there are exactly two lines above the
	// buttons. Both acceptance messages need the full text width.
	page.center(
		Rect::sized(r.left + 3, r.top + 1, r.width() - 6, r.height() - 88),
		status,
		14,
		INK,
	);
	let action = if active || (!proposal && accept) {
		Action::None
	} else {
		Action::Click(570, 664)
	};
	page.button(
		Rect::sized(r.left + 3, r.bottom - 88, r.width() - 6, 44),
		&super::label(cx, if accept { l::ACCEPT } else { l::DO_NOT_ACCEPT }),
		action,
	);
	page.button(
		Rect::sized(r.left + 3, r.bottom - 44, r.width() - 6, 44),
		&super::label(cx, if send { l::SEND } else { l::EXIT_TALK }),
		Action::Click(655, 664),
	);
}

fn conversation(
	cx: &UiCx<'_>,
	id: WindowId,
	phone: &mut Phone,
	page: &mut Layout,
	mut body: Rect,
	recent: Vec<Caption>,
) {
	let f = form(cx, id);
	let w = body.width() / 4;
	page.button(
		Rect::sized(body.left, body.top, w, 46),
		"Trade Table",
		cmd(Command::Chat(false)),
	);
	let radio = &cx.es.sprites[cx.ui.round_button_sprites[6]];
	let h = radio.height;
	for (i, name) in [l::HAPPY, l::NEUTRAL, l::ANGRY].into_iter().enumerate() {
		let i = i as i32;
		let button = Rect::sized(body.left + (i + 1) * w, body.top, w, 46);
		page.tab(
			button,
			&super::label(cx, name),
			f.expression == i,
			Action::Click(0x31c + radio.width / 2, 0x280 - 3 * h + i * (h + 2) + h / 2),
		);
	}
	body.top += 48;
	body.bottom -= 48;
	page.field(
		cx,
		Rect::sized(body.left, body.bottom, body.width() - 90, 48),
		f.chat.id,
	);
	page.button(
		Rect::sized(body.right - 90, body.bottom, 90, 48),
		&super::label(cx, l::SEND),
		cmd(Command::Send),
	);
	super::multiplayer::chat(phone, page, body, recent.into_iter());
}

struct Offer {
	name: String,
	gold: bool,
}

struct Row {
	values: [Option<Offer>; 2],
	remaining: i32,
}

fn article(cx: &UiCx<'_>, kind: i32, index: i32) -> Action {
	match kind {
		TalkWindow::TREATIES | TalkWindow::ALLIANCES | TalkWindow::EMBARGOES => {
			book::topic(cx, crate::source_literals::STR_GCON_AGREEMENTS)
		}
		TalkWindow::TECHNOLOGIES => book::article(cx, PediaItem::TECH, index),
		TalkWindow::STRATEGIC_RESOURCES | TalkWindow::LUXURIES => {
			let good = civ3_game::state::scenario::resource(cx.gs, index);
			book::article(cx, crate::civilopedia_page::resource_kind(good), index)
		}
		_ => Action::None,
	}
}

fn table(cx: &mut UiCx<'_>, id: WindowId, rows: &mut Vec<Row>, active: bool) -> Option<String> {
	let (me, other) = (cx.ui.screen_player(), form(cx, id).other);
	let mut annual = [false; 2];
	let lists = if active {
		[deals(cx, other, me), deals(cx, me, other)]
	} else {
		[
			items_of(offers(cx, id, false)),
			items_of(offers(cx, id, true)),
		]
	};
	let [a, b] = &lists;
	let mut a = a.as_slice();
	let mut b = b.as_slice();
	while !a.is_empty() || !b.is_empty() {
		let (counts, remaining) = if active {
			let (Some(ha), Some(hb)) = (a.first(), b.first()) else {
				break;
			};
			let counts = [ha[1].max(0) as usize, hb[1].max(0) as usize];
			let remaining = (hb[2] - cx.gs.game.turn).max(0);
			a = &a[1..];
			b = &b[1..];
			(counts, remaining)
		} else {
			([a.len(), b.len()], 0)
		};
		for i in 0..counts[0].max(counts[1]) {
			let mut values = [None, None];
			for (side, list) in [a, b].into_iter().enumerate() {
				if i >= counts[side] {
					continue;
				}
				let Some(&[kind, sub, amount]) = list.get(i) else {
					continue;
				};
				annual[side] |= is_annual_offer(kind, sub);
				let mut value = Vec::new();
				TalkWindow::parse_offer_data(cx, id, &mut value, kind, sub, amount);
				values[side] = Some(Offer {
					name: text(&value),
					gold: kind == TalkWindow::GOLD,
				});
			}
			rows.push(Row { values, remaining });
		}
		a = &a[counts[0].min(a.len())..];
		b = &b[counts[1].min(b.len())..];
	}
	(!active && annual.contains(&true))
		.then(|| text(&label_at(cx, duration_label(cx, id, annual[0], annual[1]))))
}

fn choices(cx: &mut UiCx<'_>, id: WindowId, phone: &Phone, page: &mut Layout, ours: bool) {
	let f = form(cx, id);
	let who = if ours { cx.ui.screen_player() } else { f.other };
	let counts = if ours { f.our_counts } else { f.their_counts };
	let open = if ours { f.our_open } else { f.their_open };
	let treasury = cx.gs.players[who as usize].gold_rest + cx.gs.players[who as usize].gold_key;
	let mut names = Vec::new();
	let k = phone.diplomacy.category;
	let mut title = trade::nation(cx, who);
	if let Some(categories) = &f.categories {
		for (i, c) in categories.iter().take(11).enumerate() {
			if open[i] == 0 {
				continue;
			}
			let mut name = text(&buffer_text(cx, c.label));
			if i == TalkWindow::GOLD as usize {
				name.push_str(&format!(
					"  ({treasury} {})",
					super::label(cx, l::IN_TREASURY)
				));
			}
			if k == Some(i) {
				title.push_str(&format!("   ·   {name}"));
			}
			names.push((i, name, counts[i]));
		}
	}
	let w = page.device.safe.width().min(598);
	let cols = if w > 474 { 2 } else { 1 };
	let height = if let Some(index) = k {
		counts[index] * 50
	} else {
		(names.len() as i32 + cols - 1) / cols * 55
	};
	let r = page.overlay("", w, height + 62, cmd(Command::Side(None)));
	page.center(
		Rect::sized(r.left + 91, r.top - 47, r.width() - 182, 44),
		title,
		20,
		UMBER,
	);
	if let Some(k) = k {
		page.button(
			Rect::sized(r.left - 6, r.top - 48, 92, 44),
			&super::label(cx, l::BACK),
			cmd(Command::Category(None)),
		);
		let (list, off, h) = page.rows(r, phone.offset, counts[k], 50);
		page.clip = list;
		let items = form(cx, id).items[k].clone().unwrap_or_default();
		let mut i = 0;
		for (j, item) in items.into_iter().enumerate() {
			let (present, tradable) = if ours {
				(
					item.ours != 0 && item.offered & TalkWindow::BY_US == 0,
					item.ours_tradable != 0,
				)
			} else {
				(
					item.theirs != 0 && item.offered & TalkWindow::BY_THEM == 0,
					item.theirs_tradable != 0,
				)
			};
			if !present {
				continue;
			}
			let entry = Rect::sized(list.left, list.top + i * h - off, list.width(), h);
			let row = i;
			i += 1;
			if entry.intersect(list).empty() {
				continue;
			}
			let mut data = Vec::new();
			let k = k as i32;
			TalkWindow::parse_subheading_string(cx, &mut data, k, j as i32, item.label);
			let mut label = text(&data);
			page.explain(entry, article(cx, k, j as i32));
			let pressed = page.hit(entry, cmd(Command::Select(ours, Some(k as usize), row)));
			if pressed {
				page.fill(inset(entry, 0, 2), 0x6dcc892d);
			}
			if matches!(
				k,
				TalkWindow::ALLIANCES | TalkWindow::EMBARGOES | TalkWindow::CONTACTS
			) {
				label.push(' ');
				label.push_str(&text(&Leader::civ_noun(&mut cx.rules(), j as i32)));
			}
			if matches!(k, TalkWindow::STRATEGIC_RESOURCES | TalkWindow::LUXURIES) {
				let spare = cx.gs.players[who as usize]
					.spare_resources
					.as_ref()
					.and_then(|v| v.get(j))
					.copied()
					.unwrap_or(0);
				label.push_str(&format!("  ({spare} {})", super::label(cx, l::EXTRA)));
				trade::resource(
					cx,
					page,
					j as i32,
					Rect::sized(entry.left, entry.top, 48, h),
				);
			} else {
				page.jewel(Rect::sized(entry.left, entry.top, 45, h), false, pressed);
			}
			page.label(
				Rect::sized(entry.left + 51, entry.top, entry.width() - 60, h),
				label,
				17,
				true,
				if tradable { INK } else { 0xff887b67 },
				Align::Left,
			);
			page.divider(Rect::sized(entry.left, entry.bottom - 2, entry.width(), 2));
		}
	} else {
		let (list, off, h) = page.rows(r, phone.offset, (names.len() as i32 + cols - 1) / cols, 55);
		page.clip = list;
		let width = list.width() / cols;
		for (j, (index, name, n)) in names.into_iter().enumerate() {
			let j = j as i32;
			let row = Rect::sized(
				list.left + (j % cols) * width,
				list.top + j / cols * h - off,
				width,
				h,
			);
			if n > 0 && page.hit(row, cmd(Command::Category(Some(index)))) {
				page.fill(inset(row, 1, 1), 0x77d59736);
			}
			let concept = match index as i32 {
				TalkWindow::TREATIES | TalkWindow::ALLIANCES | TalkWindow::EMBARGOES => {
					Some(crate::source_literals::STR_GCON_AGREEMENTS)
				}
				TalkWindow::STRATEGIC_RESOURCES => {
					Some(crate::source_literals::STR_GCON_RESOURCES_STRATEGIC)
				}
				TalkWindow::LUXURIES => Some(crate::source_literals::STR_GCON_RESOURCES_LUXURY),
				_ => None,
			};
			if let Some(key) = concept {
				page.explain(row, book::topic(cx, key));
			}
			let cell = Rect::sized(row.left, row.top, 52, row.height());
			page.sprite(cx, centered(cell, 40, 40), form(cx, id).icons[index].0);
			let color = if n > 0 { INK } else { 0xff928466 };
			// Gold's count is the number of payment methods, not an amount.
			let gold = index == TalkWindow::GOLD as usize;
			page.label(
				Rect::sized(cell.right, row.top, width - if gold { 58 } else { 91 }, h),
				name,
				17,
				true,
				color,
				Align::Left,
			);
			if !gold {
				page.center(
					Rect::sized(row.right - 37, row.top, 35, h),
					n.to_string(),
					16,
					color,
				);
			}
			page.divider(Rect::sized(
				row.left + 2,
				row.bottom - 2,
				row.width() - 4,
				2,
			));
		}
	}
	page.clip = page.device.bounds();
}
