//! A city's draft and hurry: whether it can draft a citizen and the draft
//! itself, and the rush of its order, which asks the player first and pays
//! in citizens or gold as the government's hurrying says.

use civ3_base::string;
use civ3_base::x86::checked_div;
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};

use crate::biq::government::Government;
use crate::city::{CitizenRef, City, CityRef};
use crate::interface::{Popup, PopupEnd, PopupKind};
use crate::net::multiplayer::is_multiplayer;
use crate::player::Player;
use crate::player::player_economy::split_treasury;
use crate::state::{Cx, GameState, player, scenario};

string!(str_hurry_cannot = b"HURRY_CANNOT");
string!(str_hurry_civil_disorder = b"HURRY_CIVIL_DISORDER");
string!(str_hurry_gold = b"HURRY_GOLD");
string!(str_hurry_not_enough_gold = b"HURRY_NOT_ENOUGH_GOLD");
string!(str_hurry_not_enough_people = b"HURRY_NOT_ENOUGH_PEOPLE");
string!(str_hurry_not_necessary = b"HURRY_NOT_NECESSARY");
string!(str_hurry_people = b"HURRY_PEOPLE");
string!(str_hurry_resistance = b"HURRY_RESISTANCE");
string!(str_hurry_unavailable = b"HURRY_UNAVAILABLE");

const none: u32 = 0xFFFF_FFFF;
// The tech flag that allows the draft [what: not known], and the flag of a
// popup's text in a network game [guess: not modal].
const allows_draft: u32 = 0x10;
const network_text: u32 = 0x4000;
// What hurry_price prices: gold or citizens.
const price_gold: u32 = 0;
const price_citizens: u32 = 1;
// popup_show's answer to the question of the rush's price that declines it.
const declined: i32 = 1;
// The status bit that a rush paid sets [what reads it: not known].
const hurried: u32 = 0x10;

fn owner_of(gs: &GameState, city: CityRef) -> i32 {
	i32::from(gs.cities[city].owner)
}

fn race_of(gs: &GameState, city: CityRef) -> i32 {
	player(gs, u32::from(gs.cities[city].owner)).race
}

fn government(gs: &GameState, city: CityRef) -> &Government {
	scenario::government(gs, player(gs, u32::from(gs.cities[city].owner)).government)
}

fn on_screen(cx: &Cx<'_>, city: CityRef) -> bool {
	owner_of(cx.gs, city) == cx.ui.screen_player()
}

/// The citizens that `shields` take, rounded up.
fn citizens_for(gs: &GameState, shields: i32, function: &str) -> i32 {
	let per = gs.scenario.rules.citizen_value_in_shields;
	let n = checked_div(shields, per, function);
	if n * per < shields { n + 1 } else { n }
}

fn resisting(gs: &GameState, city: CityRef) -> i32 {
	City::resisting_citizens(gs, city, -1)
}

fn best_draftee(gs: &mut GameState, city: CityRef) -> i32 {
	City::best_defender(gs, city, 1, 0)
}

/// The order's name as the hurry's messages' first text parameter: an
/// improvement's or a unit type's, none for another type.
fn name_order(cx: &mut Cx<'_>, r#type: i32, id: i32) {
	let name = if r#type == City::improvement {
		scenario::building(cx.gs, id).name.view().to_vec()
	} else if r#type == City::unit {
		scenario::unit_type(cx.gs, id).name.view().to_vec()
	} else {
		return;
	};
	text_param_string(cx.es, 0, &name, none as i32, none as i32);
}

/// The cost of the order of a type by its owner, `other` for one of no
/// known type.
fn cost_of(gs: &mut GameState, city: CityRef, r#type: i32, id: i32, other: i32) -> i32 {
	let owner = owner_of(gs, city);
	match r#type {
		City::nothing => 0,
		City::improvement => Player::improvement_cost(gs, owner, id, false),
		City::unit => Player::unit_cost(gs, owner, id, false),
		_ => other,
	}
}

impl City {
	/// Whether the city can draft: not in disorder, with no citizen
	/// resisting, a tech of the draft's flag known, past a town's size, with
	/// a citizen of the owner's race and a draftable unit it can build;
	/// `citizen` (or none) of the owner's race; the government's draft limit
	/// above the citizens drafted.
	pub fn can_draft(gs: &mut GameState, city: CityRef, citizen: Option<CitizenRef>) -> bool {
		if gs.cities[city].status & City::civil_disorder == City::civil_disorder {
			return false;
		}
		if resisting(gs, city) != 0 {
			return false;
		}
		if !Player::knows_tech_with_flags(gs, owner_of(gs, city), allows_draft) {
			return false;
		}
		let size = gs.cities[city].population.size;
		let levels = gs.scenario.rules.city_level_max_size;
		if size <= levels[1] && size <= levels[0] {
			return false;
		}
		let race = race_of(gs, city);
		if City::count_citizens_of_race(gs, city, race) <= 0 {
			return false;
		}
		if best_draftee(gs, city) == -1 {
			return false;
		}
		if let Some(z) = citizen
			&& gs.citizens[z].race != race_of(gs, city)
		{
			return false;
		}
		let limit = government(gs, city).draft_limit;
		limit != 0 && gs.cities[city].draft_count < limit
	}

	/// A conscript of the best draftable type made on the city, a citizen of
	/// the owner's race taken for it, the draft counted and its unhappiness
	/// added; true if it made a unit.
	pub fn draft(cx: &mut Cx<'_>, city: CityRef) -> bool {
		if !City::can_draft(cx.gs, city, None) {
			return false;
		}
		let r#type = best_draftee(cx.gs, city);
		if r#type == -1 {
			return false;
		}
		let c = &cx.gs.cities[city];
		let (owner, x, y) = (i32::from(c.owner), i32::from(c.x), i32::from(c.y));
		let Some(u) = Player::spawn_unit(
			cx,
			owner,
			r#type,
			x,
			y,
			none as i32,
			none as i32,
			0,
			0,
			none as i32,
		) else {
			return false;
		};
		cx.gs.units[u].experience = 0;
		let penalty = cx.gs.scenario.rules.draft_turn_penalty;
		let c = &mut cx.gs.cities[city];
		c.draft_count += 1;
		c.draft_unhappy_turns += penalty;
		let race = race_of(cx.gs, city);
		City::remove_population(cx, city, 1, race, false);
		cx.ui.city_drafted(cx.gs, cx.es);
		true
	}

	/// The AI's price of a rush: `n` (gold for kind 0, citizens for 1), as it
	/// is for a person's player and for less than 2 gold or 1 citizen; else
	/// scaled by `reason`'s factor (2 for 1, 1 for 2, 4 for 3 and 7, 5 for 4
	/// and 5, 3 otherwise) over the game's difficulty plus 3, toward 0, but
	/// never above `n`, and at least a citizen of a positive `n`.
	pub fn hurry_price(gs: &mut GameState, city: CityRef, n: i32, kind: i32, reason: i32) -> i32 {
		let id = player(gs, u32::from(gs.cities[city].owner)).id;
		if gs.game.human_players & (1u32 << (id as u32 & 31)) != 0 {
			return n;
		}
		if kind == price_citizens as i32 {
			if n < 1 {
				return n;
			}
		} else if kind == price_gold as i32 && n < 2 {
			return n;
		}
		let factor = match reason {
			1 => 2,
			2 => 1,
			3 | 7 => 4,
			4 | 5 => 5,
			_ => 3,
		};
		let scaled = checked_div(factor * n, gs.game.difficulty + 3, "City::hurry_price");
		if scaled >= n {
			return n;
		}
		if scaled < 1 && kind == price_citizens as i32 {
			return if n > 0 { 1 } else { 0 };
		}
		scaled
	}

	/// The citizens that rushing its order takes, the AI's price by `reason`
	/// (hurry_price): of the shields left, a citizen each
	/// citizen_value_in_shields of them, twice for an order with none yet.
	/// The cost of an order of no known type, which nothing sets, is
	/// `reason`, the original's slot there.
	pub fn hurry_citizens(gs: &mut GameState, city: CityRef, reason: i32) -> i32 {
		let order = gs.cities[city].order;
		let cost = cost_of(gs, city, order.r#type, order.id, reason);
		let toward = |gs: &GameState| {
			let c = &gs.cities[city];
			let extra = if c.order.r#type == City::improvement {
				c.extra_shields
			} else {
				0
			};
			(extra + c.shields).max(0)
		};
		let left = cost - toward(gs);
		if left < 1 {
			return 0;
		}
		let mut n = citizens_for(gs, left, "city_hurry_citizens");
		if toward(gs) == 0 {
			n *= 2;
		}
		City::hurry_price(gs, city, n, price_citizens as i32, reason)
	}

	/// Whether the city can rush its order, and for the screen's player
	/// whether it will: not in disorder, with no citizen resisting, and no
	/// improvement that is not plain (a wonder [likely]); then by the
	/// government's hurrying, a price of the shields left (twice for an order
	/// with none yet, the AI's by `reason`: hurry_price) that the city's half
	/// size or the treasury covers. The screen's player is told why not, or
	/// asked to pay. Its two questions are game popups of the frame, as the
	/// original's.
	pub fn can_hurry(cx: &mut Cx<'_>, city: CityRef, reason: i32) -> bool {
		let mut form = Popup::new(cx, PopupKind::shared);
		let can = can_hurry(cx, &mut form, city, reason);
		form.release(cx);
		can
	}

	/// The rush paid, by the government's hurrying: in citizens (the AI's
	/// price by `reason`, hurry_price), unless they are more than half its
	/// size, which the screen's player is told; or in gold, the treasury no
	/// lower than 0 and split anew. Either way its status bit 4 is set, its
	/// shields become its order's cost, and the screen's player's map is
	/// redrawn. Citizens leave the city's turns of unhappiness from rushing a
	/// penalty each. get_order writes the order's id over the argument, as
	/// the original's.
	pub fn pay_hurry(cx: &mut Cx<'_>, city: CityRef, reason: i32) {
		let mut arg = reason;
		let hurrying = government(cx.gs, city).hurrying;
		if hurrying != Government::forced_labor && hurrying != Government::paid {
			return;
		}
		// The order's type into a local and its id into the argument; the
		// shields become its cost by its type (its id for a type of no cost)
		// or the order's cost, the lower.
		let finish = |gs: &mut GameState, arg: &mut i32| {
			let mut type_at = 0;
			gs.cities[city].status |= hurried;
			gs.cities[city].get_order(Some(&mut type_at), Some(arg));
			let (r#type, id) = (type_at, *arg);
			let cost = cost_of(gs, city, r#type, id, id);
			let order_cost = City::order_cost(gs, city);
			gs.cities[city].shields = if cost < order_cost {
				cost
			} else {
				City::order_cost(gs, city)
			};
		};
		if hurrying == Government::forced_labor {
			let cost = City::order_cost(cx.gs, city);
			let left = cost - cx.gs.cities[city].shields_toward_order();
			let mut n = 0;
			if left >= 1 {
				n = citizens_for(cx.gs, left, "city_pay_hurry");
				if cx.gs.cities[city].shields_toward_order() == 0 {
					n *= 2;
				}
				n = City::hurry_price(cx.gs, city, n, price_citizens as i32, reason);
			}
			if n > cx.gs.cities[city].population.size / 2 {
				if !on_screen(cx, city) {
					return;
				}
				let mut form = Popup::new(cx, PopupKind::shared);
				text_param_int(cx.es, 0, n);
				let flags = if is_multiplayer(cx.gs) {
					network_text
				} else {
					0
				};
				form.text(
					cx,
					str_hurry_not_enough_people.get(),
					none as i32,
					None,
					flags,
				);
				form.show(cx);
				form.release(cx);
				return;
			}
			finish(cx.gs, &mut arg);
			let penalty = cx.gs.scenario.rules.hurry_turn_penalty;
			cx.gs.cities[city].rush_unhappy_turns += penalty * n;
			City::remove_population(cx, city, n, -1, true);
		} else {
			let toward = {
				let c = &mut cx.gs.cities[city];
				(c.order_extra_shields() + c.shields).max(0)
			};
			let left = City::order_cost(cx.gs, city) - toward;
			let mut gold = 0;
			if left >= 1 {
				gold = cx.gs.scenario.rules.shield_value_in_gold * left;
				if cx.gs.cities[city].shields_toward_order() == 0 {
					gold *= 2;
				}
				gold = City::hurry_price(cx.gs, city, gold, price_gold as i32, reason);
			}
			finish(cx.gs, &mut arg);
			let owner = owner_of(cx.gs, city);
			let p = &mut cx.gs.players[owner as usize];
			let total = p.gold_rest + p.gold_key - gold;
			split_treasury(&mut p.gold_key, &mut p.gold_rest, total);
		}
		if on_screen(cx, city) {
			cx.ui.redraw_map();
		}
	}

	/// The rush where the city can: sent to the other players in a network
	/// game, else paid (pay_hurry).
	pub fn hurry(cx: &mut Cx<'_>, city: CityRef, reason: i32) {
		if !City::can_hurry(cx, city, reason) {
			return;
		}
		if is_multiplayer(cx.gs) {
			let id = cx.gs.cities[city].id;
			cx.ui.send_hurry(cx.gs, cx.es, id, reason);
		} else {
			City::pay_hurry(cx, city, reason);
		}
	}
}

/// The body of can_hurry, with the game's popup form it tells on.
fn can_hurry(cx: &mut Cx<'_>, form: &mut Popup, city: CityRef, reason: i32) -> bool {
	let (mut r#type, mut id) = (0, 0);
	let (mut shown_type, mut shown_id) = (0, 0);
	let flags = |gs: &GameState| if is_multiplayer(gs) { network_text } else { 0 };
	// A message on the game's popup form.
	let tell = |cx: &mut Cx<'_>, form: &mut Popup, key: &[u8]| {
		let f = flags(cx.gs);
		form.text(cx, key, none as i32, None, f);
		form.show(cx);
	};
	let shields = |gs: &mut GameState| {
		let c = &mut gs.cities[city];
		(c.order_extra_shields() + c.shields).max(0)
	};
	if cx.gs.cities[city].status & City::civil_disorder == City::civil_disorder {
		if on_screen(cx, city) {
			tell(cx, form, str_hurry_civil_disorder.get());
		}
		return false;
	}
	if resisting(cx.gs, city) > 0 {
		if on_screen(cx, city) {
			tell(cx, form, str_hurry_resistance.get());
		}
		return false;
	}
	cx.gs.cities[city].get_order(Some(&mut r#type), Some(&mut id));
	if r#type == City::improvement
		&& !Player::improvement_is_plain(cx.gs, owner_of(cx.gs, city), id)
	{
		if !on_screen(cx, city) {
			return false;
		}
		cx.gs.cities[city].get_order(Some(&mut shown_type), Some(&mut shown_id));
		name_order(cx, shown_type, shown_id);
		tell(cx, form, str_hurry_cannot.get());
		return false;
	}
	// Asks the screen's player to pay `price`: true unless declined.
	let ask = |cx: &mut Cx<'_>, key: &[u8], price: i32, end: PopupEnd| {
		let order = cx.gs.cities[city].order;
		name_order(cx, order.r#type, order.id);
		let mut popup = Popup::new(cx, PopupKind::own);
		text_param_int(cx.es, 0, price);
		popup.text(cx, key, none as i32, None, 0);
		let yes = popup.show(cx) != declined;
		popup.end(cx, end);
		popup.release(cx);
		yes
	};
	match government(cx.gs, city).hurrying {
		Government::no_hurrying => {
			if on_screen(cx, city) {
				tell(cx, form, str_hurry_unavailable.get());
			}
			false
		}
		Government::forced_labor => {
			let toward = shields(cx.gs);
			let left = City::order_cost(cx.gs, city) - toward;
			let mut n = 0;
			if left >= 1 {
				n = citizens_for(cx.gs, left, "city_can_hurry");
				if cx.gs.cities[city].shields_toward_order() == 0 {
					n *= 2;
				}
				n = City::hurry_price(cx.gs, city, n, price_citizens as i32, reason);
			}
			if n == 0 {
				if on_screen(cx, city) {
					tell(cx, form, str_hurry_not_necessary.get());
				}
				return false;
			}
			if n > cx.gs.cities[city].population.size / 2 {
				if !on_screen(cx, city) {
					return false;
				}
				text_param_int(cx.es, 0, n);
				tell(cx, form, str_hurry_not_enough_people.get());
				return false;
			}
			if !on_screen(cx, city) {
				return true;
			}
			ask(cx, str_hurry_people.get(), n, PopupEnd::destroy)
		}
		Government::paid => {
			let toward = shields(cx.gs);
			let left = City::order_cost(cx.gs, city) - toward;
			let mut gold = 0;
			if left >= 1 {
				gold = cx.gs.scenario.rules.shield_value_in_gold * left;
				if cx.gs.cities[city].shields_toward_order() == 0 {
					gold *= 2;
				}
				gold = City::hurry_price(cx.gs, city, gold, price_gold as i32, reason);
			}
			if gold == 0 {
				if on_screen(cx, city) {
					tell(cx, form, str_hurry_not_necessary.get());
				}
				return false;
			}
			let owner = player(cx.gs, u32::from(cx.gs.cities[city].owner));
			let treasury = owner.gold_rest + owner.gold_key;
			if gold > treasury {
				if !on_screen(cx, city) {
					return false;
				}
				text_param_int(cx.es, 0, gold);
				let f = flags(cx.gs);
				form.text(cx, str_hurry_not_enough_gold.get(), -1, None, f);
				form.show(cx);
				return false;
			}
			if !on_screen(cx, city) {
				return true;
			}
			ask(cx, str_hurry_gold.get(), gold, PopupEnd::destruct)
		}
		_ => false,
	}
}
