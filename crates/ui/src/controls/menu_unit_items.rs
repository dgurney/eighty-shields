//! The right-click menu's units (`crate::main_screen::MenuUnitItem`): an
//! item made of a unit, its copy, their order in the menu and an item's
//! line, and the menu's list of them.

use civ3_base::FixedString;
use civ3_base::crt::strings::write_decimal;
use civ3_base::literals::{Text, source};
use civ3_base::text::cstr;
use civ3_game::biq::unit_type::UnitType;
use civ3_game::game::clamp_int;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Player;
use civ3_game::state::{GameState, find_unit, labels, map, player, scenario};
use civ3_game::unit::{Unit, UnitRef};

use crate::main_screen::{MainScreen, MenuUnitItem, MenuUnitItems};
use crate::state::UiCx;

// The interface's source strings that an item's line takes.
civ3_base::string!(str_indent = b"   ");
civ3_base::string!(str_comma = b",");
civ3_base::string!(str_star = b"*");

/// The unit's army or transport, by the unit list's look-up, or none.
fn container_of(gs: &GameState, u: UnitRef) -> Option<UnitRef> {
	find_unit(gs, gs.units[u].container)
}

/// Its name, or its type's where it has none.
fn name_of(gs: &GameState, u: UnitRef) -> Vec<u8> {
	let unit = &gs.units[u];
	if unit.name.data()[0] != 0 {
		unit.name.view().to_vec()
	} else {
		scenario::unit_type(gs, unit.r#type).name.view().to_vec()
	}
}

/// strcmp's sign of two strings.
fn compare_text(a: &[u8], b: &[u8]) -> i32 {
	let (left, right) = (cstr::view(a), cstr::view(b));
	let mut i = 0;
	loop {
		let x = left.get(i).copied().unwrap_or(0);
		let y = right.get(i).copied().unwrap_or(0);
		if x != y {
			return if x < y { -1 } else { 1 };
		}
		if x == 0 {
			return 0;
		}
		i += 1;
	}
}

/// The debug bits (Game::debug_bits) that a network game clears, and the one
/// that shows everything (as unit_move's).
const network_cleared: u32 = 0x0c;
const reveal_all: u32 = 0x08;

/// Whether `u` is a military great leader: a leader's type (ability 0x13), of
/// the unit or its army's type, and the leader's kind.
pub fn unit_is_military_leader(gs: &GameState, u: UnitRef) -> u32 {
	let army = Unit::army_type(gs, u);
	let r#type = gs.units[u].r#type;
	let leader = if army != -1 {
		scenario::unit_type(gs, r#type).has_ability(0x13)
			|| scenario::unit_type(gs, army).has_ability(0x13)
	} else {
		scenario::unit_type(gs, r#type).has_ability(0x13)
	};
	u32::from(leader && gs.units[u].leader_kind & Unit::military_leader != 0)
}

/// The item's constructor (0x004e7ae0): of the unit `u`, or of none.
pub fn menu_unit_item_construct(gs: &GameState, item: &mut MenuUnitItem, u: Option<UnitRef>) {
	item.unit = u;
	item.depth = 0;
	item.in_army = 0;
	item.colored = 0;
	item.idle = 1;
	let Some(u) = u else {
		return;
	};
	if Unit::has_ability(gs, u, 0xd) {
		item.colored = 1;
	}
	item.idle = u8::from(gs.units[u].state == 0);
	// The containers it is in, one in another, and whether one is an army
	// (ability 0x12).
	let mut within = container_of(gs, u);
	while let Some(container) = within {
		if Unit::has_ability(gs, container, 0x12) {
			item.in_army = 1;
		}
		item.depth += 1;
		within = container_of(gs, container);
	}
}

impl MenuUnitItem {
	/// The item's copy of `from`.
	pub fn assign(&mut self, from: &MenuUnitItem) -> &mut MenuUnitItem {
		self.unit = from.unit;
		self.depth = from.depth;
		self.in_army = from.in_army;
		self.colored = from.colored;
		self.idle = from.idle;
		self
	}

	/// Whether the item comes after `other` in the menu: a blank item last.
	pub fn before(&self, gs: &GameState, other: &MenuUnitItem) -> u8 {
		let Some(unit) = self.unit else {
			return 1;
		};
		let Some(other) = other.unit else {
			return 0;
		};
		menu_units_before(gs, unit, other)
	}
}

/// Whether `first` comes after `second` in the menu. Great leaders first,
/// military then scientific, then the units of ability 0xd [guess: the item
/// drawn coloured]; units in containers by their outermost ones that
/// differ, a container before what it holds.
pub fn menu_units_before(gs: &GameState, first: UnitRef, second: UnitRef) -> u8 {
	let (mut a, mut b) = (first, second);
	loop {
		if unit_is_military_leader(gs, b) != 0 {
			return 1;
		}
		if unit_is_military_leader(gs, a) != 0 {
			return 0;
		}
		if Unit::is_scientific_leader(gs, b) {
			return 1;
		}
		if Unit::is_scientific_leader(gs, a) {
			return 0;
		}
		if Unit::has_ability(gs, b, 0xd) {
			return 1;
		}
		if Unit::has_ability(gs, a, 0xd) {
			return 0;
		}
		let (outer_a, outer_b) = (container_of(gs, a), container_of(gs, b));
		match (outer_a, outer_b) {
			(Some(outer_a), Some(outer_b)) => {
				if outer_a == outer_b {
					break;
				}
				b = outer_b;
				a = outer_a;
			}
			(None, Some(outer_b)) => {
				if outer_b == a {
					return 0;
				}
				b = outer_b;
			}
			(Some(outer_a), None) => {
				if outer_a == b {
					return 1;
				}
				a = outer_a;
			}
			(None, None) => break,
		}
	}
	// Of one container or none: by class, sea before air before land
	// [guess: 1 and 0], then by name, experience, units carried and id.
	let class_a = scenario::unit_type(gs, gs.units[a].r#type).unit_class;
	let class_b = scenario::unit_type(gs, gs.units[b].r#type).unit_class;
	let id_after = u8::from(gs.units[b].id > gs.units[a].id);
	if class_a != class_b {
		if class_b == 2 {
			return 1;
		}
		if class_a == 2 {
			return 0;
		}
		if class_b == 0 {
			return 1;
		}
		if class_a == 0 {
			return 0;
		}
		if class_b == 1 {
			return 1;
		}
		if class_a == 1 {
			return 0;
		}
		return id_after;
	}
	let by_name = compare_text(&name_of(gs, b), &name_of(gs, a));
	if by_name > 0 {
		return 0;
	}
	if by_name < 0 {
		return 1;
	}
	if gs.units[b].experience > gs.units[a].experience {
		return 1;
	}
	{
		let carried_a = Unit::carried_count(gs, a);
		if Unit::carried_count(gs, b) > carried_a {
			return 1;
		}
	}
	let carried_a = Unit::carried_count(gs, a);
	if Unit::carried_count(gs, b) < carried_a {
		return 0;
	}
	id_after
}

/// The list's atexit destroyer: its destructor.
pub fn menu_unit_items_destroy(cx: &mut UiCx<'_>) -> u32 {
	cx.ui.menu_unit_items.destruct();
	0
}

impl MenuUnitItems {
	/// Its constructor (0x004e8760): room for 0x400 items, as the original's
	/// insert of that many into the empty list makes, each of no unit. The
	/// list's allocator (an empty class's byte) and each item's padding after
	/// `idle`, which the original copies from bytes of its frame that nothing
	/// set, nothing reads.
	pub fn construct(&mut self) {
		const n: usize = 0x400;
		self.allocator = 0;
		self.room = None;
		self.last = 0;
		let blank = MenuUnitItem {
			unit: None,
			depth: 0,
			in_army: 0,
			colored: 0,
			idle: 1,
		};
		// The old room freed, which an empty list has none of.
		self.room = Some(vec![blank; n]);
		self.last = n as u32;
	}

	/// Its destructor (0x004e86f0): its room freed.
	pub fn destruct(&mut self) {
		self.room = None;
		self.last = 0;
	}

	/// The items from `from` to `to` erased, those after them moved down:
	/// `from`.
	pub fn erase(&mut self, from: u32, to: u32) -> u32 {
		let last = self.last;
		let mut at = from;
		if let Some(room) = &mut self.room {
			let mut k = to;
			while k != last {
				room[at as usize] = room[k as usize];
				k += 1;
				at += 1;
			}
		}
		self.last = at;
		from
	}

	/// The list made `n` items long, items of `value` added at its end:
	/// grown, where its room is too small, to its size plus the larger of
	/// its size and the items added.
	pub fn resize(&mut self, n: u32, value: &MenuUnitItem) {
		let size = self.items().len() as u32;
		if n <= size {
			if self.room.is_some() && n < size {
				self.last = n;
			}
			return;
		}
		let more = n - size;
		let end = self.room.as_ref().map_or(0, |room| room.len() as u32);
		let mut at = self.last;
		if end - self.last < more {
			let grown = size
				+ if self.room.is_some() && size > more {
					size
				} else {
					more
				};
			let mut room = vec![
				MenuUnitItem::default();
				if (grown as i32) < 0 {
					0
				} else {
					grown as usize
				}
			];
			at = 0;
			for item in self.items() {
				room[at as usize] = *item;
				at += 1;
			}
			self.room = Some(room);
		}
		let room = self.room.as_mut().expect("the list has room for its items");
		for _ in 0..more {
			room[at as usize] = *value;
			at += 1;
		}
		self.last = at;
	}
}

/// The temporary string's end appended to.
fn append(cx: &mut UiCx<'_>, text: &[u8]) {
	cx.es.temp_append(text);
}

fn append_literal(cx: &mut UiCx<'_>, text: Text) {
	append(cx, text.get());
}

/// A label's text by its byte offset in the labels' table.
fn label(cx: &mut UiCx<'_>, offset: u32) -> Vec<u8> {
	labels::get(cx.gs, cx.es, offset)
		.unwrap_or_default()
		.to_vec()
}

impl MenuUnitItem {
	/// The item's line in the temporary string (0x004e7e30): indented by its
	/// depth; for the screen player's unit its orders' label (not in an
	/// army) and its race's adjective where another player's; for another's
	/// its owner, a barbarian's its tribe; then its experience, its hit
	/// points (not in an army), its name, its container's, and its strengths
	/// and moves. Its caller lists only the items of a unit.
	pub fn write_text(self, cx: &mut UiCx<'_>) {
		let mut digits = FixedString::<0x104>::new();
		let number = |cx: &mut UiCx<'_>, digits: &mut FixedString<0x104>, v: i32| {
			write_decimal(digits.data_mut(), v);
			append(cx, digits.view());
		};
		cx.es.temp_str.data_mut()[0] = 0;
		for _ in 0..self.depth {
			append_literal(cx, str_indent);
		}
		let u = self.unit.expect("a menu's item of a unit");
		let screen = cx
			.ui
			.windows
			.part::<MainScreen>(cx.ui.main_screen.id)
			.screen_player;
		let army = |cx: &mut UiCx<'_>| Unit::containing_army(cx.gs, u).is_some();
		let owner = cx.gs.units[u].owner;
		if owner == screen {
			if !army(cx) {
				let orders = if cx.gs.units[u].state == Unit::fortified {
					0x400
				} else {
					0x3fc
				};
				let text = label(cx, orders);
				append(cx, &text);
			}
			let race = cx.gs.units[u].race;
			if race != player(cx.gs, screen as u32).race {
				let of = scenario::civilization(cx.gs, race).player(cx.gs) as u32;
				append_literal(cx, source::str_space);
				append_literal(cx, source::str_open_paren);
				let adjective = Player::civ_adjective(cx.gs, of as i32);
				append(cx, &adjective);
				append_literal(cx, source::str_close_paren);
			}
		} else if owner == 0 {
			// The tribe's name as the original reads it, a C string from
			// its entry.
			let tribe = cx.gs.units[u].barbarian_tribe;
			let names = scenario::civilization(cx.gs, 0)
				.city_names
				.as_deref()
				.unwrap_or_default();
			let name = civ3_game::unit::unit_spawn::list_text(
				names.iter().skip(tribe as u32 as usize).map(|n| &n.text),
			);
			append(cx, &name);
		} else {
			// A unit of ability 0x11 [guess: one that hides its owner] shows
			// its owner only where the debug bits reveal all, which a network
			// game clears.
			let mut shown = true;
			if Unit::has_ability(cx.gs, u, 0x11) && screen != -1 && screen != 0 {
				if is_multiplayer(cx.gs) {
					cx.gs.game.debug_bits &= !network_cleared;
				}
				shown = cx.gs.game.debug_bits & reveal_all == reveal_all;
			}
			if shown {
				// Where the screen player sees the tile, the label before it.
				let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
				let tile = &cx.gs.tiles[map::tile_at(cx.gs, x, y)];
				let (v0, v1, v2) = (tile.visible[0], tile.visible[1], tile.visible[2]);
				let recon = tile.visible_by_recon;
				let bit = 1u32 << (player(cx.gs, screen as u32).id & 0x1f);
				if (recon | v2 | v1 | v0) & bit != 0 {
					let text = label(cx, 0x404);
					append(cx, &text);
					append_literal(cx, source::str_space);
				}
				let name = Player::civ_formal_name(&mut cx.rules(), owner);
				append(cx, &name);
				append_literal(cx, str_comma);
			}
		}
		append_literal(cx, source::str_space);
		if Unit::attack_strength(cx.gs, u) > 0 || Unit::defence_strength(cx.gs, u) > 0 {
			let experience = cx.gs.units[u].experience;
			let name = scenario::record(&cx.gs.scenario.experience, experience)
				.name
				.view()
				.to_vec();
			append(cx, &name);
			if cx.gs.units[u].status & Unit::made_leader != 0 {
				append_literal(cx, str_star);
			}
			append_literal(cx, source::str_space);
			if !army(cx) {
				append_literal(cx, source::str_open_paren);
				// The clamp's bounds are pushed before the hit points are
				// asked.
				let most = Unit::max_hit_points(cx.gs, u);
				let left = clamp_int(most - cx.gs.units[u].damage, 0, 9999);
				number(cx, &mut digits, left);
				append_literal(cx, source::str_slash);
				let most = Unit::max_hit_points(cx.gs, u);
				number(cx, &mut digits, most);
				append_literal(cx, source::str_close_paren);
				append_literal(cx, source::str_space);
			}
		}
		let name = name_of(cx.gs, u);
		append(cx, &name);
		append_literal(cx, source::str_space);
		if let Some(within) = container_of(cx.gs, u) {
			let text = label(cx, 0x304);
			append(cx, &text);
			append_literal(cx, source::str_space);
			let name = name_of(cx.gs, within);
			append(cx, &name);
			append_literal(cx, source::str_space);
		}
		append_literal(cx, source::str_open_paren);
		let attack = Unit::attack_strength(cx.gs, u);
		number(cx, &mut digits, attack);
		let bombard = scenario::unit_type(cx.gs, cx.gs.units[u].r#type).bombard_strength;
		if bombard > 0 {
			append_literal(cx, source::str_open_paren);
			number(cx, &mut digits, bombard);
			append_literal(cx, source::str_close_paren);
		}
		append_literal(cx, source::str_dot);
		let defence = Unit::defence_strength(cx.gs, u);
		number(cx, &mut digits, defence);
		// Its moves, but for an immobile unit or one in an army: those left
		// of the screen player's, and its most, in whole moves.
		if !Unit::has_ability(cx.gs, u, UnitType::immobile as i32) && !army(cx) {
			append_literal(cx, source::str_dot);
			if owner == screen {
				let used = cx.gs.units[u].moves_used;
				let left = Unit::max_move_points(cx.gs, u) - used;
				let now = left.clamp(0, 9999);
				let rate = cx.gs.scenario.rules.road_movement_rate as u32 as i32;
				number(cx, &mut digits, (rate + now - 1) / rate);
				append_literal(cx, source::str_slash);
			}
			let rate = cx.gs.scenario.rules.road_movement_rate as u32 as i32;
			let most = Unit::max_move_points(cx.gs, u);
			number(cx, &mut digits, most / rate);
		}
		append_literal(cx, source::str_close_paren);
		// The debug bits cleared again where the game turned out to be a
		// network one between two asks [guess: a leftover of an inlined
		// check].
		if !is_multiplayer(cx.gs) && is_multiplayer(cx.gs) {
			cx.gs.game.debug_bits &= !network_cleared;
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	fn item(depth: i32) -> MenuUnitItem {
		MenuUnitItem {
			unit: None,
			depth,
			in_army: (depth & 1) as u8,
			colored: 0,
			idle: 1,
		}
	}

	fn depths(items: &MenuUnitItems) -> Vec<i32> {
		items.items().iter().map(|item| item.depth).collect()
	}

	/// The list's constructor, erase and resize as the original's vector
	/// (MSVC 6): room for 0x400 blank items, erase moving the rest down, a
	/// shrink keeping the room, a growth to the size plus the larger of the
	/// size and the items added.
	#[test]
	fn vector_as_msvc() {
		let mut items = MenuUnitItems::default();
		assert_eq!(items.items().len(), 0);
		items.resize(2, &item(7));
		assert_eq!(depths(&items), [7, 7]);
		assert_eq!(items.room.as_ref().unwrap().len(), 2);
		items.resize(3, &item(8));
		// Grown to 2 + max(2 if it has room and 2 > 1, else 1) = 4.
		assert_eq!(items.room.as_ref().unwrap().len(), 4);
		assert_eq!(depths(&items), [7, 7, 8]);
		items.resize(1, &item(9));
		assert_eq!(depths(&items), [7]);
		assert_eq!(items.room.as_ref().unwrap().len(), 4);
		items.resize(4, &item(5));
		assert_eq!(depths(&items), [7, 5, 5, 5]);
		items.items_mut()[1] = item(1);
		items.items_mut()[2] = item(2);
		assert_eq!(items.erase(1, 3), 1);
		assert_eq!(depths(&items), [7, 5]);
		assert_eq!(items.erase(0, 2), 0);
		assert!(depths(&items).is_empty());

		items.construct();
		assert_eq!(items.items().len(), 0x400);
		assert!(
			items
				.items()
				.iter()
				.all(|i| i.unit.is_none() && i.idle == 1)
		);
		let last = items.last;
		items.erase(0, last);
		assert_eq!(items.items().len(), 0);
		items.resize(3, &item(4));
		// The room is kept.
		assert_eq!(items.room.as_ref().unwrap().len(), 0x400);
		assert_eq!(depths(&items), [4, 4, 4]);
		items.destruct();
		assert!(items.room.is_none());
		assert_eq!(items.items().len(), 0);
	}

	/// An item's copy, and the blank items' order: a blank item after any,
	/// any before a blank one, without reading the units.
	#[test]
	fn assign_and_blank_order() {
		let mut es = civ3_engine::state::EngineState::new();
		let gs = GameState::new(&mut es);
		let mut to = item(0);
		let from = MenuUnitItem {
			unit: None,
			depth: 3,
			in_army: 1,
			colored: 1,
			idle: 0,
		};
		assert_eq!(*to.assign(&from), from);
		assert_eq!(item(1).before(&gs, &item(2)), 1);
		let mut blank = item(0);
		menu_unit_item_construct(&gs, &mut blank, None);
		assert_eq!(blank, item(0));
	}
}
