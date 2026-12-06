//! The city screen's life: the global's static constructor and the
//! destructor it gives atexit, the constructor and destructor of the form
//! and its members, the deleting destructors of its classes, and the
//! thunks of its vtables' slots.
//!
//! The constructor and the destructor omit the original's exception state:
//! guest exceptions are never dispatched, so the unwind funclets never run.

use civ3_engine::animation::Animation;
use civ3_engine::audio_helpers::engine_noop_argument;
use civ3_engine::flc::Sprite;
use civ3_engine::game::folded_methods::method_noop_2;
use civ3_engine::pcx::{Surface, SurfaceClass};
use civ3_engine::regions::WindowId;
use civ3_engine::timer::Word;
use civ3_game::net::multiplayer::is_multiplayer;

use crate::city::city_form_units::improvements_list_click;
use crate::city_form::{
	CityForm, CityList, CityProductionButton, ImprovementsList, ProductionList,
};
use crate::controls::list_box::list_box_attach;
use crate::controls::list_box_form::{
	list_box_chosen, list_box_forget_hover, list_box_form_slot_e8, list_box_notice_78,
	list_box_notice_98, list_box_parent_slot_74, list_box_scroll, list_box_wheel,
};
use crate::controls::list_box_input::{list_box_mouse_down, list_box_mouse_move, list_box_paint};
use crate::controls::{Button, Control};
use crate::dispatch;
use crate::engine::form::Form;
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::list_box::{ListBox, TaggedListBox};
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
	cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(city_form_vtable);
	cx.ui.windows.part_mut::<Form>(id).surface.surface_vtable = SurfaceClass {
		vtable: civ3_base::vtable!(city_form_surface_vtable),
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
	let f = cx.ui.windows.part::<CityForm>(id);
	let mut before = vec![f.background];
	before.extend(f.hurry_pictures);
	before.extend(f.governor_pictures);
	before.extend(f.draft_pictures);
	before.extend(f.production_pictures);
	before.push(f.citizens_head);
	let mut after = Vec::new();
	after.extend(f.icons);
	after.extend(f.large_icons);
	Members {
		production_button: f.production_button.id,
		buttons: [
			f.city_view_button.id,
			f.close_button.id,
			f.next_button.id,
			f.previous_button.id,
			f.hurry_button.id,
			f.draft_button.id,
			f.governor_button.id,
			f.resources_button.id,
		],
		sprites_before_surface: before,
		sprites_after_surface: after,
		units_scroll_bar: f.units_scroll_bar.id,
		production_list: f.production_list.id,
		queue_list: f.queue_list.id,
		improvements_list: f.improvements_list.id,
		queue_window: f.queue_window.id,
		unit_animation: f.unit_animation,
		queue_base: f.queue_base,
	}
}

/// The sprites between the 0x6180 sprite and the arrays of the heap, in
/// the order of their places: the strategic resources' button's pictures,
/// the previous, next, City View and close buttons', and the bars.
fn bar_sprites(cx: &UiCx<'_>, id: WindowId) -> Vec<Held<Sprite>> {
	let f = cx.ui.windows.part::<CityForm>(id);
	let mut sprites = Vec::new();
	sprites.extend(f.resources_pictures);
	sprites.extend(f.previous_pictures);
	sprites.extend(f.next_pictures);
	sprites.extend(f.city_view_pictures);
	sprites.extend(f.close_pictures);
	sprites.extend([
		f.bottom_bar,
		f.bottom_alpha,
		f.top_bar,
		f.top_alpha,
		f.queue_box,
		f.queue_bar,
	]);
	sprites
}

impl CityForm {
	/// The screen (0x00416170): its form, its buttons (the production's of
	/// its own class), its sprites, its surface, its scroll bar, its three
	/// lists, the queue's window, its unit's animation and the queue's
	/// base, in the order of their places; then its state.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		write_vtables(cx, id);
		let m = members(cx, id);
		CityProductionButton::construct(cx, m.production_button);
		for button in m.buttons {
			Button::construct(cx, button);
		}
		for sprite in m.sprites_before_surface {
			construct_sprite(cx, sprite);
		}
		cx.engine(|calls, ui| {
			ui.windows.part_mut::<CityForm>(id).surface_59cc = Surface::new(calls);
		});
		for sprite in m.sprites_after_surface {
			construct_sprite(cx, sprite);
		}
		cx.ui.windows.part_mut::<CityForm>(id).sprite_6180 = Sprite::new();
		for sprite in bar_sprites(cx, id) {
			construct_sprite(cx, sprite);
		}
		let f = cx.ui.windows.part_mut::<CityForm>(id);
		f.sprite_6664 = Sprite::new();
		f.sprite_6690 = Sprite::new();
		ScrollBar::construct(cx, m.units_scroll_bar);
		ProductionList::construct(cx, m.production_list);
		CityList::construct(cx, m.queue_list);
		ImprovementsList::construct(cx, m.improvements_list);
		Form::construct(cx, m.queue_window);
		let animation = Animation::new(cx.es);
		cx.es.animations[m.unit_animation.0] = animation;
		construct_sprite(cx, m.queue_base);

		let f = cx.ui.windows.part_mut::<CityForm>(id);
		f.city = None;
		f.unknown_19c4 = 0;
		f.list_shown = 0;
		f.queue_shown = 0;
		f.adding_to_queue = 0;
		f.is_open = 0;
		f.tip_shown = 0;
		f.hover_citizen = -1;
		f.citizens_due = 0;
		f.line_copy = None;
		f.opener = 0;
		f.improvement_icons_small = None;
		f.improvement_icons_large = None;
		f.luxury_icons = None;
		f.section_labels = Default::default();
		f.city_name_texts = Default::default();
		f.culture_texts = Default::default();
		f.queue_texts = Default::default();
		f.garrison_texts = Default::default();
		// The paths it read its art from last: none yet.
		for path in &mut f.paths {
			path.data_mut()[0] = 0;
		}
	}

	/// Its texts and its icons freed, then its members' destructors, the
	/// last first, and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		write_vtables(cx, id);
		// Its texts of Text\labels.txt, each a block of the heap, and the
		// copy of a line.
		let f = cx.ui.windows.part_mut::<CityForm>(id);
		f.section_labels = Default::default();
		f.city_name_texts = Default::default();
		f.culture_texts = Default::default();
		f.queue_texts = Default::default();
		f.garrison_texts = Default::default();
		f.line_copy = None;
		// Its arrays of sprites of new[], by their deleting destructors.
		CityForm::delete_sprite_array(cx, id, |f| &mut f.improvement_icons_small);
		CityForm::delete_sprite_array(cx, id, |f| &mut f.improvement_icons_large);
		CityForm::delete_sprite_array(cx, id, |f| &mut f.luxury_icons);

		let m = members(cx, id);
		destruct_sprite(cx, m.queue_base);
		let mut animation = std::mem::take(&mut cx.es.animations[m.unit_animation.0]);
		animation.destruct(cx.es);
		cx.es.animations[m.unit_animation.0] = animation;
		Form::destruct(cx, m.queue_window);
		ImprovementsList::destruct(cx, m.improvements_list);
		CityList::destruct(cx, m.queue_list);
		ProductionList::destruct(cx, m.production_list);
		ScrollBar::destruct(cx, m.units_scroll_bar);
		let es = &mut *cx.es;
		let f = cx.ui.windows.part_mut::<CityForm>(id);
		f.sprite_6690.destruct(es);
		f.sprite_6664.destruct(es);
		for sprite in bar_sprites(cx, id).into_iter().rev() {
			destruct_sprite(cx, sprite);
		}
		let es = &mut *cx.es;
		cx.ui
			.windows
			.part_mut::<CityForm>(id)
			.sprite_6180
			.destruct(es);
		for sprite in m.sprites_after_surface.into_iter().rev() {
			destruct_sprite(cx, sprite);
		}
		cx.engine(|calls, ui| {
			ui.windows
				.part_mut::<CityForm>(id)
				.surface_59cc
				.destruct(calls);
		});
		for sprite in m.sprites_before_surface.into_iter().rev() {
			destruct_sprite(cx, sprite);
		}
		for button in m.buttons.into_iter().rev() {
			Button::destruct(cx, button);
		}
		CityProductionButton::destruct(cx, m.production_button);
		Form::destruct(cx, id);
	}

	/// An array of sprites of the heap deleted (its deleting destructor
	/// with 3: each sprite destroyed, the last first, and the block freed),
	/// and none kept.
	pub fn delete_sprite_array(
		cx: &mut UiCx<'_>,
		id: WindowId,
		array: impl Fn(&mut CityForm) -> &mut Option<Vec<civ3_engine::flc::SpriteRef>>,
	) {
		let Some(sprites) = array(cx.ui.windows.part_mut::<CityForm>(id)).take() else {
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
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		CityForm::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// The screen's poll (its vtable's slot 0x118): the network's messages
	/// handled, then, in a network game, the screen closed where it shows
	/// another's city and the player cannot work it (the debug bits' 4,
	/// which a network game clears), or shows none while open. It returns
	/// 1.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::net::poll::poll(cx);
		if !is_multiplayer(cx.gs) {
			return 1;
		}
		if let Some(city) = cx.ui.windows.part::<CityForm>(id).city {
			let screen_player = cx
				.ui
				.windows
				.part::<crate::main_screen::MainScreen>(cx.ui.main_screen.id)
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
		if cx.ui.windows.part::<CityForm>(id).is_open != 0 {
			CityForm::close_screen(cx, id);
		}
		1
	}

	/// The deleting destructor of the screen's surface (its second vtable's
	/// slot 0), from its surface.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		CityForm::delete_instance(cx, id, flags);
	}
}

/// The global's static constructor, entry 0x0068000c of the C runtime's
/// table of initialisers, and the destructor it gives atexit.
pub fn city_form_static_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.city_form.id;
	CityForm::construct(cx, id);
	at_exit(cx, ExitDestroyer::city_form_static_destroy)
}

pub fn city_form_static_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.city_form.id;
	CityForm::destruct(cx, id);
}

/// The production button's vtables: its own and its surface's.
fn production_button_vtables(cx: &mut UiCx<'_>, id: WindowId) {
	cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(city_production_button_vtable);
	cx.ui.windows.part_mut::<Form>(id).surface.surface_vtable = SurfaceClass {
		vtable: civ3_base::vtable!(city_production_button_part_vtable),
		owner_window: Some(id),
	};
}

impl CityProductionButton {
	/// Its constructor: the button's, then its vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Button::construct(cx, id);
		production_button_vtables(cx, id);
	}

	/// Its destructor: its vtables, then the button's, of which the original
	/// calls a copy, 0x00416800.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		production_button_vtables(cx, id);
		Button::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		CityProductionButton::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same from its surface.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		CityProductionButton::delete_instance(cx, id, flags);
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
	list.form.surface.surface_vtable = SurfaceClass {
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
		civ3_base::vtable!(city_list_vtable),
		civ3_base::vtable!(city_list_form_vtable),
		civ3_base::vtable!(city_list_surface_vtable),
		civ3_base::vtable!(city_list_part_vtable),
	);
}

impl CityList {
	/// Its constructor: the tagged list box's, then its vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		TaggedListBox::construct(cx, id);
		city_list_vtables(cx, id);
	}

	/// Its destructor: its vtables, then the tagged list box's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		city_list_vtables(cx, id);
		TaggedListBox::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0, from its form.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		delete_list(cx, id, flags);
	}

	/// `void delete_owned(uint32_t)`: the same from its surface.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		delete_list(cx, id, flags);
	}

	/// The same from its list part.
	pub fn part_delete(cx: &mut UiCx<'_>, id: WindowId, flags: u32) -> WindowId {
		delete_list(cx, id, flags)
	}
}

impl ProductionList {
	/// Its constructor: the city list's, then its vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		CityList::construct(cx, id);
		production_list_vtables(cx, id);
	}

	/// Its destructor: its vtables, then the city list's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		production_list_vtables(cx, id);
		CityList::destruct(cx, id);
	}
}

fn production_list_vtables(cx: &mut UiCx<'_>, id: WindowId) {
	list_vtables(
		cx,
		id,
		civ3_base::vtable!(production_list_vtable),
		civ3_base::vtable!(production_list_form_vtable),
		civ3_base::vtable!(production_list_surface_vtable),
		civ3_base::vtable!(production_list_part_vtable),
	);
}

impl ImprovementsList {
	/// Its constructor: the city list's, then its vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		CityList::construct(cx, id);
		improvements_list_vtables(cx, id);
	}

	/// Its destructor: its vtables, then the city list's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		improvements_list_vtables(cx, id);
		CityList::destruct(cx, id);
	}
}

fn improvements_list_vtables(cx: &mut UiCx<'_>, id: WindowId) {
	list_vtables(
		cx,
		id,
		civ3_base::vtable!(improvements_list_vtable),
		civ3_base::vtable!(improvements_list_form_vtable),
		civ3_base::vtable!(improvements_list_surface_vtable),
		civ3_base::vtable!(improvements_list_part_vtable),
	);
}

/// A list of the screen's deleted, `this` its form: its destructor (the
/// class's own, which the tagged list box's virtual destructor reaches),
/// then the list freed with `flags`' 1 (the original's 0x00426ed0, which
/// its three thunks jump to).
fn delete_list(cx: &mut UiCx<'_>, list: WindowId, flags: u32) -> WindowId {
	match cx.ui.windows.class(list) {
		ClassId::ProductionList => ProductionList::destruct(cx, list),
		ClassId::ImprovementsList => ImprovementsList::destruct(cx, list),
		ClassId::CityList => CityList::destruct(cx, list),
		_ => TaggedListBox::destruct(cx, list),
	}
	if flags & 1 != 0 {
		cx.ui.windows.free(cx.es, list);
	}
	list
}

impl ScrollBar {
	/// `void delete_instance(uint32_t)`, slot 0x0: the scroll bar's deleting
	/// destructor.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		ScrollBar::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}
	/// `void delete_owned(uint32_t)`: the same from its surface.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		ScrollBar::delete_instance(cx, id, flags);
	}
}

// The lists' form slots that are the list box's, by their offsets in the
// form's vtable. A list's form, its list part and its list box's own form
// are the one window here, which each takes.

pub fn tagged_list_box_slot_18(cx: &mut UiCx<'_>, base: WindowId) -> Option<WindowId> {
	Control::parent_slot_20(cx, base)
}

pub fn tagged_list_box_slot_1c(
	cx: &mut UiCx<'_>,
	base: WindowId,
	bar: Option<WindowId>,
) -> Option<WindowId> {
	Control::parent_slot_24(cx, base, bar)
}

pub fn tagged_list_box_slot_58(cx: &mut UiCx<'_>, base: WindowId) -> u32 {
	list_box_paint(cx, base)
}

pub fn tagged_list_box_slot_64(
	cx: &mut UiCx<'_>,
	base: WindowId,
	delta: i32,
	keys: u32,
	position: u32,
) -> u32 {
	list_box_wheel(cx, base, delta, keys, position);
	0
}

pub fn tagged_list_box_slot_6c(cx: &mut UiCx<'_>, base: WindowId, x: u32, y: u32) -> u32 {
	list_box_mouse_move(cx, base, x as i32, y as i32);
	0
}

pub fn tagged_list_box_slot_70(cx: &mut UiCx<'_>, base: WindowId, x: u32, y: u32) -> u32 {
	list_box_forget_hover(cx, base, x, y);
	0
}

pub fn tagged_list_box_slot_74(cx: &mut UiCx<'_>, base: WindowId, x: u32, y: u32) -> u32 {
	list_box_parent_slot_74(cx, base, x, y);
	0
}

pub fn tagged_list_box_slot_78(cx: &mut UiCx<'_>, base: WindowId, x: u32, y: u32) -> u32 {
	list_box_mouse_down(cx, base, x as i32, y as i32);
	0
}

pub fn tagged_list_box_slot_98(cx: &mut UiCx<'_>, base: WindowId, row: u32, value: u32) -> u32 {
	list_box_chosen(cx, base, row, value);
	0
}

pub fn tagged_list_box_slot_9c(cx: &mut UiCx<'_>, base: WindowId, first: u32, second: u32) -> u32 {
	list_box_notice_98(cx, base, first, second)
}

pub fn tagged_list_box_slot_e4(cx: &mut UiCx<'_>, base: WindowId, first: u32, second: u32) -> u32 {
	list_box_form_slot_e8(cx, base, first, second)
}

pub fn tagged_list_box_slot_e8(
	cx: &mut UiCx<'_>,
	base: WindowId,
	direction: i32,
	count: i32,
) -> u32 {
	list_box_scroll(cx, base, direction, count);
	0
}

pub fn tagged_list_box_slot_f0(_: &mut UiCx<'_>, _: WindowId, focused: u32) -> u32 {
	engine_noop_argument(Word::Integer(focused));
	0
}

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

pub fn tagged_list_box_part_paint(cx: &mut UiCx<'_>, base: WindowId) -> u32 {
	list_box_paint(cx, base)
}

/// A key down in a list (its form's slot 0x90): the arrows and the
/// keypad's 2, 4, 6 and 8 are its parent's (the parent's key down, with 0
/// and the key), which the list keeps (`TaggedListBox::parent`); others are
/// not taken (0).
pub fn tagged_list_box_key_down(cx: &mut UiCx<'_>, base: WindowId, key: u32) -> u32 {
	let parent = cx.ui.windows.part::<TaggedListBox>(base).parent;
	let arrow = (0x25..=0x28).contains(&key);
	let keypad = key == 0x62 || key == 0x64 || key == 0x66 || key == 0x68;
	let Some(parent) = parent else {
		return 0;
	};
	if !(arrow || keypad) {
		return 0;
	}
	dispatch::key_down(cx, parent, 0, key as i32)
}

/// The improvements list's slots of its own: its 0x74 the vector's no-op
/// (0x004c1e80, which pops two), its 0x80 the improvement's popup
/// (`improvements_list_click`), its 0x84 the list box's notice of a press.
pub fn improvements_list_slot_74(_: &mut UiCx<'_>, _: WindowId, x: u32, y: u32) -> u32 {
	method_noop_2(Word::Integer(x), Word::Integer(y));
	0
}

pub fn improvements_list_slot_80(cx: &mut UiCx<'_>, base: WindowId, x: u32, y: u32) -> u32 {
	improvements_list_click(cx, base, x, y);
	0
}

pub fn improvements_list_slot_84(cx: &mut UiCx<'_>, base: WindowId, x: u32, y: u32) -> u32 {
	list_box_notice_78(cx, base, x, y)
}
