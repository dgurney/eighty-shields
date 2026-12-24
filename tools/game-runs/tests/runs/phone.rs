//! Exercise touch paths through the actual game. Compare game values or
//! complete frames so a control lighting up alone cannot pass a test.
use std::fmt::Write as _;
use std::fs;
use std::io::BufReader;
use std::path::Path;
use std::time::Duration;

use civ3_game_runs::Case;

const LIMIT: Duration = Duration::from_secs(120);
const NOTCHED: &str = "874x402,62,0,62,20";
const DUO: &str = "678x466,84,0,0,34";
const COMPACT: &str = "480x280";
const LOAD_COMPACT: &[(i32, i32)] = &[(110, 164), (406, 242), (240, 204)];
const LOAD: &[(i32, i32)] = &[(201, 249), (665, 344), (437, 255)];
const ENLARGE_CITY: &str = "touch down 1 255 155;touch down 2 345 155;\
    touch move 1 220 155;touch move 2 380 155;touch up 2 380 155;touch up 1 220 155;wait idle;";

fn replace_save(overlay: &Path, name: &str) {
	let save = Path::new(env!("CARGO_MANIFEST_DIR"))
		.join("../../saves")
		.join(name);
	fs::copy(save, overlay.join("Conquests/Saves/Bench/bench.SAV")).unwrap();
}

fn taps(points: &[(i32, i32)]) -> String {
	let mut script = String::new();
	for (x, y) in points {
		write!(script, "touch down 1 {x} {y};touch up 1 {x} {y};wait idle;").unwrap();
	}
	script
}

fn double_tap(x: i32, y: i32) -> String {
	double_tap_after(x, y, 70)
}

fn double_tap_after(x: i32, y: i32, delay: u32) -> String {
	let (a, b) = (x + 2, y + 3);
	format!(
		"touch down 1 {x} {y};wait 45;touch up 1 {x} {y};wait {delay};touch down 1 {a} {b};wait 45;touch up 1 {a} {b};wait idle;"
	)
}

fn play(case: &Case, overlay: &Path, layout: &str, script: &str, expected: &[&str]) {
	let mut cmd = case.command();
	let dump = overlay.join("0_values.txt");
	cmd.current_dir(overlay)
		.env("CIV3R_OVERLAY", overlay)
		.env("CIV3R_PHONE", layout)
		.env("CIV3R_VALUE_DUMP", overlay)
		.env("CIV3R_SCRIPT", format!("wait idle;{script}hash;quit"));
	case.run_ok(layout, cmd);
	let state = fs::read_to_string(&dump).unwrap();
	for line in expected {
		assert!(
			state.contains(line),
			"{layout}: expected {line:?} in the game state"
		);
	}
	fs::remove_file(dump).unwrap();
}

// Sample in touch coordinates. Animations elsewhere in the frame (the
// leader, units, and terrain) can change between shots of the same control.
fn pixels(dir: &Path, name: impl AsRef<Path>) -> impl Fn(usize, usize) -> [u8; 3] {
	let file = BufReader::new(fs::File::open(dir.join(name)).unwrap());
	let mut reader = png::Decoder::new(file).read_info().unwrap();
	let mut data = vec![0; reader.output_buffer_size().unwrap()];
	let info = reader.next_frame(&mut data).unwrap();
	assert_eq!(info.color_type, png::ColorType::Rgb);
	move |x, y| data.as_chunks::<3>().0[2 * (y * info.width as usize + x)]
}

// Look for white lettering across the notice. The terrain behind it
// can be bright even when shaded, and individual units can have white pixels.
fn notice_at(image: &impl Fn(usize, usize) -> [u8; 3], y: usize) -> bool {
	[362, 412, 462]
		.into_iter()
		.all(|left| (y - 5..y + 6).any(|row| (left..left + 50).any(|x| image(x, row) == [255; 3])))
}

// On animated screens, sample the handoff before the first movement
// so the comparison doesn't count the animation itself as a flash.
fn transition(name: &str, x: i32, y: i32, ms: u32) -> String {
	format!(
		"touch down 1 {x} {y};wait 80;shot {name}-pressed.png;\
		 touch up 1 {x} {y};wait {ms};shot {name}-during.png;\
		 wait idle;shot {name}-done.png;"
	)
}

fn check_transition(dir: &Path, name: &str) {
	let image = |stage| fs::read(dir.join(format!("{name}-{stage}.png"))).unwrap();
	let before = image("pressed");
	let during = image("during");
	let after = image("done");
	assert!(before != after, "{name} did not change the screen");
	assert!(
		during == before || during == after,
		"partial frame on {name}"
	);
}

// On static screens any third image is a flash. Record on presentation
// so even an intermediate image within the same clock tick is checked.
fn recorded_transition(name: &str, x: i32, y: i32) -> String {
	format!(
		"touch down 1 {x} {y};wait 80;frames start {name};\
		 touch up 1 {x} {y};wait idle;frames stop;"
	)
}

fn check_recorded_transition(dir: &Path, name: &str) {
	let frame = |i| dir.join(format!("{name}-{i:04}.png"));
	assert!(frame(0).exists(), "no initial frame for {name}");
	assert!(frame(1).exists(), "{name} did not change the screen");
	assert!(!frame(2).exists(), "intermediate frame on {name}");
}

#[test]
fn founding_a_town_keeps_the_map_and_prompt_separate() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("founding");
	replace_save(&overlay, "persia_before_first_city.SAV");
	let script =
		taps(LOAD) + &recorded_transition("found", 218, 372) + &transition("accept", 512, 247, 4);
	play(
		&case,
		&overlay,
		NOTCHED,
		&script,
		&["\ncities[0].name = \"Persepolis\"\n"],
	);
	check_recorded_transition(&overlay, "found");
	check_transition(&overlay, "accept");
}

#[test]
fn founding_a_town_waits_for_its_first_citizen() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("village");
	replace_save(&overlay, "persia_before_first_city.SAV");
	// The new borders take a village. Its map reward redraws the
	// terrain while the game is still setting up Persepolis.
	let script = taps(LOAD)
		+ &taps(&[(218, 372)])
		+ "touch down 1 512 247;touch up 1 512 247;wait 1480;shot village.png;\
		   wait 970;shot founded.png;wait 1300;wait idle;"
		+ &taps(&[(788, 27)])
		+ "shot map.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let village = pixels(&overlay, "village.png");
	let founded = pixels(&overlay, "founded.png");
	let map = pixels(&overlay, "map.png");
	// The hourglass replaces the spent settler for both messages.
	// The population badge and name arrive with the second message.
	assert!((330..375).all(|y| (663..775).all(|x| village(x, y) == founded(x, y))));
	assert!((324..550).all(|x| founded(x, 238) == map(x, 238)));
	assert!((324..550).any(|x| village(x, 238) != founded(x, 238)));
}

#[test]
fn persian_units_keep_their_colours_across_the_stack_and_production_picker() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("unit-colours");
	replace_save(&overlay, "persia_before_first_city.SAV");
	let script = taps(LOAD)
		+ &taps(&[(661, 340)])
		+ "shot stack.png;"
		+ &taps(&[(750, 127), (218, 372), (512, 247)])
		+ "wait 3600;wait idle;shot town.png;"
		+ &taps(&[(665, 80), (781, 27)])
		+ "shot back.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let stack = pixels(&overlay, "stack.png");
	let town = pixels(&overlay, "town.png");
	let back = pixels(&overlay, "back.png");
	// Each sprite has a green tunic. The desktop's shared icon palette
	// can still be red before it paints its own production list.
	let green = |[r, g, b]: [u8; 3]| g.saturating_sub(r.max(b)) > 30;
	for top in [152, 210] {
		assert!((top..top + 55).any(|y| (110..157).any(|x| green(stack(x, y)))));
	}
	assert!((62..115).any(|y| (545..599).any(|x| green(town(x, y)))));
	assert!((62..115).all(|y| (545..599).all(|x| town(x, y) == back(x, y))));
}

#[test]
fn city_queue_travel_and_exit_show_complete_frames() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("city-frames");
	// Queue a Guerilla in Texcoco. Rebuilding the list temporarily
	// closes it. The next city then draws its terrain before its figures.
	let script = taps(LOAD)
		+ &double_tap(577, 131)
		+ &taps(&[(674, 118), (437, 75), (775, 345)])
		+ &recorded_transition("queue", 245, 174)
		+ &taps(&[(782, 28)])
		+ &transition("next", 511, 27, 16)
		+ &transition("close", 788, 27, 16);
	play(
		&case,
		&overlay,
		NOTCHED,
		&script,
		&["\ncities[24].queue[0].id = 75\n"],
	);
	check_recorded_transition(&overlay, "queue");
	for name in ["next", "close"] {
		check_transition(&overlay, name);
	}
}

#[test]
fn advisor_switches_keep_the_portraits_and_figures_together() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("advisor-frames");
	let script = taps(LOAD)
		+ &recorded_transition("domestic", 182, 27)
		+ &taps(&[(89, 98), (89, 160)])
		+ &recorded_transition("foreign", 89, 222)
		+ &taps(&[(89, 284)])
		+ &recorded_transition("science", 89, 346);
	play(&case, &overlay, NOTCHED, &script, &[]);
	for name in ["domestic", "foreign", "science"] {
		check_recorded_transition(&overlay, name);
	}
}

#[test]
fn visiting_a_city_keeps_the_advisors_list_and_scroll_position() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("advisor-city");
	// Visit from a scrolled city list and from the city names above
	// a garrison and a cultural history.
	let visits = [
		(
			"domestic",
			taps(&[(464, 77), (785, 270), (785, 270)]),
			(232, 187),
		),
		("military", taps(&[(89, 160), (407, 175)]), (495, 125)),
		("culture", taps(&[(89, 282), (180, 223)]), (441, 76)),
	];
	let mut script = taps(LOAD) + &taps(&[(182, 27)]);
	for (name, report, city) in &visits {
		write!(
			script,
			"{report}shot {name}.png;{}shot {name}-city.png;{}shot {name}-returned.png;",
			taps(&[*city]),
			taps(&[(788, 27)]),
		)
		.unwrap();
	}
	play(&case, &overlay, NOTCHED, &script, &[]);
	for (name, _, (_, row)) in visits {
		let list = pixels(&overlay, format!("{name}.png"));
		let city = pixels(&overlay, format!("{name}-city.png"));
		let returned = pixels(&overlay, format!("{name}-returned.png"));
		assert!(
			(150..780).any(|x| list(x, row as usize) != city(x, row as usize)),
			"{name}"
		);
		// The advisor's expression can change when returning from the city.
		for y in 52..380 {
			for x in 126..812 {
				assert_eq!(list(x, y), returned(x, y), "{name} at ({x}, {y})");
			}
		}
	}
}

#[test]
fn cultural_advisor_keeps_scrolled_cities_after_advice_and_switching_advisors() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("culture-list");
	// Cempoala and Chalco are beyond the first eight calculated cities.
	let script = taps(LOAD_COMPACT)
		+ &taps(&[(120, 27), (26, 209)])
		+ &taps(&[(448, 245); 5])
		+ "shot cities.png;"
		+ &taps(&[(366, 20), (449, 82)])
		+ "shot advice.png;"
		+ &taps(&[(25, 24), (26, 209)])
		+ "shot switched.png;"
		+ &taps(&[(160, 165)])
		+ "shot details.png;"
		+ &taps(&[(96, 75)])
		+ "shot back.png;";
	play(&case, &overlay, COMPACT, &script, &[]);
	let cities = pixels(&overlay, "cities.png");
	let details = pixels(&overlay, "details.png");
	assert!((65..420).any(|x| cities(x, 165) != details(x, 165)));
	for name in ["advice.png", "switched.png", "back.png"] {
		let returned = pixels(&overlay, name);
		for y in 148..268 {
			for x in 65..470 {
				assert_eq!(cities(x, y), returned(x, y), "{name} at ({x}, {y})");
			}
		}
	}
}

#[test]
fn list_swipes_belong_to_the_list_where_they_start() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("list-drag");
	// Cross the column headings before lifting. The list should travel
	// just as far as with a single motion, even after leaving its bounds.
	let script = taps(LOAD)
		+ &taps(&[(182, 27), (464, 77)])
		+ "shot start.png;touch down 1 350 330;touch move 1 350 132;wait 80;\
		   touch up 1 350 42;wait idle;shot split.png;"
		+ &taps(&[(210, 78), (464, 77)])
		+ "touch down 1 350 124;touch move 1 350 310;touch up 1 350 175;wait idle;shot outside.png;\
		   touch down 1 350 330;touch up 1 350 42;wait idle;shot single.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let shot = |name| fs::read(overlay.join(name)).unwrap();
	let start = shot("start.png");
	assert!(shot("outside.png") == start, "the list took over a drag");
	let single = shot("single.png");
	assert!(single != start);
	assert!(shot("split.png") == single, "scrolling stopped at the edge");
}

#[test]
fn proposing_a_deal_replaces_the_replies_together() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("trade-replies");
	replace_save(&overlay, "xerxes_espionage.SAV");
	// A second tap in the same poll must hit neither Goodbye on the
	// old page nor Never mind on the table that has yet to appear.
	let script = taps(LOAD)
		+ "key shift+D;wait idle;"
		+ &taps(&[(437, 210), (437, 303)])
		+ "touch down 1 535 218;wait 80;frames start deal;touch up 1 535 218;\
		   touch down 1 527 345;touch up 1 527 345;wait idle;frames stop;shot table.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	// The portrait can animate independently on the left.
	let panel = |path: &Path| {
		let pixel = pixels(&overlay, path);
		(8..373)
			.flat_map(|y| (276..794).map(move |x| (x, y)))
			.map(|(x, y)| pixel(x, y))
			.collect::<Vec<_>>()
	};
	let pressed = panel(&overlay.join("deal-0000.png"));
	let table = panel(&overlay.join("table.png"));
	assert!(pressed != table);
	let mut arrived = false;
	for i in 1.. {
		let file = overlay.join(format!("deal-{i:04}.png"));
		if !file.exists() {
			break;
		}
		let shown = panel(&file);
		if shown == table {
			arrived = true;
		} else {
			assert!(!arrived && shown == pressed, "another reply in frame {i}");
		}
	}
	assert!(arrived);
}

fn ask_greece() -> String {
	taps(LOAD) + "key shift+D;wait idle;" + &taps(&[(437, 210), (437, 303), (535, 218), (403, 104)])
}

#[test]
fn choosing_gold_opens_the_amount_prompt_directly() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("trade-gold");
	replace_save(&overlay, "xerxes_espionage.SAV");
	let script = ask_greece() + &taps(&[(580, 237)]) + &recorded_transition("gold", 437, 236);
	play(&case, &overlay, NOTCHED, &script, &[]);
	check_recorded_transition(&overlay, "gold");
}

#[test]
fn edit_a_gold_request_and_remove_it_from_the_table() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("edit-gold");
	replace_save(&overlay, "xerxes_espionage.SAV");
	// Enter 12 on the keypad, reopen the amount, and replace it with 3.
	let script = ask_greece()
		+ &taps(&[
			(580, 237),
			(437, 236),
			(276, 185),
			(304, 155),
			(433, 158),
			(575, 309),
		])
		+ "shot twelve.png;"
		+ &taps(&[(443, 230), (305, 146)])
		+ "shot first.png;"
		+ &taps(&[(276, 185), (573, 152), (575, 309)])
		+ "shot three.png;"
		+ &taps(&[(443, 230), (305, 146)])
		+ "shot second.png;"
		+ &taps(&[(709, 137)])
		+ "shot offer.png;"
		+ &taps(&[(512, 150)])
		+ "shot cleared.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let amount = |name| {
		let pixel = pixels(&overlay, name);
		(177..198)
			.flat_map(|y| (212..247).map(move |x| (x, y)))
			.map(|(x, y)| pixel(x, y))
			.collect::<Vec<_>>()
	};
	assert_ne!(amount("twelve.png"), amount("three.png"));
	assert_eq!(amount("first.png"), amount("twelve.png"));
	assert_eq!(amount("second.png"), amount("three.png"));
	let has_amount = |name| {
		let pixel = pixels(&overlay, name);
		(141..158).any(|y| {
			(276..339).any(|x| {
				let [r, _, b] = pixel(x, y);
				b > r.saturating_add(50)
			})
		})
	};
	assert!(has_amount("offer.png"));
	assert!(!has_amount("cleared.png"));
}

#[test]
fn read_about_a_technology_in_the_trade_list_before_asking_for_it() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("trade-advance");
	replace_save(&overlay, "xerxes_espionage.SAV");
	let script = ask_greece()
		+ &taps(&[(241, 292)])
		+ "shot list.png;touch down 1 272 188;wait 650;touch up 1 272 188;wait idle;shot first.png;"
		+ &taps(&[(788, 27)])
		+ "shot back.png;"
		+ &taps(&[(268, 185)])
		+ "shot offer.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let first = pixels(&overlay, "first.png");
	let list = pixels(&overlay, "list.png");
	let back = pixels(&overlay, "back.png");
	let offer = pixels(&overlay, "offer.png");
	// Ignore the animated leader on the left.
	assert!((133..225).any(|y| (266..685).any(|x| list(x, y) != first(x, y))));
	assert!((133..225).all(|y| (266..685).all(|x| list(x, y) == back(x, y))));
	assert!((133..170).any(|y| (276..429).any(|x| list(x, y) != offer(x, y))));
}

#[test]
fn holding_an_advance_reads_about_it_without_changing_research() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("advance");
	let script = taps(LOAD)
		+ &taps(&[(182, 27), (89, 346)])
		+ "shot before.png;touch down 1 530 132;wait 650;touch up 1 530 132;wait idle;\
		   shot held.png;key ESCAPE;wait idle;shot back.png;"
		+ &taps(&[(472, 132)])
		+ "shot icon.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let shot = |name| fs::read(overlay.join(name)).unwrap();
	assert!(shot("before.png") == shot("back.png"));
	assert!(shot("held.png") != shot("before.png"));
	assert!(shot("held.png") == shot("icon.png"));
}

#[test]
fn reading_about_the_next_advance_preserves_the_unconfirmed_choice() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("research-prompt");
	replace_save(&overlay, "persia_before_first_city.SAV");
	let script = found_persepolis_with_worker_to_the_south()
		+ &taps(&[(713, 342)])
		+ "wait 2000;wait idle;"
		+ &taps(&[(487, 189), (350, 234)])
		+ "shot selected.png;touch down 1 476 191;wait 650;touch up 1 476 191;wait idle;shot wheel.png;"
		+ &taps(&[(783, 25)])
		+ "shot returned.png;"
		+ &taps(&[(308, 245)])
		+ "wait 1500;wait idle;";
	play(
		&case,
		&overlay,
		NOTCHED,
		&script,
		&["\nplayers[1].research = 4\n"],
	);
	let shot = |name| fs::read(overlay.join(name)).unwrap();
	assert!(shot("selected.png") == shot("returned.png"));
	assert!(shot("wheel.png") != shot("selected.png"));
}

#[test]
fn reading_about_the_selected_bomber_preserves_the_production_choice() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("production-prompt");
	replace_save(&overlay, "celts_space_race.SAV");
	let script = taps(LOAD)
		+ &taps(&[(723, 346)])
		+ "wait 2250;wait idle;"
		+ &taps(&[(481, 219)])
		+ "touch down 1 331 339;touch move 1 337 112;touch up 1 327 68;wait idle;"
		+ &taps(&[(315, 131)])
		+ "shot selected.png;touch down 1 444 219;wait 650;touch up 1 444 219;wait idle;shot bomber.png;"
		+ &taps(&[(784, 25)])
		+ "shot returned.png;"
		+ &taps(&[(290, 311)])
		+ "wait 1200;wait idle;";
	play(
		&case,
		&overlay,
		NOTCHED,
		&script,
		&[
			"\ncities[0].order.type = 2\n",
			"\ncities[0].order.id = 42\n",
		],
	);
	let shot = |name| fs::read(overlay.join(name)).unwrap();
	assert!(shot("selected.png") == shot("returned.png"));
	assert!(shot("bomber.png") != shot("selected.png"));
}

#[test]
fn tech_tree_opens_on_current_research_and_remembers_a_pan() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("research");
	// Read Mass Production from the initial chart. Pan up to Flight,
	// visit the queue, then open Mass Production from the queue itself.
	let script = taps(LOAD)
		+ &taps(&[(182, 27), (89, 346), (737, 77)])
		+ "shot initial.png;touch down 1 575 231;wait 650;touch up 1 575 231;wait idle;\
		   shot from-chart.png;key ESCAPE;wait idle;\
		   touch down 1 731 119;touch move 1 204 348;touch up 1 204 348;wait idle;shot pan.png;"
		+ &taps(&[(605, 74), (734, 74)])
		+ "shot restored.png;"
		+ &taps(&[(604, 78), (300, 136)])
		+ "shot from-queue.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let shot = |name| fs::read(overlay.join(name)).unwrap();
	assert!(shot("initial.png") != shot("from-chart.png"));
	assert!(shot("from-chart.png") == shot("from-queue.png"));
	assert!(shot("initial.png") != shot("pan.png"));
	assert!(shot("pan.png") == shot("restored.png"));
}

#[test]
fn changing_eras_updates_the_chart_and_heading_together() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("tech-tree");
	let script = taps(LOAD)
		+ &taps(&[(182, 27), (89, 346), (737, 77)])
		+ &recorded_transition("era", 147, 77);
	play(&case, &overlay, NOTCHED, &script, &[]);
	check_recorded_transition(&overlay, "era");
}

#[test]
fn palace_highlights_only_the_arrow_under_the_finger() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("palace");
	replace_save(&overlay, "iroquois_new_era.SAV");
	// With two possible sites, both arrows lead to the same site.
	let script = taps(LOAD)
		+ "key shift+RETURN;wait idle;"
		+ &"key RETURN;wait idle;".repeat(6)
		+ "shot palace.png;"
		+ &recorded_transition("previous", 717, 235)
		+ &recorded_transition("next", 771, 235)
		+ "touch down 1 620 158;touch move 1 310 213;wait idle;shot preview.png;\
		   touch up 1 310 213;wait idle;shot released.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	check_recorded_transition(&overlay, "previous");
	check_recorded_transition(&overlay, "next");
	let plain = pixels(&overlay, "palace.png");
	let previous = pixels(&overlay, "previous-0000.png");
	let next = pixels(&overlay, "next-0000.png");
	for (down, pressed, other) in [(previous, 717, 771), (next, 771, 717)] {
		assert_ne!(down(pressed, 235), plain(pressed, 235));
		assert_eq!(down(other, 235), plain(other, 235));
	}
	// Both the drag and the first arrow preview the other site.
	let shot = |name| fs::read(overlay.join(name)).unwrap();
	assert!(shot("preview.png") == shot("previous-0001.png"));
	assert!(shot("released.png") == shot("preview.png"));
}

#[test]
fn closing_replay_goes_straight_to_demographics() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("retirement");
	replace_save(&overlay, "hiewatha_close_to_score_win.SAV");
	let script = taps(LOAD)
		+ &taps(&[
			(86, 27),
			(572, 189),
			(437, 226),
			(437, 273),
			(437, 245),
			(788, 26),
		])
		+ &recorded_transition("replay", 788, 26);
	play(&case, &overlay, NOTCHED, &script, &[]);
	check_recorded_transition(&overlay, "replay");
}

#[test]
fn each_rank_stays_visible_as_the_marker_rises() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("rank-titles");
	replace_save(&overlay, "idle_workers_gog.SAV");
	let script = taps(LOAD)
		+ &taps(&[
			(86, 27),
			(572, 189),
			(437, 226),
			(437, 273),
			(437, 245),
			(788, 26),
			(788, 26),
			(788, 26),
		])
		+ "touch down 1 788 26;wait 80;touch up 1 788 26;\
		   wait 4000;frames start rank;wait 650;frames stop;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let empty = pixels(&overlay, "rank-0000.png");
	let mut seen = [false; 4];
	for i in 1.. {
		let file = overlay.join(format!("rank-{i:04}.png"));
		if !file.exists() {
			break;
		}
		let frame = pixels(&overlay, file);
		for (row, shown) in seen.iter_mut().enumerate() {
			let top = 100 + 35 * row;
			let visible = (top..top + 15).any(|y| (240..412).any(|x| frame(x, y) != empty(x, y)));
			assert!(!*shown || visible, "rank {row} disappeared in frame {i}");
			*shown = visible;
		}
	}
	assert!(seen.into_iter().all(|v| v));
}

#[test]
fn reloading_a_game_keeps_the_old_map_covered() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("reload");
	let script = taps(LOAD)
		+ &taps(&[(86, 27), (302, 189), (665, 344)])
		+ &transition("loaded", 437, 255, 8);
	play(&case, &overlay, NOTCHED, &script, &[]);
	check_transition(&overlay, "loaded");
}

#[test]
fn title_captions_fit_with_the_cutout_on_either_side() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let menu = |name: &str, layout: &str| {
		let overlay = case.scratch().join(name);
		fs::create_dir_all(overlay.join("Conquests")).unwrap();
		fs::write(
			overlay.join("Conquests/conquests.ini"),
			"[Conquests]\r\nWorldSeed=1205\r\n",
		)
		.unwrap();
		let script = String::from("shot title.png;")
			+ &taps(&[(528, 54)])
			+ "shot guide.png;key ESCAPE;wait idle;shot back.png;"
			+ &taps(&[(134, 56)])
			+ "shot world.png;";
		play(&case, &overlay, layout, &script, &[]);
		let shot = |name| fs::read(overlay.join(name)).unwrap();
		let title = shot("title.png");
		assert!(title != shot("guide.png"), "Controls did not open");
		assert!(title == shot("back.png"));
		assert!(title != shot("world.png"), "Play Last World did not open");
		overlay
	};
	let left = menu("left", DUO);
	let right = menu("right", "678x466,0,0,84,34");
	let a = pixels(&left, "title.png");
	let b = pixels(&right, "title.png");
	// The cutout extends seven points past the hinge. Both columns of
	// lettering should move by that amount without shrinking or clipping.
	for y in 120..420 {
		for x in (116..205).chain(503..598) {
			assert_eq!(a(x, y), b(x - 7, y), "title caption at ({x}, {y})");
		}
	}
}

#[test]
fn a_second_tap_cannot_replace_the_chosen_title_action() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("title-choice");
	// Both taps can arrive in one poll. The second must neither light
	// New Game nor replace Load Game before the file browser opens.
	let script = format!(
		"shot title.png;touch down 1 201 249;wait 80;frames start load;\
		 touch up 1 201 249;touch down 1 201 145;touch up 1 201 145;\
		 wait idle;frames stop;{}",
		taps(&LOAD[1..])
	);
	play(
		&case,
		&overlay,
		NOTCHED,
		&script,
		&["\ncities[24].name = \"Texcoco\"\n"],
	);
	let shot = |name| fs::read(overlay.join(name)).unwrap();
	assert!(shot("load-0001.png") == shot("title.png"));
	assert!(shot("load-0002.png") != shot("title.png"));
	assert!(!overlay.join("load-0003.png").exists());
}

#[test]
fn tapping_remaster_settings_finishes_before_the_next_touch() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	// Remaster Settings uses a native click. The following tap on the
	// old Close button must not run ahead of that click.
	let overlay = case.bench_overlay("settings-click");
	let script = taps(&[(673, 198)])
		+ "touch down 1 711 79;wait 80;touch up 1 711 79;\
		   touch down 1 87 27;touch up 1 87 27;wait idle;shot paired.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let single = case.bench_overlay("settings-alone");
	let script = taps(&[(673, 198), (711, 79)]) + "shot alone.png;";
	play(&case, &single, NOTCHED, &script, &[]);
	assert!(
		fs::read(overlay.join("paired.png")).unwrap()
			== fs::read(single.join("alone.png")).unwrap()
	);
}

#[test]
fn remaster_settings_scrolls_from_the_grab_point_and_stays_put_on_changes() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("settings-scroll");
	// Grab below the center of the handle, drag one row, then use the
	// bare track to reach Show save messages and return to the top.
	let script = taps(&[(370, 118), (184, 76), (447, 248)])
		+ "shot units.png;"
		+ &taps(&[(412, 78)])
		+ "shot start.png;"
		+ &taps(&[(448, 147)])
		+ "shot tap.png;touch down 1 448 147;touch up 1 448 163;wait idle;shot drag.png;"
		+ &taps(&[(448, 222)])
		+ "shot bottom.png;"
		+ &taps(&[(36, 247)])
		+ "shot toggled.png;"
		+ &taps(&[(36, 247)])
		+ "shot restored.png;"
		+ &taps(&[(448, 106)])
		+ "shot top.png;touch down 1 220 202;touch up 1 220 148;wait idle;shot row.png;"
		+ &taps(&[(25, 25)])
		+ "shot returned.png;";
	play(&case, &overlay, COMPACT, &script, &[]);
	let shot = |name| fs::read(overlay.join(name)).unwrap();
	let start = shot("start.png");
	assert!(shot("tap.png") == start);
	assert!(shot("top.png") == start);
	assert!(shot("drag.png") != start);
	assert!(shot("drag.png") == shot("row.png"));
	let bottom = shot("bottom.png");
	assert!(bottom != start);
	assert!(shot("toggled.png") != bottom);
	assert!(shot("restored.png") == bottom);
	assert!(shot("returned.png") == shot("units.png"));
}

#[test]
fn new_game_and_back_keep_the_phone_layout_between_screens() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("setup");
	// Sample the first millisecond after each release. Back closes the
	// window while the button is still highlighted.
	let script = "shot title.png;\
		touch down 1 201 145;touch up 1 201 145;wait 1;shot opening.png;\
		wait idle;touch down 1 146 356;wait idle;shot world.png;\
		touch up 1 146 356;wait 1;shot closing.png;\
		wait idle;shot returned.png;";
	play(&case, &overlay, NOTCHED, script, &[]);
	let shot = |name| fs::read(overlay.join(name)).unwrap();
	let title = shot("title.png");
	let world = shot("world.png");
	assert!(title != world, "New Game did not open world setup");
	assert!(shot("opening.png") == title, "title flashed on New Game");
	assert!(shot("closing.png") == world, "world setup flashed on Back");
	assert!(
		shot("returned.png") == title,
		"Back did not return to the title"
	);
}

#[test]
fn spaceship_stays_interactive_after_its_own_redraws() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("spaceship");
	replace_save(&overlay, "xerxes_espionage.SAV");
	// Open the space race standings, then Robotics from the parts list.
	// The spaceship refreshes its blueprint throughout both round trips.
	let script = taps(LOAD)
		+ &taps(&[(652, 28), (218, 243)])
		+ "shot ship.png;"
		+ &taps(&[(159, 354)])
		+ "shot race.png;"
		+ &taps(&[(437, 283)])
		+ "shot restored.png;"
		+ &taps(&[(587, 76)])
		+ "shot robotics.png;"
		+ &taps(&[(781, 27)])
		+ "shot parts.png;"
		+ &taps(&[(781, 27)])
		+ "shot map.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let ship = fs::read(overlay.join("ship.png")).unwrap();
	for other in ["race.png", "robotics.png", "map.png"] {
		assert!(fs::read(overlay.join(other)).unwrap() != ship, "{other}");
	}
	for back in ["restored.png", "parts.png"] {
		assert!(fs::read(overlay.join(back)).unwrap() == ship, "{back}");
	}
}

#[test]
fn city_label_stays_put_between_passing_units() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("city-label");
	replace_save(&overlay, "iroquois_democracy_war_weary.SAV");
	// Units cross below Pisae in succession. The left side of the
	// label stays visible as the second unit passes in front of it.
	let script = taps(LOAD) + "key RETURN;wait 1480;shot first.png;wait 1250;shot second.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let first = pixels(&overlay, "first.png");
	let second = pixels(&overlay, "second.png");
	// The fog dims Pisae's white lettering along with the map.
	assert!((170..179).any(|y| (395..440).any(|x| first(x, y).into_iter().all(|c| c > 110))));
	assert!((168..192).all(|y| (360..440).all(|x| first(x, y) == second(x, y))));
	let rider = |[r, g, b]: [u8; 3]| r > 200 && g > 200 && b < 60;
	assert!((181..192).any(|y| (440..486).any(|x| !rider(first(x, y)) && rider(second(x, y)))));
}

#[test]
fn civil_disorder_keeps_its_place_when_a_celebration_ends() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("rome");
	replace_save(&overlay, "iroquois_democracy_war_weary.SAV");
	let script =
		taps(LOAD) + "key RETURN;wait 16600;shot rome.png;wait 1000;shot both.png;wait idle;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let rome = pixels(&overlay, "rome.png");
	let both = pixels(&overlay, "both.png");
	// Animation shows through the background. Compare the white
	// letters of the first message as the second appears below it.
	let same_text = |y| (350..525).all(|x| (rome(x, y) == [255; 3]) == (both(x, y) == [255; 3]));
	assert!((126..138).any(|y| (350..525).any(|x| rome(x, y) == [255; 3])));
	assert!((126..138).all(same_text));
	assert!(!(273..285).all(same_text));
}

#[test]
fn a_reused_message_slot_shows_just_one_city_notice() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("disorder");
	replace_save(&overlay, "iroquois_democracy_war_weary.SAV");
	// As disorder spreads, Veii's message reuses Rome's slot while
	// the animator still has two references to it.
	let script = taps(LOAD) + "key RETURN;wait 20620;shot veii.png;wait idle;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let image = pixels(&overlay, "veii.png");
	assert!(notice_at(&image, 132));
	assert!(!notice_at(&image, 102));
}

#[test]
fn city_name_and_production_scroll_with_the_terrain() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("pan-label");
	replace_save(&overlay, "rome_borders_buildings.SAV");
	// At this height 50 map pixels span exactly 55 points. Both
	// samples of Veii use the same subpixel alignment.
	let script = taps(LOAD)
		+ &taps(&[(672, 272)])
		+ "touch down 1 640 186;touch move 1 640 106;wait 80;shot up.png;\
		   touch move 1 640 161;wait 80;shot down.png;touch up 1 640 161;wait idle;";
	play(&case, &overlay, "874x396,62,0,62,14", &script, &[]);
	let up = pixels(&overlay, "up.png");
	let down = pixels(&overlay, "down.png");
	for mut rows in [227..236, 239..248] {
		assert!(
			rows.clone()
				.any(|y| (400..480).any(|x| up(x, y).into_iter().all(|c| c > 160)))
		);
		assert!(rows.all(|y| (368..480).all(|x| up(x, y) == down(x, y + 55))));
	}
}

#[test]
fn road_worker_and_city_label_repeat_together() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("road-worker");
	replace_save(&overlay, "persia_before_first_city.SAV");
	// Found Persepolis and send the worker south. His shovel swings
	// across the label as he builds a road in the forest.
	let script = taps(LOAD)
		+ &taps(&[(218, 372)])
		+ "touch down 1 512 247;touch up 1 512 247;wait 3600;wait idle;"
		+ &taps(&[(788, 27), (219, 340), (437, 271), (437, 359), (718, 349)])
		+ "wait 1700;wait idle;"
		+ &taps(&[(510, 243)])
		+ "wait 2200;wait idle;"
		+ &taps(&[(276, 333)])
		+ "shot start.png;wait 450;shot swing.png;wait 900;shot repeat.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let start = pixels(&overlay, "start.png");
	let swing = pixels(&overlay, "swing.png");
	let repeat = pixels(&overlay, "repeat.png");
	// The same pose on the next cycle must restore every pixel,
	// including the letters uncovered by the previous frame.
	assert!((238..263).any(|y| (414..472).any(|x| start(x, y) != swing(x, y))));
	assert!((238..263).all(|y| (342..533).all(|x| swing(x, y) == repeat(x, y))));
}

#[test]
fn holding_the_minimap_keeps_city_labels_visible() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("city-names");
	let overview = taps(LOAD) + &taps(&[(86, 27), (240, 145), (455, 321)]);
	let script = overview
		+ "shot before.png;touch down 1 120 344;wait 800;shot held.png;\
		   touch up 1 120 344;wait idle;"
		+ &taps(&[(784, 29)])
		+ "shot after.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	// Atzcapotzalco's name and production stay put while holding and
	// after closing the World Map.
	let before = pixels(&overlay, "before.png");
	for name in ["held.png", "after.png"] {
		let image = pixels(&overlay, name);
		assert!(
			(296..317).all(|y| (467..621).all(|x| before(x, y) == image(x, y))),
			"{name}"
		);
	}
}

fn found_persepolis_with_worker_to_the_south() -> String {
	taps(LOAD)
		+ &taps(&[(663, 344), (357, 239)])
		+ "touch down 1 437 196;touch move 1 434 240;touch up 1 437 268;wait idle;"
		+ &taps(&[(437, 268), (221, 343), (510, 248)])
		+ "wait 3450;wait idle;shot city.png;"
		+ &taps(&[(785, 26)])
}

#[test]
fn holding_a_worker_over_the_name_and_double_tapping_an_empty_city() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("unit-over-city");
	replace_save(&overlay, "persia_before_first_city.SAV");
	// His body is over the name, his feet below it. Both should open his menu.
	let script = found_persepolis_with_worker_to_the_south()
		+ "shot map.png;touch down 1 437 248;wait 650;touch up 1 437 248;wait idle;shot body.png;"
		+ &taps(&[(685, 115)])
		+ "touch down 1 437 269;wait 650;touch up 1 437 269;wait idle;shot feet.png;"
		+ &taps(&[(686, 116)])
		// Persepolis has no garrison. The first tap must retain the city
		// throughout the double-tap interval even without a selected unit.
		+ &double_tap_after(437, 196, 315)
		+ "shot reopened.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let shot = |name| fs::read(overlay.join(name)).unwrap();
	assert!(shot("body.png") == shot("feet.png"));
	assert!(shot("body.png") != shot("map.png"));
	let city = pixels(&overlay, "city.png");
	let reopened = pixels(&overlay, "reopened.png");
	assert!((64..320).all(|y| (545..801).all(|x| city(x, y) == reopened(x, y))));
}

#[test]
fn a_single_tap_selects_a_garrison_or_the_tile_under_the_name_like_a_click() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let select = |name, input: &str| {
		let overlay = case.bench_overlay(name);
		let script = taps(LOAD) + input + "wait 670;wait idle;shot map.png;";
		play(&case, &overlay, NOTCHED, &script, &[]);
		fs::read(overlay.join("map.png")).unwrap()
	};
	// Texcoco has a Spearman. Its name is over a separate tile to the south.
	let city = select("click-garrison", "click 640 320;wait idle;");
	let below = select("click-below", "click 640 363;wait idle;");
	assert!(city != below);
	assert!(select("tap-garrison", &taps(&[(577, 131)])) == city);
	assert!(select("tap-name", &taps(&[(563, 176)])) == below);
}

#[test]
fn the_city_label_passes_taps_through_to_the_map_after_panning() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let select = |name, y| {
		let overlay = case.bench_overlay(name);
		replace_save(&overlay, "rome_borders_buildings.SAV");
		let script = taps(LOAD)
			+ &taps(&[(672, 272)])
			+ "touch down 1 640 186;touch up 1 640 106;wait idle;"
			+ &taps(&[(437, y)])
			+ "wait 670;wait idle;shot map.png;";
		play(&case, &overlay, NOTCHED, &script, &[]);
		fs::read(overlay.join("map.png")).unwrap()
	};
	// The production line of Veii lies over the northern part of this tile.
	assert!(select("label", 247) == select("ground", 269));
}

#[test]
fn completed_moves_do_not_interrupt_back_to_back_reports() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("barbarian-reports");
	replace_save(&overlay, "rome_city_wonders.SAV");
	let next = "key shift+RETURN;wait idle;";
	let mut script = taps(LOAD) + next + &"key RETURN;wait idle;".repeat(12) + next;
	// With the prompt dismissed immediately, the next raider reaches
	// its destination in the first animation update. A longer press
	// starts an ordinary movement sequence between these reports.
	for name in ["neapolis", "pisae"] {
		write!(
			script,
			"touch down 1 512 247;wait 1;shot {name}-pressed.png;\
			 touch up 1 512 247;wait 4;shot {name}-during.png;\
			 wait idle;shot {name}-done.png;"
		)
		.unwrap();
	}
	play(&case, &overlay, NOTCHED, &script, &[]);
	check_transition(&overlay, "neapolis");
	check_transition(&overlay, "pisae");
}

fn naval_actions(case: &Case, overlay: &Path, watch: &str) {
	replace_save(overlay, "xerxes_rich_rivals_spies_propaganda.SAV");
	let turn = "key shift+RETURN;wait idle;".to_owned() + &"key RETURN;wait idle;".repeat(8);
	let script = taps(LOAD) + &turn.repeat(2) + "key shift+RETURN;" + watch + "wait idle;";
	play(case, overlay, NOTCHED, &script, &[]);
}

#[test]
fn ambush_notice_leaves_the_firing_unit_intact() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("ambush");
	replace_save(&overlay, "rome_unit_actions.SAV");
	// Move Modern Armor south beside the settler. The Gepids raid
	// the settler and come under fire while the notice is still up.
	let script = taps(LOAD)
		+ "touch down 1 124 346;touch move 1 110 354;wait 100;touch up 1 110 354;wait idle;"
		+ &taps(&[(642, 150)])
		+ "touch down 1 437 201;touch up 1 437 272;wait idle;"
		+ &taps(&[(437, 353)])
		+ "wait 2000;wait idle;key shift+RETURN;wait 2500;shot raid.png;wait 2000;shot fire.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	for name in ["raid.png", "fire.png"] {
		let image = pixels(&overlay, name);
		// The message sits above the tank. The desktop message rectangle
		// used to cut through the bottom segment of its health bar.
		assert!(notice_at(&image, 97));
		for y in [144, 150, 155] {
			assert_eq!(image(480, y), [0, 255, 0], "{name} at {y}");
		}
	}
}

#[test]
fn each_bombing_notice_keeps_its_place_until_it_expires() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("notices");
	naval_actions(
		&case,
		&overlay,
		"wait 5950;shot first.png;wait 90;shot both.png;wait 800;shot second.png;",
	);
	// Both runs hit the same tile. The second notice fits above the
	// first because the ship below the target occupies the lower gap.
	let first = pixels(&overlay, "first.png");
	let both = pixels(&overlay, "both.png");
	let second = pixels(&overlay, "second.png");
	let notices = |image| [132, 102].map(|y| notice_at(image, y));
	assert_eq!(notices(&first), [true, false]);
	assert_eq!(notices(&both), [true, true]);
	assert_eq!(notices(&second), [false, true]);
	// The sea just above the second line's letters stays still. The
	// desktop shade preserves 11/16 of each channel without tinting it.
	for x in 360..510 {
		assert_eq!(
			both(x, 94),
			first(x, 94).map(|c| (c as u16 * 11 / 16) as u8)
		);
	}
}

#[test]
fn clearing_go_to_orders_keeps_the_camera_on_the_action() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("orders");
	// On the third turn several stacks finish their orders between
	// two naval actions. Neither of the stacks is moving.
	naval_actions(
		&case,
		&overlay,
		"wait 12000;shot coast.png;wait 65;shot orders.png;wait 280;shot ship.png;",
	);
	let coast = fs::read(overlay.join("coast.png")).unwrap();
	assert!(coast == fs::read(overlay.join("orders.png")).unwrap());
	assert!(coast != fs::read(overlay.join("ship.png")).unwrap());
}

#[test]
fn a_catapult_gets_the_normal_capture_refusal_before_a_marauder_takes_arbela() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("siege");
	replace_save(&overlay, "huns_fall_of_rome_battles.SAV");
	// A Catapult can bombard Arbela but cannot take it by moving onto it.
	let script = taps(LOAD)
		+ &taps(&[(664, 343), (235, 331)])
		+ "touch down 1 436 191;touch move 1 475 214;touch up 1 508 233;wait idle;shot preview.png;"
		+ &taps(&[(508, 232)])
		+ "shot blocked.png;"
		+ &taps(&[(265, 340), (509, 235), (435, 353), (295, 193), (508, 286)])
		+ "wait 2900;wait idle;"
		+ "touch down 1 435 189;touch move 1 467 215;touch up 1 503 230;wait idle;shot attack.png;"
		+ &taps(&[(504, 234)])
		+ "wait 4200;wait idle;"
		+ &taps(&[(513, 282)])
		+ "wait 2100;wait idle;";
	play(
		&case,
		&overlay,
		NOTCHED,
		&script,
		&[
			"\ncities[48].name = \"Arbela\"\n",
			"\ncities[48].owner = 0x1\n",
		],
	);
	let preview = pixels(&overlay, "preview.png");
	let blocked = pixels(&overlay, "blocked.png");
	let attack = pixels(&overlay, "attack.png");
	// Both units get the same order. Only confirming the Catapult's
	// move returns to the map with the game's refusal over the tile.
	assert!((333..370).all(|y| (317..510).all(|x| preview(x, y) == attack(x, y))));
	assert!(notice_at(&blocked, 137));
}

#[test]
fn committing_a_move_goes_straight_to_the_war_prompt() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("confirm-war");
	replace_save(&overlay, "rome_golden_ages.SAV");
	// Navigate to Rome and select the legionary. An input tick is
	// due as the game constructs the confirmation dialog.
	let script = taps(LOAD)
		+ "key z;wait idle;click 141 688;wait idle;key z;wait idle;click 704 471;wait idle;"
		+ &taps(&[(213, 345), (366, 156)])
		+ "touch down 1 437 345;wait 66;frames start war;touch up 1 437 345;\
		   wait idle;frames stop;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	check_recorded_transition(&overlay, "war");
}

#[test]
fn teleport_opens_orders_for_the_next_unit() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("teleport");
	replace_save(&overlay, "aztecs_telepads.SAV");
	let script = taps(LOAD)
		+ &taps(&[(590, 345), (162, 219), (505, 76), (437, 345), (437, 203)])
		+ &transition("teleport", 437, 255, 14)
		// The second destination has only one telepad. There is no
		// picker to cover the spent spearman before the scout is ready.
		+ &taps(&[(590, 345), (162, 219), (368, 27)])
		+ &transition("direct", 437, 345, 15);
	play(&case, &overlay, NOTCHED, &script, &[]);
	check_transition(&overlay, "teleport");
	check_transition(&overlay, "direct");
}

#[test]
fn watch_a_missile_descend_over_its_target() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("interception");
	replace_save(&overlay, "rome_nuclear_sdi.SAV");
	// Pick an ICBM from the stack and target Washington.
	let script = taps(LOAD)
		+ "touch down 1 437 201;wait 670;touch up 1 437 201;wait idle;"
		+ &taps(&[(300, 210), (272, 344), (580, 272), (437, 345), (319, 191)])
		+ "touch down 1 512 291;touch up 1 512 291;wait 1600;shot launch.png;\
		   wait 2300;shot descent.png;wait idle;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let launch = pixels(&overlay, "launch.png");
	let descent = pixels(&overlay, "descent.png");
	// The coastline west of the launch site stays fixed. The missile
	// enters the space above the target before it is intercepted.
	for y in 116..218 {
		for x in 108..270 {
			assert_eq!(launch(x, y), descent(x, y), "camera moved at {x},{y}");
		}
	}
	assert!((110..190).any(|y| (560..595).any(|x| launch(x, y) != descent(x, y))));
	// The missile's flight path doesn't change its launch tile or stack.
	for y in 319..370 {
		for x in 668..789 {
			assert_eq!(launch(x, y), descent(x, y), "unit changed at {x},{y}");
		}
	}
}

#[test]
fn air_strikes_keep_the_orders_at_the_launch_site() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("bombardment");
	replace_save(&overlay, "pacific_kamikaze.SAV");
	let script = taps(LOAD)
		+ "touch down 1 437 201;wait 670;touch up 1 437 201;wait idle;"
		+ &taps(&[(413, 165)])
		+ "shot base.png;"
		+ &taps(&[(271, 347), (579, 269)])
		+ "touch down 1 437 353;touch up 1 437 353;wait 562;shot strike.png;\
		   wait idle;shot next.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let base = pixels(&overlay, "base.png");
	let strike = pixels(&overlay, "strike.png");
	let next = pixels(&overlay, "next.png");
	assert!((180..255).any(|y| (510..612).any(|x| base(x, y) != strike(x, y))));
	// Flying over the coast cannot change the actions at Iwo Jima.
	// The artillery selected after impact has different orders.
	for y in 318..375 {
		for x in 203..585 {
			assert_eq!(base(x, y), strike(x, y), "orders changed at {x},{y}");
		}
	}
	assert!((318..375).any(|y| (203..585).any(|x| base(x, y) != next(x, y))));
}

fn check_progress_bar(overlay: &Path, name: &str) {
	let pressed = pixels(overlay, format!("{name}-pressed.png"));
	let loading = pixels(overlay, format!("{name}-during.png"));
	let mut changed = false;
	for y in 0..402 {
		for x in 0..874 {
			if (226..648).contains(&x) && (148..238).contains(&y) {
				changed |= pressed(x, y) != loading(x, y);
			} else {
				assert_eq!(pressed(x, y), loading(x, y), "background at {x},{y}");
			}
		}
	}
	assert!(changed, "did not reach the progress bar");
}

#[test]
fn quick_start_keeps_progress_when_initializing_players() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("quick-start");
	let script = "touch down 1 201 195;wait 80;touch up 1 201 195;\
	              wait 105;shot world.png;wait 40;shot players.png;\
	              frames start dawn;wait idle;frames stop;";
	play(&case, &overlay, NOTCHED, script, &[]);
	check_recorded_transition(&overlay, "dawn");
	let world = pixels(&overlay, "world.png");
	let players = pixels(&overlay, "players.png");
	// At the handoff the meter is halfway across. Only the caption
	// changes from a percentage to the name of the next task.
	assert_ne!(world(270, 175), world(600, 175));
	let mut changed = false;
	for y in 0..402 {
		for x in 0..874 {
			if world(x, y) != players(x, y) {
				assert!(
					(244..631).contains(&x) && (175..207).contains(&y),
					"at {x},{y}"
				);
				changed = true;
			}
		}
	}
	assert!(changed, "did not reach player setup");
}

#[test]
fn dawn_opens_over_the_map_and_returns_from_the_original_links() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("dawn");
	let script = taps(&[(201, 195)])
		+ "shot intro.png;"
		+ &taps(&[(85, 85), (437, 341)])
		+ "shot outside.png;"
		+ &taps(&[(361, 152)])
		+ "shot traits.png;"
		+ &taps(&[(784, 25), (370, 172)])
		+ "shot alphabet.png;"
		+ &taps(&[(784, 25)])
		+ "shot restored.png;"
		+ &taps(&[(711, 258), (218, 372), (512, 247)])
		+ "wait 3700;wait idle;";
	play(
		&case,
		&overlay,
		NOTCHED,
		&script,
		&["\ncities[0].name = \"Rome\"\n"],
	);
	let intro = pixels(&overlay, "intro.png");
	// The desktop parchment sits ten points down, above the starting tile.
	assert_eq!(intro(109, 10), [8, 74, 41]);
	assert_eq!(intro(764, 296), [8, 74, 41]);
	assert_ne!(intro(437, 341), [0; 3]);
	let shot = |name| fs::read(overlay.join(name)).unwrap();
	let original = shot("intro.png");
	assert!(original == shot("outside.png"));
	assert!(original == shot("restored.png"));
	let traits = shot("traits.png");
	let alphabet = shot("alphabet.png");
	assert!(traits != original && alphabet != original && traits != alphabet);
}

#[test]
fn dawn_keeps_the_last_page_when_returning_from_a_wrapped_link() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("dawn-compact");
	let script = taps(&[(105, 118)])
		+ "shot top.png;"
		+ &taps(&[(435, 166)])
		+ "shot last.png;"
		+ &taps(&[(65, 96)])
		+ "shot alphabet.png;"
		+ &taps(&[(454, 25)])
		+ "shot returned.png;"
		+ &taps(&[(435, 166)])
		+ "shot bottom.png;"
		+ &taps(&[(435, 65)])
		+ "shot back.png;";
	play(&case, &overlay, COMPACT, &script, &[]);
	let shot = |name| fs::read(overlay.join(name)).unwrap();
	let last = shot("last.png");
	assert!(last != shot("top.png"));
	assert!(last != shot("alphabet.png"));
	assert!(last == shot("returned.png"));
	assert!(last == shot("bottom.png"));
	assert!(shot("top.png") == shot("back.png"));
}

#[test]
fn scenario_loading_only_changes_the_progress_bar() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("scenario-load");
	let script = taps(&[(201, 301)]) + &transition("scenario", 705, 345, 32);
	play(&case, &overlay, NOTCHED, &script, &[]);
	check_progress_bar(&overlay, "scenario");
}

#[test]
fn multiplayer_load_returns_to_the_loaded_settings() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("hotseat-load");
	replace_save(&overlay, "hotseat_vikings_3400bc.SAV");
	let script = taps(&[
		(673, 249),
		(437, 226),
		(437, 319),
		(345, 75),
		(643, 121),
		(300, 232),
	]) + "touch down 1 665 344;wait 80;shot load-pressed.png;\
	      touch up 1 665 344;wait 18;shot load-during.png;\
	      wait 40;shot returning.png;wait idle;shot loaded.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	check_progress_bar(&overlay, "load");
	let returning = fs::read(overlay.join("returning.png")).unwrap();
	assert!(
		returning == fs::read(overlay.join("load-during.png")).unwrap()
			|| returning == fs::read(overlay.join("loaded.png")).unwrap(),
		"previous settings shown before the saved game settings"
	);
}

#[test]
fn choosing_a_civilization_updates_the_name_and_portrait_together() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("choose-civ");
	// The leader starts animating after the first frame. Compare before
	// that happens so a moving portrait cannot mask a stale one.
	let mut script = taps(&[(201, 145), (731, 357)]);
	for (name, x) in [("babylon", 487), ("germany", 695)] {
		write!(
			script,
			"touch down 1 {x} 117;wait 80;shot {name}-pressed.png;\
			 touch up 1 {x} 117;wait 1;shot {name}-during.png;\
			 wait 23;shot {name}-done.png;wait idle;"
		)
		.unwrap();
	}
	play(&case, &overlay, NOTCHED, &script, &[]);
	check_transition(&overlay, "babylon");
	check_transition(&overlay, "germany");
}

#[test]
fn player_setup_keeps_the_chosen_civilization_in_view_and_applies_aggression() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("setup-tabs");
	let script = taps(&[(201, 145), (731, 357), (781, 305), (783, 304), (513, 293)])
		+ "shot maya.png;"
		+ &taps(&[(606, 30), (351, 30)])
		+ "shot back.png;"
		+ &taps(&[(730, 26), (350, 142), (623, 299), (400, 300), (746, 350)]);
	play(
		&case,
		&overlay,
		NOTCHED,
		&script,
		&[
			"\nplayers[1].race = 31\n",
			"\ngame.difficulty = 2\n",
			"\ngame.aggression = 4\n",
		],
	);
	let maya = pixels(&overlay, "maya.png");
	let back = pixels(&overlay, "back.png");
	assert!((55..321).all(|y| (290..799).all(|x| maya(x, y) == back(x, y))));
}

#[test]
fn closing_player_setup_stops_sampling_the_leader_portrait() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("portrait");
	// The desktop draws the title logo over the leader's source rectangle
	// as soon as the player setup window closes.
	let script = format!(
		"{}touch down 1 360 356;wait idle;shot leader.png;\
		touch up 1 360 356;wait 1;shot closing.png;wait idle;shot world.png;",
		taps(&[(201, 145), (731, 357)])
	);
	play(&case, &overlay, NOTCHED, &script, &[]);
	let shot = |name| fs::read(overlay.join(name)).unwrap();
	let leader = shot("leader.png");
	assert!(
		shot("closing.png") == leader,
		"leader portrait changed on Back"
	);
	assert!(
		shot("world.png") != leader,
		"Back did not leave player setup"
	);
}

#[test]
fn end_turn_flashes_inside_the_scroll_and_accepts_a_tap() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("turn");
	replace_save(&overlay, "idle_workers_gog.SAV");
	// No touch between frames. Tapping the shell then completes the
	// Musketman at Akwesasne and offers a Temple.
	let script = format!(
		"{}shot first.png;wait 535;shot next.png;wait 535;shot back.png;{}",
		taps(LOAD),
		taps(&[(671, 345)]),
	);
	play(
		&case,
		&overlay,
		NOTCHED,
		&script,
		&[
			"\ncities[81].shields = 0\n",
			"\ncities[81].order.id = 3\ncities[81].order.type = 1\n",
		],
	);
	let first = pixels(&overlay, "first.png");
	let next = pixels(&overlay, "next.png");
	let back = pixels(&overlay, "back.png");
	let tint = |[r, _, b]: [u8; 3]| i16::from(b) - i16::from(r);
	let (a, b) = (tint(first(667, 345)), tint(next(667, 345)));
	assert!(a.min(b) < -80 && a.max(b) > 80, "expected orange and blue");
	assert_eq!(first(667, 345), back(667, 345));
	// The brass rods occupy the outer 20 points at each end. Only
	// the shell changes colour, never the frame or the caption.
	for y in 322..369 {
		for x in (625..645).chain(700..812) {
			assert_eq!(first(x, y), next(x, y), "flash reached ({x}, {y})");
		}
	}
}

#[test]
fn game_limits_keep_the_setup_screen_behind_each_prompt() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("limits");
	// Scroll to the last rules before opening and editing the turn limit.
	let script = taps(&[(201, 145), (731, 357), (605, 29), (780, 253), (780, 253)])
		+ "shot rules.png;"
		+ &taps(&[(675, 304)])
		+ "shot limits.png;"
		+ &taps(&[(414, 109)])
		+ "shot turns.png;"
		+ &taps(&[(437, 234)])
		+ "shot back.png;"
		+ &taps(&[(707, 28)])
		+ "shot returned.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let shot = |name| fs::read(overlay.join(name)).unwrap();
	assert!(
		shot("rules.png") == shot("returned.png"),
		"lost the scrolled rules"
	);
	let limits = pixels(&overlay, "limits.png");
	let turns = pixels(&overlay, "turns.png");
	let back = pixels(&overlay, "back.png");
	assert!((150..231).any(|y| (200..620).any(|x| limits(x, y) != turns(x, y))));
	for y in 35..252 {
		for x in 79..138 {
			assert_eq!(limits(x, y), turns(x, y), "portrait lost at {x},{y}");
			assert_eq!(limits(x, y), back(x, y), "portrait lost at {x},{y}");
		}
	}
}

#[test]
fn garrison_orders_keep_the_city_behind_the_confirmation() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("garrison");
	let garrison = taps(LOAD) + &double_tap(577, 131) + &taps(&[(270, 357), (274, 183)]);
	let tap = garrison.clone() + &taps(&[(436, 259)]) + "shot tap.png;";
	play(&case, &overlay, NOTCHED, &tap, &[]);
	// Slide from Activate to Upgrade. Lifting outside the menu first
	// should cancel the choice, even over another control.
	let script = garrison
		+ "shot actions.png;touch down 1 436 162;touch move 1 436 259;wait 80;shot held.png;\
		   touch up 1 686 114;wait idle;shot canceled.png;\
		   touch down 1 436 162;touch up 1 436 259;wait idle;shot upgrade.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let actions = pixels(&overlay, "actions.png");
	let held = pixels(&overlay, "held.png");
	assert_eq!(actions(579, 162), held(579, 162));
	assert_ne!(actions(579, 259), held(579, 259));
	let shot = |name| fs::read(overlay.join(name)).unwrap();
	assert!(shot("actions.png") == shot("canceled.png"));
	assert!(shot("tap.png") == shot("upgrade.png"));
	let upgrade = pixels(&overlay, "upgrade.png");
	assert!((150..231).any(|y| (200..620).any(|x| actions(x, y) != upgrade(x, y))));
	for y in 0..53 {
		for x in 62..812 {
			assert_eq!(actions(x, y), upgrade(x, y), "city lost at {x},{y}");
		}
	}
}

#[test]
fn swiping_a_long_actions_menu_scrolls_without_choosing_an_order() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("scroll-menu");
	let script = taps(LOAD_COMPACT)
		+ "touch down 1 380 70;wait 650;touch up 1 380 70;wait idle;shot menu.png;\
		   touch down 1 204 232;touch up 1 204 78;wait idle;shot scrolled.png;\
		   touch down 1 204 78;touch up 1 204 232;wait idle;shot back.png;";
	play(&case, &overlay, COMPACT, &script, &[]);
	let shot = |name| fs::read(overlay.join(name)).unwrap();
	assert!(shot("menu.png") != shot("scrolled.png"));
	assert!(shot("menu.png") == shot("back.png"));
}

#[test]
fn rule_checkboxes_restore_defaults_and_respect_locked_rules() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("rules");
	// Clear Domination at its box, restore the defaults, scroll to the
	// end, and tap both the locked flag rule and Scientific Leaders by
	// their labels. Only the latter should differ in the new game.
	let script = format!(
		"{}shot rules.png;{}shot off.png;{}shot last.png;{}",
		taps(&[(201, 145), (731, 357), (605, 29)]),
		taps(&[(304, 81)]),
		taps(&[(443, 297), (780, 253), (780, 253)]),
		taps(&[(379, 248), (616, 248), (748, 354)]),
	);
	play(
		&case,
		&overlay,
		NOTCHED,
		&script,
		&["\ngame.flags = 0x81df\n"],
	);
	let rules = pixels(&overlay, "rules.png");
	let off = pixels(&overlay, "off.png");
	let last = pixels(&overlay, "last.png");
	// The upper left corner of the square frame stays dark even when
	// empty. Its centre changes to match the unchecked Wonder Victory.
	assert!(rules(296, 73)[0] < 128 && off(296, 73)[0] < 128);
	assert_ne!(rules(304, 81), off(304, 81));
	assert_eq!(off(304, 81), rules(538, 193));
	assert_ne!(rules(304, 303), off(304, 303));
	assert_eq!(rules(304, 303), last(304, 303));
	assert!(last(304, 248)[0] > 220, "locked rule should have no box");
}

#[test]
fn budget_with_symmetric_asymmetric_and_no_insets() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	// Load the benchmark, visit the Domestic Advisor, and raise
	// science and luxuries by one step each before returning to the map.
	for (name, layout, load, budget) in [
		(
			"notch",
			NOTCHED,
			LOAD,
			[(182, 27), (704, 183), (704, 240), (786, 24)],
		),
		(
			"left",
			"800x360,28,0,0,16",
			&[(191, 224), (642, 306), (414, 236)],
			[(148, 27), (692, 173), (692, 219), (774, 24)],
		),
		(
			"right",
			"820x360,0,0,28,16",
			&[(182, 224), (624, 306), (396, 236)],
			[(120, 27), (684, 173), (684, 219), (766, 24)],
		),
		(
			"compact",
			COMPACT,
			LOAD_COMPACT,
			[(120, 27), (372, 159), (372, 203), (454, 24)],
		),
	] {
		play(
			&case,
			&case.bench_overlay(name),
			layout,
			&(taps(load) + &taps(&budget)),
			&[
				"\nplayers[1].luxury_rate = 2\nplayers[1].science_rate = 5\nplayers[1].tax_rate = 3\n",
			],
		);
	}
}

#[test]
fn holding_and_dragging_in_a_name_replaces_only_the_selection() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("selection");
	replace_save(&overlay, "persia_before_first_city.SAV");
	// Select the suffix of Persepolis from right to left and type "ia".
	let script = taps(LOAD)
		+ &taps(&[(218, 372), (606, 176)])
		+ "touch down 1 173 66;wait 650;touch move 1 145 66;wait 80;touch up 1 119 66;wait idle;"
		+ &taps(&[(617, 129), (148, 187), (723, 309), (512, 247)])
		+ "wait 3600;wait idle;";
	play(
		&case,
		&overlay,
		NOTCHED,
		&script,
		&[r#"cities[0].name = "Persia""#],
	);
}

#[test]
fn save_confirmations_appear_and_expire_on_the_single_player_map() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("save-messages");
	replace_save(&overlay, "persia_before_first_city.SAV");
	fs::write(
		case.scratch().join("eightyshields.ini"),
		"[General]\nSaveMessages=1\n",
	)
	.unwrap();
	// Save with the suggested name, then end the turn to trigger an autosave.
	let script = taps(LOAD)
		+ &taps(&[(86, 27), (525, 233), (665, 344)])
		+ "shot saved.png;wait 2000;shot expired.png;\
		   key shift+RETURN;wait idle;shot autosaved.png;wait 2000;shot gone.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);

	// The strip sits over unexplored terrain. Only “Game autosaved.”
	// has lettering past the end of “Game saved.”
	let lettering = |name: &str| {
		let image = pixels(&overlay, name);
		assert_eq!(image(80, 66), [0; 3], "unexplored terrain in {name}");
		[70..180, 190..230]
			.map(|span| (65..85).any(|y| span.clone().any(|x| image(x, y) == [255; 3])))
	};
	assert_eq!(lettering("saved.png"), [true, false]);
	assert_eq!(lettering("expired.png"), [false, false]);
	assert_eq!(lettering("autosaved.png"), [true, true]);
	assert_eq!(lettering("gone.png"), [false, false]);
}

#[test]
fn found_name_save_and_reload_from_a_fresh_process() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("persia");
	let saves = overlay.join("Conquests/Saves");
	replace_save(&overlay, "persia_before_first_city.SAV");

	// Clear a false start and type Tést. Clear should restore the
	// initial capital for both the city name and the save name.
	let name = taps(&[
		(148, 187),
		(766, 69),
		(401, 129),
		(255, 309),
		(761, 129),
		(255, 309),
		(221, 189),
		(401, 129),
		(723, 309),
	]);
	let settle = taps(&[(218, 372), (606, 176)]);
	let save = taps(&[(788, 27), (86, 27), (525, 233), (376, 344)]);
	let script = format!(
		"{}{settle}{name}touch down 1 512 247;touch up 1 512 247;wait 3600;wait idle;{save}{name}{}",
		taps(LOAD),
		taps(&[(665, 344)])
	);
	let city = [
		r#"cities[0].name = "T\xe9st""#,
		"\ncities[0].population.size = 1\n",
	];
	play(&case, &overlay, NOTCHED, &script, &city);
	assert!(saves.join("Tést.SAV").is_file());
	// Double-tap the capital under the worker and queue another worker.
	let queue = double_tap(240, 140)
		+ &taps(&[
			(420, 84),
			(240, 76),
			(345, 182),
			(400, 78),
			(449, 24),
			(452, 25),
		]);
	play(
		&case,
		&overlay,
		COMPACT,
		&(taps(LOAD_COMPACT) + &queue),
		&[
			city[0],
			"\ncities[0].order.id = 6\ncities[0].order.type = 2\n",
			"\ncities[0].queue_count = 1\ncities[0].queue[0].id = 1\ncities[0].queue[0].type = 2\n",
		],
	);
	// Tap the prompt over live terrain, preview a northern tile, then
	// change course and confirm southeast by tapping the words. If
	// the prompt selects a southern tile, the bar moves to the top
	// and that northern tap sends the worker the wrong way.
	let orders = taps(&[
		(219, 340),
		(437, 359),
		(437, 36),
		(510, 232),
		(437, 359),
		(718, 349),
	]);
	let research = taps(&[(510, 243)]);
	play(
		&case,
		&overlay,
		NOTCHED,
		&format!(
			"{}{orders}wait 1700;wait idle;{research}wait 2200;wait idle;",
			taps(LOAD)
		),
		&[
			city[0],
			city[1],
			"\nunits[1].x = 85\nunits[1].y = 63\nunits[1].previous_x = 84\nunits[1].previous_y = 62\n",
			"\ngame.turn = 1\n",
			"\ncities[0].food = 2\n",
			"\ncities[0].shields = 1\n",
			"\nplayers[1].research = 5\n",
		],
	);
}

#[test]
fn civilopedia_turns_between_complete_pages() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("tribes");
	replace_save(&overlay, "persia_before_first_city.SAV");
	// Visit Japan first so that on the return trip its text is already
	// available while the portrait is being loaded again.
	let script = format!(
		"{}{}touch down 1 773 344;wait 50;shot pressed.png;\
		touch up 1 773 344;wait 1;shot first.png;wait 15;shot turning.png;\
		wait idle;shot complete.png;",
		taps(LOAD),
		taps(&[
			(134, 27),
			(135, 80),
			(732, 222),
			(211, 210),
			(415, 81),
			(703, 342),
		])
	);
	play(&case, &overlay, NOTCHED, &script, &[]);
	let shot = |name| fs::read(overlay.join(name)).unwrap();
	let iroquois = shot("pressed.png");
	let japan = shot("complete.png");
	let portrait = |name| pixels(&overlay, name)(739, 120);
	assert_ne!(portrait("pressed.png"), portrait("complete.png"));
	for name in ["first.png", "turning.png"] {
		let frame = shot(name);
		assert!(
			frame == iroquois || frame == japan,
			"partial page in {name}"
		);
	}
}

#[test]
fn checking_a_unit_in_the_civilopedia_keeps_the_queue_and_position() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("production");
	// Open Texcoco, switch to queueing, scroll, and hold Guerilla.
	// Only the subsequent tap should add it after the Marketplace.
	let orders = double_tap(577, 131) + &taps(&[(674, 118), (437, 75), (775, 345)]);
	let hold = "touch down 1 245 174;wait 650;touch up 1 245 174;wait idle;";
	let back = taps(&[(786, 25)]);
	let queue = taps(&[(245, 174), (677, 75), (782, 28), (786, 25)]);
	let script = format!(
		"{}{orders}shot orders.png;{hold}shot help.png;{back}shot back.png;{queue}",
		taps(LOAD)
	);
	play(
		&case,
		&overlay,
		NOTCHED,
		&script,
		&[
			"\ncities[24].order.id = 4\ncities[24].order.type = 1\n",
			"\ncities[24].queue_count = 1\ncities[24].queue[0].id = 75\ncities[24].queue[0].type = 2\n",
		],
	);
	let image = |name: &str| fs::read(overlay.join(name)).unwrap();
	let before = image("orders.png");
	assert!(before != image("help.png"), "no article opened");
	assert!(
		before == image("back.png"),
		"production list changed after reading"
	);
}

#[test]
fn citizens_lesson_highlights_the_portraits() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("citizens-lesson");
	// Enable Tutorial Mode before entering Texcoco. The city lessons
	// run before the city takes focus for the first time.
	let script = taps(LOAD)
		+ &taps(&[(86, 27), (240, 277), (113, 236), (787, 26)])
		+ &double_tap(577, 131)
		+ &taps(&[(511, 294), (346, 306), (346, 306)])
		+ "shot lesson.png;"
		+ &taps(&[(510, 237)])
		+ "shot city.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let lesson = pixels(&overlay, "lesson.png");
	let city = pixels(&overlay, "city.png");
	// Only the portraits stay at full brightness, including the
	// entertainers on the right. The tabs underneath should be dim.
	for x in 82..516 {
		assert_eq!(lesson(x, 307), city(x, 307), "portrait strip at {x}");
	}
	assert_ne!(lesson(270, 357), city(270, 357));
}

#[test]
fn compact_citizens_lesson_keeps_the_food_link_visible_during_a_swipe() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("compact-lesson");
	replace_save(&overlay, "persia_before_first_city.SAV");
	// Enable lessons and found Persepolis. The citizen strip leaves
	// only the top part of this screen for the lesson and its links.
	let script = taps(LOAD_COMPACT)
		+ &taps(&[(24, 26), (89, 224)])
		+ "touch down 1 272 252;touch move 1 268 187;touch up 1 264 135;wait idle;"
		+ &taps(&[(30, 238), (454, 24), (144, 242), (288, 181)])
		+ "wait 3400;wait idle;"
		+ &taps(&[(288, 244), (133, 244), (133, 243), (319, 148)])
		+ "shot food.png;"
		+ &taps(&[(456, 25)])
		+ "touch down 1 320 112;touch move 1 320 77;touch up 1 315 54;wait idle;shot scrolled.png;"
		+ &taps(&[(321, 89)])
		+ "shot again.png;"
		+ &taps(&[(456, 25)])
		+ "shot returned.png;"
		+ &taps(&[(67, 147)])
		+ "shot city.png;";
	play(&case, &overlay, COMPACT, &script, &[]);
	let shot = |name| fs::read(overlay.join(name)).unwrap();
	assert!(shot("food.png") == shot("again.png"));
	assert!(shot("food.png") != shot("scrolled.png"));
	assert!(shot("scrolled.png") == shot("returned.png"));
	assert!(shot("city.png") != shot("returned.png"));
}

#[test]
fn drafting_changes_the_population_and_map_badge_but_keeps_both_city_titles() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("city-titles");
	// Drafting in Texcoco takes it from size 17 to 16. The name alone
	// belongs in the heading, at either magnification.
	let script = taps(&[(192, 281), (607, 382), (387, 270)])
		+ &double_tap(475, 164)
		+ "shot city.png;"
		+ ENLARGE_CITY
		+ "shot fields.png;"
		+ &taps(&[(650, 25), (635, 400)])
		+ "shot drafted.png;"
		+ ENLARGE_CITY
		+ "shot enlarged.png;";
	play(
		&case,
		&overlay,
		DUO,
		&script,
		&["\ncities[24].population.size = 16\n"],
	);
	let city = pixels(&overlay, "city.png");
	let drafted = pixels(&overlay, "drafted.png");
	let fields = pixels(&overlay, "fields.png");
	let enlarged = pixels(&overlay, "enlarged.png");
	assert!((4..26).all(|y| (140..402).all(|x| city(x, y) == drafted(x, y))));
	assert!((4..43).all(|y| (90..359).all(|x| fields(x, y) == enlarged(x, y))));
	assert!((33..51).any(|y| (310..405).any(|x| city(x, y) != drafted(x, y))));
	assert!((250..266).any(|y| (215..231).any(|x| city(x, y) != drafted(x, y))));
}

#[test]
fn the_city_label_tracks_food_and_shields_when_moving_a_citizen() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("city-label-yields");
	replace_save(&overlay, "persia_before_first_city.SAV");
	// Persepolis starts by working the lake to the west. The southern
	// forest trades one food for two shields, changing both estimates.
	let script = taps(LOAD)
		+ &taps(&[(218, 372), (512, 247)])
		+ "wait 3600;wait idle;shot lake.png;"
		+ &taps(&[(294, 221)])
		+ "shot forest.png;"
		+ &taps(&[(186, 165)])
		+ "shot back.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let lake = pixels(&overlay, "lake.png");
	let forest = pixels(&overlay, "forest.png");
	let back = pixels(&overlay, "back.png");
	for (x0, x1, y0, y1) in [(331, 350, 193, 201), (302, 328, 202, 210)] {
		assert!((y0..y1).any(|y| (x0..x1).any(|x| lake(x, y) != forest(x, y))));
		assert!((y0..y1).all(|y| (x0..x1).all(|x| lake(x, y) == back(x, y))));
	}
}

#[test]
fn tapping_the_coast_reassigns_the_same_worker_at_both_city_map_sizes() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	// Texcoco works the coast directly east of the city. Taking that
	// citizen off the tile creates a third entertainer.
	let city = taps(LOAD) + &double_tap(577, 131);
	for (name, zoom, tile) in [
		("coast", "", (405, 165)),
		("coast-large", ENLARGE_CITY, (592, 210)),
	] {
		play(
			&case,
			&case.bench_overlay(name),
			NOTCHED,
			&format!("{city}{zoom}{}", taps(&[tile])),
			&[
				"\ncities[24].citizen_objects[15].tile = 0\n",
				"\ncities[24].citizen_objects[15].worker_type = 1\n",
				"\ncities[24].yields[3] = 8\n",
				"\ncities[24].yields[9] = 3\n",
			],
		);
	}
}

#[test]
fn reassign_one_of_two_entertainers_in_a_crowded_city() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	// Texcoco has 17 citizens. Tap the portraits, ask an unhappy
	// laborer why, and make the first entertainer a tax collector.
	// The shortest screen groups portraits and has a single-column list.
	for (name, layout, load, (x, y), taps_in_city) in [
		(
			"faces",
			NOTCHED,
			LOAD,
			(577, 131),
			&[
				(105, 307),
				(288, 350),
				(437, 227),
				(741, 346),
				(591, 258),
				(748, 28),
				(788, 27),
			][..],
		),
		(
			"groups",
			COMPACT,
			LOAD_COMPACT,
			(380, 70),
			&[
				(167, 211),
				(419, 243),
				(419, 243),
				(242, 91),
				(240, 176),
				(419, 243),
				(242, 226),
				(426, 28),
				(456, 23),
			][..],
		),
	] {
		play(
			&case,
			&case.bench_overlay(name),
			layout,
			&(taps(load) + &double_tap(x, y) + &taps(taps_in_city)),
			&[
				"\ncities[24].citizen_objects[0].worker_type = 2\n",
				"\ncities[24].citizen_objects[11].worker_type = 1\n",
				"\ncities[24].yields[9] = 1\ncities[24].yields[10] = 0\ncities[24].yields[11] = 2\n",
			],
		);
	}
}

#[test]
fn go_to_drag_keeps_one_prompt_until_the_final_path() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("drag-prompt");
	replace_save(&overlay, "persia_before_first_city.SAV");
	// Cross the lower edge of the controls several times, then
	// change the destination again on the same tick as the release.
	let script = taps(LOAD)
		+ "touch down 1 437 201;touch move 1 507 306;wait 160;frames start drag;\
		   touch move 1 577 270;wait 150;touch move 1 437 272;wait 110;\
		   touch move 1 507 306;wait 120;touch up 1 577 131;wait idle;frames stop;shot done.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let controls = |name: &str| {
		let image = pixels(&overlay, name);
		(6..50)
			.flat_map(|y| (254..620).map(move |x| (x, y)))
			.map(|(x, y)| image(x, y))
			.collect::<Vec<_>>()
	};
	let dragging = controls("drag-0000.png");
	let done = controls("done.png");
	assert!(dragging != done);
	let mut released = false;
	for i in 1.. {
		let name = format!("drag-{i:04}.png");
		if !overlay.join(&name).exists() {
			break;
		}
		let frame = controls(&name);
		if frame == done {
			released = true;
		} else {
			assert!(!released && frame == dragging, "{name}");
		}
	}
	assert!(released);
}

#[test]
fn dragging_a_settler_and_its_destination_only_previews_the_move() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	// Lift over Confirm after turning northeast. The settler's placement
	// overlay repaints between motions. Grab the new destination and
	// redirect it southeast, then confirm only the second route.
	let script = taps(LOAD)
		+ "touch down 1 437 201;touch move 1 571 201;wait 80;touch move 1 501 166;wait 80;\
		   touch up 1 437 353;wait idle;touch down 1 501 166;touch move 1 290 201;wait 150;\
		   touch up 1 501 235;wait idle;";
	for (name, confirm, position) in [
		("preview", "", "\nunits[0].x = 84\nunits[0].y = 62\n"),
		(
			"move",
			"touch down 1 437 353;touch up 1 437 353;wait 2700;wait idle;",
			"\nunits[0].x = 85\nunits[0].y = 63\n",
		),
	] {
		let overlay = case.bench_overlay(name);
		replace_save(&overlay, "persia_before_first_city.SAV");
		play(
			&case,
			&overlay,
			NOTCHED,
			&format!("{script}{confirm}"),
			&[position, "\nunits[1].x = 84\nunits[1].y = 62\n"],
		);
	}
}

#[test]
fn holding_terrain_keeps_the_pending_order_and_allows_a_late_drag() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("hold-route");
	replace_save(&overlay, "persia_before_first_city.SAV");
	// Pause on the destination and elsewhere, then drag the original
	// destination southeast after another pause. Only Confirm should move.
	let script = taps(LOAD)
		+ &taps(&[(280, 342), (501, 166)])
		+ "touch down 1 501 166;wait 800;touch up 1 501 166;wait idle;\
		   touch down 1 352 210;wait 800;touch up 1 352 210;wait idle;\
		   touch down 1 501 166;wait 800;touch up 1 501 235;wait idle;";
	play(
		&case,
		&overlay,
		NOTCHED,
		&script,
		&["\nunits[0].x = 84\nunits[0].y = 62\n"],
	);
	let confirmed = script + &taps(&[(437, 353)]) + "wait 2700;wait idle;";
	play(
		&case,
		&overlay,
		NOTCHED,
		&confirmed,
		&["\nunits[0].x = 85\nunits[0].y = 63\n"],
	);
}

#[test]
fn tapping_the_go_to_destination_again_moves_the_unit() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let go_to = taps(&[(280, 342)]);
	let southeast = taps(&[(501, 235)]);
	let drag = "touch down 1 437 201;touch move 1 501 235;wait 100;touch up 1 501 235;wait idle;";
	for (name, gesture) in [
		("double", go_to.clone() + &double_tap(501, 235)),
		(
			"retarget",
			go_to.clone() + &taps(&[(501, 166), (501, 235)]) + "wait 650;" + &southeast,
		),
		("drag", go_to.clone() + drag + &southeast),
		("redirect", go_to + &taps(&[(501, 166)]) + drag + &southeast),
		// The settler's head is above the diamond at its feet.
		(
			"head",
			String::from("touch down 1 433 164;touch up 1 501 235;wait idle;") + &southeast,
		),
	] {
		let overlay = case.bench_overlay(name);
		replace_save(&overlay, "persia_before_first_city.SAV");
		play(
			&case,
			&overlay,
			NOTCHED,
			&(taps(LOAD) + &gesture + "wait 2700;wait idle;"),
			&[
				"\nunits[0].x = 85\nunits[0].y = 63\n",
				"\nunits[1].x = 84\nunits[1].y = 62\n",
			],
		);
	}
}

#[test]
fn dropping_a_settler_on_its_own_tile_leaves_build_city_available() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("return-unit");
	replace_save(&overlay, "persia_before_first_city.SAV");
	// First move within the tile, then drag away and back.
	let script = taps(LOAD)
		+ "touch down 1 437 201;touch up 1 451 201;wait idle;\
		   touch down 1 437 201;touch move 1 501 166;wait 125;touch up 1 437 201;wait idle;"
		+ &taps(&[(218, 372), (512, 247)]);
	play(
		&case,
		&overlay,
		NOTCHED,
		&script,
		&[r#"cities[0].name = "Persepolis""#],
	);
}

#[test]
fn a_second_finger_turns_a_unit_drag_into_a_pinch() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let pinch = |name, first: &str| {
		let overlay = case.bench_overlay(name);
		replace_save(&overlay, "persia_before_first_city.SAV");
		let script = taps(LOAD)
			+ first
			+ "wait 150;touch down 2 300 160;touch move 2 265 160;touch move 2 150 160;\
			   touch up 2 150 160;touch up 1 501 166;wait idle;shot zoom.png;";
		play(&case, &overlay, NOTCHED, &script, &[]);
		fs::read(overlay.join("zoom.png")).unwrap()
	};
	let terrain = pinch("terrain", "touch down 1 501 166;");
	let unit = pinch("unit", "touch down 1 437 201;touch move 1 501 166;");
	assert!(terrain == unit, "the route preview survived the pinch");
}

#[test]
fn map_drag_keeps_up_with_the_finger_and_stops_on_release() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("drag");
	replace_save(&overlay, "persia_before_first_city.SAV");
	// Found Persepolis and let the notices fade. Queue a swipe faster
	// than the map can draw, pause with the finger down, then lift.
	let mut script = format!(
		"{}{}touch down 1 512 247;touch up 1 512 247;wait 3600;wait idle;{}\
		wait 8000;touch down 1 270 177;wait 50;shot press.png;",
		taps(LOAD),
		taps(&[(218, 372)]),
		taps(&[(788, 27)])
	);
	for x in (282..=490).step_by(4) {
		write!(script, "touch move 1 {x} 177;").unwrap();
	}
	script.push_str(
		"wait 1;shot moving.png;wait 50;shot held.png;\
		touch up 1 490 177;wait idle;shot stopped.png;\
		touch down 1 490 177;touch up 1 270 177;wait idle;shot back.png;",
	);
	play(&case, &overlay, NOTCHED, &script, &[]);

	// The seven order icons stay put. Sample the land and the city
	// banner away from the animated worker and its selection ring.
	let frame = |name| {
		let pixel = pixels(&overlay, name);
		let orders = [214, 266, 319, 399, 480, 536, 592].map(|x| pixel(x, 341));
		let map = [240, 314, 366, 437, 520, 534, 690].map(|x| [pixel(x, 136), pixel(x, 242)]);
		(orders, map)
	};
	let (orders, start) = frame("press.png");
	let (moving_orders, moving) = frame("moving.png");
	let (held_orders, held) = frame("held.png");
	assert_eq!(moving_orders, orders);
	assert_eq!(held_orders, orders);
	assert_ne!(start, held, "the swipe did not move the map");
	assert!(moving == start || moving == held, "partial map during drag");
	assert_eq!(
		frame("stopped.png"),
		(orders, held),
		"map drifted after lift"
	);
	assert_eq!(
		frame("back.png"),
		(orders, start),
		"reverse drag missed the start"
	);
}

#[test]
fn escape_closes_only_the_front_phone_panel() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("escape");
	replace_save(&overlay, "persia_before_first_city.SAV");
	let script = taps(LOAD)
		+ "shot map.png;"
		+ &taps(&[(700, 27)])
		+ "shot empire.png;key ESCAPE;wait idle;shot returned.png;"
		+ &taps(&[(218, 372)])
		+ "shot town.png;"
		+ &taps(&[(544, 176)])
		+ "shot keyboard.png;key ESCAPE;wait idle;shot name.png;key ESCAPE;wait idle;shot canceled.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let map = pixels(&overlay, "map.png");
	let empire = pixels(&overlay, "empire.png");
	let returned = pixels(&overlay, "returned.png");
	let canceled = pixels(&overlay, "canceled.png");
	// The map animates, but the order buttons stay put.
	assert!((200..580).any(|x| empire(x, 355) != map(x, 355)));
	for y in 326..371 {
		for x in 200..580 {
			assert_eq!(map(x, y), returned(x, y));
			assert_eq!(map(x, y), canceled(x, y));
		}
	}
	let town = fs::read(overlay.join("town.png")).unwrap();
	assert!(town != fs::read(overlay.join("keyboard.png")).unwrap());
	assert!(town == fs::read(overlay.join("name.png")).unwrap());
}

#[test]
fn escape_returns_to_the_city_from_each_panel() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("city-panels");
	let mut script = taps(LOAD) + "shot map.png;" + &double_tap(577, 131) + "shot city.png;";
	let panels = [
		("production", taps(&[(674, 118)])),
		("tiles", ENLARGE_CITY.to_owned()),
		("citizens", taps(&[(105, 307)])),
		("garrison", taps(&[(270, 357)])),
	];
	for (name, action) in &panels {
		script += action;
		write!(
			script,
			"shot {name}.png;key ESCAPE;wait idle;shot {name}-closed.png;"
		)
		.unwrap();
	}
	// Opening the game's own production list leaves Escape with
	// city management, which closes the whole city.
	script += "click 960 555;wait idle;shot list.png;key ESCAPE;wait idle;shot back.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let city = pixels(&overlay, "city.png");
	for (name, _) in panels {
		let open = pixels(&overlay, format!("{name}.png"));
		let closed = pixels(&overlay, format!("{name}-closed.png"));
		// The city's title bar is independent of the animated terrain.
		assert!((70..800).any(|x| open(x, 25) != city(x, 25)), "{name}");
		for x in 70..800 {
			assert_eq!(city(x, 25), closed(x, 25), "{name} at {x}");
		}
	}
	let list = pixels(&overlay, "list.png");
	let production = pixels(&overlay, "production.png");
	let map = pixels(&overlay, "map.png");
	let back = pixels(&overlay, "back.png");
	// Returning centres the terrain on Texcoco. Compare the header
	// and the map's treasury instead of the land behind the buttons.
	for x in 560..770 {
		assert_eq!(list(x, 18), production(x, 18));
		assert_eq!(map(x, 18), back(x, 18));
	}
}

#[test]
fn dismissing_the_guide_does_not_repeat_the_last_game_key() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("guide-key");
	// Closing the advisor posts Escape. The same key on the guide
	// must leave the game menu open, including its selected action.
	let script = taps(LOAD)
		+ &taps(&[(182, 27), (786, 24), (86, 27)])
		+ "shot menu.png;"
		+ &taps(&[(572, 145)])
		+ "shot guide.png;key ESCAPE;wait idle;shot returned.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let menu = fs::read(overlay.join("menu.png")).unwrap();
	assert!(menu != fs::read(overlay.join("guide.png")).unwrap());
	assert!(menu == fs::read(overlay.join("returned.png")).unwrap());
}

#[test]
fn touch_controls_opens_from_and_returns_to_the_game_menu() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("guide");
	replace_save(&overlay, "persia_before_first_city.SAV");
	let script = format!(
		"{}{}shot menu.png;{}shot guide.png;{}shot empire.png;{}shot returned.png;\
		 touch down 1 124 94;touch move 1 280 94;wait 90;touch up 1 315 94;wait idle;shot slide.png;",
		taps(LOAD_COMPACT),
		taps(&[(24, 27)]),
		taps(&[(315, 94)]),
		taps(&[(416, 74)]),
		taps(&[(450, 28)]),
	);
	play(&case, &overlay, COMPACT, &script, &[]);
	let shot = |name| fs::read(overlay.join(name)).unwrap();
	let menu = shot("menu.png");
	let guide = shot("guide.png");
	assert!(guide != menu, "Touch controls did not open");
	assert!(shot("slide.png") == guide, "missed a slide across the menu");
	assert!(shot("empire.png") != guide, "Empire tab did not open");
	assert!(
		shot("returned.png") == menu,
		"guide did not return to the menu"
	);
}

#[test]
fn world_map_tracks_a_drag_and_closes_at_the_release_point() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("world-map");
	replace_save(&overlay, "pacific_kamikaze.SAV");
	let open = taps(&[(124, 347)]);
	let north = taps(&[(585, 63)]);
	let south = taps(&[(585, 358)]);
	// Compare against tapping the same places, both with the World Map
	// open and with only the terrain and the small minimap visible.
	let script = format!(
		"{}{open}{north}shot north.png;{open}shot north-open.png;\
		 {south}shot south.png;{open}shot south-open.png;\
		 touch down 1 540 289;wait 650;touch move 1 585 63;wait idle;shot held.png;\
		 touch move 1 585 358;wait idle;shot back.png;\
		 touch up 1 585 63;wait idle;shot released.png;\
		 {open}touch down 1 585 63;touch up 1 585 358;wait idle;shot fast.png;",
		taps(LOAD),
	);
	play(&case, &overlay, NOTCHED, &script, &[]);
	let shot = |name| fs::read(overlay.join(name)).unwrap();
	assert!(shot("north-open.png") != shot("south-open.png"));
	assert!(
		shot("held.png") == shot("north-open.png"),
		"drag did not follow the finger"
	);
	assert!(
		shot("back.png") == shot("south-open.png"),
		"drag stopped early"
	);
	assert!(
		shot("released.png") == shot("north.png"),
		"missed the final motion on release"
	);
	assert!(shot("fast.png") == shot("south.png"), "missed a fast swipe");
}

#[test]
fn minimap_drags_stay_with_the_map_that_was_touched() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("minimap");
	replace_save(&overlay, "pacific_kamikaze.SAV");
	// A second finger cancels the drag without dismissing the World Map.
	// The same water is at (243,91) there and (87,220) on the small map.
	let script = taps(LOAD_COMPACT)
		+ &taps(&[(55, 245)])
		+ "touch down 1 101 109;touch move 1 243 91;wait idle;shot held.png;\
		   touch down 2 153 89;touch up 2 153 89;touch up 1 161 204;wait idle;shot canceled.png;"
		+ &taps(&[(243, 91)])
		+ "shot tap.png;touch down 1 43 255;wait 650;touch move 1 87 259;wait idle;shot south.png;\
		   touch move 1 87 220;wait idle;shot north.png;\
		   touch up 1 132 240;wait idle;shot over-go-to.png;";
	play(&case, &overlay, COMPACT, &script, &[]);
	let shot = |name| fs::read(overlay.join(name)).unwrap();
	assert!(shot("held.png") == shot("canceled.png"));
	let north = shot("tap.png");
	assert!(north != shot("held.png"));
	assert!(north != shot("south.png"));
	assert!(north == shot("north.png"));
	assert!(north == shot("over-go-to.png"));
}

#[test]
fn map_corner_survives_travel_and_zoom() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("pacific");
	replace_save(&overlay, "pacific_kamikaze.SAV");

	// The first press on Load Game drags away. The next is held past
	// the context-menu threshold and must still work on release.
	let mut script = String::from(
		"wait idle;touch down 1 201 249;wait 1300;touch move 1 301 249;touch up 1 301 249;wait idle;touch down 1 201 249;wait 650;touch up 1 201 249;wait idle;",
	);
	script.push_str(&taps(&LOAD[1..]));

	// Return by minimap to the same unanimated stretch of the Pacific.
	// A stale tile from the opposite coast or a shift under the HUD
	// changes the image. No golden copy of game art is needed.
	let southeast = taps(&[(124, 347), (585, 358)]);
	let northeast = taps(&[(124, 347), (585, 63)]);
	let menu = taps(&[(86, 27), (240, 145)]);
	write!(
		script,
		"{southeast}shot coast.png;{northeast}shot north.png;{southeast}shot back.png;{menu}{}{menu}{}quit",
		transition("out", 455, 321, 16),
		transition("in", 455, 321, 16),
	)
	.unwrap();
	let mut cmd = case.command();
	cmd.current_dir(&overlay)
		.env("CIV3R_OVERLAY", &overlay)
		.env("CIV3R_PHONE", NOTCHED)
		.env("CIV3R_SCRIPT", script);
	case.run_ok("map corner", cmd);

	let image = |name: &str| fs::read(overlay.join(name)).unwrap();
	let coast = image("coast.png");
	// The phone compositor renders at two pixels per point.
	assert_eq!(&coast[16..20], &1748u32.to_be_bytes());
	assert_eq!(&coast[20..24], &804u32.to_be_bytes());
	assert!(
		coast != image("north.png"),
		"minimap did not move the camera"
	);
	assert!(
		coast == image("back.png"),
		"different terrain after travelling back"
	);
	assert!(coast != image("out-done.png"), "map did not zoom out");
	assert!(coast == image("in-done.png"), "edge moved during zoom");
	check_transition(&overlay, "out");
	check_transition(&overlay, "in");
}
#[test]
fn holding_the_terrain_picture_dismisses_info_like_a_tap() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("terrain-picture");
	replace_save(&overlay, "persia_before_first_city.SAV");
	let inspect = "touch down 1 368 170;wait 650;touch up 1 368 170;wait idle;";
	let script = taps(LOAD)
		+ inspect
		+ "shot tile.png;touch down 1 316 191;wait 650;touch up 1 316 191;wait idle;shot held.png;"
		+ inspect
		+ &taps(&[(316, 191)])
		+ "shot tapped.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let tile = pixels(&overlay, "tile.png");
	let held = pixels(&overlay, "held.png");
	let tapped = pixels(&overlay, "tapped.png");
	// The map controls return on both paths.
	assert!((321..365).any(|y| (200..615).any(|x| tile(x, y) != held(x, y))));
	assert!((321..365).all(|y| (200..615).all(|x| held(x, y) == tapped(x, y))));
}

#[test]
fn moving_a_stack_leaves_a_fortified_worker_in_place() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("stack-preview");
	replace_save(&overlay, "persia_before_first_city.SAV");
	let preview = taps(&[(592, 338), (422, 286), (364, 167)]);
	let script = taps(LOAD)
		+ &preview
		+ "shot both.png;"
		+ &taps(&[(597, 353), (663, 344), (357, 239), (486, 344)])
		+ &preview
		+ "shot alone.png;"
		+ &taps(&[(418, 357)]);
	play(
		&case,
		&overlay,
		NOTCHED,
		&script,
		&[
			"\nunits[0].x = 83\nunits[0].y = 61\n",
			"\nunits[1].x = 84\nunits[1].y = 62\n",
			"\nunits[1].orders = 1\n",
		],
	);
	let both = pixels(&overlay, "both.png");
	let alone = pixels(&overlay, "alone.png");
	assert!((336..350).all(|y| (337..490).all(|x| both(x, y) == alone(x, y))));
}

#[test]
fn keep_the_stack_order_after_targeting_unreachable_water() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("stack");
	replace_save(&overlay, "doomstacked_gog.SAV");
	// Wake both units in Mpondo. Try to confirm water both a step
	// away and farther out, then march the stack into the forest.
	let choose = "touch down 1 658 279;wait 650;touch up 1 658 279;wait idle;";
	let orders = taps(&[
		(316, 209),
		(591, 342),
		(437, 285),
		(380, 205),
		(380, 205),
		(428, 352),
		(666, 86),
		(666, 86),
		(428, 352),
		(454, 165),
		(454, 165),
	]);
	play(
		&case,
		&overlay,
		NOTCHED,
		&format!("{}{choose}{orders}wait 2700;wait idle;", taps(LOAD)),
		&[
			"\nunits[117].x = 32\nunits[117].y = 42\nunits[117].previous_x = 33\nunits[117].previous_y = 43\n",
			"\nunits[135].x = 32\nunits[135].y = 42\nunits[135].previous_x = 33\nunits[135].previous_y = 43\n",
		],
	);
}

#[test]
fn go_ashore_and_board_a_transport() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("transport");
	replace_save(&overlay, "rome_worker_jobs.SAV");
	// Land one of two Infantry, wait with the ship, then send the
	// Explorer to the coast and onto the ship from the next tile.
	let select = "touch down 1 219 153;wait 650;touch up 1 219 153;wait idle;";
	let land = taps(&[(264, 191), (213, 341), (155, 196), (432, 360)]);
	let wait = taps(&[(335, 342)]);
	let coast = taps(&[(217, 343), (302, 267), (424, 362)]);
	let board = taps(&[(218, 344), (224, 167), (424, 362)]);
	let settle = "wait 1700;wait idle;";
	play(
		&case,
		&overlay,
		NOTCHED,
		&format!(
			"{}{select}{land}{settle}{wait}{settle}{coast}{settle}{board}{settle}",
			taps(LOAD)
		),
		&[
			"\nunits[97].x = 44\nunits[97].y = 36\n",
			"\nunits[97].container = -1\n",
			"\nunits[98].container = 111\n",
			"\nunits[113].container = 111\n",
		],
	);
}

#[test]
fn the_save_picker_shows_the_latest_file_and_tracks_the_edited_name() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("latest-save");
	for n in 1..=16 {
		fs::create_dir(overlay.join(format!("Conquests/Saves/Bench/{n:02}"))).unwrap();
	}
	let script = taps(&[(201, 249)])
		+ "shot selected.png;"
		+ &taps(&[(332, 340), (401, 129), (725, 310)])
		+ "shot typed.png;"
		+ &taps(&[(269, 285)])
		+ "shot restored.png;";
	play(&case, &overlay, NOTCHED, &script, &[]);
	let selected = pixels(&overlay, "selected.png");
	let typed = pixels(&overlay, "typed.png");
	assert_ne!(selected(400, 285), typed(400, 285));
	assert!(
		fs::read(overlay.join("restored.png")).unwrap()
			== fs::read(overlay.join("selected.png")).unwrap()
	);
}

#[test]
fn double_tapping_a_folder_opens_only_that_folder() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("nested-folders");
	fs::create_dir_all(overlay.join("Conquests/Saves/Bench/Child/Grandchild")).unwrap();
	let script = taps(&[(110, 164)])
		+ "shot bench.png;"
		+ &taps(&[(112, 130)])
		+ "shot child.png;"
		+ &taps(&[(112, 79)])
		+ &double_tap(112, 130)
		+ "shot double.png;";
	play(&case, &overlay, COMPACT, &script, &[]);
	let shot = |name| fs::read(overlay.join(name)).unwrap();
	let child = shot("child.png");
	assert!(child != shot("bench.png"));
	assert!(child == shot("double.png"));
}

#[test]
fn double_taps_open_the_selected_save_scenario_and_foreign_leader() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	// Compare each shortcut with selecting the row or portrait and
	// pressing its button. The Maya aren't the initial contact.
	let scenarios = taps(&[(201, 301)]);
	let foreign = taps(&[(182, 27), (89, 222)]);
	for (name, buttons, shortcuts) in [
		(
			"scenario",
			scenarios.clone() + &taps(&[(260, 80), (705, 345)]),
			scenarios + &double_tap(260, 80),
		),
		(
			"diplomacy",
			taps(LOAD) + &foreign + &taps(&[(349, 137), (751, 72)]),
			taps(&[(201, 249)])
				+ &double_tap(300, 127)
				+ &taps(&[(437, 255)])
				+ &foreign
				+ &double_tap(349, 137),
		),
	] {
		let run = |suffix: &str, script: String| {
			let overlay = case.bench_overlay(&format!("{name}-{suffix}"));
			play(
				&case,
				&overlay,
				NOTCHED,
				&(script + "shot result.png;"),
				&[],
			);
			fs::read(overlay.join("result.png")).unwrap()
		};
		assert!(
			run("buttons", buttons) == run("double", shortcuts),
			"{name}"
		);
	}
}

#[test]
fn double_tapping_a_foreign_unit_follows_it_after_the_map_recenters() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	// The first tap moves the American destroyer away from the finger.
	// Compare its contact prompt with a mouse double-click on the same tile.
	let run = |name, input: &str| {
		let overlay = case.bench_overlay(name);
		replace_save(&overlay, "pacific_kamikaze.SAV");
		let script = taps(LOAD_COMPACT) + input + "shot contact.png;";
		play(&case, &overlay, COMPACT, &script, &[]);
		fs::read(overlay.join("contact.png")).unwrap()
	};
	let mouse = run("mouse", "click 639 437;wait 70;click 639 437;wait idle;");
	assert!(mouse == run("touch", &double_tap(380, 198)));
}

#[test]
fn double_tap_does_not_issue_an_order_through_the_new_menu() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("orders");
	// Automate appears directly beneath the finger that opened Orders.
	// The worker must still be waiting for our tap on Fortify.
	let script = taps(LOAD) + &double_tap(587, 344) + &taps(&[(600, 76)]) + "wait 2800;wait idle;";
	play(
		&case,
		&overlay,
		NOTCHED,
		&script,
		&["\nunits[397].orders = 1\n"],
	);
}

#[test]
fn queue_estimates_exclude_the_current_projects_shields() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("queue-estimates");
	// Texcoco has 78 shields and produces six per turn. Its Worker
	// takes one turn if built now, two if it follows the Marketplace.
	let script = taps(LOAD)
		+ &double_tap(577, 131)
		+ &taps(&[(674, 118)])
		+ "shot change.png;"
		+ &taps(&[(437, 75)])
		+ "shot add.png;"
		+ &taps(&[(508, 175), (670, 75), (224, 125)])
		+ "shot replace.png;"
		+ &taps(&[(207, 75)])
		+ "shot back.png;";
	play(
		&case,
		&overlay,
		NOTCHED,
		&script,
		&["\ncities[24].queue_count = 1\n"],
	);
	let worker_turns = |name| {
		let at = pixels(&overlay, name);
		(157..190)
			.flat_map(|y| (658..747).map(move |x| (x, y)))
			.map(|(x, y)| at(x, y))
			.collect::<Vec<_>>()
	};
	assert_ne!(worker_turns("change.png"), worker_turns("add.png"));
	assert_eq!(worker_turns("add.png"), worker_turns("replace.png"));
	assert_eq!(worker_turns("change.png"), worker_turns("back.png"));
}

#[test]
fn replace_one_project_in_a_full_queue_then_append_after_removing_another() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("full-queue");
	let script = taps(LOAD)
		+ &double_tap(577, 131)
		+ &taps(&[(674, 118), (437, 75)])
		+ &taps(&[(514, 228); 9])
		+ &taps(&[(222, 126), (508, 175), (730, 233), (436, 74), (138, 229)]);
	play(
		&case,
		&overlay,
		NOTCHED,
		&script,
		&[
			"\ncities[24].queue_count = 9\n",
			"\ncities[24].queue[0].id = 1\ncities[24].queue[0].type = 2\n",
			"\ncities[24].queue[1].id = 17\ncities[24].queue[1].type = 2\n",
			"\ncities[24].queue[8].id = 3\ncities[24].queue[8].type = 2\n",
		],
	);
}

#[test]
fn double_tapping_remove_does_not_delete_a_different_project() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("remove-worker");
	// Removing the Worker moves Cavalry up under the same button.
	let script = taps(LOAD)
		+ &double_tap(578, 126)
		+ &taps(&[(683, 104), (440, 78), (513, 172), (513, 232), (668, 74)])
		+ &double_tap(742, 125);
	play(
		&case,
		&overlay,
		NOTCHED,
		&script,
		&[
			"\ncities[24].queue_count = 1\n",
			"\ncities[24].queue[0].id = 17\ncities[24].queue[0].type = 2\n",
		],
	);
}

#[test]
fn double_tap_opens_the_city_then_queues_two_identical_units() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("cavalry");
	// Texcoco opens with the production button under the first pair.
	// The second pair is deliberate. Each tap orders another Cavalry.
	let script = taps(LOAD)
		+ &double_tap(578, 126)
		+ &taps(&[(683, 104), (440, 78)])
		+ &double_tap(513, 232);
	play(
		&case,
		&overlay,
		NOTCHED,
		&script,
		&[
			"\ncities[24].queue_count = 2\n",
			"\ncities[24].queue[0].id = 17\ncities[24].queue[0].type = 2\n",
			"\ncities[24].queue[1].id = 17\ncities[24].queue[1].type = 2\n",
		],
	);
}
