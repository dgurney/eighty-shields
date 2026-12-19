//! Lessons still run at the game's own triggers. Their desktop pointers
//! land on a different part of a phone, so frame the control they refer to
//! using the same bounds that accepted contacts immediately before the lesson.

use civ3_window::Rect;

use crate::city_form::CityManagementWindow;
use crate::popup::BasePopup;

use super::paint::{GOLD, INK};
use super::pieces::inset;
use super::{Action, Layout, Panel, city, map};

pub(super) fn highlight(layout: &Layout, popup: &BasePopup) -> Option<Rect> {
	let key = popup.script_key.as_deref()?;
	let find = |a| layout.hits.iter().find(|(_, cmd)| *cmd == a).map(|p| p.0);
	match key {
		b"TUT_PRODUCTION_BUTTON" | b"TUT_SHIELDS" => {
			let mut rect = find(Action::City(city::Command::Button(
				CityManagementWindow::PRODUCTION_ID,
			)))?;
			if key == b"TUT_SHIELDS" {
				rect.top = rect.bottom - 27;
			}
			Some(rect)
		}
		b"TUT_CITIZENS" => find(Action::City(city::Command::Section(
			city::Section::Citizens,
		))),
		_ => {
			let mut r = find(Action::Panel(Panel::Orders))?;
			for &(area, action) in &layout.hits {
				if matches!(action, Action::Map(map::Command::Order(..))) {
					r.left = r.left.min(area.left);
				}
			}
			Some(r)
		}
	}
}

// Leave the subject at full brightness, visible beside or below the
// lesson. Keep focus on the lesson until the player dismisses it.
pub(super) fn shade(page: &mut Layout, r: Rect) -> Rect {
	let area = page.device.bounds();
	let mut free = page.device.safe;
	if r.top >= free.bottom - 80 {
		free.bottom = r.top - 4;
	} else {
		free.right = r.left - 4;
	}
	for strip in [
		Rect {
			bottom: r.top,
			..area
		},
		Rect {
			top: r.bottom,
			..area
		},
		Rect {
			left: area.left,
			right: r.left,
			..r
		},
		Rect {
			left: r.right,
			right: area.right,
			..r
		},
	] {
		page.fill(strip, 0x990e0904);
	}
	page.bevel(inset(r, -2, -2), INK, INK);
	page.bevel(inset(r, -1, -1), GOLD, GOLD);
	free
}

pub(super) fn instructions(popup: &BasePopup, lines: &mut Vec<String>) {
	// Keep Civilopedia links in script order. The popup resolves them
	// by ordinal, including links reached again after closing the book.
	let Some(key) = popup.script_key.as_deref() else {
		return;
	};
	let lesson: &[&str] = match key {
		b"PALACE_INSTRUCTIONS" => &[
			"Choose a style on the left. Tap the palace or use the arrows to preview a section.",
			"Tap {Build} to add it.",
		],
		b"TUT_FIRST_MESSAGE" => &[
			"Look for fresh water, fertile land, or resources for your {capital}.",
			"Tap {Settle} to build here. To move, tap {Go to}, a tile, then {Confirm order}.",
		],
		b"TUT_FIRST_MOVE" => &[
			"Workers build $LINK<roads=TFRM_Road>, dig $LINK<mines=TFRM_Mine>, and provide $LINK<irrigation=TFRM_Irrigation>.",
			"Tap {Orders} for the $LINK<jobs=GCON_Worker_Jobs> available here.",
		],
		b"TUT_FIRST_CITY_MANAGEMENT" => &[
			"Tap a city name to choose what to $LINK<build=GCON_Shields> and where to put citizens to work.",
			"Blue words open the $LINK<Civilopedia=MENU_Main>. Tap {X} to return to the map.",
		],
		b"TUT_PRODUCTION_BUTTON" => &[
			"Tap the project to pick a $LINK<unit=MENU_Units> or $LINK<building=MENU_City_Improvements>.",
			"{Build now} switches projects. {Add to queue} plans the next one.",
		],
		b"TUT_SHIELDS" => &[
			"Your city collects $LINK<shields=GCON_Shields> each turn.",
			"Fill the blue row to finish. A Worker or Settler may also need the city to grow.",
		],
		b"TUT_CITIZENS" => &[
			"Tap {Work tiles} in the $LINK<city radius=GCON_Radius> to gather $LINK<food=GCON_Food>, $LINK<shields=GCON_Shields>, and $LINK<commerce=GCON_Commerce>.",
			"Tap {Citizens} to assign specialists.",
		],
		_ => {
			// Keep the game's advice about this particular location,
			// resource, or city. Replace only the keyboard instructions.
			let (suffix, action) = match key {
				b"ACHIEVED_TECH_Construction" => (
					"Press [Ctrl-F]",
					"Select a worker, then tap {Orders} and {Build Fortress}.",
				),
				b"ACHIEVED_TECH_Engineering" => (
					"Press [N]",
					"Select a worker, then tap {Orders} and {Plant Forest}.",
				),
				b"TUT_IRRIGATE" => ("Press [I]", "Open {Orders} and choose {Irrigate}."),
				b"TUT_MINE" => ("Press [M]", "Open {Orders} and choose {Build Mine}."),
				b"TUT_ROAD" | b"TUT_STRATEGIC_RESOURCE" | b"TUT_STRATEGIC_LUXURY" => {
					("Press [R]", "Open {Orders} and choose {Build Road}.")
				}
				b"TUT_FIRST_MILITARY_UNIT" => (
					"Use [GO TO]",
					"Tap {Go to} to move. Tap {Orders} for other commands.",
				),
				b"TUT_ONE_CITY" => (
					"To do this, right-click",
					"Tap the city name and change production to a $LINK<settler=PRTO_Settler>. Move it to a new site and tap {Settle}.",
				),
				k if k.starts_with(b"TUT_GOOD_CITY_SITE") => {
					("Press [B]", "Tap {Settle} to found a city here.")
				}
				_ => return,
			};
			if let Some((i, at)) = lines
				.iter()
				.enumerate()
				.find_map(|(i, s)| s.find(suffix).map(|at| (i, at)))
			{
				lines.truncate(i + 1);
				lines[i].truncate(at);
				lines[i].push_str(action);
			}
			return;
		}
	};
	*lines = lesson.iter().map(|s| s.to_string()).collect();
}
