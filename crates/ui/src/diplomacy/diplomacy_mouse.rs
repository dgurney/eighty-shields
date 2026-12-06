//! The diplomacy screen's answer to the mouse's moves.

use civ3_base::x86::checked_div;
use civ3_engine::feedback::{feedback_on as engine_feedback_on, feedback_play};
use civ3_engine::regions::WindowId;
use civ3_engine::ui::map::regions::region_map_at;
use civ3_game::net::multiplayer::is_multiplayer;

use crate::diplomacy::diplomacy_window::radio_height;
use crate::diplomacy_form::DiplomacyForm;
use crate::diplomacy_text::{
	choice_rows, deals, form, form_mut, has_deals, items_of, line_height, offers, surface_of,
	table_shift, with_person,
};
use crate::engine::form::{SurfaceAt, Window};
use crate::state::UiCx;
use crate::{dispatch, source_literals as ui_literals};
use civ3_base::literals::source as literals;

const name: &str = "diplomacy_form_mouse_move";
/// The Civilopedia's cursor among the screen's cursors.
const city_cursor_index: usize = 13;

// The force feedback's effects.
fn feedback_on(cx: &UiCx<'_>) -> bool {
	engine_feedback_on(cx.es) != 0
}

fn play(effect: &[u8]) {
	feedback_play(effect);
}

fn play_left() {
	play(literals::str_mouseoverleft.get());
}

/// Where the lists of what can be traded end: higher in a network game
/// with a person, over the expressions.
fn list_bottom(cx: &UiCx<'_>, id: WindowId) -> i32 {
	if is_multiplayer(cx.gs) && with_person(cx, id) {
		0x277u32.wrapping_sub((radio_height(cx) as u32).wrapping_mul(4)) as i32
	} else {
		0x266
	}
}

fn table_rows(cx: &mut UiCx<'_>, surface: SurfaceAt) -> i32 {
	let height = line_height(cx, surface);
	checked_div(0x50, height, name)
}

/// What the mouse is over in a list of what can be traded.
#[derive(Clone, Copy)]
struct ListHover {
	/// 11 past the last row, -1 where the mouse is over no list
	category: i32,
	/// its place among the category's items shown, or -1 on the category's
	/// own row
	item: i32,
	/// the list is ours, not theirs
	ours: bool,
	/// the Civilopedia has an entry for it
	has_entry: bool,
}

impl Default for ListHover {
	fn default() -> Self {
		Self {
			category: -1,
			item: -1,
			ours: false,
			has_entry: false,
		}
	}
}

/// The row of a list under the mouse while the two trade: its category,
/// and under an expanded one the item.
fn find_list_hover(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> ListHover {
	let mut hover = ListHover::default();
	let over_ours = (0x319..=0x3de).contains(&x);
	let over_theirs = (0x2c..=0xf1).contains(&x);
	if (!over_ours && !over_theirs) || y < 0xe4 {
		return hover;
	}
	if y > list_bottom(cx, id) {
		return hover;
	}
	let f = form(cx, id);
	if f.mode != 2 || f.trade_state != 1 {
		return hover;
	}
	// With a person only our list is shown.
	if with_person(cx, id) && !over_ours {
		return hover;
	}
	hover.ours = over_ours;
	let first = if over_ours {
		form(cx, id).first_ours
	} else {
		form(cx, id).first_theirs
	};
	let height = line_height(cx, surface_of(id));
	let mut row = (checked_div(y - 0xe4, height, name) as u32).wrapping_add(first as u32);
	let f = form(cx, id);
	for k in 0..DiplomacyForm::category_count {
		let open = if over_ours {
			f.our_open[k as usize]
		} else {
			f.their_open[k as usize]
		};
		if open == 0 {
			continue;
		}
		if row == 0 {
			hover.category = k;
			hover.has_entry = k < DiplomacyForm::maps
				|| k == DiplomacyForm::strategic_resources
				|| k == DiplomacyForm::luxuries;
			return hover;
		}
		if f.expanded[k as usize] == 0 {
			row = row.wrapping_sub(1);
			continue;
		}
		let count = if over_ours {
			f.our_counts[k as usize]
		} else {
			f.their_counts[k as usize]
		};
		if row as i32 <= count {
			// The original finds the item by walking the category's items
			// that are shown, which the count says are there.
			hover.category = k;
			hover.item = row.wrapping_sub(1) as i32;
			hover.has_entry = k < DiplomacyForm::maps
				|| k == DiplomacyForm::strategic_resources
				|| k == DiplomacyForm::luxuries
				|| k == DiplomacyForm::technologies;
			return hover;
		}
		row = row.wrapping_sub(1u32.wrapping_add(count as u32));
	}
	hover.category = DiplomacyForm::category_count;
	hover
}

/// The effect for a list's row that the mouse came to: the left one where
/// what it is over can be traded, the right one where the Civilopedia has
/// it, or the one of both. A walk past the category's list finds nothing
/// tradable.
fn play_list_effect(cx: &UiCx<'_>, id: WindowId, hover: &ListHover) {
	if hover.category >= DiplomacyForm::category_count || hover.category <= -1 {
		return;
	}
	let f = form(cx, id);
	let category = hover.category;
	let tradeable = if hover.item == -1 {
		(if hover.ours {
			f.our_counts[category as usize]
		} else {
			f.their_counts[category as usize]
		}) != 0
	} else {
		let items = f.items_of(category).map_or(&[][..], |items| &items[..]);
		let mut found = None;
		let mut shown = -1;
		for item in items {
			let has = if hover.ours {
				item.ours != 0 && item.offered & 2 == 0
			} else {
				item.theirs != 0 && item.offered & 1 == 0
			};
			if has {
				shown += 1;
			}
			if shown >= hover.item {
				found = Some(item);
				break;
			}
		}
		found.is_some_and(|item| {
			(if hover.ours {
				item.ours_tradable
			} else {
				item.theirs_tradable
			}) != 0
		})
	};
	if tradeable {
		play(if hover.has_entry {
			ui_literals::str_mouseoverleftright.get()
		} else {
			literals::str_mouseoverleft.get()
		});
	} else if hover.has_entry {
		play(ui_literals::str_mouseoverright.get());
	}
}

/// The row of the player's choices that the choice under the mouse starts
/// at, or -1. The choices fill nine rows from the bottom, from the fourth
/// line under the other's words.
fn find_choice(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> i32 {
	let surface = surface_of(id);
	if !(0x130..=0x2d8).contains(&x) {
		return -1;
	}
	let shift = table_shift(cx, id) as u32;
	let lh = |cx: &mut UiCx<'_>| line_height(cx, surface) as u32;
	let top = lh(cx)
		.wrapping_mul(3)
		.wrapping_add(shift)
		.wrapping_add(0x15e);
	if y < top as i32 {
		return -1;
	}
	let mut lines = lh(cx).wrapping_mul(3);
	lines = lines.wrapping_add(lh(cx));
	if y > shift
		.wrapping_add(lines.wrapping_mul(3))
		.wrapping_add(0x15e) as i32
	{
		return -1;
	}
	let offset = (y as u32)
		.wrapping_sub(lh(cx).wrapping_mul(3))
		.wrapping_sub(shift)
		.wrapping_sub(0x15e);
	let height = line_height(cx, surface);
	let row = checked_div(offset as i32, height, name);
	// From the last choice up, the first that starts at or above the row.
	let mut start = choice_rows(cx, id, name) as u32;
	let mut found = false;
	for choice in form(cx, id).our_choices.items().iter().rev() {
		if row >= start as i32 {
			found = true;
			break;
		}
		start = start.wrapping_sub(choice[2] as u32);
	}
	if !found && row < start as i32 {
		return -1;
	}
	if row < choice_rows(cx, id, name) {
		start as i32
	} else {
		-1
	}
}

/// The table's rows under the mouse while the two trade. A treaty binds
/// both sides, so its row counts for the other side too where the mouse is
/// over none there.
fn hover_offers(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> bool {
	let surface = surface_of(id);
	let row_at = |cx: &mut UiCx<'_>, left: i32, right: i32| {
		if x < left || x > right || !(0x1cc..=0x21c).contains(&y) {
			return -1;
		}
		let height = line_height(cx, surface);
		checked_div(y - 0x1cc, height, name)
	};
	// Whether the row the mouse came to holds a treaty; the effect, unless
	// the mouse was on the treaty's row of the other side. The original
	// takes the row's offer from the list's start, whatever its first row
	// shown; a row past the list's nodes binds nothing.
	let treaty = |cx: &UiCx<'_>, ours: bool, row: i32, was: i32, across: i32| {
		let list = offers(cx, id, ours);
		if row == was || row <= -1 || row >= list.count {
			return false;
		}
		let Some(&[kind, _, _]) = items_of(list).get(row as usize) else {
			return false;
		};
		let binds_both = kind == DiplomacyForm::treaties
			|| kind == DiplomacyForm::alliances
			|| kind == DiplomacyForm::embargoes;
		if (!binds_both || across != row) && feedback_on(cx) {
			play_left();
		}
		binds_both
	};
	let their_row = row_at(cx, 0x13c, 0x205);
	let (was_theirs, was_ours) = {
		let f = form(cx, id);
		(f.hovered_their_offer, f.hovered_our_offer)
	};
	let mut mutual = treaty(cx, false, their_row, was_theirs, was_ours);
	let our_row = row_at(cx, 0x205, 0x2ce);
	if treaty(cx, true, our_row, was_ours, was_theirs) {
		mutual = true;
	}
	let f = form_mut(cx, id);
	let changed = f.hovered_their_offer != their_row || f.hovered_our_offer != our_row;
	f.hovered_their_offer = if mutual && their_row == -1 && our_row != -1 {
		our_row
	} else {
		their_row
	};
	f.hovered_our_offer = if mutual && their_row != -1 && our_row == -1 {
		their_row
	} else {
		our_row
	};
	changed
}

/// The table's row under the mouse while it shows the deals in force, with
/// the effect where a deal that binds no longer is under it. The original
/// leaves a deal's items at the effect without stepping past the rest, and
/// goes on from there as if at the next deal's head.
fn hover_deals(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> bool {
	let surface = surface_of(id);
	let mut row = -1;
	if (0x13c..=0x2ce).contains(&x) && (0x1cc..=0x21c).contains(&y) {
		let height = line_height(cx, surface);
		row = checked_div(y - 0x1cc, height, name);
	}
	if row == form(cx, id).hovered_our_offer {
		return false;
	}
	let f = form_mut(cx, id);
	f.hovered_their_offer = row;
	f.hovered_our_offer = row;
	if !feedback_on(cx) {
		return true;
	}
	let (screen, other) = (cx.ui.screen_player(), form(cx, id).other);
	let their_list = deals(cx, other, screen);
	let our_list = deals(cx, screen, other);
	let next = |list: &Vec<[i32; 3]>, at: usize| {
		if at + 1 < list.len() {
			Some(at + 1)
		} else {
			None
		}
	};
	let mut theirs = if their_list.is_empty() { None } else { Some(0) };
	let mut ours = if our_list.is_empty() { None } else { Some(0) };
	let mut n = 0u32;
	while let (Some(their_head), Some(our_head)) = (theirs, ours) {
		let end_turn = our_list[our_head][2];
		let our_count = our_list[our_head][1];
		let their_count = their_list[their_head][1];
		ours = next(&our_list, our_head);
		theirs = next(&their_list, their_head);
		let rows = their_count.max(our_count) as u32;
		let items = |cx: &mut UiCx<'_>,
		             list: &Vec<[i32; 3]>,
		             item: &mut Option<usize>,
		             count: i32,
		             our_side: bool| {
			for k in 0..count {
				let first = form(cx, id).first_deal as u32;
				let shown = n.wrapping_sub(first).wrapping_add(k as u32) as i32;
				if shown >= 0 && shown < table_rows(cx, surface) {
					let f = form(cx, id);
					let hovered = if our_side {
						f.hovered_our_offer
					} else {
						f.hovered_their_offer
					};
					if end_turn <= cx.gs.game.turn
						&& n.wrapping_sub(first) as i32 <= hovered
						&& rows.wrapping_sub(first).wrapping_add(n) as i32 > hovered
					{
						play_left();
						return;
					}
					line_height(cx, surface);
				}
				if let Some(at) = *item {
					*item = next(list, at);
				}
			}
		};
		items(cx, &their_list, &mut theirs, their_count, false);
		items(cx, &our_list, &mut ours, our_count, true);
		n = n.wrapping_add(rows);
	}
	true
}

/// The effect over a box the mouse came to, where a click there would do
/// something; the box to remember, which is none for the table, and for
/// the second button once it was remembered.
fn box_effect(cx: &mut UiCx<'_>, id: WindowId, which: i32) -> i32 {
	type F = DiplomacyForm;
	let surface = surface_of(id);
	let (screen, other) = (cx.ui.screen_player(), form(cx, id).other);
	let came = form(cx, id).hovered_box != which;
	let trading = form(cx, id).trade_state == 1;
	let any_deals = |cx: &UiCx<'_>| has_deals(cx, screen, other) || has_deals(cx, other, screen);
	// The rows of a list of what can be traded that its room does not hold.
	let rows_below = |cx: &mut UiCx<'_>, our_side: bool| {
		let mut rows = 0u32;
		let f = form(cx, id);
		for k in 0..F::category_count as usize {
			let open = if our_side {
				f.our_open[k]
			} else {
				f.their_open[k]
			};
			if open == 0 {
				continue;
			}
			rows = rows.wrapping_add(1);
			if f.expanded[k] != 0 {
				let count = if our_side {
					f.our_counts[k]
				} else {
					f.their_counts[k]
				};
				rows = rows.wrapping_add(count as u32);
			}
		}
		let room = if is_multiplayer(cx.gs) && with_person(cx, id) {
			0x193u32.wrapping_sub((radio_height(cx) as u32).wrapping_mul(4)) as i32
		} else {
			0x182
		};
		let height = line_height(cx, surface);
		rows.wrapping_sub(checked_div(room, height, name) as u32) as i32
	};
	let offers_below = |cx: &mut UiCx<'_>, ours: bool| {
		let count = offers(cx, id, ours).count as u32;
		count.wrapping_sub(table_rows(cx, surface) as u32) as i32
	};
	// The rows of the deals in force: of each, as many as the side with
	// more.
	let deals_below = |cx: &mut UiCx<'_>| {
		let their_list = deals(cx, other, screen);
		let our_list = deals(cx, screen, other);
		let mut their_deal = if their_list.is_empty() {
			None
		} else {
			Some(0usize)
		};
		let mut our_deal = if our_list.is_empty() {
			None
		} else {
			Some(0usize)
		};
		let mut rows = 0u32;
		while let (Some(their_at), Some(our_at)) = (their_deal, our_deal) {
			let their_count = their_list[their_at][1];
			let our_count = our_list[our_at][1];
			rows = rows.wrapping_add(their_count.max(our_count) as u32);
			// Past the head and its items, or as far as the list goes.
			let past = |at: usize, count: i32, len: usize| {
				let mut at = Some(at);
				let mut k = (count as u32).wrapping_add(1) as i32;
				while k > 0 {
					let Some(here) = at else {
						break;
					};
					at = if here + 1 < len { Some(here + 1) } else { None };
					k -= 1;
				}
				at
			};
			their_deal = past(their_at, their_count, their_list.len());
			our_deal = past(our_at, our_count, our_list.len());
		}
		rows.wrapping_sub(table_rows(cx, surface) as u32) as i32
	};
	let effect = match which {
		F::clear_table_box => {
			came && form(cx, id).mode == 2
				&& trading
				&& (offers(cx, id, false).count != 0 || offers(cx, id, true).count != 0)
		}
		F::new_deal_box => {
			came && form(cx, id).mode == 2 && form(cx, id).trade_state == 2 && any_deals(cx)
		}
		F::active_deals_box => came && form(cx, id).mode == 2 && trading && any_deals(cx),
		F::ours_up_box => came && form(cx, id).first_ours > 0,
		F::ours_down_box => came && form(cx, id).first_ours < rows_below(cx, true),
		F::theirs_up_box => came && !with_person(cx, id) && form(cx, id).first_theirs > 0,
		F::theirs_down_box => {
			came && !with_person(cx, id) && form(cx, id).first_theirs < rows_below(cx, false)
		}
		F::their_offers_up_box => came && form(cx, id).first_their_offer > 0,
		F::their_offers_down_box => {
			came && form(cx, id).first_their_offer < offers_below(cx, false)
		}
		F::our_offers_up_box => {
			let f = form(cx, id);
			came && (if trading {
				f.first_our_offer
			} else {
				f.first_deal
			}) > 0
		}
		F::our_offers_down_box => {
			came && if trading {
				form(cx, id).first_our_offer < offers_below(cx, true)
			} else {
				form(cx, id).first_deal < deals_below(cx)
			}
		}
		F::advisor_head_box | F::advisor_words_box => came && !with_person(cx, id),
		F::accept_box => came && with_person(cx, id),
		F::send_box => {
			if !came {
				return -1;
			}
			with_person(cx, id)
		}
		_ => return -1,
	};
	if effect {
		play_left();
	}
	which
}

/// The Civilopedia's cursor over an item that has an entry.
fn set_cursor(cx: &mut UiCx<'_>, id: WindowId, has_entry: bool) {
	let book_cursor = form(cx, id).book_cursor != 0;
	if book_cursor && !has_entry {
		Window::set_cursor(cx, id, 0x7f00);
		form_mut(cx, id).book_cursor = 0;
	} else if !book_cursor && has_entry {
		let sprite = cx.ui.cursor_sprites[city_cursor_index];
		let (x, y) = (
			cx.ui.cursor_hot_x[city_cursor_index],
			cx.ui.cursor_hot_y[city_cursor_index],
		);
		Window::set_cursor_image(cx, id, Some(sprite), x, y);
		form_mut(cx, id).book_cursor = 1;
	}
}

/// A network game's expression under the mouse, drawn again as it
/// changes.
fn hover_expressions(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
	let radio = cx.ui.round_button_sprites[6];
	let (width, height) = (
		cx.es.sprites[radio].width,
		cx.es.sprites[radio].height as u32,
	);
	let hovered;
	if x >= 0x31c
		&& x < (width as u32).wrapping_add(0x31c) as i32
		&& y < 0x286
		&& y >= 0x280u32.wrapping_sub(height.wrapping_mul(3)) as i32
	{
		hovered = checked_div(
			height
				.wrapping_mul(3)
				.wrapping_add(y as u32)
				.wrapping_sub(0x280) as i32,
			height.wrapping_add(2) as i32,
			name,
		);
	} else if form(cx, id).hovered_expression == -1 {
		return;
	} else {
		hovered = -1;
	}
	form_mut(cx, id).hovered_expression = hovered;
	DiplomacyForm::draw_expressions(cx, id, false);
	form_mut(cx, id).drawn_expressions = 1;
}

impl DiplomacyForm {
	/// The mouse moved (0x0050c190, the vtable's slot 0x6c): what it is over
	/// found anew (a choice, a row of each list, a row of the table, an
	/// expression), the Civilopedia's cursor set over an item that has an
	/// entry where the preferences ask for it, the force feedback's effects
	/// played, and the parts whose row changed drawn again (the whole
	/// screen in a network game).
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let surface = surface_of(id);
		let book_cursor = cx.gs.game.preferences & 0x80000 != 0;
		let (mut redraw_choices, mut redraw_ours, mut redraw_theirs, mut redraw_table) =
			(false, false, false, false);

		let mut list = ListHover::default();
		if book_cursor || feedback_on(cx) {
			list = find_list_hover(cx, id, x, y);
		}
		if book_cursor {
			set_cursor(cx, id, list.has_entry);
		}

		let choice = find_choice(cx, id, x, y);
		if choice != form(cx, id).hovered_choice {
			if form(cx, id).trade_state != 2 && choice != -1 && feedback_on(cx) {
				play_left();
			}
			form_mut(cx, id).hovered_choice = choice;
			redraw_choices = true;
		}

		if form(cx, id).mode == 2 {
			let mut row = -1;
			if (0x319..=0x3de).contains(&x) && y >= 0xe4 && y <= list_bottom(cx, id) {
				let height = line_height(cx, surface);
				row = checked_div(y - 0xe4, height, name);
			}
			if row != form(cx, id).hovered_ours {
				if feedback_on(cx) && row != -1 {
					play_list_effect(cx, id, &list);
				}
				form_mut(cx, id).hovered_ours = row;
				redraw_ours = true;
			}
			row = -1;
			if (0x2c..=0xf1).contains(&x) && (0xe4..=0x266).contains(&y) && !with_person(cx, id) {
				let height = line_height(cx, surface);
				row = checked_div(y - 0xe4, height, name);
			}
			if row != form(cx, id).hovered_theirs {
				if feedback_on(cx) && row != -1 {
					play_list_effect(cx, id, &list);
				}
				form_mut(cx, id).hovered_theirs = row;
				redraw_theirs = true;
			}
			let trade_state = form(cx, id).trade_state;
			if trade_state == 1 {
				redraw_table = hover_offers(cx, id, x, y);
			} else if trade_state == 2 {
				redraw_table = hover_deals(cx, id, x, y);
			}
		}

		let mut which = -1;
		if feedback_on(cx) {
			// The box's id, where the original's frame has it for the search
			// to fill.
			let mut found = 0u32;
			let mut detail = 0u32;
			if region_map_at(&form(cx, id).boxes, x, y, &mut found, &mut detail) != -1 {
				which = box_effect(cx, id, found as i32);
			}
		}

		if with_person(cx, id) && cx.gs.game.is_offline_mp == 0 {
			hover_expressions(cx, id, x, y);
		}

		// A network game draws the whole screen again.
		if is_multiplayer(cx.gs) {
			if redraw_choices || redraw_ours || redraw_theirs || redraw_table {
				dispatch::paint(cx, id);
			}
			form_mut(cx, id).hovered_box = which;
			return;
		}
		if redraw_choices && !with_person(cx, id) {
			DiplomacyForm::draw_our_choices(cx, id);
			form_mut(cx, id).drawn_choices = 1;
		}
		if redraw_ours {
			DiplomacyForm::draw_tradeable_items(cx, id, 2);
			form_mut(cx, id).drawn_ours = 1;
		}
		if redraw_theirs && !with_person(cx, id) {
			DiplomacyForm::draw_tradeable_items(cx, id, 1);
			form_mut(cx, id).drawn_theirs = 1;
		}
		if redraw_table {
			DiplomacyForm::draw_table(cx, id);
			form_mut(cx, id).drawn_table = 1;
		}
		form_mut(cx, id).hovered_box = which;
	}
}
