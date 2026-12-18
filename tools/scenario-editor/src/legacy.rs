//! Original and Play the World scenarios use different record layouts.
//! Upgrade a copy only, before handing it to the ordinary BIQ editor.
use crate::{
	biq::{Biq, number, put},
	catalog::after,
	layout::{self, Grid},
	transfer,
	world::with_scenario,
};
use anyhow::{Result, ensure};
use civ3_game::{biq::game_rules::ScenarioGameInfo, map::Tile, scenario::Scenario};
use std::{fs, path::Path, rc::Rc};

pub fn convert(root: &Path, source: &Biq, path: &Path) -> Result<Biq> {
	let mut data = with_scenario(root, source, path, |cx, defaults, dir| {
		let rules = if transfer::inherited(source) {
			0
		} else {
			0x1ffff
		};
		// Inherited Conquests rules can have more resources than the old
		// map allocated counters for. Rebuild WMAP from its authored record.
		let map = if source.has(b"WMAP") { 0xef } else { 0 };
		let mask = [rules, map, if source.has(b"LEAD") { 3 } else { 1 }, 0, 0];
		let scenario = &mut *cx.gs.scenario;
		// The engine seeds missing fields with values from conquests.biq
		// and enables scientific leaders. An editor conversion uses the
		// defaults for a new scenario, keeping the old options below.
		let count = source
			.rows(b"GAME")
			.first()
			.map(|g| number(g, 8))
			.filter(|&n| n > 0)
			.unwrap_or(scenario.civilization_count - 1);
		let visible = scenario.game_setup.map_visible;
		scenario.game_setup = ScenarioGameInfo::new();
		scenario.game_setup.set_playable_civ_count(count as u32);
		scenario.game_setup.playable_civs = Some((1..=count).collect());
		if source.has(b"GAME") {
			scenario.game_setup.map_visible = visible;
		}
		scenario.rules.upgrade_cost = 2;
		ensure!(
			Scenario::write_file(cx.gs, b"converted.biq", mask),
			"Could not upgrade the scenario."
		);
		// Civ3ConquestsEdit accepts BICX. The game writer uses BICQ,
		// which the game reads but the original editor rejects.
		let mut bytes = fs::read(dir.join("converted.biq"))?;
		bytes[..4].copy_from_slice(b"BICX");
		let mut converted = Biq::read(&bytes)?;
		if let Some(old) = source.rows(b"GAME").first() {
			let game = converted.edit(b"GAME", 0);
			game[..8].copy_from_slice(&old[..8]);
			let end = old.len().min(after(old, 8, 4) + 5304);
			let at = after(game, 8, 4);
			if number(old, 8) > 0 {
				game[12..at].copy_from_slice(&old[12..at]);
			}
			let tail = &old[after(old, 8, 4)..end];
			game[at..at + tail.len()].copy_from_slice(tail);
		}
		if map != 0 {
			converted.copy_section(source, b"WMAP");
			layout::count_resources(&mut converted, cx.gs.scenario.resource_count as usize)?;
		}
		// Pre-PTW jobs are localized by the loader. Its headless text
		// table is empty, so take their names from the installed rules.
		if matches!(source.rows(b"TFRM").len(), 9 | 10) {
			for i in 9..12 {
				converted.edit(b"TFRM", i)[..32].copy_from_slice(&defaults.row(b"TFRM", i)[..32]);
			}
		}
		Ok(converted)
	})?;
	data.compressed = source.compressed;
	// Reading a map clears the territory, city, and colony indices, and
	// reading player data can force the first player to be human.
	if source.has(b"WMAP") {
		let grid = Grid::from(&data);
		let mut starts = Vec::new();
		for (i, (row, old)) in data
			.rows_mut(b"TILE")
			.iter_mut()
			.zip(source.rows(b"TILE"))
			.enumerate()
		{
			let r = Rc::make_mut(row);
			r[1] = old[1];
			r[16..20].copy_from_slice(&old[16..20]);
			if !source.has(b"SLOC") && number(r, 37) as u32 & Tile::START_LOCATION != 0 {
				let (x, y) = grid.coords(i);
				let mut entry = vec![0; 16];
				put(&mut entry, 8, x);
				put(&mut entry, 12, y);
				starts.push(entry);
			}
		}
		if !source.has(b"SLOC") {
			data.set_rows(b"SLOC", starts);
		}
	}
	if source.has(b"LEAD") {
		for (r, old) in data.rows_mut(b"LEAD").iter_mut().zip(source.rows(b"LEAD")) {
			Rc::make_mut(r)[4..8].copy_from_slice(&old[4..8]);
		}
	}
	Ok(data)
}
