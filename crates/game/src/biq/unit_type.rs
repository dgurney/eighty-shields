//! The scenario's unit types, its PRTO section: one record per unit type,
//! whose fields are the file's from the record's length on. A unit's type
//! is its index in the scenario's array.

use civ3_base::crt::CrtFile;
use civ3_base::{F32, Fields, FixedString, fourcc};
use civ3_core::process::debug_output;

use crate::biq::reader::{RecordReader, read_header};
use crate::biq::records::{read_record, resize_array};
use crate::biq::version::ScenarioVersionInfo;
use crate::biq::writer::RecordWriter;
use crate::game::clamp_int;
use crate::scenario::Scenario;

const STR_NEW_PROTO: &[u8] = b"New Proto";

const STR_PRTO_TRANSLATING: &[u8] =
	b"[Scenario::loadPRTO()]: Translating Civ3 unit actions to Civ3X unit actions\n";
const STR_PRTO_V11_00: &[u8] = b"[Scenario::loadPRTO()]: Setting up data added in v11.00\n";
const STR_PRTO_V11_01: &[u8] = b"[Scenario::loadPRTO()]: Setting up data added in v11.01\n";
const STR_PRTO_V11_03: &[u8] = b"[Scenario::loadPRTO()]: Setting up data added in v11.03\n";
const STR_PRTO_V11_05: &[u8] = b"[Scenario::loadPRTO()]: Setting up data added in v11.05\n";
const STR_PRTO_V2_11: &[u8] = b"[Scenario::loadPRTO()]: Setting up data added in v2.11\n";

/// The worker actions whose units have a worker strength when the file
/// gives none: those of terraforming.
const TERRAFORMING_ACTIONS: u32 = 0x1e7fd;

/// MSVC 6's std::vector<int>, which this header declares and
/// `int_vector` ports.
pub use crate::int_vector::IntVector;

/// A list of a unit type's record, as the file has it: a field of its own,
/// then the count and the ints, which the vector holds.
#[derive(Fields, Clone, Default, PartialEq)]
pub struct IntList {
	/// 0x00, 1 in every record of conquests.biq
	pub list_header: i32,
	/// 0x04
	pub count: i32,
	/// 0x08
	pub items: IntVector,
}

impl IntList {
	/// The list's reset: a header of 1, no ints. The original leaves in
	/// eax the vector's old end if it had ints, else 0.
	pub fn reset(&mut self) {
		self.list_header = 1;
		self.count = 0;
		let v = &mut self.items;
		if v.first.is_some() && v.size() != 0 {
			v.last = 0;
		}
	}

	/// The list read by the record's reader `r`, which counts what is left
	/// of the record's length: the header, then the count and
	/// that many ints, while the record's length holds them; the vector
	/// grows or shrinks to the count first, new ints 0, and keeps those it
	/// does not read. A record with less than a dword left resets the list.
	pub fn read(&mut self, r: &mut RecordReader<'_>) {
		if r.left() < 4 {
			self.reset();
			return;
		}
		r.field_of(&mut self.list_header);
		if r.left() < 4 {
			return;
		}
		r.field_of(&mut self.count);
		// The record's argument slot, which the original keeps the 0 in whose
		// address the insert takes for new ints, and reads each int into.
		let mut slot = 0;
		let count = self.count as u32;
		let v = &mut self.items;
		if v.size() < count {
			let size = v.size();
			v.insert(v.last, count - size, slot);
		} else if v.first.is_some() && count < v.size() {
			v.last = count;
		}
		// Where the file ends before the record, fread reads short and the
		// int keeps what the slot held: the last int read, or for the first
		// the 0 above.
		for i in 0..self.count {
			if r.field_of(&mut slot)
				&& let Some(item) = self.items.items_mut().get_mut(i as usize)
			{
				*item = slot;
			}
		}
	}
}

/// A unit type. What the movement cost and the path search read of it:
/// `movement`, `unit_class`, `abilities`, `ai_strategies` (the workers' and
/// the settlers' bits) and `ignore_movement_cost`.
#[derive(Fields, Clone, Default, PartialEq)]
pub struct UnitPrototype {
	/// 0x000, of the record's length, the bytes not read
	pub unread: u32,
	/// 0x004, 1 for the units that exert one
	pub zone_of_control: i32,
	/// 0x008
	pub name: FixedString<32>,
	/// 0x028
	pub civilopedia_entry: FixedString<32>,
	/// 0x048
	pub bombard_strength: i32,
	/// 0x04c
	pub bombard_range: i32,
	/// 0x050, the units it carries
	pub capacity: i32,
	/// 0x054
	pub shield_cost: i32,
	/// 0x058
	pub defence: i32,
	/// 0x05c
	pub icon: i32,
	/// 0x060
	pub attack: i32,
	/// 0x064
	pub operational_range: i32,
	/// 0x068
	pub population_cost: i32,
	/// 0x06c
	pub rate_of_fire: i32,
	/// 0x070, in whole moves
	pub movement: i32,
	/// 0x074, a TECH record's index, or -1
	pub required_tech: i32,
	/// 0x078, a PRTO record's index, or -1
	pub upgrade_to: i32,
	/// 0x07c, GOOD records' indexes, or -1
	pub required_resources: [i32; 3],
	/// 0x088, a bit per ability: has_ability's 0 to 31
	pub abilities: u32,
	/// 0x08c, a bit per strategy
	pub ai_strategies: u32,
	/// 0x090, a bit per civilization
	pub available_to: u32,
	/// 0x094, a file's before 10.0, which the reader moves to `actions`
	pub old_orders: u32,
	/// 0x098, the same
	pub old_air_missions: u32,
	/// 0x09c, UnitPrototype::land, sea or air
	pub unit_class: i32,
	/// 0x0a0, the PRTO record it is a strategy of, or -1 for a type of its own
	pub base_type: i32,
	/// 0x0a4
	pub hit_point_bonus: i32,
	/// 0x0a8, a bit per action, by UnitPrototype::Actions
	pub actions: [u32; 5],
	/// 0x0bc
	pub bombard_effects: i32,
	/// 0x0c0, per TERR record
	pub ignore_movement_cost: [u8; 14],
	/// 0x0d0
	pub requires_support: i32,
	/// 0x0d4, UnitPrototype::current_cost_format: older ones count in tens
	pub cost_format: i32,
	/// 0x0d8, the tiles, in x and y, a telepad of the type carries over
	pub telepad_range: i32,
	/// 0x0dc
	pub unit_telepads: IntList,
	/// 0x0f4, a PRTO record's index, or -1
	pub enslave_results_in: i32,
	/// 0x0f8, PRTO records' indexes
	pub stealth_targets: IntList,
	/// 0x110
	pub building_telepads: IntList,
	/// 0x128
	pub creates_craters: u8,
	/// 0x12c
	pub worker_strength: F32,
	/// 0x130, has_ability's from 32 on
	pub more_abilities: u32,
	/// 0x134
	pub air_defence: i32,
}

impl UnitPrototype {
	pub const TAG: u32 = fourcc(b"PRTO");

	// unit_class (UnitPrototype::Class).
	pub const LAND: i32 = 0;
	pub const SEA: i32 = 1;
	pub const AIR: i32 = 2;
	// The words of `actions` (UnitPrototype::Actions). An action's id has the
	// word in its top 4 bits and the action's bit below them.
	pub const ORDERS: u32 = 0;
	pub const SPECIAL_ACTIONS: u32 = 1;
	pub const WORKER_ACTIONS: u32 = 2;
	pub const AIR_MISSIONS: u32 = 3;
	pub const ACTIONS_MIX: u32 = 4;
	pub const ACTION_BITS: u32 = 0x0fffffff;
	pub const LOAD_ACTION: u32 = 0x1000_0001;
	pub const UNLOAD_ACTION: u32 = 0x1000_0002;
	pub const AIRLIFT_ACTION: u32 = 0x1000_0004;
	pub const PILLAGE_ACTION: u32 = 0x1000_0008;
	pub const BOMBARD_ACTION: u32 = 0x1000_0010;
	pub const AIRDROP_ACTION: u32 = 0x1000_0020;
	pub const BUILD_ARMY_ACTION: u32 = 0x1000_0040;
	pub const HURRY_PRODUCTION_ACTION: u32 = 0x1000_0080;
	pub const UPGRADE_ACTION: u32 = 0x1000_0100;
	pub const RESCUE_CAPTIVE_ACTION: u32 = 0x1000_0200;
	pub const TELEPAD_ACTION: u32 = 0x1000_4000;
	pub const TELEPORT_ACTION: u32 = 0x1000_8000;
	pub const STEALTH_ATTACK_ACTION: u32 = 0x1001_0000;
	/// The editor's Charm checkbox selects special action bit 17.
	pub const CHARM_ACTION: u32 = 0x1002_0000;
	pub const ENSLAVE_ACTION: u32 = 0x1004_0000;
	/// Also gives the captor a second share of a city's gold.
	pub const COLLATERAL_DAMAGE_ACTION: u32 = 0x1008_0000;
	pub const SACRIFICE_ACTION: u32 = 0x1010_0000;
	pub const SCIENTIFIC_GOLDEN_AGE_ACTION: u32 = 0x1020_0000;
	pub const BUILD_COLONY_ACTION: u32 = 0x2000_0001;
	pub const BUILD_CITY_ACTION: u32 = 0x2000_0002;
	pub const JOIN_CITY_ACTION: u32 = 0x2000_1000;
	pub const BOMBING_MISSION: u32 = 0x3000_0001;
	pub const RECON_MISSION: u32 = 0x3000_0002;
	pub const AIR_SUPERIORITY_MISSION: u32 = 0x3000_0004;
	pub const REBASE_MISSION: u32 = 0x3000_0008;
	pub const PRECISION_STRIKE_MISSION: u32 = 0x3000_0010;
	pub const SENTRY_ENEMY_ONLY_ACTION: u32 = 0x4000_0001;
	// Abilities, by the index has_ability takes. The cruise missile's and
	// the nuclear weapon's are those prepare_bombard sends to cruise_missile
	// and nuke (unit_strikes); the great leader's the one the scientific
	// leader's age asks (can_perform_action's 0x10200000); the king's the
	// one whose last unit loses a regicide game (player_end).
	pub const WHEELED: u32 = 0;
	pub const FOOT_UNIT: u32 = 1;
	pub const BLITZ: u32 = 2;
	pub const CRUISE_MISSILE: u32 = 3;
	pub const ALL_TERRAIN_AS_ROADS: u32 = 4;
	pub const RADAR: u32 = 5;
	pub const AMPHIBIOUS: u32 = 6;
	pub const INVISIBLE: u32 = 7;
	pub const CARRIES_ONLY_AIRCRAFT: u32 = 8;
	pub const DRAFTABLE: u32 = 9;
	pub const IMMOBILE: u32 = 10;
	pub const SINKS_AT_SEA: u32 = 0x0b;
	pub const SINKS_IN_OCEAN: u32 = 0x0c;
	pub const FLAG_UNIT: u32 = 0x0d;
	pub const CARRIES_ONLY_FOOT_UNITS: u32 = 0x0e;
	pub const STARTS_GOLDEN_AGE: u32 = 0x0f;
	pub const NUCLEAR: u32 = 0x10;
	pub const HIDDEN_NATIONALITY: u32 = 0x11;
	pub const ARMY: u32 = 0x12;
	pub const GREAT_LEADER: u32 = 0x13;
	pub const INFINITE_BOMBARD_RANGE: u32 = 0x14;
	pub const STEALTH: u32 = 0x15;
	pub const DETECTS_INVISIBLE: u32 = 0x16;
	pub const TACTICAL_MISSILE: u32 = 0x17;
	pub const CARRIES_ONLY_TACTICAL_MISSILES: u32 = 0x18;
	/// The editor's names: a battle of two of them shows their attacks from
	/// their tiles (fight_animations' prepare_engagement), and one turns to face
	/// its target first (prepare_ranged_units_attack, draw_artillery_attack).
	pub const RANGED_ATTACK_ANIMATIONS: u32 = 0x19;
	pub const ROTATE_BEFORE_ATTACK: u32 = 0x1a;
	pub const LETHAL_LAND: u32 = 0x1b;
	pub const LETHAL_SEA: u32 = 0x1c;
	pub const KING: u32 = 0x1d;
	/// The strategy of ai_strategies that the reader gives a worker
	/// strength.
	pub const TERRAFORM: u32 = 12;
	pub const SETTLE: u32 = 13;
	pub const LEADER_STRATEGY: u32 = 14;
	/// The cost_format a record has after it is read; the reader multiplies
	/// the cost of a record of an older one by 10.
	pub const CURRENT_COST_FORMAT: i32 = 7;

	/// The constructor: the lists made empty (their vectors' constructors),
	/// then each list's reset and the record's. Its destructor is its lists'
	/// vectors', last first.
	pub fn new() -> Self {
		let mut t = Self::default();
		t.unit_telepads.reset();
		t.stealth_targets.reset();
		t.building_telepads.reset();
		t.reset();
		t
	}

	/// The translation of a file's actions before 10.0: the old orders' and
	/// air missions' bits become the actions' five words, and the old fields
	/// 0.
	pub fn upgrade_actions(&mut self) {
		let (orders, missions) = (self.old_orders, self.old_air_missions);
		self.actions = [0; 5];
		self.actions[Self::ORDERS as usize] = orders & 0x1f;
		self.actions[Self::SPECIAL_ACTIONS as usize] = orders >> 5 & 0x1ff;
		self.actions[Self::WORKER_ACTIONS as usize] = orders >> 14 & 0x1fff;
		self.actions[Self::AIR_MISSIONS as usize] = missions & 0x1f;
		self.actions[Self::ACTIONS_MIX as usize] = missions >> 5 & 0x3fff;
		self.old_air_missions = 0;
		self.old_orders = 0;
	}

	/// The reset: the default name and an empty entry, a movement of 1, no
	/// tech, upgrade or resources, every standard order, support required,
	/// the current cost format, a worker strength of 1, the first two lists
	/// empty and the rest 0. The third list and the old actions it leaves
	/// alone.
	pub fn reset(&mut self) {
		self.unread = 0;
		self.zone_of_control = 0;
		self.name.assign_padded(STR_NEW_PROTO);
		self.civilopedia_entry.assign_padded(b"");
		self.bombard_strength = clamp_int(0, 0, 1000);
		self.bombard_range = clamp_int(0, 0, 362);
		self.capacity = clamp_int(0, 0, 100);
		self.shield_cost = clamp_int(0, 0, 1000);
		self.defence = clamp_int(0, 0, 1000);
		self.icon = 0;
		self.attack = clamp_int(0, 0, 1000);
		self.operational_range = clamp_int(0, 0, 362);
		self.population_cost = clamp_int(0, 0, 255);
		self.rate_of_fire = clamp_int(0, 0, 10);
		self.movement = clamp_int(1, 1, 100);
		self.required_tech = -1;
		self.upgrade_to = -1;
		self.required_resources.fill(-1);
		self.abilities = 0;
		self.more_abilities = 0;
		self.ai_strategies = 0;
		self.available_to = 0;
		self.actions.fill(0);
		self.actions[Self::ORDERS as usize] = Self::ACTION_BITS;
		self.unit_class = Self::LAND;
		self.base_type = -1;
		self.hit_point_bonus = 0;
		self.bombard_effects = 0;
		self.requires_support = 1;
		self.ignore_movement_cost.fill(0);
		self.telepad_range = 0;
		self.unit_telepads.list_header = 1;
		self.unit_telepads.count = 0;
		self.unit_telepads.items.resize_entry(0, 0);
		self.enslave_results_in = -1;
		self.stealth_targets.list_header = 1;
		self.stealth_targets.count = 0;
		let targets = &mut self.stealth_targets.items;
		let size = targets.size();
		if size != 0 {
			let last = targets.last;
			targets.erase(0, last);
		}
		self.creates_craters = 0;
		self.cost_format = Self::CURRENT_COST_FORMAT;
		self.worker_strength = F32::new(1.0);
		self.air_defence = 0;
	}

	/// read(stream, version): the record from its length on, with the
	/// defaults of the fields a short record lacks; the cost of an older
	/// cost format in tens. The original's version argument is not used.
	pub fn read(&mut self, stream: &mut CrtFile) {
		let mut reader = RecordReader::new(stream, self.unread);
		reader.read_length();
		reader.field_of(&mut self.zone_of_control);
		if reader.field_of(&mut self.name) {
			reader.field_of(&mut self.civilopedia_entry);
		}
		let _ = reader.field_of(&mut self.bombard_strength)
			&& reader.field_of(&mut self.bombard_range)
			&& reader.field_of(&mut self.capacity)
			&& reader.field_of(&mut self.shield_cost)
			&& reader.field_of(&mut self.defence)
			&& reader.field_of(&mut self.icon)
			&& reader.field_of(&mut self.attack)
			&& reader.field_of(&mut self.operational_range)
			&& reader.field_of(&mut self.population_cost)
			&& reader.field_of(&mut self.rate_of_fire)
			&& reader.field_of(&mut self.movement)
			&& reader.field_of(&mut self.required_tech)
			&& reader.field_of(&mut self.upgrade_to);
		reader.field_of(&mut self.required_resources);
		let _ = reader.field_of(&mut self.abilities)
			&& reader.field_of(&mut self.ai_strategies)
			&& reader.field_of(&mut self.available_to)
			&& reader.field_of(&mut self.old_orders)
			&& reader.field_of(&mut self.old_air_missions)
			&& reader.field_of(&mut self.unit_class)
			&& reader.field_of(&mut self.base_type)
			&& reader.field_of(&mut self.hit_point_bonus);
		reader.field_of(&mut self.actions);
		reader.field_of(&mut self.bombard_effects);
		reader.field_of(&mut self.ignore_movement_cost);
		reader.field_of(&mut self.requires_support);
		if !reader.field_of(&mut self.cost_format) {
			self.cost_format = 0;
		}
		if !reader.field_of(&mut self.telepad_range) {
			self.telepad_range = 0;
		}
		// The lists share the record's count of what is left.
		self.unit_telepads.read(&mut reader);
		if !reader.field_of(&mut self.enslave_results_in) {
			self.enslave_results_in = -1;
		}
		self.stealth_targets.read(&mut reader);
		self.building_telepads.read(&mut reader);
		if !reader.field_of(&mut self.creates_craters) {
			self.creates_craters = 0;
		}
		if !reader.field_of(&mut self.worker_strength) {
			let worker = self.ai_strategies >> Self::TERRAFORM & 1 != 0
				|| self.actions[Self::WORKER_ACTIONS as usize] & TERRAFORMING_ACTIONS != 0;
			self.worker_strength = F32::new(if worker { 1.0 } else { 0.0 });
		}
		if !reader.field_of(&mut self.more_abilities) {
			self.more_abilities = 0;
		}
		if !reader.field_of(&mut self.air_defence) {
			self.air_defence = 0;
		}
		if self.cost_format < Self::CURRENT_COST_FORMAT {
			self.shield_cost *= 10;
		}
		self.cost_format = Self::CURRENT_COST_FORMAT;
		self.unread = reader.left();
		reader.finish();
	}

	/// Whether it has an ability: bit `ability` of `abilities`, from 32 on
	/// of `more_abilities`, the shift's count taken modulo 32.
	pub fn has_ability(&self, ability: i32) -> bool {
		let (bits, bit) = if ability < 32 {
			(self.abilities, ability)
		} else {
			(self.more_abilities, ability - 32)
		};
		bits & 1u32 << (bit as u32 & 31) != 0
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order; of each list its own field, its count and then `count` ints
	/// from the vector's first, whatever its size, each copied to a local
	/// and written from there, but only while the length so far is at least
	/// 4, as if it were the reader's test of what is left. An int past the
	/// vector's block, which the original reads from the heap after it, is
	/// written as 0.
	pub fn write(&self, file: &mut CrtFile) {
		let mut writer = RecordWriter::new(file);
		writer.one_field(&self.zone_of_control);
		writer.one_field(&self.name);
		writer.one_field(&self.civilopedia_entry);
		writer.one_field(&self.bombard_strength);
		writer.one_field(&self.bombard_range);
		writer.one_field(&self.capacity);
		writer.one_field(&self.shield_cost);
		writer.one_field(&self.defence);
		writer.one_field(&self.icon);
		writer.one_field(&self.attack);
		writer.one_field(&self.operational_range);
		writer.one_field(&self.population_cost);
		writer.one_field(&self.rate_of_fire);
		writer.one_field(&self.movement);
		writer.one_field(&self.required_tech);
		writer.one_field(&self.upgrade_to);
		writer.one_field(&self.required_resources);
		writer.one_field(&self.abilities);
		writer.one_field(&self.ai_strategies);
		writer.one_field(&self.available_to);
		writer.one_field(&self.old_orders);
		writer.one_field(&self.old_air_missions);
		writer.one_field(&self.unit_class);
		writer.one_field(&self.base_type);
		writer.one_field(&self.hit_point_bonus);
		writer.one_field(&self.actions);
		writer.one_field(&self.bombard_effects);
		writer.one_field(&self.ignore_movement_cost);
		writer.one_field(&self.requires_support);
		writer.one_field(&self.cost_format);
		writer.one_field(&self.telepad_range);
		write_list(&mut writer, &self.unit_telepads);
		writer.one_field(&self.enslave_results_in);
		write_list(&mut writer, &self.stealth_targets);
		write_list(&mut writer, &self.building_telepads);
		writer.one_field(&self.creates_craters);
		writer.one_field(&self.worker_strength);
		writer.one_field(&self.more_abilities);
		writer.one_field(&self.air_defence);
		writer.finish();
	}
}

impl Scenario {
	/// resize(count), the scenario's (records.rs).
	pub fn unit_types_resize(&mut self, count: i32) {
		resize_array(
			&mut self.unit_types,
			&mut self.unit_type_count,
			count,
			UnitPrototype::new,
		);
	}

	/// The PRTO section's reader: its tag again and count, the array made
	/// for them and each record read, counting the types of their own; then
	/// what files of older versions lack, version by version, as the
	/// original's notes say.
	pub fn read_unit_types(&mut self, file: &mut CrtFile) {
		// The tag and the count, which fread fills, are in the frame, and
		// the calls below them.
		self.unit_types_resize(read_header(file) as i32);
		let version = ScenarioVersionInfo::of(self);
		self.base_unit_type_count = 0;
		for i in 0..self.unit_type_count {
			let base_type = read_record(&mut self.unit_types, i as usize, |t| {
				t.read(file);
				t.base_type
			});
			if base_type == -1 {
				self.base_unit_type_count += 1;
			}
		}
		let count = self.unit_type_count;
		let types: &mut [UnitPrototype] = match self.unit_types.as_mut() {
			Some(types) => {
				let n = (count.max(0) as usize).min(types.len());
				&mut types[..n]
			}
			None => &mut [],
		};
		if version.below(10.0) {
			debug_output(STR_PRTO_TRANSLATING);
			for t in types.iter_mut() {
				t.upgrade_actions();
			}
		}
		if version.below(2.11) {
			debug_output(STR_PRTO_V2_11);
			for t in types.iter_mut() {
				let a = &mut t.actions;
				let special = a[UnitPrototype::SPECIAL_ACTIONS as usize];
				let worker = a[UnitPrototype::WORKER_ACTIONS as usize];
				let air = a[UnitPrototype::AIR_MISSIONS as usize];
				let mut add = |on: bool, bit: u32| {
					if on {
						a[UnitPrototype::ACTIONS_MIX as usize] |= bit;
					}
				};
				add(special >> 4 & 1 != 0, 0x2);
				add(worker & 5 != 0, 0x4);
				add(worker >> 2 & 1 != 0, 0x8);
				add(worker >> 3 & 1 != 0, 0x10);
				add(worker >> 2 & 1 != 0, 0x20);
				add(worker >> 6 & 1 != 0, 0x40);
				add(worker >> 7 & 1 != 0, 0x80);
				add(worker >> 8 & 1 != 0, 0x100);
				add(worker >> 10 & 1 != 0, 0x200);
				add(worker >> 11 & 1 != 0, 0x400);
				add(worker >> 11 & 1 != 0, 0x800);
				add(air & 1 != 0, 0x1000);
				add(air >> 4 & 1 != 0, 0x2000);
			}
		}
		let immobile =
			|prototype: &UnitPrototype| prototype.has_ability(UnitPrototype::IMMOBILE as i32);
		if version.below(11.0) {
			debug_output(STR_PRTO_V11_00);
			for t in types.iter_mut() {
				let orders = UnitPrototype::ORDERS as usize;
				let worker_actions = UnitPrototype::WORKER_ACTIONS as usize;
				let mix = UnitPrototype::ACTIONS_MIX as usize;
				if t.actions[orders] >> 2 & 1 != 0 {
					t.actions[orders] |= 0x40;
				}
				if t.ai_strategies >> 3 & 1 != 0 {
					t.actions[orders] |= 0x20;
				}
				if !immobile(t) && t.attack > 0 && t.unit_class == UnitPrototype::LAND {
					t.actions[UnitPrototype::SPECIAL_ACTIONS as usize] |= 0x200;
				}
				if t.ai_strategies >> UnitPrototype::TERRAFORM & 1 != 0 {
					t.actions[worker_actions] |= 0xe000;
				}
				if t.actions[orders] >> 6 & 1 != 0 {
					t.actions[mix] |= 0x1;
				}
				if t.actions[worker_actions] >> 11 & 1 != 0 {
					t.actions[mix] |= 0x4000;
				}
				if t.actions[orders] >> 4 & 1 != 0
					|| t.actions[UnitPrototype::AIR_MISSIONS as usize] >> 3 & 1 != 0
				{
					t.actions[mix] |= 0x8000;
				}
			}
		}
		if version.below(11.01) {
			debug_output(STR_PRTO_V11_01);
			for t in types.iter_mut() {
				if !immobile(t) {
					t.actions[UnitPrototype::ORDERS as usize] |= 0x20;
				}
			}
		}
		if version.below(11.03) {
			debug_output(STR_PRTO_V11_03);
			for t in types.iter_mut() {
				t.actions[UnitPrototype::ACTIONS_MIX as usize] |= 0x10000;
			}
		}
		if version.below(11.05) {
			debug_output(STR_PRTO_V11_05);
			for t in types.iter_mut() {
				if t.bombard_strength > 0 {
					t.bombard_effects = 1;
				}
			}
		}
	}
}

/// A list of the record: its own field, its count and `count` ints from
/// the vector's first (its block, past its size too), while the length so
/// far is at least 4.
fn write_list(w: &mut RecordWriter<'_>, l: &IntList) {
	w.one_field(&l.list_header);
	w.one_field(&l.count);
	for i in 0..l.count {
		if w.written() < 4 {
			continue;
		}
		let item = l
			.items
			.first
			.as_ref()
			.and_then(|block| block.get(i as usize))
			.copied()
			.unwrap_or(0);
		w.one_field(&item);
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<IntList>(
			0x18,
			&[("list_header", 0x00), ("count", 0x04), ("items", 0x08)],
		);
		crate::engine::check_layout::<UnitPrototype>(
			0x138,
			&[
				("unread", 0x000),
				("zone_of_control", 0x004),
				("name", 0x008),
				("civilopedia_entry", 0x028),
				("bombard_strength", 0x048),
				("bombard_range", 0x04c),
				("capacity", 0x050),
				("shield_cost", 0x054),
				("defence", 0x058),
				("icon", 0x05c),
				("attack", 0x060),
				("operational_range", 0x064),
				("population_cost", 0x068),
				("rate_of_fire", 0x06c),
				("movement", 0x070),
				("required_tech", 0x074),
				("upgrade_to", 0x078),
				("required_resources", 0x07c),
				("abilities", 0x088),
				("ai_strategies", 0x08c),
				("available_to", 0x090),
				("old_orders", 0x094),
				("old_air_missions", 0x098),
				("unit_class", 0x09c),
				("base_type", 0x0a0),
				("hit_point_bonus", 0x0a4),
				("actions", 0x0a8),
				("bombard_effects", 0x0bc),
				("ignore_movement_cost", 0x0c0),
				("requires_support", 0x0d0),
				("cost_format", 0x0d4),
				("telepad_range", 0x0d8),
				("unit_telepads", 0x0dc),
				("enslave_results_in", 0x0f4),
				("stealth_targets", 0x0f8),
				("building_telepads", 0x110),
				("creates_craters", 0x128),
				("worker_strength", 0x12c),
				("more_abilities", 0x130),
				("air_defence", 0x134),
			],
		);
	}
}
