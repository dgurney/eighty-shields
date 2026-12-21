//! Lessons still run at the game's own triggers. Their desktop pointers
//! land on a different part of a phone, so frame the control they refer to
//! using the same bounds that accepted contacts immediately before the lesson.

use civ3_window::Rect;

use crate::city_form::CityManagementWindow;
use crate::popup::BasePopup;

use super::paint::{GOLD, INK};
use super::pieces::inset;
use super::{Action, Layout, Panel, city, map};

pub(super) fn highlight(hits: &[(Rect, Action)], popup: &BasePopup) -> Option<Rect> {
	let key = popup.script_key.as_deref()?;
	let find = |a| hits.iter().find(|(_, cmd)| *cmd == a).map(|p| p.0);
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
			for &(area, action) in hits {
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
	adapt(key, lines);
}

// Keep the lesson itself, including the game's advice about this location
// and any scenario-specific wording. Replace just the desktop directions.
fn adapt(key: &[u8], lines: &mut Vec<String>) {
	let (suffix, action) = match key {
		b"PALACE_INSTRUCTIONS" => (
			"Move your mouse around",
			"Choose a style on the left. Drag across the palace or use the arrows to preview a section. Tap {Build} to add it.",
		),
		b"TUT_FIRST_MESSAGE" => (
			"To move your settler,",
			"To move your settler, tap {Go to}, tap a destination, then tap {Confirm order}. Tap {Build City} to found your capital here.",
		),
		b"TUT_FIRST_MOVE" => (
			"Keep an eye on the orders buttons",
			"Tap {Orders} to see which jobs the worker can perform here.",
		),
		b"TUT_FIRST_CITY_MANAGEMENT" => (
			"Access this screen",
			"Tap a city name on the map to open the City Display. Hold a unit or improvement to read about it in the $LINK<Civilopedia=MENU_Main>. Tap {X} to return to the map.",
		),
		b"TUT_PRODUCTION_BUTTON" => {
			for line in lines {
				*line = line.replace("Clicking it", "Tapping it");
			}
			return;
		}
		b"TUT_CITIZENS" => {
			if lines
				.iter()
				.any(|s| s.contains("The location of each citizen"))
			{
				lines.push("Tap {Work tiles} to assign citizens to the land. Tap {Citizens} to change a specialist’s job.".into());
			}
			return;
		}
		b"ACHIEVED_TECH_Construction" => (
			"Press [Ctrl-F]",
			"Select a worker, then tap {Orders} and {Build Fortress}.",
		),
		b"ACHIEVED_TECH_Engineering" => (
			"Press [N]",
			"Select a worker, then tap {Orders} and {Plant Forest}.",
		),
		b"TUT_IRRIGATE" => (
			"Press [I]",
			"Tap {Orders}, then {Irrigate} to irrigate this square.",
		),
		b"TUT_MINE" => (
			"Press [M]",
			"Tap {Orders}, then {Build Mine} to mine this square.",
		),
		b"TUT_ROAD" | b"TUT_STRATEGIC_RESOURCE" | b"TUT_STRATEGIC_LUXURY" => (
			"Press [R]",
			"Tap {Orders}, then {Build Road} to build a road here.",
		),
		b"TUT_FIRST_MILITARY_UNIT" => (
			"Use [GO TO]",
			"Tap {Go to} to move units and {Orders} to give special commands.",
		),
		b"TUT_ONE_CITY" => (
			"To do this, right-click",
			"Tap the city name, then tap the current project and choose a $LINK<settler=PRTO_Settler>. Move the settler to a new city site and tap {Build City}.",
		),
		k if k.starts_with(b"TUT_GOOD_CITY_SITE") => {
			("Press [B]", "Tap {Build City} to found a city here.")
		}
		_ => return,
	};
	if let Some((i, at)) = lines
		.iter()
		.enumerate()
		.find_map(|(i, s)| s.find(suffix).map(|at| (i, at)))
	{
		lines[i].truncate(at);
		lines[i].push_str(action);
		let next = i + 1;
		if let Some(prompt) = (next..lines.len()).find(|&j| !lines[j].is_empty())
			&& matches!(
				lines[prompt].as_str(),
				"Press [Enter] to continue." | "{Press Enter to continue....}"
			) {
			lines.drain(next..=prompt);
		}
	}
}

#[cfg(test)]
mod tests {
	use super::adapt;

	#[test]
	fn lessons_keep_game_advice_and_links_before_the_touch_directions() {
		let mut lines = vec![
			"Find a site near fresh water.".into(),
			"The land is fertile. To move your settler, use the keypad.".into(),
			"Press [Enter] to continue.".into(),
		];
		adapt(b"TUT_FIRST_MESSAGE", &mut lines);
		assert_eq!(lines.len(), 2);
		assert_eq!(lines[0], "Find a site near fresh water.");
		assert!(lines[1].starts_with("The land is fertile."));
		assert!(lines[1].contains("{Go to}"));
		assert!(lines[1].contains("{Build City}"));
		assert!(!lines[1].contains("keypad"));

		let mut lines = vec![
			"Choose what to $LINK<build=GCON_Shields>. Access this screen by double-clicking."
				.into(),
			String::new(),
			"{Press Enter to continue....}".into(),
			"Look for the granary in your capital.".into(),
		];
		adapt(b"TUT_FIRST_CITY_MANAGEMENT", &mut lines);
		assert_eq!(lines.len(), 2);
		assert_eq!(lines[1], "Look for the granary in your capital.");
		let links: Vec<_> = lines[0]
			.split("$LINK<")
			.skip(1)
			.map(|s| s.split_once('>').unwrap().0)
			.collect();
		assert_eq!(links, ["build=GCON_Shields", "Civilopedia=MENU_Main"]);
	}

	#[test]
	fn a_scenario_can_reuse_a_tutorial_key() {
		for key in [
			"TUT_FIRST_MESSAGE",
			"TUT_CITIZENS",
			"TUT_MINE",
			"TUT_ONE_CITY",
		] {
			let mut lines = vec!["Mine the hills near the capital.".into()];
			adapt(key.as_bytes(), &mut lines);
			assert_eq!(lines, ["Mine the hills near the capital."]);
		}
	}
}
