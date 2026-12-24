//! The diplomacy screen's right click.

use civ3_base::FixedString;
use civ3_base::crt::strings::{read_decimal, write_decimal};
use civ3_base::x86::checked_div;
use civ3_engine::regions::WindowId;
use civ3_engine::ui::map::regions::spot_check;
use civ3_game::net::multiplayer::is_multiplayer;

use crate::civilopedia::Civilopedia;
use crate::diplomacy::diplomacy_window::radio_height;
use crate::diplomacy_form::DiplomacyWindow;
use crate::diplomacy_text::{
	form, form_mut, is_person, line_height, offers, offers_mut, surface_of,
};
use crate::popup::BasePopup;
use crate::popup::popup::popup_form;
use crate::state::UiCx;
use crate::{dispatch, source_literals as ui_literals};
use civ3_base::literals::source as literals;

impl DiplomacyWindow {
	/// A right click (0x0050b830, slot 0x80), then the screen's paint.
	/// While the two trade, on a row of the lists of what can be traded
	/// (ours alone with a person): the Civilopedia at the treaties' concept
	/// for the first three categories and their items, at the resources'
	/// concepts for theirs, at a resource's or a technology's page for its
	/// item. On an offer of gold on the table: a popup asks its amount anew;
	/// none takes the offer off the table, one beyond the side's treasury
	/// (of a lump sum [guess]) is refused, another replaces it, and the
	/// player's choices are made anew.
	pub fn right_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		DiplomacyWindow::right_click_body(cx, id, x, y);
		dispatch::on_redraw(cx, id);
	}

	/// The right click, but for its paint, which every return of the
	/// original's ends with.
	fn right_click_body(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let pedia = cx.ui.civilopedia.id;
		let other = form(cx, id).other;
		let person = is_person(cx, other);
		let trading = |cx: &UiCx<'_>| {
			let form_data = form(cx, id);
			form_data.mode == 2 && form_data.trade_state == 1
		};
		// The rows that `pixels` are, in the screen's font.
		let rows = |cx: &mut UiCx<'_>, pixels: i32| {
			let height = line_height(cx, surface_of(id));
			checked_div(pixels, height, "DiplomacyWindow::right_click")
		};
		let open =
			|cx: &mut UiCx<'_>, key: &[u8]| Civilopedia::view_entry_by_key(cx, pedia, key, true);

		// The lists of what can be traded: ours and theirs, down to where a
		// network game with a person shows the expressions, four radio
		// buttons high.
		let ours = (0x319..=0x3de).contains(&x);
		let bottom = if is_multiplayer(cx.gs) && person {
			0x277u32.wrapping_sub((radio_height(cx) as u32).wrapping_mul(4)) as i32
		} else {
			0x266
		};
		if (ours || (0x2c..=0xf1).contains(&x)) && y >= 0xe4 && y <= bottom {
			if !trading(cx) || (person && !ours) {
				return;
			}
			// The row under the mouse: a category's, or one of its items'
			// where it is expanded. The Civilopedia opens at the treaties'
			// concept for the first three categories, and at the resources'
			// for theirs or at the resource's or the technology's page.
			let first = if ours {
				form(cx, id).first_ours
			} else {
				form(cx, id).first_theirs
			};
			let mut row = first + rows(cx, (y as u32).wrapping_sub(0xe4) as i32);
			for k in 0..DiplomacyWindow::CATEGORY_COUNT {
				let form_data = form(cx, id);
				let is_open = if ours {
					form_data.our_open[k as usize]
				} else {
					form_data.their_open[k as usize]
				};
				if is_open == 0 {
					continue;
				}
				if row == 0 {
					if k < 3 {
						open(cx, ui_literals::STR_GCON_AGREEMENTS);
					} else if k == DiplomacyWindow::STRATEGIC_RESOURCES {
						open(cx, ui_literals::STR_GCON_RESOURCES_STRATEGIC);
					} else if k == DiplomacyWindow::LUXURIES {
						open(cx, ui_literals::STR_GCON_RESOURCES_LUXURY);
					}
					return;
				}
				if form_data.expanded[k as usize] == 0 {
					row -= 1;
					continue;
				}
				let count = if ours {
					form_data.our_counts[k as usize]
				} else {
					form_data.their_counts[k as usize]
				};
				if row > count {
					row = (row as u32).wrapping_sub(1).wrapping_sub(count as u32) as i32;
					continue;
				}
				// The row's item: of those the side has and has not
				// offered. A walk past the category's list finds none.
				let items = form_data.items_of(k).map_or(&[][..], |items| &items[..]);
				let Ok(nth) = usize::try_from(row - 1) else {
					return;
				};
				let bit = if ours { 2 } else { 1 };
				let Some(j) = items
					.iter()
					.enumerate()
					.filter(|(_, item)| {
						let has = if ours { item.ours } else { item.theirs };
						has != 0 && item.offered & bit == 0
					})
					.nth(nth)
					.map(|(j, _)| j as i32)
				else {
					return;
				};
				if k < 3 {
					open(cx, ui_literals::STR_GCON_AGREEMENTS);
				} else if k == DiplomacyWindow::STRATEGIC_RESOURCES
					|| k == DiplomacyWindow::LUXURIES
					|| k == DiplomacyWindow::TECHNOLOGIES
				{
					let kind = if k == DiplomacyWindow::STRATEGIC_RESOURCES {
						3
					} else if k == DiplomacyWindow::LUXURIES {
						2
					} else {
						6
					};
					let entry = Civilopedia::entry_index(cx.ui, pedia, j, kind);
					Civilopedia::view_entry(cx, pedia, entry, true);
				}
				return;
			}
			return;
		}

		// The table: an offer of gold, whose amount a popup asks anew.
		let Some(hit) = spot_check(&form(cx, id).boxes, x, y) else {
			return;
		};
		let id_at = hit.id;
		if id_at != DiplomacyWindow::TABLE_BOX as u32 || !trading(cx) {
			return;
		}
		let in_rows = (0x1cc..=0x21c).contains(&y);
		let theirs = (0x13c..=0x205).contains(&x) && in_rows && !person;
		if !theirs && (!(0x205..=0x2ce).contains(&x) || !in_rows) {
			return;
		}
		let first = if theirs {
			form(cx, id).first_their_offer
		} else {
			form(cx, id).first_our_offer
		};
		let row = rows(cx, (y as u32).wrapping_sub(0x1cc) as i32) + first;
		Self::edit_gold(cx, id, !theirs, row);
	}

	/// Ask again for the amount of an existing offer. The phone table
	/// scrolls independently of the desktop's first visible row.
	pub(crate) fn edit_gold(cx: &mut UiCx<'_>, id: WindowId, ours: bool, row: i32) {
		let popup = popup_form(cx);
		let list = offers(cx, id, ours);
		if row >= list.count {
			return;
		}
		let mut offer = list.head;
		for _ in 0..row {
			let Some(at) = offer else {
				break;
			};
			offer = list.nodes[at].next;
		}
		// A row past the list's nodes holds no offer.
		let Some(offer) = offer else {
			return;
		};
		let item = list.nodes[offer].item;
		if item[0] != DiplomacyWindow::GOLD {
			return;
		}
		let payer = if ours {
			cx.ui.screen_player()
		} else {
			form(cx, id).other
		};
		crate::phone::prepare_gold_prompt(cx, payer, item[1] == 1);
		cx.es.temp_str.chars[0] = 0;
		let mut digits = FixedString::<0x50>::new();
		write_decimal(digits.data_mut(), item[2]);
		cx.es.temp_str.append(digits.view());
		let script = cx.ui.script_path.view().to_vec();
		let amount = cx.es.temp_str.view().to_vec();
		dispatch::start_popup(
			cx,
			popup,
			&script,
			ui_literals::STR_ASKGOLD,
			6,
			Some(&amount),
			0x44,
			None,
		);
		dispatch::calculate_dimensions(cx, popup);
		{
			// In the middle of the 1024 by 768 screen.
			let p = cx.ui.windows.part::<BasePopup>(popup);
			let top = 0x300u32.wrapping_sub(p.height as u32) as i32 / 2;
			let left = 0x400u32.wrapping_sub(p.width as u32) as i32 / 2;
			BasePopup::set_position(cx, popup, left, top);
		}
		if BasePopup::exec(cx, popup, 0, None) != 0 {
			return;
		}
		// The popup's loop can take the offer off the table (a network
		// game's clear by the other side), where the original then writes
		// it after its delete.
		if offers(cx, id, ours).nodes.get(offer).is_none() {
			return;
		}
		let entered = |cx: &UiCx<'_>| read_decimal(cx.es.entered_text[0].view());
		if entered(cx) > 0 {
			// The lump sum [guess: the gold's second item] cannot be more
			// than the side's treasury.
			if item[1] == 1 {
				let leader = &cx.gs.players[payer as usize];
				let treasury = leader.gold_rest + leader.gold_key;
				if entered(cx) > treasury {
					let flags = if is_multiplayer(cx.gs) { 0x4000 } else { 0 };
					dispatch::start_popup(
						cx,
						popup,
						&script,
						literals::STR_NOTENOUGHGOLD,
						-1,
						None,
						flags,
						None,
					);
					BasePopup::exec(cx, popup, 0, None);
					return;
				}
			}
			let amount = entered(cx);
			let node = &mut offers_mut(cx, id, ours).nodes[offer];
			if node.item[2] == amount {
				return;
			}
			node.item[2] = amount;
		} else {
			// No amount: the offer is taken off the table, deleted.
			let sub = offers(cx, id, ours).nodes[offer].item[1];
			let form_data = form_mut(cx, id);
			if let Some(gold) = form_data.item_mut(DiplomacyWindow::GOLD, sub) {
				gold.offered &= !(if ours { Self::BY_US } else { Self::BY_THEM });
			}
			let counts = if ours {
				&mut form_data.our_counts
			} else {
				&mut form_data.their_counts
			};
			counts[DiplomacyWindow::GOLD as usize] += 1;
			offers_mut(cx, id, ours).delete(offer);
		}
		form_mut(cx, id).their_proposal = 0;
		DiplomacyWindow::reset_our_message_choices(cx, id);
	}
}
