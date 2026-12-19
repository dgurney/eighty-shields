//! The diplomacy screen's table, of the offers while the two trade and of
//! their deals in force.

use civ3_base::x86::checked_div;
use civ3_engine::regions::WindowId;
use civ3_game::diplomacy::diplomacy::is_annual_offer;
use civ3_game::labels;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;

use crate::diplomacy::diplomacy_form::draw_sprite;
use crate::diplomacy_form::DiplomacyWindow;
use crate::diplomacy_text::{
	append_number, deals, draw_text, draw_text_centered, draw_text_right, form, has_deals,
	items_of, line_height, offers, pixel, set_font, set_text, style, style_black, style_blue,
	style_red, surface_of, temp_append, temp_clear, with_person,
};
use crate::engine::form::SurfaceAt;
use crate::main::main_screen::label_at;
use crate::state::UiCx;
use civ3_base::literals::source as literals;

const NAME: &str = "diplomacy_form_draw_table";

/// The rows the table shows of each list: 0x50 pixels of the surface's
/// lines.
fn table_rows(cx: &mut UiCx<'_>, surface: SurfaceAt) -> i32 {
	let height = line_height(cx, surface);
	checked_div(0x50, height, NAME)
}

fn draw_centered_label(
	cx: &mut UiCx<'_>,
	surface: SurfaceAt,
	offset: u32,
	x: i32,
	y: i32,
	width: i32,
) {
	let text = label_at(cx, offset);
	set_text(cx, &text);
	draw_text_centered(cx, surface, x, y, width);
}

/// A side's head over its offers, "<who> <verb>" in blue: theirs from the
/// left, ours ending at the right.
fn draw_head(cx: &mut UiCx<'_>, surface: SurfaceAt, ours: bool, who: &[u8], verb: u32) {
	style_blue(cx, surface);
	set_text(cx, who);
	temp_append(cx, literals::STR_SPACE.get());
	let verb = label_at(cx, verb);
	temp_append(cx, &verb);
	if ours {
		draw_text_right(cx, surface, 0x2ce, 0x1ba);
	} else {
		draw_text(cx, surface, 0x13c, 0x1ba);
	}
}

/// The tabs of the table's two views, the one shown in blue, where the two
/// have deals in force.
fn draw_view_tabs(cx: &mut UiCx<'_>, id: WindowId, in_force: bool) {
	let surface = surface_of(id);
	let (screen, other) = (cx.ui.screen_player(), form(cx, id).other);
	if !has_deals(cx, screen, other) && !has_deals(cx, other, screen) {
		return;
	}
	if in_force {
		style_black(cx, surface);
	} else {
		style_blue(cx, surface);
	}
	draw_centered_label(cx, surface, labels::NEW_DEAL, 0x1cf, 0x2da, 0x61);
	if in_force {
		style_blue(cx, surface);
	} else {
		style_black(cx, surface);
	}
	draw_centered_label(cx, surface, labels::ACTIVE, 0x230, 0x2da, 0x61);
}

pub(crate) fn not_accepted(cx: &UiCx<'_>, we: bool, by: i32, of: i32) -> bool {
	let flag = if we {
		cx.gs.mp_peer.we_have_not_accepted
	} else {
		cx.gs.mp_peer.they_have_not_accepted
	};
	if is_multiplayer(cx.gs) && flag == 1 {
		return true;
	}
	cx.gs.game.is_offline_mp != 0 && cx.gs.players[by as usize].hotseat_accepted[of as usize] == 0
}

/// With a person: the two buttons' words, and whether each side has
/// accepted what is on the table (a network game's flags, or a hotseat
/// game's, which the players keep of each other in hotseat_accepted).
fn draw_acceptance(cx: &mut UiCx<'_>, id: WindowId) {
	let surface = surface_of(id);
	let (screen, other) = (cx.ui.screen_player(), form(cx, id).other);
	style_black(cx, surface);
	let accept = not_accepted(cx, true, screen, other);
	draw_centered_label(
		cx,
		surface,
		if accept {
			labels::ACCEPT
		} else {
			labels::DO_NOT_ACCEPT
		},
		0x220,
		0x294,
		0x55,
	);
	let send = cx.gs.game.is_offline_mp != 0
		&& (offers(cx, id, false).count != 0 || offers(cx, id, true).count != 0);
	draw_centered_label(
		cx,
		surface,
		if send {
			labels::SEND
		} else {
			labels::EXIT_TALK
		},
		0x27a,
		0x294,
		0x55,
	);
	if not_accepted(cx, true, screen, other) {
		style_red(cx, surface);
		draw_centered_label(cx, surface, labels::WE_NOT_ACCEPTED, 0x140, 0x26c, 0xc2);
	} else {
		style_blue(cx, surface);
		draw_centered_label(cx, surface, labels::WE_ACCEPTED, 0x140, 0x26c, 0xc2);
	}
	if not_accepted(cx, false, other, screen) {
		style_red(cx, surface);
		draw_centered_label(cx, surface, labels::THEY_NOT_ACCEPTED, 0x140, 0x248, 0xc2);
	} else {
		style_blue(cx, surface);
		draw_centered_label(cx, surface, labels::THEY_ACCEPTED, 0x140, 0x248, 0xc2);
	}
}

/// One side's offers from its first row shown, and its arrows; whether
/// one of the offers lasts over turns.
fn draw_offers(cx: &mut UiCx<'_>, id: WindowId, ours: bool) -> bool {
	let surface = surface_of(id);
	let list = offers(cx, id, ours);
	let (items, count) = (items_of(list), list.count);
	let first = |cx: &UiCx<'_>| {
		let form_data = form(cx, id);
		if ours {
			form_data.first_our_offer
		} else {
			form_data.first_their_offer
		}
	};
	let mut lasts = false;
	let mut y = 0x1ccu32;
	for (n, [kind, sub, amount]) in (0..).zip(items) {
		if n >= first(cx) {
			let row = n - first(cx);
			if row < table_rows(cx, surface) {
				// Blue under the mouse, and a treaty also where the mouse is
				// over its row on the other side.
				let hovered = {
					let form_data = form(cx, id);
					if form_data.mode != 2 {
						false
					} else if (if ours {
						form_data.hovered_our_offer
					} else {
						form_data.hovered_their_offer
					}) == row
					{
						true
					} else {
						let across = if ours {
							form_data.hovered_their_offer
						} else {
							form_data.hovered_our_offer
						};
						let across_first = if ours {
							form_data.first_their_offer
						} else {
							form_data.first_our_offer
						};
						across != -1
							&& across == n - across_first
							&& (kind == 0 || kind == 1 || kind == 2)
					}
				};
				if hovered {
					style_blue(cx, surface);
				} else {
					style_black(cx, surface);
				}
				temp_clear(cx);
				let mut text = Vec::new();
				DiplomacyWindow::parse_offer_data(cx, id, &mut text, kind, sub, amount);
				temp_append(cx, &text);
				if ours {
					draw_text_right(cx, surface, 0x2ce, y as i32);
				} else {
					draw_text(cx, surface, 0x13c, y as i32);
				}
				y = y.wrapping_add(line_height(cx, surface) as u32);
			}
		}
		if is_annual_offer(kind, sub) {
			lasts = true;
		}
	}
	let arrows_x = if ours { 0x2d6 } else { 0x119 };
	if first(cx) > 0 {
		let up = form(cx, id).up_arrow.0;
		draw_sprite(cx, up, surface, arrows_x, 0x1dc);
	}
	let below = (count as u32).wrapping_sub(table_rows(cx, surface) as u32) as i32;
	if first(cx) < below {
		let down = form(cx, id).down_arrow.0;
		draw_sprite(cx, down, surface, arrows_x, 0x1f4);
	}
	lasts
}

/// How long the deal on the table lasts, in red, where an offer lasts:
/// with such offers on both sides, by whether peace (the treaties' first
/// item) is on the table.
fn draw_duration(cx: &mut UiCx<'_>, id: WindowId, theirs_last: bool, ours_last: bool) {
	let surface = surface_of(id);
	if !theirs_last && !ours_last {
		return;
	}
	style_red(cx, surface);
	// The treaties' list holds peace where the start-up read its names.
	let text = duration_label(cx, id, theirs_last, ours_last);
	draw_centered_label(cx, surface, text, 0x13c, 0x232, 0x192);
}

pub(crate) fn duration_label(
	cx: &UiCx<'_>,
	id: WindowId,
	theirs_last: bool,
	ours_last: bool,
) -> u32 {
	if !(theirs_last && ours_last) {
		labels::LASTS_TWENTY_TURNS
	} else if form(cx, id)
		.item(DiplomacyWindow::TREATIES, 0)
		.is_some_and(|peace| peace.offered != 0)
	{
		labels::LASTS_UNTIL_WAR
	} else {
		labels::LASTS_OR_CANCELED
	}
}

/// The two sides' heads over the offers: what was given once a deal is
/// made (outcome 3), a person's or the AI's own proposal by the leader's
/// name, else what the player wants and offers.
fn draw_offer_heads(cx: &mut UiCx<'_>, id: WindowId) {
	let surface = surface_of(id);
	let has = |cx: &UiCx<'_>, ours: bool| offers(cx, id, ours).count != 0;
	let other = form(cx, id).other;
	let we = |cx: &UiCx<'_>| label_at(cx, labels::WE);
	let leader = |cx: &mut UiCx<'_>| Leader::leader_name(&mut cx.rules(), other);
	if form(cx, id).outcome == 3 {
		let they = |cx: &mut UiCx<'_>| {
			if with_person(cx, id) {
				Leader::civ_formal_name(&mut cx.rules(), other)
			} else {
				label_at(cx, labels::THEY)
			}
		};
		if has(cx, false) {
			let who = they(cx);
			draw_head(cx, surface, false, &who, labels::GAVE);
		}
		if has(cx, true) {
			let who = we(cx);
			draw_head(cx, surface, true, &who, labels::GAVE);
		}
	} else if with_person(cx, id) {
		if has(cx, false) {
			let who = leader(cx);
			draw_head(cx, surface, false, &who, labels::OFFERS);
		}
		if has(cx, true) {
			let who = we(cx);
			draw_head(cx, surface, true, &who, labels::OFFER);
		}
	} else if form(cx, id).their_proposal != 0 {
		if has(cx, false) {
			let who = leader(cx);
			draw_head(cx, surface, false, &who, labels::OFFERS);
		}
		if has(cx, true) {
			let who = leader(cx);
			draw_head(cx, surface, true, &who, labels::WANTS);
		}
	} else {
		if has(cx, false) {
			let who = we(cx);
			draw_head(cx, surface, false, &who, labels::WANT);
		}
		if has(cx, true) {
			let who = we(cx);
			draw_head(cx, surface, true, &who, labels::OFFER);
		}
	}
}

/// The grey of a deal's item that still binds: the fewer turns, the
/// darker. Its level is 0x8000294a's green, RGB555's: the original asks
/// `JGLSys::screen_mask` (slot 0xb4) seven times, which answers 0
/// (`JglSystem::screen_mask`).
fn binding_grey(cx: &UiCx<'_>, end_turn: i32) -> u32 {
	const LEVEL: u32 = (0x8000_294a_u32 >> 2) & 0xf8;
	let turn = cx.gs.game.turn;
	let faded = ((turn as u32)
		.wrapping_sub(end_turn as u32)
		.wrapping_add(0x14)
		.wrapping_mul(LEVEL) as i32)
		/ 0x14;
	let grey = LEVEL.wrapping_sub(faded as u32) & 0xff;
	pixel(grey, grey, grey)
}

/// The deals in force: each deal's items of both sides side by side, from
/// the first row shown, and the arrows. A deal is a head on each player's
/// list (its items' count, and on ours the turn it binds until) and then
/// its items.
fn draw_deals(cx: &mut UiCx<'_>, id: WindowId) {
	let surface = surface_of(id);
	let (screen, other) = (cx.ui.screen_player(), form(cx, id).other);
	let their_list = deals(cx, other, screen);
	let our_list = deals(cx, screen, other);
	let start = |list: &Vec<[i32; 3]>| if list.is_empty() { None } else { Some(0usize) };
	let next = |list: &Vec<[i32; 3]>, at: usize| {
		if at + 1 < list.len() {
			Some(at + 1)
		} else {
			None
		}
	};
	let (mut y_theirs, mut y_ours) = (0x1ccu32, 0x1ccu32);
	let mut row = 0i32;
	let mut theirs = start(&their_list);
	let mut ours = start(&our_list);
	while let (Some(their_head), Some(our_head)) = (theirs, ours) {
		let end_turn = our_list[our_head][2];
		let their_count = their_list[their_head][1];
		let our_count = our_list[our_head][1];
		theirs = next(&their_list, their_head);
		ours = next(&our_list, our_head);
		let rows = their_count.max(our_count);
		let draw_items = |cx: &mut UiCx<'_>,
		                  list: &Vec<[i32; 3]>,
		                  item: &mut Option<usize>,
		                  count: i32,
		                  our_side: bool,
		                  y: &mut u32| {
			for k in 0..count {
				let Some(at) = *item else {
					break;
				};
				let [kind, sub, amount] = list[at];
				if kind < 0 {
					break;
				}
				let first = form(cx, id).first_deal;
				let shown = (k as u32)
					.wrapping_sub(first as u32)
					.wrapping_add(row as u32) as i32;
				if shown >= 0 && shown < table_rows(cx, surface) {
					let turn = cx.gs.game.turn;
					if end_turn > turn {
						let grey = binding_grey(cx, end_turn);
						style(cx, surface, grey);
					} else {
						// Blue with the mouse over the deal's rows.
						let form_data = form(cx, id);
						let hovered = if our_side {
							form_data.hovered_our_offer
						} else {
							form_data.hovered_their_offer
						};
						if row - first <= hovered && rows - first + row > hovered {
							style_blue(cx, surface);
						} else {
							style_black(cx, surface);
						}
					}
					temp_clear(cx);
					let turn = cx.gs.game.turn;
					if end_turn > turn {
						temp_append(cx, literals::STR_OPEN_PAREN.get());
						let mut digits = Vec::new();
						append_number(
							&mut digits,
							(end_turn as u32).wrapping_sub(turn as u32) as i32,
						);
						temp_append(cx, &digits);
						temp_append(cx, literals::STR_CLOSE_PAREN.get());
						temp_append(cx, literals::STR_SPACE.get());
					}
					let mut text = Vec::new();
					DiplomacyWindow::parse_offer_data(cx, id, &mut text, kind, sub, amount);
					temp_append(cx, &text);
					if our_side {
						draw_text_right(cx, surface, 0x2ce, *y as i32);
					} else {
						draw_text(cx, surface, 0x13c, *y as i32);
					}
					*y = y.wrapping_add(line_height(cx, surface) as u32);
				}
				*item = next(list, at);
			}
		};
		draw_items(
			cx,
			&their_list,
			&mut theirs,
			their_count,
			false,
			&mut y_theirs,
		);
		draw_items(cx, &our_list, &mut ours, our_count, true, &mut y_ours);
		let y = (y_theirs as i32).max(y_ours as i32) as u32;
		y_theirs = y;
		y_ours = y;
		row = (row as u32).wrapping_add(rows as u32) as i32;
	}
	if form(cx, id).first_deal > 0 {
		let up = form(cx, id).up_arrow.0;
		draw_sprite(cx, up, surface, 0x2d6, 0x1dc);
	}
	let below = (row as u32).wrapping_sub(table_rows(cx, surface) as u32) as i32;
	if form(cx, id).first_deal < below {
		let down = form(cx, id).down_arrow.0;
		draw_sprite(cx, down, surface, 0x2d6, 0x1f4);
	}
}

impl DiplomacyWindow {
	/// The table (0x00519500). While the two trade: with a person the
	/// buttons' words and who has accepted; the tabs; the offers of both
	/// sides from their first rows shown, the one under the mouse blue (a
	/// treaty's on both sides), with their arrows; how long the deal lasts
	/// where an offer lasts; and the two sides' heads ("We Offer"). While
	/// it shows the deals in force: the tabs, each deal's items of both
	/// sides side by side, greyer the fewer turns they are bound for, with
	/// those turns in brackets, the deal under the mouse blue once it can be
	/// ended; the arrows and the heads.
	pub fn draw_table(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = surface_of(id);
		set_font(cx, surface, 0);
		let trade_state = form(cx, id).trade_state;
		if trade_state == 1 {
			if with_person(cx, id) {
				draw_acceptance(cx, id);
			}
			if form(cx, id).mode == 2 {
				if offers(cx, id, false).count != 0 || offers(cx, id, true).count != 0 {
					style_black(cx, surface);
					draw_centered_label(cx, surface, labels::CLEAR_TABLE, 0x16e, 0x2da, 0x61);
				}
				draw_view_tabs(cx, id, false);
			}
			let theirs_last = draw_offers(cx, id, false);
			let ours_last = draw_offers(cx, id, true);
			draw_duration(cx, id, theirs_last, ours_last);
			draw_offer_heads(cx, id);
		} else if trade_state == 2 {
			if form(cx, id).mode == 2 {
				draw_view_tabs(cx, id, true);
			}
			draw_deals(cx, id);
			let (screen, other) = (cx.ui.screen_player(), form(cx, id).other);
			if has_deals(cx, other, screen) {
				let leader = Leader::leader_name(&mut cx.rules(), other);
				draw_head(cx, surface, false, &leader, labels::GIVES);
			}
			if has_deals(cx, screen, other) {
				let we = label_at(cx, labels::WE);
				draw_head(cx, surface, true, &we, labels::GIVE);
			}
		}
	}
}
