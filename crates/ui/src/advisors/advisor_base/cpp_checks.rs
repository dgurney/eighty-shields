//! Checks advisor screen calculations on committed saves against
//! `cpp_checks.txt`: demographics statistics, ranks, and best cities; domestic
//! and cultural advisor lists and sorts; city culture points; player incomes,
//! costs, known small-wonder flags, and culture comparisons; advisor advice
//! parameters under two RNG seeds; and the default foreign advisor FAXX record.
//! Requires `CIV3_DIR` and is skipped without it.

use std::fmt::Write as _;
use std::path::Path;

use civ3_engine::regions::WindowId;
use civ3_game::interface::Interface;
use civ3_game::save::load;
use civ3_game::testing::load::{Scratch, Session};

use crate::advisor_culture::CultureAdvisor;
use crate::advisor_demographics::Demographics;
use crate::advisor_domestic::DomesticAdvisor;
use crate::advisor_foreign::ForeignAdvisor;
use crate::advisors::advisor_culture::{culture_city_points, culture_compare_text};
use crate::advisors::advisor_domestic::{
	player_cities_luxury_upkeep, player_small_wonder_income, player_total_costs,
	player_tribute_income,
};
use crate::advisors::advisor_espionage::player_knows_building_with_flags;
use crate::advisors_form::AdvisorsForm;
use crate::main_screen::MainScreen;
use crate::state::{InterfaceState, UiCx};

const saves: [&str; 5] = [
	"benchmark_civ3complete.SAV",
	"rome_conquest.SAV",
	"iroquois_culture.SAV",
	"hotseat_vikings_3400bc.SAV",
	"celts_space_race.SAV",
];

fn fnv(values: &[i32]) -> u64 {
	let mut h = 0xcbf29ce484222325u64;
	for v in values {
		for b in v.to_le_bytes() {
			h ^= u64::from(b);
			h = h.wrapping_mul(0x100000001b3);
		}
	}
	h
}

fn params(cx: &UiCx<'_>, n: usize) -> String {
	let mut out = String::new();
	for k in 0..n {
		let text = cx.es.entered_text[k].view();
		write!(out, " [{}]", String::from_utf8_lossy(text)).unwrap();
	}
	out
}

fn clear_params(cx: &mut UiCx<'_>) {
	for k in 0..6 {
		cx.es.entered_text[k].data_mut()[0] = 0;
	}
}

fn in_game(cx: &UiCx<'_>, p: usize) -> bool {
	cx.gs.game.player_bits & civ3_base::x86::bit(cx.gs.players[p].id) != 0
}

fn set_mood(cx: &mut UiCx<'_>, mood: i32) {
	let form = cx.ui.advisors.id;
	cx.ui.windows.part_mut::<AdvisorsForm>(form).mood = mood;
}

fn mood(cx: &UiCx<'_>) -> i32 {
	cx.ui.windows.part::<AdvisorsForm>(cx.ui.advisors.id).mood
}

fn domestic_ids(cx: &UiCx<'_>, id: WindowId) -> Vec<i32> {
	let d = cx.ui.windows.part::<DomesticAdvisor>(id);
	(0..d.city_count as usize)
		.map(|k| i32::from(d.city_ids[k]))
		.collect()
}

fn culture_ids(cx: &UiCx<'_>, id: WindowId) -> Vec<i32> {
	let c = cx.ui.windows.part::<CultureAdvisor>(id);
	c.city_ids[..c.city_count as usize].to_vec()
}

fn dump(cx: &mut UiCx<'_>, save: &str, out: &mut String) {
	let me = cx
		.ui
		.windows
		.part::<MainScreen>(cx.ui.main_screen.id)
		.screen_player;
	writeln!(out, "save saves/{save} player {me}").unwrap();
	let demographics = cx.ui.demographics.id;
	Demographics::reckon(cx, demographics);
	let d = cx.ui.windows.part::<Demographics>(demographics);
	for k in 0..13 {
		writeln!(
			out,
			"statistic {k} {:08x} {}",
			d.values[k].stored(),
			d.ranks[k]
		)
		.unwrap();
	}
	Demographics::rank_cities(cx, demographics);
	let best = cx.ui.windows.part::<Demographics>(demographics).best_cities;
	writeln!(
		out,
		"best {} {} {} {} {}",
		best[0], best[1], best[2], best[3], best[4]
	)
	.unwrap();

	let domestic = cx.ui.domestic_advisor.id;
	cx.ui
		.windows
		.part_mut::<DomesticAdvisor>(domestic)
		.first_city = 0;
	DomesticAdvisor::list_cities(cx, domestic);
	let ids = domestic_ids(cx, domestic);
	writeln!(out, "domestic list {} {:016x}", ids.len(), fnv(&ids)).unwrap();
	for column in 0..15 {
		for dir in 0..2 {
			cx.ui
				.windows
				.part_mut::<DomesticAdvisor>(domestic)
				.first_city = 0;
			DomesticAdvisor::list_cities(cx, domestic);
			let advisor = cx.ui.windows.part_mut::<DomesticAdvisor>(domestic);
			advisor.column = column;
			advisor.ascending[column as usize] = dir;
			DomesticAdvisor::sort(cx, domestic);
			let ids = domestic_ids(cx, domestic);
			writeln!(out, "domestic sort {column} {dir} {:016x}", fnv(&ids)).unwrap();
		}
	}

	let culture = cx.ui.culture_advisor.id;
	let advisor = cx.ui.windows.part_mut::<CultureAdvisor>(culture);
	advisor.first_city = 0;
	advisor.selected_row = -1;
	CultureAdvisor::list_cities(cx, culture);
	let ids = culture_ids(cx, culture);
	let selected = cx.ui.windows.part::<CultureAdvisor>(culture).selected_row;
	writeln!(
		out,
		"culture list {} {selected} {:016x}",
		ids.len(),
		fnv(&ids)
	)
	.unwrap();
	let mut points = Vec::new();
	for &id in &ids {
		let city = cx.gs.city_list.object(id).unwrap();
		let (mut w, mut b, mut r) = (-5, -5, -5);
		culture_city_points(cx.gs, me, city, Some(&mut w), Some(&mut b), Some(&mut r));
		points.extend([id, w, b, r]);
	}
	writeln!(out, "culture points {:016x}", fnv(&points)).unwrap();
	for column in 0..7 {
		for dir in 0..2 {
			cx.ui.windows.part_mut::<CultureAdvisor>(culture).first_city = 0;
			CultureAdvisor::list_cities(cx, culture);
			let advisor = cx.ui.windows.part_mut::<CultureAdvisor>(culture);
			advisor.column = column;
			advisor.ascending[column as usize] = dir;
			CultureAdvisor::sort(cx, culture);
			let ids = culture_ids(cx, culture);
			writeln!(out, "culture sort {column} {dir} {:016x}", fnv(&ids)).unwrap();
		}
	}

	for p in 0..32 {
		if !in_game(cx, p) {
			continue;
		}
		let p = p as i32;
		let mut knows = 0u32;
		for bit in 0..16 {
			if player_knows_building_with_flags(cx.gs, p, 1 << bit) {
				knows |= 1 << bit;
			}
		}
		let incomes = (
			player_small_wonder_income(cx.gs, p),
			player_tribute_income(cx.gs, p),
			player_cities_luxury_upkeep(cx.gs, p),
			player_total_costs(cx.gs, p),
		);
		writeln!(
			out,
			"player {p} income {} {} {} {} knows {knows:04x}",
			incomes.0, incomes.1, incomes.2, incomes.3
		)
		.unwrap();
		set_mood(cx, 7);
		let (mine, theirs) = (
			cx.gs.players[me as usize].culture.total,
			cx.gs.players[p as usize].culture.total,
		);
		let text = culture_compare_text(cx, mine, theirs);
		writeln!(
			out,
			"player {p} compare [{}] {}",
			String::from_utf8_lossy(&text),
			mood(cx)
		)
		.unwrap();
	}

	for seed in [7u32, 1234] {
		cx.ui
			.windows
			.part_mut::<DomesticAdvisor>(domestic)
			.first_city = 0;
		DomesticAdvisor::list_cities(cx, domestic);
		DomesticAdvisor::sort(cx, domestic);
		cx.ui
			.windows
			.part_mut::<DomesticAdvisor>(domestic)
			.hovered_row = -1;
		clear_params(cx);
		cx.es.rand.srand(seed);
		set_mood(cx, 7);
		let city = DomesticAdvisor::city_advice(cx, domestic);
		writeln!(
			out,
			"domestic city_advice {seed} {} {}{}",
			u8::from(city),
			mood(cx),
			params(cx, 5)
		)
		.unwrap();
		clear_params(cx);
		cx.es.rand.srand(seed);
		set_mood(cx, 7);
		let happy = DomesticAdvisor::happiness_advice(cx, domestic);
		writeln!(
			out,
			"domestic happiness_advice {seed} {} {}{}",
			u8::from(happy),
			mood(cx),
			params(cx, 3)
		)
		.unwrap();
		clear_params(cx);
		cx.es.rand.srand(seed);
		set_mood(cx, 7);
		let opinion = CultureAdvisor::opinion_advice(cx, culture);
		writeln!(
			out,
			"culture opinion_advice {seed} {} {}{}",
			u8::from(opinion),
			mood(cx),
			params(cx, 3)
		)
		.unwrap();
		clear_params(cx);
		cx.es.rand.srand(seed);
		let wonder = CultureAdvisor::wonder_advice(cx, culture);
		writeln!(
			out,
			"culture wonder_advice {seed} {}{}",
			u8::from(wonder),
			params(cx, 1)
		)
		.unwrap();
		clear_params(cx);
		cx.es.rand.srand(seed);
		let improvement = CultureAdvisor::improvement_advice(cx, culture);
		writeln!(
			out,
			"culture improvement_advice {seed} {}{}",
			u8::from(improvement),
			params(cx, 1)
		)
		.unwrap();
	}

	let foreign = cx.ui.windows.make::<ForeignAdvisor>(cx.es).id;
	ForeignAdvisor::construct(cx, foreign);
	let rec = &cx.ui.windows.part::<ForeignAdvisor>(foreign).record;
	write!(out, "foreign record {}", rec.mode).unwrap();
	for c in rec.compared {
		write!(out, " {c}").unwrap();
	}
	for c in rec
		.compared_flags
		.iter()
		.chain(&rec.mode_0_boxes)
		.chain(&rec.mode_1_boxes)
	{
		write!(out, " {c}").unwrap();
	}
	for c in rec.people {
		write!(out, " {c}").unwrap();
	}
	writeln!(out, " fourcc {:08x} size {}", rec.io.fourcc, rec.io.size).unwrap();
	ForeignAdvisor::delete_instance(cx, foreign, 1);
}

#[test]
fn the_advisors_reckon_as_the_cpp() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let install = std::fs::canonicalize(install).unwrap();
	let scratch = Scratch::new("ui-advisors");
	let conquests = scratch.path().join("Conquests");
	let folder = conquests.join("Saves").join("RuleTest");
	std::fs::create_dir_all(&folder).unwrap();
	// The rules harness's preferences: no sound, no force feedback and
	// no AI patrol.
	std::fs::write(
		conquests.join("conquests.ini"),
		b"[Conquests]\r\nNoSound=1\r\nNoForceFeedback=1\r\nNoAIPatrol=1\r\n",
	)
	.unwrap();
	let _files = crate::testing::files(
		install,
		civ3_io::vfs::GAME_FOLDER,
		Some(scratch.path().to_path_buf()),
	);
	let repo = Path::new(env!("CARGO_MANIFEST_DIR")).join("../..");
	let mut out = String::new();
	// Each save in a session of its own: the headless interface takes in no
	// unit that a load forgets, as the next load's would.
	for save in saves {
		let mut s = Session::start();
		let mut ui = Box::new(InterfaceState::new(&mut s.es));
		std::fs::copy(repo.join("saves").join(save), folder.join("test.SAV")).unwrap();
		let r = s.load(b"Saves\\RuleTest\\test.SAV");
		assert_eq!(r, load::loaded, "{save} loads");
		let me = s.ui.screen_player();
		let main_screen = ui.main_screen.id;
		ui.windows.part_mut::<MainScreen>(main_screen).screen_player = me;
		let cx = &mut UiCx::new(&mut s.gs, &mut s.es, &mut ui);
		dump(cx, save, &mut out);
	}
	let expected = include_str!("cpp_checks.txt");
	for (k, (actual, expected)) in out.lines().zip(expected.lines()).enumerate() {
		assert_eq!(actual, expected, "line {}", k + 1);
	}
	assert_eq!(out.lines().count(), expected.lines().count());
}
