use super::*;
use crate::scenario::{alliances_offset, playables, set_playables};

// There are five rows and columns in the war matrix. The first is reserved
// for civilizations without an alliance.
const PAIRS: [(usize, usize); 6] = [(1, 2), (1, 3), (1, 4), (2, 3), (2, 4), (3, 4)];
const BY_CIV: &str = "By civilization";

fn names(text: [&str; 4]) -> Choices {
	let mut choices = vec![(0, "No alliance".into())];
	for (i, name) in text.iter().enumerate() {
		let id = i as i32 + 1;
		let label = if name.is_empty() {
			format!("Alliance {id}")
		} else {
			name.to_string()
		};
		choices.push((id, label));
	}
	choices
}

pub(super) fn fields(builder: &mut Builder<'_>, v: usize) {
	let start = v + 53;
	let wars = start + 1280;
	builder.group("Alliance names");
	for id in 1..=4 {
		builder.text(format!("Alliance {id}"), start + id * 256, 256);
	}
	let choices = names(std::array::from_fn(|i| builder.fields[i].value.text()));
	builder.pick(
		"Victory type",
		wars + 100,
		options(0, &["Individual", "Coalition"]),
	);
	builder.hint("Coalition combines the scores and victory points of alliance members.");
	builder.group("Permanent wars");
	for (a, b) in PAIRS {
		let ab = wars + 4 * (a * 5 + b);
		let ba = wars + 4 * (b * 5 + a);
		builder.field(
			format!("{} vs. {}", choices[a].1, choices[b].1),
			ab,
			Control::Check,
			Value::Int(number(builder.data(), ab)),
			move |data, v| {
				let game = data.edit(b"GAME", 0);
				put(game, ab, v.int());
				put(game, ba, v.int());
				Ok(())
			},
		);
	}
	let civs = builder.catalog.civilizations();
	let mut pairs = playables(builder.data());
	if pairs.is_empty() {
		pairs.extend(civs.iter().map(|p| (p.0, 0)));
	}
	let playable: Choices = pairs
		.iter()
		.filter_map(|(id, _)| civs.iter().find(|p| p.0 == *id).cloned())
		.collect();
	builder.group("Alliance members");
	for (id, name) in choices.iter().skip(1) {
		let value = Value::List(pairs.iter().filter(|p| p.1 == *id).map(|p| p.0).collect());
		builder.fields.push(Setting {
			binding: Binding::Members(*id),
			group: builder.group.clone(),
			label: format!("Members of {name}"),
			hint: String::new(),
			keywords: "civilizations",
			preview: Preview::Record(b"RACE"),
			control: Control::Many(playable.clone()),
			original: value.clone(),
			value,
		});
		if *id == 1 {
			builder.hint(
				"Adding a civilization moves it from its previous alliance. Removing it leaves it unaligned.",
			);
		}
	}
	builder.group(BY_CIV);
	let at = alliances_offset(builder.data());
	let all = std::rc::Rc::new(pairs);
	for (i, &(id, team)) in all.iter().enumerate() {
		if let Some((_, name)) = civs.iter().find(|p| p.0 == id) {
			let initial = all.clone();
			builder.field(
				name,
				at + i * 4,
				Control::Pick(choices.clone()),
				Value::Int(team),
				move |data, value| {
					let game = data.edit(b"GAME", 0);
					if number(game, 8) == 0 {
						set_playables(game, &initial);
					}
					let dest = alliances_offset(game) + i * 4;
					put(game, dest, value.int());
					Ok(())
				},
			);
		}
	}
}

pub fn rename(fields: &mut [Setting], text: [&str; 4]) {
	let choices = names(text);
	let mut pairs = PAIRS.into_iter();
	for f in fields {
		match (&f.binding, &mut f.control) {
			(Binding::Members(id), _) => {
				f.label = format!("Members of {}", choices[*id as usize].1)
			}
			(_, Control::Check) => {
				let (a, b) = pairs.next().unwrap();
				f.label = format!("{} vs. {}", choices[a].1, choices[b].1);
			}
			(_, Control::Pick(c)) if f.group == BY_CIV => c.clone_from(&choices),
			_ => {}
		}
	}
}

// The individual civilization choices are the only assignments written to
// disk. Update them on Done so Escape can discard a whole group in one step.
pub fn assign(fields: &mut [Setting], changed: usize) {
	let split = fields
		.iter()
		.position(|f| f.group == BY_CIV)
		.unwrap_or(fields.len());
	let (teams, members) = fields.split_at_mut(split);
	if let Some(field) = teams.get(changed)
		&& let (Binding::Members(id), Control::Many(civs)) = (&field.binding, &field.control)
	{
		for (setting, (civ, _)) in members.iter_mut().zip(civs) {
			if field.selected(*civ) {
				setting.value = Value::Int(*id);
			} else if setting.selected(*id) {
				setting.value = Value::Int(0);
			}
		}
	}
	for team in teams {
		if let (Binding::Members(id), Control::Many(civs)) = (&team.binding, &team.control) {
			team.value = Value::List(
				members
					.iter()
					.zip(civs)
					.filter(|(f, _)| f.selected(*id))
					.map(|(_, civ)| civ.0)
					.collect(),
			);
			team.original = team.value.clone();
		}
	}
}

pub fn other_team<'a>(fields: &'a [Setting], group: &Setting, civ: i32) -> Option<&'a str> {
	let (Binding::Members(id), Control::Many(choices)) = (&group.binding, &group.control) else {
		return None;
	};
	let i = choices.iter().position(|choice| choice.0 == civ)?;
	let member = fields.iter().filter(|f| f.group == BY_CIV).nth(i)?;
	let Control::Pick(options) = &member.control else {
		return None;
	};
	let current = member.value.int();
	if current == 0 || current == *id {
		return None;
	}
	options
		.iter()
		.find(|p| p.0 == current)
		.map(|p| p.1.as_str())
}
