//! The diplomacy screen's table in a network game, as the other machine's
//! offers change it. An offer is of a category, a sub (an item's index in
//! the category's items, `items`) and an amount.
//!
//! An item, or a category's count, that the category's lists do not hold is
//! read as unmarked and written nowhere.

use civ3_engine::regions::WindowId;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::{Player, TripleList, TripleNodeRef};

use crate::diplomacy::diplomacy_deal::deal_items;
use crate::diplomacy_form::DiplomacyForm;
use crate::diplomacy_text::{form, form_mut, items_of, offers, offers_mut};
use crate::dispatch;
use crate::state::UiCx;

/// Whether the list holds an offer of the three, as the original walks it
/// (it compares the amount first on some sides; the outcome is the same).
fn holds(list: &TripleList, category: i32, sub: i32, amount: i32) -> bool {
	items_of(list).contains(&[category, sub, amount])
}

/// A category's count of a side, where it is one of the 11.
fn count_mut(f: &mut DiplomacyForm, ours: bool, category: i32) -> Option<&mut i32> {
	let counts = if ours {
		&mut f.our_counts
	} else {
		&mut f.their_counts
	};
	counts.get_mut(usize::try_from(category).ok()?)
}

/// An item's marks of the sides that offer it (TradableItem::offered),
/// where its list holds it.
fn offered(f: &DiplomacyForm, category: i32, sub: i32) -> u32 {
	f.item(category, sub).map_or(0, |item| item.offered)
}

fn set_offered(f: &mut DiplomacyForm, category: i32, sub: i32, mark: impl FnOnce(u32) -> u32) {
	if let Some(item) = f.item_mut(category, sub) {
		item.offered = mark(item.offered);
	}
}

fn mutual(category: i32) -> bool {
	category == DiplomacyForm::TREATIES
		|| category == DiplomacyForm::ALLIANCES
		|| category == DiplomacyForm::EMBARGOES
}

impl DiplomacyForm {
	/// (0x0051b730, DiplomacyForm::offer_mutual) A mutual offer (a treaty, an
	/// alliance, an embargo) put on both sides of the table, unless either
	/// side has it: its item offered by both and counted out of both; for a
	/// treaty, what can be traded assembled anew.
	pub fn offer_mutual(cx: &mut UiCx<'_>, id: WindowId, category: i32, sub: i32, amount: i32) {
		if holds(offers(cx, id, false), category, sub, amount)
			|| holds(offers(cx, id, true), category, sub, amount)
		{
			return;
		}
		offers_mut(cx, id, false).prepend(category, sub, amount);
		offers_mut(cx, id, true).prepend(category, sub, amount);
		let f = form_mut(cx, id);
		set_offered(f, category, sub, |mark| {
			mark | DiplomacyForm::BY_THEM | DiplomacyForm::BY_US
		});
		if let Some(count) = count_mut(f, true, category) {
			*count -= 1;
		}
		if let Some(count) = count_mut(f, false, category) {
			*count -= 1;
		}
		if category == DiplomacyForm::TREATIES {
			DiplomacyForm::assemble_tradable_items(cx, id);
		}
	}

	/// (0x0051b820, DiplomacyForm::offer_one) An offer put on the side of
	/// `from`'s party, ours for the screen player, unless it has it already.
	pub fn offer_one(
		cx: &mut UiCx<'_>,
		id: WindowId,
		category: i32,
		sub: i32,
		amount: i32,
		from: i32,
	) {
		let ours = from == cx.ui.screen_player();
		if holds(offers(cx, id, ours), category, sub, amount) {
			return;
		}
		offers_mut(cx, id, ours).append(category, sub, amount);
		let bit = if ours {
			DiplomacyForm::BY_US
		} else {
			DiplomacyForm::BY_THEM
		};
		let f = form_mut(cx, id);
		set_offered(f, category, sub, |mark| mark | bit);
		if let Some(count) = count_mut(f, ours, category) {
			*count -= 1;
		}
	}

	/// (0x0051b930, DiplomacyForm::withdraw_mutual) A mutual offer taken
	/// off: its item no longer offered and counted back on both sides; peace
	/// (category 0, sub 0) ends the two parties' deals instead
	/// (mp_send_end_deals); else the other side's offers like it and the
	/// offer itself, on `from`'s side, deleted.
	pub fn withdraw_mutual(
		cx: &mut UiCx<'_>,
		id: WindowId,
		category: i32,
		sub: i32,
		offer: TripleNodeRef,
		from: i32,
	) {
		let f = form_mut(cx, id);
		set_offered(f, category, sub, |_| 0);
		if let Some(count) = count_mut(f, true, category) {
			*count += 1;
		}
		if let Some(count) = count_mut(f, false, category) {
			*count += 1;
		}
		if category == DiplomacyForm::TREATIES && sub == 0 {
			let (screen, other) = (cx.ui.screen_player(), form(cx, id).other);
			crate::net::senders::send_end_deals(cx, screen, other);
			return;
		}
		// The other side's offers like it deleted, then the offer, of
		// `from`'s side.
		let ours = from == cx.ui.screen_player();
		let item = offers(cx, id, ours).nodes[offer].item;
		let others = offers_mut(cx, id, !ours);
		let mut node = others.head;
		while let Some(at) = node {
			let next = others.nodes[at].next;
			if others.nodes[at].item == item {
				others.remove(at);
			}
			node = next;
		}
		offers_mut(cx, id, ours).remove(offer);
	}

	/// (0x0051bb60, DiplomacyForm::receive_put) A received offer of `from`
	/// put on the table, then the screen drawn.
	pub fn receive_put(
		cx: &mut UiCx<'_>,
		id: WindowId,
		from: i32,
		category: i32,
		sub: i32,
		amount: i32,
	) {
		if mutual(category) {
			DiplomacyForm::offer_mutual(cx, id, category, sub, amount);
		} else {
			// The side of the party that offers: the other's where the screen
			// player sent it.
			let screen = cx.ui.screen_player();
			let side = if from == screen {
				form(cx, id).other
			} else {
				screen
			};
			DiplomacyForm::offer_one(cx, id, category, sub, amount, side);
		}
		dispatch::paint(cx, id);
	}

	/// (0x0051bc80, DiplomacyForm::receive_clear) The side of `from`'s party
	/// cleared: the other side's offers that it has too deleted and counted
	/// back, its own deleted, its first row reset; then what can be traded
	/// assembled, the choices of what to say reset and the screen drawn.
	pub fn receive_clear(cx: &mut UiCx<'_>, id: WindowId, from: i32) {
		// The screen player's message clears their side, the other's ours:
		// the offers of the side kept that the cleared one has too are taken
		// off it.
		let from_screen = from == cx.ui.screen_player();
		let cleared = !from_screen;
		let kept = from_screen;
		for t in items_of(offers(cx, id, cleared)) {
			let mut node = offers(cx, id, kept).head;
			while let Some(n) = node {
				let item = offers(cx, id, kept).nodes[n].item;
				if item != t {
					node = offers(cx, id, kept).nodes[n].next;
					continue;
				}
				// A category beyond the 11, or none of its items, leaves the
				// node where it is, which the original tests again for ever
				// (0x0051bd64, 0x0051bef8). No game reaches it: an offer's
				// category is one of the 11, whose items the start-up makes.
				// Here the node is passed over.
				if form(cx, id).items_of(item[0]).is_none() {
					node = offers(cx, id, kept).nodes[n].next;
					continue;
				}
				let next = offers(cx, id, kept).nodes[n].next;
				let f = form_mut(cx, id);
				set_offered(f, item[0], item[1], |mark| mark & !DiplomacyForm::BY_US);
				if let Some(count) = count_mut(f, from_screen, item[0]) {
					*count += 1;
				}
				offers_mut(cx, id, kept).remove(n);
				node = next;
			}
		}
		offers_mut(cx, id, cleared).clear();
		let f = form_mut(cx, id);
		if from_screen {
			f.first_their_offer = 0;
		} else {
			f.first_our_offer = 0;
		}
		DiplomacyForm::assemble_tradable_items(cx, id);
		DiplomacyForm::reset_our_message_choices(cx, id);
		dispatch::paint(cx, id);
	}

	/// (0x0051c060, DiplomacyForm::receive_withdraw) The offer at `index` of
	/// the side of `from`'s party taken off, where its item is offered: a
	/// mutual one on both sides, else its item's mark of that side cleared
	/// and counted back.
	pub fn receive_withdraw(
		cx: &mut UiCx<'_>,
		id: WindowId,
		from: i32,
		category: i32,
		sub: i32,
		amount: i32,
		index: i32,
	) {
		let _ = amount;
		let screen = cx.ui.screen_player();
		let from_screen = from == screen;
		// The party whose offer it is, as receive_put's.
		let side = if from_screen {
			form(cx, id).other
		} else {
			screen
		};
		let list = offers(cx, id, !from_screen);
		let mut offer = list.head;
		let mut k = 0;
		while k < index {
			let Some(at) = offer else {
				break;
			};
			offer = list.nodes[at].next;
			k += 1;
		}
		if mutual(category) {
			if let Some(offer) = offer
				&& offered(form(cx, id), category, sub) != 0
			{
				DiplomacyForm::withdraw_mutual(cx, id, category, sub, offer, side);
			}
			return;
		}
		let Some(offer) = offer else {
			return;
		};
		if offered(form(cx, id), category, sub) == 0 {
			return;
		}
		let ours = side == cx.ui.screen_player();
		let bit = if ours {
			DiplomacyForm::BY_US
		} else {
			DiplomacyForm::BY_THEM
		};
		let f = form_mut(cx, id);
		set_offered(f, category, sub, |mark| mark & !bit);
		if let Some(count) = count_mut(f, ours, category) {
			*count += 1;
		}
		offers_mut(cx, id, ours).remove(offer);
	}

	/// (0x0051c300, DiplomacyForm::send_deal) The table sent as the deal
	/// (mp_send_deal, each side's offers in arrays of the frame, of 0x264
	/// items filled with -1) and the other's machine told to clear it
	/// (mp_send_clear_deal).
	pub fn send_deal(cx: &mut UiCx<'_>, id: WindowId) {
		let theirs = deal_items(offers(cx, id, false));
		let ours = deal_items(offers(cx, id, true));
		let other = form(cx, id).other;
		let screen = cx.ui.screen_player();
		crate::net::senders::send_deal(cx, screen, other, &theirs, &ours);
		let other = form(cx, id).other;
		crate::net::senders::send_clear_deal(cx, other);
	}

	/// (0x0051c6b0, DiplomacyForm::clear_deal) The table cleared: the AI's
	/// proposal over, both sides' offers deleted; a meeting ended, its deals
	/// with it (sent to the others in a network game); the first rows
	/// reset, what can be traded assembled and the screen marked drawn.
	pub fn clear_deal(cx: &mut UiCx<'_>, id: WindowId) {
		let f = form_mut(cx, id);
		f.their_proposal = 0;
		let at = f.other as usize;
		f.their_offers[at].clear();
		f.our_offers[at].clear();
		if f.meeting != 0 {
			f.meeting = 0;
			let other = f.other;
			let screen = cx.ui.screen_player();
			if is_multiplayer(cx.gs) {
				crate::net::senders::send_end_deals(cx, screen, other);
			} else {
				Player::end_deal_item(&mut cx.rules(), screen, other, 0, 0, 0);
				let (other, screen) = (form(cx, id).other, cx.ui.screen_player());
				Player::end_deal_item(&mut cx.rules(), other, screen, 0, 0, 0);
			}
		}
		let f = form_mut(cx, id);
		f.first_their_offer = 0;
		f.first_our_offer = 0;
		DiplomacyForm::assemble_tradable_items(cx, id);
		form_mut(cx, id).drawn = 1;
	}
}
