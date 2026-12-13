//! The replay screen and its histograph's picker.

use civ3_base::Fields;
use civ3_engine::flc::Sprite;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;
use civ3_game::replay::ReplayTurnRef;

use crate::check_box::CheckBox;
use crate::controls::FlatButton;
use crate::engine::form::GraphicWindow;
use crate::list_box::ListBox;
use crate::map_view::MiniMap;
use crate::picker::{ComboBoxClass, HeldComboBox};
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// `ReplayComboBox` (vtable replay_combo_box_vtable, 0x0066e9a8), 0x34bc
/// bytes: a picker of the histograph's measures, with no fields past the
/// picker's base.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
#[layout(size = 0x34bc)]
pub struct ReplayComboBox {}

/// `ReplayWin` (globals::replay_screen, 0x00c885c8; vtable
/// replay_screen_vtable, 0x0066e838, and its surface's
/// replay_screen_part_vtable, 0x0066e820), 0x5d00 bytes, which the end of a
/// game shows: the replay log played turn by turn on a map view, its
/// events listed, the histograph of the measure its picker chooses, the
/// date, and buttons that rewind, step back, stop, play and step on. Its
/// constructor (`screens::screen_statics`) is its members' and keeps the
/// popup form it shows over; its destructor is its members', the last
/// first, and its form's.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct ReplayScreen {
	#[hash(skip)]
	pub form: GraphicWindow,
	/// 0x0574, Art\Replay\replay_background.pcx
	#[hash(skip)]
	pub background: Held<Sprite>,
	/// 0x05a0, the buttons' pictures, Art\Replay\replay_nav.pcx's: by
	/// button (ReplayScreen::Place's order of the pictures) its three
	/// states, plain, under the mouse and on (playing's), a sprite each
	#[hash(skip)]
	pub buttons: [Held<Sprite>; 15],
	/// 0x0834, Art\Replay\replay_progressbar.pcx
	#[hash(skip)]
	pub progress: Held<Sprite>,
	/// 0x0860, a picker of the histograph's measures
	#[hash(skip)]
	pub picker: HeldComboBox<ReplayComboBox>,
	/// 0x3d1c, the turn shown, a turn of the replay log, or none until the
	/// screen next finds the log's first (replay_first_turn_caught_up)
	#[hash(skip)]
	pub turn: Option<ReplayTurnRef>,
	/// 0x3d20, the entries shown so far, a row each
	#[hash(skip)]
	pub events: Embedded<ListBox>,
	/// 0x43f8
	#[hash(skip)]
	pub exit: Embedded<FlatButton>,
	/// 0x4acc, "Show event location": its row 0 checked pops the REPLAY_WIN
	/// popup up at each entry
	#[hash(skip)]
	pub locate: Embedded<CheckBox>,
	/// 0x5160, the buttons' rectangles (Button), right and bottom included,
	/// and the map view's
	pub rects: [UiRect; 6],
	/// 0x51c0, its place on the screen: centred at 1024 by 768
	pub left: i32,
	/// 0x51c4
	pub top: i32,
	/// 0x51c8, the Place under the mouse, or -1
	pub hovered: i32,
	/// 0x51cc, the Place whose tip was last shown, or -1
	pub tipped: i32,
	/// 0x51d0, timeGetTime of play's last step
	pub stepped_at: u32,
	/// 0x51d4, the events' rows listed
	pub rows: i32,
	/// 0x51d8, timeGetTime as the popup opened
	pub popup_at: u32,
	/// 0x51dc, the REPLAY_WIN popup shows, for a second
	pub popup_open: u8,
	/// 0x51dd, the turn shown is drawn on the view
	pub drawn: u8,
	/// 0x51de, Escape, Return or Exit pressed: the tick closes it
	pub closing: u8,
	/// 0x51df, play steps a turn each half second
	pub playing: u8,
	/// 0x51e0, popup_form's
	#[hash(skip)]
	pub popup_form: Option<WindowId>,
	/// 0x51e4, laid out at 426 by 202 (0x0058cbd1)
	#[hash(skip)]
	pub view: MiniMap,
}

impl ReplayScreen {
	pub const SIZE: u32 = 0x5d00;

	// ReplayScreen::Place: the buttons, by their rectangles' order and as
	// hovered and tipped count them (from 1): back one turn, stop, play,
	// forward one turn, the map view's place (no button) and rewind.
	pub const NONE: i32 = -1;
	pub const BACK: i32 = 1;
	pub const STOP: i32 = 2;
	pub const PLAY: i32 = 3;
	pub const FORWARD: i32 = 4;
	pub const REWIND: i32 = 5;

	// The rectangles' indices.
	pub const BACK_RECT: u32 = 0;
	pub const STOP_RECT: u32 = 1;
	pub const PLAY_RECT: u32 = 2;
	pub const FORWARD_RECT: u32 = 3;
	pub const MAP_RECT: u32 = 4;
	pub const REWIND_RECT: u32 = 5;

	// A button's pictures (buttons' first of its three): back's, stop's,
	// play's, forward's and rewind's.
	pub const BACK_PICTURES: u32 = 0;
	pub const STOP_PICTURES: u32 = 3;
	pub const PLAY_PICTURES: u32 = 6;
	pub const FORWARD_PICTURES: u32 = 9;
	pub const REWIND_PICTURES: u32 = 12;

	/// Its sprites held by value, in their order in it.
	pub fn sprites(&self) -> impl Iterator<Item = Held<Sprite>> + '_ {
		std::iter::once(self.background)
			.chain(self.buttons)
			.chain(std::iter::once(self.progress))
	}
}

impl WindowClass for ReplayScreen {
	const CLASS: ClassId = ClassId::ReplayScreen;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let picker = HeldComboBox::new(windows.make_picker(es, ComboBoxClass::ReplayComboBox));
		let events = windows.make::<ListBox>(es);
		let exit = windows.make::<FlatButton>(es);
		let locate = windows.make::<CheckBox>(es);
		let mut sprite = || Held(es.sprites.insert(Sprite::default()));
		let background = sprite();
		let buttons = std::array::from_fn(|_| sprite());
		let progress = sprite();
		Self {
			form: GraphicWindow::zeroed(windows, es),
			background,
			buttons,
			progress,
			picker,
			turn: None,
			events,
			exit,
			locate,
			rects: [UiRect::default(); 6],
			left: 0,
			top: 0,
			hovered: 0,
			tipped: 0,
			stepped_at: 0,
			rows: 0,
			popup_at: 0,
			popup_open: 0,
			drawn: 0,
			closing: 0,
			playing: 0,
			popup_form: None,
			view: MiniMap::zeroed(es),
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.extend([self.events.id, self.exit.id, self.locate.id]);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		for sprite in self.sprites() {
			es.sprites.remove(sprite.0);
		}
		self.view.dropped(es);
	}
}
