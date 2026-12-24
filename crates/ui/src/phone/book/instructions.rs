//! Give the stock Civilopedia's directions in terms of visible controls.
//! Match the instruction as well as the entry. A scenario can reuse an
//! entry's key for its own prose, rules, and links.
use crate::labels::text;

pub(super) fn paragraphs<'a>(
	key: &'a [u8],
	more: bool,
	lines: &'a [Vec<u8>],
) -> impl Iterator<Item = String> + 'a {
	let lead = match key {
		b"GCON_Hotkeys_Units" | b"GCON_Worker_Jobs" | b"GCON_Worker_Jobs_Advanced" => {
			"Select a unit and tap {Orders} to see its available commands. Shortcuts are for a keyboard."
		}
		b"GCON_Keypad" => {
			"Drag the selected unit to a tile, or tap {Go to} and then a destination. Tap the marked tile or {Confirm order} to move."
		}
		b"GCON_Hotkeys_Controls" => {
			"On the map, tap the {date} for empire actions. Open the menu at the top left for {Touch controls}."
		}
		_ => "",
	};
	(!more && !lead.is_empty())
		.then(|| lead.to_owned())
		.into_iter()
		.chain(lines.iter().map(move |line| touch(key, text(line))))
}

fn touch(key: &[u8], line: String) -> String {
	match key {
		b"GCON_Hotkeys_Controls" | b"GCON_Hotkeys_Units" => {
			if let Some((action, shortcut)) = line.rsplit_once('\t') {
				let action = action.trim_end();
				let shortcut = shortcut.trim();
				if action == "Add to Production Queue" && shortcut == "Shift+Click" {
					return format!(
						"On the City Display, tap the current project, then {{{action}}} ({{{shortcut}}} with a mouse and keyboard)."
					);
				}
				return format!("{action}  ·  {{{shortcut}}}");
			}
		}
		b"GCON_Landmark_Terrain" => {
			return line.replace(
				"by right-clicking on it",
				"by holding the tile and choosing {Terrain Info}",
			);
		}
		b"GCON_Revolution" => {
			return line.replace("click the \"Government\" button", "tap {Government}");
		}
		b"GCON_Draft" => {
			return line.replace("press the \"Draft\" button", "tap {Draft Citizen}");
		}
		b"GCON_Hurry_Production" => {
			return line.replace("Use the \"Hurry\" button", "Tap {Hurry Production}");
		}
		b"GCON_Air_Missions" if line.contains("command button or hot key") => {
			return "Select the aircraft, tap {Orders}, and choose a mission. If it needs a target, tap a tile within range, then tap {Confirm order}.".into();
		}
		b"GCON_Transport" => {
			if let Some((first, _)) = line.split_once("by right-clicking the unit in the garrison")
			{
				return format!(
					"{first}by tapping the unit in {{Garrison}} and choosing {{Load}}. On the map, use {{Orders}} and {{Load}}."
				);
			}
			return line.replace("use the Load command button", "tap {Orders} and {Load}");
		}
		b"GCON_Espionage_Missions" => {
			if line.contains("in the Opponents area") {
				return "{1 -} Select the target civilization on the left.".into();
			}
			if line.contains("in the Operational Costs area") {
				return "{5 -} Choose how much to spend on the mission.".into();
			}
			return line
				.replace("Click Execute", "Tap {Execute}")
				.replace("click Cancel", "tap {Cancel}");
		}
		b"GCON_Embassies" if line.contains("double-clicking the capital") => {
			return "After learning Writing, tap the {date} on the map, then {Espionage}. Tap the nation on the left to choose a civilization. Select {Diplomatic}, then {Build an Embassy}.".into();
		}
		b"GCON_Specialists" if line.contains("click any square") => {
			if let Some((_, rest)) = line.split_once("all the specialists.") {
				return format!(
					"Tap a worked tile in the city to make an Entertainer. Tap the faces below the map, then tap the Entertainer to cycle through available jobs.{rest}"
				);
			}
		}
		b"GCON_Victory" if line.contains("press the {F8}") => {
			return "To see your progress, tap the {date} on the map, then {Victory Status Screen}.".into();
		}
		b"GCON_Leaders" => {
			return line.replace(
				"press the \"Increase Scientific Output\" button",
				"tap {Orders}, then {Increase Scientific Output}",
			);
		}
		b"PRTO_Settler" | b"PRTO_Worker" => {
			return line.replace("press B.", "tap {Build City}.").replace(
				"click the \"Join City\" button",
				"tap {Orders}, then {Join City}",
			);
		}
		b"PRTO_Paratrooper" | b"PRTO_WWII_Paratrooper" => {
			if let Some((first, rest)) = line.split_once("Press [A] then click")
				&& let Some((_, rest)) = rest.split_once("launch the airdrop.")
			{
				return format!(
					"{first}Tap {{Orders}}, then {{Airdrop}}. Tap a landing tile within range, then {{Confirm order}}.{rest}"
				);
			}
		}
		k if k.starts_with(b"TFRM_") => {
			if let Some((_, instruction)) = line.split_once("by pressing [")
				&& let Some((_, quoted)) = instruction.split_once('"')
				&& let Some((name, rest)) = quoted.split_once("\" button")
			{
				let name = match name {
					"Build Fortification" => "Build Fortress",
					name => name,
				};
				return format!("Select a worker, tap {{Orders}}, then choose {{{name}}}{rest}");
			}
		}
		_ => (),
	}
	line
}

#[cfg(test)]
mod tests {
	use super::touch;

	#[test]
	fn touch_directions_preserve_links_and_scenario_text() {
		let queue = touch(
			b"GCON_Hotkeys_Controls",
			"Add to Production Queue\t\tShift+Click".into(),
		);
		assert_eq!(queue.matches("Add to Production Queue").count(), 1);
		assert!(queue.contains("current project"));
		assert!(queue.contains("Shift+Click"));
		let linked = "From an $LINK<airfield=GCON_Airfields>. Press [A] then click a tile to launch the airdrop. More.";
		let changed = touch(b"PRTO_Paratrooper", linked.into());
		assert!(changed.starts_with("From an $LINK<airfield=GCON_Airfields>. Tap"));
		assert!(changed.ends_with("{Confirm order}. More."));
		let custom = "A guide to the $LINK<marsh=TERR_Marsh>.";
		assert_eq!(touch(b"TFRM_Clear_Wetlands", custom.into()), custom);
		assert_eq!(
			touch(
				b"TFRM_Clear_Wetlands",
				"Work by pressing [C] or the \"Clear Wetlands\" button in a marsh.".into()
			),
			"Select a worker, tap {Orders}, then choose {Clear Wetlands} in a marsh."
		);
	}
}
