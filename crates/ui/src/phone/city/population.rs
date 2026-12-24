//! Use the same faces and positions for the row under the worked land
//! and the enlarged citizen list. The original form resolves a citizen
//! by the position of their head, including gaps between moods.
use std::sync::Arc;

use civ3_engine::flc::SpriteRef;
use civ3_engine::state::EngineState;
use civ3_game::city::Citizen;
use civ3_window::Rect;

use crate::labels::text;
use crate::phone::paint::{Align, Paint, Picture, WHITE};
use crate::phone::pieces::centered;
use crate::state::UiCx;

use super::{Command, Layout, Row, RowInfo, STR_GCON_MOODS, Section, action, book, section};

struct Resident {
	portrait: Option<Arc<Picture>>,
	mood: i32,
	job: i32,
	race: i32,
	x: i32,
	yields: [i32; 5],
}

#[derive(Default)]
pub(crate) struct Population(Vec<Resident>);

impl Population {
	pub fn clear(&mut self) {
		self.0.clear();
	}

	pub fn add(
		&mut self,
		es: &EngineState,
		person: &Citizen,
		head: Option<SpriteRef>,
		x: i32,
		yields: [i32; 5],
	) {
		// The sheet's cells have uneven margins. Centre the trimmed
		// portraits on a common baseline without stretching wide hats.
		let portrait = head.and_then(|id| {
			let mut sprite = es.sprites.get(id)?.clone();
			let side = sprite.trimmed_width.max(sprite.trimmed_height);
			sprite.width = side;
			sprite.height = side;
			sprite.origin_x = (side - sprite.trimmed_width) / 2;
			sprite.origin_y = side - sprite.trimmed_height;
			Picture::from_sprite(es, &sprite)
		});
		self.0.push(Resident {
			portrait: portrait.map(Arc::new),
			mood: person.mood,
			job: person.worker_type,
			race: person.race,
			x,
			yields,
		});
	}

	pub(super) fn strip(&self, cx: &UiCx<'_>, page: &mut Layout, area: Rect) {
		if self.0.is_empty() {
			return;
		}
		if page.hit(area, section(Section::Citizens)) {
			page.fill(area, 0x66ffd762);
		}
		page.explain(area, book::topic(cx, STR_GCON_MOODS));
		let groups = self.0.chunk_by(|a, b| a.mood == b.mood);
		let n = groups.clone().count() as i32;
		let count = self.0.len() as i32;
		// Heads may overlap their neighbours of the same mood, but
		// the last face in each group should always be complete.
		let gap = 2;
		let size = area.height().min(42);
		let free = area.width() - (n - 1) * gap - n * size;
		let step = (free / (count - n).max(1)).min(size);
		let draw = |page: &mut Layout, resident: &Resident, x, width: i32| {
			if let Some(head) = &resident.portrait {
				let slot = Rect::sized(x, area.top, width, area.height());
				let side = width.min(38);
				page.paint(centered(slot, side, side), Paint::Snapshot(head.clone()));
			}
		};
		// Once heads would hide each other's expressions, show one
		// representative of each mood and its exact count.
		if free < 0 || count > n && step < 13 {
			let cell = (area.width() / n).min(62);
			let strip = centered(area, cell * n, area.height());
			for (i, group) in groups.enumerate() {
				let slot = Rect::sized(
					strip.left + cell * i as i32,
					strip.top,
					cell,
					strip.height(),
				);
				draw(page, &group[0], slot.left, size.min(cell - 5));
				let w = if group.len() < 10 { 16 } else { 23 };
				let badge = Rect::sized(slot.right - w - 1, slot.bottom - 18, w, 18);
				page.fill(badge, 0xdd231607);
				page.shadow(badge, &group.len().to_string(), 14, WHITE, Align::Center);
			}
		} else {
			let width = area.width() - free + (count - n) * step;
			let mut x = centered(area, width, size).left;
			for group in groups {
				for resident in group {
					draw(page, resident, x, size);
					if let Some((icon, _)) = benefits(resident.yields).next() {
						super::icon(page, Rect::sized(x, area.bottom - 26, 26, 26), icon);
					}
					x += step;
				}
				x += size - step + gap;
			}
		}
	}

	pub(super) fn list(&self, cx: &UiCx<'_>, owner: i32, owned: bool, entries: &mut Vec<Row>) {
		let moods = book::topic(cx, STR_GCON_MOODS);
		for resident in &self.0 {
			let mood = match resident.mood {
				Citizen::HAPPY => "Happy",
				Citizen::CONTENT => "Content",
				Citizen::UNHAPPY => "Unhappy",
				Citizen::RESISTING => "Resisting",
				_ => "Specialist",
			};
			let name = cx
				.gs
				.scenario
				.citizens
				.as_ref()
				.and_then(|v| v.get(resident.job as usize))
				.map(|k| text(k.name.view()))
				.unwrap_or_default();
			entries.push(Row {
				icon: resident.portrait.clone(),
				name: crate::phone::trade::with_nationality(cx, name, owner, resident.race),
				info: if benefits(resident.yields).next().is_some() {
					RowInfo::Specialist(resident.yields)
				} else {
					RowInfo::Text(mood.into())
				},
				article: moods,
				cmd: if owned {
					action(Command::Person(resident.x))
				} else {
					moods
				},
			});
		}
	}
}

fn benefits(yields: [i32; 5]) -> impl Iterator<Item = (i32, i32)> {
	[12, 16, 14, 13, 17]
		.into_iter()
		.zip(yields)
		.filter(|&(_, n)| n > 0)
}

pub(super) fn income(page: &mut Layout, area: Rect, yields: [i32; 5]) {
	let w = (area.width() / benefits(yields).count() as i32).min(60);
	for (i, (icon, n)) in benefits(yields).enumerate() {
		let x = area.left + i as i32 * w;
		let side = (w / 2).min(28);
		super::icon(
			page,
			centered(
				Rect::sized(x, area.top, side, area.height()),
				side + 2,
				side + 2,
			),
			icon,
		);
		page.label(
			Rect::sized(x + side, area.top, w - side, area.height()),
			n.to_string(),
			15,
			true,
			super::UMBER,
			Align::Left,
		);
	}
}
