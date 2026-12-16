use super::*;
use crate::{biq::Owner, layout, objects, records};

pub(super) fn fields(f: &mut Builder<'_>, id: usize) {
	let row = f.catalog.data.row(b"UNIT", id);
	let prototype = number(row, 44);
	f.record(b"UNIT", id);
	f.group("Unit");
	let tile = layout::tile_of(f.catalog.data, b"UNIT", row).unwrap();
	let mut list = objects::unit_choices(&f.catalog, tile);
	if !list.iter().any(|p| p.0 == prototype) {
		let name = objects::unit_name(&f.catalog, id);
		list.push((prototype, name));
	}
	f.pick("Unit type", 44, list);
	f.preview(Preview::Record(b"PRTO"));
	let owners = objects::owners(&f.catalog, false, true);
	let initial = layout::owner(b"UNIT", row);
	f.field(
		"Owner",
		40,
		Control::Pick(owners),
		Value::Int(initial.key()),
		move |draft, v| {
			layout::set_owner(b"UNIT", draft.edit(b"UNIT", id), Owner::from_key(v.int()));
			Ok(())
		},
	);
	let text = if row.len() >= 117 {
		crate::catalog::string(row, 60, 57)
	} else {
		String::new()
	};
	f.field(
		"Custom name",
		60,
		Control::Text(TextMode::Line),
		Value::Text(text),
		move |draft, v| {
			let r = draft.edit(b"UNIT", id);
			r.resize(r.len().max(117), 0);
			r[60..117].copy_from_slice(&encode(v.text(), 57)?);
			Ok(())
		},
	);
	f.hint("Leave blank to use the unit type’s name.");
	f.preview(Preview::Leaders);
	f.pick("Experience", 36, f.catalog.choices(b"EXPR"));
	f.group("Behavior");
	let use_king = row.len() >= 121 && number(row, 117) != 0;
	f.pick(
		"AI strategy",
		48,
		strategies(&f.catalog, prototype, use_king),
	);
	f.field(
		"Use civilization-specific king",
		117,
		Control::Check,
		Value::Int(use_king as i32),
		move |draft, v| {
			let r = draft.edit(b"UNIT", id);
			r.resize(r.len().max(121), 0);
			put(r, 117, v.int());
			Ok(())
		},
	);
	f.hint("At game start the owner’s king replaces the selected unit type.");
}

pub(super) fn strategies(catalog: &Catalog<'_>, prototype: i32, king: bool) -> Choices {
	let mut roles = options(-1, &["Choose at game start"]);
	// At setup the game replaces the prototype before resolving its strategy.
	// An unrelated role such as Settle can make the king disappear.
	if king {
		return roles;
	}
	let source = catalog.source(b"PRTO");
	let mask = if (prototype as usize) < source.rows(b"PRTO").len() {
		records::strategies(source, prototype as usize)
	} else {
		0
	};
	roles.extend(
		units::strategy_choices()
			.into_iter()
			.filter(|(i, _)| mask & (1 << i) != 0),
	);
	roles
}

pub fn refresh_strategy(fields: &mut [Setting], at: usize, catalog: &Catalog<'_>) {
	let kind = |f: &Setting, offset: usize, key: map::Key| {
		matches!(f.binding,Binding::Record(Location{tag:b"UNIT",offset:p,..},_) if p==offset)
			|| f.parameter() == Some(key)
	};
	let prototype = |f: &Setting| kind(f, 44, map::Key::Prototype);
	let king = |f: &Setting| kind(f, 117, map::Key::King);
	if !prototype(&fields[at]) && !king(&fields[at]) {
		return;
	}
	let choices = strategies(
		catalog,
		fields.iter().find(|f| prototype(f)).unwrap().value.int(),
		fields
			.iter()
			.find(|f| king(f))
			.is_some_and(|f| f.value.int() != 0),
	);
	if let Some(role) = fields.iter_mut().find(|f| kind(f, 48, map::Key::Strategy)) {
		role.value = Value::Int(if choices.len() == 2 { choices[1].0 } else { -1 });
		role.control = Control::Pick(choices);
	}
}
pub fn leader_names(fields: &[Setting], catalog: &Catalog<'_>) -> Choices {
	use crate::catalog::after;
	use civ3_game::biq::unit_type::UnitPrototype;
	let value = |offset| {
		fields
			.iter()
			.find(
				|f| matches!(f.binding,Binding::Record(Location{tag:b"UNIT",offset:p,..},_) if p==offset),
			)
			.map(|f| f.value.int())
	};
	let Some(kind) = value(44) else {
		return Vec::new();
	};
	let source = catalog.source(b"PRTO");
	if value(117) == Some(1)
		|| kind as usize >= source.rows(b"PRTO").len()
		|| records::strategies(source, kind as usize) & (1 << UnitPrototype::LEADER_STRATEGY) == 0
	{
		return Vec::new();
	}
	let Some(civ) = value(40).and_then(|o| Owner::from_key(o).civilization(catalog)) else {
		return Vec::new();
	};
	let race = catalog.source(b"RACE").row(b"RACE", civ);
	let pos = after(race, 0, 24);
	(pos + 4..after(race, pos, 32))
		.step_by(32)
		.enumerate()
		.map(|(i, at)| (i as i32, string(race, at, 32)))
		.filter(|(_, name)| !name.is_empty())
		.collect()
}
