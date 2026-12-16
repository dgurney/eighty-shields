use super::*;
use crate::{
	catalog::{after, array, leader_tail, set_array},
	scenario::{
		playables, resize_players, set_playables, set_start_units, start_units, upgrade_timers,
		victory_offset,
	},
};

pub(super) fn fields(f: &mut Builder<'_>, topic: Topic, id: usize) {
	let game = f.data();
	let time = after(game, 8, 4);
	let victory = victory_offset(game);
	match topic {
		Topic::Rule(_) | Topic::Map(_) | Topic::Units(_) => unreachable!(),
		Topic::Scenario => scenario(f, time, victory),
		Topic::Calendar => calendar(f, time, victory),
		Topic::Victory => scoring(f, time, victory),
		Topic::Alliances => alliances::fields(f, victory),
		Topic::Players => player(f, id),
		Topic::Disasters => disasters(f, victory),
	}
}

struct Options {
	group: &'static str,
	label: &'static str,
	offset: usize,
	flags: &'static [(u32, &'static str, bool)],
}

const RULE_OPTIONS: Options = Options {
	group: "Game rules",
	label: "Let players choose game rules",
	offset: 0,
	flags: &[
		(6, "Culturally linked starts", true),
		(7, "Respawn AI players", true),
		(8, "Preserve random seed", true),
		(9, "Accelerated production", false),
		(10, "City elimination", false),
		(11, "Regicide", false),
		(12, "Mass regicide", false),
		(13, "Victory point scoring", false),
		(14, "Capture the princess", false),
		(15, "Cultural conversions", true),
		(17, "Reverse capture the flag", false),
	],
};

const VICTORY_OPTIONS: Options = Options {
	group: "Victory conditions",
	label: "Let players choose victory conditions",
	offset: 4,
	flags: &[
		(0, "Domination", true),
		(1, "Space race", true),
		(2, "Diplomatic", true),
		(3, "Conquest", true),
		(4, "Cultural", true),
		(16, "Wonder", false),
	],
};

impl Options {
	fn add(&self, f: &mut Builder<'_>, t: usize) {
		let mut mask = 0;
		let mut defaults = 0;
		for &(bit, _, standard) in self.flags {
			mask |= 1 << bit;
			if standard {
				defaults |= 1 << bit;
			}
		}
		let at = self.offset;
		let free = number(f.data(), at) != 0;
		f.group(self.group);
		// Inherited lists are empty on disk. The original shows the standard
		// choices and stores them only when the author takes control. Bind
		// the switch at the same offset as the flags so it runs before the
		// individual changes and before the playable list changes length.
		f.field(
			self.label,
			t,
			Control::Check,
			Value::Int(free as i32),
			move |data, value| {
				let row = data.edit(b"GAME", 0);
				put(row, at, value.int());
				let keep = number(row, t) & !mask;
				put(row, t, keep | if value.int() == 0 { defaults } else { 0 });
				Ok(())
			},
		);
		f.hint("Changing an option below locks these choices at setup.");
		for &(bit, name, standard) in self.flags {
			let flag = 1 << bit;
			let checked = if free {
				standard
			} else {
				number(f.data(), t) & flag != 0
			};
			f.field(
				name,
				t,
				Control::Check,
				Value::Int(checked as i32),
				move |data, value| {
					let row = data.edit(b"GAME", 0);
					if number(row, at) == 0 {
						let keep = number(row, t) & !flag;
						put(row, t, keep | value.int() << bit);
					}
					Ok(())
				},
			);
		}
	}
}

pub fn link_options(topic: Topic, fields: &mut [Setting], index: usize) -> Option<String> {
	let group = match topic {
		Topic::Scenario => RULE_OPTIONS,
		Topic::Victory => VICTORY_OPTIONS,
		_ => return None,
	};
	if fields[index].group != group.group {
		return None;
	}
	let first = fields.iter().position(|f| f.group == group.group).unwrap();
	if fields[first].value.int() == 0 {
		return None;
	}
	if index == first {
		for f in fields[first + 1..]
			.iter_mut()
			.take_while(|f| f.group == group.group)
		{
			f.value = group
				.flags
				.iter()
				.find(|p| p.1 == f.label)
				.map_or_else(|| f.original.clone(), |p| Value::Int(p.2 as i32));
		}
		None
	} else {
		fields[first].value = Value::Int(0);
		Some(format!("{} are now set by this scenario.", group.group))
	}
}

impl Setting {
	pub fn automatic_slots(&self, data: &Biq, text: &str) -> bool {
		!data.has(b"LEAD") && !data.has(b"WMAP") && !self.edited(text)
	}

	pub fn limit_slots(&mut self, playable: usize, automatic: bool) {
		self.control = Control::Number(1..=playable.min(31) as i32);
		// A rules-only scenario has no stored slot count. Updating its suggested
		// count must not turn it into a scenario with custom players.
		if automatic {
			self.original = Value::Int(playable.min(8) as i32);
			self.value = self.original.clone();
		}
	}
}

fn scenario(f: &mut Builder<'_>, t: usize, v: usize) {
	f.group("About this scenario");
	f.record(b"VER#", 0);
	f.text("Title", 656, 64);
	f.text_mode("Description", 16, 640, TextMode::Paragraph);
	f.hint("Up to 639 characters. Civ-Content wraps the text automatically.");
	f.record(b"GAME", 0);
	let at = t + 104;
	f.field(
		"Search folders",
		at,
		Control::Text(TextMode::Lines),
		Value::Text(string(f.data(), at, 5200).replace(';', "\n")),
		move |data, value| {
			let folders = value
				.text()
				.split([';', '\n'])
				.map(str::trim)
				.filter(|s| !s.is_empty())
				.collect::<Vec<_>>()
				.join(";");
			data.edit(b"GAME", 0)[at..at + 5200].copy_from_slice(&encode(&folders, 5200)?);
			Ok(())
		},
	);
	f.hint("List folders in search order, one per line or separated by semicolons.");
	f.check("Debug mode", t + 16);
	f.byte("Reveal entire map", v + 1995);
	f.byte("Retain culture on capture", v + 1996);
	f.check("Automatically place king units", t + 8);
	f.check("Automatically place capture units", t + 4);
	f.check("Automatically place victory locations", t + 12);
	f.group("Participants");
	let defaults = f.catalog.defaults.clone();
	let count = f.catalog.slots();
	let civs = f.catalog.civilizations();
	let mut playable = array(f.data(), 8);
	if playable.is_empty() {
		playable.extend(civs.iter().map(|p| p.0));
	}
	f.field(
		PLAYER_SLOTS,
		0,
		Control::Number(1..=playable.len().min(31) as i32),
		Value::Int(count as i32),
		move |data, v| resize_players(data, &defaults, v.int() as usize, false),
	);
	f.hint(
		"Each slot needs a playable civilization. Changing the count creates custom player data.",
	);
	f.field(
		PLAYABLE_CIVS,
		8,
		Control::Many(civs),
		Value::List(playable),
		|data, v| {
			let game = data.edit(b"GAME", 0);
			let old = playables(game);
			let pairs: Vec<_> = v
				.list()
				.iter()
				.map(|&id| old.iter().copied().find(|p| p.0 == id).unwrap_or((id, 0)))
				.collect();
			ensure!(!pairs.is_empty(), "Choose at least one civilization.");
			set_playables(game, &pairs);
			Ok(())
		},
	);
	f.preview(Preview::Record(b"RACE"));
	f.hint("Removing a civilization from play also removes its locked alliance.");
	if f.catalog.data.has(b"WCHR") {
		f.record(b"WCHR", 0);
		let choices = options(
			-1,
			&[
				"No barbarians",
				"Sedentary",
				"Roaming",
				"Restless",
				"Raging",
				"Random",
			],
		);
		f.field(
			"Barbarian activity",
			8,
			Control::Pick(choices),
			Value::Int(number(f.data(), 8)),
			|data, v| {
				let r = data.edit(b"WCHR", 0);
				put(r, 8, v.int());
				put(r, 12, v.int());
				Ok(())
			},
		);
		f.record(b"GAME", 0);
	}
	RULE_OPTIONS.add(f, t);
	let version = f.catalog.data.row(b"VER#", 0);
	if (number(version, 8), number(version, 12)) < (12, 8) {
		f.field(
			"Scientific leaders",
			t,
			Control::Check,
			Value::Int(1),
			|data, v| {
				upgrade_timers(data);
				let game = data.edit(b"GAME", 0);
				let t = after(game, 8, 4);
				let flags = number(game, t);
				put(game, t, (flags & !0x40000) | (v.int() << 18));
				Ok(())
			},
		);
		f.hint("Turning this off updates the scenario to BIQ 12.08.");
	} else {
		f.flag("Scientific leaders", t, 1 << 18);
	}
	f.group("Campaign and presentation");
	f.check("Record campaign victories", v + 1722);
	f.hint("Enter wins in the campaign record under the scenario file name. Leave off for a standalone scenario.");
	f.check("Use Fantasy artwork and music", v + 48);
	f.hint(
		"Use the Fantasy folder for extra game assets. Enable only if those files are available.",
	);
}

fn calendar(f: &mut Builder<'_>, t: usize, v: usize) {
	f.group("Calendar");
	f.pick(
		"Base unit",
		t + 24,
		options(0, &["Years", "Months", "Weeks"]),
	);
	f.num("Start year", t + 36, -10000..=10000);
	f.hint("Use a negative year for BC and a positive year for AD.");
	f.pick(
		"Month",
		t + 28,
		options(
			1,
			&[
				"January",
				"February",
				"March",
				"April",
				"May",
				"June",
				"July",
				"August",
				"September",
				"October",
				"November",
				"December",
			],
		),
	);
	f.num("Week", t + 32, 1..=52);
	f.group("Time limits");
	f.check("Set a time limit", t + 20);
	f.num("Turns", t + 44, 1..=1000);
	f.num("Minutes", t + 40, 0..=1440);
	f.group("Multiplayer timers");
	for (i, (label, default)) in [("Base time", 24), ("Per city", 3), ("Per unit", 1)]
		.into_iter()
		.enumerate()
	{
		let at = v + 2005 + i * 4;
		let n = if f.data().len() >= at + 4 {
			number(f.data(), at)
		} else {
			default
		};
		f.field(
			label,
			at,
			Control::Number(0..=100),
			Value::Int(n),
			move |data, v| {
				upgrade_timers(data);
				put(data.edit(b"GAME", 0), at, v.int());
				Ok(())
			},
		);
	}
	f.hint("Lower values shorten turns. Editing these timers uses BIQ 12.08 or later.");
	f.group("Time scale");
	for i in 0..7 {
		f.num(
			format!("Period {} · turns", i + 1),
			t + 48 + i * 4,
			0..=1000,
		);
		f.num(
			format!("Period {} · units per turn", i + 1),
			t + 76 + i * 4,
			0..=1000,
		);
	}
}
fn scoring(f: &mut Builder<'_>, t: usize, v: usize) {
	VICTORY_OPTIONS.add(f, t);
	f.group("Winning thresholds");
	for (i, (name, range)) in [
		("Victory points", 1000..=1000000),
		("Cities lost before elimination", 1..=10),
		("Culture in one city", 2000..=50000),
		("Culture across the civilization", 5000..=500000),
		("Land for domination (%)", 15..=100),
		("Population for domination (%)", 15..=100),
	]
	.into_iter()
	.enumerate()
	{
		f.num(name, v + i * 4, range);
	}
	f.group("Victory point awards");
	for (i, (name, max)) in [
		("Wonder × cost", 100),
		("Defeated unit × cost", 100),
		("Advance × cost", 100),
		("City conquest × population", 1000),
		("Victory location per turn", 100),
		("Capture special unit", 10000),
	]
	.into_iter()
	.enumerate()
	{
		f.num(name, v + 24 + i * 4, 0..=max);
	}
	f.group("Capture the flag");
	f.check("Respawn flag units on capture", v + 1986);
	f.byte("Anyone can capture any flag", v + 1990);
	f.num("Gold for capture", v + 1991, 0..=10000);
}

fn disasters(f: &mut Builder<'_>, v: usize) {
	let p = v + 1437;
	f.group("Plague");
	f.byte("Permit plagues", p + 260);
	f.text("Plague name", p, 260);
	for (i, (label, range)) in [
		("Earliest start", -5000..=5000),
		("Variance", 0..=500),
		("Duration", 0..=100),
		("Strength", 0..=100),
		("Grace period", 1..=1000),
		("Maximum occurrences", 1..=100),
	]
	.into_iter()
	.enumerate()
	{
		f.num(label, p + 261 + i * 4, range);
	}
	f.group("Volcanoes");
	f.num("Maximum eruption period", v + 2001, 1..=i32::MAX);
}
pub fn player_hint(catalog: &Catalog<'_>, civ: i32, custom: bool) -> String {
	if custom {
		"This player has a custom leader, team color, and free advances. Turn off to use the civilization’s settings.".into()
	} else if let Some(inherited) = crate::scenario::PlayerOverrides::inherited(catalog, civ) {
		format!(
			"Using the civilization’s settings · {}",
			inherited.describe(catalog)
		)
	} else {
		"The civilization chosen at setup supplies the leader, team color, and free advances."
			.into()
	}
}

pub fn player_civs(catalog: &Catalog<'_>, human: bool) -> Choices {
	let mut choices = options(-3, &["Unassigned", "Random"]);
	let playable = array(catalog.data.row(b"GAME", 0), 8);
	choices.extend(
		catalog
			.civilizations()
			.into_iter()
			.filter(|(id, _)| !human || playable.is_empty() || playable.contains(id)),
	);
	choices
}

fn player(f: &mut Builder<'_>, id: usize) {
	if !f.catalog.data.has(b"LEAD") {
		return;
	}
	f.record(b"LEAD", id);
	let tail = leader_tail(f.data());
	let gender = after(f.data(), 48, 8);
	f.group("Player assignment");
	let civs = player_civs(&f.catalog, number(f.data(), 4) != 0);
	let at = tail + 16;
	let current = number(f.data(), at);
	let count = f.catalog.source(b"RACE").rows(b"RACE").len();
	f.field(
		"Civilization",
		at,
		Control::Pick(civs),
		Value::Int(if current as usize == count {
			-2
		} else {
			current
		}),
		move |data, v| {
			put(data.edit(b"LEAD", id), at, v.int());
			Ok(())
		},
	);
	f.preview(Preview::Record(b"RACE"));
	f.hint("For opponents, Unassigned allows a choice at setup. Random forces a draw. Human players can choose an available civilization.");
	f.check(HUMAN_PLAYER, 4);
	let mut difficulties = vec![(-2, "Any difficulty".into())];
	difficulties.extend(f.catalog.choices(b"DIFF"));
	f.pick("Difficulty", tail, difficulties);
	f.check("Skip first turn", tail + 24);
	if f.data().len() > tail + 32 {
		f.byte("Start with embassies", tail + 32);
	}
	f.group("Starting position");
	f.num("Treasury", tail + 8, 0..=1000000);
	f.pick("Government", tail + 12, f.catalog.choices(b"GOVT"));
	let mut eras = f.catalog.choices(b"ERAS");
	eras.push((eras.len() as i32, "Future Era".into()));
	f.pick("Initial era", tail + 4, eras);
	f.hint("The player knows every advance from earlier eras. Future Era grants all advances that belong to an era.");
	f.group("Civilization overrides");
	f.check(PLAYER_OVERRIDES, 0);
	f.hint(player_hint(&f.catalog, current, number(f.data(), 0) != 0));
	f.text("Leader name", 8, 40);
	f.pick("Leader gender", gender, options(0, &["Male", "Female"]));
	f.pick("Team color", tail + 20, colors());
	f.preview(Preview::Team);
	f.field(
		"Free advances",
		gender + 4,
		Control::Many(f.catalog.choices(b"TECH")),
		Value::List(array(f.data(), gender + 4)),
		move |data, v| {
			set_array(data.edit(b"LEAD", id), gender + 4, v.list());
			Ok(())
		},
	);
	f.preview(Preview::Record(b"TECH"));
	f.group("Starting units");
	let units = start_units(f.data());
	let mut types = f.catalog.choices(b"PRTO");
	let source = f.catalog.source(b"PRTO");
	types.retain(|(k, _)| {
		number(source.row(b"PRTO", *k as usize), 152)
			== civ3_game::biq::unit_type::UnitPrototype::LAND
			|| units.iter().any(|u| u.0 == *k)
	});
	// Resetting a player with two identical starting units creates two
	// groups. The game places them in file order, even after replacements.
	let mut selected = Vec::new();
	for (i, &(unit, n)) in units.iter().enumerate() {
		let name = types
			.iter()
			.find(|p| p.0 == unit)
			.map_or("Unknown unit", |p| &p.1);
		let group = units[..i].iter().filter(|p| p.0 == unit).count() + 1;
		if group == 1 {
			selected.push(unit);
		}
		let label = if group > 1 || units[i + 1..].iter().any(|p| p.0 == unit) {
			format!("{name} · group {group}")
		} else {
			name.to_owned()
		};
		let at = 52 + i * 8;
		f.field(
			label,
			at,
			Control::Number(0..=25),
			Value::Int(n),
			move |data, v| {
				let r = data.edit(b"LEAD", id);
				if v.int() == 0 {
					let mut entries = start_units(r);
					entries.remove(i);
					set_start_units(r, &entries);
				} else {
					put(r, at, v.int());
				}
				Ok(())
			},
		);
	}
	f.field(
		STARTING_UNIT_TYPES,
		48,
		Control::Many(types),
		Value::List(selected),
		move |data, v| {
			let r = data.edit(b"LEAD", id);
			let mut entries = start_units(r);
			entries.retain(|p| v.list().contains(&p.0));
			for &unit in v.list() {
				// A count of zero already removed that group.
				if !units.iter().any(|p| p.0 == unit) {
					entries.push((unit, 1));
				}
			}
			set_start_units(r, &entries);
			Ok(())
		},
	);
	f.preview(Preview::Record(b"PRTO"));
	f.hint("After selecting the types, set quantities above. Zero removes a group.");
}
pub(super) fn colors() -> Choices {
	(0..32).map(|i| (i, format!("Team color {i}"))).collect()
}
