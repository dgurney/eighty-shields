//! The main screen's constructor, which the game's static initialisers
//! run (main_screen_initialize), and at the game's exit
//! (main_screen_destroy, MainScreen::delete_instance) its destructor, the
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
use civ3_game::unit_id_list::UnitIdNode;

use crate::animator_state::Animator;
use crate::controls::Button;
use crate::engine::form::Form;
use crate::engine::window::ProgressWindow;
use crate::main_screen::{CurrentUnitHolder, MainGui, MainScreen, MapMessage, MapRedrawList};
use crate::map_view::MapView;
use crate::map_view::Point16;
use crate::popup::{GamePopup, Popup};
use crate::state::{InterfaceState, UiCx};

// CNSL file words in GOG 1.22, from the timer constructor (0x00620500)
// and MainScreen::left_down. These values belong to the 32-bit file format.
const gog_timer_vtable_word: u32 = 0x00671f94;
const gog_hold_method_word: u32 = 0x004ee6b0;
const gog_main_screen_word: u32 = 0x009f8700;

mod source_literals {
	civ3_base::string!(pub str_cnsl = b"CNSL");
}

/// The timer `f` names destroyed (its reset), the ticks its stop flushes
/// handled after it.
fn destruct_timer(cx: &mut UiCx<'_>, f: impl FnOnce(&mut InterfaceState) -> &mut EngineTimer) {
	cx.engine(|calls, ui| {
		let graphics = civ3_engine::pcx::SurfaceOwner::es(calls).jgl;
		f(ui).destruct(graphics, calls);
	});
}

impl MainGui {
	/// Its destructor (0x004edf50): its vtables, its command buttons reset
	/// (MainGui::reset_commands), its popup reset where it has one, then
	/// its members from the last (each button's destructor inlined in the
	/// original) and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = vtable!(main_gui_vtable);
		cx.ui
			.windows
			.part_mut::<Form>(id)
			.surface
			.surface_vtable
			.vtable = vtable!(main_gui_part_vtable);
		MainGui::reset_commands(cx, id);
		if let Some(popup) = cx.ui.windows.part::<MainGui>(id).notice {
			Popup::reset_popup(cx, popup);
			cx.ui.windows.part_mut::<MainGui>(id).notice = None;
		}
		let g = cx.ui.windows.part::<MainGui>(id);
		let commands: [WindowId; 42] = std::array::from_fn(|k| g.command_buttons[k].id);
		for b in commands.into_iter().rev() {
			Button::destruct(cx, b);
		}
		for second in [true, false] {
			destruct_timer(cx, |ui| {
				let g = ui.windows.part_mut::<MainGui>(id);
				if second {
					&mut g.second_timer
				} else {
					&mut g.timer
				}
			});
		}
		let g = cx.ui.windows.part::<MainGui>(id);
		let sprites: Vec<_> = g
			.images
			.iter()
			.rev()
			.map(|s| s.0)
			.chain([g.player_list_divider.0, g.game_end_image.0])
			.collect();
		for s in sprites {
			let mut sprite = std::mem::take(&mut cx.es.sprites[s]);
			sprite.destruct(cx.es);
			cx.es.sprites[s] = sprite;
		}
		let g = cx.ui.windows.part::<MainGui>(id);
		let (progress, notice) = (g.progress.id, g.notice_window.id);
		ProgressWindow::destruct(cx, progress);
		GamePopup::destruct(cx, notice);
		MapView::destruct(cx, id);
		let g = cx.ui.windows.part::<MainGui>(id);
		let mut buttons = vec![g.button_ff44.id];
		buttons.extend(g.screen_buttons.iter().rev().map(|b| b.id));
		buttons.extend(g.navigator_buttons.iter().rev().map(|b| b.id));
		buttons.extend([
			g.civilopedia_button.id,
			g.map_button.id,
			g.menu_button.id,
			g.advisors_button.id,
		]);
		for b in buttons {
			Button::destruct(cx, b);
		}
		Form::destruct(cx, id);
	}
}

impl MapMessage {
	/// The map message's deleting destructor (0x004ee530): its destructor,
	/// then its flags tested; its storage is the main screen's, which goes
	/// with the screen.
	pub fn delete_with(cx: &mut UiCx<'_>, screen: WindowId, index: usize, flags: u32) {
		MapMessage::destruct(cx, screen, index);
	}

	/// Its destructor (0x004ee4d0): its vtable, then its timer's.
	pub fn destruct(cx: &mut UiCx<'_>, screen: WindowId, index: usize) {
		cx.ui.windows.part_mut::<MainScreen>(screen).map_messages[index].vtable =
			vtable!(map_message_vtable);
		destruct_timer(cx, |ui| {
			&mut ui.windows.part_mut::<MainScreen>(screen).map_messages[index].timer
		});
	}
}

impl Animator {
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
		self.battle_units = Default::default();
		self.battle_effects = Default::default();
		self.animations = Default::default();
	}
}

/// The redraw list's places in [first, last) destroyed (0x004ed380): their
/// words set to -1.
pub fn map_list_destroy_range(places: &mut [Point16]) {
	for point in places {
		point.x = 0xffff;
		point.y = 0xffff;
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

	/// The vector's destructor as the main screen's inlines it: its places
	/// destroyed (-1 words), its storage freed and its pointers null.
	pub fn destruct(&mut self) {
		map_list_destroy_range(&mut self.places);
		self.places = Vec::new();
	}
}

/// The CNSL block at the main screen spans 0x4dbc..0x4e9f, its fields at
/// their offsets in the record. Its hold timer takes the screen as its
/// first argument and a packed tile as its second (MainScreen::left_down).
/// Saved process addresses and timer ids cannot identify live callbacks or
/// timers after a load: the file keeps GOG 1.22's words for them.
pub fn console_fields(ui: &mut InterfaceState, fields: &mut SavedFields<'_>) {
	let screen = ui.main_screen.id;
	let mut saved_vtable = ui.saved_hold_timer_vtable;
	let s = ui.windows.part_mut::<MainScreen>(screen);
	fields.scalar(0x00, &mut s.screen_player);
	fields.scalar(0x04, &mut s.site_unit);
	fields.scalar(0x08, &mut s.site_x);
	fields.scalar(0x0c, &mut s.site_y);
	for tile in 0..21u32 {
		for side in 0..4u32 {
			fields.scalar(
				0x10 + 4 * tile + side,
				&mut s.site_sides[tile as usize][side as usize],
			);
		}
	}
	fields.scalar(0x64, &mut s.units_listed);
	fields.scalar(0x65, &mut s.left_held);
	let timer = &mut s.hold_timer;
	fields.file_word(0x68, &mut saved_vtable);
	fields.scalar(0x70, &mut timer.flags);
	fields.saved_word(0x74, timer.id);
	fields.saved_word(
		0x7c,
		if timer.method.is_some() {
			gog_hold_method_word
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
			gog_main_screen_word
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
	for i in 0..4u32 {
		fields.scalar(0xa0 + 4 * i, &mut s.dirty_area[i as usize]);
	}
	fields.scalar(0xb4, &mut s.screen_tile_left);
	fields.scalar(0xb8, &mut s.screen_tile_right);
	fields.scalar(0xbc, &mut s.screen_tile_top);
	fields.scalar(0xc0, &mut s.screen_tile_bottom);
	fields.scalar(0xc4, &mut s.dragging);
	for i in 0..4u32 {
		fields.scalar(0xc8 + 4 * i, &mut s.drag[i as usize]);
	}
	fields.scalar(0xd8, &mut s.unknown_4e94);
	fields.scalar(0xd9, &mut s.joining);
	fields.scalar(0xda, &mut s.joining_ctrl);
	fields.scalar(0xdc, &mut s.scroll_x);
	fields.scalar(0xe0, &mut s.scroll_y);
	ui.saved_hold_timer_vtable = saved_vtable;
}

fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut MainScreen {
	cx.ui.windows.part_mut::<MainScreen>(id)
}

impl MainScreen {
	/// The main screen's constructor (0x004df0d0): its members made by
	/// their own constructors, in their order (its form, its CNSL record,
	/// the map's messages, the unit holder, the two timers, the turn's
	/// window, the interface, the selectable units' list, the turn's timer,
	/// the redraw list and the animator); its vtables; then no unit
	/// selected (MainScreen::select_unit), its fields set, the selectable
	/// units' nodes deleted (there are none) and the CNSL record's fourcc
	/// and block, its 0x4dbc to 0x4e98.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		let s = screen_mut(cx, id);
		s.cnsl.io = DataIOBase::new();
		for message in s.map_messages.iter_mut() {
			message.construct();
		}
		s.current_unit_holder = CurrentUnitHolder {
			vtable: vtable!(current_unit_holder_vtable),
			current_unit: None,
		};
		s.click_timer = EngineTimer::new();
		s.hold_timer = EngineTimer::new();
		let (turn_window, gui) = (s.turn_window.id, s.main_gui.id);
		Form::construct(cx, turn_window);
		MainGui::construct(cx, gui);
		let s = screen_mut(cx, id);
		// The selectable units' list, empty, as the original inlines its
		// constructor.
		s.selectable.vtable = vtable!(unit_ids_vtable);
		s.selectable.first = None;
		s.selectable.last = None;
		s.selectable.count = 0;
		s.turn_timer = EngineTimer::new();
		s.map_list.construct();
		let mut animator = std::mem::take(&mut s.animator);
		animator.construct(cx.es);
		screen_mut(cx, id).animator = animator;
		cx.ui.windows.window_mut(id).vtable = vtable!(main_screen_vtable);
		cx.ui
			.windows
			.part_mut::<Form>(id)
			.surface
			.surface_vtable
			.vtable = vtable!(main_screen_part_vtable);
		let s = screen_mut(cx, id);
		s.cnsl.io.vtable = vtable!(main_screen_cnsl_vtable);
		s.mouse_x = 0;
		s.mouse_y = 0;
		MainScreen::select_unit(cx, id, None, 0);
		let s = screen_mut(cx, id);
		s.site_unit = -1;
		s.site_x = -1;
		s.site_y = -1;
		s.site_sides = [[0; 4]; 21];
		s.left_held = 0;
		s.drag = [-1; 4];
		s.dragging = 0;
		s.turn_waiting = 0;
		s.loading = 0;
		s.blink = 0;
		s.mode_5 = 0;
		s.unknown_4e94 = 0;
		s.joining = 0;
		s.joining_ctrl = 0;
		s.goto_shown = 0;
		s.city_site_drawn = 0;
		s.double_clicked = 0;
		s.clicked_city = None;
		s.clicked_unit = None;
		s.clicked_box_part = -1;
		s.dirty_area = [-1; 4];
		s.mode = 0;
		delete_selectable_nodes(s);
		s.cycle_cursor = None;
		s.completed_unit_cycle = 0;
		// CNSL stores 0xe4 bytes (screen_player at 0x4dbc through scroll_y
		// at 0x4e9c). DataIO transfers these at file widths, the timer's
		// included.
		let io = &mut s.cnsl.io;
		io.fourcc = record_code(source_literals::str_cnsl.get(), true);
		let at = |offset| {
			Some(BlockBound {
				owner: BlockOwner::Global(globals::main_screen),
				offset,
			})
		};
		io.block_begin = at(0x4dbc);
		io.block_end = at(0x4e98);
		io.size = 0xe4;
		cx.ui.saved_hold_timer_vtable = gog_timer_vtable_word;
	}

	/// The main screen's destructor (0x004df360): its vtables; the redraw
	/// list erased (its places set to -1) and the selectable units' nodes
	/// each deleted (their slot 0, with 1), as the class has no destructor
	/// of its own (before the animator's and the turn's timer's
	/// destructors rather than after them, which read nothing of it); then
	/// the animator's end, the redraw list's (its storage freed), the turn's
	/// timer's, the interface's, the turn's window's, two timers', the unit
	/// holder's, the map's messages', the CNSL record's and the form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = vtable!(main_screen_vtable);
		cx.ui
			.windows
			.part_mut::<Form>(id)
			.surface
			.surface_vtable
			.vtable = vtable!(main_screen_part_vtable);
		let s = screen_mut(cx, id);
		s.cnsl.io.vtable = vtable!(main_screen_cnsl_vtable);
		map_list_destroy_range(&mut s.map_list.places);
		s.map_list.places.clear();
		delete_selectable_nodes(s);
		let mut animator = std::mem::take(&mut s.animator);
		animator.destruct(cx.es);
		screen_mut(cx, id).animator = animator;
		screen_mut(cx, id).map_list.destruct();
		destruct_timer(cx, |ui| {
			&mut ui.windows.part_mut::<MainScreen>(id).turn_timer
		});
		let (gui, turn_window) = {
			let s = screen_mut(cx, id);
			(s.main_gui.id, s.turn_window.id)
		};
		MainGui::destruct(cx, gui);
		Form::destruct(cx, turn_window);
		for hold in [true, false] {
			destruct_timer(cx, |ui| {
				let s = ui.windows.part_mut::<MainScreen>(id);
				if hold {
					&mut s.hold_timer
				} else {
					&mut s.click_timer
				}
			});
		}
		screen_mut(cx, id).current_unit_holder.destruct();
		for k in (0..50).rev() {
			MapMessage::destruct(cx, id, k);
		}
		// The CNSL record's base's destructor.
		screen_mut(cx, id).cnsl.io.vtable = vtable!(dataio_vtable);
		Form::destruct(cx, id);
	}
}

/// The selectable units' nodes each deleted (their slot 0, with 1), and
/// the list emptied.
fn delete_selectable_nodes(s: &mut MainScreen) {
	let units = &mut s.selectable;
	let mut node = units.first;
	while let Some(n) = node {
		let next = units.nodes[n].next;
		UnitIdNode::delete_with(&mut units.nodes, n, 1);
		node = next;
	}
	units.first = None;
	units.last = None;
	units.count = 0;
}
