//! The main screen's debug mode, its question on a city's last citizen,
//! the units a hotseat player who sits out skips, the map's craters, the
//! replay screen's picker, the tile's info box and the Civilopedia's
//! tagged list.

use civ3_base::x86::ftol;
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::pcx::BufferOwner;
use civ3_game::city::City;
use civ3_game::map::map::city_at;
use civ3_game::state::{find_city, find_unit, map, scenario};
use civ3_game::trash_array::deferred_deletions_flush;
use civ3_game::unit::Unit;
use civ3_ui::animator_state::ConsoleRender;
use civ3_ui::civilopedia::Civilopedia;
use civ3_ui::engine::form::SurfaceAt;
use civ3_ui::list_box::{ListBox, ListBoxBase};
use civ3_ui::main_screen::Console;
use civ3_ui::replay_screen::ReplayScreen;
use civ3_ui::state::UiCx;
use civ3_ui::victory_status::HistographView;

use crate::harness::{Harness, Record, TestEntry, UiHarness, rule_test};
use civ3_game::testing::rules::RuleEdits;

/// A checksum of a surface's pixels in a box, every second pixel each way.
fn pixels(cx: &mut UiCx<'_>, at: SurfaceAt, left: i32, top: i32, right: i32, bottom: i32) -> u32 {
	cx.with_surface(at, |calls, surface| {
		let es = calls.es();
		let mut hash = 2_166_136_261u32;
		for y in (top..bottom).step_by(2) {
			for x in (left..right).step_by(2) {
				hash ^= surface.get_pixel(es, x as u32, y as u32);
				hash = hash.wrapping_mul(16_777_619);
			}
		}
		hash
	})
}

/// Where the main screen draws the tile, centred on it first.
fn tile_point(h: &mut Harness, x: i32, y: i32) -> (i32, i32) {
	let main = h.ui.console.id;
	let (sx, sy) = Console::tile_to_point(&mut h.ui_cx(), main, x, y);
	(sx, sy)
}

fn screen(h: &Harness) -> &Console {
	h.ui.windows.part::<Console>(h.ui.console.id)
}

/// A double click whose earlier press chose a unit since disbanded and
/// freed: the unit is passed over rather than read.
fn test_double_click_removed_unit(harness: &mut Harness) {
	harness.load_save("saves/benchmark_civ3complete.SAV");
	let main = harness.ui.console.id;
	let me = screen(harness).screen_player;
	let (unit, x, y) = harness
		.gs
		.units
		.iter()
		.find(|(_, u)| u.owner != me && city_at(&harness.gs, u.x, u.y).is_none())
		.map(|(handle, u)| (handle, u.x, u.y))
		.expect("the save has another player's unit outside a city");
	Console::center_on(&mut harness.ui_cx(), main, x, y, 1, 1);
	let (sx, sy) = tile_point(harness, x, y);
	harness.ui.keys_off = 0;
	{
		let console = harness.ui.windows.part_mut::<Console>(main);
		console.clicked_unit = Some(unit);
		console.clicked_city = None;
		console.clicked_box_part = -1;
	}
	// A unit's slot is freed when the turn loop flushes the deferred
	// deletions, so the clicked unit goes stale once a turn passes.
	Unit::disband(&mut harness.cx(), unit);
	deferred_deletions_flush(&mut harness.cx());
	Console::double_click(&mut harness.ui_cx(), main, sx, sy);
	let s = screen(harness);
	let r = Record::new()
		.add("unit_alive", harness.gs.units.contains(unit))
		.add("double_clicked", s.double_clicked);
	harness.check_in("main_screen_double_click", "0x004eada0", "removed_unit", r);
}

fn test_debug_mode(harness: &mut Harness) {
	harness.load_save("saves/benchmark_civ3complete.SAV");
	let main = harness.ui.console.id;
	let me = screen(harness).screen_player;
	Console::debug_start(&mut harness.ui_cx(), main);
	let race = harness.gs.players[me as usize].race;
	let civ = scenario::civilization(&harness.gs, race);
	let r = Record::new()
		.hex("debug_bits", harness.gs.game.debug_bits)
		.add(
			"score",
			ftol(f64::from(harness.gs.players[me as usize].score.get())),
		)
		.add("name", String::from_utf8_lossy(civ.name.view()).as_ref())
		.add("noun", String::from_utf8_lossy(civ.noun.view()).as_ref());
	harness.check_in("main_screen_debug_start", "0x004e3210", "single_player", r);
	let record = |h: &Harness| {
		let screen_data = screen(h);
		Record::new()
			.add("mode", screen_data.mode)
			.add("type", screen_data.debug_type)
			.add("player", screen_data.debug_player)
			.add("experience", screen_data.debug_experience)
	};
	harness.queue_input("key ESCAPE");
	Console::debug_key(&mut harness.ui_cx(), main);
	let player_record = record(harness);
	harness.check("escape", player_record);

	// The Player button (button 2) asks for the player (EDITORWHO), the
	// next one taken; back in the unit list, Return takes its unit.
	harness.queue_input("click 373 627; wait idle; key DOWN; key RETURN; wait idle; key RETURN");
	Console::debug_key(&mut harness.ui_cx(), main);
	let player_record = record(harness);
	harness.check_in(
		"main_screen_choose_player",
		"0x004e3370",
		"next_player",
		player_record,
	);
	// The Experience button (button 3) lists the levels, the second taken.
	harness.queue_input("click 508 627; wait idle; key DOWN; key RETURN; wait idle; key RETURN");
	Console::debug_key(&mut harness.ui_cx(), main);
	let player_record = record(harness);
	harness.check("experience_button", player_record);
	// The list's down arrow clicked twice, then held: a press and the press
	// again (the button's repeat), the list moved before the first row
	// shown is clicked and taken.
	harness.queue_input(
		"click 842 599; click 842 599; mouse down 842 599; mouse down 842 599; mouse up 842 599; wait idle; \
		 click 300 170; key RETURN",
	);
	Console::debug_key(&mut harness.ui_cx(), main);
	let player_record = record(harness);
	harness.check_in(
		"popup_choices_form_scroll_tracked",
		"0x00426e30",
		"unit_list_scrolled",
		player_record,
	);
	// The pointer over the caption (the frame's hit test, the popup's slot
	// 0x144), then the caption dragged 20 pixels right and down: the second
	// row is clicked where it moved to, at y 215 (the third row before the
	// drag).
	harness.queue_input(
		"move 500 115; wait idle; mouse down 500 115; move 520 135; mouse up 520 135; wait idle; \
		 click 320 215; key RETURN",
	);
	Console::debug_key(&mut harness.ui_cx(), main);
	let player_record = record(harness);
	harness.check_in(
		"popup_hit_test",
		"0x00613860",
		"caption_dragged",
		player_record,
	);

	// The mode's click on a tile makes the unit (handle_cursor_action's mode 12)
	// and leaves the mode on for the next one.
	let capital = find_city(&harness.gs, harness.gs.players[me as usize].capital);
	harness.require(capital.is_some(), "The player has a capital");
	let capital = capital.unwrap();
	let (cx_, cy) = (
		i32::from(harness.gs.cities[capital].x),
		i32::from(harness.gs.cities[capital].y),
	);
	let last = harness.gs.unit_list.last;
	let mode = screen(harness).mode;
	Console::handle_cursor_action(&mut harness.ui_cx(), main, mode, cx_, cy);
	let debug_type = screen(harness).debug_type;
	let mut made = String::new();
	for id in 0..=harness.gs.unit_list.last {
		let Some(unit_ref) = find_unit(&harness.gs, id) else {
			continue;
		};
		let unit = &harness.gs.units[unit_ref];
		if unit.x != cx_ || unit.y != cy {
			continue;
		}
		if id > last || unit.r#type == debug_type {
			made += &format!("{id}:{}/{}/{};", unit.owner, unit.r#type, unit.experience);
		}
	}
	let player_record = record(harness)
		.add("last", harness.gs.unit_list.last)
		.add("made", made)
		.hex("player_bits", harness.gs.game.active_players)
		.add(
			"selected",
			screen(harness).current_unit_holder.current_unit.is_some(),
		);
	harness.check_in(
		"main_screen_create_unit",
		"0x004e6cb0",
		"at_capital",
		player_record,
	);
	// The turn's loop selecting another unit, or none, leaves the mode on.
	Console::set_active_unit(&mut harness.ui_cx(), main, None, 0);
	let player_record = record(harness).add(
		"selected",
		screen(harness).current_unit_holder.current_unit.is_some(),
	);
	harness.check_in(
		"main_screen_select_unit",
		"0x004dba70",
		"create_unit_kept",
		player_record,
	);
}

/// A size-1 city of the player's without a food surplus finishing a
/// Settler (city_spawn_unit_if_done): the city cannot give its population,
/// so the player is asked (ABANDONBASE) whether to wait, zoom to the city
/// or abandon it.
fn test_population_unit(harness: &mut Harness) {
	let run = |harness: &mut Harness, name: &str, steps: &str| {
		harness.load_save("saves/benchmark_civ3complete.SAV");
		let city = find_city(&harness.gs, 268);
		let me = screen(harness).screen_player;
		harness.require(
			city.is_some_and(|c| {
				let city_data = &harness.gs.cities[c];
				i32::from(city_data.owner) == me
					&& city_data.population.size == 1
					&& city_data.yields[City::FOOD_SURPLUS as usize] == 0
			}),
			"City 268 is the player's, of size 1 and no food surplus",
		);
		let city = city.unwrap();
		let settler = (0..harness.gs.scenario.unit_type_count)
			.find(|&t| scenario::unit_type(&harness.gs, t).population_cost > 0);
		harness.require(
			settler.is_some(),
			"The rules have a unit that costs population",
		);
		let settler = settler.unwrap();
		harness.gs.cities[city].order.r#type = City::UNIT;
		harness.gs.cities[city].order.id = settler;
		let cost = City::order_cost(&mut harness.gs, city);
		harness.gs.cities[city].shields = cost;
		harness.gs.zoom_to_city = 0;
		harness.set_game_rng(0x1234);
		harness.set_crt_rng(0x1234);
		let (x, y) = (
			i32::from(harness.gs.cities[city].x),
			i32::from(harness.gs.cities[city].y),
		);
		let settlers = |h: &Harness| {
			(0..=h.gs.unit_list.last)
				.filter_map(|id| find_unit(&h.gs, id))
				.filter(|&u| {
					let unit = &h.gs.units[u];
					unit.x == x && unit.y == y && unit.owner == me && unit.r#type == settler
				})
				.count() as i32
		};
		let before = settlers(harness);
		harness.queue_input(steps);
		City::spawn_unit_if_done(&mut harness.cx(), city);
		let after = find_city(&harness.gs, 268);
		let record = Record::new()
			.add("settler", settler)
			.add(
				"cost",
				scenario::unit_type(&harness.gs, settler).population_cost,
			)
			.add("city_kept", after.is_some())
			.add(
				"size",
				after.map_or(-1, |c| harness.gs.cities[c].population.size),
			)
			.add(
				"shields",
				after.map_or(-1, |c| harness.gs.cities[c].shields),
			)
			.add("zoom", harness.gs.zoom_to_city)
			.add("settlers_made", settlers(harness) - before)
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check_in(
			"main_screen_confirm_population_unit",
			"0x004da120",
			name,
			record,
		);
	};
	run(harness, "delay", "key RETURN");
	run(harness, "zoom", "key DOWN; key RETURN");
	run(harness, "abandon", "key DOWN; key DOWN; key RETURN");
}

/// Hotseat in a scenario whose leaders sit out first turns:
/// game_upkeep (0x004f5fe1, 0x004f6004) skips the units of a human
/// player whose LEAD record's skip-first-turn count is above the turn. The
/// WWII in the Pacific scenario gives its second leader (player 2's) one
/// turn; the game is a hotseat one with player 2 played by a person too.
fn test_skip_first_turn(harness: &mut Harness) {
	harness.load_save("saves/pacific_kamikaze.SAV");
	let _main = harness.ui.console.id;
	let skip = harness
		.gs
		.scenario
		.leaders
		.as_ref()
		.map_or(0, |l| l[1].skip_first_turn);
	harness.require(
		harness.gs.game.turn == 0 && skip == 1 && harness.gs.players[2].id == 2,
		"Player 2's leader sits out the first turn",
	);
	harness.gs.game.is_offline_mp = 1;
	harness.gs.game.human_players |= 1 << 2;
	// A damaged unit that has not moved rests (status bit 1,
	// unit_skip_turn).
	let record = |h: &Harness, who: i32| {
		let (mut count, mut moved, mut resting) = (0, 0, 0);
		for id in 0..=h.gs.unit_list.last {
			let Some(unit) = find_unit(&h.gs, id) else {
				continue;
			};
			let unit = &h.gs.units[unit];
			if unit.owner != who {
				continue;
			}
			count += 1;
			moved += unit.moves_used;
			resting += i32::from(unit.status & 1 != 0);
		}
		Record::new()
			.add("units", count)
			.add("moves_used", moved)
			.add("resting", resting)
	};
	let mut sits = Record::new();
	for p in 1..=3 {
		let out = Console::player_sits_out(&mut harness.ui_cx(), p) != 0;
		sits = sits.add(&format!("sits_out{p}"), out);
	}
	harness.check_in(
		"main_screen_player_sits_out",
		"0x004dfb10",
		"hotseat_first_turn",
		sits,
	);
	let player_record = record(harness, 2);
	harness.check("player_2_before", player_record);
	Console::skip_units(&mut harness.ui_cx(), 2);
	let player_record = record(harness, 2);
	harness.check("player_2_skipped", player_record);
	let player_record = record(harness, 1);
	harness.check("player_1_untouched", player_record);
}

/// Craters: a bombardment by a unit whose type creates them
/// (unit_destroy_tile_improvements, 0x005b4dc0) marks the tile, which the
/// map then draws (Civ3Painter::draw_pollution's craters layer, renderer
/// slot 0xc4).
fn test_craters(harness: &mut Harness) {
	harness.load_save("saves/benchmark_civ3complete.SAV");
	let main = harness.ui.console.id;
	let me = screen(harness).screen_player;
	// The first of the player's bombarding units beside a land tile in no
	// one's territory and without a city, which it bombards.
	let steps: [[i32; 2]; 8] = [
		[1, 1],
		[2, 0],
		[1, -1],
		[0, -2],
		[-1, -1],
		[-2, 0],
		[-1, 1],
		[0, 2],
	];
	let found = (0..=harness.gs.unit_list.last)
		.filter_map(|id| find_unit(&harness.gs, id))
		.find_map(|u| {
			let unit = &harness.gs.units[u];
			if unit.owner != me
				|| scenario::unit_type(&harness.gs, unit.r#type).bombard_strength <= 0
			{
				return None;
			}
			steps
				.iter()
				.map(|[dx, dy]| (unit.x + dx, unit.y + dy))
				.find(|&(tx, ty)| {
					if !harness.gs.scenario.map.in_bounds(tx, ty) {
						return false;
					}
					let tile = &harness.gs.tiles[map::tile_at(&harness.gs, tx, ty)];
					!tile.is_water()
						&& tile.territory() == 0
						&& civ3_game::map::map::city_at(&harness.gs, tx, ty).is_none()
				})
				.map(|(tx, ty)| (u, tx, ty))
		});
	harness.require(
		found.is_some(),
		"A bombarding unit of the player's is beside a land tile outside any territory",
	);
	let (gun, x, y) = found.unwrap();
	// Where its type makes no craters in these rules, the editor's flag set.
	let edits = RuleEdits::new(harness);
	let r#type = harness.gs.units[gun].r#type;
	let edited = scenario::unit_type(&harness.gs, r#type).creates_craters == 0;
	if edited {
		edits.set(
			harness,
			move |gs| {
				&mut gs.scenario.unit_types.as_mut().expect("the unit types")[r#type as usize]
					.creates_craters
			},
			1u8,
		);
	}
	Console::center_on(&mut harness.ui_cx(), main, x, y, 1, 1);
	let (sx, sy) = tile_point(harness, x, y);
	let surface = SurfaceAt::Form(main);
	// The tile's pollution layer (0x8000 of Civ3Painter::draw_tile's
	// layers, whose craters come first) drawn where the screen shows it.
	// The box is cleared first: what earlier cases drew there would
	// otherwise show around the layer.
	let drawn = |h: &mut Harness| {
		let mut cx = h.ui_cx();
		cx.with_surface(surface, |calls, s| {
			s.fill(calls.es(), (sx - 64) as u32, (sy - 32) as u32, 128, 64, 0)
		});
		civ3_ui::map::map_renderer::draw_vert_tile(
			&mut cx,
			me,
			sx - 64,
			sy - 32,
			surface,
			0,
			x,
			y,
			0x8000,
		);
		pixels(&mut cx, surface, sx - 64, sy - 32, sx + 64, sy + 32)
	};
	let before = drawn(harness);
	// The bombardment as unit_attack_tile makes it (its call at
	// 0x005b55f0), of the tile's territory's owner (none); the first seed
	// whose roll hits.
	let territory = 0;
	let has_craters = |h: &Harness| h.gs.tiles[map::tile_at(&h.gs, x, y)].has_craters(0);
	for seed in 1..40u32 {
		harness.set_game_rng(seed);
		harness.set_crt_rng(seed);
		Unit::destroy_tile_improvements(&mut harness.cx(), gun, true, x, y, territory);
		if has_craters(harness) {
			let record = Record::new()
				.add("seed", seed)
				.add("territory", territory)
				.add("edited", edited)
				.hex("rng", harness.game_rng())
				.hex("crt_rng", harness.crt_rng());
			harness.check("bombarded", record);
			break;
		}
	}
	harness.require(has_craters(harness), "The tile has craters");
	let after = drawn(harness);
	let record = Record::new()
		.add("x", x)
		.add("y", y)
		.add("sx", sx)
		.add("sy", sy)
		.hex("before", before)
		.hex("after", after);
	harness.check_in(
		"map_renderer_draw_craters",
		"0x004c4500",
		"bombarded_tile",
		record,
	);
	edits.restore(harness);
}

/// A map message over a city that the screen shows (Console::set_message,
/// as a city's disorder shows it): while the turn does not wait for orders,
/// it has the map drawn anew, so that the animator, which draws no other
/// frame then, draws the message; while the turn waits, the animator draws
/// every frame and the message asks for nothing. The map stays where it is.
fn test_map_message_frame(harness: &mut Harness) {
	harness.load_save("saves/benchmark_civ3complete.SAV");
	let main = harness.ui.console.id;
	let me = screen(harness).screen_player;
	let capital =
		find_city(&harness.gs, harness.gs.players[me as usize].capital).expect("a capital");
	let (x, y) = (
		i32::from(harness.gs.cities[capital].x),
		i32::from(harness.gs.cities[capital].y),
	);
	Console::center_on(&mut harness.ui_cx(), main, x, y, 1, 1);
	let city_name = harness.gs.cities[capital].name.view().to_vec();
	text_param_string(&mut harness.es, 0, &city_name, -1, -1);
	let run = |h: &mut Harness, name: &str, waiting: u8| {
		let console = h.ui.windows.part_mut::<Console>(main);
		console.turn_waiting = waiting;
		console.render.map_redraw = 0;
		let scroll = (console.scroll_x, console.scroll_y);
		Console::set_message(&mut h.ui_cx(), main, x, y, b"CIVIL_DISORDER", 0);
		let screen_data = screen(h);
		let r = Record::new()
			.add("shown", screen_data.render.message_count)
			.add(
				"scrolled",
				(screen_data.scroll_x, screen_data.scroll_y) != scroll,
			)
			.add("map_redraw", screen_data.render.map_redraw);
		h.check_in("map_message_show", "0x004d7810", name, r);
		// Its timer stopped and the message ended, so that no later loop
		// runs the timer or draws the message.
		h.ui_cx().engine(|calls, ui| {
			let graphics = BufferOwner::es(calls).jgl;
			let console = ui.windows.part_mut::<Console>(main);
			for m in &mut console.console_messages {
				m.timer.reset(graphics, calls);
				m.shown = 0;
			}
			ConsoleRender::remove_all_console_messages(console);
		});
	};
	run(harness, "turn_not_waiting", 0);
	run(harness, "turn_waiting", 1);
}

/// The replay screen's measure picker (ReplayScreen::set_up's picker, its
/// drop list opened by its field's button): a row clicked is chosen, which
/// tells the picker's slot 8.
fn test_replay_picker(harness: &mut Harness) {
	harness.load_save("saves/middle_ages_histograph.SAV");
	let replay = harness.ui.replay_screen.id;
	let picker = harness
		.ui
		.windows
		.part::<ReplayScreen>(replay)
		.picker
		.picker;
	let status = harness.ui.histograph_view.id;
	harness.queue_input("click 436 446; wait idle; click 420 491; wait idle; key ESCAPE");
	ReplayScreen::show(&mut harness.ui_cx(), replay);
	let r = Record::new()
		.add(
			"chosen",
			harness.ui.windows.pickers[picker].picker.selected_id,
		)
		.add(
			"page",
			harness.ui.windows.part::<HistographView>(status).page,
		);
	harness.check("score_clicked", r);
}

/// A right-click on a tile without a city of the player's or a unit it
/// sees opens the tile's info box (Console::right_click_tile,
/// 0x004ea399), which a click inside it, of either button, closes.
fn test_tile_info(harness: &mut Harness) {
	harness.load_save("saves/benchmark_civ3complete.SAV");
	let main = harness.ui.console.id;
	let me = screen(harness).screen_player;
	let capital =
		find_city(&harness.gs, harness.gs.players[me as usize].capital).expect("a capital");
	let (cx_, cy) = (
		i32::from(harness.gs.cities[capital].x),
		i32::from(harness.gs.cities[capital].y),
	);
	let found = (2..12).step_by(2).map(|d| (cx_ + d, cy)).find(|&(tx, ty)| {
		civ3_game::map::map::city_at(&harness.gs, tx, ty).is_none()
			&& Console::unit_at(&mut harness.ui_cx(), main, tx, ty, None).is_none()
	});
	harness.require(
		found.is_some(),
		"A tile east of the capital has no city and no unit",
	);
	let (x, y) = found.unwrap();
	Console::center_on(&mut harness.ui_cx(), main, x, y, 1, 1);
	let (sx, sy) = tile_point(harness, x, y);
	let run = |h: &mut Harness, name: &str, button: &str| {
		// The box's place as open_tile_info gives it: half a tile left of
		// the tile's point and 9 pixels below its top.
		let (left, top) = (sx - 64, sy + 9 - 32);
		h.queue_input(&format!("click {} {}{button}", left + 100, top + 120));
		Console::right_click_tile(&mut h.ui_cx(), main, x, y, sx, sy);
		// The click ended the box's modal run, so the right-click returned.
		let record = Record::new()
			.add("x", x)
			.add("y", y)
			.add("sx", sx)
			.add("sy", sy)
			.add("modal_count", h.ui.window_system.modal_count);
		h.check_in("tile_info_click", "0x005ab2a0", name, record);
	};
	run(harness, "left_click", "");
	run(harness, "right_click", " right");
}

/// The Civilopedia's Units section lists its entries in a tagged list whose
/// form keeps the base table (0x006665d8, installed at 0x00423578; the
/// section's constructor at 0x004d5c63 installs no other), so a right
/// press on a row reaches its slot 0x84. Then the list's down arrow pressed
/// and pressed again (the arrow button's repeat, the scroll bar's slot
/// 0xc8).
fn test_pedia_list(harness: &mut Harness) {
	harness.load_save("saves/benchmark_civ3complete.SAV");
	let pedia = harness.ui.civilopedia.id;
	let at = harness
		.ui
		.windows
		.part::<Civilopedia>(pedia)
		.section(Civilopedia::UNITS);
	harness.queue_input(
		"click 633 690; mouse down 633 690; mouse down 633 690; mouse up 633 690; wait idle; \
		 click 300 263 right; wait idle; key ESCAPE",
	);
	Civilopedia::view_entry(&mut harness.ui_cx(), pedia, at, true);
	let p = harness.ui.windows.part::<Civilopedia>(pedia);
	let head = p.entry(at).section().expect("the Units section's head");
	let (list, chosen) = (head.list.id, head.chosen);
	let current = p.current;
	// The click and the repeated press each moved the list a row.
	let r = Record::new().add("top", harness.ui.windows.part::<ListBox>(list).top);
	harness.check("list_scrolled", r);
	// The press selected the row under it, whose entry the release opened.
	let r = Record::new()
		.add("chosen", chosen)
		.add(
			"selected",
			harness.ui.windows.part::<ListBoxBase>(list).selected,
		)
		.add("notice", harness.ui.list_box_notice)
		.add("current", current);
	harness.check_in("tagged_list_box_right_down", "0x004272b0", "units_row_3", r);
}

pub const TESTS: &[TestEntry] = &[
	rule_test!(
		"ui_misc",
		"main_screen_debug_key",
		"0x004e3680",
		test_debug_mode
	),
	rule_test!(
		"ui_misc",
		"main_screen_confirm_population_unit",
		"0x004da120",
		test_population_unit
	),
	rule_test!(
		"ui_misc",
		"main_screen_skip_units",
		"0x004dfab0",
		test_skip_first_turn
	),
	rule_test!(
		"ui_misc",
		"map_renderer_draw_craters",
		"0x004c4500",
		test_craters
	),
	rule_test!(
		"ui_misc",
		"map_message_show",
		"0x004d7810",
		test_map_message_frame
	),
	rule_test!(
		"ui_misc",
		"replay_picker_choose",
		"0x0058e530",
		test_replay_picker
	),
	rule_test!("ui_misc", "tile_info_click", "0x005ab2a0", test_tile_info),
	rule_test!(
		"ui_misc",
		"main_screen_double_click",
		"0x004eada0",
		test_double_click_removed_unit
	),
	rule_test!(
		"ui_misc",
		"scroll_bar_arrow_repeat",
		"0x0060de20",
		test_pedia_list
	),
];
