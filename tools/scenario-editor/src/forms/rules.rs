use super::*;
use crate::catalog::race_head;
use crate::{
	catalog::{after, names},
	scenario::rules_tail,
};

pub(super) fn fields(builder: &mut Builder<'_>) {
	if builder.tag != b"RULE" {
		builder.group("Details");
		let (at, len) = names(builder.tag, builder.data());
		builder.text(
			if builder.tag == b"RACE" {
				"Country name"
			} else {
				"Name"
			},
			at,
			len,
		);
	}
	match builder.tag {
		b"RULE" => general(builder),
		b"RACE" => civilizations::civilization(builder),
		b"GOVT" => civilizations::government(builder),
		b"TECH" => advance(builder),
		b"BLDG" => building(builder),
		b"PRTO" => units::unit(builder),
		b"TERR" => terrain(builder),
		b"CTZN" => {
			builder.text("Plural name", 68, 32);
			builder.text("Civilopedia entry", 36, 32);
			builder.unique("Default citizen", 0);
			builder.reference("Required advance", 100, b"TECH");
			builder.group("Bonuses");
			for (i, s) in [
				"Luxuries",
				"Research",
				"Taxes",
				"Corruption reduction",
				"Construction",
			]
			.iter()
			.enumerate()
			{
				builder.num(*s, 104 + 4 * i, -10..=10);
			}
		}
		b"CULT" => {
			let id = builder.id;
			for (label, at) in [
				("Culture ratio · numerator", 76),
				("Culture ratio · denominator", 72),
			] {
				builder.field(
					label,
					at,
					Control::Number(1..=10),
					Value::Int(number(builder.data(), at)),
					move |data, v| {
						let edit = data.edit(b"CULT", id);
						put(edit, at, v.int());
						let percent = number(edit, 76) * 100 / number(edit, 72);
						put(edit, 68, percent);
						Ok(())
					},
				);
			}
			builder.hint(
				"A ratio of 3 to 1 means the other civilization has three times as much culture.",
			);
			builder.num("Successful propaganda (%)", 64, 0..=100);
			builder.num("Initial resistance (%)", 80, 0..=100);
			builder.num("Continued resistance (%)", 84, 0..=100);
		}
		b"DIFF" => {
			builder.num("Citizens born content", 64, 0..=255);
			builder.num("Citizens quelled by military", 116, 0..=255);
			builder.num("Attack bonus against barbarians (%)", 96, 0..=1000);
			builder.num("Optimal cities (%)", 104, 0..=1000);
			builder.num("Corruption (%)", 112, 0..=200);
			builder.group("AI bonuses");
			builder.num("Maximum government transition (turns)", 68, 0..=100);
			builder.num("Cost factor", 100, 1..=100);
			builder.num("AI to AI trade rate (%)", 108, 100..=1000);
			builder.num("Additional free support", 88, 0..=100);
			builder.num("Extra support per city", 92, 0..=100);
			builder.group("Additional AI starting units");
			for (i, s) in [
				"Defensive land units",
				"Offensive land units",
				"First starting unit",
				"Second starting unit",
			]
			.iter()
			.enumerate()
			{
				builder.num(*s, 72 + 4 * i, 0..=100);
			}
		}
		b"ERAS" => {
			builder.text("Civilopedia entry", 64, 32);
			builder.group("Researcher titles");
			let id = builder.id;
			for i in 0..5 {
				let at = 96 + 32 * i;
				let title = string(builder.data(), at, 32);
				builder.field(
					format!("Researcher {}", i + 1),
					at,
					Control::Text(TextMode::Line),
					Value::Text(title),
					move |data, v| {
						let edit = data.edit(b"ERAS", id);
						edit[at..at + 32].copy_from_slice(&encode(v.text(), 32)?);
						let count = (0..5).take_while(|i| edit[96 + 32 * i] != 0).count();
						put(edit, 256, count as i32);
						Ok(())
					},
				);
			}
			builder.hint("Fill the titles in order. The game picks one at random.");
		}
		b"ESPN" => {
			builder.text("Civilopedia entry", 192, 32);
			builder.text_mode("Description", 0, 128, TextMode::Paragraph);
			builder.num("Base cost", 228, 0..=1000);
			builder.group("Mission performed by");
			builder.flags(224, 0, &["Diplomats", "Spies"]);
		}
		b"EXPR" => {
			builder.num("Base hit points", 32, 1..=20);
			builder.num("Retreat bonus (%)", 36, 0..=100);
		}
		b"FLAV" => {
			builder.group("Civilization flavor affinity");
			let n = number(builder.data(), 260) as usize;
			for (i, s) in builder.catalog.choices(b"FLAV").into_iter().take(n) {
				builder.num(format!("{s} (%)"), 264 + 4 * i as usize, 0..=100);
				builder.keywords("advance building");
			}
		}
		b"GOOD" => {
			builder.text("Civilopedia entry", 24, 32);
			builder.preview(Preview::Pedia);
			builder.pick(
				"Resource type",
				56,
				options(0, &["Bonus", "Luxury", "Strategic"]),
			);
			builder.num("Icon", 68, 0..=65535);
			builder.preview(Preview::Icon(b"GOOD"));
			builder.reference("Required advance", 72, b"TECH");
			builder.group("Tile bonuses");
			builder.bonuses(76, "");
			if !crate::links::category::trades(builder.data()) {
				return;
			}
			builder.group("Strategic and luxury resources");
			builder.num("Appearance ratio", 60, 0..=900);
			builder.hint("160 gives roughly two deposits per player in an eight-player game.");
			builder.num("Disappearance chance (1 in…)", 64, 0..=10000);
			builder.hint("Zero keeps deposits from disappearing.");
		}
		b"TFRM" => {
			builder.text("Civilopedia entry", 32, 32);
			builder.text("Order", 80, 32);
			builder.num("Turns to complete", 64, 1..=1000);
			builder.reference("Required advance", 68, b"TECH");
			builder.resources(72, 2);
		}
		b"WSIZ" => {
			builder.num("Width", 76, 16..=362);
			builder.num("Height", 64, 16..=362);
			builder.hint(
				"Width and height must be even. Each row has half as many tiles as the width.",
			);
			builder.num("Player slots", 72, 1..=31);
			builder.num("Distance between civilizations", 68, 1..=362);
			builder.num("Optimal number of cities", 0, 1..=1000);
			builder.num("Technology rate", 4, 0..=1000);
		}
		_ => unreachable!(),
	}
	if builder.catalog.data.has(b"XCIV") {
		artwork(builder);
	}
}

fn general(builder: &mut Builder<'_>) {
	let tail = rules_tail(builder.data());
	let extra_rules = after(builder.data(), tail + 160, 64);
	builder.group("Movement and units");
	builder.num("Road movement rate", tail + 116, 1..=1000);
	builder.num("Forest value in shields", tail + 44, 0..=1000);
	builder.num("Cities to support an army", tail + 12, 1..=1000);
	builder.num("Intercept air missions (%)", tail + 80, 0..=100);
	builder.num("Intercept stealth missions (%)", tail + 84, 0..=100);
	builder.group("Economy");
	builder.num("Starting treasury", tail + 88, 0..=1000000);
	builder.num("Food per citizen", tail + 96, 1..=100);
	builder.num("Upgrade cost per shield", extra_rules + 28, 0..=1000);
	builder.num("Wealth · shields per gold", tail + 24, 1..=1000);
	builder.num("Hurry · gold per shield", tail + 48, 1..=1000);
	builder.num("Hurry · shields per citizen", tail + 52, 1..=1000);
	builder.reference("Default money resource", tail + 76, b"GOOD");
	builder.group("Citizen mood");
	builder.num("Riot chance (%)", tail + 16, 0..=100);
	builder.num("We Love the King minimum population", tail + 128, 0..=1000);
	builder.num("Citizens per happy face", tail + 32, 1..=1000);
	builder.num("Turns of unhappiness per sacrifice", tail + 104, 0..=1000);
	builder.num("Turns of unhappiness per draft", tail + 20, 0..=1000);
	builder.group("Technology and golden ages");
	builder.num("Future tech cost", extra_rules + 8, 0..=1000);
	builder.num("Minimum research time", extra_rules + 20, 1..=1000);
	builder.num("Maximum research time", extra_rules + 16, 1..=1000);
	builder.num("Golden age duration", extra_rules + 12, 0..=100);
	builder.group("City sizes");
	for i in 0..3 {
		builder.text(format!("Level {} name", i + 1), 32 * i, 32);
		if i < 2 {
			builder.num(
				format!("Level {} maximum size", i + 1),
				tail + 144 + 4 * i,
				0..=1000,
			);
		}
	}
	builder.group("Cultural borders");
	builder.names("Cultural levels", tail + 160, 64, 1..=32);
	builder.num("Level multiplier", extra_rules, 1..=1000000);
	builder.num("Border factor", extra_rules + 4, 1..=100);
	builder.group("Defense bonuses");
	for (label, p) in [
		("Town", 132),
		("City", 136),
		("Metropolis", 140),
		("Fortress", 28),
		("River", 100),
		("Fortifications", 156),
		("Citizen", 72),
		("Building", 68),
	] {
		builder.num(label, tail + p, 0..=1000);
	}
	builder.group("Default units");
	for (label, at, class) in crate::links::category::default_units(builder.data()) {
		builder.filtered_reference(label, at, b"PRTO", |_, r| {
			class.is_none_or(|c| number(r, 152) == c)
		});
	}
	builder.group("Artificial intelligence");
	builder.pick(
		"Default difficulty",
		tail + 56,
		builder.catalog.choices(b"DIFF"),
	);
	builder.group("Spaceship");
	builder.field(
		SHIP_PARTS,
		96,
		Control::Number(0..=100),
		Value::Int(number(builder.data(), 96)),
		|data, v| {
			crate::links::resize_parts(data, v.int());
			Ok(())
		},
	);
	builder.hint("Apply to update the part list. New parts need zero copies until you set a quantity. Zero different parts disables the space race.");
	for i in 0..number(builder.data(), 96) as usize {
		builder.num(format!("Part {} needed", i + 1), 100 + 4 * i, 0..=100);
	}
}

fn advance(builder: &mut Builder<'_>) {
	builder.text("Civilopedia entry", 32, 32);
	builder.preview(Preview::Pedia);
	builder.num("Cost", 64, 0..=1000);
	builder.reference("Era", 68, b"ERAS");
	builder.flavors(104);
	builder.group("Research tree");
	builder.num("X position", 76, -5000..=5000);
	builder.num("Y position", 80, -5000..=5000);
	builder.dependencies((0..4).map(|i| (format!("Prerequisite {}", i + 1), 84 + 4 * i)));
	builder.hint("Prerequisites must be in the same era or have no era. Advances that already depend on this one are excluded.");
	builder.group("Effects");
	builder.flags(
		100,
		0,
		&[
			"Enables diplomats",
			"Irrigation without fresh water",
			"Enables bridges",
			"Stops disease on flood plains",
			"Allows conscription",
			"Enables mobilization",
			"Enables recycling",
			"Enables precision bombing",
			"Mutual protection pacts",
			"Right of passage treaties",
			"Military alliances",
			"Trade embargoes",
			"Doubles wealth production",
			"Trade over sea",
			"Trade over ocean",
			"Map trading",
			"Communication trading",
			"Optional for era advancement",
			"Doubles worker rate",
			"Cannot be traded",
			"Permits sacrifices",
			"Bonus advance",
			"Reveal map",
		],
	);
}

fn terrain(builder: &mut Builder<'_>) {
	let (h, _) = names(b"TERR", builder.data());
	let id = builder.id;
	builder.text("Civilopedia entry", h + 32, 32);
	use civ3_game::biq::worker_job::TerraformImprovement as Job;
	builder.filtered_reference("Worker job", h + 96, b"TFRM", |id, _| {
		matches!(
			id,
			Job::PLANT_FOREST | Job::CLEAR_FOREST | Job::CLEAR_WETLANDS
		)
	});
	let mut effects = options(-1, &["None"]);
	effects.extend(builder.catalog.choices(b"TERR"));
	effects.push((14, "Return to base terrain".into()));
	builder.pick("Pollution effect", h + 100, effects);
	let count = number(builder.data(), 0) as usize;
	let choices: Choices = builder
		.catalog
		.choices(b"GOOD")
		.into_iter()
		.take(count)
		.collect();
	let allowed = choices
		.iter()
		.map(|p| p.0 as usize)
		.filter(|i| builder.data()[4 + i / 8] & (1 << (i % 8)) != 0)
		.map(|i| i as i32)
		.collect();
	builder.field(
		"Possible resources",
		0,
		Control::Many(choices),
		Value::List(allowed),
		move |data, v| {
			let edit = data.edit(b"TERR", id);
			for i in 0..count {
				let bit = 1 << (i % 8);
				if v.list().contains(&(i as i32)) {
					edit[4 + i / 8] |= bit;
				} else {
					edit[4 + i / 8] &= !bit;
				}
			}
			Ok(())
		},
	);
	builder.group("Tile values");
	builder.bonuses(h + 84, "");
	builder.num("Movement cost", h + 80, 0..=1000);
	builder.num("Defense bonus (%)", h + 76, -100..=1000);
	builder.group("Terraform bonuses");
	builder.num("Irrigation · food", h + 64, 0..=25);
	builder.num("Mining · shields", h + 68, 0..=25);
	builder.num("Road · commerce", h + 72, 0..=25);
	builder.group("Allowed improvements");
	for (i, s) in [
		(104, "Cities"),
		(105, "Colonies"),
		(108, "Airfields"),
		(109, "Forts"),
		(110, "Outposts"),
		(111, "Radar towers"),
	] {
		builder.byte(s, h + i);
	}
	builder.group("Movement and disease");
	for (i, label) in ["Impassable", "Impassable by wheeled units"]
		.iter()
		.enumerate()
	{
		let mask = 1 << i;
		let old = number(builder.data(), h + 217);
		builder.field(
			*label,
			h + 217,
			Control::Check,
			Value::Int((old & mask != 0) as i32),
			move |data, v| {
				let edit = data.edit(b"TERR", id);
				edit[h + 106 + i] = v.int() as u8;
				let flags = number(edit, h + 217);
				put(edit, h + 217, (flags & !mask) | (v.int() << i));
				Ok(())
			},
		);
	}
	builder.flags(h + 217, 2, &["Causes disease", "Cured by Sanitation"]);
	builder.num("Disease strength", h + 221, 0..=100);
	if builder.data()[h + 116] != 0 {
		builder.group("Landmark terrain");
		builder.text("Landmark name", h + 149, 32);
		builder.text("Landmark Civilopedia entry", h + 181, 32);
		builder.bonuses(h + 117, "Landmark · ");
		builder.num("Landmark movement cost", h + 141, 0..=1000);
		builder.num("Landmark defense bonus (%)", h + 145, -100..=1000);
		builder.num("Landmark irrigation · food", h + 129, 0..=25);
		builder.field(
			"Landmark mining · shields",
			h + 133,
			Control::Number(0..=25),
			Value::Int(number(builder.data(), h + 133)),
			move |data, v| {
				let edit = data.edit(b"TERR", id);
				put(edit, h + 133, v.int());
				put(edit, h + 213, v.int());
				Ok(())
			},
		);
		builder.num("Landmark road · commerce", h + 137, 0..=25);
	}
}

fn building(builder: &mut Builder<'_>) {
	let id = builder.id;
	builder.text("Civilopedia entry", 96, 32);
	builder.preview(Preview::Pedia);
	builder.field(
		"Category",
		236,
		Control::Pick(options(0, &["Improvement", "Great wonder", "Small wonder"])),
		Value::Int((number(builder.data(), 236) >> 2) & 3),
		move |data, v| {
			crate::links::category::Category::Building.apply(data, id, v.int())?;
			Ok(())
		},
	);
	builder.hint(
		"Choose Great wonder to grant buildings in other cities or double a building’s happiness.",
	);
	builder.num("Cost (tens of shields)", 144, 0..=1000);
	builder.num("Maintenance", 168, 0..=100);
	builder.num("Culture", 148, -100..=100);
	builder.num("Production", 204, 0..=100);
	builder.num("Pollution", 200, -100..=100);
	let mut parts = options(-1, &["None"]);
	let rule = builder.catalog.source(b"RULE").row(b"RULE", 0);
	parts.extend((0..number(rule, 96)).map(|i| (i, format!("Part {}", i + 1))));
	builder.field(
		"Spaceship part",
		212,
		Control::Pick(parts),
		Value::Int(number(builder.data(), 212)),
		move |data, v| {
			crate::links::category::Category::Part.apply(data, id, v.int())?;
			Ok(())
		},
	);
	builder.hint(
		"Create parts and set quantities in General settings. Only improvements can be spaceship parts.",
	);
	builder.flavors(252);
	builder.group("Requirements");
	builder.reference("Required advance", 216, b"TECH");
	builder.dependencies([("Required building".into(), 140)]);
	builder.num("Buildings required", 188, 1..=25);
	builder.num("Armies required", 248, 0..=50);
	builder.reference("Required government", 208, b"GOVT");
	builder.resources(224, 2);
	builder.flag("Resources must be within city radius", 232, 1 << 31);
	builder.flag("Coastal installation", 236, 1);
	builder.flags(232, 14, &["Must be near water", "Must be near a river"]);
	builder.flags(
		240,
		10,
		&[
			"Requires a victorious army",
			"Requires an elite naval victory",
		],
	);
	builder.group("Happy and unhappy faces");
	builder.num("Happy", 176, 0..=255);
	builder.num("Unhappy", 184, 0..=255);
	builder.num("Happy in all cities", 172, 0..=255);
	builder.num("Unhappy in all cities", 180, 0..=255);
	builder.flag("Mood effects limited to this continent", 236, 1 << 4);
	builder.group("Combat");
	for (label, p) in [
		("Bombard defense", 152),
		("Defense bonus", 160),
		("Naval defense", 164),
		("Naval bombard defense", 156),
		("Air power", 192),
		("Naval power", 196),
	] {
		builder.num(label, p, 0..=1000);
		if p == 152 {
			builder.hint("A positive value gives towns with this building walls on the map.");
		}
	}
	builder.group("Civilization traits");
	builder.flag("Militaristic", 236, 2);
	builder.flags(
		236,
		5,
		&[
			"Scientific",
			"Commercial",
			"Expansionist",
			"Religious",
			"Industrious",
			"Agricultural",
			"Seafaring",
		],
	);
	builder.group("Unit production");
	builder.flag("Produces units", 232, 1 << 30);
	builder.reference("Unit produced", 260, b"PRTO");
	builder.num("Turns between units", 264, 1..=100);
	builder.group("Improvement effects");
	builder.field(
		"Center of empire",
		232,
		Control::Check,
		Value::Int(number(builder.data(), 232) & 1),
		move |data, v| {
			ensure!(v.int() != 0, "Choose a different center of empire first.");
			crate::records::set_palace(data, id)
		},
	);
	builder.hint("Selecting this building makes it the palace in existing capitals.");
	builder.flags(
		232,
		1,
		&[
			"Veteran ground units",
			"+50% research",
			"+50% luxury output",
			"+50% tax output",
			"Removes population pollution",
			"Reduces building pollution",
			"Resists propaganda",
			"Reduces city corruption",
			"Doubles city growth rate",
			"Increases luxury trade",
			"Allows level 2 cities",
			"Allows level 3 cities",
			"Replaces other improvements with this effect",
		],
	);
	builder.flags(
		232,
		16,
		&[
			"Can explode or melt down",
			"Veteran sea units",
			"Veteran air units",
			"Capitalization",
			"Allows water trade",
			"Allows air trade",
			"Reduces war weariness",
			"More shields in water",
			"More food in water",
			"More commerce in water",
			"Charm barrier",
			"Stealth attack barrier",
			"Acts as general telepad",
			"Doubles sacrifice",
		],
	);
	builder.flag("Tourist attraction", 244, 1 << 17);
	builder.group("Obsolescence");
	builder.reference("Obsolete with", 220, b"TECH");
	if number(builder.data(), 236) & 12 == 4 {
		builder.group("Great wonder benefits");
		for (at, label) in crate::links::category::WONDER_LINKS {
			builder.reference(label, at, b"BLDG");
		}
	}
	builder.group("Wonder effects");
	builder.flags(
		244,
		0,
		&[
			"Safe sea travel",
			"Gain advances owned by two civilizations",
			"Double combat strength against barbarians",
			"+1 ship movement",
			"Doubles research output",
			"+1 trade in each trade-producing tile",
			"Halves unit upgrade costs",
			"Pays trade installation maintenance",
			"Allows nuclear weapons",
			"City growth adds two citizens",
			"Two free advances",
			"Reduces war weariness in all cities",
			"Doubles city defenses",
			"Allows diplomatic victory",
			"+2 ship movement",
		],
	);
	builder.flag("Increased army value", 244, 1 << 16);
	builder.group("More wonder effects");
	builder.flags(
		240,
		0,
		&[
			"Increases chance of leaders",
			"Build armies without a leader",
			"Build larger armies",
			"Treasury earns 5% interest",
			"Build spaceship parts",
			"Reduces empire corruption",
			"Reduces missile success by 75%",
			"Allows spy missions",
			"Allows healing in enemy territory",
		],
	);
}

fn artwork(builder: &mut Builder<'_>) {
	use crate::roster;
	use civ3_io::cp1252;
	if builder.tag == b"RULE" {
		builder.group("Embedded artwork");
		let text = cp1252::to_utf8(roster::icon_text(builder.catalog.data)).replace("\r\n", "\n");
		builder.field(
			"Additional PediaIcons entries",
			0,
			Control::Text(TextMode::Lines),
			Value::Text(text),
			|data, v| {
				let text = v.text();
				let x = data.edit(b"XCIV", 0);
				let start = after(x, 8, 4);
				let text = if x[start..].windows(2).any(|p| p == b"\r\n") {
					text.replace('\n', "\r\n")
				} else {
					text.to_string()
				};
				let mut raw = encode(&text, text.chars().count() + 1)?;
				raw.pop();
				x.splice(start.., raw);
				Ok(())
			},
		);
		builder.hint("Use PediaIcons.txt format. These entries supply missing pictures and animation folders only in this scenario.");
		return;
	}
	let (at, files): (_, &[(&str, &str, usize)]) = match builder.tag {
		b"RACE" => (race_head(builder.data()) + 56, roster::PORTRAITS),
		b"PRTO" => (36, roster::UNIT_ART),
		_ => return,
	};
	let pedia = string(builder.data(), at, 32);
	let (tag, id) = (builder.tag, builder.id);
	builder.group("Embedded artwork");
	for &(label, prefix, line) in files {
		let key = format!("{prefix}{pedia}");
		let bytes: Vec<_> = key.chars().filter_map(cp1252::from_unicode).collect();
		let value = roster::icon(builder.catalog.data, &bytes, line);
		builder.field(
			label,
			0,
			Control::Text(TextMode::Line),
			Value::Text(value),
			move |data, v| {
				let row = data.row(tag, id);
				let at = if tag == b"RACE" {
					race_head(row) + 56
				} else {
					36
				};
				let key = civ3_base::text::cstr::view(&row[at..at + 32]);
				ensure!(!key.is_empty(), "Choose a Civilopedia entry first.");
				roster::set_icon(data, &[prefix.as_bytes(), key].concat(), line, v.text())
			},
		);
		builder.preview(Preview::Embedded(prefix, line));
		if prefix.is_empty() && line == 0 || prefix == "ANIMNAME_" {
			builder.hint("Enter paths relative to the scenario. A shared Civilopedia entry uses the same artwork. To fill empty paths from another entry, use a new key. Installed artwork takes priority.");
		}
	}
}
