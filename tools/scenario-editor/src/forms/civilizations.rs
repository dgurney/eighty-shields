use super::setup::colors;
use super::*;
use crate::catalog::{self, after, race_head};

fn diplomacy(defaults: &Biq, id: usize) -> Choices {
	let mut groups = Vec::new();
	for (rows, row) in defaults.rows(b"RACE").iter().enumerate().skip(1) {
		groups.push((
			crate::roster::dialogue(row, rows),
			catalog::record_name(b"RACE", rows, row),
		));
	}
	let label = |group| {
		groups.iter().find(|p| p.0 == group).map_or_else(
			|| format!("Dialogue group {group}"),
			|(_, name)| format!("{name} · {group}"),
		)
	};
	let automatic = if id == 0 {
		"Automatic".into()
	} else {
		format!("Automatic · {}", label(id as i32 - 1))
	};
	std::iter::once((-1, automatic))
		.chain((0..64).map(|i| (i, label(i))))
		.collect()
}

pub(super) fn civilization(builder: &mut Builder<'_>) {
	let head = race_head(builder.data());
	let tail = head + 2288;
	builder.text("Noun", head + 168, 40);
	builder.text("Adjective", head + 88, 40);
	builder.pick("Plurality", tail + 68, options(0, &["Singular", "Plural"]));
	builder.pick(
		"Gender",
		tail + 8,
		options(0, &["Masculine", "Feminine", "Neuter"]),
	);
	builder.text("Civilopedia entry", head + 56, 32);
	builder.preview(Preview::Pedia);
	builder.pick(
		"Diplomacy text",
		tail + 84,
		diplomacy(builder.catalog.defaults, builder.id),
	);
	builder.hint("Automatic follows the civilization’s position. Names refer to the installed rules. For custom diplomacy.txt files, match the dialogue group number.");
	builder.pick("Default color", tail + 28, colors());
	builder.preview(Preview::Team);
	builder.pick("Alternate color", tail + 32, colors());
	builder.preview(Preview::Team);
	if builder.id == 0 {
		builder.group("Barbarians");
		builder.names("Tribe names", 0, 24, 76..=76);
		builder
			.hint("Keep 76 tribe names, one per line. Barbarian camps refer to them by position.");
		return;
	}
	builder.pick(
		"Culture group",
		tail,
		options(
			-1,
			&[
				"None",
				"American",
				"European",
				"Mediterranean",
				"Middle Eastern",
				"Asian",
			],
		),
	);
	builder.group("Leader and personality");
	builder.text("Leader name", head, 32);
	builder.text("Title", head + 32, 24);
	builder.pick("Leader gender", tail + 4, options(0, &["Male", "Female"]));
	builder.reference("King unit", tail + 72, b"PRTO");
	builder.reference("Favorite government", tail + 24, b"GOVT");
	builder.reference("Shunned government", tail + 20, b"GOVT");
	builder.pick(
		"Aggression",
		tail + 12,
		options(
			-2,
			&[
				"Least aggressive",
				"Less aggressive",
				"Average",
				"More aggressive",
				"Most aggressive",
			],
		),
	);
	builder.group("Names");
	builder.names("City names", 0, 24, 1..=10000);
	builder.names(
		"Military leaders",
		after(builder.data(), 0, 24),
		32,
		0..=10000,
	);
	if tail + 92 <= builder.data().len() {
		builder.names("Scientific leaders", tail + 88, 32, 0..=10000);
	}
	builder.group("Traits and advances");
	builder.flags(
		tail + 52,
		0,
		&[
			"Militaristic",
			"Commercial",
			"Expansionist",
			"Scientific",
			"Religious",
			"Industrious",
			"Agricultural",
			"Seafaring",
		],
	);
	builder.flavors(tail + 76);
	for i in 0..4 {
		builder.reference(
			format!("Free advance {}", i + 1),
			tail + 36 + 4 * i,
			b"TECH",
		);
	}
	builder.group("Governor");
	builder.flags(
		tail + 56,
		0,
		&[
			"Manage citizens",
			"Emphasize food",
			"Emphasize shields",
			"Emphasize trade",
			"Manage production",
			"No great wonders",
			"No small wonders",
		],
	);
	let priorities = options(
		0,
		&[
			"Offensive land units",
			"Defensive land units",
			"Artillery",
			"Settlers",
			"Workers",
			"Naval units",
			"Air units",
			"Growth",
			"Production",
			"Happiness",
			"Science",
			"Wealth",
			"Trade",
			"Exploration",
			"Culture",
		],
	);
	builder.mask("Build often", tail + 64, priorities.clone());
	builder.mask("Never build", tail + 60, priorities);
	builder.group("Leader animations");
	for (i, era) in builder.catalog.choices(b"ERAS").into_iter().take(4) {
		builder.text(
			format!("{era} · forward"),
			head + 208 + i as usize * 260,
			260,
		);
		builder.preview(Preview::Animation(i as usize));
		builder.text(
			format!("{era} · reverse"),
			head + 1248 + i as usize * 260,
			260,
		);
		builder.preview(Preview::Animation(i as usize + 4));
	}
}

pub(super) fn government(builder: &mut Builder<'_>) {
	let tail = after(builder.data(), 392, 12);
	builder.text("Civilopedia entry", 88, 32);
	builder.reference("Required advance", tail + 20, b"TECH");
	builder.unique("Default government", 0);
	builder.unique("Transition government", 4);
	builder.check("Requires maintenance", 8);
	builder.check("Standard tile penalty", 16);
	builder.check("Standard trade bonus", 20);
	builder.check("Xenophobic", tail + 68);
	builder.check("Forced resettlement", tail + 72);
	builder.group("Policies");
	builder.pick(
		"Corruption and waste",
		376,
		options(
			0,
			&[
				"Minimal",
				"Nuisance",
				"Problematic",
				"Rampant",
				"Catastrophic",
				"Communal",
				"Off",
			],
		),
	);
	builder.pick(
		"Hurry production",
		tail,
		options(0, &["Cannot hurry", "Forced labor", "Paid labor"]),
	);
	builder.pick(
		"War weariness",
		tail + 64,
		options(0, &["None", "Low", "High"]),
	);
	builder.num("Rate cap", tail + 24, 5..=10);
	builder.hint("Each step allows an additional 10% of income for science or luxuries.");
	builder.num("Worker rate", tail + 28, 1..=20);
	builder.hint("2 is normal speed. Each step adds 50% of the base work rate.");
	builder.num("Assimilation chance (%)", tail + 4, 0..=100);
	builder.num("Draft limit", tail + 8, 0..=255);
	builder.num("Military police limit", tail + 12, 0..=100);
	builder.group("Unit support");
	builder.num("Cost per unit", tail + 60, 0..=1000);
	builder.num("Free units", tail + 44, -1..=1000);
	builder.hint("Enter −1 to support all units for free.");
	for (i, name) in ["town", "city", "metropolis"].iter().enumerate() {
		builder.num(
			format!("Free units per {name}"),
			tail + 48 + 4 * i,
			-100..=100,
		);
	}
	builder.group("Espionage");
	builder.pick("Diplomat experience", 384, builder.catalog.choices(b"EXPR"));
	builder.pick("Spy experience", 388, builder.catalog.choices(b"EXPR"));
	builder.reference("Immune to", 380, b"ESPN");
	builder.group("Ruler titles");
	let id = builder.id;
	for i in 0..4 {
		for (k, name) in ["Title", "Feminine form"].iter().enumerate() {
			let at = 120 + i * 64 + k * 32;
			builder.field(
				format!("{name} {}", i + 1),
				at,
				Control::Text(TextMode::Line),
				Value::Text(string(builder.data(), at, 32)),
				move |data, v| {
					let edit = data.edit(b"GOVT", id);
					edit[at..at + 32].copy_from_slice(&encode(v.text(), 32)?);
					let count = (0..4).take_while(|i| edit[120 + i * 64] != 0).count();
					put(edit, tail + 16, count as i32);
					Ok(())
				},
			);
		}
	}
	builder.hint(
		"Use consecutive titles. Leave the feminine form blank when the title applies to everyone.",
	);
	let n = number(builder.data(), 392) as usize;
	for (name, p) in [("Propaganda", 400), ("Resistance", 404)] {
		builder.group(format!("{name} modifiers"));
		for (i, s) in builder.catalog.choices(b"GOVT").into_iter().take(n) {
			builder.num(format!("{name} vs. {s}"), p + 12 * i as usize, -100..=100);
		}
	}
}
