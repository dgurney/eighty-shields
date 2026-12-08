//! A city's draft and hurry: whether it can draft a citizen and the draft
//! itself, and the rush of its order, which asks the player first and pays
//! in citizens or gold as the government's hurrying says.

use civ3_base::x86::{bit, checked_div};
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};

use crate::biq::government::Government;
use crate::city::{CitizenRef, City, CityRef};
use crate::interface::{Popup, PopupEnd, PopupKind};
use crate::net::multiplayer::is_multiplayer;
use crate::player::Player;
use crate::player::player_economy::split_treasury;
use crate::state::{Cx, GameState, player, scenario};

const STR_HURRY_CANNOT: &[u8] = b"HURRY_CANNOT";
const STR_HURRY_CIVIL_DISORDER: &[u8] = b"HURRY_CIVIL_DISORDER";
const STR_HURRY_GOLD: &[u8] = b"HURRY_GOLD";
const STR_HURRY_NOT_ENOUGH_GOLD: &[u8] = b"HURRY_NOT_ENOUGH_GOLD";
const STR_HURRY_NOT_ENOUGH_PEOPLE: &[u8] = b"HURRY_NOT_ENOUGH_PEOPLE";
const STR_HURRY_NOT_NECESSARY: &[u8] = b"HURRY_NOT_NECESSARY";
const STR_HURRY_PEOPLE: &[u8] = b"HURRY_PEOPLE";
const STR_HURRY_RESISTANCE: &[u8] = b"HURRY_RESISTANCE";
const STR_HURRY_UNAVAILABLE: &[u8] = b"HURRY_UNAVAILABLE";

// The tech flag that allows the draft [what: not known], and the flag of a
// popup's text in a network game [guess: not modal].
const ALLOWS_DRAFT: u32 = 0x10;
const NETWORK_TEXT: u32 = 0x4000;
// What hurry_price prices: gold or citizens.
const PRICE_GOLD: i32 = 0;
const PRICE_CITIZENS: i32 = 1;
// popup_show's answer to the question of the rush's price that declines it.
const DECLINED: i32 = 1;
// The status bit that a rush paid sets [what reads it: not known].
const HURRIED: u32 = 0x10;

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
	let name = if r#type == City::IMPROVEMENT {
		scenario::building(cx.gs, id).name.view().to_vec()
	} else if r#type == City::UNIT {
		scenario::unit_type(cx.gs, id).name.view().to_vec()
	} else {
		return;
	};
	text_param_string(cx.es, 0, &name, -1, -1);
}

/// The cost of the order of a type by its owner, `other` for one of no
/// known type.
fn cost_of(gs: &mut GameState, city: CityRef, r#type: i32, id: i32, other: i32) -> i32 {
	let owner = owner_of(gs, city);
	match r#type {
		City::NOTHING => 0,
		City::IMPROVEMENT => Player::improvement_cost(gs, owner, id, false),
		City::UNIT => Player::unit_cost(gs, owner, id, false),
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
		if gs.cities[city].status & City::CIVIL_DISORDER == City::CIVIL_DISORDER {
			return false;
		}
		if resisting(gs, city) != 0 {
			return false;
		}
		if !Player::knows_tech_with_flags(gs, owner_of(gs, city), ALLOWS_DRAFT) {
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
		let Some(u) = Player::spawn_unit(cx, owner, r#type, x, y, -1, -1, 0, 0, -1) else {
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
	pub fn hurry_price(gs: &GameState, city: CityRef, n: i32, kind: i32, reason: i32) -> i32 {
		let id = player(gs, u32::from(gs.cities[city].owner)).id;
		if gs.game.human_players & bit(id) != 0 {
			return n;
		}
		if kind == PRICE_CITIZENS {
			if n < 1 {
				return n;
			}
		} else if kind == PRICE_GOLD && n < 2 {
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
		if scaled < 1 && kind == PRICE_CITIZENS {
			return i32::from(n > 0);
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
		let left = cost - gs.cities[city].shields_toward_order();
		if left < 1 {
			return 0;
		}
		let mut n = citizens_for(gs, left, "city_hurry_citizens");
		if gs.cities[city].shields_toward_order() == 0 {
			n *= 2;
		}
		City::hurry_price(gs, city, n, PRICE_CITIZENS, reason)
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
		let mut form = Popup::new(cx, PopupKind::Shared);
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
	/// penalty each.
	pub fn pay_hurry(cx: &mut Cx<'_>, city: CityRef, reason: i32) {
		let hurrying = government(cx.gs, city).hurrying;
		if hurrying != Government::FORCED_LABOR && hurrying != Government::PAID {
			return;
		}
		// The shields become the order's cost by its type (its id for a type
		// of no cost) or the order's cost, the lower.
		let finish = |gs: &mut GameState| {
			gs.cities[city].status |= HURRIED;
			let order = gs.cities[city].order;
			let cost = cost_of(gs, city, order.r#type, order.id, order.id);
			gs.cities[city].shields = cost.min(City::order_cost(gs, city));
		};
		if hurrying == Government::FORCED_LABOR {
			let cost = City::order_cost(cx.gs, city);
			let left = cost - cx.gs.cities[city].shields_toward_order();
			let n = if left >= 1 {
				let mut n = citizens_for(cx.gs, left, "city_pay_hurry");
				if cx.gs.cities[city].shields_toward_order() == 0 {
					n *= 2;
				}
				City::hurry_price(cx.gs, city, n, PRICE_CITIZENS, reason)
			} else {
				0
			};
			if n > cx.gs.cities[city].population.size / 2 {
				if !on_screen(cx, city) {
					return;
				}
				let mut form = Popup::new(cx, PopupKind::Shared);
				text_param_int(cx.es, 0, n);
				let flags = if is_multiplayer(cx.gs) {
					NETWORK_TEXT
				} else {
					0
				};
				form.text(cx, STR_HURRY_NOT_ENOUGH_PEOPLE, -1, None, flags);
				form.show(cx);
				form.release(cx);
				return;
			}
			finish(cx.gs);
			let penalty = cx.gs.scenario.rules.hurry_turn_penalty;
			cx.gs.cities[city].rush_unhappy_turns += penalty * n;
			City::remove_population(cx, city, n, -1, true);
		} else {
			let left = City::order_cost(cx.gs, city) - cx.gs.cities[city].shields_toward_order();
			let gold = if left >= 1 {
				let mut gold = cx.gs.scenario.rules.shield_value_in_gold * left;
				if cx.gs.cities[city].shields_toward_order() == 0 {
					gold *= 2;
				}
				City::hurry_price(cx.gs, city, gold, PRICE_GOLD, reason)
			} else {
				0
			};
			finish(cx.gs);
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
	let flags = |gs: &GameState| if is_multiplayer(gs) { NETWORK_TEXT } else { 0 };
	// A message on the game's popup form.
	let tell = |cx: &mut Cx<'_>, form: &mut Popup, key: &[u8]| {
		let f = flags(cx.gs);
		form.text(cx, key, -1, None, f);
		form.show(cx);
	};
	if cx.gs.cities[city].status & City::CIVIL_DISORDER == City::CIVIL_DISORDER {
		if on_screen(cx, city) {
			tell(cx, form, STR_HURRY_CIVIL_DISORDER);
		}
		return false;
	}
	if resisting(cx.gs, city) > 0 {
		if on_screen(cx, city) {
			tell(cx, form, STR_HURRY_RESISTANCE);
		}
		return false;
	}
	let order = cx.gs.cities[city].order;
	if order.r#type == City::IMPROVEMENT
		&& !Player::improvement_is_plain(cx.gs, owner_of(cx.gs, city), order.id)
	{
		if !on_screen(cx, city) {
			return false;
		}
		let order = cx.gs.cities[city].order;
		name_order(cx, order.r#type, order.id);
		tell(cx, form, STR_HURRY_CANNOT);
		return false;
	}
	// Asks the screen's player to pay `price`: true unless declined.
	let ask = |cx: &mut Cx<'_>, key: &[u8], price: i32, end: PopupEnd| {
		let order = cx.gs.cities[city].order;
		name_order(cx, order.r#type, order.id);
		let mut popup = Popup::new(cx, PopupKind::Own);
		text_param_int(cx.es, 0, price);
		popup.text(cx, key, -1, None, 0);
		let yes = popup.show(cx) != DECLINED;
		popup.end(cx, end);
		popup.release(cx);
		yes
	};
	match government(cx.gs, city).hurrying {
		Government::NO_HURRYING => {
			if on_screen(cx, city) {
				tell(cx, form, STR_HURRY_UNAVAILABLE);
			}
			false
		}
		Government::FORCED_LABOR => {
			let left = City::order_cost(cx.gs, city) - cx.gs.cities[city].shields_toward_order();
			let n = if left >= 1 {
				let mut n = citizens_for(cx.gs, left, "city_can_hurry");
				if cx.gs.cities[city].shields_toward_order() == 0 {
					n *= 2;
				}
				City::hurry_price(cx.gs, city, n, PRICE_CITIZENS, reason)
			} else {
				0
			};
			if n == 0 {
				if on_screen(cx, city) {
					tell(cx, form, STR_HURRY_NOT_NECESSARY);
				}
				return false;
			}
			if n > cx.gs.cities[city].population.size / 2 {
				if !on_screen(cx, city) {
					return false;
				}
				text_param_int(cx.es, 0, n);
				tell(cx, form, STR_HURRY_NOT_ENOUGH_PEOPLE);
				return false;
			}
			if !on_screen(cx, city) {
				return true;
			}
			ask(cx, STR_HURRY_PEOPLE, n, PopupEnd::Destroy)
		}
		Government::PAID => {
			let left = City::order_cost(cx.gs, city) - cx.gs.cities[city].shields_toward_order();
			let gold = if left >= 1 {
				let mut gold = cx.gs.scenario.rules.shield_value_in_gold * left;
				if cx.gs.cities[city].shields_toward_order() == 0 {
					gold *= 2;
				}
				City::hurry_price(cx.gs, city, gold, PRICE_GOLD, reason)
			} else {
				0
			};
			if gold == 0 {
				if on_screen(cx, city) {
					tell(cx, form, STR_HURRY_NOT_NECESSARY);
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
				form.text(cx, STR_HURRY_NOT_ENOUGH_GOLD, -1, None, f);
				form.show(cx);
				return false;
			}
			if !on_screen(cx, city) {
				return true;
			}
			ask(cx, STR_HURRY_GOLD, gold, PopupEnd::Destruct)
		}
		_ => false,
	}
}
