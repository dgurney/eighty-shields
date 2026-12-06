//! Production popups and wonders: the confirmation of a switch of
//! production, the popup of production done with the choice of what comes
//! next, and a player's golden age once its great wonders cover every
//! trait of its civilization.

use civ3_base::string;
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};

use crate::biq::building::Building;
use crate::city::{City, CityRef};
use crate::interface::{Popup, PopupEnd, PopupKind};
use crate::player::Player;
use crate::state::{Cx, GameState, find_city, scenario};

string!(str_confirmswitch = b"CONFIRMSWITCH");

const none: u32 = 0xFFFF_FFFF;
// The civilization's traits (its vtable's slot 0 asks of each) and the
// great wonders' characteristic each needs.
const trait_count: u32 = 8;
const trait_wonder_kind: [u32; trait_count as usize] =
	[2, 0x40, 0x80, 0x20, 0x100, 0x200, 0x400, 0x800];

/// The shields toward its order, its order read into `t` and `i`.
fn toward(gs: &GameState, city: CityRef, t: &mut i32, i: &mut i32) -> i32 {
	let c = &gs.cities[city];
	let shields = c.shields;
	c.get_order(Some(&mut *t), Some(&mut *i));
	let extra = if *t == City::improvement {
		c.extra_shields
	} else {
		0
	};
	let sum = (extra as u32).wrapping_add(shields as u32) as i32;
	if sum < 0 { 0 } else { sum }
}

/// The question of the shields the switch loses, a game popup of the
/// frame: whether the screen's player agrees.
fn ask(
	cx: &mut Cx<'_>,
	city: CityRef,
	name: &[u8],
	t: &mut i32,
	i: &mut i32,
	cost: impl Fn(&mut GameState) -> i32,
	end: PopupEnd,
) -> bool {
	let mut popup = Popup::new(cx, PopupKind::own);
	text_param_string(cx.es, 0, name, none as i32, none as i32);
	let lost = (toward(cx.gs, city, t, i) as u32).wrapping_sub(cost(cx.gs) as u32) as i32;
	text_param_int(cx.es, 0, lost);
	popup.text(cx, str_confirmswitch.get(), -1, None, 0);
	let yes = popup.show(cx) as u32 == 0;
	popup.end(cx, end);
	popup.release(cx);
	yes
}

impl City {
	/// Whether the city switches its production to (type, id): not to what
	/// it builds, nor to what it cannot build; for another than the screen's
	/// player, or with no more shields toward its order than the new one
	/// costs, yes; else as the screen's player answers the popup of the
	/// shields it loses (CONFIRMSWITCH), a game popup of the frame (the
	/// unit's with its destructor inlined).
	pub fn confirm_production_switch(cx: &mut Cx<'_>, city: CityRef, r#type: i32, id: i32) -> bool {
		let (mut first_type, mut first_id) = (0, 0);
		let (mut unit_type_at, mut unit_id_at) = (0, 0);
		let order = cx.gs.cities[city].order;
		if r#type == order.r#type && id == order.id {
			return false;
		}
		let owner = i32::from(cx.gs.cities[city].owner);
		if owner != cx.ui.screen_player() {
			return true;
		}
		if r#type == City::unit {
			if !City::can_build_unit(cx.gs, city, id, true, 1, 0) {
				return false;
			}
			let cost = |gs: &mut GameState| Player::unit_cost(gs, owner, id, false);
			if toward(cx.gs, city, &mut first_type, &mut first_id) <= cost(cx.gs) {
				return true;
			}
			let name = scenario::unit_type(cx.gs, id).name.view().to_vec();
			return ask(
				cx,
				city,
				&name,
				&mut unit_type_at,
				&mut unit_id_at,
				cost,
				PopupEnd::destruct,
			);
		}
		if r#type == City::improvement {
			if !City::can_build_improvement(cx.gs, city, id, 1) {
				return false;
			}
			let cost = |gs: &mut GameState| Player::improvement_cost(gs, owner, id, false);
			if toward(cx.gs, city, &mut first_type, &mut first_id) <= cost(cx.gs) {
				return true;
			}
			let name = scenario::building(cx.gs, id).name.view().to_vec();
			return ask(
				cx,
				city,
				&name,
				&mut first_type,
				&mut first_id,
				cost,
				PopupEnd::destroy,
			);
		}
		false
	}

	/// The popup of (type, id) done and the choice of what the city builds
	/// next (0x004b8740), which the city takes as the person leaves it;
	/// closed by OK, the map zooms to the city.
	pub fn show_production_done(cx: &mut Cx<'_>, city: CityRef, r#type: i32, id: i32) {
		let choice = cx.ui.choose_build(cx.gs, cx.es, city, r#type, id);
		City::set_production(cx, city, choice.r#type, choice.id, 1);
		if choice.answer == 0 {
			cx.gs.zoom_to_city = 1;
		}
		cx.ui.choose_build_end(cx.gs, cx.es);
	}
}

impl Player {
	/// After a wonder: without a golden age begun, one begun where each trait
	/// of its civilization has a great wonder of its kind in one of its
	/// cities.
	pub fn wonder_golden_age(cx: &mut Cx<'_>, player: i32) {
		let gs = &*cx.gs;
		let p = crate::state::player(gs, player as u32);
		if p.golden_age_end != -1 {
			return;
		}
		let civ = scenario::civilization(gs, p.race);
		let (mut traits, mut met) = (0, 0);
		for t in 0..trait_count {
			if civ.has_trait(t as i32) as u8 == 0 {
				continue;
			}
			traits += 1;
			let count = gs.scenario.building_count;
			for b in 0..count {
				let kinds = scenario::building(gs, b).characteristics;
				if kinds & Building::wonder != Building::wonder {
					continue;
				}
				let Some(city) = find_city(gs, gs.game.wonder_city(b)) else {
					continue;
				};
				if u32::from(gs.cities[city].owner) != p.id as u32 {
					continue;
				}
				if kinds & trait_wonder_kind[t as usize] == trait_wonder_kind[t as usize] {
					met += 1;
					break;
				}
			}
		}
		if met == traits {
			Player::start_golden_age(cx, player);
		}
	}
}
