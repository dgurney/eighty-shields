//! A player's new unit (player_spawn_unit): its place in the unit list, its
//! fields set as a new unit's (unit_init), the player's counts of it, its
//! animation, a great leader's name, and its move onto its tile.

use civ3_base::FixedString;
use civ3_base::literals::source::STR_SPACE;
use civ3_base::x86::divide_error;
use civ3_engine::animation::AnimationObject;
use civ3_engine::unit_art::UnitArt;

use crate::biq::unit_type::UnitPrototype;
use crate::engine::graphics::unit_art::{AnimationAt, UnitArtRules};
use crate::map::occupancy::occupier_at;
use crate::net::civ3_peer::Civ3Peer;
use crate::net::multiplayer::is_multiplayer;
use crate::player::Leader;
use crate::scenario::Scenario;
use crate::state::{Cx, GameState, find_unit, scenario};
use crate::unit::{Unit, UnitRef};

/// The units the list may hold.
const MOST_UNITS: i32 = 0x2000;
/// The strategies whose variant of a type a person's new unit takes:
/// defence, air defence and naval missile transport (bits 1, 7 and 17).
const PERSON_STRATEGIES: u32 = 0x82;
const PERSON_STRATEGIES_HIGH: u32 = 0x20000;
/// The strategies the player counts its units by.
const COUNTED_STRATEGIES: i32 = 20;
/// The cursor while the unit is made (IDC_WAIT).
const IDC_WAIT: u32 = 32514;
/// A barbarian's tribe where it is spawned with none.
const BARBARIAN_TRIBE: i32 = 0x4b;

pub fn list_text<'a, const N: usize>(
	mut names: impl Iterator<Item = &'a FixedString<N>>,
) -> Vec<u8> {
	names.next().map_or_else(Vec::new, |n| n.view().to_vec())
}

impl Unit {
	/// A new unit's fields: its id, type and owner, the owner's race, a
	/// barbarian's tribe (0x4b where it has none), no place, no orders, no
	/// protectors. On a waiting turn the
	/// screen player's unit joins the main screen's units that cycle, after the
	/// one the cycle is on.
	pub fn init(cx: &mut Cx<'_>, unit: UnitRef, id: i32, r#type: i32, owner: i32, tribe: i32) {
		let tribe = if owner == 0 && tribe == -1 {
			BARBARIAN_TRIBE
		} else {
			tribe
		};
		let race = crate::state::player(cx.gs, owner as u32).race;
		let unit_data = &mut cx.gs.units[unit];
		unit_data.id = id;
		unit_data.x = -1;
		unit_data.y = -1;
		unit_data.previous_x = -1;
		unit_data.previous_y = -1;
		unit_data.spent = 0;
		unit_data.owner = owner;
		unit_data.barbarian_tribe = tribe;
		unit_data.race = race;
		unit_data.r#type = r#type;
		unit_data.experience = 1;
		unit_data.status = 0;
		unit_data.damage = 0;
		unit_data.moves_used = 0;
		unit_data.job_progress = 0;
		unit_data.job = -1;
		unit_data.container = -1;
		unit_data.selected = 0;
		unit_data.automated = 0;
		unit_data.has_animation_focus = 0;
		unit_data.in_battle_animation = 0;
		unit_data.animating_action = 0;
		unit_data.stack_move = 0;
		unit_data.entering_sight = 0;
		unit_data.leaving_sight = 0;
		unit_data.moving = 0;
		unit_data.princess_race = -1;
		unit_data.princess_type = -1;
		unit_data.charmed = 0;
		unit_data.recon_x = -1;
		unit_data.recon_y = -1;
		unit_data.bombard_x = -1;
		unit_data.bombard_y = -1;
		unit_data.name[0] = 0;
		unit_data.goto_x = -1;
		unit_data.goto_y = -1;
		unit_data.ai_target_x = -1;
		unit_data.ai_target_y = -1;
		unit_data.path_length = 0;
		unit_data.protected_unit_id = -1;
		unit_data.worker_city_id = -1;
		unit_data.army_top_defender = -1;
		unit_data.army_size = 0;
		unit_data.old_protector = -1;
		// Its protectors let go of it, and its list reset.
		let mut i = 0u32;
		loop {
			let e = &cx.gs.units[unit].protectors.ids;
			if e.first.is_none() || i >= e.size() {
				break;
			}
			let protector = e.items()[i as usize];
			i += 1;
			if protector == -1 {
				continue;
			}
			if let Some(v) = find_unit(cx.gs, protector) {
				Unit::set_protected_unit(cx, v, -1);
			}
		}
		let (width, height) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		let unit_data = &mut cx.gs.units[unit];
		unit_data.protectors.clear_all();
		unit_data.name[0] = 0;
		unit_data.record_version = Unit::CURRENT_RECORD_VERSION;
		unit_data.unused_screen_rect = [width, height, 0, 0];
		// The original reads the old orders before initializing them. A stale
		// NO_ORDERS skips the idle animation reset, and a stale GO_TO starts
		// path cleanup. Use a value that takes neither branch.
		unit_data.orders = -1;
		Unit::set_orders(cx, unit, Unit::NO_ORDERS);
		cx.ui.new_selectable_unit(cx.gs, cx.es, owner, id);
	}

	pub fn set_leader_kind(&mut self, kind: i32) {
		self.leader_kind = kind;
	}

	/// Whether it is a scientific leader: its type of ability 0x13 (or its
	/// army's units' type, asked after its own's), and its leader kind's bit.
	pub fn is_scientific_leader(gs: &GameState, unit: UnitRef) -> bool {
		let army = Unit::army_type(gs, unit);
		let has = |r#type: i32| {
			scenario::unit_type(gs, r#type).has_ability(UnitPrototype::GREAT_LEADER as i32)
		};
		let unit_data = &gs.units[unit];
		let kind = has(unit_data.r#type) || (army != -1 && has(army));
		kind && unit_data.leader_kind & Unit::SCIENTIFIC_LEADER != 0
	}
}

impl Leader {
	/// Its new unit of `type` at (x, y), or none: none where the unit list is
	/// full, for no type, where another's unit holds the tile unless
	/// `occupied_ok`, or where `id` names a unit already. At `id` in the unit
	/// list (-1 for the first free slot); a person's takes its base type's
	/// first defending variant; set up (unit_init) with the barbarian `tribe`,
	/// of the leader kind and, other than -1, the race given; counted by the
	/// player and the game, its art loaded, a great leader named, and moved
	/// onto its tile; the wait cursor shown meanwhile.
	pub fn spawn_unit(
		cx: &mut Cx<'_>,
		player: i32,
		r#type: i32,
		x: i32,
		y: i32,
		tribe: i32,
		id: i32,
		occupied_ok: u8,
		leader_kind: i32,
		race: i32,
	) -> Option<UnitRef> {
		let mut r#type = r#type;
		let mut id = id;
		let list = &cx.gs.unit_list;
		if list.last - list.free_count + 1 >= MOST_UNITS {
			return None;
		}
		if r#type == -1 {
			return None;
		}
		let p_id = crate::state::player(cx.gs, player as u32).id;
		let occupier = occupier_at(cx.gs, x, y, -1, true);
		if occupier != -1 && occupier != p_id && occupied_ok == 0 {
			return None;
		}
		// The unit list's insert, inlined: the new unit constructed at `id`,
		// or at the first free slot for -1.
		let gs = &mut *cx.gs;
		let es = &mut *cx.es;
		let units = &mut gs.units;
		let unit_ref = gs
			.unit_list
			.insert(&mut gs.deferred_deletions, &mut id, || {
				let unit = units.insert(Unit::default());
				units[unit] = Unit::new(es, unit);
				Some(unit)
			})?;
		let owner = crate::state::player(cx.gs, player as u32).id;
		// A person's unit takes its type's base type, and of the base's
		// strategies the first that defends.
		if 1u32 << (owner as u32 & 31) & cx.gs.game.human_players != 0 {
			let base = scenario::unit_type(cx.gs, r#type).base_type;
			if base != -1 {
				r#type = base;
			}
			for d in 0..cx.gs.scenario.unit_type_count {
				if d != r#type && scenario::unit_type(cx.gs, d).base_type != r#type {
					continue;
				}
				let prototype = scenario::unit_type(cx.gs, d).ai_strategies;
				if prototype & PERSON_STRATEGIES != 0 || prototype & PERSON_STRATEGIES_HIGH != 0 {
					r#type = d;
					break;
				}
			}
		}
		cx.gs.unit_list_changed(owner);
		Unit::init(cx, unit_ref, id, r#type, owner, tribe);
		cx.gs.units[unit_ref].set_leader_kind(leader_kind);
		cx.gs.game.unit_count += 1;
		cx.gs.players[player as u32 as usize].unit_count += 1;
		// A military unit: of attack or defence, a bombard's without ability 3,
		// ability 0x10, or a bombard's with ability 3, asked in this order.
		let gs = &*cx.gs;
		let mut military =
			Unit::attack_strength(gs, unit_ref) > 0 || Unit::defence_strength(gs, unit_ref) > 0;
		if !military {
			let bombard =
				|| scenario::unit_type(gs, gs.units[unit_ref].r#type).bombard_strength > 0;
			let cruise = || Unit::has_ability(gs, unit_ref, UnitPrototype::CRUISE_MISSILE as i32);
			military = if bombard() && !cruise() {
				true
			} else if Unit::has_ability(gs, unit_ref, UnitPrototype::NUCLEAR as i32) {
				true
			} else {
				bombard() && cruise()
			};
		}
		let strategies = scenario::unit_type(gs, r#type).ai_strategies;
		let army = scenario::unit_type(gs, r#type).has_ability(UnitPrototype::ARMY as i32);
		let leader = &mut cx.gs.players[player as u32 as usize];
		if military {
			leader.military_unit_count += 1;
		}
		for s in 0..COUNTED_STRATEGIES {
			if strategies & 1u32 << s != 0 {
				leader.units_by_strategy[s as usize] += 1;
			}
		}
		let counts = leader
			.unit_type_counts
			.as_deref_mut()
			.expect("the player's unit type counts");
		counts[r#type as usize] += 1;
		if army {
			leader.army_count += 1;
		}
		let cursor = civ3_window::input::cursor();
		civ3_window::input::set_cursor(IDC_WAIT);
		if race != -1 {
			cx.gs.units[unit_ref].race = race;
		}
		let era = crate::state::player(cx.gs, player as u32).era;
		// The path goes into the game's temporary string, kept apart while the
		// path's search has the context.
		let mut path = cx.es.temp_str.clone();
		Scenario::animation_path(cx, unit_ref, era, &mut path.chars);
		cx.es.temp_str = path;
		let path = cx.es.temp_str.view().to_vec();
		let unit_owner = cx.gs.units[unit_ref].owner;
		UnitArt::load_animation(
			cx,
			&path,
			AnimationAt::Unit(unit_ref),
			unit_owner,
			!0,
			1,
			true,
		);
		let animation = &mut cx.gs.units[unit_ref].animation;
		if animation.holds_art != 0 {
			animation.status.tile_y = y;
			animation.status.tile_x = x;
			let halved = |bits: u32| {
				let v = bits as i32;
				((v as u32).wrapping_sub((v >> 31) as u32) as i32) >> 1
			};
			animation.set_current_xy(halved((x as u32) << 7), halved((y as u32) << 6));
			animation.reset_requested_xy();
			animation.object = Some(AnimationObject::of(unit_ref));
		}
		if Unit::has_ability(cx.gs, unit_ref, UnitPrototype::KING as i32) {
			// The leader's title, a space and the leader's name, as
			// player_leader_title and player_leader_name give them (inlined).
			cx.es.temp_str[0] = 0;
			let title = Leader::leader_title_text(cx, player);
			cx.es.temp_append(&title);
			cx.es.temp_str.append(STR_SPACE.get());
			let name = Leader::leader_name_text(cx, player);
			cx.es.temp_append(&name);
			let text = cx.es.temp_str.view().to_vec();
			cx.gs.units[unit_ref].name.assign(&text);
		} else if Unit::is_leader(cx.gs, unit_ref) {
			Leader::name_leader(cx, player, unit_ref);
		}
		Unit::r#move(cx, unit_ref, x, y);
		if is_multiplayer(cx.gs) {
			let id = cx.gs.units[unit_ref].id;
			Civ3Peer::clean_unit_for_animation_queue(cx.gs, id);
		}
		civ3_window::input::set_cursor(cursor);
		Some(unit_ref)
	}

	/// A great leader's name for the unit: of its civilization's scientific
	/// leaders for a scientific leader where there are any, else of its military
	/// ones, the player's next of them, which moves on.
	pub fn name_leader(cx: &mut Cx<'_>, player: i32, unit: UnitRef) {
		cx.es.temp_str[0] = 0;
		let race = crate::state::player(cx.gs, player as u32).race;
		let civ = scenario::civilization(cx.gs, race);
		let scientific = Unit::is_scientific_leader(cx.gs, unit) && civ.scientific_leader_count > 0;
		let leader = &cx.gs.players[player as u32 as usize];
		let (next, names, count) = if scientific {
			(
				leader.next_scientific_leader,
				&civ.scientific_leaders,
				civ.scientific_leader_count,
			)
		} else {
			(
				leader.next_military_leader,
				&civ.military_leaders,
				civ.military_leader_count,
			)
		};
		let names = names.as_deref().unwrap_or_default();
		let text = list_text(names.iter().skip(next as u32 as usize).map(|n| &n.text));
		cx.es.temp_append(&text);
		if count == 0 {
			divide_error("Leader::name_leader");
		}
		let following = (next + 1) % count;
		let leader = &mut cx.gs.players[player as u32 as usize];
		if scientific {
			leader.next_scientific_leader = following;
		} else {
			leader.next_military_leader = following;
		}
		let text = cx.es.temp_str.view().to_vec();
		cx.gs.units[unit].name.assign(&text);
	}
}
