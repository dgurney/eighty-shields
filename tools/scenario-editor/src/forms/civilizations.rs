use super::setup::colors;
use super::*;
use crate::catalog::{self, after, race_head};

fn diplomacy(defaults: &Biq, id: usize) -> Choices {
	let mut groups = Vec::new();
	for (i, row) in defaults.rows(b"RACE").iter().enumerate().skip(1) {
		groups.push((
			crate::roster::dialogue(row, i),
			catalog::record_name(b"RACE", i, row),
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

pub(super) fn civilization(f: &mut Builder<'_>) {
	let h = race_head(f.data());
	let t = h + 2288;
	f.text("Noun", h + 168, 40);
	f.text("Adjective", h + 88, 40);
	f.pick("Plurality", t + 68, options(0, &["Singular", "Plural"]));
	f.pick(
		"Gender",
		t + 8,
		options(0, &["Masculine", "Feminine", "Neuter"]),
	);
	f.text("Civilopedia entry", h + 56, 32);
	f.preview(Preview::Pedia);
	f.pick(
		"Diplomacy text",
		t + 84,
		diplomacy(f.catalog.defaults, f.id),
	);
	f.hint("Automatic follows the civilization’s position. Names refer to the installed rules. For custom diplomacy.txt files, match the dialogue group number.");
	f.pick("Default color", t + 28, colors());
	f.preview(Preview::Team);
	f.pick("Alternate color", t + 32, colors());
	f.preview(Preview::Team);
	if f.id == 0 {
		f.group("Barbarians");
		f.names("Tribe names", 0, 24, 76..=76);
		f.hint("Keep 76 tribe names, one per line. Barbarian camps refer to them by position.");
		return;
	}
	f.pick(
		"Culture group",
		t,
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
	f.group("Leader and personality");
	f.text("Leader name", h, 32);
	f.text("Title", h + 32, 24);
	f.pick("Leader gender", t + 4, options(0, &["Male", "Female"]));
	f.reference("King unit", t + 72, b"PRTO");
	f.reference("Favorite government", t + 24, b"GOVT");
	f.reference("Shunned government", t + 20, b"GOVT");
	f.pick(
		"Aggression",
		t + 12,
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
	f.group("Names");
	f.names("City names", 0, 24, 1..=10000);
	f.names("Military leaders", after(f.data(), 0, 24), 32, 0..=10000);
	if t + 92 <= f.data().len() {
		f.names("Scientific leaders", t + 88, 32, 0..=10000);
	}
	f.group("Traits and advances");
	f.flags(
		t + 52,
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
	f.flavors(t + 76);
	for i in 0..4 {
		f.reference(format!("Free advance {}", i + 1), t + 36 + 4 * i, b"TECH");
	}
	f.group("Governor");
	f.flags(
		t + 56,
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
	f.mask("Build often", t + 64, priorities.clone());
	f.mask("Never build", t + 60, priorities);
	f.group("Leader animations");
	for (i, era) in f.catalog.choices(b"ERAS").into_iter().take(4) {
		f.text(format!("{era} · forward"), h + 208 + i as usize * 260, 260);
		f.preview(Preview::Animation(i as usize));
		f.text(format!("{era} · reverse"), h + 1248 + i as usize * 260, 260);
		f.preview(Preview::Animation(i as usize + 4));
	}
}

pub(super) fn government(f: &mut Builder<'_>) {
	let t = after(f.data(), 392, 12);
	f.text("Civilopedia entry", 88, 32);
	f.reference("Required advance", t + 20, b"TECH");
	f.unique("Default government", 0);
	f.unique("Transition government", 4);
	f.check("Requires maintenance", 8);
	f.check("Standard tile penalty", 16);
	f.check("Standard trade bonus", 20);
	f.check("Xenophobic", t + 68);
	f.check("Forced resettlement", t + 72);
	f.group("Policies");
	f.pick(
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
	f.pick(
		"Hurry production",
		t,
		options(0, &["Cannot hurry", "Forced labor", "Paid labor"]),
	);
	f.pick(
		"War weariness",
		t + 64,
		options(0, &["None", "Low", "High"]),
	);
	f.num("Rate cap", t + 24, 5..=10);
	f.hint("Each step allows an additional 10% of income for science or luxuries.");
	f.num("Worker rate", t + 28, 1..=20);
	f.hint("2 is normal speed. Each step adds 50% of the base work rate.");
	f.num("Assimilation chance (%)", t + 4, 0..=100);
	f.num("Draft limit", t + 8, 0..=255);
	f.num("Military police limit", t + 12, 0..=100);
	f.group("Unit support");
	f.num("Cost per unit", t + 60, 0..=1000);
	f.num("Free units", t + 44, -1..=1000);
	f.hint("Enter −1 to support all units for free.");
	for (i, name) in ["town", "city", "metropolis"].iter().enumerate() {
		f.num(format!("Free units per {name}"), t + 48 + 4 * i, -100..=100);
	}
	f.group("Espionage");
	f.pick("Diplomat experience", 384, f.catalog.choices(b"EXPR"));
	f.pick("Spy experience", 388, f.catalog.choices(b"EXPR"));
	f.reference("Immune to", 380, b"ESPN");
	f.group("Ruler titles");
	let id = f.id;
	for i in 0..4 {
		for (k, name) in ["Title", "Feminine form"].iter().enumerate() {
			let at = 120 + i * 64 + k * 32;
			f.field(
				format!("{name} {}", i + 1),
				at,
				Control::Text(TextMode::Line),
				Value::Text(string(f.data(), at, 32)),
				move |data, v| {
					let r = data.edit(b"GOVT", id);
					r[at..at + 32].copy_from_slice(&encode(v.text(), 32)?);
					let count = (0..4).take_while(|i| r[120 + i * 64] != 0).count();
					put(r, t + 16, count as i32);
					Ok(())
				},
			);
		}
	}
	f.hint(
		"Use consecutive titles. Leave the feminine form blank when the title applies to everyone.",
	);
	let n = number(f.data(), 392) as usize;
	for (name, p) in [("Propaganda", 400), ("Resistance", 404)] {
		f.group(format!("{name} modifiers"));
		for (i, s) in f.catalog.choices(b"GOVT").into_iter().take(n) {
			f.num(format!("{name} vs. {s}"), p + 12 * i as usize, -100..=100);
		}
	}
}
