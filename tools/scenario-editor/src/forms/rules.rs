use super::*;
use crate::catalog::race_head;
use crate::{
	catalog::{after, names},
	scenario::rules_tail,
};

pub(super) fn fields(f: &mut Builder<'_>) {
	if f.tag != b"RULE" {
		f.group("Details");
		let (at, len) = names(f.tag, f.data());
		f.text(
			if f.tag == b"RACE" {
				"Country name"
			} else {
				"Name"
			},
			at,
			len,
		);
	}
	match f.tag {
		b"RULE" => general(f),
		b"RACE" => civilizations::civilization(f),
		b"GOVT" => civilizations::government(f),
		b"TECH" => advance(f),
		b"BLDG" => building(f),
		b"PRTO" => units::unit(f),
		b"TERR" => terrain(f),
		b"CTZN" => {
			f.text("Plural name", 68, 32);
			f.text("Civilopedia entry", 36, 32);
			f.unique("Default citizen", 0);
			f.reference("Required advance", 100, b"TECH");
			f.group("Bonuses");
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
				f.num(*s, 104 + 4 * i, -10..=10);
			}
		}
		b"CULT" => {
			let id = f.id;
			for (label, at) in [
				("Culture ratio · numerator", 76),
				("Culture ratio · denominator", 72),
			] {
				f.field(
					label,
					at,
					Control::Number(1..=10),
					Value::Int(number(f.data(), at)),
					move |data, v| {
						let r = data.edit(b"CULT", id);
						put(r, at, v.int());
						let percent = number(r, 76) * 100 / number(r, 72);
						put(r, 68, percent);
						Ok(())
					},
				);
			}
			f.hint(
				"A ratio of 3 to 1 means the other civilization has three times as much culture.",
			);
			f.num("Successful propaganda (%)", 64, 0..=100);
			f.num("Initial resistance (%)", 80, 0..=100);
			f.num("Continued resistance (%)", 84, 0..=100);
		}
		b"DIFF" => {
			f.num("Citizens born content", 64, 0..=255);
			f.num("Citizens quelled by military", 116, 0..=255);
			f.num("Attack bonus against barbarians (%)", 96, 0..=1000);
			f.num("Optimal cities (%)", 104, 0..=1000);
			f.num("Corruption (%)", 112, 0..=200);
			f.group("AI bonuses");
			f.num("Maximum government transition (turns)", 68, 0..=100);
			f.num("Cost factor", 100, 1..=100);
			f.num("AI to AI trade rate (%)", 108, 100..=1000);
			f.num("Additional free support", 88, 0..=100);
			f.num("Extra support per city", 92, 0..=100);
			f.group("Additional AI starting units");
			for (i, s) in [
				"Defensive land units",
				"Offensive land units",
				"First starting unit",
				"Second starting unit",
			]
			.iter()
			.enumerate()
			{
				f.num(*s, 72 + 4 * i, 0..=100);
			}
		}
		b"ERAS" => {
			f.text("Civilopedia entry", 64, 32);
			f.group("Researcher titles");
			let id = f.id;
			for i in 0..5 {
				let at = 96 + 32 * i;
				let title = string(f.data(), at, 32);
				f.field(
					format!("Researcher {}", i + 1),
					at,
					Control::Text(TextMode::Line),
					Value::Text(title),
					move |data, v| {
						let r = data.edit(b"ERAS", id);
						r[at..at + 32].copy_from_slice(&encode(v.text(), 32)?);
						let count = (0..5).take_while(|i| r[96 + 32 * i] != 0).count();
						put(r, 256, count as i32);
						Ok(())
					},
				);
			}
			f.hint("Fill the titles in order. The game picks one at random.");
		}
		b"ESPN" => {
			f.text("Civilopedia entry", 192, 32);
			f.text_mode("Description", 0, 128, TextMode::Paragraph);
			f.num("Base cost", 228, 0..=1000);
			f.group("Mission performed by");
			f.flags(224, 0, &["Diplomats", "Spies"]);
		}
		b"EXPR" => {
			f.num("Base hit points", 32, 1..=20);
			f.num("Retreat bonus (%)", 36, 0..=100);
		}
		b"FLAV" => {
			f.group("Civilization flavor affinity");
			let n = number(f.data(), 260) as usize;
			for (i, s) in f.catalog.choices(b"FLAV").into_iter().take(n) {
				f.num(format!("{s} (%)"), 264 + 4 * i as usize, 0..=100);
				f.keywords("advance building");
			}
		}
		b"GOOD" => {
			f.text("Civilopedia entry", 24, 32);
			f.preview(Preview::Pedia);
			f.pick(
				"Resource type",
				56,
				options(0, &["Bonus", "Luxury", "Strategic"]),
			);
			f.num("Icon", 68, 0..=65535);
			f.preview(Preview::Icon(b"GOOD"));
			f.reference("Required advance", 72, b"TECH");
			f.group("Tile bonuses");
			f.bonuses(76, "");
			if !crate::links::category::trades(f.data()) {
				return;
			}
			f.group("Strategic and luxury resources");
			f.num("Appearance ratio", 60, 0..=900);
			f.hint("160 gives roughly two deposits per player in an eight-player game.");
			f.num("Disappearance chance (1 in…)", 64, 0..=10000);
			f.hint("Zero keeps deposits from disappearing.");
		}
		b"TFRM" => {
			f.text("Civilopedia entry", 32, 32);
			f.text("Order", 80, 32);
			f.num("Turns to complete", 64, 1..=1000);
			f.reference("Required advance", 68, b"TECH");
			f.resources(72, 2);
		}
		b"WSIZ" => {
			f.num("Width", 76, 16..=362);
			f.num("Height", 64, 16..=362);
			f.hint("Width and height must be even. Each row has half as many tiles as the width.");
			f.num("Player slots", 72, 1..=31);
			f.num("Distance between civilizations", 68, 1..=362);
			f.num("Optimal number of cities", 0, 1..=1000);
			f.num("Technology rate", 4, 0..=1000);
		}
		_ => unreachable!(),
	}
	if f.catalog.data.has(b"XCIV") {
		artwork(f);
	}
}

fn general(f: &mut Builder<'_>) {
	let t = rules_tail(f.data());
	let u = after(f.data(), t + 160, 64);
	f.group("Movement and units");
	f.num("Road movement rate", t + 116, 1..=1000);
	f.num("Forest value in shields", t + 44, 0..=1000);
	f.num("Cities to support an army", t + 12, 1..=1000);
	f.num("Intercept air missions (%)", t + 80, 0..=100);
	f.num("Intercept stealth missions (%)", t + 84, 0..=100);
	f.group("Economy");
	f.num("Starting treasury", t + 88, 0..=1000000);
	f.num("Food per citizen", t + 96, 1..=100);
	f.num("Upgrade cost per shield", u + 28, 0..=1000);
	f.num("Wealth · shields per gold", t + 24, 1..=1000);
	f.num("Hurry · gold per shield", t + 48, 1..=1000);
	f.num("Hurry · shields per citizen", t + 52, 1..=1000);
	f.reference("Default money resource", t + 76, b"GOOD");
	f.group("Citizen mood");
	f.num("Riot chance (%)", t + 16, 0..=100);
	f.num("We Love the King minimum population", t + 128, 0..=1000);
	f.num("Citizens per happy face", t + 32, 1..=1000);
	f.num("Turns of unhappiness per sacrifice", t + 104, 0..=1000);
	f.num("Turns of unhappiness per draft", t + 20, 0..=1000);
	f.group("Technology and golden ages");
	f.num("Future tech cost", u + 8, 0..=1000);
	f.num("Minimum research time", u + 20, 1..=1000);
	f.num("Maximum research time", u + 16, 1..=1000);
	f.num("Golden age duration", u + 12, 0..=100);
	f.group("City sizes");
	for i in 0..3 {
		f.text(format!("Level {} name", i + 1), 32 * i, 32);
		if i < 2 {
			f.num(
				format!("Level {} maximum size", i + 1),
				t + 144 + 4 * i,
				0..=1000,
			);
		}
	}
	f.group("Cultural borders");
	f.names("Cultural levels", t + 160, 64, 1..=32);
	f.num("Level multiplier", u, 1..=1000000);
	f.num("Border factor", u + 4, 1..=100);
	f.group("Defense bonuses");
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
		f.num(label, t + p, 0..=1000);
	}
	f.group("Default units");
	for (label, at, class) in crate::links::category::default_units(f.data()) {
		f.filtered_reference(label, at, b"PRTO", |_, r| {
			class.is_none_or(|c| number(r, 152) == c)
		});
	}
	f.group("Artificial intelligence");
	f.pick("Default difficulty", t + 56, f.catalog.choices(b"DIFF"));
	f.group("Spaceship");
	f.field(
		SHIP_PARTS,
		96,
		Control::Number(0..=100),
		Value::Int(number(f.data(), 96)),
		|data, v| {
			crate::links::resize_parts(data, v.int());
			Ok(())
		},
	);
	f.hint("Apply to update the part list. New parts need zero copies until you set a quantity. Zero different parts disables the space race.");
	for i in 0..number(f.data(), 96) as usize {
		f.num(format!("Part {} needed", i + 1), 100 + 4 * i, 0..=100);
	}
}

fn advance(f: &mut Builder<'_>) {
	f.text("Civilopedia entry", 32, 32);
	f.preview(Preview::Pedia);
	f.num("Cost", 64, 0..=1000);
	f.reference("Era", 68, b"ERAS");
	f.flavors(104);
	f.group("Research tree");
	f.num("X position", 76, -5000..=5000);
	f.num("Y position", 80, -5000..=5000);
	f.dependencies((0..4).map(|i| (format!("Prerequisite {}", i + 1), 84 + 4 * i)));
	f.hint("Prerequisites must be in the same era or have no era. Advances that already depend on this one are excluded.");
	f.group("Effects");
	f.flags(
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

fn terrain(f: &mut Builder<'_>) {
	let (h, _) = names(b"TERR", f.data());
	let id = f.id;
	f.text("Civilopedia entry", h + 32, 32);
	use civ3_game::biq::worker_job::TerraformImprovement as Job;
	f.filtered_reference("Worker job", h + 96, b"TFRM", |id, _| {
		matches!(
			id,
			Job::PLANT_FOREST | Job::CLEAR_FOREST | Job::CLEAR_WETLANDS
		)
	});
	let mut effects = options(-1, &["None"]);
	effects.extend(f.catalog.choices(b"TERR"));
	effects.push((14, "Return to base terrain".into()));
	f.pick("Pollution effect", h + 100, effects);
	let count = number(f.data(), 0) as usize;
	let choices: Choices = f.catalog.choices(b"GOOD").into_iter().take(count).collect();
	let allowed = choices
		.iter()
		.map(|p| p.0 as usize)
		.filter(|i| f.data()[4 + i / 8] & (1 << (i % 8)) != 0)
		.map(|i| i as i32)
		.collect();
	f.field(
		"Possible resources",
		0,
		Control::Many(choices),
		Value::List(allowed),
		move |data, v| {
			let r = data.edit(b"TERR", id);
			for i in 0..count {
				let bit = 1 << (i % 8);
				if v.list().contains(&(i as i32)) {
					r[4 + i / 8] |= bit;
				} else {
					r[4 + i / 8] &= !bit;
				}
			}
			Ok(())
		},
	);
	f.group("Tile values");
	f.bonuses(h + 84, "");
	f.num("Movement cost", h + 80, 0..=1000);
	f.num("Defense bonus (%)", h + 76, -100..=1000);
	f.group("Terraform bonuses");
	f.num("Irrigation · food", h + 64, 0..=25);
	f.num("Mining · shields", h + 68, 0..=25);
	f.num("Road · commerce", h + 72, 0..=25);
	f.group("Allowed improvements");
	for (i, s) in [
		(104, "Cities"),
		(105, "Colonies"),
		(108, "Airfields"),
		(109, "Forts"),
		(110, "Outposts"),
		(111, "Radar towers"),
	] {
		f.byte(s, h + i);
	}
	f.group("Movement and disease");
	for (i, label) in ["Impassable", "Impassable by wheeled units"]
		.iter()
		.enumerate()
	{
		let mask = 1 << i;
		let old = number(f.data(), h + 217);
		f.field(
			*label,
			h + 217,
			Control::Check,
			Value::Int((old & mask != 0) as i32),
			move |data, v| {
				let r = data.edit(b"TERR", id);
				r[h + 106 + i] = v.int() as u8;
				let flags = number(r, h + 217);
				put(r, h + 217, (flags & !mask) | (v.int() << i));
				Ok(())
			},
		);
	}
	f.flags(h + 217, 2, &["Causes disease", "Cured by Sanitation"]);
	f.num("Disease strength", h + 221, 0..=100);
	if f.data()[h + 116] != 0 {
		f.group("Landmark terrain");
		f.text("Landmark name", h + 149, 32);
		f.text("Landmark Civilopedia entry", h + 181, 32);
		f.bonuses(h + 117, "Landmark · ");
		f.num("Landmark movement cost", h + 141, 0..=1000);
		f.num("Landmark defense bonus (%)", h + 145, -100..=1000);
		f.num("Landmark irrigation · food", h + 129, 0..=25);
		f.field(
			"Landmark mining · shields",
			h + 133,
			Control::Number(0..=25),
			Value::Int(number(f.data(), h + 133)),
			move |data, v| {
				let r = data.edit(b"TERR", id);
				put(r, h + 133, v.int());
				put(r, h + 213, v.int());
				Ok(())
			},
		);
		f.num("Landmark road · commerce", h + 137, 0..=25);
	}
}

fn building(f: &mut Builder<'_>) {
	let id = f.id;
	f.text("Civilopedia entry", 96, 32);
	f.preview(Preview::Pedia);
	f.field(
		"Category",
		236,
		Control::Pick(options(0, &["Improvement", "Great wonder", "Small wonder"])),
		Value::Int((number(f.data(), 236) >> 2) & 3),
		move |data, v| {
			crate::links::category::Category::Building.apply(data, id, v.int())?;
			Ok(())
		},
	);
	f.hint(
		"Choose Great wonder to grant buildings in other cities or double a building’s happiness.",
	);
	f.num("Cost (tens of shields)", 144, 0..=1000);
	f.num("Maintenance", 168, 0..=100);
	f.num("Culture", 148, -100..=100);
	f.num("Production", 204, 0..=100);
	f.num("Pollution", 200, -100..=100);
	let mut parts = options(-1, &["None"]);
	let rule = f.catalog.source(b"RULE").row(b"RULE", 0);
	parts.extend((0..number(rule, 96)).map(|i| (i, format!("Part {}", i + 1))));
	f.field(
		"Spaceship part",
		212,
		Control::Pick(parts),
		Value::Int(number(f.data(), 212)),
		move |data, v| {
			crate::links::category::Category::Part.apply(data, id, v.int())?;
			Ok(())
		},
	);
	f.hint(
		"Create parts and set quantities in General settings. Only improvements can be spaceship parts.",
	);
	f.flavors(252);
	f.group("Requirements");
	f.reference("Required advance", 216, b"TECH");
	f.dependencies([("Required building".into(), 140)]);
	f.num("Buildings required", 188, 1..=25);
	f.num("Armies required", 248, 0..=50);
	f.reference("Required government", 208, b"GOVT");
	f.resources(224, 2);
	f.flag("Resources must be within city radius", 232, 1 << 31);
	f.flag("Coastal installation", 236, 1);
	f.flags(232, 14, &["Must be near water", "Must be near a river"]);
	f.flags(
		240,
		10,
		&[
			"Requires a victorious army",
			"Requires an elite naval victory",
		],
	);
	f.group("Happy and unhappy faces");
	f.num("Happy", 176, 0..=255);
	f.num("Unhappy", 184, 0..=255);
	f.num("Happy in all cities", 172, 0..=255);
	f.num("Unhappy in all cities", 180, 0..=255);
	f.flag("Mood effects limited to this continent", 236, 1 << 4);
	f.group("Combat");
	for (label, p) in [
		("Bombard defense", 152),
		("Defense bonus", 160),
		("Naval defense", 164),
		("Naval bombard defense", 156),
		("Air power", 192),
		("Naval power", 196),
	] {
		f.num(label, p, 0..=1000);
		if p == 152 {
			f.hint("A positive value gives towns with this building walls on the map.");
		}
	}
	f.group("Civilization traits");
	f.flag("Militaristic", 236, 2);
	f.flags(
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
	f.group("Unit production");
	f.flag("Produces units", 232, 1 << 30);
	f.reference("Unit produced", 260, b"PRTO");
	f.num("Turns between units", 264, 1..=100);
	f.group("Improvement effects");
	f.field(
		"Center of empire",
		232,
		Control::Check,
		Value::Int(number(f.data(), 232) & 1),
		move |data, v| {
			ensure!(v.int() != 0, "Choose a different center of empire first.");
			crate::records::set_palace(data, id)
		},
	);
	f.hint("Selecting this building makes it the palace in existing capitals.");
	f.flags(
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
	f.flags(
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
	f.flag("Tourist attraction", 244, 1 << 17);
	f.group("Obsolescence");
	f.reference("Obsolete with", 220, b"TECH");
	if number(f.data(), 236) & 12 == 4 {
		f.group("Great wonder benefits");
		for (at, label) in crate::links::category::WONDER_LINKS {
			f.reference(label, at, b"BLDG");
		}
	}
	f.group("Wonder effects");
	f.flags(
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
	f.flag("Increased army value", 244, 1 << 16);
	f.group("More wonder effects");
	f.flags(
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

fn artwork(f: &mut Builder<'_>) {
	use crate::roster;
	use civ3_io::cp1252;
	if f.tag == b"RULE" {
		f.group("Embedded artwork");
		let text = cp1252::to_utf8(roster::icon_text(f.catalog.data)).replace("\r\n", "\n");
		f.field(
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
		f.hint("Use PediaIcons.txt format. These entries supply missing pictures and animation folders only in this scenario.");
		return;
	}
	let (at, files): (_, &[(&str, &str, usize)]) = match f.tag {
		b"RACE" => (race_head(f.data()) + 56, roster::PORTRAITS),
		b"PRTO" => (36, roster::UNIT_ART),
		_ => return,
	};
	let pedia = string(f.data(), at, 32);
	let (tag, id) = (f.tag, f.id);
	f.group("Embedded artwork");
	for &(label, prefix, line) in files {
		let key = format!("{prefix}{pedia}");
		let bytes: Vec<_> = key.chars().filter_map(cp1252::from_unicode).collect();
		let value = roster::icon(f.catalog.data, &bytes, line);
		f.field(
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
		f.preview(Preview::Embedded(prefix, line));
		if prefix.is_empty() && line == 0 || prefix == "ANIMNAME_" {
			f.hint("Enter paths relative to the scenario. A shared Civilopedia entry uses the same artwork. To fill empty paths from another entry, use a new key. Installed artwork takes priority.");
		}
	}
}
