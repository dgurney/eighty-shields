//! The diplomacy screen's answer to the mouse's moves.

use civ3_base::x86::checked_div;
use civ3_engine::regions::WindowId;
use civ3_game::game::Game;
use civ3_game::net::multiplayer::is_multiplayer;

use crate::diplomacy::diplomacy_window::radio_height;
use crate::diplomacy_form::DiplomacyWindow;
use crate::diplomacy_text::{
	choice_rows, form, form_mut, items_of, line_height, offers, surface_of, table_shift,
	with_person,
};
use crate::dispatch;
use crate::engine::form::Window;
use crate::state::UiCx;

const NAME: &str = "diplomacy_form_mouse_move";
/// The Civilopedia's cursor among the screen's cursors.
const CITY_CURSOR_INDEX: usize = 13;

/// Where the lists of what can be traded end: higher in a network game
/// with a person, over the expressions.
fn list_bottom(cx: &UiCx<'_>, id: WindowId) -> i32 {
	if is_multiplayer(cx.gs) && with_person(cx, id) {
		0x277u32.wrapping_sub((radio_height(cx) as u32).wrapping_mul(4)) as i32
	} else {
		0x266
	}
}

/// What the mouse is over in a list of what can be traded.
#[derive(Clone, Copy, Default)]
struct ListHover {
	/// 11 past the last row, none where the mouse is over no list
	category: Option<i32>,
	/// its place among the category's items shown, none on the category's
	/// own row
	item: Option<i32>,
	/// the list is ours, not theirs
	ours: bool,
	/// the Civilopedia has an entry for it
	has_entry: bool,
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
	let form_data = form(cx, id);
	if form_data.mode != 2 || form_data.trade_state != 1 {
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
	let mut row = (checked_div(y - 0xe4, height, NAME) as u32).wrapping_add(first as u32);
	let form_data = form(cx, id);
	for k in 0..DiplomacyWindow::CATEGORY_COUNT {
		let open = if over_ours {
			form_data.our_open[k as usize]
		} else {
			form_data.their_open[k as usize]
		};
		if open == 0 {
			continue;
		}
		if row == 0 {
			hover.category = Some(k);
			hover.has_entry = k < DiplomacyWindow::MAPS
				|| k == DiplomacyWindow::STRATEGIC_RESOURCES
				|| k == DiplomacyWindow::LUXURIES;
			return hover;
		}
		if form_data.expanded[k as usize] == 0 {
			row = row.wrapping_sub(1);
			continue;
		}
		let count = if over_ours {
			form_data.our_counts[k as usize]
		} else {
			form_data.their_counts[k as usize]
		};
		if row as i32 <= count {
			// The original finds the item by walking the category's items
			// that are shown, which the count says are there.
			hover.category = Some(k);
			hover.item = Some(row.wrapping_sub(1) as i32);
			hover.has_entry = k < DiplomacyWindow::MAPS
				|| k == DiplomacyWindow::STRATEGIC_RESOURCES
				|| k == DiplomacyWindow::LUXURIES
				|| k == DiplomacyWindow::TECHNOLOGIES;
			return hover;
		}
		row = row.wrapping_sub(1u32.wrapping_add(count as u32));
	}
	hover.category = Some(DiplomacyWindow::CATEGORY_COUNT);
	hover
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
	if y > shift
		.wrapping_add(lh(cx).wrapping_mul(12))
		.wrapping_add(0x15e) as i32
	{
		return -1;
	}
	let offset = (y as u32)
		.wrapping_sub(lh(cx).wrapping_mul(3))
		.wrapping_sub(shift)
		.wrapping_sub(0x15e);
	let height = line_height(cx, surface);
	let row = checked_div(offset as i32, height, NAME);
	// From the last choice up, the first that starts at or above the row.
	let mut start = choice_rows(cx, id, NAME) as u32;
	for choice in form(cx, id).our_choices.items().iter().rev() {
		if row >= start as i32 {
			break;
		}
		start = start.wrapping_sub(choice[2] as u32);
	}
	if row < start as i32 {
		return -1;
	}
	if row < choice_rows(cx, id, NAME) {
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
		checked_div(y - 0x1cc, height, NAME)
	};
	// Whether the row the mouse came to holds a treaty; the effect, unless
	// the mouse was on the treaty's row of the other side. The original
	// takes the row's offer from the list's start, whatever its first row
	// shown; a row past the list's nodes binds nothing.
	let treaty = |cx: &UiCx<'_>, ours: bool, row: i32, was: i32, _across: i32| {
		let list = offers(cx, id, ours);
		if row == was || row <= -1 || row >= list.count {
			return false;
		}
		let Some(&[kind, _, _]) = items_of(list).get(row as usize) else {
			return false;
		};
		let binds_both = kind == DiplomacyWindow::TREATIES
			|| kind == DiplomacyWindow::ALLIANCES
			|| kind == DiplomacyWindow::EMBARGOES;
		binds_both
	};
	let their_row = row_at(cx, 0x13c, 0x205);
	let (was_theirs, was_ours) = {
		let form_data = form(cx, id);
		(form_data.hovered_their_offer, form_data.hovered_our_offer)
	};
	let theirs_binds = treaty(cx, false, their_row, was_theirs, was_ours);
	let our_row = row_at(cx, 0x205, 0x2ce);
	let ours_binds = treaty(cx, true, our_row, was_ours, was_theirs);
	let mutual = theirs_binds || ours_binds;
	let form_data = form_mut(cx, id);
	let changed =
		form_data.hovered_their_offer != their_row || form_data.hovered_our_offer != our_row;
	form_data.hovered_their_offer = if mutual && their_row == -1 && our_row != -1 {
		our_row
	} else {
		their_row
	};
	form_data.hovered_our_offer = if mutual && their_row != -1 && our_row == -1 {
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
	let row = if (0x13c..=0x2ce).contains(&x) && (0x1cc..=0x21c).contains(&y) {
		let height = line_height(cx, surface);
		checked_div(y - 0x1cc, height, NAME)
	} else {
		-1
	};
	if row == form(cx, id).hovered_our_offer {
		return false;
	}
	let form_data = form_mut(cx, id);
	form_data.hovered_their_offer = row;
	form_data.hovered_our_offer = row;
	true
}

/// The Civilopedia's cursor over an item that has an entry.
fn set_cursor(cx: &mut UiCx<'_>, id: WindowId, has_entry: bool) {
	let book_cursor = form(cx, id).book_cursor != 0;
	if book_cursor && !has_entry {
		Window::set_cursor(cx, id, Window::ARROW_CURSOR);
		form_mut(cx, id).book_cursor = 0;
	} else if !book_cursor && has_entry {
		let sprite = cx.ui.cursor_sprites[CITY_CURSOR_INDEX];
		let (x, y) = (
			cx.ui.cursor_hot_x[CITY_CURSOR_INDEX],
			cx.ui.cursor_hot_y[CITY_CURSOR_INDEX],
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
	let hovered = if x >= 0x31c
		&& x < (width as u32).wrapping_add(0x31c) as i32
		&& y < 0x286
		&& y >= 0x280u32.wrapping_sub(height.wrapping_mul(3)) as i32
	{
		checked_div(
			height
				.wrapping_mul(3)
				.wrapping_add(y as u32)
				.wrapping_sub(0x280) as i32,
			height.wrapping_add(2) as i32,
			NAME,
		)
	} else if form(cx, id).hovered_expression == -1 {
		return;
	} else {
		-1
	};
	form_mut(cx, id).hovered_expression = hovered;
	DiplomacyWindow::draw_civ_head_controls(cx, id, false);
	form_mut(cx, id).drawn_expressions = 1;
}

impl DiplomacyWindow {
	/// The mouse moved (0x0050c190, the vtable's slot 0x6c): what it is over
	/// found anew (a choice, a row of each list, a row of the table, an
	/// expression), the Civilopedia's cursor set over an item that has an
	/// entry where the preferences ask for it, and the parts whose row
	/// changed drawn again (the whole screen in a network game).
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let surface = surface_of(id);
		let book_cursor = cx.gs.game.preferences & Game::CIVILOPEDIA_BOOK_CURSOR != 0;

		if book_cursor {
			let list = find_list_hover(cx, id, x, y);
			set_cursor(cx, id, list.has_entry);
		}

		let choice = find_choice(cx, id, x, y);
		let redraw_choices = choice != form(cx, id).hovered_choice;
		if redraw_choices {
			form_mut(cx, id).hovered_choice = choice;
		}

		let (redraw_ours, redraw_theirs, redraw_table) = if form(cx, id).mode == 2 {
			// A list's row under the mouse, or -1 where it is not over it.
			let row_at = |cx: &mut UiCx<'_>, over: bool| {
				if over {
					let height = line_height(cx, surface);
					checked_div(y - 0xe4, height, NAME)
				} else {
					-1
				}
			};
			let over_ours = (0x319..=0x3de).contains(&x) && y >= 0xe4 && y <= list_bottom(cx, id);
			let row = row_at(cx, over_ours);
			let redraw_ours = row != form(cx, id).hovered_ours;
			if redraw_ours {
				form_mut(cx, id).hovered_ours = row;
			}
			let over_theirs =
				(0x2c..=0xf1).contains(&x) && (0xe4..=0x266).contains(&y) && !with_person(cx, id);
			let row = row_at(cx, over_theirs);
			let redraw_theirs = row != form(cx, id).hovered_theirs;
			if redraw_theirs {
				form_mut(cx, id).hovered_theirs = row;
			}
			let redraw_table = match form(cx, id).trade_state {
				1 => hover_offers(cx, id, x, y),
				2 => hover_deals(cx, id, x, y),
				_ => false,
			};
			(redraw_ours, redraw_theirs, redraw_table)
		} else {
			(false, false, false)
		};

		if with_person(cx, id) && cx.gs.game.is_offline_mp == 0 {
			hover_expressions(cx, id, x, y);
		}

		// A network game draws the whole screen again.
		if is_multiplayer(cx.gs) {
			if redraw_choices || redraw_ours || redraw_theirs || redraw_table {
				dispatch::on_redraw(cx, id);
			}
			form_mut(cx, id).hovered_box = -1;
			return;
		}
		if redraw_choices && !with_person(cx, id) {
			DiplomacyWindow::draw_user_dialog(cx, id);
			form_mut(cx, id).drawn_choices = 1;
		}
		if redraw_ours {
			DiplomacyWindow::draw_trade_boxes(cx, id, true);
			form_mut(cx, id).drawn_ours = 1;
		}
		if redraw_theirs && !with_person(cx, id) {
			DiplomacyWindow::draw_trade_boxes(cx, id, false);
			form_mut(cx, id).drawn_theirs = 1;
		}
		if redraw_table {
			DiplomacyWindow::draw_table(cx, id);
			form_mut(cx, id).drawn_table = 1;
		}
		form_mut(cx, id).hovered_box = -1;
	}
}
