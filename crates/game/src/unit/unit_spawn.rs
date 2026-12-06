//! A player's new unit (player_spawn_unit): its place in the unit list, its
//! fields set as a new unit's (unit_init), the player's counts of it, its
//! animation, a great leader's name, and its move onto its tile.

use civ3_base::FixedString;
use civ3_base::literals::source::str_space;
use civ3_base::text::TextRead;
use civ3_base::x86::divide_error;
use civ3_engine::animation::AnimationObject;
use civ3_engine::unit_art::UnitArt;

use crate::biq::unit_type::UnitType;
use crate::engine::graphics::unit_art::{AnimationAt, UnitArtRules};
use crate::map::occupancy::occupier_at;
use crate::net::mp_object::MpObject;
use crate::net::multiplayer::is_multiplayer;
use crate::player::Player;
use crate::player::player_queries::array_at_mut;
use crate::scenario::Scenario;
use crate::state::{Cx, GameState, find_unit, scenario};
use crate::unit::{Unit, UnitRef};

/// The units the list may hold.
const most_units: i32 = 0x2000;
/// The strategies whose variant of a type a person's new unit takes:
/// defence, air defence and naval missile transport (bits 1, 7 and 17).
const person_strategies: u32 = 0x82;
const person_strategies_high: u32 = 0x20000;
/// The strategies the player counts its units by.
const counted_strategies: i32 = 20;
/// The cursor while the unit is made (IDC_WAIT).
const idc_wait: u32 = 32514;
/// A barbarian's tribe where it is spawned with none.
const barbarian_tribe: i32 = 0x4b;

/// A name of a scenario's list as the original reads it, a C string from
/// its entry: on into the entries after it where it fills its field without
/// a NUL, up to the list's end, and none for an entry past the list.
pub fn list_text<'a, const N: usize>(names: impl Iterator<Item = &'a FixedString<N>>) -> Vec<u8> {
	let mut text = TextRead::new();
	for name in names {
		text.from_text(name);
		if text.done() {
			break;
		}
	}
	text.take()
}

impl Unit {
	/// A new unit's fields: its id, type and owner, the owner's race, a
	/// barbarian's tribe (0x4b where it has none), no place, no orders, no
	/// escorters (those it had let go), and its state 0; on a waiting turn the
	/// screen player's unit joins the main screen's units that cycle, after the
	/// one the cycle is on.
	pub fn init(cx: &mut Cx<'_>, unit: UnitRef, id: i32, r#type: i32, owner: i32, tribe: i32) {
		let tribe = if owner == 0 && tribe == -1 {
			barbarian_tribe
		} else {
			tribe
		};
		let race = crate::state::player(cx.gs, owner as u32).race;
		let u = &mut cx.gs.units[unit];
		u.id = id;
		u.x = -1;
		u.y = -1;
		u.previous_x = -1;
		u.previous_y = -1;
		u.spent = 0;
		u.owner = owner;
		u.barbarian_tribe = tribe;
		u.race = race;
		u.r#type = r#type;
		u.experience = 1;
		u.status = 0;
		u.damage = 0;
		u.moves_used = 0;
		u.job_progress = 0;
		u.job = -1;
		u.container = -1;
		u.selected = 0;
		u.automated = 0;
		u.unknown_24d = 0;
		u.unknown_24e = 0;
		u.unknown_1dc = 0;
		u.group_move = 0;
		u.unknown_24f = 0;
		u.unknown_250 = 0;
		u.moving = 0;
		u.captive_race = -1;
		u.captive_type = -1;
		u.unknown_1ed = 0;
		u.recon_x = -1;
		u.recon_y = -1;
		u.bombard_x = -1;
		u.bombard_y = -1;
		u.name[0] = 0;
		u.goto_x = -1;
		u.goto_y = -1;
		u.target_x = -1;
		u.target_y = -1;
		u.path_length = 0;
		u.escortee = -1;
		u.ai_city = -1;
		u.army_top_defender = -1;
		u.army_size = 0;
		u.old_escorter = -1;
		// Its escorters let go of it, and its list reset.
		let mut i = 0u32;
		loop {
			let e = &cx.gs.units[unit].escorters.ids;
			if e.first.is_none() || i >= e.size() {
				break;
			}
			let escorter = e.items()[i as usize];
			i += 1;
			if escorter == -1 {
				continue;
			}
			if let Some(v) = find_unit(cx.gs, escorter) {
				Unit::set_escortee(cx, v, -1);
			}
		}
		let (width, height) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		let u = &mut cx.gs.units[unit];
		u.escorters.reset();
		u.name[0] = 0;
		u.record_version = Unit::current_record_version;
		u.unknown_26c = [width, height, 0, 0];
		// The original calls set_state(0) before anything sets u.state()
		// (Unit+0x64): stale heap bytes of 0 return early (skipping the idle
		// animation reset) and 0x10 (Unit::go_to) takes the go-to branch for
		// the screen player's unit. Start at -1 ("no state yet") so
		// set_state(0) neither returns early nor takes the go-to branch on unset
		// heap bytes.
		u.state = -1;
		Unit::set_state(cx, unit, 0);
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
			scenario::unit_type(gs, r#type).has_ability(UnitType::great_leader as i32)
		};
		let u = &gs.units[unit];
		let kind = has(u.r#type) || (army != -1 && has(army));
		kind && u.leader_kind & Unit::scientific_leader != 0
	}
}

impl Player {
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
		if list.last - list.free_count + 1 >= most_units {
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
		let u = gs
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
				let s = scenario::unit_type(cx.gs, d).ai_strategies;
				if s & person_strategies != 0 || s & person_strategies_high != 0 {
					r#type = d;
					break;
				}
			}
		}
		Unit::init(cx, u, id, r#type, owner, tribe);
		cx.gs.units[u].set_leader_kind(leader_kind);
		cx.gs.game.unit_count += 1;
		cx.gs.players[player as u32 as usize].unit_count += 1;
		// A military unit: of attack or defence, a bombard's without ability 3,
		// ability 0x10, or a bombard's with ability 3, asked in this order.
		let gs = &*cx.gs;
		let mut military = Unit::attack_strength(gs, u) > 0 || Unit::defence_strength(gs, u) > 0;
		if !military {
			let bombard = || scenario::unit_type(gs, gs.units[u].r#type).bombard_strength > 0;
			let cruise = || Unit::has_ability(gs, u, UnitType::cruise_missile as i32);
			military = if bombard() && !cruise() {
				true
			} else if Unit::has_ability(gs, u, UnitType::nuclear as i32) {
				true
			} else {
				bombard() && cruise()
			};
		}
		let strategies = scenario::unit_type(gs, r#type).ai_strategies;
		let army = scenario::unit_type(gs, r#type).has_ability(UnitType::army as i32);
		let p = &mut cx.gs.players[player as u32 as usize];
		if military {
			p.military_unit_count += 1;
		}
		for s in 0..counted_strategies {
			if strategies & 1u32 << s != 0 {
				p.units_by_strategy[s as usize] += 1;
			}
		}
		if let Some(count) = array_at_mut(&mut p.unit_type_counts, r#type) {
			*count += 1;
		}
		if army {
			p.army_count += 1;
		}
		let cursor = civ3_window::input::cursor();
		civ3_window::input::set_cursor(idc_wait);
		if race != -1 {
			cx.gs.units[u].race = race;
		}
		let era = crate::state::player(cx.gs, player as u32).era;
		// The path goes into the game's temporary string, kept apart while the
		// path's search has the context.
		let mut path = cx.es.temp_str.clone();
		Scenario::animation_path(cx, u, era, &mut path.chars, owner);
		cx.es.temp_str = path;
		let path = cx.es.temp_str.view().to_vec();
		let unit_owner = cx.gs.units[u].owner;
		UnitArt::load_animation(cx, &path, AnimationAt::unit(u), unit_owner, !0, 1, true);
		let a = &mut cx.gs.units[u].animation;
		if a.holds_art != 0 {
			a.tile_y = y;
			a.tile_x = x;
			let halved = |bits: u32| {
				let v = bits as i32;
				((v as u32).wrapping_sub((v >> 31) as u32) as i32) >> 1
			};
			a.set_position(halved((x as u32) << 7), halved((y as u32) << 6));
			a.hold_position();
			a.object = Some(AnimationObject::of(u));
		}
		if Unit::has_ability(cx.gs, u, UnitType::king as i32) {
			// The leader's title, a space and the leader's name, as
			// player_leader_title and player_leader_name give them (inlined).
			cx.es.temp_str[0] = 0;
			let title = Player::leader_title_text(cx, player);
			cx.es.temp_append(&title);
			cx.es.temp_str.append(str_space.get());
			let name = Player::leader_name_text(cx, player);
			cx.es.temp_append(&name);
			let text = cx.es.temp_str.view().to_vec();
			cx.gs.units[u].name.assign(&text);
		} else if Unit::is_leader(cx.gs, u) {
			Player::name_leader(cx, player, u);
		}
		Unit::r#move(cx, u, x, y);
		if is_multiplayer(cx.gs) {
			let id = cx.gs.units[u].id;
			MpObject::forget_unit(cx.gs, id);
		}
		civ3_window::input::set_cursor(cursor);
		Some(u)
	}

	/// A great leader's name for the unit: of its civilization's scientific
	/// leaders for a scientific leader where there are any, else of its military
	/// ones, the player's next of them, which moves on.
	pub fn name_leader(cx: &mut Cx<'_>, player: i32, u: UnitRef) {
		cx.es.temp_str[0] = 0;
		let race = crate::state::player(cx.gs, player as u32).race;
		let civ = scenario::civilization(cx.gs, race);
		let scientific = Unit::is_scientific_leader(cx.gs, u) && civ.scientific_leader_count > 0;
		let p = &cx.gs.players[player as u32 as usize];
		let (next, names, count) = if scientific {
			(
				p.next_scientific_leader,
				&civ.scientific_leaders,
				civ.scientific_leader_count,
			)
		} else {
			(
				p.next_military_leader,
				&civ.military_leaders,
				civ.military_leader_count,
			)
		};
		let names = names.as_deref().unwrap_or_default();
		let text = list_text(names.iter().skip(next as u32 as usize).map(|n| &n.text));
		cx.es.temp_append(&text);
		if count == 0 {
			divide_error("Player::name_leader");
		}
		let following = (next + 1) % count;
		let p = &mut cx.gs.players[player as u32 as usize];
		if scientific {
			p.next_scientific_leader = following;
		} else {
			p.next_military_leader = following;
		}
		let text = cx.es.temp_str.view().to_vec();
		cx.gs.units[u].name.assign(&text);
	}
}
