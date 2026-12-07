//! The advisors' form's tabs, keys and mouse, its paint, its opening and
//! closing, its constructor and destructor; and the map view's constructor
//! and destructor.

use civ3_base::FixedString;
use civ3_base::literals::source::STR_MOUSEOVERLEFT;
use civ3_engine::feedback::{feedback_on, feedback_play};
use civ3_engine::flc::Sprite;
use civ3_engine::pcx::{Surface, SurfaceClass};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::audio_policy::play_sound_effect;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::state::player;

use crate::advisor_tree::TechTree;
use crate::advisors_form::AdvisorsForm;
use crate::art_loader::draw_sprite;
use crate::controls::Button;
use crate::controls::context_menu_items::window_dismiss;
use crate::controls::ui_styles::font_get;
use crate::controls::window::{window_close, window_open, window_refresh};
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::map_view::{MapView, MapViewHolder, MapViewTile, PointRefs};
use crate::popup::popup_reset::close_popups;
use crate::state::UiCx;

const TAB_COUNT: i32 = 6;
const TAB_FIRST_Y: i32 = 0xf2;
const TAB_HEIGHT: i32 = 0x3e;
const TAB_X: i32 = 4;
const TAB_WIDTH: i32 = 0x40;
const NO_TAB: i32 = -1;

fn form<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a AdvisorsForm {
	cx.ui.windows.part::<AdvisorsForm>(id)
}

fn form_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut AdvisorsForm {
	cx.ui.windows.part_mut::<AdvisorsForm>(id)
}

/// The screen shown, where its place has one.
fn screen(cx: &UiCx<'_>, id: WindowId) -> Option<WindowId> {
	let f = form(cx, id);
	f.screens[f.current as usize]
}

/// The screen shown, which the callers have found there: the places are
/// the constructor's, and nothing it calls changes `current`.
fn shown_screen(cx: &UiCx<'_>, id: WindowId) -> WindowId {
	screen(cx, id).expect("the screen shown stays in its place")
}

/// Whether a window (the form, a screen or a menu) is shown.
fn shown(cx: &UiCx<'_>, window: WindowId) -> bool {
	Window::is_shown(cx, window) != 0
}

fn tab_y(tab: i32) -> i32 {
	TAB_FIRST_Y + tab * TAB_HEIGHT
}

fn tab_at(x: i32, y: i32) -> i32 {
	for k in 0..TAB_COUNT {
		if x >= TAB_X && x <= TAB_X + TAB_WIDTH && y >= tab_y(k) && y <= tab_y(k) + TAB_HEIGHT {
			return k;
		}
	}
	NO_TAB
}

// The two below are AdvisorsForm::can_close_shown and
// AdvisorsForm::refresh_shown as the compiler inlined them in most callers.

/// Whether the screen shown agrees to close; it is closed if so, and the
/// map told to redraw.
fn leave_screen(cx: &mut UiCx<'_>, id: WindowId) -> bool {
	if let Some(s) = screen(cx, id) {
		if dispatch::may_close(cx, s) == 0 {
			return false;
		}
		let s = shown_screen(cx, id);
		dispatch::close(cx, s);
		cx.ui.animator_mut().map_redraw = 1;
	}
	true
}

fn refresh_screen(cx: &mut UiCx<'_>, id: WindowId) {
	if screen(cx, id).is_none() {
		return;
	}
	window_refresh(cx, id);
	let s = shown_screen(cx, id);
	if dispatch::show_self(cx, s) != 0 {
		let s = shown_screen(cx, id);
		dispatch::open(cx, s, 0);
	}
	if form(cx, id).current != 5 {
		return;
	}
	window_refresh(cx, id);
	let s = shown_screen(cx, id);
	dispatch::refresh(cx, s);
}

/// The screen chosen, where it is another and the one shown may close.
fn choose(cx: &mut UiCx<'_>, id: WindowId, which: i32) {
	if which >= 8 || which == form(cx, id).current || !leave_screen(cx, id) {
		return;
	}
	form_mut(cx, id).current = which;
	if !shown(cx, id) {
		return;
	}
	dispatch::refresh(cx, id);
	refresh_screen(cx, id);
}

/// A mouse event sent on to the screen, where `test`, its x or y, is on the
/// form: at a large screen's, the form's coordinates are the screen's.
fn pass_mouse(cx: &mut UiCx<'_>, id: WindowId, slot: u32, test: i32, x: i32, y: i32) {
	let Some(s) = screen(cx, id) else {
		return;
	};
	if test < 0 {
		return;
	}
	let (mut x, mut y) = (x, y);
	if cx.gs.scenario.screen_width <= 0x400 {
		Window::from_screen(cx, s, &mut x, &mut y);
	}
	let target = shown_screen(cx, id);
	match slot {
		AdvisorsForm::MOUSE_DOWN_SLOT => {
			dispatch::left_button_up(cx, target, x, y);
		}
		AdvisorsForm::MOUSE_UP_SLOT => dispatch::right_up(cx, target, x as u32, y as u32),
		AdvisorsForm::MOUSE_MOVE_SLOT => dispatch::mouse_move(cx, target, x as u32, y as u32),
		_ => {}
	}
}

/// A tab's sprite, of the three, drawn at its place on the form.
fn draw_tab(cx: &mut UiCx<'_>, id: WindowId, tab: i32, which: u32) {
	let sprite = form(cx, id).tab_sprites[tab as usize][which as usize].0;
	draw_sprite(
		cx,
		sprite,
		SurfaceAt::Form(id),
		TAB_X as u32,
		tab_y(tab) as u32,
		None,
	);
}

impl AdvisorsForm {
	// A screen's slots that the form passes the mouse to.
	pub const MOUSE_MOVE_SLOT: u32 = 0x6c;
	pub const MOUSE_DOWN_SLOT: u32 = 0x74;
	pub const MOUSE_UP_SLOT: u32 = 0x80;

	/// The screen shown refreshed, and shown if it asks to be; the science
	/// advisor's (5) refreshed once more through its own slot.
	pub fn refresh_shown(cx: &mut UiCx<'_>, id: WindowId) {
		refresh_screen(cx, id);
	}

	/// Whether the screen shown agrees to close; it is closed if so, and the
	/// map told to redraw (the global map_redraw).
	pub fn can_close_shown(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		leave_screen(cx, id)
	}

	/// A poll of the window (slot 0x118): the network's, then the screen's,
	/// but for screen 6, which has none.
	pub fn poll_shown(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		crate::net::poll::poll(cx);
		if let Some(s) = screen(cx, id)
			&& form(cx, id).current != 6
		{
			dispatch::is_running_modal(cx, s);
		}
		1
	}

	/// A key (slot 0x8c): the screen's first; Return and Escape close the
	/// form, F1 to F6 choose a tab, F7 to F11 close it and leave the key to
	/// be sent on to the main screen. Always 1.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, character: i32, key: i32) -> i32 {
		if let Some(s) = screen(cx, id)
			&& dispatch::key_down(cx, s, character as u32, key) != 0
		{
			return 1;
		}
		const F1: i32 = 0x70;
		const F6: i32 = 0x75;
		const F7: i32 = 0x76;
		const F11: i32 = 0x7a;
		if key == 0xd || key == 0x1b {
			play_sound_effect(&mut cx.rules(), 0x15);
			dispatch::close(cx, id);
			let gui = cx.ui.main_gui();
			window_refresh(cx, gui);
			return 1;
		}
		if (F7..=F11).contains(&key) {
			dispatch::close(cx, id);
			form_mut(cx, id).key_after = key;
			return 1;
		}
		if !(F1..=F6).contains(&key) {
			return 1;
		}
		let tab = key - F1;
		if tab == form(cx, id).current {
			return 1;
		}
		// F3, F4 and F5 call AdvisorsForm::can_close_shown; the others have it
		// inlined.
		let may = if (2..=4).contains(&tab) {
			AdvisorsForm::can_close_shown(cx, id)
		} else {
			leave_screen(cx, id)
		};
		if !may {
			return 1;
		}
		form_mut(cx, id).current = tab;
		if shown(cx, id) {
			dispatch::refresh(cx, id);
			AdvisorsForm::refresh_shown(cx, id);
		}
		1
	}

	/// The mouse's left release (slot 0x74): the tab under it chosen, and the
	/// release passed on to the screen, in its coordinates.
	pub fn left_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		tooltip_hide(cx);
		let tab = tab_at(x, y);
		if tab != NO_TAB {
			choose(cx, id, tab);
		}
		pass_mouse(cx, id, AdvisorsForm::MOUSE_DOWN_SLOT, y, x, y);
	}

	/// The mouse's move (slot 0x6c): the tab under it lit, and the move
	/// passed on.
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		AdvisorsForm::hover_tabs(cx, id, x, y);
		pass_mouse(cx, id, AdvisorsForm::MOUSE_MOVE_SLOT, x, x, y);
	}

	/// The mouse's right release (slot 0x80), passed on.
	pub fn right_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		pass_mouse(cx, id, AdvisorsForm::MOUSE_UP_SLOT, x, x, y);
	}

	/// The tab under the mouse lit with its tooltip, the last one put back.
	/// Whether there is one.
	pub fn hover_tabs(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> bool {
		let tab = tab_at(x, y);
		let last = form(cx, id).hovered;
		let current = form(cx, id).current;
		if tab == NO_TAB {
			if last != NO_TAB {
				draw_tab(cx, id, last, if last == current { 2 } else { 0 });
				tooltip_hide(cx);
			}
			form_mut(cx, id).hovered = NO_TAB;
			return false;
		}
		if tab == last {
			return true;
		}
		if last != NO_TAB && last != current {
			draw_tab(cx, id, last, 0);
		}
		if tab != current {
			draw_tab(cx, id, tab, 1);
		}
		// The name and the word after it, which reads the other way in the
		// install's language 4, from the form of the global's own.
		let global = cx.ui.advisors.id;
		let name = form(cx, global).tab_names[tab as usize];
		let word = form(cx, global).tab_names[6];
		let mut tip = Vec::new();
		if cx.es.language == 4 {
			tip.extend_from_slice(b" ");
			tip.extend_from_slice(word.view());
			tip.extend_from_slice(b":  ");
			tip.extend_from_slice(name.view());
		} else {
			tip.extend_from_slice(name.view());
			tip.extend_from_slice(b" ");
			tip.extend_from_slice(word.view());
		}
		// Cut to the buffer, which long labels.txt names run the original's
		// on past.
		let mut text = FixedString::<0x104>::new();
		text.assign_truncated(&tip);
		let font = font_get(cx, 0xc, 0);
		let surface = &mut cx.ui.windows.part_mut::<Form>(id).surface;
		surface.set_font(cx.es, font, None, None, None);
		let width = Surface::text_width(cx, SurfaceAt::Form(id), Some(text.view()));
		form_mut(cx, id).tip.assign(text.view());
		let mut rect = UiRect {
			left: 0x42,
			top: y,
			right: (width + 0x42) as i32,
			bottom: y + 0xe,
		};
		Window::invalidate(cx, id, &mut rect);
		let stored = form(cx, id).tip;
		Window::show_tip(cx, id, Some(stored.view()), Some(&rect));
		if feedback_on(cx.es) != 0 {
			feedback_play(STR_MOUSEOVERLEFT.get());
		}
		form_mut(cx, id).hovered = tab;
		true
	}

	/// The form's button (slot 0xd4): its first closes the form.
	pub fn button(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button != 0 {
			return;
		}
		// The original plays its close sound here (wave_play on 0x00a50b94),
		// a sound that nothing constructs or loads: its zeroed storage has no
		// inner sound and no deferred flag, so whatever channel 0's state,
		// the call does nothing and returns 0x14, which is dropped.
		dispatch::close(cx, id);
		let gui = cx.ui.main_gui();
		window_refresh(cx, gui);
	}

	/// Slot 0x64, for a screen that is shown.
	pub fn pass_on(cx: &mut UiCx<'_>, id: WindowId, a: u32, b: u32, d: u32) {
		if let Some(s) = screen(cx, id)
			&& shown(cx, s)
		{
			let s = shown_screen(cx, id);
			dispatch::input_wheel(cx, s, a as i32, b as i32, d as i32);
		}
	}

	/// Its close (slot 8), where the screen agrees.
	pub fn close_form(cx: &mut UiCx<'_>, id: WindowId) {
		if !shown(cx, id) || !leave_screen(cx, id) {
			return;
		}
		dispatch::end_modal(cx, id);
		window_close(cx, id);
	}

	/// The advisor `which` chosen, and the form opened, run till it closes
	/// where it is not shown; a key left for the main screen then posted to
	/// it.
	pub fn open_advisor(cx: &mut UiCx<'_>, id: WindowId, which: i32) {
		let menu = cx.ui.right_click_menu.id;
		if is_multiplayer(cx.gs) && shown(cx, menu) {
			window_dismiss(cx, menu);
		}
		choose(cx, id, which);
		if shown(cx, id) {
			return;
		}
		form_mut(cx, id).key_after = 0;
		window_open(cx, id, 0);
		refresh_screen(cx, id);
		close_popups(cx, false);
		dispatch::run(cx, id, 0, None, None);
		let key = form(cx, id).key_after;
		if key != 0 {
			civ3_window::post_key_down(key as u32);
			form_mut(cx, id).key_after = 0;
		}
	}

	/// `void paint()`, slot 0x58: the background of the screen, the
	/// advisor's picture, the tabs and the screen.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		// One of the six, as nothing sets it to the others
		// (AdvisorsForm::open_advisor's callers).
		let current = form(cx, id).current;
		// The science advisor's background by the page it shows
		// (science_advisor_page, the tech tree's era).
		let background = if current == 5 {
			let tree = cx.ui.tech_tree.id;
			cx.ui.windows.part::<TechTree>(tree).era + 5
		} else {
			current as u32
		};
		let sprite = form(cx, id).background_sprites[background as usize].0;
		draw_sprite(cx, sprite, SurfaceAt::Form(id), 0, 0, None);
		let era = player(cx.gs, cx.ui.screen_player() as u32).era;
		let mood = form(cx, id).mood;
		let picture = ((era + current * 4) * 4 + mood) as u32;
		let sprite = form(cx, id).advisor_pictures[picture as usize].0;
		draw_sprite(cx, sprite, SurfaceAt::Form(id), 0x352, 0, None);
		for tab in 0..TAB_COUNT {
			let which = if form(cx, id).current == tab { 2 } else { 0 };
			draw_tab(cx, id, tab, which);
		}
		if let Some(s) = screen(cx, id)
			&& shown(cx, s)
		{
			let s = shown_screen(cx, id);
			dispatch::refresh(cx, s);
		}
	}

	/// The form's vtables, as its constructor and destructor write them.
	fn set_class(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(ADVISORS_VTABLE);
		cx.ui.windows.part_mut::<Form>(id).surface.surface_vtable = SurfaceClass {
			vtable: civ3_base::vtable!(ADVISORS_PART_VTABLE),
			owner_window: Some(id),
		};
	}

	/// Its constructor (0x0049c8d0): the form, its backgrounds, tabs and
	/// close pictures, its dismiss button, its advisors' pictures and its
	/// map; then nothing loaded and its screens.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		AdvisorsForm::set_class(cx, id);
		let (before, dismiss, pictures) = {
			let f = form(cx, id);
			let before: Vec<_> = f
				.background_sprites
				.iter()
				.chain(f.tab_sprites.iter().flatten())
				.chain(&f.close_pictures)
				.map(|sprite| sprite.0)
				.collect();
			let pictures: Vec<_> = f.advisor_pictures.iter().map(|sprite| sprite.0).collect();
			(before, f.dismiss_button.id, pictures)
		};
		for sprite in before {
			cx.es.sprites[sprite] = Sprite::new();
		}
		Button::construct(cx, dismiss);
		for sprite in pictures {
			cx.es.sprites[sprite] = Sprite::new();
		}
		MapView::construct(cx, id);
		let screens = [
			Some(cx.ui.domestic_advisor.id),
			Some(cx.ui.trade_advisor.id),
			Some(cx.ui.military_advisor.id),
			Some(cx.ui.foreign_advisor.id),
			Some(cx.ui.culture_advisor.id),
			Some(cx.ui.tech_tree.id),
		];
		let f = form_mut(cx, id);
		for k in 0..10 {
			f.loaded_backgrounds[k].data_mut()[0] = 0;
		}
		for k in 0..6 {
			f.loaded_pictures[k].data_mut()[0] = 0;
		}
		f.loaded_tabs.data_mut()[0] = 0;
		f.loaded_close.data_mut()[0] = 0;
		f.loaded_labels.data_mut()[0] = 0;
		f.screens[0] = screens[0];
		f.screens[6] = None;
		f.screens[1] = screens[1];
		f.screens[2] = screens[2];
		f.screens[3] = screens[3];
		f.screens[4] = screens[4];
		f.screens[5] = screens[5];
		f.screens[7] = None;
		for k in 0..7 {
			f.tab_names[k].data_mut()[0] = 0;
		}
		for k in 0..4 {
			f.mood_names[k].data_mut()[0] = 0;
		}
		f.current = 0;
		f.area_top = 0;
		f.area_left = 0;
		f.area_bottom = 0;
		f.area_right = 0;
	}

	/// Its destructor: its members' (its map, its advisors' pictures, its
	/// dismiss button, its close pictures, tabs and backgrounds), then the
	/// form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		AdvisorsForm::set_class(cx, id);
		MapView::destruct(cx, id);
		let (before, dismiss, pictures) = {
			let f = form(cx, id);
			let before: Vec<_> = f
				.background_sprites
				.iter()
				.chain(f.tab_sprites.iter().flatten())
				.chain(&f.close_pictures)
				.map(|sprite| sprite.0)
				.collect();
			let pictures: Vec<_> = f.advisor_pictures.iter().map(|sprite| sprite.0).collect();
			(before, f.dismiss_button.id, pictures)
		};
		for &sprite in pictures.iter().rev() {
			destruct_sprite(cx, sprite);
		}
		Button::destruct(cx, dismiss);
		for &sprite in before.iter().rev() {
			destruct_sprite(cx, sprite);
		}
		Form::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: its destructor, and its
	/// storage freed for flag 1.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		AdvisorsForm::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same through its surface's vtable.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		AdvisorsForm::delete_instance(cx, id, flags);
	}
}

/// A sprite of the engine's arena destroyed in its place.
fn destruct_sprite(cx: &mut UiCx<'_>, sprite: civ3_engine::flc::SpriteRef) {
	let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
	lent.destruct(cx.es);
	cx.es.sprites[sprite] = lent;
}

impl MapViewTile {
	/// A map view's tile record's destructor: its vector's storage freed
	/// and its first, last and end cleared.
	pub fn destruct(&mut self) {
		self.points = PointRefs::default();
	}
}

impl MapView {
	/// Its constructor (0x00577f80), of the view its holder holds: its four
	/// surfaces made, no points and no tile records.
	pub fn construct(cx: &mut UiCx<'_>, holder: MapViewHolder) {
		let v = MapView::of(cx.ui, holder);
		let surfaces = [v.terrain.0, v.territory.0, v.shaded.0, v.drawn.0];
		for surface in surfaces {
			cx.engine(|calls, _| {
				let made = Surface::new(calls);
				civ3_engine::pcx::SurfaceOwner::es(calls).surfaces[surface] = made;
			});
		}
		let v = MapView::of_mut(cx.ui, holder);
		v.tiles = None;
		v.points = None;
	}

	/// Its destructor (the advisors' form's at 0x41e0, the main screen's and
	/// another's): its tile records' array, new[]'s, and its pixels' points
	/// freed, then its four surfaces, the last first.
	pub fn destruct(cx: &mut UiCx<'_>, holder: MapViewHolder) {
		let v = MapView::of_mut(cx.ui, holder);
		if let Some(mut records) = v.tiles.take() {
			for record in records.iter_mut().rev() {
				record.destruct();
			}
		}
		v.points = None;
		let surfaces = [v.terrain.0, v.territory.0, v.shaded.0, v.drawn.0];
		for &surface in surfaces.iter().rev() {
			cx.with_surface(SurfaceAt::Engine(surface), |calls, s| s.destruct(calls));
		}
	}
}
