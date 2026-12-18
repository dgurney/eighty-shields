//! The main screen's constructor, which the game's static initialisers
//! run (main_screen_initialize), and at the game's exit
//! (main_screen_destroy, Console::delete_instance) its destructor, the
//! main interface's, the animator's and the redraw list's; and the CNSL
//! record's fields. Each member goes in the reverse of its construction,
//! as the compiler's destructors take them.

use civ3_base::record_code;
use civ3_base::symbols::globals;
use civ3_base::vtable;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;
use civ3_engine::timer::{EngineTimer, Word};
use civ3_game::engine::dataio::{BlockBound, BlockOwner, DataIOBase};
use civ3_game::engine::saved_fields::SavedFields;

use crate::animator_state::{ConsoleRender, PointerVector};
use crate::controls::FlatButton;
use crate::engine::form::GraphicWindow;
use crate::engine::window::ProgressBar;
use crate::main_screen::{Console, ConsoleMessage, ConsoleUnit, GameInterface, MapRedrawList};
use crate::map_view::MiniMap;
use crate::popup::{BasePopup, GamePopup};
use crate::state::{InterfaceState, UiCx};

// CNSL file words in GOG 1.22, from the timer constructor (0x00620500)
// and Console::left_down. These values belong to the 32-bit file format.
const GOG_TIMER_VTABLE_WORD: u32 = 0x00671f94;
const GOG_HOLD_METHOD_WORD: u32 = 0x004ee6b0;
const GOG_MAIN_SCREEN_WORD: u32 = 0x009f8700;

mod source_literals {
	pub const STR_CNSL: &[u8] = b"CNSL";
}

/// The timer `f` names destroyed (its reset), the ticks its stop flushes
/// handled after it.
fn destruct_timer(cx: &mut UiCx<'_>, f: impl FnOnce(&mut InterfaceState) -> &mut EngineTimer) {
	cx.engine(|calls, ui| {
		let graphics = civ3_engine::pcx::BufferOwner::es(calls).jgl;
		f(ui).destruct(graphics, calls);
	});
}

impl GameInterface {
	/// Its destructor (0x004edf50): its vtables, its command buttons reset
	/// (GameInterface::close_buttons), its popup reset where it has one, then
	/// its members from the last (each button's destructor inlined in the
	/// original) and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = vtable!(GAME_INTERFACE_VTABLE);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.buffer_vtable
			.vtable = vtable!(GAME_INTERFACE_PART_VTABLE);
		GameInterface::close_buttons(cx, id);
		if let Some(popup) = cx.ui.windows.part::<GameInterface>(id).notice {
			BasePopup::reset_popup(cx, popup);
			cx.ui.windows.part_mut::<GameInterface>(id).notice = None;
		}
		let g = cx.ui.windows.part::<GameInterface>(id);
		let commands: [WindowId; 42] = std::array::from_fn(|k| g.command_buttons[k].id);
		for b in commands.into_iter().rev() {
			FlatButton::destruct(cx, b);
		}
		for second in [true, false] {
			destruct_timer(cx, |ui| {
				let interface = ui.windows.part_mut::<GameInterface>(id);
				if second {
					&mut interface.second_timer
				} else {
					&mut interface.timer
				}
			});
		}
		let interface = cx.ui.windows.part::<GameInterface>(id);
		let sprites: Vec<_> = interface
			.images
			.iter()
			.rev()
			.map(|s| s.0)
			.chain([interface.player_list_divider.0, interface.game_end_image.0])
			.collect();
		for s in sprites {
			let mut sprite = std::mem::take(&mut cx.es.sprites[s]);
			sprite.destruct(cx.es);
			cx.es.sprites[s] = sprite;
		}
		let interface = cx.ui.windows.part::<GameInterface>(id);
		let (progress, notice) = (interface.progress.id, interface.notice_window.id);
		ProgressBar::destruct(cx, progress);
		GamePopup::destruct(cx, notice);
		MiniMap::destruct(cx, id);
		let interface = cx.ui.windows.part::<GameInterface>(id);
		let mut buttons = vec![interface.spare_screen_button.id];
		buttons.extend(interface.screen_buttons.iter().rev().map(|b| b.id));
		buttons.extend(interface.navigator_buttons.iter().rev().map(|b| b.id));
		buttons.extend([
			interface.civilopedia_button.id,
			interface.map_button.id,
			interface.menu_button.id,
			interface.advisors_button.id,
		]);
		for b in buttons {
			FlatButton::destruct(cx, b);
		}
		GraphicWindow::destruct(cx, id);
	}
}

impl ConsoleMessage {
	/// Its destructor (0x004ee4d0): its vtable, then its timer's.
	pub fn destruct(cx: &mut UiCx<'_>, screen: WindowId, index: usize) {
		cx.ui.windows.part_mut::<Console>(screen).console_messages[index].vtable =
			vtable!(CONSOLE_MESSAGE_VTABLE);
		destruct_timer(cx, |ui| {
			&mut ui.windows.part_mut::<Console>(screen).console_messages[index].timer
		});
	}
}

impl ConsoleRender {
	/// The animator's destructor (0x004ee8c0): its vectors of a strike's
	/// units, of the animations and of a strike's effects erased (their
	/// elements' destroy is method_noop_2's); then its members'
	/// destructors, its marker's animation's and the vectors' (their
	/// storage freed) in their reverse order.
	pub fn destruct(&mut self, es: &mut EngineState) {
		self.battle_units.items.clear();
		self.animations.items.clear();
		self.battle_effects.items.clear();
		self.marker.destruct(es);
		self.battle_units = PointerVector::default();
		self.battle_effects = PointerVector::default();
		self.animations = PointerVector::default();
	}
}

impl MapRedrawList {
	/// The redraw list made empty, as the main screen's constructor inlines
	/// it: its allocator, an empty class's byte that nothing reads, 0 (the
	/// original copies a byte of its frame that nothing sets) and no
	/// places.
	pub fn construct(&mut self) {
		self.allocator = 0;
		self.places = Vec::new();
	}
}

/// The CNSL block at the main screen spans 0x4dbc..0x4e9f, its fields at
/// their offsets in the record. Its hold timer takes the screen as its
/// first argument and a packed tile as its second (Console::left_down).
/// Saved process addresses and timer ids cannot identify live callbacks or
/// timers after a load: the file keeps GOG 1.22's words for them.
pub fn console_fields(ui: &mut InterfaceState, fields: &mut SavedFields<'_>) {
	let screen = ui.console.id;
	let mut saved_vtable = ui.saved_hold_timer_vtable;
	let console = ui.windows.part_mut::<Console>(screen);
	fields.scalar(0x00, &mut console.screen_player);
	fields.scalar(0x04, &mut console.site_unit);
	fields.scalar(0x08, &mut console.site_x);
	fields.scalar(0x0c, &mut console.site_y);
	for (tile, sides) in (0u32..).zip(&mut console.site_sides) {
		for (side, value) in (0u32..).zip(sides) {
			fields.scalar(0x10 + 4 * tile + side, value);
		}
	}
	fields.scalar(0x64, &mut console.units_listed);
	fields.scalar(0x65, &mut console.left_held);
	let timer = &mut console.hold_timer;
	fields.file_word(0x68, &mut saved_vtable);
	fields.scalar(0x70, &mut timer.flags);
	fields.saved_word(0x74, timer.id);
	fields.saved_word(
		0x7c,
		if timer.method.is_some() {
			GOG_HOLD_METHOD_WORD
		} else {
			0
		},
	);
	// The second argument is a packed tile, an integer.
	let mut packed = match timer.second_argument {
		Word::Integer(value) => value,
		Word::Window(_) | Word::Object(_) => 0,
	};
	fields.word(0x80, &mut packed);
	timer.second_argument = Word::Integer(packed);
	fields.saved_word(
		0x84,
		if timer.first_argument == Word::Window(screen) {
			GOG_MAIN_SCREEN_WORD
		} else {
			0
		},
	);
	fields.scalar(0x88, &mut timer.interval);
	let mut posted = timer.posted.get();
	fields.scalar(0x8c, &mut posted);
	timer.posted.set(posted);
	fields.scalar(0x90, &mut timer.resolution);
	fields.scalar(0x94, &mut timer.reserved);
	for (i, bound) in (0u32..).zip(&mut console.dirty_area) {
		fields.scalar(0xa0 + 4 * i, bound);
	}
	fields.scalar(0xb4, &mut console.screen_tile_left);
	fields.scalar(0xb8, &mut console.screen_tile_right);
	fields.scalar(0xbc, &mut console.screen_tile_top);
	fields.scalar(0xc0, &mut console.screen_tile_bottom);
	fields.scalar(0xc4, &mut console.dragging);
	for (i, end) in (0u32..).zip(&mut console.drag) {
		fields.scalar(0xc8 + 4 * i, end);
	}
	fields.scalar(0xd8, &mut console.battle_just_ended);
	fields.scalar(0xd9, &mut console.joining);
	fields.scalar(0xda, &mut console.joining_ctrl);
	fields.scalar(0xdc, &mut console.scroll_x);
	fields.scalar(0xe0, &mut console.scroll_y);
	ui.saved_hold_timer_vtable = saved_vtable;
}

fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut Console {
	cx.ui.windows.part_mut::<Console>(id)
}

impl Console {
	/// The main screen's constructor (0x004df0d0): its members made by
	/// their own constructors, in their order (its form, its CNSL record,
	/// the map's messages, the unit holder, the two timers, the turn's
	/// window, the interface, the selectable units' list, the turn's timer,
	/// the redraw list and the animator); its vtables; then no unit
	/// selected (Console::set_active_unit), its fields set, the selectable
	/// units' nodes deleted (there are none) and the CNSL record's fourcc
	/// and block, its 0x4dbc to 0x4e98.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		let screen = screen_mut(cx, id);
		screen.cnsl.io = DataIOBase::new();
		for message in &mut screen.console_messages {
			message.construct();
		}
		screen.current_unit_holder = ConsoleUnit {
			vtable: vtable!(CONSOLE_UNIT_VTABLE),
			current_unit: None,
		};
		screen.click_timer = EngineTimer::new();
		screen.hold_timer = EngineTimer::new();
		let (turn_window, gui) = (screen.turn_window.id, screen.game_interface.id);
		GraphicWindow::construct(cx, turn_window);
		GameInterface::construct(cx, gui);
		let screen = screen_mut(cx, id);
		// The selectable units' list, empty, as the original inlines its
		// constructor.
		screen.selectable.vtable = vtable!(UNIT_IDS_VTABLE);
		screen.selectable.first = None;
		screen.selectable.last = None;
		screen.selectable.count = 0;
		screen.turn_timer = EngineTimer::new();
		screen.map_list.construct();
		let mut animator = std::mem::take(&mut screen.render);
		animator.construct(cx.es);
		screen_mut(cx, id).render = animator;
		cx.ui.windows.window_mut(id).vtable = vtable!(CONSOLE_VTABLE);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.buffer_vtable
			.vtable = vtable!(CONSOLE_PART_VTABLE);
		let screen = screen_mut(cx, id);
		screen.cnsl.io.vtable = vtable!(CONSOLE_CNSL_VTABLE);
		screen.mouse_x = 0;
		screen.mouse_y = 0;
		Console::set_active_unit(cx, id, None, 0);
		let screen = screen_mut(cx, id);
		screen.site_unit = -1;
		screen.site_x = -1;
		screen.site_y = -1;
		screen.site_sides = [[0; 4]; 21];
		screen.left_held = 0;
		screen.drag = [-1; 4];
		screen.dragging = 0;
		screen.turn_waiting = 0;
		screen.loading = 0;
		screen.blink = 0;
		screen.invalid_target_cursor = 0;
		screen.battle_just_ended = 0;
		screen.joining = 0;
		screen.joining_ctrl = 0;
		screen.goto_shown = 0;
		screen.city_site_drawn = 0;
		screen.double_clicked = 0;
		screen.clicked_city = None;
		screen.clicked_unit = None;
		screen.clicked_box_part = -1;
		screen.dirty_area = [-1; 4];
		screen.mode = 0;
		screen.clear_selectable();
		screen.cycle_cursor = None;
		screen.completed_unit_cycle = 0;
		// CNSL stores 0xe4 bytes (screen_player at 0x4dbc through scroll_y
		// at 0x4e9c). DataIO transfers these at file widths, the timer's
		// included.
		let io = &mut screen.cnsl.io;
		io.fourcc = record_code(source_literals::STR_CNSL, true);
		let at = |offset| {
			Some(BlockBound {
				owner: BlockOwner::Global(globals::CONSOLE),
				offset,
			})
		};
		io.block_begin = at(0x4dbc);
		io.block_end = at(0x4e98);
		io.size = 0xe4;
		cx.ui.saved_hold_timer_vtable = GOG_TIMER_VTABLE_WORD;
	}

	/// The main screen's destructor (0x004df360): its vtables; the redraw
	/// list emptied and the selectable units' nodes each deleted, as the
	/// class has no destructor of its own (before the animator's and the
	/// turn's timer's destructors rather than after them, which read nothing
	/// of it); then the animator's end, the redraw list's (its storage
	/// freed), the turn's timer's, the interface's, the turn's window's, two
	/// timers', the unit holder's, the map's messages', the CNSL record's and
	/// the form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = vtable!(CONSOLE_VTABLE);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.buffer_vtable
			.vtable = vtable!(CONSOLE_PART_VTABLE);
		let screen = screen_mut(cx, id);
		screen.cnsl.io.vtable = vtable!(CONSOLE_CNSL_VTABLE);
		screen.map_list.places.clear();
		screen.clear_selectable();
		let mut animator = std::mem::take(&mut screen.render);
		animator.destruct(cx.es);
		screen_mut(cx, id).render = animator;
		screen_mut(cx, id).map_list.places = Vec::new();
		destruct_timer(cx, |ui| &mut ui.windows.part_mut::<Console>(id).turn_timer);
		let (gui, turn_window) = {
			let screen = screen_mut(cx, id);
			(screen.game_interface.id, screen.turn_window.id)
		};
		GameInterface::destruct(cx, gui);
		GraphicWindow::destruct(cx, turn_window);
		for hold in [true, false] {
			destruct_timer(cx, |ui| {
				let console = ui.windows.part_mut::<Console>(id);
				if hold {
					&mut console.hold_timer
				} else {
					&mut console.click_timer
				}
			});
		}
		screen_mut(cx, id).current_unit_holder.destruct();
		for k in (0..50).rev() {
			ConsoleMessage::destruct(cx, id, k);
		}
		// The CNSL record's base's destructor.
		screen_mut(cx, id).cnsl.io.vtable = vtable!(DATAIO_VTABLE);
		GraphicWindow::destruct(cx, id);
	}
}

impl Console {
	/// The selectable units' nodes each deleted, from the first, and the
	/// list emptied.
	pub(crate) fn clear_selectable(&mut self) {
		let units = &mut self.selectable;
		let mut node = units.first;
		while let Some(n) = node {
			node = units.nodes[n].next;
			units.nodes.remove(n);
		}
		units.first = None;
		units.last = None;
		units.count = 0;
	}
}
