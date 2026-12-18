use super::*;
use crate::{
	catalog::after,
	roster::{availability, set_availability},
};

pub(super) fn unit(builder: &mut Builder<'_>) {
	let id = builder.id;
	let enslave_offset = after(builder.data(), 218, 4);
	let telepad_offset = after(builder.data(), enslave_offset + 8, 4);
	let tail = after(builder.data(), telepad_offset + 4, 4);
	builder.text("Civilopedia entry", 36, 32);
	builder.preview(Preview::Pedia);
	builder.num("Icon", 88, 0..=65535);
	builder.preview(Preview::Icon(b"PRTO"));
	builder.pick("Class", 152, options(0, &["Land", "Sea", "Air"]));
	let choices = builder.catalog.civilizations();
	let mask = availability(builder.catalog.data, id);
	let available = choices
		.iter()
		.map(|p| p.0)
		.filter(|k| mask & (1u64 << k) != 0)
		.collect();
	let visible = choices.iter().fold(0u64, |m, p| m | 1 << p.0);
	builder.field(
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
	builder.preview(Preview::Record(b"RACE"));
	builder.keywords("availability civilizations build");
	builder.reference("Required advance", 112, b"TECH");
	builder.dependencies([("Upgrades to".into(), 116)]);
	builder.resources(120, 3);
	builder.group("Production and movement");
	let cost = number(builder.data(), 80)
		* if number(builder.data(), 206) < 7 {
			10
		} else {
			1
		};
	builder.field(
		"Shield cost",
		80,
		Control::Number(0..=1000),
		Value::Int(cost),
		move |data, v| {
			let edit = data.edit(b"PRTO", id);
			put(edit, 80, v.int());
			put(edit, 206, 7);
			Ok(())
		},
	);
	builder.num("Population cost", 100, 0..=255);
	builder.check("Requires support", 202);
	builder.num("Moves", 108, 1..=100);
	builder.num("Transport capacity", 76, 0..=100);
	builder.num("Operational range", 96, 0..=362);
	let terrains = builder.catalog.choices(b"TERR");
	let ignore = (0..14)
		.filter(|i| builder.data()[188 + *i as usize] != 0)
		.collect();
	builder.field(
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
	builder.group("Combat");
	builder.num("Attack", 92, 0..=1000);
	builder.num("Defense", 84, 0..=1000);
	builder.num("Air defense", tail + 9, 0..=1000);
	builder.num("Hit point bonus", 160, -20..=20);
	builder.check("Zone of control", 0);
	builder.num("Bombard strength", 68, 0..=1000);
	builder.num("Bombard range", 72, 0..=362);
	builder.num("Rate of fire", 104, 0..=10);
	builder.check("Bombard effects", 184);
	builder.byte("Create craters", tail);
	builder.group("Abilities and AI strategies");
	builder.mask(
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
	let roles = crate::records::strategies(builder.catalog.data, id);
	let selected = (0..32).filter(|i| roles & (1 << i) != 0).collect();
	builder.field(
		"AI strategies",
		136,
		Control::Many(strategy_choices()),
		Value::List(selected),
		move |data, v| {
			let roles = v.list().iter().fold(0u32, |m, k| m | (1 << k));
			crate::records::set_strategies(data, id, roles)
		},
	);
	builder.preview(Preview::Strategies);
	builder.hint("Open the list to see which stats, orders, and abilities each strategy needs.");
	builder.group("Standard orders");
	builder.flags(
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
	builder.group("Special actions");
	builder.flags(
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
	builder.flags(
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
	builder.reference("Enslave results in", enslave_offset, b"PRTO");
	builder.list("Stealth attack targets", enslave_offset + 8, b"PRTO");
	builder.group("Worker and engineer actions");
	let strength = f32::from_bits(number(builder.data(), tail + 1) as u32);
	builder.field(
		"Worker strength (%)",
		tail + 1,
		Control::Number(0..=1000),
		Value::Int((strength * 100.).round() as i32),
		move |data, v| {
			let raw = (v.int() as f32 / 100.).to_bits();
			put(data.edit(b"PRTO", id), tail + 1, raw as i32);
			Ok(())
		},
	);
	builder.flags(172, 0, crate::strategy::WORKER_ACTIONS);
	builder.group("Air missions");
	builder.flags(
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
	builder.group("Teleportation");
	builder.flags(168, 14, &["Telepad", "Teleportable"]);
	builder.num("Telepad range", 210, 0..=362);
	builder.list("Legal unit telepads", 218, b"PRTO");
	builder.list("Legal building telepads", telepad_offset + 4, b"BLDG");
}

pub fn strategy_choices() -> Choices {
	options(0, crate::strategy::NAMES)
}
