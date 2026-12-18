//! A selective import replaces categories, leaving references on either
//! side of the selection. Match those crossings in both directions before
//! committing anything, including changes to inherited rules.
use crate::{
	biq::{Biq, Tag, number, put},
	catalog::{Catalog, after, race_head, record_name, string},
	forms::{Topic, rule_tags},
	layout::{self, OBJECTS, WORLD},
	links::{Reindex, Unmatched, check_graph},
	records, roster,
	scenario::{playables, resize_players, set_playables, upgrade_timers, validate_players},
};
use anyhow::{Result, ensure};

pub fn resolved(data: &Biq, defaults: &Biq) -> Biq {
	let mut draft = data.clone();
	for tag in rule_tags().chain([b"GAME"]) {
		if !draft.has(tag) {
			draft.copy_section(defaults, tag);
		}
	}
	draft
}
pub fn inherited(data: &Biq) -> bool {
	!rule_tags().any(|tag| data.has(tag))
}
pub fn partial_rules(data: &Biq) -> bool {
	!inherited(data) && rule_tags().any(|tag| !data.has(tag))
}

// The game inherits rules as one set. Even one rule section prevents
// loading every missing table at setup. A preview preloaded with defaults
// can hide that problem until a player starts the scenario.
pub fn finish_draft(draft: &mut Biq, original: &Biq, defaults: &Biq, keep: impl Fn(Tag) -> bool) {
	if inherited(original)
		&& !draft.has(b"XCIV")
		&& rule_tags()
			.all(|tag| !keep(tag) && (!draft.has(tag) || draft.rows(tag) == defaults.rows(tag)))
	{
		for tag in rule_tags() {
			draft.remove_section(tag);
		}
	}
	if !keep(b"GAME") && !original.has(b"GAME") && draft.rows(b"GAME") == defaults.rows(b"GAME") {
		draft.remove_section(b"GAME");
	}
}

fn key(tag: Tag, row: &[u8]) -> String {
	let at = match tag {
		b"RACE" => race_head(row) + 56,
		b"BLDG" => 96,
		b"PRTO" => 36,
		b"TECH" => 32,
		b"GOOD" => 24,
		b"GOVT" => 88,
		_ => return String::new(),
	};
	string(row, at, 32).to_lowercase()
}
fn translation<'a>(from: &'a Biq, to: &Biq, tag: Tag, positions: bool) -> Reindex<'a> {
	let identity = |i, r: &[u8]| {
		(
			record_name(tag, i, r).to_lowercase(),
			key(tag, r),
			if tag == b"PRTO" && number(r, 156) >= 0 {
				number(r, 136)
			} else {
				-1
			},
		)
	};
	let entries = |data: &Biq| {
		data.rows(tag)
			.iter()
			.enumerate()
			.map(|(i, r)| identity(i, r))
			.collect::<Vec<_>>()
	};
	let source = entries(from);
	let target = entries(to);
	// A second unit strategy occupies its own file record but has no
	// position in the editor's unit list.
	let mut ordered = target.iter().enumerate().filter(|(_, r)| r.2 < 0);
	let ids = source
		.iter()
		.enumerate()
		.map(|(i, (name, key, role))| {
			if positions && *role < 0 {
				return ordered.next().map_or(-1, |(j, _)| j as i32);
			}
			if tag == b"RACE" && i == 0 {
				return 0;
			}
			// Copies may deliberately share a portrait or animation. A shared
			// Civilopedia entry alone does not identify a unit or civilization.
			let unique = !key.is_empty()
				&& [&source, &target].into_iter().all(|list| {
					list.iter()
						.filter(|(_, k, a)| k == key && a == role)
						.count()
						== 1
				});
			let mut best = 0;
			let mut candidate = -1;
			for (j, (n, k, a)) in target.iter().enumerate() {
				if role != a || tag == b"RACE" && j == 0 {
					continue;
				}
				let same_key = !key.is_empty() && k == key;
				let score = if n == name {
					4 + 2 * i32::from(same_key) + i32::from(i == j)
				} else if unique && same_key {
					1
				} else {
					continue;
				};
				if score > best {
					best = score;
					candidate = j as i32;
				} else if score == best {
					candidate = -1;
				}
			}
			candidate
		})
		.collect();
	Reindex {
		target: tag,
		ids,
		count: target.len(),
		unmatched: Unmatched::Import(from),
	}
}

// When only one list is imported, the file supplying the units may
// lack some civilizations. Keep their choices from the file containing
// those civilizations, including the high word of an expanded roster.
fn complete_availability(draft: &mut Biq, civilizations: &Biq, units: &Biq, positions: bool) {
	let races = translation(units, civilizations, b"RACE", positions);
	let missing = (1..races.count)
		.filter(|&i| !races.ids.contains(&(i as i32)))
		.fold(0u64, |mask, i| mask | 1 << i);
	if missing == 0 {
		return;
	}
	let matches = translation(units, civilizations, b"PRTO", positions);
	for (i, &id) in matches.ids.iter().enumerate() {
		let from = if id < 0 {
			let parent = number(units.row(b"PRTO", i), 156);
			matches.ids.get(parent as usize).copied().unwrap_or(-1)
		} else {
			id
		};
		if from >= 0 {
			let old = roster::availability(draft, i);
			let extra = roster::availability(civilizations, from as usize);
			roster::set_availability(draft, i, old & !missing | extra & missing);
		}
	}
}

fn validate_strategies(before: &Biq, draft: &Biq) -> Result<()> {
	if before.rows(b"PRTO") == draft.rows(b"PRTO") {
		return Ok(());
	}
	let supports = |data: &Biq, unit: &[u8], role: i32| {
		let kind = number(unit, 44) as usize;
		kind < data.rows(b"PRTO").len() && records::strategies(data, kind) & (1 << role) != 0
	};
	for (old, unit) in before.rows(b"UNIT").iter().zip(draft.rows(b"UNIT")) {
		let role = number(unit, 48);
		if (0..32).contains(&role) && supports(before, old, role) && !supports(draft, unit, role) {
			let (x, y) = layout::position(b"UNIT", unit);
			anyhow::bail!(
				"The unit at ({x}, {y}) would lose its AI strategy. Change its strategy to “Choose at game start”, or import units and unit rules together."
			);
		}
	}
	Ok(())
}

// The clipping contains only the copied rows, so references in the
// rest of the source scenario cannot block a paste.
pub fn align_clipping(source: &Biq, target: &Catalog<'_>) -> Result<Biq> {
	let mut aligned = source.clone();
	for tag in [b"PRTO", b"BLDG", b"RACE", b"GOOD", b"RULE"] {
		let rules = target.source(tag);
		if source.rows(tag) == rules.rows(tag) {
			continue;
		}
		if tag != b"RULE" {
			translation(source, rules, tag, false)
				.apply(&mut aligned, |t| OBJECTS.contains(&t) || t == b"TILE")?;
		}
		aligned.copy_section(rules, tag);
	}
	validate_strategies(source, &aligned)?;
	records::refresh_palaces(source, &mut aligned)?;
	for tag in [b"BLDG", b"RULE"] {
		records::refresh_cities(source, &mut aligned, tag);
	}
	Ok(aligned)
}

fn version(data: &Biq) -> (i32, i32) {
	let row = data.row(b"VER#", 0);
	(number(row, 8), number(row, 12))
}
fn all_playable(data: &Biq) -> bool {
	let list = playables(data.row(b"GAME", 0));
	list.is_empty() || list.len() + 1 == data.rows(b"RACE").len() && list.iter().all(|p| p.1 == 0)
}

pub struct Import<'a> {
	pub source: &'a Biq,
	pub selected: &'a [Tag],
	pub positions: bool,
}
impl Import<'_> {
	fn chosen(&self, tag: Tag) -> bool {
		self.selected.contains(&tag) || (WORLD.contains(&tag) && self.selected.contains(&b"WMAP"))
	}
	pub fn expands(&self, target: &Biq) -> bool {
		!target.has(b"XCIV")
			&& (self.source.has(b"XCIV") || roster::needs_expansion(self.source))
			&& self.chosen(b"RACE")
	}
	pub fn artwork(&self, target: &Biq, prefer_incoming: bool) -> Option<roster::MergedArtwork> {
		if !self.source.has(b"XCIV") || !(self.chosen(b"PRTO") || self.chosen(b"RACE")) {
			return None;
		}
		let incoming = roster::icon_text(self.source);
		let current = if target.has(b"XCIV") {
			roster::icon_text(target)
		} else {
			&[]
		};
		if current == incoming || incoming.is_empty() {
			return None;
		}
		Some(roster::merge_artwork(current, incoming, prefer_incoming))
	}
	pub fn apply(&self, target: &Biq, defaults: &Biq) -> Result<Biq> {
		self.apply_with_artwork(target, defaults, None)
	}
	pub fn apply_with_artwork(
		&self,
		target: &Biq,
		defaults: &Biq,
		prefer_incoming: Option<bool>,
	) -> Result<Biq> {
		ensure!(!self.selected.is_empty(), "Choose at least one category.");
		ensure!(
			!(self.source.has(b"XCIV") || roster::needs_expansion(self.source))
				|| target.has(b"XCIV")
				|| !self.chosen(b"PRTO")
				|| self.chosen(b"RACE"),
			"Include civilizations with these units to keep their expanded availability and artwork."
		);
		let base = resolved(target, defaults);
		let mut source = resolved(self.source, defaults);
		if roster::needs_expansion(&source) {
			roster::expand(&mut source)?;
		}
		let mut draft = base.clone();
		let chosen = |t| self.chosen(t);
		if chosen(b"GAME") {
			if version(&source) < (12, 8) && version(&base) >= (12, 8) {
				upgrade_timers(&mut source);
			}
			if version(&source) >= (12, 8) && version(&base) < (12, 8) {
				upgrade_timers(&mut draft);
			}
			draft.edit(b"VER#", 0)[16..720].copy_from_slice(&source.row(b"VER#", 0)[16..720]);
		}
		for tag in rule_tags()
			.chain(WORLD)
			.chain(OBJECTS)
			.chain([b"GAME", b"LEAD"])
		{
			if chosen(tag) {
				draft.copy_section(&source, tag);
			}
		}
		if chosen(b"WMAP") {
			// The map comes from the source, but VER# still belongs to the target.
			crate::scenario::set_format(
				&mut draft,
				crate::scenario::map_options(&source).is_some(),
			);
		}
		if self.expands(target) {
			roster::expand(&mut draft)?;
		}
		if draft.has(b"XCIV") {
			let units = if chosen(b"PRTO") { &source } else { &base };
			let count = draft.rows(b"PRTO").len();
			let x = draft.edit(b"XCIV", 0);
			let end = after(x, 8, 4);
			let high = if units.has(b"XCIV") {
				units.row(b"XCIV", 0)[12..12 + 4 * count].to_vec()
			} else {
				vec![0; 4 * count]
			};
			x.splice(12..end, high);
			put(x, 8, count as i32);
			if let Some(art) = self.artwork(&base, prefer_incoming.unwrap_or(false)) {
				ensure!(
					art.conflicts.is_empty() || prefer_incoming.is_some(),
					"Choose which artwork to keep for shared entries."
				);
				x.truncate(12 + 4 * count);
				x.extend(art.text);
			}
		}
		for tag in [
			b"RACE", b"PRTO", b"BLDG", b"TECH", b"GOOD", b"GOVT", b"DIFF", b"WSIZ",
		] {
			if source.rows(tag) == base.rows(tag) {
				continue;
			}
			let foreign = if chosen(tag) { &base } else { &source };
			let map = translation(foreign, &draft, tag, self.positions);
			if map.ids.len() == map.count && map.ids.iter().enumerate().all(|(i, &v)| v == i as i32)
			{
				continue;
			}
			let reset_list =
				tag == b"RACE" && chosen(tag) && !chosen(b"GAME") && all_playable(&base);
			if reset_list {
				let list: Vec<_> = (1..draft.rows(b"RACE").len() as i32)
					.map(|id| (id, 0))
					.collect();
				set_playables(draft.edit(b"GAME", 0), &list);
			}
			map.apply(&mut draft, |s| {
				chosen(s) != chosen(tag) && !(reset_list && s == b"GAME")
			})
			.map_err(|error| {
				anyhow::anyhow!(
					"Could not match {}. {error:#}",
					Topic::Rule(tag).title().to_lowercase()
				)
			})?;
		}
		if chosen(b"PRTO") != chosen(b"RACE") {
			let (races, units) = if chosen(b"RACE") {
				(&source, &base)
			} else {
				(&base, &source)
			};
			complete_availability(&mut draft, races, units, self.positions);
		}
		if (chosen(b"LEAD") || chosen(b"WMAP")) && draft.has(b"LEAD") && draft.has(b"WMAP") {
			let count = draft.rows(b"LEAD").len();
			let edit = draft.edit(b"WMAP", 0);
			let at = after(edit, 0, 4) + 12;
			put(edit, at, count as i32);
		}
		if chosen(b"WMAP") != chosen(b"SLOC") && draft.has(b"WMAP") {
			layout::sync_starts(&mut draft);
		}
		if chosen(b"WMAP") || chosen(b"CITY") || chosen(b"CLNY") {
			layout::refresh_indices(&mut draft)?;
		}
		if chosen(b"WMAP") != chosen(b"CITY") {
			layout::refresh_territory(if chosen(b"WMAP") { &source } else { &base }, &mut draft);
		}
		for tag in [b"RULE", b"BLDG"] {
			if chosen(tag) != chosen(b"CITY") {
				let before = if chosen(tag) { &base } else { &source };
				if tag == b"BLDG" {
					records::refresh_palaces(before, &mut draft)?;
				}
				records::refresh_cities(before, &mut draft, tag);
			}
		}
		let units_from = if chosen(b"UNIT") { &source } else { &base };
		if chosen(b"UNIT") != chosen(b"PRTO") {
			validate_strategies(units_from, &draft)?;
		}
		for tag in [b"PRTO", b"TECH", b"BLDG"] {
			if chosen(tag) {
				check_graph(&draft, tag)?;
			}
		}
		layout::validate_objects(&draft)?;
		crate::paint::check_import(&draft, &base, &source, chosen)?;
		crate::links::category::check_import(&draft, chosen)?;
		validate_players(&draft)?;
		if chosen(b"WSIZ") {
			crate::scenario::update_format(&mut draft);
		}
		roster::validate(&draft)?;
		finish_draft(&mut draft, target, defaults, chosen);
		Ok(draft)
	}
}

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Change {
	ExpandRoster,
	StandardRoster,
	CustomizeRules,
	ClearRules,
	RestoreRules,
	CustomizePlayers,
	ClearPlayers,
	ResetPlayers,
	RemoveMap,
}
impl Change {
	pub fn title(self) -> &'static str {
		match self {
			Self::ExpandRoster => "Expand roster",
			Self::StandardRoster => "Use standard roster",
			Self::CustomizeRules => "Customize rules",
			Self::ClearRules => "Use inherited rules",
			Self::RestoreRules => "Restore default rules",
			Self::CustomizePlayers => "Customize players",
			Self::ClearPlayers => "Use default players",
			Self::ResetPlayers => "Reset player data",
			Self::RemoveMap => "Remove custom map",
		}
	}
	pub fn prompt(self) -> &'static str {
		match self {
			Self::ExpandRoster => {
				"Enable up to 63 playable civilizations and embedded artwork. This saves the full rules in Eighty Shields format. The original game and editor cannot read that format."
			}
			Self::StandardRoster => {
				"Use at most 31 playable civilizations and no embedded artwork. Extra world sizes and random resources at game start still require Eighty Shields."
			}
			Self::CustomizeRules => {
				"Copy the installed game rules into this scenario so you can edit them independently."
			}
			Self::ClearRules => {
				"Remove custom rules and inherit the installed rules at game setup. Expanded rosters and their extra artwork are removed."
			}
			Self::RestoreRules => {
				"Replace all custom rules with a copy of the installed rules. Expanded rosters and their extra artwork are removed."
			}
			Self::CustomizePlayers => {
				"Create editable player slots using the scenario’s starting units, government, and treasury."
			}
			Self::ClearPlayers => {
				"Remove customized player assignments, starting units, and leader settings. Players will be chosen at game setup."
			}
			Self::ResetPlayers => {
				"Replace all player settings with the scenario’s defaults, keeping the number of slots."
			}
			Self::RemoveMap => {
				"Remove the map, cities, units, starting locations, and other map objects. The game will generate a new world at setup."
			}
		}
	}
	pub fn apply(self, original: &Biq, defaults: &Biq) -> Result<Biq> {
		let mut draft = original.clone();
		match self {
			Self::ExpandRoster => {
				draft = resolved(original, defaults);
				roster::expand(&mut draft)?;
				roster::validate(&draft)?;
			}
			Self::StandardRoster => roster::use_standard_roster(&mut draft)?,
			Self::CustomizeRules => {
				for tag in rule_tags() {
					if !draft.has(tag) {
						draft.copy_section(defaults, tag);
					}
				}
			}
			Self::ClearRules | Self::RestoreRules => {
				let tags: Vec<_> = rule_tags().collect();
				draft = Import {
					source: defaults,
					selected: &tags,
					positions: false,
				}
				.apply(original, defaults)?;
				if draft.has(b"XCIV") {
					draft.remove_section(b"XCIV");
					crate::scenario::update_format(&mut draft);
				}
				if self == Self::ClearRules {
					for tag in tags {
						draft.remove_section(tag);
					}
				}
			}
			Self::CustomizePlayers | Self::ResetPlayers => {
				let n = Catalog {
					data: original,
					defaults,
				}
				.slots();
				resize_players(&mut draft, defaults, n, true)?;
			}
			Self::ClearPlayers => draft.remove_section(b"LEAD"),
			Self::RemoveMap => layout::drop_map(&mut draft),
		}
		Ok(draft)
	}
}
