use super::*;
use crate::{
	catalog::after,
	roster::{availability, set_availability},
};

pub(super) fn unit(f: &mut Builder<'_>) {
	let id = f.id;
	let a = after(f.data(), 218, 4);
	let b = after(f.data(), a + 8, 4);
	let t = after(f.data(), b + 4, 4);
	f.text("Civilopedia entry", 36, 32);
	f.preview(Preview::Pedia);
	f.num("Icon", 88, 0..=65535);
	f.preview(Preview::Icon(b"PRTO"));
	f.pick("Class", 152, options(0, &["Land", "Sea", "Air"]));
	let choices = f.catalog.civilizations();
	let mask = availability(f.catalog.data, id);
	let available = choices
		.iter()
		.map(|p| p.0)
		.filter(|k| mask & (1u64 << k) != 0)
		.collect();
	let visible = choices.iter().fold(0u64, |m, p| m | 1 << p.0);
	f.field(
		"Available to",
		140,
		Control::Many(choices),
		Value::List(available),
		move |data, v| {
			let next = v.list().iter().fold(mask & !visible, |m, k| m | 1 << k);
			set_availability(data, id, next);
			Ok(())
		},
	);
	f.preview(Preview::Record(b"RACE"));
	f.keywords("availability civilizations build");
	f.reference("Required advance", 112, b"TECH");
	f.dependencies([("Upgrades to".into(), 116)]);
	f.resources(120, 3);
	f.group("Production and movement");
	let cost = number(f.data(), 80) * if number(f.data(), 206) < 7 { 10 } else { 1 };
	f.field(
		"Shield cost",
		80,
		Control::Number(0..=1000),
		Value::Int(cost),
		move |data, v| {
			let r = data.edit(b"PRTO", id);
			put(r, 80, v.int());
			put(r, 206, 7);
			Ok(())
		},
	);
	f.num("Population cost", 100, 0..=255);
	f.check("Requires support", 202);
	f.num("Moves", 108, 1..=100);
	f.num("Transport capacity", 76, 0..=100);
	f.num("Operational range", 96, 0..=362);
	let terrains = f.catalog.choices(b"TERR");
	let ignore = (0..14)
		.filter(|i| f.data()[188 + *i as usize] != 0)
		.collect();
	f.field(
		"Ignore movement cost",
		188,
		Control::Many(terrains),
		Value::List(ignore),
		move |data, v| {
			let r = data.edit(b"PRTO", id);
			for i in 0..14 {
				r[188 + i] = u8::from(v.list().contains(&(i as i32)));
			}
			Ok(())
		},
	);
	f.group("Combat");
	f.num("Attack", 92, 0..=1000);
	f.num("Defense", 84, 0..=1000);
	f.num("Air defense", t + 9, 0..=1000);
	f.num("Hit point bonus", 160, -20..=20);
	f.check("Zone of control", 0);
	f.num("Bombard strength", 68, 0..=1000);
	f.num("Bombard range", 72, 0..=362);
	f.num("Rate of fire", 104, 0..=10);
	f.check("Bombard effects", 184);
	f.byte("Create craters", t);
	f.group("Abilities and AI strategies");
	f.mask(
		"Unit abilities",
		132,
		options(
			0,
			&[
				"Wheeled",
				"Foot unit",
				"Blitz",
				"Cruise missile",
				"All terrain as roads",
				"Radar",
				"Amphibious",
				"Invisible",
				"Transports only aircraft",
				"Draftable",
				"Immobile",
				"Sinks in sea",
				"Sinks in ocean",
				"Flag unit",
				"Transports only foot units",
				"Starts golden age",
				"Nuclear weapon",
				"Hidden nationality",
				"Army",
				"Great leader",
				"Infinite bombard range",
				"Stealth",
				"Detect invisible",
				"Tactical missile",
				"Transports only tactical missiles",
				"Ranged attack animation",
				"Rotate before attack",
				"Lethal land bombardment",
				"Lethal sea bombardment",
				"King",
				"Requires escort",
			],
		),
	);
	let roles = crate::records::strategies(f.catalog.data, id);
	let selected = (0..32).filter(|i| roles & (1 << i) != 0).collect();
	f.field(
		"AI strategies",
		136,
		Control::Many(strategy_choices()),
		Value::List(selected),
		move |data, v| {
			let roles = v.list().iter().fold(0u32, |m, k| m | (1 << k));
			crate::records::set_strategies(data, id, roles)
		},
	);
	f.preview(Preview::Strategies);
	f.hint("Open the list to see which stats, orders, and abilities each strategy needs.");
	f.group("Standard orders");
	f.flags(
		164,
		0,
		&[
			"Skip turn",
			"Wait",
			"Fortify",
			"Disband",
			"Go to",
			"Explore",
			"Sentry",
		],
	);
	f.group("Special actions");
	f.flags(
		168,
		0,
		&[
			"Load",
			"Unload",
			"Airlift",
			"Pillage",
			"Bombard",
			"Airdrop",
			"Build army",
			"Finish improvements",
			"Upgrade unit",
			"Capture",
		],
	);
	f.flags(
		168,
		16,
		&[
			"Stealth attack",
			"Charm",
			"Enslave",
			"Collateral damage",
			"Sacrifice",
			"Scientific golden age",
		],
	);
	f.reference("Enslave results in", a, b"PRTO");
	f.list("Stealth attack targets", a + 8, b"PRTO");
	f.group("Worker and engineer actions");
	let strength = f32::from_bits(number(f.data(), t + 1) as u32);
	f.field(
		"Worker strength (%)",
		t + 1,
		Control::Number(0..=1000),
		Value::Int((strength * 100.).round() as i32),
		move |data, v| {
			let raw = (v.int() as f32 / 100.).to_bits();
			put(data.edit(b"PRTO", id), t + 1, raw as i32);
			Ok(())
		},
	);
	f.flags(172, 0, crate::strategy::WORKER_ACTIONS);
	f.group("Air missions");
	f.flags(
		176,
		0,
		&[
			"Bombing",
			"Reconnaissance",
			"Interception",
			"Rebase",
			"Precision bombing",
		],
	);
	f.group("Teleportation");
	f.flags(168, 14, &["Telepad", "Teleportable"]);
	f.num("Telepad range", 210, 0..=362);
	f.list("Legal unit telepads", 218, b"PRTO");
	f.list("Legal building telepads", b + 4, b"BLDG");
}

pub fn strategy_choices() -> Choices {
	options(0, crate::strategy::NAMES)
}
