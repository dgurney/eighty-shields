//! The main screen, the form (C3X's Main_Screen_Form, the global
//! main_screen) that shows the map, takes the player's keys and clicks and
//! turns them into the game's commands, and the messages it shows on the
//! map; and its interface (C3X's Main_GUI).

use civ3_base::{Fields, FixedString, Vtable};
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;
use civ3_engine::timer::EngineTimer;
use civ3_game::city::CityRef;
use civ3_game::engine::dataio::DataIOBase;
use civ3_game::unit::UnitRef;
use civ3_game::unit_id_list::{UnitIdList, UnitIdNodeRef};

use crate::animator_state::Animator;
use crate::controls::Button;
use crate::engine::form::Form;
use crate::engine::window::ProgressWindow;
use crate::map_view::{MapView, Point16};
use crate::popup::GamePopup;
use crate::state::UiCx;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// A message shown on the map (C3X's MapMessage), 0x170 bytes: its text
/// above a tile, shown from shown_at for `duration` milliseconds of
/// timeGetTime's, and drawn by the animator while it is in its messages.
/// Its constructor (0x004ee490) and its methods are
/// `crate::main::map_messages`'s.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct MapMessage {
	/// map_message_vtable (0x0066b6e0)
	pub vtable: Vtable,
	/// 0x004, set for its first second, which a waiting show waits out
	pub waiting: u8,
	/// 0x008, the font its text is drawn in
	#[layout(offset = 0x8)]
	#[hash(skip)]
	pub font: Option<DrawingFontRef>,
	/// 0x00c, 0x80000000 as the turns start [what: not known]
	pub flags: u32,
	/// 0x010, its text style's second colour, -1 as the turns start
	/// [guess: none]
	pub back_color: i32,
	/// 0x014, white: 0x80007fff (RGB555's)
	pub color: u32,
	/// 0x018, the tile it is shown above
	pub x: i32,
	/// 0x01c
	pub y: i32,
	/// 0x020, its slot in the animator's messages
	pub index: i32,
	/// 0x024, shown half a tile lower, off another message
	pub lowered: u8,
	/// 0x025, its tile is on the screen, and `rect` its place
	pub on_screen: u8,
	/// 0x026
	pub shown: u8,
	/// 0x028, left, top, right and bottom on the screen, or 0s
	#[layout(offset = 0x28)]
	pub rect: [i32; 4],
	/// 0x038, its first second's end, then the restart of its time
	#[hash(skip)]
	pub timer: EngineTimer,
	/// 0x068, cleared as the animator ends it
	pub text: FixedString<0x100>,
	/// 0x168
	pub shown_at: u32,
	/// 0x16c, in milliseconds
	pub duration: u32,
}

impl MapMessage {
	pub const size: u32 = 0x170;
	/// The offset of its timer in it.
	pub const timer_offset: u32 = 0x38;
}

/// The selected unit, in an object of its own (current_unit_holder_vtable,
/// 0x0066b548), as the main screen's constructor inlines it: no unit; its
/// destructor (0x004ee550) puts its vtable back and clears the unit.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct CurrentUnitHolder {
	pub vtable: Vtable,
	/// The selected unit, or null.
	#[hash(reference)]
	pub current_unit: Option<UnitRef>,
}

/// The tiles to redraw, in an MSVC 6 vector of their four-byte places: its
/// allocator, an empty class's byte that nothing reads, then its first,
/// last and end (at 4, 8 and 0xc), whose places in order are `places`; the
/// room past the last is not kept, as nothing reads it.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
#[layout(size = 0x10)]
pub struct MapRedrawList {
	pub allocator: u8,
	/// 0x04
	#[layout(offset = 0x4)]
	#[hash(skip)]
	pub places: Vec<Point16>,
}

/// A unit command's button on the main screen's interface (C3X's
/// Command_Button), 0x6dc bytes: a button, of the button's class, the
/// command it issues and the index of its text among the interface's
/// command texts.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct CommandButton {
	#[hash(skip)]
	pub button: Button,
	/// 0x6d4, UnitType::Actions' word and bit
	pub command: u32,
	/// 0x6d8
	pub text: i32,
}

/// What a notice's click runs (MainGui::show_notice's action, a cdecl
/// function of an int): the summaries' callbacks, the culture advisor or
/// the foreign one opened unless the summary was closed.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum NoticeAction {
	summary_open_culture_advisor,
	summary_open_foreign_advisor,
}
civ3_base::pointer_layout!(NoticeAction);

impl NoticeAction {
	pub const fn address(self) -> u32 {
		use civ3_base::symbols::functions;
		match self {
			NoticeAction::summary_open_culture_advisor => functions::summary_open_culture_advisor,
			NoticeAction::summary_open_foreign_advisor => functions::summary_open_foreign_advisor,
		}
	}

	pub fn call(self, cx: &mut UiCx<'_>, closed: i32) {
		match self {
			NoticeAction::summary_open_culture_advisor => {
				crate::main::travelers_report::summary_open_culture_advisor(cx, closed)
			}
			NoticeAction::summary_open_foreign_advisor => {
				crate::main::travelers_report::summary_open_foreign_advisor(cx, closed)
			}
		}
	}
}

/// `civ3::MainGui` (vtable main_gui_vtable, 0x0066b570; its surface's
/// main_gui_part_vtable, 0x0066b558), the main screen's interface at its
/// 0x5450 (C3X's Main_GUI, which the screen's code calls its units'
/// control): a form with the command buttons, the map's navigator and the
/// unit's status panel, 0x28cfc bytes.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct MainGui {
	#[hash(skip)]
	pub form: Form,
	/// 0x00574, the notice it shows without waiting (MainGui::show_notice):
	/// the popup, set as it shows
	#[hash(skip)]
	pub notice: Option<WindowId>,
	/// 0x00578, the mood of the advisor whose picture its players' panel
	/// shows with the notice, which picks the picture of advisor_sprites
	/// by the screen player's era
	pub notice_mood: i32,
	/// 0x0057c, that advisor (0 to 5, 6 for none)
	pub notice_advisor: i32,
	/// 0x00580, set as MainGui::open_progress opens its progress window,
	/// which MainGui::log_progress steps
	pub progress_open: u8,
	/// 0x00581, the pointer is on the players' panel's toggle (its mouse's
	/// move), cleared as the panel is laid out
	pub toggle_hovered: u8,
	/// 0x00582, the players' panel lists its rows (its toggle's)
	pub players_expanded: u8,
	/// 0x00583, set once MainGui::place_boxes placed its boxes
	pub boxes_placed: u8,
	/// 0x00584, the status panel's end of the turn is shown [guess]
	pub unknown_584: u8,
	/// 0x00585, set once it opened (C3X's is_enabled)
	pub open: u8,
	/// 0x00586
	pub notice_shown: u8,
	/// 0x00587, which the left button's release anywhere clears (the
	/// screen's and its own, MainGui::on_left_released), and the message
	/// log's code sets [what: not known]
	pub unknown_587: u8,
	/// 0x00588, the pointer is on a mark of the players' panel (its
	/// mouse's move)
	pub mark_hovered: u8,
	/// 0x0058c, how its command buttons are laid out, which Backspace
	/// toggles (MainGui::toggle_units_control): 0 in rows of 14 on its
	/// third box, 1 in three columns of 14 at its fourth box's right;
	/// others make none
	#[layout(offset = 0x58c)]
	pub units_control: i32,
	/// 0x00590, the message log: its texts by slot (twelve in turn, and a
	/// thirteenth that the check of the newest against the last reads for
	/// slot 0, which holds the advisors' button's tooltip)
	pub messages: [FixedString<0x100>; 13],
	/// 0x01294, the texts of its own buttons, Text\labels.txt's
	/// #INTERFACE_LABELS (MainGui::load_art)
	#[layout(offset = 0x1294)]
	pub labels: [FixedString<0x104>; 26],
	/// 0x02cfc, the menu's button's tooltip
	pub menu_tooltip: FixedString<0x104>,
	/// 0x02e00, the Civilopedia's button's tooltip
	pub civilopedia_tooltip: FixedString<0x104>,
	// The paths of the pictures that MainGui::load_art read last, each as
	// the scenario resolved it: it reads one again only where the scenario
	// resolves it to another path, case aside.
	/// 0x02f0c, the x_cycle buttons' (normal, rollover, select, alpha)
	#[layout(offset = 0x2f0c)]
	pub loaded_cycle_buttons: [FixedString<0x104>; 4],
	/// 0x0331c, the next turn's (color, alpha)
	pub loaded_next_turn: [FixedString<0x104>; 2],
	/// 0x03524
	pub loaded_global_warming: FixedString<0x104>,
	/// 0x03628, the boxes' (right, left and trans, each color and alpha)
	pub loaded_boxes: [FixedString<0x104>; 6],
	/// 0x03c40, the menu buttons' and their alpha
	pub loaded_menu_buttons: [FixedString<0x104>; 2],
	/// 0x03e48, the player list's arrows' (alpha, rollover, select)
	pub loaded_player_list_arrows: [FixedString<0x104>; 3],
	/// 0x04154
	pub loaded_player_list_bar: FixedString<0x104>,
	// The commands' texts are at command_texts by CommandButton::text, a
	// command's index among all 59 of them plus 6, which reaches
	// unit_actions; the six before it are these paths
	// (`MainGui::command_text`).
	/// 0x04258, the player list's parts'
	pub loaded_player_list_parts: FixedString<0x104>,
	/// 0x0435c, Text\labels.txt's
	pub loaded_labels: FixedString<0x104>,
	/// 0x04460: normal, alpha, rollover, highlighted
	pub loaded_buttons: [FixedString<0x104>; 4],
	/// 0x04870, the commands' texts, Text\labels.txt's #UNIT_ACTIONS
	pub unit_actions: [FixedString<0x104>; 59],
	// Its buttons: the advisors', the menu's, the map's (geography), the
	// Civilopedia's, then the map navigator's eight.
	/// 0x0845c
	#[hash(skip)]
	pub advisors_button: Embedded<Button>,
	/// 0x08b30
	#[hash(skip)]
	pub menu_button: Embedded<Button>,
	/// 0x09204
	#[hash(skip)]
	pub map_button: Embedded<Button>,
	/// 0x098d8
	#[hash(skip)]
	pub civilopedia_button: Embedded<Button>,
	/// 0x09fac: previous city, the cities' mode, next city, previous unit,
	/// the units' mode, next unit, the group's move, the like units' move
	#[hash(skip)]
	pub navigator_buttons: [Embedded<Button>; 8],
	/// 0x0d64c, the buttons that open the diplomacy, espionage, palace,
	/// victory status and spaceship screens and a new game
	/// (MainGui::button_press's 1 to 6)
	#[hash(skip)]
	pub screen_buttons: [Embedded<Button>; 6],
	/// 0x0ff44, closed with them by MainGui::close_gui [what: not known]
	#[hash(skip)]
	pub button_ff44: Embedded<Button>,
	/// 0x10618, its font of 12 points (font_get's, as MainGui::start
	/// opens it)
	#[hash(skip)]
	pub font_12: Option<DrawingFontRef>,
	/// 0x1061c, of 16
	#[hash(skip)]
	pub font_16: Option<DrawingFontRef>,
	/// 0x10620, three more of 12 points [what: not known]
	#[hash(skip)]
	pub fonts_12: [Option<DrawingFontRef>; 3],
	/// 0x1062c, the cursor before MainGui::open_progress's wait cursor
	pub saved_cursor: u32,
	/// 0x10630, the slot of the log's next message, 0 to 11
	pub next_message: i32,
	/// 0x10634, the times the unit box prompted the end of the turn in a
	/// row, which sound the first three (MainGui::draw_unit_box)
	pub end_turn_alerts: i32,
	/// 0x10638, the navigator's cities' mode, 0 or 1
	pub city_mode: i32,
	/// 0x1063c, the id of the selected unit as it last painted (-1 for
	/// none)
	pub painted_unit: i32,
	/// 0x10640, -1 as MainGui::create_command_buttons makes its buttons
	/// [what: not known]
	pub unknown_10640: i32,
	/// 0x10644, the unit its status panel's picture shows: -1 from a
	/// change of the selected unit, which the picture's drawing sets again
	pub picture_unit: i32,
	/// 0x10648, the group's move takes the units of its type only
	pub like_units: i32,
	/// 0x1064c, whether the pointer was on the end of the turn's box of the
	/// status panel (its mouse's move), which draws the box anew as it
	/// changes
	pub end_turn_hovered: i32,
	/// 0x10650, and whether it is
	pub end_turn_hover: i32,
	/// 0x10654, the unit box's picture of the end of the turn, image 39 +
	/// it: 0 waiting, 1 the prompt off, 2 on (MainGui::draw_unit_box); 1 as
	/// its navigator's buttons are made
	pub end_turn_picture: i32,
	/// 0x10658, the navigator's units' mode, 0 or 1
	pub unit_mode: i32,
	/// 0x1065c, the places of the log's messages, the newest first
	pub message_x: [i32; 12],
	/// 0x1068c
	pub message_y: [i32; 12],
	/// 0x106bc, the next of them that Shift-J jumps to (MainGui::log_jump)
	pub jump_at: i32,
	/// 0x106c0, by slot, timeGetTime's as it was added
	pub message_time: [u32; 12],
	/// 0x106f0, by slot, the player who sent a chat message (0 to 31), or
	/// the colour of another (MainGui::log_add's, negative); -1 for none
	pub message_from: [i32; 12],
	/// 0x10720, the map's navigator (globals::map_view)
	#[hash(skip)]
	pub navigator: MapView,
	/// 0x1123c, the popup a notice's action is run with
	/// (MainGui::click_players_panel)
	#[hash(skip)]
	pub notice_window: Embedded<GamePopup>,
	/// 0x138f0, the progress window that MainGui::open_progress opens
	#[hash(skip)]
	pub progress: Embedded<ProgressWindow>,
	/// 0x13f18, the players' panel's toggle of its rows, a RECT
	/// (MainGui::lay_out_players_panel)
	pub players_toggle: [i32; 4],
	/// 0x13f28, a box beside it [what: not known]
	pub players_box_13f28: [i32; 4],
	/// 0x13f38, where it draws the navigator
	pub navigator_rect: [i32; 4],
	/// 0x13f58, a square of 25 pixels inside its second box's corner, as
	/// MainGui::create_command_buttons sets it [what: not known]
	#[layout(offset = 0x13f58)]
	pub unknown_13f58: [i32; 4],
	/// 0x13f68, its eight rows' marks, which a click toggles
	/// (mp_player_marks), each a RECT
	pub players_marks: [[i32; 4]; 8],
	/// 0x13fe8, the unit's status panel (C3X's Unit_Status_Rect)
	pub status_left: i32,
	/// 0x13fec
	pub status_top: i32,
	/// 0x13ff0
	pub status_right: i32,
	/// 0x13ff4
	pub status_bottom: i32,
	/// 0x13ff8, the other six of the seven boxes that MainGui::place_boxes
	/// places (the status panel is the first), each its left, top, right
	/// and bottom
	pub boxes: [[i32; 4]; 6],
	/// 0x14058, beside the marks [what: not known]
	pub players_rows: [[i32; 4]; 8],
	/// 0x140d8, the game's end's picture (Art\interface\gameEnd.pcx)
	#[hash(skip)]
	pub game_end_image: Held<Sprite>,
	/// 0x14104, the player list's divider [guess: a line one pixel wide]
	#[hash(skip)]
	pub player_list_divider: Held<Sprite>,
	/// 0x14130, its sprites, 0x2c bytes each: the buttons' alpha first
	#[hash(skip)]
	pub images: [Held<Sprite>; 252],
	/// 0x16c80, reset by the pointer handlers
	#[hash(skip)]
	pub timer: EngineTimer,
	/// 0x16cb0
	#[hash(skip)]
	pub second_timer: EngineTimer,
	/// 0x16ce0
	#[hash(skip)]
	pub notice_action: Option<NoticeAction>,
	/// 0x16ce4
	#[hash(skip)]
	pub command_buttons: [Embedded<CommandButton>; 42],
}

impl MainGui {
	// The command buttons' pictures: three rows (normal, under the mouse,
	// pressed [C3X's]) of all 59 commands', from the orders' first; and the
	// buttons' alpha.
	pub const command_row: u32 = 59;
	pub const command_images: u32 = 60;
	pub const alpha_image: u32 = 0;
	// The other pictures that MainGui::load_art cuts, by their first index:
	// the menu buttons' third column, the console's buttons, the x_cycle
	// buttons (eight parts, each of the four pictures), the next turn's
	// states and their alpha, the menu buttons' alpha and their first two
	// columns, the boxes, the global warming's states and the player list's
	// pieces.
	pub const menu_third_images: u32 = 1;
	pub const console_images: u32 = 4;
	pub const cycle_images: u32 = 7;
	pub const next_turn_images: u32 = 39;
	pub const next_turn_alpha_images: u32 = 42;
	pub const menu_alpha_images: u32 = 45;
	pub const menu_first_images: u32 = 48;
	pub const menu_second_images: u32 = 51;
	pub const box_images: u32 = 54;
	pub const global_warming_images: u32 = 237;
	pub const player_list_images: u32 = 240;
	/// The buttons' indexes that MainGui::button_press takes past the
	/// command buttons' (C3X's Main_GUI_Buttons), from the map's.
	pub const first_button: i32 = 0x2a;
	/// The offsets of its two timers in it.
	pub const timer_offset: u32 = 0x16c80;
	pub const second_timer_offset: u32 = 0x16cb0;

	/// A sprite of `images`, by its index.
	pub fn image(&self, k: u32) -> SpriteRef {
		self.images[k as usize].0
	}

	/// The text of a command button's `text` index: its index among the
	/// paths from 0x4258 (the player list's parts', the labels', the four
	/// buttons'), which runs on into the commands' texts at 6, as the
	/// original's 0x104-byte strides from loaded_player_list_parts do.
	pub fn command_text(&self, index: i32) -> &FixedString<0x104> {
		match index {
			0 => &self.loaded_player_list_parts,
			1 => &self.loaded_labels,
			2..=5 => &self.loaded_buttons[(index - 2) as usize],
			_ => &self.unit_actions[(index - 6) as usize],
		}
	}
}

/// The main screen's CNSL record (vtable main_screen_cnsl_vtable), its
/// second base, at the screen's 0x574: a DataIO with no fields of its own,
/// whose block is the screen's fields from 0x4dbc to 0x4e9f, which its
/// transfer (`ui::console_fields`) moves one by one.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct ConsoleRecord {
	pub io: DataIOBase,
}

/// `civ3::MainScreen` (vtable main_screen_vtable, 0x0066b3d8; its surface's
/// main_screen_part_vtable, 0x0066b3c4), its form and its CNSL record
/// (its second base, at 0x574), 0x2fca8 bytes.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct MainScreen {
	#[hash(skip)]
	pub form: Form,
	/// 0x574
	pub cnsl: ConsoleRecord,
	/// 0x0590
	#[hash(skip)]
	pub map_messages: [MapMessage; 50],
	/// 0x4d70
	pub current_unit_holder: CurrentUnitHolder,
	// A click's: set by a double click, so that the left button's press it
	// ends takes no other action; what the click came on, the part of a
	// city's box (MainScreen::city_box_at's, -1 for none), its city and
	// the unit there; and the timer that waits out a double click before a
	// click on a city's box selects the tile.
	/// 0x4d78
	pub double_clicked: u8,
	/// 0x4d7c, or null
	#[layout(offset = 0x4d7c)]
	#[hash(reference)]
	pub clicked_city: Option<CityRef>,
	/// 0x4d80
	pub clicked_box_part: i32,
	/// 0x4d84, or null
	#[hash(reference)]
	pub clicked_unit: Option<UnitRef>,
	/// 0x4d88
	#[hash(skip)]
	pub click_timer: EngineTimer,
	/// 0x4db8, 0 to 2, which + and - change (C3X's scroll_speed)
	pub scroll_speed: i32,
	/// 0x4dbc, the player whose screen it is
	pub screen_player: i32,
	// The city site that a unit that can found a city shows
	// (MainScreen::draw_city_site): the unit and the tile its sides were
	// worked out for, the unit -1 as a unit is selected and at a new game;
	// and of each of the site's 21 tiles, by neighbour index, the sides of
	// the four diagonal neighbours on which the site's border runs.
	/// 0x4dc0
	pub site_unit: i32,
	/// 0x4dc4
	pub site_x: i32,
	/// 0x4dc8
	pub site_y: i32,
	/// 0x4dcc
	pub site_sides: [[u8; 4]; 21],
	/// 0x4e20, set where the tile's menu lists units, which adds their
	/// types' Civilopedia items
	pub units_listed: u8,
	/// 0x4e21, the left button held on a tile with a unit selected
	pub left_held: u8,
	/// 0x4e24, the timer after which the hold starts its go-to's drag
	#[layout(offset = 0x4e24)]
	#[hash(skip)]
	pub hold_timer: EngineTimer,
	/// 0x4e5c, the bounds of the tiles changed (MainScreen::extend_dirty):
	/// least x, most x, least y, most y; -1 at a new game
	#[layout(offset = 0x4e5c)]
	pub dirty_area: [i32; 4],
	// The tiles shown, whose middle the selectable units are ordered from.
	/// 0x4e70
	#[layout(offset = 0x4e70)]
	pub screen_tile_left: i32,
	/// 0x4e74
	pub screen_tile_right: i32,
	/// 0x4e78
	pub screen_tile_top: i32,
	/// 0x4e7c
	pub screen_tile_bottom: i32,
	/// 0x4e80, a go-to dragged by the mouse; its end sets keep_cursor
	pub dragging: u8,
	/// 0x4e84, the drag's tiles: from x and y, the unit's, and to x and
	/// y; -1s for none
	pub drag: [i32; 4],
	/// 0x4e94, cleared as a unit is selected, set as a shown battle ends
	/// [guess: a redraw]
	pub unknown_4e94: u8,
	/// 0x4e95, set while J or X issues its command [guess]
	pub joining: u8,
	/// 0x4e96, whether the key had Ctrl
	pub joining_ctrl: u8,
	// The view's top-left corner on the map, in pixels
	// (MainScreen::scroll_to).
	/// 0x4e98
	pub scroll_x: i32,
	/// 0x4e9c
	pub scroll_y: i32,
	// The unit that the debug key's mode creates where it is clicked.
	/// 0x4ea0
	pub debug_player: i32,
	/// 0x4ea4
	pub debug_type: i32,
	/// 0x4ea8
	pub debug_experience: i32,
	/// 0x4eac, the city that modes 20 and 21 are of
	pub mode_city: i32,
	/// 0x4eb0, the cities' boxes' on the map
	#[hash(skip)]
	pub city_font: Option<DrawingFontRef>,
	/// 0x4eb4, 10
	pub city_font_size: i32,
	/// 0x4eb8, the surface's after the boxes [guess: the map's]
	#[hash(skip)]
	pub map_font: Option<DrawingFontRef>,
	/// 0x4ebc, 12
	pub map_font_size: i32,
	/// 0x4ec0, set where the cycle went round
	pub completed_unit_cycle: u8,
	/// 0x4ec4, the interface's sound the ambient timer played last, 0x37
	/// to 0x3e
	#[layout(offset = 0x4ec4)]
	pub ambient_sound: i32,
	/// 0x4ec8, the selected unit's blink, which input_tick flips each half
	/// second; 0 as it centres on a unit off the screen
	pub blink: i32,
	/// 0x4ecc, the mode of a command that takes a tile (C3X's
	/// Mode_Action), or 0
	pub mode: i32,
	/// 0x4ed0, a mode that counts as 5 [guess]
	pub mode_5: u8,
	/// 0x4ed4, -1 as a unit is selected in a mode
	#[layout(offset = 0x4ed4)]
	pub unknown_4ed4: i32,
	/// 0x4ed8, a form over the whole screen, made as the screen's child at
	/// its start-up, which the turn loop opens and clears between the
	/// turns
	#[hash(skip)]
	pub turn_window: Embedded<Form>,
	/// 0x5450, the main interface (C3X's Main_GUI): its vtable
	/// (0x0066b570), whose object the message log's methods are called on
	/// too, refreshed as a unit is selected
	#[layout(offset = 0x5450)]
	#[hash(skip)]
	pub main_gui: Embedded<MainGui>,
	/// 0x2e150, the units that cycle, nearest first
	#[layout(offset = 0x2e150)]
	#[hash(skip)]
	pub selectable: UnitIdList,
	/// 0x2e160, the node the cycle is on, or null
	#[hash(skip)]
	pub cycle_cursor: Option<UnitIdNodeRef>,
	/// 0x2e164
	#[hash(skip)]
	pub turn_timer: EngineTimer,
	/// 0x2e194, 0 to 10, the main menu's highlighted item (main_menu_draw)
	pub main_menu_line: i32,
	/// 0x2e198, set while the player's turn waits for its end (C3X's
	/// turn_end_flag)
	pub turn_waiting: u8,
	/// 0x2e199, set by a load and cleared once the turn loop resumed its
	/// turn (C3X's is_now_loading_game)
	pub loading: u8,
	/// 0x2e19c, the tiles to redraw (MainScreen::redraw_tile adds them)
	#[layout(offset = 0x2e19c)]
	#[hash(skip)]
	pub map_list: MapRedrawList,
	/// 0x2e1ac, set where the go-to's mode is on for the selected unit
	/// [guess]
	pub goto_shown: u8,
	/// 0x2e1ad, the city site drawn since the map was last drawn anew,
	/// which clears it
	pub city_site_drawn: u8,
	/// 0x2e1b0
	#[layout(offset = 0x2e1b0)]
	pub mouse_x: i32,
	/// 0x2e1b4
	pub mouse_y: i32,
	/// 0x2e1b8, the animator
	#[hash(skip)]
	pub animator: Animator,
}

impl MainScreen {
	/// The mode that a selection leaves as it is.
	pub const mode_7f00: i32 = 0x7f00;
	/// The offsets of its timers in it: a click's wait, a hold's and the
	/// turn's.
	pub const click_timer_offset: u32 = 0x4d88;
	pub const hold_timer_offset: u32 = 0x4e24;
	pub const turn_timer_offset: u32 = 0x2e164;
	/// The offset of its first map message in it.
	pub const map_messages_offset: u32 = 0x590;
}

impl WindowClass for CommandButton {
	const CLASS: ClassId = ClassId::CommandButton;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			button: Button::zeroed(windows, es),
			..Self::default()
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.button.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.button.dropped(es);
	}
}

/// `civ3::MenuUnitItem`, a unit of the tile's menu (C3X's MenuUnitItem),
/// 0xc bytes, which its constructor (0x004e7ae0,
/// `controls::menu_unit_items::menu_unit_item_construct`) fills from the
/// unit.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct MenuUnitItem {
	/// 0x00, or none
	pub unit: Option<UnitRef>,
	/// 0x04, the containers it is in, one in another
	pub depth: i32,
	/// 0x08, one of them is an army
	pub in_army: u8,
	/// 0x09, its type has ability 0x0d, its item coloured [guess]
	pub colored: u8,
	/// 0x0a, it has no orders (Unit::state 0)
	pub idle: u8,
}

impl MenuUnitItem {
	pub const size: u32 = 0xc;
}

/// `civ3::MenuUnitItems` (the global menu_unit_items), the menu's list of
/// its units, MSVC 6's vector of `MenuUnitItem`: its allocator, an empty
/// class's byte, then its items' first, their end and the end of its room.
/// Its room (first to end) is a Vec as long as the room, none without room;
/// its items are the room's first `last`, `last` standing for the
/// original's pointer to their end.
#[derive(Clone, Debug, Default)]
pub struct MenuUnitItems {
	/// 0x00
	pub allocator: u8,
	/// 0x04 to 0x0c: the room, of `end - first` items, or null
	pub room: Option<Vec<MenuUnitItem>>,
	/// 0x08, the items' end, as an index into the room
	pub last: u32,
}

impl MenuUnitItems {
	/// The items, the room's first `last` (none without room).
	pub fn items(&self) -> &[MenuUnitItem] {
		match &self.room {
			Some(room) => &room[..self.last as usize],
			None => &[],
		}
	}

	pub fn items_mut(&mut self) -> &mut [MenuUnitItem] {
		match &mut self.room {
			Some(room) => &mut room[..self.last as usize],
			None => &mut [],
		}
	}
}

impl WindowClass for MainGui {
	const CLASS: ClassId = ClassId::MainGui;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let form = Form::zeroed(windows, es);
		let advisors_button = windows.make::<Button>(es);
		let menu_button = windows.make::<Button>(es);
		let map_button = windows.make::<Button>(es);
		let civilopedia_button = windows.make::<Button>(es);
		let navigator_buttons = std::array::from_fn(|_| windows.make::<Button>(es));
		let screen_buttons = std::array::from_fn(|_| windows.make::<Button>(es));
		let button_ff44 = windows.make::<Button>(es);
		let navigator = MapView::zeroed(es);
		let notice_window = windows.make::<GamePopup>(es);
		let progress = windows.make::<ProgressWindow>(es);
		let game_end_image = Held(es.sprites.insert(Sprite::default()));
		let player_list_divider = Held(es.sprites.insert(Sprite::default()));
		let images = std::array::from_fn(|_| Held(es.sprites.insert(Sprite::default())));
		let command_buttons = std::array::from_fn(|_| windows.make::<CommandButton>(es));
		Self {
			form,
			notice: None,
			notice_mood: 0,
			notice_advisor: 0,
			progress_open: 0,
			toggle_hovered: 0,
			players_expanded: 0,
			boxes_placed: 0,
			unknown_584: 0,
			open: 0,
			notice_shown: 0,
			unknown_587: 0,
			mark_hovered: 0,
			units_control: 0,
			messages: [FixedString::new(); 13],
			labels: [FixedString::new(); 26],
			menu_tooltip: FixedString::new(),
			civilopedia_tooltip: FixedString::new(),
			loaded_cycle_buttons: [FixedString::new(); 4],
			loaded_next_turn: [FixedString::new(); 2],
			loaded_global_warming: FixedString::new(),
			loaded_boxes: [FixedString::new(); 6],
			loaded_menu_buttons: [FixedString::new(); 2],
			loaded_player_list_arrows: [FixedString::new(); 3],
			loaded_player_list_bar: FixedString::new(),
			loaded_player_list_parts: FixedString::new(),
			loaded_labels: FixedString::new(),
			loaded_buttons: [FixedString::new(); 4],
			unit_actions: [FixedString::new(); 59],
			advisors_button,
			menu_button,
			map_button,
			civilopedia_button,
			navigator_buttons,
			screen_buttons,
			button_ff44,
			font_12: None,
			font_16: None,
			fonts_12: [None; 3],
			saved_cursor: 0,
			next_message: 0,
			end_turn_alerts: 0,
			city_mode: 0,
			painted_unit: 0,
			unknown_10640: 0,
			picture_unit: 0,
			like_units: 0,
			end_turn_hovered: 0,
			end_turn_hover: 0,
			end_turn_picture: 0,
			unit_mode: 0,
			message_x: [0; 12],
			message_y: [0; 12],
			jump_at: 0,
			message_time: [0; 12],
			message_from: [0; 12],
			navigator,
			notice_window,
			progress,
			players_toggle: [0; 4],
			players_box_13f28: [0; 4],
			navigator_rect: [0; 4],
			unknown_13f58: [0; 4],
			players_marks: [[0; 4]; 8],
			status_left: 0,
			status_top: 0,
			status_right: 0,
			status_bottom: 0,
			boxes: [[0; 4]; 6],
			players_rows: [[0; 4]; 8],
			game_end_image,
			player_list_divider,
			images,
			timer: EngineTimer::default(),
			second_timer: EngineTimer::default(),
			notice_action: None,
			command_buttons,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.extend(
			[
				self.advisors_button,
				self.menu_button,
				self.map_button,
				self.civilopedia_button,
			]
			.iter()
			.chain(&self.navigator_buttons)
			.chain(&self.screen_buttons)
			.chain([&self.button_ff44])
			.map(|button| button.id),
		);
		out.push(self.notice_window.id);
		out.push(self.progress.id);
		out.extend(self.command_buttons.iter().map(|button| button.id));
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		self.navigator.dropped(es);
		es.sprites.remove(self.game_end_image.0);
		es.sprites.remove(self.player_list_divider.0);
		for image in &self.images {
			es.sprites.remove(image.0);
		}
	}
}

impl WindowClass for MainScreen {
	const CLASS: ClassId = ClassId::MainScreen;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let form = Form::zeroed(windows, es);
		let turn_window = windows.make::<Form>(es);
		let main_gui = windows.make::<MainGui>(es);
		Self {
			form,
			cnsl: ConsoleRecord::default(),
			map_messages: std::array::from_fn(|_| MapMessage::default()),
			current_unit_holder: CurrentUnitHolder::default(),
			double_clicked: 0,
			clicked_city: None,
			clicked_box_part: 0,
			clicked_unit: None,
			click_timer: EngineTimer::default(),
			scroll_speed: 0,
			screen_player: 0,
			site_unit: 0,
			site_x: 0,
			site_y: 0,
			site_sides: [[0; 4]; 21],
			units_listed: 0,
			left_held: 0,
			hold_timer: EngineTimer::default(),
			dirty_area: [0; 4],
			screen_tile_left: 0,
			screen_tile_right: 0,
			screen_tile_top: 0,
			screen_tile_bottom: 0,
			dragging: 0,
			drag: [0; 4],
			unknown_4e94: 0,
			joining: 0,
			joining_ctrl: 0,
			scroll_x: 0,
			scroll_y: 0,
			debug_player: 0,
			debug_type: 0,
			debug_experience: 0,
			mode_city: 0,
			city_font: None,
			city_font_size: 0,
			map_font: None,
			map_font_size: 0,
			completed_unit_cycle: 0,
			ambient_sound: 0,
			blink: 0,
			mode: 0,
			mode_5: 0,
			unknown_4ed4: 0,
			turn_window,
			main_gui,
			selectable: UnitIdList::default(),
			cycle_cursor: None,
			turn_timer: EngineTimer::default(),
			main_menu_line: 0,
			turn_waiting: 0,
			loading: 0,
			map_list: MapRedrawList::default(),
			goto_shown: 0,
			city_site_drawn: 0,
			mouse_x: 0,
			mouse_y: 0,
			animator: Animator::default(),
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.push(self.turn_window.id);
		out.push(self.main_gui.id);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;
	use civ3_base::original_offset;

	#[test]
	fn layouts() {
		assert_eq!(ConsoleRecord::LAYOUT.size, 0x1c);
		assert_eq!(MapMessage::LAYOUT.size, MapMessage::size);
		assert_eq!(
			original_offset!(MapMessage, "timer"),
			MapMessage::timer_offset
		);
		assert_eq!(original_offset!(MapMessage, "text"), 0x68);
		assert_eq!(original_offset!(MapMessage, "duration"), 0x16c);
		assert_eq!(CurrentUnitHolder::LAYOUT.size, 8);
		assert_eq!(MapRedrawList::LAYOUT.size, 0x10);
		assert_eq!(original_offset!(CommandButton, "command"), 0x6d4);
		assert_eq!(CommandButton::LAYOUT.size, 0x6dc);
		assert_eq!(original_offset!(MainScreen, "cnsl"), 0x574);
		assert_eq!(
			original_offset!(MainScreen, "cnsl.io.block_begin"),
			0x574 + 0x14
		);
		// The CNSL block: 0x4dbc to 0x4e9f, at the record's file offsets
		// 0x00 to 0xe0 (ui::console_fields).
		for (path, at, file) in [
			("screen_player", 0x4dbc, 0x00),
			("site_unit", 0x4dc0, 0x04),
			("site_x", 0x4dc4, 0x08),
			("site_y", 0x4dc8, 0x0c),
			("site_sides", 0x4dcc, 0x10),
			("units_listed", 0x4e20, 0x64),
			("left_held", 0x4e21, 0x65),
			("hold_timer", 0x4e24, 0x68),
			("hold_timer.flags", 0x4e2c, 0x70),
			("hold_timer.id", 0x4e30, 0x74),
			("hold_timer.method", 0x4e38, 0x7c),
			("hold_timer.second_argument", 0x4e3c, 0x80),
			("hold_timer.first_argument", 0x4e40, 0x84),
			("hold_timer.interval", 0x4e44, 0x88),
			("hold_timer.posted", 0x4e48, 0x8c),
			("hold_timer.resolution", 0x4e4c, 0x90),
			("hold_timer.reserved", 0x4e50, 0x94),
			("dirty_area", 0x4e5c, 0xa0),
			("screen_tile_left", 0x4e70, 0xb4),
			("screen_tile_right", 0x4e74, 0xb8),
			("screen_tile_top", 0x4e78, 0xbc),
			("screen_tile_bottom", 0x4e7c, 0xc0),
			("dragging", 0x4e80, 0xc4),
			("drag", 0x4e84, 0xc8),
			("unknown_4e94", 0x4e94, 0xd8),
			("joining", 0x4e95, 0xd9),
			("joining_ctrl", 0x4e96, 0xda),
			("scroll_x", 0x4e98, 0xdc),
			("scroll_y", 0x4e9c, 0xe0),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&MainScreen::LAYOUT, path),
				at,
				"{path}"
			);
			assert_eq!(at - 0x4dbc, file, "{path}");
		}
		// The screen's own fields at their original offsets.
		for (path, at) in [
			("map_messages", MainScreen::map_messages_offset),
			("current_unit_holder", 0x4d70),
			("double_clicked", 0x4d78),
			("clicked_city", 0x4d7c),
			("click_timer", MainScreen::click_timer_offset),
			("scroll_speed", 0x4db8),
			("hold_timer", MainScreen::hold_timer_offset),
			("debug_player", 0x4ea0),
			("city_font", 0x4eb0),
			("completed_unit_cycle", 0x4ec0),
			("ambient_sound", 0x4ec4),
			("mode_5", 0x4ed0),
			("unknown_4ed4", 0x4ed4),
			("turn_window", 0x4ed8),
			("main_gui", 0x5450),
			("selectable", 0x2e150),
			("cycle_cursor", 0x2e160),
			("turn_timer", MainScreen::turn_timer_offset),
			("main_menu_line", 0x2e194),
			("turn_waiting", 0x2e198),
			("loading", 0x2e199),
			("map_list", 0x2e19c),
			("goto_shown", 0x2e1ac),
			("city_site_drawn", 0x2e1ad),
			("mouse_x", 0x2e1b0),
			("animator", 0x2e1b8),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&MainScreen::LAYOUT, path),
				at,
				"{path}"
			);
		}
		assert_eq!(MainScreen::LAYOUT.size, 0x2fca8);
		for (path, at) in [
			("notice", 0x574),
			("units_control", 0x58c),
			("messages", 0x590),
			("labels", 0x1294),
			("menu_tooltip", 0x2cfc),
			("civilopedia_tooltip", 0x2e00),
			("loaded_cycle_buttons", 0x2f0c),
			("loaded_next_turn", 0x331c),
			("loaded_global_warming", 0x3524),
			("loaded_boxes", 0x3628),
			("loaded_menu_buttons", 0x3c40),
			("loaded_player_list_arrows", 0x3e48),
			("loaded_player_list_bar", 0x4154),
			("loaded_player_list_parts", 0x4258),
			("loaded_labels", 0x435c),
			("loaded_buttons", 0x4460),
			("unit_actions", 0x4870),
			("advisors_button", 0x845c),
			("menu_button", 0x8b30),
			("map_button", 0x9204),
			("civilopedia_button", 0x98d8),
			("navigator_buttons", 0x9fac),
			("screen_buttons", 0xd64c),
			("button_ff44", 0xff44),
			("font_12", 0x10618),
			("saved_cursor", 0x1062c),
			("next_message", 0x10630),
			("unit_mode", 0x10658),
			("message_x", 0x1065c),
			("jump_at", 0x106bc),
			("message_time", 0x106c0),
			("message_from", 0x106f0),
			("navigator", 0x10720),
			("notice_window", 0x1123c),
			("progress", 0x138f0),
			("players_toggle", 0x13f18),
			("navigator_rect", 0x13f38),
			("unknown_13f58", 0x13f58),
			("players_marks", 0x13f68),
			("status_left", 0x13fe8),
			("boxes", 0x13ff8),
			("players_rows", 0x14058),
			("game_end_image", 0x140d8),
			("player_list_divider", 0x14104),
			("images", 0x14130),
			("timer", MainGui::timer_offset),
			("second_timer", MainGui::second_timer_offset),
			("notice_action", 0x16ce0),
			("command_buttons", 0x16ce4),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&MainGui::LAYOUT, path),
				at,
				"{path}"
			);
		}
		assert_eq!(MainGui::LAYOUT.size, 0x28cfc);
	}

	/// The event sink finds the main screen's and its interface's timers
	/// again by their windows and offsets, as their ticks carry them.
	#[test]
	fn timers_are_found_at_their_offsets() {
		use crate::engine::window::event_sink::TimerAt;
		use crate::state::{InterfaceState, UiCx};
		use civ3_game::state::GameState;

		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		let mut ui = Box::new(InterfaceState::new(&mut es));
		let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
		let screen = cx.ui.main_screen.id;
		let gui = cx.ui.main_gui();
		let s = cx.ui.windows.part::<MainScreen>(screen);
		let message = |k: u32| {
			MainScreen::map_messages_offset + k * MapMessage::size + MapMessage::timer_offset
		};
		let mut expected: Vec<(WindowId, u32, *const EngineTimer)> = vec![
			(screen, MainScreen::click_timer_offset, &s.click_timer),
			(screen, MainScreen::hold_timer_offset, &s.hold_timer),
			(screen, MainScreen::turn_timer_offset, &s.turn_timer),
			(screen, message(0), &s.map_messages[0].timer),
			(screen, message(17), &s.map_messages[17].timer),
			(screen, message(49), &s.map_messages[49].timer),
		];
		let g = cx.ui.windows.part::<MainGui>(gui);
		expected.push((gui, MainGui::timer_offset, &g.timer));
		expected.push((gui, MainGui::second_timer_offset, &g.second_timer));
		for (window, offset, timer) in expected {
			let found = TimerAt::Window(window, offset)
				.timer_mut(cx)
				.map(|t| t as *const EngineTimer);
			assert_eq!(found, Some(timer), "{offset:#x}");
		}
	}
}
