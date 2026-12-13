//! The replay screen's drawing of a turn of the replay log
//! (`civ3_game::replay`) on its map view: each entry of the turn at the
//! log's cursor marked on the view and handed to the screen, and the tiles
//! of the cities founded in the turn kept in a vector, so that a
//! territory's change redraws their marks over it and a city razed drops
//! its; and its undoing, as the screen steps back.

use civ3_game::player::Leader;
use civ3_game::replay::{ReplayEventRef, ReplaySystem};
use civ3_game::state::TilePlace;

use crate::map_view::{MiniMap, MiniMapHolder};
use crate::replay_screen::ReplayScreen;
use crate::state::UiCx;

/// The tiles' slots the vector grows by, and a free slot's x and y.
const GROW_BY: usize = 10;
const FREE_SLOT: i32 = -1;

/// A founded city's tile kept: in the first free slot (x below 0), else at
/// the count of tiles, which grows, the slots grown by ten where it
/// reaches theirs. The original's new slots take a pair of its frame that
/// nothing sets (0x0058b9b7, 0x0058ba71), which decides whether they count
/// as free: they are made free, as the slots freed by razed cities are.
/// The original's checked subscript (0x0058c170) accepts every index here:
/// the vector grows before the count reaches its number of slots.
fn keep(cx: &mut UiCx<'_>, x: i32, y: i32) {
	let tiles = &mut cx.gs.replay_city_tiles;
	for tile in tiles.iter_mut() {
		if tile.x < 0 {
			*tile = TilePlace { x, y };
			return;
		}
	}
	let count = cx.ui.replay_city_tile_count as usize;
	if count >= tiles.len() {
		tiles.resize(
			tiles.len() + GROW_BY,
			TilePlace {
				x: FREE_SLOT,
				y: FREE_SLOT,
			},
		);
	}
	tiles[count] = TilePlace { x, y };
	cx.ui.replay_city_tile_count += 1;
}

/// The first slot of (x, y), or none.
fn find(cx: &UiCx<'_>, x: i32, y: i32) -> Option<usize> {
	cx.gs
		.replay_city_tiles
		.iter()
		.position(|tile| tile.x == x && tile.y == y)
}

fn colour_of(cx: &mut UiCx<'_>, player: u8) -> u32 {
	Leader::color(&mut cx.rules(), i32::from(player))
}

/// The cursor's turn: its entries' list's head and its number.
fn cursor_turn(
	cx: &UiCx<'_>,
) -> (
	civ3_game::replay::ListNodeRef<civ3_game::replay::ReplayEvent>,
	i32,
) {
	let node = cx
		.gs
		.replay
		.cursor
		.expect("the replay's cursor is on a turn");
	let turn = cx.gs.replay_turn_nodes[node]
		.value
		.expect("the replay's cursor is on a turn");
	let t = &cx.gs.replay_turns[turn];
	(t.entries.expect("a turn has its entries' list"), t.turn)
}

/// An entry's kind, players and place (its words, as x and y are read
/// unsigned).
fn entry_of(cx: &UiCx<'_>, entry: ReplayEventRef) -> (u8, u8, u8, i32, i32) {
	let e = &cx.gs.replay_entries[entry];
	(
		e.kind,
		e.player,
		e.other,
		i32::from(e.x as u16),
		i32::from(e.y as u16),
	)
}

/// (0x0058b900) The turn at the log's cursor drawn on `view` (the replay
/// screen's map view), entry by entry: a city founded marked and its tile
/// kept, a city razed marked in its owner's colour, or no one's, and its
/// tile dropped, a city taken marked, and a territory's change painted, or
/// cleared for no one, with the mark of a city kept there drawn again over
/// it; then the entry handed to the screen with the turn's number. The
/// cursor's turn's entries are read anew for each, as the original reads
/// them.
pub fn play_turn_forward(cx: &mut UiCx<'_>, view: MiniMapHolder) {
	cx.gs.replay_city_tiles.clear();
	cx.ui.replay_city_tile_count = 0;
	let mut node = {
		let (head, _) = cursor_turn(cx);
		cx.gs.replay_entry_nodes[head].next
	};
	while node != Some(cursor_turn(cx).0) {
		let at = node.expect("a list's nodes link round to its head");
		let entry = cx.gs.replay_entry_nodes[at]
			.value
			.expect("an entry's node holds it");
		let (kind, player, _, x, y) = entry_of(cx, entry);
		match kind {
			ReplaySystem::SCENARIO_CITY | ReplaySystem::CITY_FOUNDED => {
				MiniMap::mark_city(cx, view, x, y);
				keep(cx, x, y);
			}
			ReplaySystem::CITY_RAZED | ReplaySystem::CITY_RAZED_OWN => {
				MiniMap::clear_city(cx, view, x, y);
				if let Some(tile) = find(cx, x, y) {
					let t = &mut cx.gs.replay_city_tiles[tile];
					t.y = FREE_SLOT;
					t.x = FREE_SLOT;
				}
			}
			ReplaySystem::CITY_TAKEN => MiniMap::mark_city(cx, view, x, y),
			ReplaySystem::TERRITORY => {
				if player != 0 {
					let colour = colour_of(cx, player);
					MiniMap::paint_tile_territory(cx, view, x, y, colour);
				} else {
					MiniMap::clear_tile_territory(cx, view, x, y);
				}
				if find(cx, x, y).is_some() {
					MiniMap::mark_city(cx, view, x, y);
				}
			}
			_ => {}
		}
		let turn = cursor_turn(cx).1;
		let screen = cx.ui.replay_screen.id;
		ReplayScreen::event_occurred(cx, screen, entry, turn, 0);
		node = cx.gs.replay_entry_nodes[at].next;
	}
}

/// (0x0058bcf0) The turn at the log's cursor undone on `view`, entry by
/// entry: a city founded greyed as a razed one is, a city razed or taken
/// marked again, a territory's change painted in its old owner's colour,
/// or cleared where it had none; the view's dirty tiles drawn, and unless
/// `quiet` the entry handed to the screen to take its row off, with the
/// turn's number.
pub fn play_turn_reverse(cx: &mut UiCx<'_>, view: MiniMapHolder, quiet: u8) {
	let mut node = {
		let (head, _) = cursor_turn(cx);
		cx.gs.replay_entry_nodes[head].next
	};
	while node != Some(cursor_turn(cx).0) {
		let at = node.expect("a list's nodes link round to its head");
		let entry = cx.gs.replay_entry_nodes[at]
			.value
			.expect("an entry's node holds it");
		let (kind, _, other, x, y) = entry_of(cx, entry);
		match kind {
			ReplaySystem::SCENARIO_CITY | ReplaySystem::CITY_FOUNDED => {
				MiniMap::clear_city(cx, view, x, y);
			}
			ReplaySystem::CITY_RAZED | ReplaySystem::CITY_RAZED_OWN | ReplaySystem::CITY_TAKEN => {
				MiniMap::mark_city(cx, view, x, y);
			}
			ReplaySystem::TERRITORY => {
				if other != 0 {
					let colour = colour_of(cx, other);
					MiniMap::paint_tile_territory(cx, view, x, y, colour);
				} else {
					MiniMap::clear_tile_territory(cx, view, x, y);
				}
			}
			_ => {}
		}
		MiniMap::update_all_fog(cx, view, 0);
		if quiet == 0 {
			let turn = cursor_turn(cx).1;
			let screen = cx.ui.replay_screen.id;
			ReplayScreen::event_occurred(cx, screen, entry, turn, 1);
		}
		node = cx.gs.replay_entry_nodes[at].next;
	}
}
