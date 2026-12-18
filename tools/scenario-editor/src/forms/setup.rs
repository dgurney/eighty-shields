use super::*;
use crate::{
	catalog::{after, array, leader_tail, set_array},
	scenario::{
		playables, resize_players, set_playables, set_start_units, start_units, upgrade_timers,
		victory_offset,
	},
};

pub(super) fn fields(builder: &mut Builder<'_>, topic: Topic, id: usize) {
	let game = builder.data();
	let time = after(game, 8, 4);
	let victory = victory_offset(game);
	match topic {
		Topic::Rule(_) | Topic::Map(_) | Topic::Units(_) => unreachable!(),
		Topic::Scenario => scenario(builder, time, victory),
		Topic::Calendar => calendar(builder, time, victory),
		Topic::Victory => scoring(builder, time, victory),
		Topic::Alliances => alliances::fields(builder, victory),
		Topic::Players => player(builder, id),
		Topic::Disasters => disasters(builder, victory),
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
	fn add(&self, builder: &mut Builder<'_>, time: usize) {
		let mut mask = 0;
		let mut defaults = 0;
		for &(bit, _, standard) in self.flags {
			mask |= 1 << bit;
			if standard {
				defaults |= 1 << bit;
			}
		}
		let at = self.offset;
		let free = number(builder.data(), at) != 0;
		builder.group(self.group);
		// Inherited lists are empty on disk. The original shows the standard
		// choices and stores them only when the author takes control. Bind
		// the switch at the same offset as the flags so it runs before the
		// individual changes and before the playable list changes length.
		builder.field(
			self.label,
			time,
			Control::Check,
			Value::Int(free as i32),
			move |data, value| {
				let row = data.edit(b"GAME", 0);
				put(row, at, value.int());
				let keep = number(row, time) & !mask;
				put(
					row,
					time,
					keep | if value.int() == 0 { defaults } else { 0 },
				);
				Ok(())
			},
		);
		builder.hint("Changing an option below locks these choices at setup.");
		for &(bit, name, standard) in self.flags {
			let flag = 1 << bit;
			let checked = if free {
				standard
			} else {
				number(builder.data(), time) & flag != 0
			};
			builder.field(
				name,
				time,
				Control::Check,
				Value::Int(checked as i32),
				move |data, value| {
					let row = data.edit(b"GAME", 0);
					if number(row, at) == 0 {
						let keep = number(row, time) & !flag;
						put(row, time, keep | value.int() << bit);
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

fn scenario(builder: &mut Builder<'_>, time: usize, victory: usize) {
	builder.group("About this scenario");
	builder.record(b"VER#", 0);
	builder.text("Title", 656, 64);
	builder.text_mode("Description", 16, 640, TextMode::Paragraph);
	builder.hint("Up to 639 characters. Civ-Content wraps the text automatically.");
	builder.record(b"GAME", 0);
	let at = time + 104;
	builder.field(
		"Search folders",
		at,
		Control::Text(TextMode::Lines),
		Value::Text(string(builder.data(), at, 5200).replace(';', "\n")),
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
	builder.hint("List folders in search order, one per line or separated by semicolons.");
	builder.check("Debug mode", time + 16);
	builder.byte("Reveal entire map", victory + 1995);
	builder.byte("Retain culture on capture", victory + 1996);
	builder.check("Automatically place king units", time + 8);
	builder.check("Automatically place capture units", time + 4);
	builder.check("Automatically place victory locations", time + 12);
	builder.group("Participants");
	let defaults = builder.catalog.defaults.clone();
	let count = builder.catalog.slots();
	let civs = builder.catalog.civilizations();
	let mut playable = array(builder.data(), 8);
	if playable.is_empty() {
		playable.extend(civs.iter().map(|p| p.0));
	}
	builder.field(
		PLAYER_SLOTS,
		0,
		Control::Number(1..=playable.len().min(31) as i32),
		Value::Int(count as i32),
		move |data, v| resize_players(data, &defaults, v.int() as usize, false),
	);
	builder.hint(
		"Each slot needs a playable civilization. Changing the count creates custom player data.",
	);
	builder.field(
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
	builder.preview(Preview::Record(b"RACE"));
	builder.hint("Removing a civilization from play also removes its locked alliance.");
	if builder.catalog.data.has(b"WCHR") {
		builder.record(b"WCHR", 0);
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
		builder.field(
			"Barbarian activity",
			8,
			Control::Pick(choices),
			Value::Int(number(builder.data(), 8)),
			|data, v| {
				let edit = data.edit(b"WCHR", 0);
				put(edit, 8, v.int());
				put(edit, 12, v.int());
				Ok(())
			},
		);
		builder.record(b"GAME", 0);
	}
	RULE_OPTIONS.add(builder, time);
	let version = builder.catalog.data.row(b"VER#", 0);
	if (number(version, 8), number(version, 12)) < (12, 8) {
		builder.field(
			"Scientific leaders",
			time,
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
		builder.hint("Turning this off updates the scenario to BIQ 12.08.");
	} else {
		builder.flag("Scientific leaders", time, 1 << 18);
	}
	builder.group("Campaign and presentation");
	builder.check("Record campaign victories", victory + 1722);
	builder.hint("Enter wins in the campaign record under the scenario file name. Leave off for a standalone scenario.");
	builder.check("Use Fantasy artwork and music", victory + 48);
	builder.hint(
		"Use the Fantasy folder for extra game assets. Enable only if those files are available.",
	);
}

fn calendar(builder: &mut Builder<'_>, time: usize, victory: usize) {
	builder.group("Calendar");
	builder.pick(
		"Base unit",
		time + 24,
		options(0, &["Years", "Months", "Weeks"]),
	);
	builder.num("Start year", time + 36, -10000..=10000);
	builder.hint("Use a negative year for BC and a positive year for AD.");
	builder.pick(
		"Month",
		time + 28,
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
	builder.num("Week", time + 32, 1..=52);
	builder.group("Time limits");
	builder.check("Set a time limit", time + 20);
	builder.num("Turns", time + 44, 1..=1000);
	builder.num("Minutes", time + 40, 0..=1440);
	builder.group("Multiplayer timers");
	for (i, (label, default)) in [("Base time", 24), ("Per city", 3), ("Per unit", 1)]
		.into_iter()
		.enumerate()
	{
		let at = victory + 2005 + i * 4;
		let n = if builder.data().len() >= at + 4 {
			number(builder.data(), at)
		} else {
			default
		};
		builder.field(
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
	builder.hint("Lower values shorten turns. Editing these timers uses BIQ 12.08 or later.");
	builder.group("Time scale");
	for i in 0..7 {
		builder.num(
			format!("Period {} · turns", i + 1),
			time + 48 + i * 4,
			0..=1000,
		);
		builder.num(
			format!("Period {} · units per turn", i + 1),
			time + 76 + i * 4,
			0..=1000,
		);
	}
}
fn scoring(builder: &mut Builder<'_>, time: usize, victory: usize) {
	VICTORY_OPTIONS.add(builder, time);
	builder.group("Winning thresholds");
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
		builder.num(name, victory + i * 4, range);
	}
	builder.group("Victory point awards");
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
		builder.num(name, victory + 24 + i * 4, 0..=max);
	}
	builder.group("Capture the flag");
	builder.check("Respawn flag units on capture", victory + 1986);
	builder.byte("Anyone can capture any flag", victory + 1990);
	builder.num("Gold for capture", victory + 1991, 0..=10000);
}

fn disasters(builder: &mut Builder<'_>, victory: usize) {
	let p = victory + 1437;
	builder.group("Plague");
	builder.byte("Permit plagues", p + 260);
	builder.text("Plague name", p, 260);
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
		builder.num(label, p + 261 + i * 4, range);
	}
	builder.group("Volcanoes");
	builder.num("Maximum eruption period", victory + 2001, 1..=i32::MAX);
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

fn player(builder: &mut Builder<'_>, id: usize) {
	if !builder.catalog.data.has(b"LEAD") {
		return;
	}
	builder.record(b"LEAD", id);
	let tail = leader_tail(builder.data());
	let gender = after(builder.data(), 48, 8);
	builder.group("Player assignment");
	let civs = player_civs(&builder.catalog, number(builder.data(), 4) != 0);
	let at = tail + 16;
	let current = number(builder.data(), at);
	let count = builder.catalog.source(b"RACE").rows(b"RACE").len();
	builder.field(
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
	builder.preview(Preview::Record(b"RACE"));
	builder.hint("For opponents, Unassigned allows a choice at setup. Random forces a draw. Human players can choose an available civilization.");
	builder.check(HUMAN_PLAYER, 4);
	let mut difficulties = vec![(-2, "Any difficulty".into())];
	difficulties.extend(builder.catalog.choices(b"DIFF"));
	builder.pick("Difficulty", tail, difficulties);
	builder.check("Skip first turn", tail + 24);
	if builder.data().len() > tail + 32 {
		builder.byte("Start with embassies", tail + 32);
	}
	builder.group("Starting position");
	builder.num("Treasury", tail + 8, 0..=1000000);
	builder.pick("Government", tail + 12, builder.catalog.choices(b"GOVT"));
	let mut eras = builder.catalog.choices(b"ERAS");
	eras.push((eras.len() as i32, "Future Era".into()));
	builder.pick("Initial era", tail + 4, eras);
	builder.hint("The player knows every advance from earlier eras. Future Era grants all advances that belong to an era.");
	builder.group("Civilization overrides");
	builder.check(PLAYER_OVERRIDES, 0);
	builder.hint(player_hint(
		&builder.catalog,
		current,
		number(builder.data(), 0) != 0,
	));
	builder.text("Leader name", 8, 40);
	builder.pick("Leader gender", gender, options(0, &["Male", "Female"]));
	builder.pick("Team color", tail + 20, colors());
	builder.preview(Preview::Team);
	builder.field(
		"Free advances",
		gender + 4,
		Control::Many(builder.catalog.choices(b"TECH")),
		Value::List(array(builder.data(), gender + 4)),
		move |data, v| {
			set_array(data.edit(b"LEAD", id), gender + 4, v.list());
			Ok(())
		},
	);
	builder.preview(Preview::Record(b"TECH"));
	builder.group("Starting units");
	let units = start_units(builder.data());
	let mut types = builder.catalog.choices(b"PRTO");
	let source = builder.catalog.source(b"PRTO");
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
		builder.field(
			label,
			at,
			Control::Number(0..=25),
			Value::Int(n),
			move |data, v| {
				let edit = data.edit(b"LEAD", id);
				if v.int() == 0 {
					let mut entries = start_units(edit);
					entries.remove(i);
					set_start_units(edit, &entries);
				} else {
					put(edit, at, v.int());
				}
				Ok(())
			},
		);
	}
	builder.field(
		STARTING_UNIT_TYPES,
		48,
		Control::Many(types),
		Value::List(selected),
		move |data, v| {
			let edit = data.edit(b"LEAD", id);
			let mut entries = start_units(edit);
			entries.retain(|p| v.list().contains(&p.0));
			for &unit in v.list() {
				// A count of zero already removed that group.
				if !units.iter().any(|p| p.0 == unit) {
					entries.push((unit, 1));
				}
			}
			set_start_units(edit, &entries);
			Ok(())
		},
	);
	builder.preview(Preview::Record(b"PRTO"));
	builder.hint("After selecting the types, set quantities above. Zero removes a group.");
}
pub(super) fn colors() -> Choices {
	(0..32).map(|i| (i, format!("Team color {i}"))).collect()
}
