//! The city screen's life: the global's static constructor and the
//! destructor it gives atexit, the constructor and destructor of the form
//! and its members, the deleting destructors of its classes, and the
//! thunks of its vtables' slots.
//!
//! The constructor and the destructor omit the original's exception state:
//! C++ exceptions are never dispatched, so the unwind funclets never run.

use civ3_engine::animation::Animation;
use civ3_engine::flc::Sprite;
use civ3_engine::pcx::{Buffer, BufferClass};
use civ3_engine::regions::WindowId;
use civ3_game::net::multiplayer::is_multiplayer;

use crate::city::city_form_units::improvements_list_click;
use crate::city_form::{
	CityManagementWindow, CityWindowListBox, ImprovementList, ProductionButton, ProductionList,
};
use crate::controls::list_box::list_box_attach;
use crate::controls::list_box_form::{
	list_box_chosen, list_box_forget_hover, list_box_form_scroll_moved,
	list_box_notify_left_button_down, list_box_notify_left_double_click,
	list_box_parent_left_button_up, list_box_scroll, list_box_wheel,
};
use crate::controls::list_box_input::{list_box_mouse_down, list_box_mouse_move, list_box_paint};
use crate::controls::{BaseButton, FlatButton};
use crate::dispatch;
use crate::engine::form::GraphicWindow;
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::list_box::{ClickOnlyListBox, ListBox};
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;
use crate::windows::{ClassId, Held};

/// A sprite of the engine's sprites constructed.
fn construct_sprite(cx: &mut UiCx<'_>, sprite: Held<Sprite>) {
	cx.es.sprites[sprite.0] = Sprite::new();
}

/// A sprite of the engine's sprites destroyed.
fn destruct_sprite(cx: &mut UiCx<'_>, sprite: Held<Sprite>) {
	let mut s = std::mem::take(&mut cx.es.sprites[sprite.0]);
	s.destruct(cx.es);
	cx.es.sprites[sprite.0] = s;
}

/// The screen's form's vtables: its own and its surface's.
fn write_vtables(cx: &mut UiCx<'_>, id: WindowId) {
	cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(CITY_MANAGEMENT_WINDOW_VTABLE);
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(id)
		.surface
		.buffer_vtable = BufferClass {
		vtable: civ3_base::vtable!(CITY_MANAGEMENT_WINDOW_SURFACE_VTABLE),
		owner_window: Some(id),
	};
}

/// The form's members, in the order of their places: its buttons, its
/// sprites up to the bars, the surface among them, and the sprites past the
/// arrays of the heap. The two sprites of the heap's arrays' block and the
/// boxes have no constructor.
struct Members {
	production_button: WindowId,
	buttons: [WindowId; 8],
	sprites_before_surface: Vec<Held<Sprite>>,
	sprites_after_surface: Vec<Held<Sprite>>,
	units_scroll_bar: WindowId,
	production_list: WindowId,
	queue_list: WindowId,
	improvements_list: WindowId,
	queue_window: WindowId,
	unit_animation: Held<Animation>,
	queue_base: Held<Sprite>,
}

fn members(cx: &UiCx<'_>, id: WindowId) -> Members {
	let form = cx.ui.windows.part::<CityManagementWindow>(id);
	let mut before = vec![form.background];
	before.extend(form.hurry_pictures);
	before.extend(form.governor_pictures);
	before.extend(form.draft_pictures);
	before.extend(form.production_pictures);
	before.push(form.citizens_head);
	let mut after = Vec::new();
	after.extend(form.icons);
	after.extend(form.large_icons);
	Members {
		production_button: form.production_button.id,
		buttons: [
			form.city_view_button.id,
			form.close_button.id,
			form.next_button.id,
			form.previous_button.id,
			form.hurry_button.id,
			form.draft_button.id,
			form.governor_button.id,
			form.resources_button.id,
		],
		sprites_before_surface: before,
		sprites_after_surface: after,
		units_scroll_bar: form.units_scroll_bar.id,
		production_list: form.production_list.id,
		queue_list: form.queue_list.id,
		improvements_list: form.improvements_list.id,
		queue_window: form.queue_window.id,
		unit_animation: form.unit_animation,
		queue_base: form.queue_base,
	}
}

/// The sprites between the 0x6180 sprite and the arrays of the heap, in
/// the order of their places: the strategic resources' button's pictures,
/// the previous, next, City View and close buttons', and the bars.
fn bar_sprites(cx: &UiCx<'_>, id: WindowId) -> Vec<Held<Sprite>> {
	let form = cx.ui.windows.part::<CityManagementWindow>(id);
	let mut sprites = Vec::new();
	sprites.extend(form.resources_pictures);
	sprites.extend(form.previous_pictures);
	sprites.extend(form.next_pictures);
	sprites.extend(form.city_view_pictures);
	sprites.extend(form.close_pictures);
	sprites.extend([
		form.bottom_bar,
		form.bottom_alpha,
		form.top_bar,
		form.top_alpha,
		form.queue_box,
		form.queue_bar,
	]);
	sprites
}

impl CityManagementWindow {
	/// The screen (0x00416170): its form, its buttons (the production's of
	/// its own class), its sprites, its surface, its scroll bar, its three
	/// lists, the queue's window, its unit's animation and the queue's
	/// base, in the order of their places; then its state.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		write_vtables(cx, id);
		let m = members(cx, id);
		ProductionButton::construct(cx, m.production_button);
		for button in m.buttons {
			FlatButton::construct(cx, button);
		}
		for sprite in m.sprites_before_surface {
			construct_sprite(cx, sprite);
		}
		cx.engine(|calls, ui| {
			ui.windows.part_mut::<CityManagementWindow>(id).surface_59cc = Buffer::new(calls);
		});
		for sprite in m.sprites_after_surface {
			construct_sprite(cx, sprite);
		}
		cx.ui
			.windows
			.part_mut::<CityManagementWindow>(id)
			.sprite_6180 = Sprite::new();
		for sprite in bar_sprites(cx, id) {
			construct_sprite(cx, sprite);
		}
		let form = cx.ui.windows.part_mut::<CityManagementWindow>(id);
		form.sprite_6664 = Sprite::new();
		form.sprite_6690 = Sprite::new();
		ScrollBar::construct(cx, m.units_scroll_bar);
		ProductionList::construct(cx, m.production_list);
		CityWindowListBox::construct(cx, m.queue_list);
		ImprovementList::construct(cx, m.improvements_list);
		GraphicWindow::construct(cx, m.queue_window);
		let animation = Animation::new(cx.es);
		cx.es.animations[m.unit_animation.0] = animation;
		construct_sprite(cx, m.queue_base);

		let form = cx.ui.windows.part_mut::<CityManagementWindow>(id);
		form.city = None;
		form.started_up = 0;
		form.list_shown = 0;
		form.queue_shown = 0;
		form.adding_to_queue = 0;
		form.is_open = 0;
		form.tip_shown = 0;
		form.hover_citizen = -1;
		form.citizens_due = 0;
		form.line_copy = None;
		form.opener = 0;
		form.improvement_icons_small = None;
		form.improvement_icons_large = None;
		form.luxury_icons = None;
		form.section_labels = Default::default();
		form.city_name_texts = Default::default();
		form.culture_texts = Default::default();
		form.queue_texts = Default::default();
		form.garrison_texts = Default::default();
		// The paths it read its art from last: none yet.
		for path in &mut form.paths {
			path.data_mut()[0] = 0;
		}
	}

	/// Its texts and its icons freed, then its members' destructors, the
	/// last first, and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		write_vtables(cx, id);
		// Its texts of Text\labels.txt, each a block of the heap, and the
		// copy of a line.
		let form = cx.ui.windows.part_mut::<CityManagementWindow>(id);
		form.section_labels = Default::default();
		form.city_name_texts = Default::default();
		form.culture_texts = Default::default();
		form.queue_texts = Default::default();
		form.garrison_texts = Default::default();
		form.line_copy = None;
		// Its arrays of sprites of new[], by their deleting destructors.
		CityManagementWindow::delete_sprite_array(cx, id, |f| &mut f.improvement_icons_small);
		CityManagementWindow::delete_sprite_array(cx, id, |f| &mut f.improvement_icons_large);
		CityManagementWindow::delete_sprite_array(cx, id, |f| &mut f.luxury_icons);

		let m = members(cx, id);
		destruct_sprite(cx, m.queue_base);
		let mut animation = std::mem::take(&mut cx.es.animations[m.unit_animation.0]);
		animation.destruct(cx.es);
		cx.es.animations[m.unit_animation.0] = animation;
		GraphicWindow::destruct(cx, m.queue_window);
		ImprovementList::destruct(cx, m.improvements_list);
		CityWindowListBox::destruct(cx, m.queue_list);
		ProductionList::destruct(cx, m.production_list);
		ScrollBar::destruct(cx, m.units_scroll_bar);
		let es = &mut *cx.es;
		let form = cx.ui.windows.part_mut::<CityManagementWindow>(id);
		form.sprite_6690.destruct(es);
		form.sprite_6664.destruct(es);
		for sprite in bar_sprites(cx, id).into_iter().rev() {
			destruct_sprite(cx, sprite);
		}
		let es = &mut *cx.es;
		cx.ui
			.windows
			.part_mut::<CityManagementWindow>(id)
			.sprite_6180
			.destruct(es);
		for sprite in m.sprites_after_surface.into_iter().rev() {
			destruct_sprite(cx, sprite);
		}
		cx.engine(|calls, ui| {
			ui.windows
				.part_mut::<CityManagementWindow>(id)
				.surface_59cc
				.destruct(calls);
		});
		for sprite in m.sprites_before_surface.into_iter().rev() {
			destruct_sprite(cx, sprite);
		}
		for button in m.buttons.into_iter().rev() {
			FlatButton::destruct(cx, button);
		}
		ProductionButton::destruct(cx, m.production_button);
		GraphicWindow::destruct(cx, id);
	}

	/// An array of sprites of the heap deleted (its deleting destructor
	/// with 3: each sprite destroyed, the last first, and the block freed),
	/// and none kept.
	pub fn delete_sprite_array(
		cx: &mut UiCx<'_>,
		id: WindowId,
		array: impl Fn(&mut CityManagementWindow) -> &mut Option<Vec<civ3_engine::flc::SpriteRef>>,
	) {
		let Some(sprites) = array(cx.ui.windows.part_mut::<CityManagementWindow>(id)).take() else {
			return;
		};
		for &sprite in sprites.iter().rev() {
			let mut s = std::mem::take(&mut cx.es.sprites[sprite]);
			s.destruct(cx.es);
			cx.es.sprites.remove(sprite);
		}
	}

	/// Its deleting destructor (0x004167e0): ended, and freed where `flags`
	/// has 1.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		CityManagementWindow::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// The screen's poll (its vtable's slot 0x118): the network's messages
	/// handled, then, in a network game, the screen closed where it shows
	/// another's city and the player cannot work it (the debug bits' 4,
	/// which a network game clears), or shows none while open. It returns
	/// 1.
	pub fn on_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::net::poll::poll(cx);
		if !is_multiplayer(cx.gs) {
			return 1;
		}
		if let Some(city) = cx.ui.windows.part::<CityManagementWindow>(id).city {
			let screen_player = cx
				.ui
				.windows
				.part::<crate::main_screen::Console>(cx.ui.console.id)
				.screen_player;
			if u32::from(cx.gs.cities[city].owner) == screen_player as u32 {
				return 1;
			}
			if is_multiplayer(cx.gs) {
				return 1;
			}
			if is_multiplayer(cx.gs) {
				cx.gs.game.debug_bits &= !0x0c;
			}
			if cx.gs.game.debug_bits & 4 != 4 {
				return 1;
			}
		}
		if cx.ui.windows.part::<CityManagementWindow>(id).is_open != 0 {
			CityManagementWindow::close_city_management(cx, id);
		}
		1
	}

	/// The deleting destructor of the screen's surface (its second vtable's
	/// slot 0), from its surface.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		CityManagementWindow::delete_instance(cx, id, free);
	}
}

/// The global's static constructor, entry 0x0068000c of the C runtime's
/// table of initialisers, and the destructor it gives atexit.
pub fn city_form_static_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.city_management.id;
	CityManagementWindow::construct(cx, id);
	at_exit(cx, ExitDestroyer::CityManagementWindowStaticDestroy);
}

pub fn city_form_static_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.city_management.id;
	CityManagementWindow::destruct(cx, id);
}

/// The production button's vtables: its own and its surface's.
fn production_button_vtables(cx: &mut UiCx<'_>, id: WindowId) {
	cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(PRODUCTION_BUTTON_VTABLE);
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(id)
		.surface
		.buffer_vtable = BufferClass {
		vtable: civ3_base::vtable!(PRODUCTION_BUTTON_PART_VTABLE),
		owner_window: Some(id),
	};
}

impl ProductionButton {
	/// Its constructor: the button's, then its vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		FlatButton::construct(cx, id);
		production_button_vtables(cx, id);
	}

	/// Its destructor: its vtables, then the button's, of which the original
	/// calls a copy, 0x00416800.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		production_button_vtables(cx, id);
		FlatButton::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		ProductionButton::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same from its surface.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		ProductionButton::delete_instance(cx, id, free);
	}
}

/// A list's four vtables: its own, its form's, its surface's and its list
/// part's.
fn list_vtables(
	cx: &mut UiCx<'_>,
	id: WindowId,
	own: civ3_base::Vtable,
	form: civ3_base::Vtable,
	surface: civ3_base::Vtable,
	part: civ3_base::Vtable,
) {
	let (window, list) = cx.ui.windows.window_and_part_mut::<ListBox>(id);
	window.vtable = form;
	list.form.surface.buffer_vtable = BufferClass {
		vtable: surface,
		owner_window: Some(id),
	};
	list.part.vtable = part;
	list.vtable = own;
}

fn city_list_vtables(cx: &mut UiCx<'_>, id: WindowId) {
	list_vtables(
		cx,
		id,
		civ3_base::vtable!(CITY_WINDOW_LIST_BOX_VTABLE),
		civ3_base::vtable!(CITY_WINDOW_LIST_BOX_FORM_VTABLE),
		civ3_base::vtable!(CITY_WINDOW_LIST_BOX_SURFACE_VTABLE),
		civ3_base::vtable!(CITY_WINDOW_LIST_BOX_PART_VTABLE),
	);
}

impl CityWindowListBox {
	/// Its constructor: the tagged list box's, then its vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		ClickOnlyListBox::construct(cx, id);
		city_list_vtables(cx, id);
	}

	/// Its destructor: its vtables, then the tagged list box's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		city_list_vtables(cx, id);
		ClickOnlyListBox::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0, from its form.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		delete_list(cx, id, free);
	}

	/// `void delete_owned(uint32_t)`: the same from its surface.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		delete_list(cx, id, free);
	}

	/// The same from its list part.
	pub fn part_delete(cx: &mut UiCx<'_>, id: WindowId, free: bool) -> WindowId {
		delete_list(cx, id, free)
	}
}

impl ProductionList {
	/// Its constructor: the city list's, then its vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		CityWindowListBox::construct(cx, id);
		production_list_vtables(cx, id);
	}

	/// Its destructor: its vtables, then the city list's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		production_list_vtables(cx, id);
		CityWindowListBox::destruct(cx, id);
	}
}

fn production_list_vtables(cx: &mut UiCx<'_>, id: WindowId) {
	list_vtables(
		cx,
		id,
		civ3_base::vtable!(PRODUCTION_LIST_VTABLE),
		civ3_base::vtable!(PRODUCTION_LIST_FORM_VTABLE),
		civ3_base::vtable!(PRODUCTION_LIST_SURFACE_VTABLE),
		civ3_base::vtable!(PRODUCTION_LIST_PART_VTABLE),
	);
}

impl ImprovementList {
	/// Its constructor: the city list's, then its vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		CityWindowListBox::construct(cx, id);
		improvements_list_vtables(cx, id);
	}

	/// Its destructor: its vtables, then the city list's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		improvements_list_vtables(cx, id);
		CityWindowListBox::destruct(cx, id);
	}
}

fn improvements_list_vtables(cx: &mut UiCx<'_>, id: WindowId) {
	list_vtables(
		cx,
		id,
		civ3_base::vtable!(IMPROVEMENT_LIST_VTABLE),
		civ3_base::vtable!(IMPROVEMENT_LIST_FORM_VTABLE),
		civ3_base::vtable!(IMPROVEMENT_LIST_SURFACE_VTABLE),
		civ3_base::vtable!(IMPROVEMENT_LIST_PART_VTABLE),
	);
}

/// A list of the screen's deleted, `this` its form: its destructor (the
/// class's own, which the tagged list box's virtual destructor reaches),
/// then the list freed with `flags`' 1 (the original's 0x00426ed0, which
/// its three thunks jump to).
fn delete_list(cx: &mut UiCx<'_>, list: WindowId, free: bool) -> WindowId {
	match cx.ui.windows.class(list) {
		ClassId::ProductionList => ProductionList::destruct(cx, list),
		ClassId::ImprovementList => ImprovementList::destruct(cx, list),
		ClassId::CityWindowListBox => CityWindowListBox::destruct(cx, list),
		_ => ClickOnlyListBox::destruct(cx, list),
	}
	if free {
		cx.ui.windows.free(cx.es, list);
	}
	list
}

impl ScrollBar {
	/// `void delete_instance(uint32_t)`, slot 0x0: the scroll bar's deleting
	/// destructor.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		ScrollBar::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}
	/// `void delete_owned(uint32_t)`: the same from its surface.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		ScrollBar::delete_instance(cx, id, free);
	}
}

// The lists' form slots that are the list box's, by their offsets in the
// form's vtable. A list's form, its list part and its list box's own form
// are the one window here, which each takes.

pub fn tagged_list_box_inherited_scroll_bar(cx: &mut UiCx<'_>, base: WindowId) -> Option<WindowId> {
	BaseButton::make_parent_scroll_bar(cx, base)
}

pub fn tagged_list_box_detach_scroll_bar(
	cx: &mut UiCx<'_>,
	base: WindowId,
	bar: Option<WindowId>,
) -> Option<WindowId> {
	BaseButton::release_parent_scroll_bar(cx, base, bar)
}

pub fn tagged_list_box_paint(cx: &mut UiCx<'_>, base: WindowId) {
	list_box_paint(cx, base);
}

pub fn tagged_list_box_input_wheel(
	cx: &mut UiCx<'_>,
	base: WindowId,
	delta: i32,
	keys: u32,
	position: u32,
) {
	list_box_wheel(cx, base, delta, keys, position);
}

pub fn tagged_list_box_mouse_move(cx: &mut UiCx<'_>, base: WindowId, x: u32, y: u32) {
	list_box_mouse_move(cx, base, x as i32, y as i32);
}

pub fn tagged_list_box_input_leave(cx: &mut UiCx<'_>, base: WindowId, x: u32, y: u32) {
	list_box_forget_hover(cx, base, x, y);
}

pub fn tagged_list_box_left_button_up(cx: &mut UiCx<'_>, base: WindowId, x: u32, y: u32) {
	list_box_parent_left_button_up(cx, base, x, y);
}

pub fn tagged_list_box_left_button_down(cx: &mut UiCx<'_>, base: WindowId, x: u32, y: u32) {
	list_box_mouse_down(cx, base, x as i32, y as i32);
}

pub fn tagged_list_box_left_double_click(cx: &mut UiCx<'_>, base: WindowId, row: u32, value: u32) {
	list_box_chosen(cx, base, row, value);
}

pub fn tagged_list_box_right_double_click(
	cx: &mut UiCx<'_>,
	base: WindowId,
	first: u32,
	second: u32,
) -> u32 {
	list_box_notify_left_double_click(cx, base, first, second)
}

pub fn tagged_list_box_scroll_tracked(
	cx: &mut UiCx<'_>,
	base: WindowId,
	first: u32,
	second: u32,
) -> u32 {
	list_box_form_scroll_moved(cx, base, first, second)
}

pub fn tagged_list_box_scroll_moved(cx: &mut UiCx<'_>, base: WindowId, direction: i32, count: i32) {
	list_box_scroll(cx, base, direction, count);
}

pub fn tagged_list_box_set_focus(_: &mut UiCx<'_>, _: WindowId, _focused: u32) {}

pub fn tagged_list_box_part_attach(
	cx: &mut UiCx<'_>,
	base: WindowId,
	parent: Option<WindowId>,
	x: i32,
	y: i32,
	flags: u32,
) -> u32 {
	list_box_attach(cx, base, parent, x, y, flags) as u32
}

pub fn tagged_list_box_part_paint(cx: &mut UiCx<'_>, base: WindowId) {
	list_box_paint(cx, base);
}

/// A key down in a list (its form's slot 0x90): the arrows and the
/// keypad's 2, 4, 6 and 8 are its parent's (the parent's key down, with 0
/// and the key), which the list keeps (`ClickOnlyListBox::parent`); others are
/// not taken (0).
pub fn tagged_list_box_key_down(cx: &mut UiCx<'_>, base: WindowId, key: u32) -> u32 {
	let parent = cx.ui.windows.part::<ClickOnlyListBox>(base).parent;
	let arrow = (0x25..=0x28).contains(&key);
	let keypad = key == 0x62 || key == 0x64 || key == 0x66 || key == 0x68;
	let Some(parent) = parent else {
		return 0;
	};
	if !(arrow || keypad) {
		return 0;
	}
	dispatch::on_key_click(cx, parent, 0, key as i32)
}

/// The improvements list's slots of its own: its 0x74 the vector's no-op
/// (0x004c1e80, which pops two), its 0x80 the improvement's popup
/// (`improvements_list_click`), its 0x84 the list box's notice of a press.
pub fn improvements_list_left_button_up(_: &mut UiCx<'_>, _: WindowId, _x: u32, _y: u32) {}

pub fn improvements_list_right_up(cx: &mut UiCx<'_>, base: WindowId, x: u32, y: u32) {
	improvements_list_click(cx, base, x, y);
}

pub fn improvements_list_right_down(cx: &mut UiCx<'_>, base: WindowId, x: u32, y: u32) -> u32 {
	list_box_notify_left_button_down(cx, base, x, y)
}
