//! The scenario cases that drive the interface, which the game's rule tests
//! leave to these: the victory status's ranking and its scroll bar, the
//! native file dialog cancelled, and the Civilopedia's entry of grassland
//! with a shield.

use civ3_game::biq::terrain::TerrainInfo;
use civ3_game::testing::rules::RuleEdits;
use civ3_ui::civilopedia::{Entry, PediaOwnedItem, RecordAt};
use civ3_ui::controls::window::window_show;
use civ3_ui::dispatch;
use civ3_ui::engine::file_dialog::FileBox;
use civ3_ui::engine::form::Window;
use civ3_ui::scroll_bar::ScrollBar;
use civ3_ui::victory_status::HistographView;

use crate::harness::{Harness, Record, TestEntry, UiHarness, rule_test};

/// The victory status's ranking of eighteen civilizations, two more than
/// its rows: the mouse's wheel scrolls it only where its scroll bar shows
/// (the ranking page's), a row at a time within the bar's range, and a
/// drag of the bar sets its first row.
fn test_ranking_scroll(harness: &mut Harness) {
	harness.load_save("saves/middle_ages_histograph.SAV");
	let screen = harness.ui.histograph_view.id;
	let listed = (harness.gs.history.players & !1u32).count_ones() as i32;
	harness.require(
		listed == 18,
		"The saved game has eighteen ranked civilizations",
	);
	// The original show sets this on retirement before it lays out all
	// ranked civilizations (0x00545eb0 and 0x005426c0).
	harness
		.ui
		.windows
		.part_mut::<HistographView>(screen)
		.game_over = 1;
	HistographView::init(&mut harness.ui_cx(), screen, false);
	let (first, last) = (harness.gs.history.first, harness.gs.history.last);
	harness.require(
		first.is_some() && last.is_some(),
		"The saved game has a history range",
	);
	let range_from = harness.gs.history.turns[first.unwrap()].turn;
	let range_to = harness.gs.history.turns[last.unwrap()].turn;
	let s = harness.ui.windows.part_mut::<HistographView>(screen);
	s.range_from = range_from;
	s.range_to = range_to;
	window_show(&mut harness.ui_cx(), screen, 0);
	let bar = harness
		.ui
		.windows
		.part::<HistographView>(screen)
		.scroll_bar
		.id;
	{
		let b = harness.ui.windows.part::<ScrollBar>(bar);
		let fits = b.minimum == 0 && b.maximum == listed - HistographView::RANKING_ROWS;
		harness.require(
			fits,
			"The scroll range fits the rows beyond the first screen",
		);
	}
	let wheel = |h: &mut Harness, ticks: i32| {
		HistographView::wheel(&mut h.ui_cx(), screen, ticks, 700, 250);
	};
	let record = |h: &Harness| {
		let b = h.ui.windows.part::<ScrollBar>(bar);
		Record::new()
			.add("rows", listed)
			.add("top", h.ui.windows.part::<HistographView>(screen).scroll)
			.add("thumb", b.position)
			.add("maximum", b.maximum)
	};
	harness.require(
		Window::shown_in(&harness.ui.windows, bar) == 0,
		"The default status page hides the scrollbar",
	);
	wheel(harness, -120);
	harness.check_in(
		"victory_status_wheel",
		"0x005432d0",
		"hidden_bar_ignores_wheel",
		record(harness),
	);

	// On the ranking page the original draw opens the bar (0x00545950).
	HistographView::on_key(&mut harness.ui_cx(), screen, i32::from(b's'), 0x53);
	dispatch::on_redraw(&mut harness.ui_cx(), screen);
	harness.require(
		Window::shown_in(&harness.ui.windows, bar) != 0,
		"The ranking scrollbar is shown",
	);
	// The original mouse drag moves the thumb before notifying the screen.
	ScrollBar::set_position(&mut harness.ui_cx(), bar, 1);
	HistographView::scroll_dragged(&mut harness.ui_cx(), screen, 1);
	harness.check("drag_sets_first_visible_row", record(harness));
	wheel(harness, -120);
	harness.check_in(
		"victory_status_wheel",
		"0x005432d0",
		"wheel_down_one_row",
		record(harness),
	);
	wheel(harness, -120);
	harness.check_in(
		"victory_status_wheel",
		"0x005432d0",
		"wheel_stops_at_bottom",
		record(harness),
	);
	wheel(harness, 120);
	harness.check_in(
		"victory_status_wheel",
		"0x005432d0",
		"wheel_up_one_row",
		record(harness),
	);
	wheel(harness, 0);
	harness.check_in(
		"victory_status_wheel",
		"0x005432d0",
		"zero_delta_keeps_position",
		record(harness),
	);
	wheel(harness, 120);
	wheel(harness, 120);
	harness.check_in(
		"victory_status_wheel",
		"0x005432d0",
		"wheel_stops_at_top",
		record(harness),
	);
	dispatch::hide(&mut harness.ui_cx(), screen);
}

/// The native file dialog of a save and of a load, cancelled: the caller's
/// starting name, extension and filter stay as it set them.
fn test_file_dialog_cancel(harness: &mut Harness) {
	harness.load_save("saves/xerxes_espionage.SAV");
	let path: &[u8] = b"saves\\Rule Dialog.SAV";
	// The original save and load callers construct a local before
	// setting the name, extension and filter (0x005923a9, 0x00592dba).
	// Both callers leave their output unchanged on cancellation.
	let check = |h: &mut Harness,
	             function: &str,
	             address: &str,
	             choose: fn(&mut FileBox) -> Option<Vec<u8>>| {
		let mut dialog = FileBox::new();
		let prepared = dialog.set_title(Some(path)) == 0
			&& dialog.set_extension(Some(b"SAV")) == 0
			&& dialog.add_filter(Some(b"*.SAV"), Some(b"Save Files")) == 0;
		h.require(
			prepared,
			"The game prepares the SAV file filter and starting name",
		);
		let result = choose(&mut dialog);
		let record = Record::new()
			.add("cancelled", result.is_none())
			.add("same_title", dialog.title.view() == path)
			.add("same_extension", dialog.extension.view() == b"SAV")
			.add("same_filter", dialog.filter.view() == b"Save Files");
		dialog.destruct();
		h.check_in(function, address, "cancelled", record);
	};
	check(harness, "file_dialog_save", "0x0062e250", |dialog| {
		dialog.save(false)
	});
	check(harness, "file_dialog_open", "0x0062e360", |dialog| {
		dialog.open(false)
	});
}

/// The Civilopedia's entry of grassland with a shield, which copies the
/// scenario's grassland, its defence bonus clamped.
fn test_civilopedia_terrain_defence(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	let rules = RuleEdits::new(harness);
	for (name, defence) in [
		("below_minus_one_hundred", -101),
		("negative_defence", -25),
		("ordinary_defence", 10),
		("above_one_thousand", 1001),
	] {
		// TERR's reader (0x005e9300) accepts the signed defence
		// bonus. The original shield-grassland Civilopedia entry
		// clamps it to -100..1000 at 0x004d2b31.
		rules.set(
			harness,
			|gs| {
				&mut gs.scenario.terrains.as_mut().unwrap()[TerrainInfo::GRASSLAND as usize]
					.defence_bonus
			},
			defence,
		);
		let index = harness.gs.scenario.terrain_count + 1;
		let mut entry = PediaOwnedItem::terrain(&mut harness.ui_cx(), index, true);
		let Entry::PediaTerrain(made) = &mut entry else {
			unreachable!("a terrain's entry")
		};
		let shown = match &made.record_at {
			RecordAt::Terrain(own) => Some((own.defence_bonus, own.shields, own.movement_cost)),
			_ => None,
		};
		harness.require(
			shown.is_some() && made.entry.key.view() == b"TERR_Grassland_with_Shield",
			"The original constructed the shield-grassland description",
		);
		let (defence_bonus, shields, movement_cost) = shown.unwrap();
		harness.check(
			name,
			Record::new()
				.add("defence", defence_bonus)
				.add("shields", shields)
				.add("movement", movement_cost),
		);
	}
	rules.restore(harness);
}

pub const TESTS: &[TestEntry] = &[
	rule_test!(
		"scenario",
		"victory_status_scroll_dragged",
		"0x005432b0",
		test_ranking_scroll
	),
	rule_test!(
		"scenario",
		"file_dialog_save",
		"0x0062e250",
		test_file_dialog_cancel
	),
	rule_test!(
		"scenario",
		"civilopedia_terrain_construct",
		"0x004d2800",
		test_civilopedia_terrain_defence
	),
];
