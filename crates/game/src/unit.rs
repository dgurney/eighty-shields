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
pub mod unit_finds;
pub mod unit_id_list;
pub mod unit_life;
pub mod unit_move;
pub mod unit_moves;
pub mod unit_orders;
pub mod unit_protectors;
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
use crate::state::Array;
use crate::trash_array::TrashArray;

pub type UnitRef = Handle<Unit>;

/// The original `UnitBattleState`. Its target belongs to the queued attack,
/// while its enemy is the unit the network battle is currently resolving.
#[derive(Clone, Copy, Default, Fields)]
#[layout(size = 0x20)]
pub struct UnitBattleState {
	/// 0x00, blocks activation, movement, and teleportation.
	pub network_action_lock: i32,
	/// 0x04, -1 until an attack is queued.
	pub attack_direction: i32,
	/// 0x08, the target tile of that attack.
	pub target_x: i32,
	pub target_y: i32,
	/// 0x10, cleared together in Unit::Unit. Neither game reads these words.
	pub reserved: [i32; 2],
	/// 0x18, cleared when the multiplayer bombard result arrives.
	pub awaiting_defensive_bombard: u8,
	/// 0x1c, UnitBattleState::setEnemy stores the unit ID or -1 for no enemy.
	pub enemy_id: i32,
}

/// A unit's IDLS record (`protectors`), as the key of its `DataIO` slots:
/// the unit that holds it.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct ProtectorIdsOf(pub UnitRef);

/// The original `cIDList` in the unit's IDLS record contains protector IDs.
/// Free slots contain -1. The unit keeps these IDs across saves even when
/// some of its protectors are on other tiles.
#[derive(Clone, Default, Fields)]
pub struct IdList {
	/// 0x00, "IDLS"
	pub io: DataIOBase,
	/// 0x1c, 1 from the constructor; saved
	#[save(at = 0x1c)]
	pub list_header: i32,
	/// 0x20, the ids saved: the vector's size as reset
	#[save(at = 0x20)]
	pub count: i32,
	/// 0x24, one unit id per slot, -1 for a free slot
	#[hash(custom)]
	pub ids: IntVector,
}

impl Visit for IdList {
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
/// `protectors`.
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
	/// 0x064, the order code written by Unit::setOrders
	#[save(at = 0x64)]
	pub orders: i32,
	/// 0x068
	#[save(at = 0x68)]
	pub automated: u8,
	/// 0x06c, the tile of its last air recon, -1 for none
	#[save(at = 0x6c)]
	pub recon_x: i32,
	/// 0x070
	#[save(at = 0x70)]
	pub recon_y: i32,
	/// 0x074, custom unit name, or empty.
	#[save(at = 0x74)]
	pub name: FixedString<0x3c>,
	/// 0x0b0, the go-to's destination, -1 for none
	#[save(at = 0xb0)]
	pub goto_x: i32,
	/// 0x0b4
	#[save(at = 0xb4)]
	pub goto_y: i32,
	/// 0x0b8, the settler's intended city site or the transport's landing
	/// tile. The transport's own go-to can end offshore.
	#[save(at = 0xb8)]
	pub ai_target_x: i32,
	/// 0x0bc
	#[save(at = 0xbc)]
	pub ai_target_y: i32,
	/// 0x0c0, the go-to's directions, taken from the end
	#[save(at = 0xc0)]
	#[hash(custom)]
	pub path: Array<i8, 0x100>,
	/// 0x1c0
	#[save(at = 0x1c0)]
	pub path_length: i32,
	/// 0x1c4, the id of the unit it escorts, or -1
	#[save(at = 0x1c4)]
	pub protected_unit_id: i32,
	/// 0x1c8, the city assigned to an AI or automated worker, or -1.
	#[save(at = 0x1c8)]
	pub worker_city_id: i32,
	/// 0x1cc, the original saves this word without initializing it.
	#[save(at = 0x1cc)]
	#[hash(skip)]
	pub unused_saved_word: i32,
	/// 0x1d0, an army's: the id of its best defender, or -1
	#[save(at = 0x1d0)]
	pub army_top_defender: i32,
	/// 0x1d4, an army's: the units added to it
	#[save(at = 0x1d4)]
	pub army_size: i32,
	/// 0x1d8, the protector of a record before the save format 0x18, or -1
	#[save(at = 0x1d8)]
	pub old_protector: i32,
	/// 0x1dc, gives this unit priority over idle units in its stack
	#[save(at = 0x1dc)]
	pub animating_action: u8,
	/// 0x1e0, the tile its automatic bombardment aims at, -1 for none
	#[save(at = 0x1e0)]
	pub bombard_x: i32,
	/// 0x1e4
	#[save(at = 0x1e4)]
	pub bombard_y: i32,
	/// 0x1e8, set for a stack move and cleared by `Unit::removeFromStack`.
	#[save(at = 0x1e8)]
	pub stack_move: u8,
	/// 0x1ea, the PRTO index of the captured flag unit (princess), or -1.
	#[save(at = 0x1ea)]
	pub princess_type: i16,
	/// 0x1ec, the flag unit's RACE index. `Unit::getPrincessWho` resolves
	/// it to a player. A value of -1 means no flag is carried.
	#[save(at = 0x1ec)]
	pub princess_race: i8,
	/// 0x1ed, Charm halves defence until the unit's next turn
	#[save(at = 0x1ed)]
	pub charmed: u8,
	/// 0x1f0, the UNIT record's: Unit::current_record_version
	#[save(at = 0x1f0)]
	pub record_version: i32,
	/// 0x1f4, a great leader's kind: Unit's leader kinds, 0 for none
	#[save(at = 0x1f4)]
	pub leader_kind: i32,
	/// 0x1f8, "IDLS"
	pub protectors: IdList,
	/// 0x22c, the attack being resolved, outside the saved UNIT record.
	pub battle: UnitBattleState,
	/// 0x24c, prevents selecting the same unit twice when building the cycle
	pub in_selection_cycle: u8,
	/// 0x24d, the animator owns the current animation, so state changes queue
	pub has_animation_focus: u8,
	/// 0x24e, collected separately through the animator's battle list
	pub in_battle_animation: u8,
	/// 0x24f, only the destination is visible to the screen player
	pub entering_sight: u8,
	/// 0x250, only the origin is visible to the screen player
	pub leaving_sight: u8,
	/// 0x254, the target tile's holder (0x005b92e5, 0x004a55eb)
	pub attack_target_holder: i32,
	/// 0x258, a network game's: it may act (`crate::unit::unit_orders`) and
	/// its attack is animated (ConsoleRender::draw_visible_units); 1 from init, cleared
	/// as its air strike is sent to the others
	/// (`crate::unit::unit_strikes`), set by unit_set_network_ready
	/// (0x005cd490)
	pub network_ready: u8,
	/// 0x259, a cruise missile whose death has played
	/// (`crate::combat::strike_animations`, 0x005c928e), which the animator
	/// no longer gathers (ConsoleRender::update_visible_units); 0 from init and spawn
	pub spent: u8,
	/// 0x25c, bounds of the last frame, including its marker
	#[hash(skip)]
	pub screen_rect: [i32; 4],
	/// 0x26c, initialized to an empty rectangle with inverted bounds
	#[hash(skip)]
	pub unused_screen_rect: [i32; 4],
	/// 0x27c
	pub animation: Animation,
}

// The go-to's path is its first path_length directions, of which it takes
// the last next; where the unit was drawn is not the game's.
impl Visit for Unit {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.fields(self);
		let n = usize::try_from(self.path_length).unwrap_or(0);
		h.group("path", |h| {
			for (i, direction) in self.path.iter().take(n).enumerate() {
				h.at(i as i64, direction);
			}
		});
	}
}

impl Unit {
	/// The UNIT record's format that the game writes: from 2 on, the
	/// protectors follow it.
	pub const CURRENT_RECORD_VERSION: i32 = 2;
	/// A unit can bombard defensively only once per turn.
	pub const DEFENSIVE_BOMBARD_USED: u32 = 0x40;
	/// Console::automateEmptyOnly sets this for the worker's No Altering
	/// command. A city assignment can use the same restriction.
	pub const NO_ALTERING: u32 = 1 << 4;
	/// Both sentry commands fortify the unit. The status bits select what wakes it.
	pub const SENTRY_ANY: u32 = 0x80;
	pub const SENTRY_ENEMY_ONLY: u32 = 0x100;
	pub const SENTRY_FLAGS: u32 = Self::SENTRY_ANY | Self::SENTRY_ENEMY_ONLY;
	/// The flag of `status` that a unit which made a great military leader
	/// has (`crate::combat::combat_credit`), which keeps it from making
	/// another.
	pub const MADE_LEADER: u32 = 0x20;
	/// The flag of `status` that mp_send_build_city (0x00470fd6) sets once
	/// it sends the unit's founding of a city, and sends none while it is
	/// set.
	pub const FOUNDING_SENT: u32 = 0x200;

	// The orders in `orders` that the code compares with. Its other values
	// are workers' jobs, automation and the like.
	pub const NO_ORDERS: i32 = 0x00;
	pub const FORTIFIED: i32 = 0x01;
	/// A worker's job from here to last_job, of the standing orders' first
	/// pass.
	pub const FIRST_JOB: i32 = 0x02;
	pub const LAST_JOB: i32 = 0x0e;

	/// Worker orders use the TFRM record index after the two non-job orders.
	pub const fn orders_for_job(job: i32) -> i32 {
		Self::FIRST_JOB + job
	}

	pub const AIR_SUPERIORITY: i32 = 0x0f;
	pub const GO_TO: i32 = 0x10;
	// UnitAI::AI_action dispatches each order to its AI_do method.
	pub const ROAD_TO: i32 = 0x11;
	pub const RAILROAD_TO: i32 = 0x12;
	pub const COLONY: i32 = 0x13;
	pub const IRRIGATE: i32 = 0x14;
	pub const BUILD_TRADE_NETWORK: i32 = 0x15;
	pub const CLEAR_FOREST: i32 = 0x16;
	pub const CLEAR_JUNGLE: i32 = 0x17;
	pub const CLEAR_POLLUTION: i32 = 0x18;
	pub const IMPROVE_CITY: i32 = 0x19;
	pub const EXPLORE: i32 = 0x1a;
	pub const HEAL: i32 = 0x1b;
	/// Flee only if an enemy is nearby and the unit lacks an escort.
	pub const FIND_SAFETY: i32 = 0x1c;
	/// Run the retreat order even if no enemy is nearby.
	pub const GO_TO_NEAREST_CITY: i32 = 0x1d;
	pub const PILLAGE_GOODS: i32 = 0x1e;
	pub const AUTO_BOMBARD: i32 = 0x1f;
	pub const AUTO_AIR_BOMBARD: i32 = 0x20;
	pub const AUTO_PRECISION_STRIKE: i32 = 0x21;
	/// What set_state gives a unit without moves left.
	pub const EXHAUSTED: i32 = 0x22;

	// Bits of `leader_kind`.
	pub const MILITARY_LEADER: i32 = 1;
	pub const SCIENTIFIC_LEADER: i32 = 2;

	// The vtable's slots (thiscall). 0 to 0x10 are DataIO's (DataIO's
	// slots). The base's are pure from 0x14 on.
	/// (flags)
	pub const SCALAR_DELETING_DESTRUCTOR: u32 = 0x00;
	/// (write, bytes)
	pub const SERIALIZE: u32 = 0x04;
	/// (bytes) -> bytes written
	pub const WRITE_SLOT: u32 = 0x08;
	/// (bytes) -> bytes read
	pub const READ_SLOT: u32 = 0x0c;
	/// () -> bytes
	pub const RECORD_SIZE_SLOT: u32 = 0x10;
	/// `UnitAI::AI_getMaxNumProtectors`
	/// () -> how many protectors it wants
	pub const AI_MAX_NUM_PROTECTORS_SLOT: u32 = 0x14;
	/// `UnitAI::AI_requiredProtectionVal`
	/// () -> its worth to escort: cost and passengers over defence
	pub const AI_REQUIRED_PROTECTION_VALUE_SLOT: u32 = 0x18;
	/// `UnitAI::AI_providedProtectionVal`
	/// () -> its strength as an escort: defence and air defence
	pub const AI_PROVIDED_PROTECTION_VALUE_SLOT: u32 = 0x1c;
	/// `UnitAI::AI_hasEnoughProtectorsThankYou`
	/// () -> bool, against ai_max_num_protectors
	pub const AI_HAS_ENOUGH_PROTECTORS_SLOT: u32 = 0x20;
	/// `UnitAI::AI_checkProtectorStatus`
	/// (any*, moving*): whether a protector is present and whether one can move
	pub const AI_CHECK_PROTECTOR_STATUS_SLOT: u32 = 0x24;
	/// `UnitAI::AI_scorchedEarth`
	/// (x, y): an AI's pillage of a tile of a player at war
	pub const AI_SCORCHED_EARTH_SLOT: u32 = 0x28;
	/// `UnitAI::AI_teleportVal`
	/// (x, y, City* or 0) -> its AI's value of a telepad's site
	pub const AI_TELEPORT_VALUE_SLOT: u32 = 0x2c;
	/// `UnitAI::AI_telepadVal`
	/// (x, y) -> its AI's value of a tile, from ai_teleport_value
	pub const AI_TELEPAD_VALUE_SLOT: u32 = 0x30;
	/// `UnitAI::AI_getWaterCont`
	/// () -> the landmass of its city's sea or its tile's water, or -1
	pub const AI_WATER_CONTINENT_SLOT: u32 = 0x34;
	/// `UnitAI::AI_isRecruiting`
	/// (unit) -> bool, whether the transport takes the unit
	pub const AI_IS_RECRUITING_SLOT: u32 = 0x38;
	/// `UnitAI::AI_attackWhom`
	/// (player, by_contact) -> bool
	pub const AI_ATTACK_WHOM_SLOT: u32 = 0x3c;
	/// `UnitAI::AI_attackWhomUnit`
	/// (Unit*, by_contact) -> bool, through ai_attack_whom
	pub const AI_ATTACK_WHOM_UNIT_SLOT: u32 = 0x40;
	/// `UnitAI::AI_upgrade`
	/// (): its AI's upgrade where it may
	pub const AI_UPGRADE_SLOT: u32 = 0x44;
	/// `UnitAI::AI_hasHealthyProtectorCloserThan`
	/// (Unit* other) -> bool, units::ai_has_healthy_protector_closer_than
	pub const AI_HAS_HEALTHY_PROTECTOR_CLOSER_THAN_SLOT: u32 = 0x48;
	/// `UnitAI::AI_moveUnit`
	/// (direction, fast): Unit::ai_move_unit, moves to the neighbouring tile; the
	/// go-to's
	pub const AI_MOVE_UNIT_SLOT: u32 = 0x4c;
	/// `UnitAI::AI_teleportUnit`
	/// (x, y, Unit* telepad): Unit::ai_teleport_unit
	pub const AI_TELEPORT_UNIT_SLOT: u32 = 0x50;
	/// `UnitAI::AI_veh`
	/// (): the unit's turn, its orders carried out
	pub const AI_TAKE_TURN_SLOT: u32 = 0x54;
	/// `UnitAI::AI_singleMove`
	/// (pass, 0 to 14): ai_take_turn if the type's AI strategy has the pass's
	/// bit
	pub const AI_SINGLE_MOVE_SLOT: u32 = 0x58;
	/// `UnitAI::AI_action`
	/// (): what `orders` asks, auto-bombardment among it
	pub const AI_ACTION_SLOT: u32 = 0x5c;
	/// `UnitAI::AI_exitTransport`
	/// (x, y): assign the landing tile to a settler
	pub const AI_EXIT_TRANSPORT_SLOT: u32 = 0x60;
	/// `UnitAI::AI_beingProtected`
	/// () -> bool, has a protector on the same tile
	pub const AI_BEING_PROTECTED_SLOT: u32 = 0x64;
	/// `UnitAI::AI_vehWake`
	/// (): no orders, not automated, not escorting
	pub const AI_WAKE_SLOT: u32 = 0x68;
	/// `UnitAI::AI_assassinTargetValue`
	/// (Unit*) -> its AI's value of a target unit
	pub const AI_ASSASSIN_TARGET_VALUE_SLOT: u32 = 0x6c;
	pub const SLOT_COUNT: u32 = 0x70 / 4;
}

/// A unit by id in a list of units.
pub fn find_unit(units: &TrashArray<UnitRef>, id: i32) -> Option<UnitRef> {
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

/// A `DLinkedArray<int>` at 0x00a52dd4. Each tile's `stack_index`
/// points to its first occupied slot. Each slot contains a unit ID and the
/// index of the next slot.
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

/// Both overloads of Unit::getDestInfo fill this five-word DestInfo_tag
/// before checking movement or combat at the destination.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Fields)]
pub struct DestinationInfo {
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
	pub fn hit_points_left(gs: &mut GameState, unit: UnitRef) -> i32 {
		let max = Unit::max_hit_points(gs, unit);
		clamp_int(
			(max as u32).wrapping_sub(gs.units[unit].damage as u32) as i32,
			0,
			9999,
		)
	}
}
