//! The main screen's debug mode, its question on a city's last citizen,
//! the units a hotseat player who sits out skips, the map's craters, the
//! replay screen's picker, the tile's info box and the Civilopedia's
//! tagged list.

use civ3_base::x86::ftol;
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::pcx::SurfaceOwner;
use civ3_game::city::City;
use civ3_game::id_list::deferred_deletions_flush;
use civ3_game::map::map::city_at;
use civ3_game::state::{find_city, find_unit, map, scenario};
use civ3_game::unit::Unit;
use civ3_ui::animator_state::Animator;
use civ3_ui::civilopedia::Civilopedia;
use civ3_ui::engine::form::SurfaceAt;
use civ3_ui::list_box::{ListBox, ListBoxBase};
use civ3_ui::main_screen::MainScreen;
use civ3_ui::replay_screen::ReplayScreen;
use civ3_ui::state::UiCx;
use civ3_ui::victory_status::VictoryStatus;

use crate::harness::{Harness, Record, TestEntry, UiHarness, rule_test};
use civ3_game::testing::rules::RuleEdits;

/// A checksum of a surface's pixels in a box, every second pixel each way.
fn pixels(cx: &mut UiCx<'_>, at: SurfaceAt, left: i32, top: i32, right: i32, bottom: i32) -> u32 {
	cx.with_surface(at, |calls, surface| {
		let es = calls.es();
		let mut hash = 2_166_136_261u32;
		let mut y = top;
		while y < bottom {
			let mut x = left;
			while x < right {
				hash ^= surface.get_pixel(es, x as u32, y as u32);
				hash = hash.wrapping_mul(16_777_619);
				x += 2;
			}
			y += 2;
		}
		hash
	})
}

/// Where the main screen draws the tile, centred on it first.
fn tile_point(h: &mut Harness, x: i32, y: i32) -> (i32, i32) {
	let main = h.ui.main_screen.id;
	let (mut sx, mut sy) = (0, 0);
	MainScreen::tile_to_point(&mut h.ui_cx(), main, x, y, &mut sx, &mut sy);
	(sx, sy)
}

fn screen(h: &Harness) -> &MainScreen {
	h.ui.windows.part::<MainScreen>(h.ui.main_screen.id)
}

/// A double click whose earlier press chose a unit since disbanded and
/// freed: the unit is passed over rather than read.
fn test_double_click_removed_unit(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let main = h.ui.main_screen.id;
	let me = screen(h).screen_player;
	let (unit, x, y) =
		h.gs.units
			.iter()
			.find(|(_, u)| u.owner != me && city_at(&h.gs, u.x, u.y).is_none())
			.map(|(handle, u)| (handle, u.x, u.y))
			.expect("the save has another player's unit outside a city");
	MainScreen::center_on(&mut h.ui_cx(), main, x, y, 0, 1, 1);
	let (sx, sy) = tile_point(h, x, y);
	h.ui.keys_off = 0;
	{
		let s = h.ui.windows.part_mut::<MainScreen>(main);
		s.clicked_unit = Some(unit);
		s.clicked_city = None;
		s.clicked_box_part = -1;
	}
	// A unit's slot is freed when the turn loop flushes the deferred
	// deletions, so the clicked unit goes stale once a turn passes.
	Unit::disband(&mut h.cx(), unit);
	deferred_deletions_flush(&mut h.cx());
	MainScreen::double_click(&mut h.ui_cx(), main, sx, sy);
	let s = screen(h);
	let r = Record::new()
		.add("unit_alive", h.gs.units.contains(unit))
		.add("double_clicked", s.double_clicked);
	h.check_in("main_screen_double_click", "0x004eada0", "removed_unit", r);
}

fn test_debug_mode(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let main = h.ui.main_screen.id;
	let me = screen(h).screen_player;
	MainScreen::debug_start(&mut h.ui_cx(), main);
	let race = h.gs.players[me as usize].race;
	let civ = scenario::civilization(&h.gs, race);
	let r = Record::new()
		.hex("debug_bits", h.gs.game.debug_bits)
		.add(
			"score",
			ftol(f64::from(h.gs.players[me as usize].score.get())),
		)
		.add("name", String::from_utf8_lossy(civ.name.view()).as_ref())
		.add("noun", String::from_utf8_lossy(civ.noun.view()).as_ref());
	h.check_in("main_screen_debug_start", "0x004e3210", "single_player", r);
	let record = |h: &Harness| {
		let s = screen(h);
		Record::new()
			.add("mode", s.mode)
			.add("type", s.debug_type)
			.add("player", s.debug_player)
			.add("experience", s.debug_experience)
	};
	h.queue_input("key ESCAPE");
	MainScreen::debug_key(&mut h.ui_cx(), main);
	let r = record(h);
	h.check("escape", r);

	// The Player button (button 2) asks for the player (EDITORWHO), the
	// next one taken; back in the unit list, Return takes its unit.
	h.queue_input("click 373 627; wait idle; key DOWN; key RETURN; wait idle; key RETURN");
	MainScreen::debug_key(&mut h.ui_cx(), main);
	let r = record(h);
	h.check_in("main_screen_choose_player", "0x004e3370", "next_player", r);
	// The Experience button (button 3) lists the levels, the second taken.
	h.queue_input("click 508 627; wait idle; key DOWN; key RETURN; wait idle; key RETURN");
	MainScreen::debug_key(&mut h.ui_cx(), main);
	let r = record(h);
	h.check("experience_button", r);
	// The list's down arrow clicked twice, then held: a press and the press
	// again (the button's repeat), the list moved before the first row
	// shown is clicked and taken.
	h.queue_input(
		"click 842 599; click 842 599; mouse down 842 599; mouse down 842 599; mouse up 842 599; wait idle; \
		 click 300 170; key RETURN",
	);
	MainScreen::debug_key(&mut h.ui_cx(), main);
	let r = record(h);
	h.check_in(
		"popup_choices_slot_e4",
		"0x00426e30",
		"unit_list_scrolled",
		r,
	);
	// The pointer over the caption (the frame's hit test, the popup's slot
	// 0x144), then the caption dragged 20 pixels right and down: the second
	// row is clicked where it moved to, at y 215 (the third row before the
	// drag).
	h.queue_input(
		"move 500 115; wait idle; mouse down 500 115; move 520 135; mouse up 520 135; wait idle; \
		 click 320 215; key RETURN",
	);
	MainScreen::debug_key(&mut h.ui_cx(), main);
	let r = record(h);
	h.check_in("popup_hit_test", "0x00613860", "caption_dragged", r);

	// The mode's click on a tile makes the unit (perform_action's mode 12)
	// and leaves the mode on for the next one.
	let capital = find_city(&h.gs, h.gs.players[me as usize].capital);
	h.require(capital.is_some(), "The player has a capital");
	let capital = capital.unwrap();
	let (cx_, cy) = (
		i32::from(h.gs.cities[capital].x),
		i32::from(h.gs.cities[capital].y),
	);
	let last = h.gs.unit_list.last;
	let mode = screen(h).mode;
	MainScreen::perform_action(&mut h.ui_cx(), main, mode, cx_, cy);
	let debug_type = screen(h).debug_type;
	let mut made = String::new();
	for id in 0..=h.gs.unit_list.last {
		let Some(u) = find_unit(&h.gs, id) else {
			continue;
		};
		let unit = &h.gs.units[u];
		if unit.x != cx_ || unit.y != cy {
			continue;
		}
		if id > last || unit.r#type == debug_type {
			made += &format!("{id}:{}/{}/{};", unit.owner, unit.r#type, unit.experience);
		}
	}
	let r = record(h)
		.add("last", h.gs.unit_list.last)
		.add("made", made)
		.hex("player_bits", h.gs.game.player_bits)
		.add(
			"selected",
			screen(h).current_unit_holder.current_unit.is_some(),
		);
	h.check_in("main_screen_create_unit", "0x004e6cb0", "at_capital", r);
	// The turn's loop selecting another unit, or none, leaves the mode on.
	MainScreen::select_unit(&mut h.ui_cx(), main, None, 0);
	let r = record(h).add(
		"selected",
		screen(h).current_unit_holder.current_unit.is_some(),
	);
	h.check_in(
		"main_screen_select_unit",
		"0x004dba70",
		"create_unit_kept",
		r,
	);
}

/// A size-1 city of the player's without a food surplus finishing a
/// Settler (city_spawn_unit_if_done): the city cannot give its population,
/// so the player is asked (ABANDONBASE) whether to wait, zoom to the city
/// or abandon it.
fn test_population_unit(h: &mut Harness) {
	let run = |h: &mut Harness, name: &str, steps: &str| {
		h.load_save("saves/benchmark_civ3complete.SAV");
		let city = find_city(&h.gs, 268);
		let me = screen(h).screen_player;
		h.require(
			city.is_some_and(|c| {
				let c = &h.gs.cities[c];
				i32::from(c.owner) == me
					&& c.population.size == 1
					&& c.yields[City::food_surplus as usize] == 0
			}),
			"City 268 is the player's, of size 1 and no food surplus",
		);
		let city = city.unwrap();
		let mut settler = -1;
		let mut t = 0;
		while t < h.gs.scenario.unit_type_count && settler == -1 {
			if scenario::unit_type(&h.gs, t).population_cost > 0 {
				settler = t;
			}
			t += 1;
		}
		h.gs.cities[city].order.r#type = City::unit;
		h.gs.cities[city].order.id = settler;
		let cost = City::order_cost(&mut h.gs, city);
		h.gs.cities[city].shields = cost;
		h.gs.zoom_to_city = 0;
		h.set_game_rng(0x1234);
		h.set_crt_rng(0x1234);
		let (x, y) = (
			i32::from(h.gs.cities[city].x),
			i32::from(h.gs.cities[city].y),
		);
		let settlers = |h: &Harness| {
			let mut n = 0;
			for id in 0..=h.gs.unit_list.last {
				if let Some(u) = find_unit(&h.gs, id) {
					let u = &h.gs.units[u];
					if u.x == x && u.y == y && u.owner == me && u.r#type == settler {
						n += 1;
					}
				}
			}
			n
		};
		let before = settlers(h);
		h.queue_input(steps);
		City::spawn_unit_if_done(&mut h.cx(), city);
		let after = find_city(&h.gs, 268);
		let r = Record::new()
			.add("settler", settler)
			.add("cost", scenario::unit_type(&h.gs, settler).population_cost)
			.add("city_kept", after.is_some())
			.add("size", after.map_or(-1, |c| h.gs.cities[c].population.size))
			.add("shields", after.map_or(-1, |c| h.gs.cities[c].shields))
			.add("zoom", h.gs.zoom_to_city)
			.add("settlers_made", settlers(h) - before)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check_in("main_screen_confirm_population_unit", "0x004da120", name, r);
	};
	run(h, "delay", "key RETURN");
	run(h, "zoom", "key DOWN; key RETURN");
	run(h, "abandon", "key DOWN; key DOWN; key RETURN");
}

/// Hotseat in a scenario whose leaders sit out first turns:
/// perform_interturn (0x004f5fe1, 0x004f6004) skips the units of a human
/// player whose LEAD record's skip-first-turn count is above the turn. The
/// WWII in the Pacific scenario gives its second leader (player 2's) one
/// turn; the game is a hotseat one with player 2 played by a person too.
fn test_skip_first_turn(h: &mut Harness) {
	h.load_save("saves/pacific_kamikaze.SAV");
	let main = h.ui.main_screen.id;
	let skip =
		h.gs.scenario
			.leaders
			.as_ref()
			.map_or(0, |l| l[1].skip_first_turn);
	h.require(
		h.gs.game.turn == 0 && skip == 1 && h.gs.players[2].id == 2,
		"Player 2's leader sits out the first turn",
	);
	h.gs.game.is_offline_mp = 1;
	h.gs.game.human_players |= 1 << 2;
	// A damaged unit that has not moved rests (status bit 1,
	// unit_skip_turn).
	let record = |h: &Harness, who: i32| {
		let (mut count, mut moved, mut resting) = (0, 0, 0);
		for id in 0..=h.gs.unit_list.last {
			let Some(u) = find_unit(&h.gs, id) else {
				continue;
			};
			let u = &h.gs.units[u];
			if u.owner != who {
				continue;
			}
			count += 1;
			moved += u.moves_used;
			resting += i32::from(u.status & 1 != 0);
		}
		Record::new()
			.add("units", count)
			.add("moves_used", moved)
			.add("resting", resting)
	};
	let mut sits = Record::new();
	for p in 1..=3 {
		let out = MainScreen::player_sits_out(&mut h.ui_cx(), main, p) != 0;
		sits = sits.add(&format!("sits_out{p}"), out);
	}
	h.check_in(
		"main_screen_player_sits_out",
		"0x004dfb10",
		"hotseat_first_turn",
		sits,
	);
	let r = record(h, 2);
	h.check("player_2_before", r);
	MainScreen::skip_units(&mut h.ui_cx(), main, 2);
	let r = record(h, 2);
	h.check("player_2_skipped", r);
	let r = record(h, 1);
	h.check("player_1_untouched", r);
}

/// Craters: a bombardment by a unit whose type creates them
/// (unit_destroy_tile_improvements, 0x005b4dc0) marks the tile, which the
/// map then draws (MapRenderer::draw_pollution's craters layer, renderer
/// slot 0xc4).
fn test_craters(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let main = h.ui.main_screen.id;
	let me = screen(h).screen_player;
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
	let mut gun = None;
	let (mut x, mut y) = (-1, -1);
	let mut id = 0;
	while id <= h.gs.unit_list.last && gun.is_none() {
		let at = find_unit(&h.gs, id);
		id += 1;
		let Some(u) = at else {
			continue;
		};
		let unit = &h.gs.units[u];
		if unit.owner != me || scenario::unit_type(&h.gs, unit.r#type).bombard_strength <= 0 {
			continue;
		}
		for step in steps {
			let (tx, ty) = (unit.x + step[0], unit.y + step[1]);
			if !h.gs.scenario.map.in_bounds(tx, ty) {
				continue;
			}
			let t = &h.gs.tiles[map::tile_at(&h.gs, tx, ty)];
			if t.is_water() != 0
				|| t.get_territory() != 0
				|| civ3_game::map::map::city_at(&h.gs, tx, ty).is_some()
			{
				continue;
			}
			gun = Some(u);
			x = tx;
			y = ty;
			break;
		}
	}
	h.require(
		gun.is_some(),
		"A bombarding unit of the player's is beside a land tile outside any territory",
	);
	let gun = gun.unwrap();
	// Where its type makes no craters in these rules, the editor's flag set.
	let edits = RuleEdits::new(h);
	let r#type = h.gs.units[gun].r#type;
	let edited = scenario::unit_type(&h.gs, r#type).creates_craters == 0;
	if edited {
		edits.set(
			h,
			move |gs| {
				&mut gs.scenario.unit_types.as_mut().expect("the unit types")[r#type as usize]
					.creates_craters
			},
			1u8,
		);
	}
	MainScreen::center_on(&mut h.ui_cx(), main, x, y, 0, 1, 1);
	let (sx, sy) = tile_point(h, x, y);
	let surface = SurfaceAt::Form(main);
	// The tile's pollution layer (0x8000 of MapRenderer::draw_tile's
	// layers, whose craters come first) drawn where the screen shows it.
	// The box is cleared first: what earlier cases drew there would
	// otherwise show around the layer.
	let drawn = |h: &mut Harness| {
		let mut cx = h.ui_cx();
		cx.with_surface(surface, |calls, s| {
			s.fill(calls.es(), (sx - 64) as u32, (sy - 32) as u32, 128, 64, 0)
		});
		civ3_ui::map::map_renderer::draw_tile(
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
	let before = drawn(h);
	// The bombardment as unit_attack_tile makes it (its call at
	// 0x005b55f0), of the tile's territory's owner (none); the first seed
	// whose roll hits.
	let territory = 0;
	let has_craters = |h: &Harness| h.gs.tiles[map::tile_at(&h.gs, x, y)].has_craters(0) != 0;
	for seed in 1..40u32 {
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		Unit::destroy_tile_improvements(&mut h.cx(), gun, true, x, y, territory);
		if has_craters(h) {
			let r = Record::new()
				.add("seed", seed)
				.add("territory", territory)
				.add("edited", edited)
				.hex("rng", h.game_rng())
				.hex("crt_rng", h.crt_rng());
			h.check("bombarded", r);
			break;
		}
	}
	h.require(has_craters(h), "The tile has craters");
	let after = drawn(h);
	let r = Record::new()
		.add("x", x)
		.add("y", y)
		.add("sx", sx)
		.add("sy", sy)
		.hex("before", before)
		.hex("after", after);
	h.check_in(
		"map_renderer_draw_craters",
		"0x004c4500",
		"bombarded_tile",
		r,
	);
	edits.restore(h);
}

/// A map message over a city that the screen shows (MainScreen::map_message,
/// as a city's disorder shows it): while the turn does not wait for orders,
/// it has the map drawn anew, so that the animator, which draws no other
/// frame then, draws the message; while the turn waits, the animator draws
/// every frame and the message asks for nothing. The map stays where it is.
fn test_map_message_frame(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let main = h.ui.main_screen.id;
	let me = screen(h).screen_player;
	let capital = find_city(&h.gs, h.gs.players[me as usize].capital).expect("a capital");
	let (x, y) = (
		i32::from(h.gs.cities[capital].x),
		i32::from(h.gs.cities[capital].y),
	);
	MainScreen::center_on(&mut h.ui_cx(), main, x, y, 0, 1, 1);
	let city_name = h.gs.cities[capital].name.view().to_vec();
	text_param_string(&mut h.es, 0, &city_name, -1, -1);
	let run = |h: &mut Harness, name: &str, waiting: u8| {
		let s = h.ui.windows.part_mut::<MainScreen>(main);
		s.turn_waiting = waiting;
		s.animator.map_redraw = 0;
		let scroll = (s.scroll_x, s.scroll_y);
		MainScreen::map_message(&mut h.ui_cx(), main, x, y, b"CIVIL_DISORDER", 0);
		let s = screen(h);
		let r = Record::new()
			.add("shown", s.animator.message_count)
			.add("scrolled", (s.scroll_x, s.scroll_y) != scroll)
			.add("map_redraw", s.animator.map_redraw);
		h.check_in("map_message_show", "0x004d7810", name, r);
		// Its timer stopped and the message ended, so that no later loop
		// runs the timer or draws the message.
		h.ui_cx().engine(|calls, ui| {
			let graphics = SurfaceOwner::es(calls).jgl;
			let s = ui.windows.part_mut::<MainScreen>(main);
			for m in &mut s.map_messages {
				m.timer.reset(graphics, calls);
				m.shown = 0;
			}
			Animator::end_messages(s);
		});
	};
	run(h, "turn_not_waiting", 0);
	run(h, "turn_waiting", 1);
}

/// The replay screen's measure picker (ReplayScreen::set_up's picker, its
/// drop list opened by its field's button): a row clicked is chosen, which
/// tells the picker's slot 8.
fn test_replay_picker(h: &mut Harness) {
	h.load_save("saves/middle_ages_histograph.SAV");
	let replay = h.ui.replay_screen.id;
	let picker = h.ui.windows.part::<ReplayScreen>(replay).picker.picker;
	let status = h.ui.victory_status.id;
	h.queue_input("click 436 446; wait idle; click 420 491; wait idle; key ESCAPE");
	ReplayScreen::show(&mut h.ui_cx(), replay);
	let r = Record::new()
		.add("chosen", h.ui.windows.pickers[picker].picker.chosen)
		.add("page", h.ui.windows.part::<VictoryStatus>(status).page);
	h.check("score_clicked", r);
}

/// A right-click on a tile without a city of the player's or a unit it
/// sees opens the tile's info box (MainScreen::right_click_tile,
/// 0x004ea399), which a click inside it, of either button, closes.
fn test_tile_info(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let main = h.ui.main_screen.id;
	let me = screen(h).screen_player;
	let capital = find_city(&h.gs, h.gs.players[me as usize].capital).expect("a capital");
	let (cx_, cy) = (
		i32::from(h.gs.cities[capital].x),
		i32::from(h.gs.cities[capital].y),
	);
	let (mut x, mut y) = (-1, -1);
	let mut d = 2;
	while d < 12 && x < 0 {
		let (tx, ty) = (cx_ + d, cy);
		if civ3_game::map::map::city_at(&h.gs, tx, ty).is_none()
			&& MainScreen::unit_at(&mut h.ui_cx(), main, tx, ty, None).is_none()
		{
			x = tx;
			y = ty;
		}
		d += 2;
	}
	h.require(x >= 0, "A tile east of the capital has no city and no unit");
	MainScreen::center_on(&mut h.ui_cx(), main, x, y, 0, 1, 1);
	let (sx, sy) = tile_point(h, x, y);
	let run = |h: &mut Harness, name: &str, button: &str| {
		// The box's place as open_tile_info gives it: half a tile left of
		// the tile's point and 9 pixels below its top.
		let (left, top) = (sx - 64, sy + 9 - 32);
		h.queue_input(&format!("click {} {}{button}", left + 100, top + 120));
		MainScreen::right_click_tile(&mut h.ui_cx(), main, x, y, sx, sy);
		// The click ended the box's modal run, so the right-click returned.
		let r = Record::new()
			.add("x", x)
			.add("y", y)
			.add("sx", sx)
			.add("sy", sy)
			.add("modal_count", h.ui.ui_defaults.modal_count);
		h.check_in("tile_info_click", "0x005ab2a0", name, r);
	};
	run(h, "left_click", "");
	run(h, "right_click", " right");
}

/// The Civilopedia's Units section lists its entries in a tagged list whose
/// form keeps the base table (0x006665d8, installed at 0x00423578; the
/// section's constructor at 0x004d5c63 installs no other), so a right
/// press on a row reaches its slot 0x84. Then the list's down arrow pressed
/// and pressed again (the arrow button's repeat, the scroll bar's slot
/// 0xc8).
fn test_pedia_list(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let pedia = h.ui.civilopedia.id;
	let at =
		h.ui.windows
			.part::<Civilopedia>(pedia)
			.section(Civilopedia::units);
	h.queue_input(
		"click 633 690; mouse down 633 690; mouse down 633 690; mouse up 633 690; wait idle; \
		 click 300 263 right; wait idle; key ESCAPE",
	);
	Civilopedia::show_entry(&mut h.ui_cx(), pedia, at, 1);
	let p = h.ui.windows.part::<Civilopedia>(pedia);
	let head = p.entry(at).section().expect("the Units section's head");
	let (list, chosen) = (head.list.id, head.chosen);
	let current = p.current;
	// The click and the repeated press each moved the list a row.
	let r = Record::new().add("top", h.ui.windows.part::<ListBox>(list).top);
	h.check("list_scrolled", r);
	// The press selected the row under it, whose entry the release opened.
	let r = Record::new()
		.add("chosen", chosen)
		.add("selected", h.ui.windows.part::<ListBoxBase>(list).selected)
		.add("notice", h.ui.list_box_notice)
		.add("current", current);
	h.check_in("tagged_list_box_slot_84", "0x004272b0", "units_row_3", r);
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
