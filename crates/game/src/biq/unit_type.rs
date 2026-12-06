//! The scenario's unit types, its PRTO section: one record per unit type,
//! whose fields are the file's from the record's length on. A unit's type
//! is its index in the scenario's array.

use civ3_base::crt::CrtFile;
use civ3_base::crt::streams::{at_eof, fread};
use civ3_base::{F32, Fields, FixedString, fourcc, string};
use civ3_core::process::debug_output;
use civ3_engine::game::folded_methods::method_noop_2;
use civ3_engine::timer::Word;

use crate::biq::reader::RecordReader;
use crate::biq::records::{read_record, resize_array};
use crate::biq::version::Version;
use crate::biq::writer::RecordWriter;
use crate::game::clamp_int;
use crate::int_vector;
use crate::scenario::Scenario;

string!(str_new_proto = b"New Proto");
string!(
	str_prto_translating =
		b"[Scenario::loadPRTO()]: Translating Civ3 unit actions to Civ3X unit actions\n"
);
string!(str_prto_v11_00 = b"[Scenario::loadPRTO()]: Setting up data added in v11.00\n");
string!(str_prto_v11_01 = b"[Scenario::loadPRTO()]: Setting up data added in v11.01\n");
string!(str_prto_v11_03 = b"[Scenario::loadPRTO()]: Setting up data added in v11.03\n");
string!(str_prto_v11_05 = b"[Scenario::loadPRTO()]: Setting up data added in v11.05\n");
string!(str_prto_v2_11 = b"[Scenario::loadPRTO()]: Setting up data added in v2.11\n");

/// The worker actions whose units have a worker strength when the file
/// gives none: those of terraforming.
const terraforming_actions: u32 = 0x1e7fd;

/// MSVC 6's std::vector<int>, which this header declares and
/// `int_vector` ports.
pub use crate::int_vector::IntVector;

/// A list of a unit type's record, as the file has it: a field of its own,
/// then the count and the ints, which the vector holds.
#[derive(Fields, Clone, Default, PartialEq)]
pub struct IntList {
	/// 0x00, 1 in every record of conquests.biq
	pub unknown_0: i32,
	/// 0x04
	pub count: i32,
	/// 0x08
	pub items: IntVector,
}

impl IntList {
	/// The list's reset: its own field 1, no ints. The original leaves in
	/// eax the vector's old end if it had ints, else 0.
	pub fn reset(&mut self) {
		self.unknown_0 = 1;
		self.count = 0;
		let v = &mut self.items;
		if v.first.is_none() || v.size() == 0 {
			return;
		}
		v.last = 0;
	}

	/// The list read from `stream`, what is left of the record's length at
	/// `unread`: the list's own field, then the count and that many ints,
	/// while the record's length holds them; the vector grows or shrinks to
	/// the count first, new ints 0, and keeps those it does not read. A
	/// record with less than a dword left resets the list. The ints the
	/// vector drops go to the destroy of ints, an empty function
	/// (method_noop_2), given their places as the vector's indices.
	pub fn read(&mut self, stream: &mut CrtFile, unread: &mut u32) {
		// The record's argument slot, which the original keeps the 0 in whose
		// address the insert takes for new ints, and reads each int into.
		let mut slot: i32;
		let mut r = RecordReader::new(stream, *unread);
		if r.left() < 4 {
			self.unknown_0 = 1;
			self.count = 0;
			let v = &mut self.items;
			if v.first.is_none() || v.size() == 0 {
				return;
			}
			// The copy of the ints from the end to the end leaves the start.
			let start = int_vector::copy(&[], &mut []) as u32;
			let last = v.last;
			method_noop_2(Word::Integer(start), Word::Integer(last));
			v.last = start;
			return;
		}
		r.field_of(&mut self.unknown_0);
		if r.left() < 4 {
			*unread = r.left();
			return;
		}
		r.field_of(&mut self.count);
		slot = 0;
		let count = self.count as u32;
		let v = &mut self.items;
		if v.size() < count {
			let size = v.size();
			v.insert(v.last, count - size, slot);
		} else if v.first.is_some() && count < v.size() {
			method_noop_2(Word::Integer(count), Word::Integer(v.last));
			v.last = count;
		}
		// Where the file ends before the record, fread reads short and the
		// int keeps what the slot held: the last int read, or for the first
		// the 0 above.
		for i in 0..self.count {
			if !r.field_of(&mut slot) {
				// The record's length is spent: no int of the rest is read.
				break;
			}
			let items = self.items.items_mut();
			if let Some(item) = items.get_mut(i as usize) {
				*item = slot;
			}
			if at_eof(r.file()) {
				// Past the file's end each read keeps the slot: the rest of
				// the ints take it, without the end read once an int, up to
				// two billion times.
				let rest = (i as u32 as usize + 1).min(items.len());
				let end = (self.count as u32 as usize).min(items.len());
				items[rest..end.max(rest)].fill(slot);
				break;
			}
		}
		*unread = r.left();
	}
}

/// A unit type. What the movement cost and the path search read of it:
/// `movement`, `unit_class`, `abilities`, `ai_strategies` (the workers' and
/// the settlers' bits) and `ignore_movement_cost`.
#[derive(Fields, Clone, Default, PartialEq)]
pub struct UnitType {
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
	/// 0x09c, UnitType::land, sea or air
	pub unit_class: i32,
	/// 0x0a0, the PRTO record it is a strategy of, or -1 for a type of its own
	pub base_type: i32,
	/// 0x0a4
	pub hit_point_bonus: i32,
	/// 0x0a8, a bit per action, by UnitType::Actions
	pub actions: [u32; 5],
	/// 0x0bc
	pub bombard_effects: i32,
	/// 0x0c0, per TERR record
	pub ignore_movement_cost: [u8; 14],
	/// 0x0d0
	pub requires_support: i32,
	/// 0x0d4, UnitType::current_cost_format: older ones count in tens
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

impl UnitType {
	pub const tag: u32 = fourcc(b"PRTO");

	// unit_class (UnitType::Class).
	pub const land: i32 = 0;
	pub const sea: i32 = 1;
	pub const air: i32 = 2;
	// The words of `actions` (UnitType::Actions). An action's id has the
	// word in its top 4 bits and the action's bit below them.
	pub const orders: u32 = 0;
	pub const special_actions: u32 = 1;
	pub const worker_actions: u32 = 2;
	pub const air_missions: u32 = 3;
	pub const actions_mix: u32 = 4;
	pub const action_bits: u32 = 0x0fffffff;
	// Abilities, by the index has_ability takes. The cruise missile's and
	// the nuclear weapon's are those prepare_bombard sends to cruise_missile
	// and nuke (unit_strikes); the great leader's the one the scientific
	// leader's age asks (can_perform_command's 0x10200000); the king's the
	// one whose last unit loses a regicide game (player_end).
	pub const wheeled: u32 = 0;
	pub const foot_unit: u32 = 1;
	pub const blitz: u32 = 2;
	pub const cruise_missile: u32 = 3;
	pub const all_terrain_as_roads: u32 = 4;
	pub const radar: u32 = 5;
	pub const amphibious: u32 = 6;
	pub const invisible: u32 = 7;
	pub const carries_only_aircraft: u32 = 8;
	pub const draftable: u32 = 9;
	pub const immobile: u32 = 10;
	pub const sinks_at_sea: u32 = 0x0b;
	pub const sinks_in_ocean: u32 = 0x0c;
	pub const flag_unit: u32 = 0x0d;
	pub const carries_only_foot_units: u32 = 0x0e;
	pub const starts_golden_age: u32 = 0x0f;
	pub const nuclear: u32 = 0x10;
	pub const hidden_nationality: u32 = 0x11;
	pub const army: u32 = 0x12;
	pub const great_leader: u32 = 0x13;
	pub const stealth: u32 = 0x15;
	pub const detects_invisible: u32 = 0x16;
	pub const tactical_missile: u32 = 0x17;
	pub const carries_only_tactical_missiles: u32 = 0x18;
	/// The editor's names: a battle of two of them shows their attacks from
	/// their tiles (fight_animations' animate_start), and one turns to face
	/// its target first (animate_face, play_attack_animation).
	pub const ranged_attack_animations: u32 = 0x19;
	pub const rotate_before_attack: u32 = 0x1a;
	pub const lethal_land: u32 = 0x1b;
	pub const lethal_sea: u32 = 0x1c;
	pub const king: u32 = 0x1d;
	/// The strategy of ai_strategies that the reader gives a worker
	/// strength.
	pub const terraform: u32 = 12;
	/// The cost_format a record has after it is read; the reader multiplies
	/// the cost of a record of an older one by 10.
	pub const current_cost_format: i32 = 7;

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
	pub fn upgrade_actions(&mut self) -> u32 {
		for word in &mut self.actions {
			*word = 0;
		}
		let (orders, missions) = (self.old_orders, self.old_air_missions);
		self.actions[Self::orders as usize] |= orders & 0x1f;
		self.actions[Self::special_actions as usize] |= orders >> 5 & 0x1ff;
		self.actions[Self::worker_actions as usize] |= orders >> 14 & 0x1fff;
		self.actions[Self::air_missions as usize] |= missions & 0x1f;
		self.actions[Self::actions_mix as usize] |= missions >> 5 & 0x3fff;
		self.old_air_missions = 0;
		self.old_orders = 0;
		0
	}

	/// The reset: the default name and an empty entry, a movement of 1, no
	/// tech, upgrade or resources, every standard order, support required,
	/// the current cost format, a worker strength of 1, the first two lists
	/// empty and the rest 0. The third list and the old actions it leaves
	/// alone.
	pub fn reset(&mut self) {
		self.unread = 0;
		self.zone_of_control = 0;
		self.name.assign_padded(str_new_proto.get());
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
		for resource in &mut self.required_resources {
			*resource = -1;
		}
		self.abilities = 0;
		self.more_abilities = 0;
		self.ai_strategies = 0;
		self.available_to = 0;
		for word in &mut self.actions {
			*word = 0;
		}
		self.actions[Self::orders as usize] |= Self::action_bits;
		self.unit_class = Self::land;
		self.base_type = -1;
		self.hit_point_bonus = 0;
		self.bombard_effects = 0;
		self.requires_support = 1;
		for cost in &mut self.ignore_movement_cost {
			*cost = 0;
		}
		self.telepad_range = 0;
		self.unit_telepads.unknown_0 = 1;
		self.unit_telepads.count = 0;
		self.unit_telepads.items.resize_entry(0, 0);
		self.enslave_results_in = -1;
		self.stealth_targets.unknown_0 = 1;
		self.stealth_targets.count = 0;
		let targets = &mut self.stealth_targets.items;
		let size = targets.size();
		if size != 0 {
			let last = targets.last;
			targets.erase(0, last);
		}
		self.creates_craters = 0;
		self.cost_format = Self::current_cost_format;
		self.worker_strength = F32::new(1.0);
		self.air_defence = 0;
	}

	/// read(stream, version): the record from its length on, with the
	/// defaults of the fields a short record lacks; the cost of an older
	/// cost format in tens. The version is not used. Returns fseek's result.
	pub fn read(&mut self, stream: &mut CrtFile, version_bits: u32) -> i32 {
		let mut r = RecordReader::new(stream, self.unread);
		r.read_length();
		r.field_of(&mut self.zone_of_control);
		if r.field_of(&mut self.name) {
			r.field_of(&mut self.civilopedia_entry);
		}
		let _ = r.field_of(&mut self.bombard_strength)
			&& r.field_of(&mut self.bombard_range)
			&& r.field_of(&mut self.capacity)
			&& r.field_of(&mut self.shield_cost)
			&& r.field_of(&mut self.defence)
			&& r.field_of(&mut self.icon)
			&& r.field_of(&mut self.attack)
			&& r.field_of(&mut self.operational_range)
			&& r.field_of(&mut self.population_cost)
			&& r.field_of(&mut self.rate_of_fire)
			&& r.field_of(&mut self.movement)
			&& r.field_of(&mut self.required_tech)
			&& r.field_of(&mut self.upgrade_to);
		r.field_of(&mut self.required_resources);
		let _ = r.field_of(&mut self.abilities)
			&& r.field_of(&mut self.ai_strategies)
			&& r.field_of(&mut self.available_to)
			&& r.field_of(&mut self.old_orders)
			&& r.field_of(&mut self.old_air_missions)
			&& r.field_of(&mut self.unit_class)
			&& r.field_of(&mut self.base_type)
			&& r.field_of(&mut self.hit_point_bonus);
		r.field_of(&mut self.actions);
		r.field_of(&mut self.bombard_effects);
		r.field_of(&mut self.ignore_movement_cost);
		r.field_of(&mut self.requires_support);
		if !r.field_of(&mut self.cost_format) {
			self.cost_format = 0;
		}
		if !r.field_of(&mut self.telepad_range) {
			self.telepad_range = 0;
		}
		// The lists share the record's count of what is left.
		let mut unread = r.left();
		self.unit_telepads.read(r.file(), &mut unread);
		r.set_left(unread);
		if !r.field_of(&mut self.enslave_results_in) {
			self.enslave_results_in = -1;
		}
		let mut unread = r.left();
		self.stealth_targets.read(r.file(), &mut unread);
		self.building_telepads.read(r.file(), &mut unread);
		r.set_left(unread);
		if !r.field_of(&mut self.creates_craters) {
			self.creates_craters = 0;
		}
		if !r.field_of(&mut self.worker_strength) {
			let worker = self.ai_strategies >> Self::terraform & 1 != 0
				|| self.actions[Self::worker_actions as usize] & terraforming_actions != 0;
			self.worker_strength = F32::new(if worker { 1.0 } else { 0.0 });
		}
		if !r.field_of(&mut self.more_abilities) {
			self.more_abilities = 0;
		}
		if !r.field_of(&mut self.air_defence) {
			self.air_defence = 0;
		}
		if self.cost_format < Self::current_cost_format {
			self.shield_cost *= 10;
		}
		self.cost_format = Self::current_cost_format;
		self.unread = r.left();
		r.finish() as i32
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
	/// written as 0. Returns fseek's result.
	pub fn write(&mut self, file: &mut CrtFile) -> i32 {
		let mut w = RecordWriter::new(file);
		w.one_field(&self.zone_of_control);
		w.one_field(&self.name);
		w.one_field(&self.civilopedia_entry);
		w.one_field(&self.bombard_strength);
		w.one_field(&self.bombard_range);
		w.one_field(&self.capacity);
		w.one_field(&self.shield_cost);
		w.one_field(&self.defence);
		w.one_field(&self.icon);
		w.one_field(&self.attack);
		w.one_field(&self.operational_range);
		w.one_field(&self.population_cost);
		w.one_field(&self.rate_of_fire);
		w.one_field(&self.movement);
		w.one_field(&self.required_tech);
		w.one_field(&self.upgrade_to);
		w.one_field(&self.required_resources);
		w.one_field(&self.abilities);
		w.one_field(&self.ai_strategies);
		w.one_field(&self.available_to);
		w.one_field(&self.old_orders);
		w.one_field(&self.old_air_missions);
		w.one_field(&self.unit_class);
		w.one_field(&self.base_type);
		w.one_field(&self.hit_point_bonus);
		w.one_field(&self.actions);
		w.one_field(&self.bombard_effects);
		w.one_field(&self.ignore_movement_cost);
		w.one_field(&self.requires_support);
		w.one_field(&self.cost_format);
		w.one_field(&self.telepad_range);
		write_list(&mut w, &self.unit_telepads);
		w.one_field(&self.enslave_results_in);
		write_list(&mut w, &self.stealth_targets);
		write_list(&mut w, &self.building_telepads);
		w.one_field(&self.creates_craters);
		w.one_field(&self.worker_strength);
		w.one_field(&self.more_abilities);
		w.one_field(&self.air_defence);
		w.finish()
	}
}

impl Scenario {
	/// resize(count), the scenario's (records.rs).
	pub fn unit_types_resize(&mut self, count: i32) -> u32 {
		resize_array(
			&mut self.unit_types,
			&mut self.unit_type_count,
			count,
			UnitType::new,
		)
	}

	/// The PRTO section's reader: its tag again and count, the array made
	/// for them and each record read, counting the types of their own; then
	/// what files of older versions lack, version by version, as the
	/// original's notes say.
	pub fn read_unit_types(&mut self, file: &mut CrtFile) {
		// The tag and the count, which fread fills, are in the frame, and
		// the calls below them.
		let _tag = read_dword(file);
		let count = read_dword(file) as i32;
		self.unit_types_resize(count);
		let version = Version::of(self);
		self.base_unit_type_count = 0;
		for i in 0..self.unit_type_count {
			let mut base_type = 0;
			if !read_record(&mut self.unit_types, i as u32 as usize, file, |t, file| {
				t.read(file, version.bits());
				base_type = t.base_type;
			}) {
				break;
			}
			if base_type == -1 {
				self.base_unit_type_count += 1;
			}
		}
		let count = self.unit_type_count;
		let types: &mut [UnitType] = match self.unit_types.as_mut() {
			Some(types) => {
				let n = (count.max(0) as usize).min(types.len());
				&mut types[..n]
			}
			None => &mut [],
		};
		if version.below(10.0) {
			debug_output(str_prto_translating.get());
			for t in types.iter_mut() {
				t.upgrade_actions();
			}
		}
		if version.below(2.11) {
			debug_output(str_prto_v2_11.get());
			for t in types.iter_mut() {
				let a = &mut t.actions;
				let special = a[UnitType::special_actions as usize];
				let worker = a[UnitType::worker_actions as usize];
				let air = a[UnitType::air_missions as usize];
				let mut add = |on: bool, bit: u32| {
					if on {
						a[UnitType::actions_mix as usize] |= bit;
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
		let immobile = |t: &UnitType| t.has_ability(UnitType::immobile as i32);
		if version.below(11.0) {
			debug_output(str_prto_v11_00.get());
			for t in types.iter_mut() {
				let orders = UnitType::orders as usize;
				let worker_actions = UnitType::worker_actions as usize;
				let mix = UnitType::actions_mix as usize;
				if t.actions[orders] >> 2 & 1 != 0 {
					t.actions[orders] |= 0x40;
				}
				if t.ai_strategies >> 3 & 1 != 0 {
					t.actions[orders] |= 0x20;
				}
				if !immobile(t) && t.attack > 0 && t.unit_class == UnitType::land {
					t.actions[UnitType::special_actions as usize] |= 0x200;
				}
				for bit in [0x2000u32, 0x4000, 0x8000] {
					if t.ai_strategies >> UnitType::terraform & 1 != 0 {
						t.actions[worker_actions] |= bit;
					}
				}
				if t.actions[orders] >> 6 & 1 != 0 {
					t.actions[mix] |= 0x1;
				}
				if t.actions[worker_actions] >> 11 & 1 != 0 {
					t.actions[mix] |= 0x4000;
				}
				if t.actions[orders] >> 4 & 1 != 0
					|| t.actions[UnitType::air_missions as usize] >> 3 & 1 != 0
				{
					t.actions[mix] |= 0x8000;
				}
			}
		}
		if version.below(11.01) {
			debug_output(str_prto_v11_01.get());
			for t in types.iter_mut() {
				if !immobile(t) {
					t.actions[UnitType::orders as usize] |= 0x20;
				}
			}
		}
		if version.below(11.03) {
			debug_output(str_prto_v11_03.get());
			for t in types.iter_mut() {
				t.actions[UnitType::actions_mix as usize] |= 0x10000;
			}
		}
		if version.below(11.05) {
			debug_output(str_prto_v11_05.get());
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
	w.one_field(&l.unknown_0);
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

/// `fread(&x, 4, 1, file)` into a dword of the frame that was 0: a file
/// that ends inside it leaves the bytes it lacks.
fn read_dword(file: &mut CrtFile) -> u32 {
	let mut bytes = [0u8; 4];
	fread(&mut bytes, 4, 1, file);
	u32::from_le_bytes(bytes)
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<IntList>(
			0x18,
			&[("unknown_0", 0x00), ("count", 0x04), ("items", 0x08)],
		);
		crate::engine::check_layout::<UnitType>(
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
