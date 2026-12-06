//! The window arena, the class tree's dispatch and its re-entry, on the
//! interface's real state.

use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;
use civ3_game::state::GameState;
use std::panic::{AssertUnwindSafe, catch_unwind};
use std::sync::Mutex;

use crate::city_form::{CityList, ImprovementsList};
use crate::dispatch;
use crate::engine::form::{Form, ModalPoll, Window};
use crate::governor::Governor;
use crate::list_box::{ListBox, TaggedListBox};
use crate::main_screen::{MainGui, MainScreen};
use crate::picker::PickerClass;
use crate::popup::PopupChoices;
use crate::state::{InterfaceState, UiCx};
use crate::windows::{ClassId, Part};

/// The game's, the engine's and the interface's states before the game
/// starts.
fn states() -> (Box<GameState>, Box<EngineState>, Box<InterfaceState>) {
	let mut es = Box::new(EngineState::new());
	let gs = GameState::new(&mut es);
	let ui = Box::new(InterfaceState::new(&mut es));
	(gs, es, ui)
}

#[test]
fn statics_are_made_with_the_state() {
	let (_gs, mut es, mut ui) = states();
	// The main screen holds its interface, which holds its progress window.
	let screen = ui.main_screen.id;
	assert_eq!(ui.windows.class(screen), ClassId::MainScreen);
	let gui = ui.windows.part::<MainScreen>(screen).main_gui.id;
	assert_eq!(ui.windows.class(gui), ClassId::MainGui);
	let progress = ui.windows.part::<MainGui>(gui).progress.id;
	assert_eq!(ui.windows.class(progress), ClassId::ProgressWindow);
	// Zero-filled, as the original's static storage is before its
	// constructor.
	assert_eq!(ui.windows.window(screen).vtable, civ3_base::Vtable::NONE);
	assert_eq!(ui.windows.part::<MainScreen>(screen).screen_player, 0);
	// What the original's.data initializes.
	assert_eq!(
		(ui.menu_border, ui.menu_margin, ui.main_menu_choice),
		(2, 10, -1)
	);
	assert_eq!(ui.window_frame_settings.background_color, 247);
	assert_eq!(ui.window_frame_initial[4], Some(ui.popup_border_top));
	assert_eq!(es.surface_frames[ui.popup_frame].key, 7);
	assert_eq!(ui.net.mp_remark_group.get(), b"NetWork");
	assert_eq!(ui.aerial_view_art_shapes[..3], [2, 1, 0]);

	// A window's storage freed goes with the windows it holds: the screen,
	// its turn window and interface; the interface's 19 buttons, 42 command
	// buttons and progress window; and its notice popup, with the popup's
	// OK and Cancel buttons, its choices and its advisor's head.
	let notice = ui.windows.part::<MainGui>(gui).notice_window.id;
	let before = ui.windows.len();
	ui.windows.free(&mut es, screen);
	assert_eq!(ui.windows.len(), before - (3 + 19 + 42 + 1 + 5));
	assert!(
		!ui.windows.contains(gui) && !ui.windows.contains(notice) && !ui.windows.contains(progress)
	);
}

#[test]
fn parts_follow_the_bases() {
	let (_gs, mut es, mut ui) = states();
	let list = ui.windows.make::<ImprovementsList>(&mut es).id;
	// An improvements list is a city list, a tagged list box, a list box and
	// a form, and nothing else.
	assert!(CityList::of(&ui.windows[list].class).is_some());
	assert!(TaggedListBox::of(&ui.windows[list].class).is_some());
	assert!(ListBox::of(&ui.windows[list].class).is_some());
	assert!(Form::of(&ui.windows[list].class).is_some());
	assert!(PopupChoices::of(&ui.windows[list].class).is_none());
	// The same form part, by any route.
	ui.windows.part_mut::<Form>(list).surface.indent = 7;
	assert_eq!(
		ui.windows
			.part::<ImprovementsList>(list)
			.city_list
			.tagged_list_box
			.list_box
			.form
			.surface
			.indent,
		7
	);
	let (window, form) = ui.windows.window_and_part_mut::<Form>(list);
	window.flags = 1;
	form.surface.indent += 1;
	assert_eq!(ui.windows.part::<ListBox>(list).form.surface.indent, 8);
	let plain = ui.windows.make_window();
	assert!(
		catch_unwind(AssertUnwindSafe(|| ui
			.windows
			.part::<Form>(plain)
			.surface
			.indent))
		.is_err()
	);
}

#[test]
fn a_slot_runs_the_most_derived_definition() {
	let (mut gs, mut es, mut ui) = states();
	let mut cx = UiCx::new(&mut gs, &mut es, &mut ui);
	let window = cx.ui.windows.make_window();
	let form = cx.ui.windows.make::<Form>(cx.es).id;
	let list = cx.ui.windows.make::<ListBox>(cx.es).id;
	let choices = cx.ui.windows.make::<PopupChoices>(cx.es).id;
	let tagged = cx.ui.windows.make::<TaggedListBox>(cx.es).id;
	let improvements = cx.ui.windows.make::<ImprovementsList>(cx.es).id;

	// has_drawing_surface: the base's (Window, false), the intermediate
	// class's (Form, true) on a form and on a list box, which inherits it,
	// and the most-derived class's own (PopupChoices).
	assert!(!dispatch::has_drawing_surface(&mut cx, window));
	assert!(dispatch::has_drawing_surface(&mut cx, form));
	assert!(dispatch::has_drawing_surface(&mut cx, list));
	assert!(dispatch::has_drawing_surface(&mut cx, choices));

	// inherited_scroll_bar, defined by Window, ListBox and TaggedListBox: a
	// form runs the base's, a list box its own (which asks its parent for
	// its scroll bar where its window's flags have 0x40), and a tagged list
	// box and an improvements list, whose city list defines none, the
	// tagged list box's, the list box's own again.
	assert_eq!(dispatch::inherited_scroll_bar(&mut cx, form), None);
	let w = cx.ui.windows.window_mut(list);
	w.flags |= 0x40;
	w.parent = Some(window);
	// The list box's parent is a plain window, whose make_scroll_bar
	// answers none; so is a tagged list box's or an improvements list's
	// where its window's flags have 0x40, and none is asked without.
	assert_eq!(dispatch::inherited_scroll_bar(&mut cx, list), None);
	assert_eq!(dispatch::inherited_scroll_bar(&mut cx, tagged), None);
	let w = cx.ui.windows.window_mut(improvements);
	w.flags |= 0x40;
	w.parent = Some(window);
	assert_eq!(dispatch::inherited_scroll_bar(&mut cx, improvements), None);

	// The base's definition by name, as the original's qualified call.
	assert_eq!(
		Window::detach_scroll_bar(&mut cx, list, Some(form)),
		Some(form)
	);

	// A slot that a class adds reaches only the classes derived from it.
	assert!(catch_unwind(AssertUnwindSafe(|| dispatch::draw_row(&mut cx, form, 0))).is_err());
}

/// What the nested loops saw, in their order.
static SEEN: Mutex<Vec<String>> = Mutex::new(Vec::new());
/// The window whose loop the outer poll runs.
static INNER: Mutex<Option<WindowId>> = Mutex::new(None);

fn note(what: String) {
	SEEN.lock().unwrap().push(what);
}

/// The outer window's poll: a nested modal loop on the inner window, whose
/// poll writes the outer window's data, read again once it returns.
fn outer_poll(cx: &mut UiCx<'_>) -> u32 {
	let outer = cx.ui.ui_defaults.modal_window.unwrap();
	let inner = INNER.lock().unwrap().unwrap();
	note(format!(
		"outer poll, depth {}",
		cx.ui.ui_defaults.modal_count
	));
	let ran = dispatch::run(cx, inner, 0, Some(ModalPoll::Test(inner_poll)), None);
	note(format!(
		"inner loop ended with {ran}, depth {}, the outer window's mark {}",
		cx.ui.ui_defaults.modal_count,
		cx.ui.windows.window(outer).unknown_268
	));
	assert_eq!(cx.ui.ui_defaults.modal_window, Some(outer));
	0
}

fn inner_poll(cx: &mut UiCx<'_>) -> u32 {
	note(format!(
		"inner poll, depth {}",
		cx.ui.ui_defaults.modal_count
	));
	// The window below on the stack, whose loop is on the stack too.
	let outer = cx.ui.modal_windows[0].unwrap();
	cx.ui.windows.window_mut(outer).unknown_268 = 42;
	0
}

#[test]
fn a_modal_loop_runs_inside_another() {
	let (mut gs, mut es, mut ui) = states();
	let mut cx = UiCx::new(&mut gs, &mut es, &mut ui);
	let outer = cx.ui.windows.make::<Form>(cx.es).id;
	let inner = cx.ui.windows.make_window();
	*INNER.lock().unwrap() = Some(inner);

	let ran = dispatch::run(&mut cx, outer, 0, Some(ModalPoll::Test(outer_poll)), None);

	assert_eq!(ran, 1);
	assert_eq!(cx.ui.ui_defaults.modal_count, 0);
	assert_eq!(cx.ui.ui_defaults.modal_window, None);
	assert_eq!(cx.ui.windows.window(outer).unknown_268, 42);
	assert_eq!(
		*SEEN.lock().unwrap(),
		[
			"outer poll, depth 1",
			"inner poll, depth 2",
			"inner loop ended with 1, depth 1, the outer window's mark 42",
		]
	);
}

#[test]
fn a_window_frees_the_pickers_it_holds() {
	let (_gs, mut es, mut ui) = states();
	// The governor holds its 14 general and 30 production pickers by value.
	let governor = ui.governor.id;
	let g = ui.windows.part::<Governor>(governor);
	let pickers: Vec<_> = g
		.general_pickers
		.iter()
		.chain(&g.production_pickers)
		.map(|held| held.picker)
		.collect();
	assert_eq!(pickers.len(), 44);
	let mut held_windows = Vec::new();
	for &picker in &pickers {
		let entry = ui.windows.pickers.get(picker).unwrap();
		assert!(matches!(entry.class, PickerClass::GovernorPicker(_)));
		entry.picker.embedded(&mut held_windows);
	}
	assert!(!held_windows.is_empty());
	assert!(held_windows.iter().all(|&w| ui.windows.contains(w)));

	// A picker made outside a window's making is its maker's.
	let own = ui
		.windows
		.make_picker(&mut es, PickerClass::GovernorPicker(Box::default()));
	ui.windows.free(&mut es, governor);
	assert!(pickers.iter().all(|&p| !ui.windows.pickers.contains(p)));
	assert!(held_windows.iter().all(|&w| !ui.windows.contains(w)));
	assert!(ui.windows.pickers.contains(own));
	ui.windows.free_picker(&mut es, own);
	assert!(!ui.windows.pickers.contains(own));
}
