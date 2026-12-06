//! The units of a game in progress, the objects of the UNIT records of a
//! saved game, made with `new 0x404`, and the list that holds them by id.
//! Not the scenario's UNIT records (biq::Unit, a section of a scenario's
//! map), which share the FOURCC. The constructor and the record's methods
//! are `crate::unit::unit`'s.

pub mod animation_queue;
pub mod move_animations;
pub mod unit;
pub mod unit_air;
pub mod unit_art_path;
pub mod unit_auto_orders;
pub mod unit_commands;
pub mod unit_escorters;
pub mod unit_finds;
pub mod unit_id_list;
pub mod unit_life;
pub mod unit_move;
pub mod unit_moves;
pub mod unit_orders;
pub mod unit_queries;
pub mod unit_screens;
pub mod unit_slots;
pub mod unit_spawn;
pub mod unit_strikes;
pub mod worker_jobs;

use civ3_base::hash::{Hasher, Visit};
use civ3_base::{Fields, FixedString, Handle, Vtable};
use civ3_engine::animation::Animation;

use crate::biq::unit_type::IntVector;
use crate::engine::dataio::DataIOBase;
use crate::game::clamp_int;
use crate::id_list::IdList;
use crate::state::Array;

pub type UnitRef = Handle<Unit>;

/// A unit's IDLS record (`escorters`), as the key of its `DataIO` slots:
/// the unit that holds it.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct UnitEscortersOf(pub UnitRef);

/// The ids of the units that escort a unit, a record of its own (IDLS)
/// inside the unit: a std::vector<int> that the constructor and a read
/// reset to ten free slots (-1), and its count, which the record saves with
/// the ids after it. Its record is 0x1c to 0x23, then `count` ids.
#[derive(Clone, Default, Fields)]
pub struct UnitEscorters {
	/// 0x00, "IDLS"
	pub io: DataIOBase,
	/// 0x1c, 1 from the constructor; saved
	#[save(at = 0x1c)]
	pub unknown_1c: i32,
	/// 0x20, the ids saved: the vector's size as reset
	#[save(at = 0x20)]
	pub count: i32,
	/// 0x24, one unit id per slot, -1 for a free slot
	#[hash(custom)]
	pub ids: IntVector,
}

impl Visit for UnitEscorters {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.fields(self);
		h.vector("ids", self.ids.items_or_none());
	}
}

/// A unit: a class whose base derives from DataIO, at 0, and from a class
/// of one virtual method, at 0x1c, whose objects the game's lists hold (the
/// unit list's items point there); UnitBase and Unit, one class here. The
/// constructor writes none of the game's fields, which the spawning code
/// sets (init, 0x005bb9e0), nor clears them: a unit made in a session saves
/// what its memory held before. Its record is 0x20 to 0x1f7, then
/// `escorters`.
#[derive(Default, Fields)]
pub struct Unit {
	/// 0x000, "UNIT"
	pub io: DataIOBase,
	/// 0x01c, the list-item base, where the unit list points
	pub item_vtable: Vtable,
	/// 0x020, its index in the unit list
	#[save(at = 0x20)]
	pub id: i32,
	/// 0x024
	#[save(at = 0x24)]
	pub x: i32,
	/// 0x028
	#[save(at = 0x28)]
	pub y: i32,
	/// 0x02c, where it moved from, -1 for nowhere
	#[save(at = 0x2c)]
	pub previous_x: i32,
	/// 0x030
	#[save(at = 0x30)]
	pub previous_y: i32,
	/// 0x034, the player, 0 to 31
	#[save(at = 0x34)]
	pub owner: i32,
	/// 0x038, a RACE record's index, the owner's unless spawned otherwise
	#[save(at = 0x38)]
	pub race: i32,
	/// 0x03c, -1, or 0x4b for a barbarian's spawned without one
	#[save(at = 0x3c)]
	pub barbarian_tribe: i32,
	/// 0x040, a PRTO record's index
	#[save(at = 0x40)]
	pub r#type: i32,
	/// 0x044, an EXPR record's index
	#[save(at = 0x44)]
	pub experience: i32,
	/// 0x048, flags
	#[save(at = 0x48)]
	pub status: u32,
	/// 0x04c, hit points lost
	#[save(at = 0x4c)]
	pub damage: i32,
	/// 0x050, in thirds of a move
	#[save(at = 0x50)]
	pub moves_used: i32,
	/// 0x054, a worker's turns of work on its job
	#[save(at = 0x54)]
	pub job_progress: i32,
	/// 0x058, a worker's job, the map's index of it, or -1
	#[save(at = 0x58)]
	pub job: i32,
	/// 0x05c, the unit the player has selected
	#[save(at = 0x5c)]
	pub selected: u8,
	/// 0x05d, in the animator's list of units whose moves it animates
	/// (unit_set_moving)
	#[save(at = 0x5d)]
	pub moving: u8,
	/// 0x060, the id of the army or transport it is in, or -1
	#[save(at = 0x60)]
	pub container: i32,
	/// 0x064, its orders: Unit's states
	#[save(at = 0x64)]
	pub state: i32,
	/// 0x068
	#[save(at = 0x68)]
	pub automated: u8,
	/// 0x06c, the tile of its last air recon, -1 for none
	#[save(at = 0x6c)]
	pub recon_x: i32,
	/// 0x070
	#[save(at = 0x70)]
	pub recon_y: i32,
	/// 0x074, a name of its own, or empty [guess: 0x3c bytes]
	#[save(at = 0x74)]
	pub name: FixedString<0x3c>,
	/// 0x0b0, the go-to's destination, -1 for none
	#[save(at = 0xb0)]
	pub goto_x: i32,
	/// 0x0b4
	#[save(at = 0xb4)]
	pub goto_y: i32,
	/// 0x0b8, a tile slot 0x60 gives it, -1 for none [guess: what for]
	#[save(at = 0xb8)]
	pub target_x: i32,
	/// 0x0bc
	#[save(at = 0xbc)]
	pub target_y: i32,
	/// 0x0c0, the go-to's directions, taken from the end
	#[save(at = 0xc0)]
	#[hash(custom)]
	pub path: Array<i8, 0x100>,
	/// 0x1c0
	#[save(at = 0x1c0)]
	pub path_length: i32,
	/// 0x1c4, the id of the unit it escorts, or -1
	#[save(at = 0x1c4)]
	pub escortee: i32,
	/// 0x1c8, a city's id, or -1 [guess: an AI worker's city]
	#[save(at = 0x1c8)]
	pub ai_city: i32,
	/// 0x1cc, nothing of the unit's writes it; saved
	#[save(at = 0x1cc)]
	#[hash(skip)]
	pub unknown_1cc: i32,
	/// 0x1d0, an army's: the id of its best defender, or -1
	#[save(at = 0x1d0)]
	pub army_top_defender: i32,
	/// 0x1d4, an army's: the units added to it
	#[save(at = 0x1d4)]
	pub army_size: i32,
	/// 0x1d8, the escorter of a record before the save format 0x18, or -1
	#[save(at = 0x1d8)]
	pub old_escorter: i32,
	/// 0x1dc, set while some of the unit's methods run [guess]
	#[save(at = 0x1dc)]
	pub unknown_1dc: u8,
	/// 0x1e0, the tile its automatic bombardment aims at, -1 for none
	#[save(at = 0x1e0)]
	pub bombard_x: i32,
	/// 0x1e4
	#[save(at = 0x1e4)]
	pub bombard_y: i32,
	/// 0x1e8, it moves with the units it escorts [guess]
	#[save(at = 0x1e8)]
	pub group_move: u8,
	/// 0x1ea, a PRTO index of a unit it carries, or -1 [guess: princesses]
	#[save(at = 0x1ea)]
	pub captive_type: i16,
	/// 0x1ec, that unit's race, or -1
	#[save(at = 0x1ec)]
	pub captive_race: i8,
	/// 0x1ed, cleared as its turn starts [guess]; halves its defence
	#[save(at = 0x1ed)]
	pub unknown_1ed: u8,
	/// 0x1f0, the UNIT record's: Unit::current_record_version
	#[save(at = 0x1f0)]
	pub record_version: i32,
	/// 0x1f4, a great leader's kind: Unit's leader kinds, 0 for none
	#[save(at = 0x1f4)]
	pub leader_kind: i32,
	/// 0x1f8, "IDLS"
	pub escorters: UnitEscorters,
	/// 0x22c, 0 from the constructor; not saved
	pub unknown_22c: i32,
	/// 0x230, set when an attack is queued (0x005b62d3, 0x0047a498)
	pub attack_direction: i32,
	/// 0x234, the queued attack's target (0x005b62df)
	pub attack_target_x: i32,
	/// 0x238, the queued attack's target (0x005b62d9)
	pub attack_target_y: i32,
	/// 0x23c, 0
	pub unknown_23c: i32,
	/// 0x240, 0
	pub unknown_240: i32,
	/// 0x244, 0
	pub unknown_244: u8,
	/// 0x248, a network game's battle's other unit's id, or -1
	pub opponent: i32,
	/// 0x24c, 0
	pub unknown_24c: u8,
	/// 0x24d, 0; set_state picks an animation by it
	pub unknown_24d: u8,
	/// 0x24e, 0
	pub unknown_24e: u8,
	/// 0x24f, 0
	pub unknown_24f: u8,
	/// 0x250, 0
	pub unknown_250: u8,
	/// 0x254, the target tile's holder (0x005b92e5, 0x004a55eb)
	pub attack_target_holder: i32,
	/// 0x258, a network game's: it may act (`crate::unit::unit_orders`) and
	/// its attack is animated (Animator::draw_units); 1 from init, cleared
	/// as its air strike is sent to the others
	/// (`crate::unit::unit_strikes`), set by unit_set_network_ready
	/// (0x005cd490)
	pub network_ready: u8,
	/// 0x259, a cruise missile whose death has played
	/// (`crate::combat::strike_animations`, 0x005c928e), which the animator
	/// no longer gathers (Animator::collect_units); 0 from init and spawn
	pub spent: u8,
	/// 0x25c, nothing of the constructor's [guess: where it was last drawn]
	#[hash(skip)]
	pub screen_rect: [i32; 4],
	/// 0x26c, from init
	#[hash(skip)]
	pub unknown_26c: [i32; 4],
	/// 0x27c
	pub animation: Animation,
}

// The go-to's path is its first path_length directions, of which it takes
// the last next; where the unit was drawn is not the game's.
impl Visit for Unit {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.fields(self);
		let n = self.path_length;
		h.group("path", |h| {
			let mut i = 0;
			while i < n && i < self.path.len() as i32 {
				h.at(i64::from(i), &self.path[i as usize]);
				i += 1;
			}
		});
	}
}

impl Unit {
	/// The UNIT record's format that the game writes: from 2 on, the
	/// escorters follow it.
	pub const current_record_version: i32 = 2;
	/// The flag of `status` that a unit which made a great military leader
	/// has (`crate::combat::combat_credit`), which keeps it from making
	/// another.
	pub const made_leader: u32 = 0x20;
	/// The flag of `status` that mp_send_build_city (0x00470fd6) sets once
	/// it sends the unit's founding of a city, and sends none while it is
	/// set.
	pub const founding_sent: u32 = 0x200;

	// The orders in `state` that the code compares with. Its other values
	// are workers' jobs, automation and the like.
	/// What set_state(0) gives, as clear_orders does.
	pub const no_orders: i32 = 0x00;
	/// [guess]
	pub const fortified: i32 = 0x01;
	/// A worker's job from here to last_job, of the standing orders' first
	/// pass.
	pub const first_job: i32 = 0x02;
	pub const last_job: i32 = 0x0e;
	pub const sentry: i32 = 0x0f;
	pub const go_to: i32 = 0x10;
	// The orders that the carrying out of its orders handles (C3X's names
	// but for the raid's [guess]): `crate::unit::unit_orders`.
	pub const road_to: i32 = 0x11;
	pub const railroad_to: i32 = 0x12;
	pub const colony: i32 = 0x13;
	pub const irrigate: i32 = 0x14;
	pub const trade_routes: i32 = 0x15;
	pub const clear_forest: i32 = 0x16;
	pub const clear_swamp: i32 = 0x17;
	pub const clear_pollution: i32 = 0x18;
	pub const city_tiles: i32 = 0x19;
	pub const explore: i32 = 0x1a;
	pub const heal: i32 = 0x1b;
	/// From an enemy near.
	pub const fleeing: i32 = 0x1c;
	/// C3X's: of a person's automated workers.
	pub const fleeing_1d: i32 = 0x1d;
	pub const raiding: i32 = 0x1e;
	pub const auto_bombard: i32 = 0x1f;
	pub const auto_air_bombard: i32 = 0x20;
	pub const auto_precision_strike: i32 = 0x21;
	/// What set_state gives a unit without moves left.
	pub const exhausted: i32 = 0x22;

	// Bits of `leader_kind`.
	pub const military_leader: i32 = 1;
	pub const scientific_leader: i32 = 2;

	// The vtable's slots (thiscall). 0 to 0x10 are DataIO's (DataIO's
	// slots). The base's are pure from 0x14 on.
	/// (flags)
	pub const scalar_deleting_destructor: u32 = 0x00;
	/// (write, bytes)
	pub const serialize: u32 = 0x04;
	/// (bytes) -> bytes written
	pub const write_slot: u32 = 0x08;
	/// (bytes) -> bytes read
	pub const read_slot: u32 = 0x0c;
	/// () -> bytes
	pub const record_size_slot: u32 = 0x10;
	/// () -> how many escorters it wants
	pub const escorts_needed_slot: u32 = 0x14;
	/// () -> its worth to escort: cost and passengers over defence
	pub const escort_worth_slot: u32 = 0x18;
	/// () -> its strength as an escort: defence and air defence
	pub const escort_strength_slot: u32 = 0x1c;
	/// () -> bool, against escorts_needed
	pub const has_enough_escorts_slot: u32 = 0x20;
	/// (any*, moving*): whether an escorter is with it, and one may move
	pub const escorts_with_it_slot: u32 = 0x24;
	/// (x, y): an AI's pillage of a tile of a player at war
	pub const ai_pillage_at_slot: u32 = 0x28;
	/// (x, y, City* or 0) -> its AI's value of a telepad's site
	pub const ai_site_value_slot: u32 = 0x2c;
	/// (x, y) -> its AI's value of a tile, from ai_site_value
	pub const ai_tile_value_slot: u32 = 0x30;
	/// () -> the landmass of its city's sea or its tile's water, or -1
	pub const adjacent_sea_slot: u32 = 0x34;
	/// (unit) -> bool, whether the transport takes the unit
	pub const takes_aboard_slot: u32 = 0x38;
	/// (player, by_contact) -> bool
	pub const is_enemy_of_player_slot: u32 = 0x3c;
	/// (Unit*, by_contact) -> bool, through is_enemy_of_player
	pub const is_enemy_of_unit_slot: u32 = 0x40;
	/// (): its AI's upgrade where it may
	pub const ai_upgrade_slot: u32 = 0x44;
	/// (Unit* other) -> bool, units::has_strong_escorts
	pub const has_strong_escorts_slot: u32 = 0x48;
	/// (direction, fast): Unit::step, moves to the neighbouring tile; the
	/// go-to's
	pub const step_slot: u32 = 0x4c;
	/// (x, y, Unit* telepad): Unit::teleport
	pub const teleport_slot: u32 = 0x50;
	/// (): the unit's turn, its orders carried out
	pub const take_turn_slot: u32 = 0x54;
	/// (pass, 0 to 14): take_turn if the type's AI strategy has the pass's
	/// bit
	pub const standing_orders_slot: u32 = 0x58;
	/// (): what `state` asks, auto-bombardment among it
	pub const carry_out_orders_slot: u32 = 0x5c;
	/// (x, y): target_x and target_y, for types with a flag
	pub const set_target_slot: u32 = 0x60;
	/// () -> bool, an escorter of its on its tile
	pub const escorter_here_slot: u32 = 0x64;
	/// (): no orders, not automated, not escorting
	pub const clear_orders_slot: u32 = 0x68;
	/// (Unit*) -> its AI's value of a target unit
	pub const ai_target_value_slot: u32 = 0x6c;
	pub const slot_count: u32 = 0x70 / 4;
}

/// A unit by id in a list of units.
pub fn find_unit(units: &IdList<UnitRef>, id: i32) -> Option<UnitRef> {
	units.object(id)
}

/// A slot of the units on each tile: the tile's next unit's slot, and a
/// unit's id.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Fields)]
pub struct TileUnitSlot {
	/// 0x0, the tile's next unit's slot, or -1
	pub next: i32,
	/// 0x4, a unit's id
	pub unit: i32,
}

/// The units on each tile (C3X's TileUnits): a static list by id
/// (0x00a52dd4) laid out as an IdList, but whose slots hold values. A
/// tile's `unit` is the slot of its first unit, and each slot the next
/// one's, so a tile's units are a chain.
#[derive(Clone, Default, Fields)]
pub struct TileUnits {
	pub vtable: Vtable,
	/// 0x04, `capacity` of them, or none
	#[hash(custom)]
	pub slots: Option<Vec<TileUnitSlot>>,
	/// 0x08
	pub free_head: i32,
	/// 0x0c
	pub free_count: i32,
	/// 0x10
	pub last: i32,
	/// 0x14
	pub capacity: i32,
	/// 0x18, the id a lookup outside the slots gives: -1
	pub no_unit: i32,
}

// Unit::enter copies the slots into a new table when it grows TileUnits.
impl Visit for TileUnits {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.fields(self);
		h.array("slots", self.slots.as_deref(), i64::from(self.capacity));
	}
}

/// What unit_holders_at finds of a tile, in a structure its callers keep in
/// their frames.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Fields)]
pub struct TileHolders {
	/// 0x00
	pub x: i32,
	/// 0x04
	pub y: i32,
	/// 0x08, the player whose units are there, or -1
	pub occupier: i32,
	/// 0x0c, the owner of its city, colony or barbarian camp (0), or -1
	pub owner: i32,
	/// 0x10, the owner if there is one, else the occupier
	pub holder: i32,
}

pub mod units {
	use super::{Unit, UnitRef, clamp_int};
	use crate::state::GameState;

	/// The hit points it has left, 0 to 9999.
	pub fn hit_points_left(gs: &mut GameState, u: UnitRef) -> i32 {
		let max = Unit::max_hit_points(gs, u);
		clamp_int(
			(max as u32).wrapping_sub(gs.units[u].damage as u32) as i32,
			0,
			9999,
		)
	}
}
