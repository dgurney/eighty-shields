//! Unit orders and the strategies the editor can assign to a prototype.
use crate::{
	biq::{Biq, number, put},
	records,
};
use civ3_game::biq::unit_type::UnitPrototype as Unit;

pub const WORKER_ACTIONS: &[&str] = &[
	"Build colony",
	"Build city",
	"Build road",
	"Build railroad",
	"Build fort",
	"Build mine",
	"Irrigate",
	"Clear forest",
	"Clear jungle",
	"Plant forest",
	"Clear pollution",
	"Automate",
	"Join city",
	"Build airfield",
	"Build outpost",
	"Build radar tower",
	"Build barricade",
];

pub const NAMES: &[&str] = &[
	"Offense",
	"Defense",
	"Artillery",
	"Explore",
	"Army",
	"Cruise missile",
	"Air bombardment",
	"Air defense",
	"Naval power",
	"Air transport",
	"Naval transport",
	"Naval carrier",
	"Terraform",
	"Settle",
	"Leader",
	"Tactical nuke",
	"ICBM",
	"Naval missile transport",
	"Flag unit",
	"King",
];

// The fifth orders word controls group commands and automation shortcuts.
// In particular, Automate alone doesn't grant full worker automation.
fn combined(r: &[u8], roles: u32) -> u32 {
	let orders = number(r, 164);
	let special = number(r, 168);
	let worker = number(r, 172);
	let air = number(r, 176);
	let mut flags = 0;
	for (enabled, bits) in [
		(orders & 0x40 != 0, 1),
		(special & 0x10 != 0, 2),
		(worker & 5 == 5, 4),
		(worker & 4 != 0, 0x28),
		(worker & 8 != 0, 0x10),
		(worker & 0x400 != 0, 0x200),
		(roles & (1 << Unit::TERRAFORM) != 0, 0xc00),
		(air & 1 != 0, 0x1000),
		(air & 0x10 != 0, 0x2000),
		(worker & 0x800 != 0, 0x4000),
		(orders & 0x10 != 0 || air & 8 != 0, 0x8000),
	] {
		if enabled {
			flags |= bits;
		}
	}
	flags | (worker as u32 & 0x1c0)
}

pub fn update_orders(before: &Biq, after: &mut Biq, id: usize) {
	let value = |data: &Biq| combined(data.row(b"PRTO", id), records::strategies(data, id));
	let next = value(after);
	let changed = value(before) ^ next;
	if changed == 0 {
		return;
	}
	// Only touch shortcuts whose prerequisites changed. A scenario may
	// deliberately have a different set, including on an AI-only copy.
	for unit in std::iter::once(id).chain(records::variants(after, id)) {
		let row = after.edit(b"PRTO", unit);
		let old = number(row, 180) as u32;
		put(row, 180, ((old & !changed) | (next & changed)) as i32);
	}
}

pub fn class(role: usize) -> i32 {
	match role {
		8 | 10 | 11 | 17 => Unit::SEA,
		6 | 7 | 9 => Unit::AIR,
		_ => Unit::LAND,
	}
}

pub fn missing(row: &[u8], role: usize) -> Vec<&'static str> {
	let expected = class(role);
	if expected != number(row, 152) {
		return vec![match expected {
			Unit::SEA => "Sea class",
			Unit::AIR => "Air class",
			_ => "Land class",
		}];
	}
	let mut need = Vec::new();
	let mut require = |ok: bool, label: &'static str| {
		if !ok {
			need.push(label)
		}
	};
	let ability = |bit: u32| number(row, 132) as u32 & (1u32 << bit) != 0;
	let special = |action: u32| number(row, 168) as u32 & action & Unit::ACTION_BITS != 0;
	let air = |action: u32| number(row, 176) as u32 & action & Unit::ACTION_BITS != 0;
	let worker = number(row, 172);
	let attack = number(row, 92);
	let defense = number(row, 84);
	let bombard = number(row, 68);
	let range = number(row, 72);
	let operational = number(row, 96);
	let disband = number(row, 164) & 8 != 0;
	match role {
		0 | 1 | 8 => {
			require(attack > 0, "positive attack");
			require(defense > 0, "positive defense");
			if role != 8 {
				require(special(Unit::LOAD_ACTION), "Load");
				require(special(Unit::RESCUE_CAPTIVE_ACTION), "Capture");
			}
		}
		2 | 5 => {
			require(bombard > 0, "positive bombard strength");
			require(special(Unit::BOMBARD_ACTION), "Bombard");
			if role == 2 {
				require(!ability(Unit::CRUISE_MISSILE), "Cruise missile off");
				require(!ability(Unit::NUCLEAR), "Nuclear weapon off");
			} else {
				require(range > 0, "positive bombard range");
				require(number(row, 104) > 0, "positive rate of fire");
				require(ability(Unit::CRUISE_MISSILE), "Cruise missile ability");
			}
		}
		3 => require(!ability(Unit::IMMOBILE), "Immobile off"),
		4 => {
			require(ability(Unit::ARMY), "Army ability");
			require(special(Unit::LOAD_ACTION), "Load");
		}
		6 => {
			require(bombard > 0, "positive bombard strength");
			require(operational > 0, "positive operational range");
			require(
				air(Unit::BOMBING_MISSION | Unit::PRECISION_STRIKE_MISSION),
				"Bombing or Precision bombing",
			);
		}
		7 => {
			require(attack > 0, "positive attack");
			require(operational > 0, "positive operational range");
			require(air(Unit::AIR_SUPERIORITY_MISSION), "Interception");
		}
		9 | 10 | 11 | 17 => {
			require(special(Unit::UNLOAD_ACTION), "Unload");
			match role {
				9 => {
					require(operational > 0, "positive operational range");
					require(special(Unit::AIRDROP_ACTION), "Airdrop");
				}
				11 => require(
					ability(Unit::CARRIES_ONLY_AIRCRAFT),
					"Transports only aircraft",
				),
				17 => require(
					ability(Unit::CARRIES_ONLY_TACTICAL_MISSILES),
					"Transports only tactical missiles",
				),
				_ => {}
			}
		}
		12 => {
			for (i, name) in WORKER_ACTIONS.iter().enumerate().take(16) {
				if i != 1 {
					require(worker & (1 << i) != 0, name);
				}
			}
		}
		13 => {
			require(special(Unit::LOAD_ACTION), "Load");
			require(worker & 2 != 0, "Build city");
			require(worker & 0x1000 != 0, "Join city");
		}
		14 => {
			require(special(Unit::BUILD_ARMY_ACTION), "Build army");
			require(
				special(Unit::HURRY_PRODUCTION_ACTION),
				"Finish improvements",
			);
		}
		15 | 16 => {
			require(special(Unit::BOMBARD_ACTION), "Bombard");
			require(ability(Unit::NUCLEAR), "Nuclear weapon");
			if role == 15 {
				require(range > 0, "positive bombard range");
				require(ability(Unit::TACTICAL_MISSILE), "Tactical missile");
			} else {
				require(
					ability(Unit::INFINITE_BOMBARD_RANGE),
					"Infinite bombard range",
				);
			}
		}
		18 | 19 => {
			require(!disband, "Disband off");
			if role == 18 {
				require(
					attack == 0 && defense == 0 && bombard == 0,
					"zero attack, defense, and bombard strength",
				);
				require(number(row, 76) == 0, "zero transport capacity");
				require(ability(Unit::FLAG_UNIT), "Flag unit ability");
				require(ability(Unit::IMMOBILE), "Immobile");
			} else {
				require(ability(Unit::KING), "King ability");
			}
		}
		_ => {}
	}
	need
}

pub fn conflict(before: &Biq, after: &Biq, id: usize) -> Option<String> {
	let old = records::strategies(before, id);
	let roles = records::strategies(after, id);
	for (i, name) in NAMES.iter().enumerate() {
		if roles & (1 << i) == 0 {
			continue;
		}
		let needs = missing(after.row(b"PRTO", id), i);
		if !needs.is_empty()
			&& (old & (1 << i) == 0 || needs != missing(before.row(b"PRTO", id), i))
		{
			return Some(format!(
				"{name} needs {}. Change the unit or remove {name} from AI strategies.",
				needs.join(", ")
			));
		}
	}
	None
}
