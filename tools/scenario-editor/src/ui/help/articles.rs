use super::{Article, Page};

pub(super) const ARTICLES: &[Article] = &[
	Article {
		page: Page::Start,
		title: "Make a scenario",
		steps: &[
			(
				"Create a scenario",
				"Press Ctrl+N to start with the installed rules. You can change the rules or player settings and let the game generate a world at startup.",
			),
			(
				"Use a fixed map",
				"Choose Map → Generate map for a random world or Map → Create blank map for a single terrain. To reuse an existing world, choose File → Import and include the map and its objects.",
			),
			(
				"Set up the game",
				"Press Alt+Enter to set the title, playable civilizations, victory conditions, and player slots. Press Ctrl+R to adjust rules. You can switch pages before applying your changes.",
			),
			(
				"Place the players",
				"On a fixed map, press Space to set the active player. Press S for a starting location, C for a city, or U for units. Select Use brush, then click a tile. Escape returns to selection.",
			),
			(
				"Save and play",
				"Press F8 to check assets. To play your scenario, save the .biq file in Conquests/Scenarios alongside any custom folders, then choose Civ-Content in the game.",
			),
		],
	},
	Article {
		page: Page::Files,
		title: "Open, save, and undo",
		steps: &[
			(
				"Open a scenario",
				"Press Ctrl+O to browse. Reopen a recent scenario from the start screen or File → Open recent. File → Installed scenarios opens Conquests/Scenarios. Campaigns are in Conquests/Conquests.",
			),
			(
				"Save a copy",
				"Ctrl+S saves your current file. The editor asks where to save new scenarios, converted files, and scenarios that change format. Ctrl+Shift+S always asks where to save. If you omit the extension, the editor adds .biq.",
			),
			(
				"Convert older scenarios",
				"Open a .bic or .bix file and save it as a new .biq file. Keep the original and the folders containing any custom files.",
			),
			(
				"Compression",
				"File → Compress on save changes the current scenario. To set the default for new files, press Ctrl+, and choose Compress new scenarios.",
			),
			(
				"Undo and redo",
				"Ctrl+Z undoes one action, such as a brush stroke or an import. Ctrl+Y or Ctrl+Shift+Z redoes it. In a text field these shortcuts affect only that field. Saving keeps your undo history.",
			),
			(
				"Undo changes in a dialog",
				"Revert (Alt+R) restores the values from when you opened City properties, Unit properties, Scenario properties, or Edit rules. This includes changes you already applied in that dialog. Cancel discards only unapplied changes.",
			),
			(
				"Reload or close",
				"File → Revert to saved reloads from disk and clears undo history. Ctrl+W closes the current dialog or scenario. Ctrl+Q quits the editor.",
			),
			(
				"Changes on disk",
				"If another program changes the file, use Ctrl+Shift+S to save your edits under a different name. Ctrl+C copies the full message from a scenario error dialog.",
			),
		],
	},
	Article {
		page: Page::Import,
		title: "Import from another file",
		steps: &[
			(
				"Choose what to replace",
				"Open the destination first. Press Ctrl+I and choose the source scenario. Select the categories to replace. Space toggles a row. Ctrl+A selects all categories and Ctrl+Shift+A clears the selection.",
			),
			(
				"Bring related categories together",
				"For a whole world, include the map and its objects. If the editor cannot match an owner, unit, or resource, include the corresponding rules too.",
			),
			(
				"Match by name or position",
				"The editor matches names and unique Civilopedia entries. Use Match by position (Alt+P) only if both lists have the same order. Check owners and unit types after importing.",
			),
			(
				"Expanded rosters",
				"Import civilizations and units together to copy all unit availability. With only one list, extra civilizations keep access to matching units. Importing an expanded roster converts the destination to Eighty Shields format.",
			),
			(
				"Review and import",
				"Shift+Page Up and Shift+Page Down scroll the details. Ctrl+Enter starts the import. If artwork paths conflict, choose which file to use for those entries. Escape returns to the category list. Ctrl+Z undoes the entire import.",
			),
		],
	},
	Article {
		page: Page::World,
		title: "Generate and replace maps",
		steps: &[
			(
				"Generate a world",
				"Choose Map → Generate map. Choose a preset before changing the dimensions. To repeat a map, use the same rules, dimensions, settings, and seed. Generation replaces the entire map and its objects.",
			),
			(
				"Add a world size",
				"Use Rules → World sizes to add or copy presets. More than five sizes require Eighty Shields. Delete the extra sizes to restore the Conquests list.",
			),
			(
				"Start with one terrain",
				"Map → Create blank map replaces the world with one terrain type. To clear a region while keeping its terrain, select it and press Delete. Scenario → Remove custom map lets the game generate a world at startup.",
			),
			(
				"Width and height",
				"Both dimensions must be even and between 16 and 362. Each row has half as many tiles as the width because the columns alternate between rows. A width of 100 gives 50 tiles per row.",
			),
			(
				"Change the edges",
				"Map → Map settings controls polar ice caps and wrapping. Horizontal wrapping joins east and west. Vertical wrapping joins north and south. Changing the preset here keeps the map dimensions.",
			),
			(
				"Randomize resources in each game",
				"In Map → Map settings, select Randomize resources when starting a new game. Eighty Shields replaces all resources before choosing starting sites. The editor keeps the stored layout, and saved games keep the layout they started with.",
			),
			(
				"Redistribute one feature",
				"Choose Map → Redistribute, then Starting locations, Resources, Goody huts, or Bonus grassland. Each command replaces its own distribution. Check assigned starts afterward.",
			),
		],
	},
	Article {
		page: Page::Crop,
		title: "Crop a map",
		steps: &[
			(
				"Choose the area to keep (F12)",
				"Use Ctrl+Shift+G to see grid coordinates, then choose Map → Crop map. Enter even numbers for all four boundaries so the alternating rows of tiles line up on the new map.",
			),
			(
				"Calculate the new size",
				"The first column and row are included. The end column and row are excluded. For example, a first column of 10 and an end column of 50 give a width of 40. The map must stay at least 16 × 16.",
			),
			(
				"Check the new edges",
				"Cropping removes objects outside the rectangle. Check cities, starting locations, roads, and rivers near the new edges. Ctrl+Z restores the original map.",
			),
		],
	},
	Article {
		page: Page::Find,
		title: "Find on the map",
		steps: &[
			(
				"Find an object (Ctrl+F)",
				"Choose Edit → Find on map. Search for a city, starting location, structure, or unit. Combine words such as a unit type and its owner. Press Enter or double-click a result to center the map and select it.",
			),
			(
				"Go to coordinates",
				"Enter X and Y, for example 33, 5. Even rows contain even columns and odd rows contain odd columns. The first result selects the tile itself. Other results select individual objects on that tile.",
			),
			(
				"Select an object on a crowded tile",
				"Use the inspector or press Ctrl+Up or Ctrl+Down to cycle through the objects. Ctrl+L searches a stack of units by name, owner, or experience. F2 edits the selection. P always opens Tile properties.",
			),
			(
				"Visit cities",
				"Page Up and Page Down go to the previous or next city. On a map without cities, they visit starting locations and units.",
			),
			(
				"See coordinates on the map",
				"Press Ctrl+Shift+G for grid coordinates. Zoom in if the labels are too close together to show them all.",
			),
		],
	},
	Article {
		page: Page::Paint,
		title: "Brushes and selections",
		steps: &[
			(
				"Choose a brush",
				"Press T for terrain, R for a resource, O for an overlay, F for fog of war, or W for tile ownership. Open a list with Alt+Down or F4, type to filter it, and press Enter to choose. Select Use brush.",
			),
			(
				"Paint or erase",
				"Click, drag, or press Enter to paint. Hold Shift to reverse the brush, including with Shift+Enter. Terrain has no erase mode. Keys 1 through 4 choose 1×1, 3×3, 5×5, or 7×7. Ctrl+drag pans.",
			),
			(
				"Fill a region",
				"Press V, then Shift+drag or use Shift with the arrow keys. Ctrl+A selects the whole map. Choose a brush and press Enter to fill the area. Delete clears its contents. Rivers follow edges and cannot fill a region.",
			),
			(
				"Copy, cut, and paste",
				"Use Ctrl+C or Ctrl+X for the selected object, tile, or region. Use Ctrl+Shift+C or Ctrl+Shift+X for a unit stack. Select a destination and press Ctrl+V. A region starts at the first tile in its top row. Cutting leaves the ground in place.",
			),
			(
				"Paste into another scenario",
				"Open the destination without quitting. Match rules and owners before pasting. A copied forest keeps the terrain underneath it. If the new city would create a second capital for one owner, review the palace change. Copied text and map contents use separate clipboards.",
			),
			(
				"Edit a single tile",
				"Press P for tile properties. Use the controls for resources, improvements, markers, ownership, fog, and river edges. Changing terrain can remove incompatible objects. Review the warning before applying.",
			),
		],
	},
	Article {
		page: Page::Rivers,
		title: "Rivers and overlays",
		steps: &[
			(
				"Trace a river",
				"Press O and choose River. Click a corner surrounded by land, then nearby corners to connect them. Alt+Arrow picks a corner of the selected tile. You can also drag along tile edges or use Tile properties (P) for individual edges. Hold Shift to erase.",
			),
			(
				"Roads and improvements",
				"Choose an overlay for roads, railroads, mines, and irrigation. Railroads need roads. Mines and irrigation replace one another. Some terrain types exclude certain improvements.",
			),
			(
				"Remove features",
				"Right-click a tile or press Shift+F10. When several features are present, open Remove from tile. All overlays removes starts and structures too. It leaves resources, units, and cities in place.",
			),
			(
				"Add markers",
				"Use overlays for goody huts, barbarian camps, victory locations, ruins, and pollution. Turn on View → Map layers → Map markers to see them.",
			),
			(
				"Ownership",
				"Set an active player with Space before placing a colony or other owned structure. W changes territory on tiles. To change objects themselves, use their right-click menus.",
			),
		],
	},
	Article {
		page: Page::Objects,
		title: "Place and move objects",
		steps: &[
			(
				"Choose the owner",
				"Space sets the active player. A player slot follows whichever civilization occupies that place in the game. A civilization assignment always refers to that civilization.",
			),
			(
				"Place an object",
				"Right-click a tile and choose a placement command. When several placements are possible, open Place here. To place several objects, use a brush. C selects cities, U units, and S starting locations. Map → Colony or structure offers the other placements.",
			),
			(
				"Use a placement brush",
				"Select Use brush, then click a tile or move with the arrow keys and press Enter. Press Escape when you finish. When zoomed out, click a × marker to select a starting location.",
			),
			("Multiple starting locations", crate::forms::map::START_HINT),
			(
				"Edit the right object",
				"Right-click an object, its label, or its entry in the inspector. With the object selected, Shift+F10 opens the same menu. F2 opens properties for a city or unit and changes the owner of a start or structure. P opens Tile properties.",
			),
			(
				"Move, reassign, or delete",
				"Choose Move, then click the destination or use the arrow keys and Enter. Escape cancels the move. Reassign all objects changes ownership across the tile. Delete removes the selected object. With a tile or region selected, Delete clears its contents and keeps the terrain.",
			),
		],
	},
	Article {
		page: Page::Cities,
		title: "Cities and capitals",
		steps: &[
			(
				"Choose a name",
				"Right-click the city or its label and choose City properties. Alt+N lists unused names for the owner. Alt+A switches automatic naming on or off. With Automatic enabled the game names the city at startup.",
			),
			(
				"Change owners",
				"Alt+O opens the owner list. Ctrl+Tab switches between civilizations and player slots. Type to filter and use the arrow keys and Enter to choose.",
			),
			(
				"Set population and culture",
				"The preview follows the scenario’s size thresholds and border settings. Population can range from 1 to 255. Culture cannot be negative.",
			),
			(
				"Add buildings",
				"Press Ctrl+F to search improvements and wonders. Click a row or press Enter to toggle it. Walls and other buildings with bombard defense give towns a wall on the map.",
			),
			(
				"Palace and capital",
				"Palace marks the capital with a star and normally moves it from the previous city. Choose Keep other possible capitals (Alt+K) to let the game choose among them at setup.",
			),
			(
				"Finish",
				"Ctrl+Enter applies all changes together. Escape closes an open list first, then cancels the dialog.",
			),
		],
	},
	Article {
		page: Page::Units,
		title: "Units and stacks",
		steps: &[
			(
				"Place a stack",
				"Press U, choose the unit type, experience, strategy, and quantity, then place the stack. A count on the map includes all units on that tile. Ships need water or a city. Land units need land. Aircraft can occupy any tile.",
			),
			(
				"Choose a unit in a stack (Ctrl+L)",
				"Press Ctrl+L or right-click the unit count and select Choose unit in stack. Search by name, owner, or experience. Press Enter or double-click a unit to open its actions. You can also select it in the inspector.",
			),
			(
				"Edit one unit",
				"F2 opens Unit properties. Ctrl+Page Up and Ctrl+Page Down switch between units. For a military leader with a civilization, use Choose to pick a name.",
			),
			(
				"Move or reassign a stack",
				"Right-click the stack or press Shift+F10. Open Unit stack for Move, Copy, Cut, Change owner, or Delete. Reassign all objects also changes other objects on the tile.",
			),
			(
				"Ships in port",
				"Ships in port move, copy, and cut with their city. Deleting the city removes those ships after confirmation.",
			),
			(
				"Edit a type",
				"Rules → Units changes the shared design. Adjust cost, combat, movement, abilities, availability, and AI strategies there. Use Scenario → Player properties for starting forces.",
			),
		],
	},
	Article {
		page: Page::Players,
		title: "Players and starting forces",
		steps: &[
			(
				"Set the number of players",
				"Open Scenario properties with Alt+Enter. Set Player slots for the number of participants, up to 31. Use Playable civilizations to choose which civilizations can take those slots.",
			),
			(
				"Assign a slot",
				"On the Players page, choose Customize players if the game still assigns the slots. Select a player. For opponents, Unassigned allows a choice at setup, Random forces a draw, and a named civilization reserves that choice. Human players can choose an available civilization.",
			),
			(
				"Customize a start",
				"Set human control, difficulty, government, initial era, and treasury. Future Era grants all advances that belong to an era. Override civilization defaults lets you change the leader, team color, and free advances. Keep existing overrides or copy the chosen civilization’s defaults.",
			),
			(
				"Starting forces",
				"Choose Unit types to add units, then Done to edit their counts. Set a count to zero to remove a group. If both starting units are the same, you can edit their counts separately.",
			),
			(
				"Reset or remove assignments",
				"Reset replaces each player’s settings with scenario defaults. Use defaults removes custom player data and lets the game assign players. Check owners and starting locations after changing slots.",
			),
		],
	},
	Article {
		page: Page::Scenario,
		title: "Scenario, victory, and time",
		steps: &[
			(
				"Describe the game",
				"Alt+Enter opens Scenario properties. Enter the title and description players will see. Set search folders for custom files in the order the game should try them, one per line.",
			),
			(
				"Set rules for this game",
				"Turn off Let players choose game rules to require options such as regicide or victory point scoring. Changing an individual option does this for you. Review automatic placement of kings, capture units, and victory locations when placing them yourself.",
			),
			(
				"Decide how players win",
				"Open Victory and scoring. While players can choose, the checks show the usual victory types. Change any check to enforce the list. You can also adjust thresholds, point values, and capture rules. For victory points, also enable scoring on the Scenario page.",
			),
			(
				"Control time and disasters",
				"Set the start date, turn limit, and time periods on Calendar and timers. Use Disasters to configure plague and volcanoes. Ctrl+Tab moves through the pages.",
			),
		],
	},
	Article {
		page: Page::Alliances,
		title: "Diplomacy and alliances",
		steps: &[
			(
				"Set the participants",
				"Select the playable civilizations on the Scenario page first. Open Locked alliances to name up to four groups. Choose a group under Alliance members and check its civilizations. Press Ctrl+Enter or click Done to move them into that alliance. Escape cancels the group edit. Use By civilization to switch one member or leave it at No alliance.",
			),
			(
				"Choose opponents",
				"Check a pair under Permanent wars to keep those two alliances at war. Choose Individual for separate scores or Coalition to combine each alliance’s scores and victory points.",
			),
			(
				"Adjust diplomacy",
				"Under Players you can give a slot starting embassies. Rules → Civilizations controls aggression and government preferences. Diplomat and spy missions have their own Rules page.",
			),
		],
	},
	Article {
		page: Page::Rules,
		title: "Edit rules and dependencies",
		steps: &[
			(
				"Find a rule",
				"Press Ctrl+R or open a category from Rules. Ctrl+L searches entries. Ctrl+F finds a field or choice on the current page. For example, search for Blitz on the Units page and open Unit abilities to go straight to it.",
			),
			(
				"Select several choices",
				"Press Enter to toggle a choice. Select matches and Clear matches affect only the filtered entries. Ctrl+A selects all matches when the list has focus or the search is empty. Ctrl+Shift+A clears matches. Ctrl+Enter accepts the list. Escape restores the previous selection.",
			),
			(
				"Add or rename",
				"Choose Add or press Insert for default settings. To start from a similar entry, select it and choose Add copy or Ctrl+D. To rename an entry, edit its name in the first group. Only some categories allow adding or deleting entries.",
			),
			(
				"Change research and upgrade paths",
				"The editor hides choices that would create a loop. A prerequisite advance must belong to the same era or have no era. Changing an era shows which prerequisite links would be removed. Cancel keeps those links.",
			),
			(
				"Change what terrain allows",
				"Before a terrain rule removes cities, ships in port, resources, or improvements, review the affected items. Cancel to edit the rule. Escape from the main dialog discards all changes since the last Apply.",
			),
			(
				"Change unit classes and resource types",
				"Upgrades stay in the same class. Only land units can be starting units. Only luxury and strategic resources can be required. Review any affected rules and map objects before confirming a change. Use Page Up and Page Down to read a long list.",
			),
			(
				"Remove an entry",
				"Ctrl+Shift+Delete offers replacements for references in rules, player settings, and map objects. Pick an existing entry or clear optional uses. Required references need a replacement. A unit upgrade or technology prerequisite cannot form a loop.",
			),
			(
				"Keep or replace custom rules",
				"Applying the first rule change stores a complete set in your scenario. Clear custom rules inherits the installed rules at game setup. Restore default rules puts an editable copy of those rules in your file.",
			),
		],
	},
	Article {
		page: Page::Roster,
		title: "Expand the roster",
		steps: &[
			(
				"Preserve an ordinary copy",
				"Use Scenario → Expanded roster, or confirm when adding the 32nd playable civilization. The original game and editor cannot open BIQ 13.00 files. When the format changes, Save suggests a separate file.",
			),
			(
				"Convert an existing roster",
				"If the original editor saved an extra civilization, accept the prompt to separate its unit access from the barbarians. To go back to Conquests, keep at most 31 civilizations plus barbarians, remove embedded artwork, turn off Expanded roster, and remove any extra world sizes.",
			),
			(
				"Create a civilization",
				"Open Rules → Civilizations, select a template, and press Ctrl+D. Give the copy a unique name. You can have up to 63 playable civilizations plus the barbarians. The number of players in a game stays at 31 or fewer.",
			),
			(
				"Give it an identity",
				"Review the noun, adjective, leader, colors, city names, traits, free advances, and artwork. A copy starts with its template’s unit access. Add gives a new civilization access to all units. Check availability under Rules → Units to give it different units.",
			),
			(
				"Make it playable",
				"Confirm the civilization is in Playable civilizations in Scenario properties. Under Players you can assign it to a slot or leave the slot Unassigned. Place a start or a city for it if you use a custom map.",
			),
			(
				"Check the result",
				"Save and reopen your copy. Start the scenario in Eighty Shields to check setup, leader art, and production. Keep expanded scenarios separate from ordinary Conquests scenarios.",
			),
		],
	},
	Article {
		page: Page::Assets,
		title: "Assets and Civilopedia",
		steps: &[
			(
				"Browse existing artwork",
				"Choose a similar template when adding an entry. Use Choose or Alt+Down beside a supported field to browse artwork. Type to filter the list. Press Enter or double-click to use a result.",
			),
			(
				"Connect the artwork",
				"A Civilopedia entry is a key used by the game to find pictures and text. Keep the existing key when sharing art. Give your entry a distinct key if you add custom artwork.",
			),
			(
				"Check assets (F8)",
				"Apply your changes and press F8 to check portraits, icons, wonder pictures, and leader animations. For each unit, the editor checks every action’s animation and sound, including samples used by AMB files. It also checks palettes and alternate unit folders.",
			),
			(
				"Fix a missing or unreadable file",
				"Type a name, action, or filename to filter results. Press Enter or double-click a result to edit its rule. For a unit action, check the animation or sound path in the unit’s INI file. Press F8 again after fixing the rule or file.",
			),
			(
				"Include custom files",
				"Add your folders in Scenario properties → Search folders. When moving a scenario, keep the art and text folders it relies on. Saving a .biq file does not copy pictures, sounds, or animations.",
			),
			(
				"Expanded scenarios",
				"The BIQ 13.00 format lets you add extra PediaIcons entries for portraits, icons, and animation folders. After giving a civilization or unit a new Civilopedia entry, use Fill from or Ctrl+Shift+K to fill empty artwork paths. Installed artwork takes priority.",
			),
		],
	},
	Article {
		page: Page::View,
		title: "View and preferences",
		steps: &[
			(
				"Pan and zoom",
				"Drag with the middle mouse button to pan in any mode. You can also drag in Select mode or use Ctrl+drag with a brush. Scroll to zoom at the pointer or press + and −. Press 0 to fit the map or Ctrl+1 for actual size. View → Zoom level offers Fast zoom for large maps.",
			),
			(
				"Grid, coordinates, and yields",
				"G or Ctrl+G toggles the grid. Ctrl+Shift+G shows coordinates. Zoom in to see labels on more tiles. Y shows food and shield icons. Press Ctrl+F to find a tile or object.",
			),
			(
				"Map layers and colors",
				"Use View → Map layers to show or hide labels, territory, and other features. Ctrl+Shift+M toggles Clean map. Choose View → Map colors or press ~ to cycle through colors. These settings affect only the preview.",
			),
			(
				"Sidebar and inspector",
				"Ctrl+B toggles the sidebar. Tab or F6 cycles through the map, minimap, and inspector. In the inspector, use the arrows to select a row. Press Enter or double-click to edit. Escape returns to the map.",
			),
			(
				"Minimap",
				"M toggles the minimap. Click or drag to pan. Right-click or press Shift+F10 to show terrain, territory, or an owner. Crosses mark starts. With the minimap focused, use arrows to pan and Enter to select the center tile.",
			),
			(
				"Set defaults",
				"Use View to show the toolbar or status bar. Press Ctrl+, to change the defaults for bonus grassland, compression, and fast zoom. Choose Restore defaults, then OK to reset view preferences.",
			),
		],
	},
	Article {
		page: Page::Keyboard,
		title: "Keyboard shortcuts",
		steps: &[
			(
				"Menus",
				if cfg!(target_os = "macos") {
					"Press Control-F2 or Fn-Control-F2 to focus the menu bar. Use the arrow keys to navigate, Return to choose an item, and Escape to dismiss the menu. Settings is in the Scenario Editor menu."
				} else {
					"F10 opens the menu bar. Alt+F opens File, and the other menus use their first letter too. Use arrows to navigate or type the first letter of an item. Right opens a submenu. Left or Escape returns to its parent. Enter activates the highlighted item."
				},
			),
			(
				"Map",
				"Use the arrows to select a tile, Enter to use the current tool, and Shift+F10 for actions. Ctrl+F finds an object or coordinates. F2 edits the selection. P opens Tile properties. V returns to selection. Escape cancels the active tool.",
			),
			(
				"Properties and rules",
				"Tab and Shift+Tab move between controls. Ctrl+Tab changes page. Ctrl+Page Up and Ctrl+Page Down switch entries. Ctrl+F finds a field. Ctrl+L searches entries. Ctrl+Enter accepts the dialog. Escape closes an open list first.",
			),
			(
				"Lists",
				"Up and Down change a drop-down value. Type to search, or open the list with Alt+Down or F4. Press Enter to choose or Escape to cancel. In a checklist, Enter toggles a choice and Ctrl+Enter accepts the list.",
			),
			(
				"Numbers",
				"Up and Down change a number by one step. Hold Shift to change it by ten steps. Map dimensions and crop boundaries move in steps of two.",
			),
			(
				"Text",
				"Double-click a word or triple-click a line. Ctrl+Left and Ctrl+Right move by word. Hold Shift to extend the selection. Ctrl+A selects all. Ctrl+X, Ctrl+C, and Ctrl+V cut, copy, and paste.",
			),
			(
				"Help",
				"F1 opens help for the current task. Type to search, or press Ctrl+F to return to the search field. Up and Down choose a topic. Page Up and Page Down scroll the article. Escape returns to your work.",
			),
		],
	},
	Article {
		page: Page::About,
		title: "About the editor",
		steps: &[
			(
				"Eighty Shields Scenario Editor",
				concat!(
					"Version ",
					env!("CARGO_PKG_VERSION"),
					" · Built with Rust and GPUI."
				),
			),
			(
				"Scenario formats",
				"Open Civilization III, Play the World, and Conquests scenarios. Save in Conquests BIQ format or use the Eighty Shields extension for expanded rosters or extra world sizes.",
			),
			(
				"Game files",
				"The editor uses the installed rules and art for previews. It writes your changes to the scenario you save and keeps editor preferences separately.",
			),
		],
	},
];
