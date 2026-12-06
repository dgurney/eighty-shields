//! The diplomacy screen's right click.

use civ3_base::FixedString;
use civ3_base::crt::strings::{read_decimal, write_decimal};
use civ3_base::x86::divide_error;
use civ3_engine::regions::WindowId;
use civ3_engine::ui::map::regions::region_map_at;
use civ3_game::net::multiplayer::is_multiplayer;

use crate::civilopedia::Civilopedia;
use crate::diplomacy::diplomacy_window::radio_height;
use crate::diplomacy_form::DiplomacyForm;
use crate::diplomacy_text::{
	form, form_mut, is_person, line_height, offers, offers_mut, surface_of,
};
use crate::popup::Popup;
use crate::popup::popup::get_popup_form;
use crate::state::UiCx;
use crate::{dispatch, source_literals as ui_literals};
use civ3_base::literals::source as literals;

impl DiplomacyForm {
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
		DiplomacyForm::right_click_body(cx, id, x, y);
		dispatch::paint(cx, id);
	}

	/// The right click, but for its paint, which every return of the
	/// original's ends with.
	fn right_click_body(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let popup = get_popup_form(cx);
		let pedia = cx.ui.civilopedia.id;
		let other = form(cx, id).other;
		let person = is_person(cx, other);
		let trading = |cx: &UiCx<'_>| {
			let f = form(cx, id);
			f.mode == 2 && f.trade_state == 1
		};
		// The rows that `pixels` are, in the screen's font.
		let rows = |cx: &mut UiCx<'_>, pixels: i32| {
			let height = line_height(cx, surface_of(id));
			if height == 0 || (height == -1 && pixels == i32::MIN) {
				divide_error("DiplomacyForm::right_click");
			}
			pixels / height
		};
		let open = |cx: &mut UiCx<'_>, key: &[u8]| Civilopedia::open_entry(cx, pedia, key, 1);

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
			for k in 0..DiplomacyForm::category_count {
				let f = form(cx, id);
				let is_open = if ours {
					f.our_open[k as usize]
				} else {
					f.their_open[k as usize]
				};
				if is_open == 0 {
					continue;
				}
				if row == 0 {
					if k < 3 {
						open(cx, ui_literals::str_gcon_agreements.get());
					} else if k == DiplomacyForm::strategic_resources {
						open(cx, ui_literals::str_gcon_resources_strategic.get());
					} else if k == DiplomacyForm::luxuries {
						open(cx, ui_literals::str_gcon_resources_luxury.get());
					}
					return;
				}
				if f.expanded[k as usize] == 0 {
					row -= 1;
					continue;
				}
				let count = if ours {
					f.our_counts[k as usize]
				} else {
					f.their_counts[k as usize]
				};
				if row > count {
					row = (row as u32).wrapping_sub(1).wrapping_sub(count as u32) as i32;
					continue;
				}
				// The row's item: of those the side has and has not
				// offered. A walk past the category's list finds none.
				let items = f.items_of(k).map_or(&[][..], |items| &items[..]);
				let mut shown = 0;
				let mut found = None;
				for (j, item) in items.iter().enumerate() {
					let has = if ours { item.ours } else { item.theirs };
					let bit = if ours { 2 } else { 1 };
					if has == 0 || item.offered & bit != 0 {
						continue;
					}
					if shown == row - 1 {
						found = Some(j as i32);
						break;
					}
					shown += 1;
				}
				let Some(j) = found else {
					return;
				};
				if k < 3 {
					open(cx, ui_literals::str_gcon_agreements.get());
				} else if k == DiplomacyForm::strategic_resources
					|| k == DiplomacyForm::luxuries
					|| k == DiplomacyForm::technologies
				{
					let kind = if k == DiplomacyForm::strategic_resources {
						3
					} else if k == DiplomacyForm::luxuries {
						2
					} else {
						6
					};
					let entry = Civilopedia::linked_entry(cx.ui, pedia, j, kind);
					Civilopedia::show_entry(cx, pedia, entry, 1);
				}
				return;
			}
			return;
		}

		// The table: an offer of gold, whose amount a popup asks anew.
		let mut id_at = 0u32;
		let mut detail = 0u32;
		if region_map_at(&form(cx, id).boxes, x, y, &mut id_at, &mut detail) == -1 {
			return;
		}
		if id_at != DiplomacyForm::table_box as u32 || !trading(cx) {
			return;
		}
		let in_rows = (0x1cc..=0x21c).contains(&y);
		let theirs = (0x13c..=0x205).contains(&x) && in_rows && !person;
		if !theirs && !((0x205..=0x2ce).contains(&x) && in_rows) {
			return;
		}
		let side = !theirs;
		let first = if theirs {
			form(cx, id).first_their_offer
		} else {
			form(cx, id).first_our_offer
		};
		let row = rows(cx, (y as u32).wrapping_sub(0x1cc) as i32) + first;
		let list = offers(cx, id, side);
		if row >= list.count {
			return;
		}
		let mut offer = list.head;
		let mut k = row;
		while k > 0 {
			if let Some(at) = offer {
				offer = list.nodes[at].next;
			}
			k -= 1;
		}
		// A row past the list's nodes holds no offer.
		let Some(offer) = offer else {
			return;
		};
		let item = list.nodes[offer].item;
		if item[0] != DiplomacyForm::gold {
			return;
		}
		cx.es.temp_str.chars[0] = 0;
		let mut digits = FixedString::<0x50>::new();
		write_decimal(digits.data_mut(), item[2]);
		cx.es.temp_str.append(digits.view());
		let script = cx.ui.script_path.view().to_vec();
		let amount = cx.es.temp_str.view().to_vec();
		dispatch::set_script_text(
			cx,
			popup,
			&script,
			ui_literals::str_askgold.get(),
			6,
			Some(&amount),
			0x44,
			None,
		);
		dispatch::prepare_to_show(cx, popup);
		{
			// In the middle of the 1024 by 768 screen.
			let p = cx.ui.windows.part::<Popup>(popup);
			let top = 0x300u32.wrapping_sub(p.height as u32) as i32 / 2;
			let left = 0x400u32.wrapping_sub(p.width as u32) as i32 / 2;
			Popup::set_position(cx, popup, left, top);
		}
		if Popup::show(cx, popup, 0, None) as u32 != 0 {
			return;
		}
		// The popup's loop can take the offer off the table (a network
		// game's clear by the other side), where the original then writes
		// it after its delete.
		if offers(cx, id, side).nodes.get(offer).is_none() {
			return;
		}
		let entered = |cx: &UiCx<'_>| read_decimal(cx.es.entered_text[0].view());
		if entered(cx) > 0 {
			// The lump sum [guess: the gold's second item] cannot be more
			// than the side's treasury.
			if item[1] == 1 {
				let payer = if theirs {
					form(cx, id).other
				} else {
					cx.ui.screen_player()
				};
				let p = &cx.gs.players[payer as usize];
				let treasury = p.gold_rest + p.gold_key;
				if entered(cx) > treasury {
					let flags = if is_multiplayer(cx.gs) { 0x4000 } else { 0 };
					dispatch::set_script_text(
						cx,
						popup,
						&script,
						literals::str_notenoughgold.get(),
						-1,
						None,
						flags,
						None,
					);
					Popup::show(cx, popup, 0, None);
					return;
				}
			}
			let amount = entered(cx);
			let node = &mut offers_mut(cx, id, side).nodes[offer];
			if node.item[2] == amount {
				return;
			}
			node.item[2] = amount;
		} else {
			// No amount: the offer is taken off the table, deleted.
			let sub = offers(cx, id, side).nodes[offer].item[1];
			let f = form_mut(cx, id);
			if let Some(gold) = f.item_mut(DiplomacyForm::gold, sub) {
				gold.offered &= !(if theirs { 1 } else { 2 });
			}
			let counts = if theirs {
				&mut f.their_counts
			} else {
				&mut f.our_counts
			};
			counts[DiplomacyForm::gold as usize] += 1;
			offers_mut(cx, id, side).remove(offer);
		}
		form_mut(cx, id).their_proposal = 0;
		DiplomacyForm::reset_our_message_choices(cx, id);
	}
}
