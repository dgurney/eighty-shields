//! The city governor's dialog.
//!
//! The text's colours are RGB555's: the originals ask jgl's IsRGB565 (slot
//! 0xb4) for each, even black, which answers 0 (jgl's SurfaceFormat).

use civ3_base::text::cstr;
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::files::TextReader;
use civ3_engine::flc::Sprite;
use civ3_engine::pcx::{Surface, SurfaceClass};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::city::{City, CityRef};
use civ3_game::labels;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::scenario::Scenario;
use civ3_game::state::find_city;

use crate::check_box::{CheckBox, CheckBoxState};
use crate::city::city_form_methods::{draw_sprite, labels_text, screen_player};
use crate::controls::list_part::list_part_set_bounds;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_open;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::frame_draw::SurfaceSpriteFrame;
use crate::engine::window::window_helpers::surface_bounds;
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::governor::{Governor, GovernorPicker};
use crate::list_box::ListBoxBase;
use crate::picker::{Picker, PickerClass, PickerRef};
use crate::state::UiCx;

civ3_base::string!(str_governor_background = b"art\\City Screen\\governorBack.pcx");
civ3_base::string!(str_governor_win = b"GOVERNOR_WIN");

/// The frame of the popups (Art\popupborders.pcx's pieces) drawn around a
/// surface's jgl surface, whose slot 0xd4 gives its rectangle; none without
/// one.
fn draw_popup_frame(cx: &mut UiCx<'_>, surface: SurfaceAt) {
	let bounds = surface_bounds(cx, surface);
	let frame = cx.ui.popup_frame;
	Surface::draw_sprite_frame(cx, surface, bounds.as_ref(), Some(frame));
}

fn set_style(cx: &mut UiCx<'_>, window: WindowId, colour: u32) {
	cx.ui
		.windows
		.part_mut::<Form>(window)
		.surface
		.set_style0(colour, !0, 2, 2);
}

fn black(cx: &mut UiCx<'_>, window: WindowId) {
	set_style(cx, window, 0x80000000);
}

/// The tab shown's colour, and the one under the pointer's.
fn tab_shown_colour(cx: &mut UiCx<'_>, window: WindowId) {
	set_style(cx, window, 0x800001d7);
}

fn tab_hovered_colour(cx: &mut UiCx<'_>, window: WindowId) {
	set_style(cx, window, 0x80005960);
}

fn font(cx: &UiCx<'_>, size: i32) -> Option<DrawingFontRef> {
	font_get(cx, size, 0)
}

fn set_font(cx: &mut UiCx<'_>, window: WindowId, with: Option<DrawingFontRef>) {
	let es = &*cx.es;
	cx.ui
		.windows
		.part_mut::<Form>(window)
		.surface
		.set_font(es, with, None, None, None);
}

fn text_width(cx: &mut UiCx<'_>, window: WindowId, text: &[u8]) -> i32 {
	Surface::text_width(cx, SurfaceAt::Form(window), Some(text)) as i32
}

/// temp_str emptied and given a text (the original's inline strcat).
fn temp_text(cx: &mut UiCx<'_>, text: &[u8]) -> Vec<u8> {
	cx.es.temp_str.assign(text);
	cx.es.temp_str.view().to_vec()
}

/// Whether (x, y) is in the rectangle, its right and bottom edges too.
fn inside(r: &UiRect, x: i32, y: i32) -> bool {
	x >= r.left && x <= r.right && y <= r.bottom && y >= r.top
}

/// The rows of a picker's drop list, which it holds its choices in without
/// a parent: none before the first set-up adds them.
fn drop_list_rows(cx: &UiCx<'_>, picker: PickerRef) -> i32 {
	let drop = cx.ui.windows.pickers[picker].picker.drop_list.id;
	cx.ui.windows.part::<ListBoxBase>(drop).rows.list.count
}

fn governor<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a Governor {
	cx.ui.windows.part::<Governor>(id)
}

fn governor_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut Governor {
	cx.ui.windows.part_mut::<Governor>(id)
}

/// The fields of every picker, the General tab's and the Production tab's
/// by row, closed (Picker::close_field) or refreshed (Picker::refresh_field):
/// in the order the original goes through them, row by row for each of the
/// two columns.
fn each_field(cx: &mut UiCx<'_>, id: WindowId, f: fn(&mut UiCx<'_>, PickerRef) -> u32) {
	let mut production = 0;
	for column in 0..2 {
		for row in 0..Governor::production_rows {
			if row < Governor::general_rows {
				let p = governor(cx, id).general_pickers[(7 * column + row) as usize].picker;
				f(cx, p);
			}
			let p = governor(cx, id).production_pickers[production].picker;
			production += 1;
			f(cx, p);
		}
	}
}

/// The settings sent or applied (OK and RETURN), and the dialog closed.
fn finish(cx: &mut UiCx<'_>, id: WindowId, apply: bool) {
	each_field(cx, id, Picker::refresh_field);
	let player = screen_player(cx);
	let (city, general, production) = {
		let g = governor(cx, id);
		(g.city, g.general, g.production)
	};
	if is_multiplayer(cx.gs) {
		// A network game's settings go to the host, which applies them.
		if apply {
			crate::net::senders::send_governor(cx, city, player, &general, &production);
		}
	} else if apply {
		Governor::apply(cx, id, city, player, &general, &production);
	}
	dispatch::end_modal(cx, id);
	dispatch::close(cx, id);
	Form::reset_form(cx, id);
	let main = cx.ui.main_screen.id;
	cx.ui
		.windows
		.part_mut::<crate::main_screen::MainScreen>(main)
		.animator
		.map_redraw = 1;
}

/// The landmass of a city's tile.
fn landmass_of(cx: &UiCx<'_>, city: CityRef) -> i16 {
	let map = &cx.gs.scenario.map;
	let half = map.width >> 1;
	let c = &cx.gs.cities[city];
	let index = ((half as u32)
		.wrapping_mul(u32::from(c.y as u16))
		.wrapping_add(u32::from(c.x as u16) >> 1))
		& 0xffff;
	let tile = map.tile(cx.gs, index as i32);
	cx.gs.tiles[tile].get_landmass()
}

/// One of the person's cities' settings changed by `change`: every city of
/// `player` for all_cities, those on `landmass` for continental_cities.
fn each_city(
	cx: &mut UiCx<'_>,
	player: i32,
	scope: i32,
	landmass: i16,
	mut change: impl FnMut(&mut City),
) {
	let mut id = 0;
	while id <= cx.gs.city_list.last {
		let other = find_city(cx.gs, id);
		id += 1;
		let Some(other) = other else {
			continue;
		};
		if i32::from(cx.gs.cities[other].owner) != player {
			continue;
		}
		if scope == Governor::continental_cities && landmass_of(cx, other) != landmass {
			continue;
		}
		change(&mut cx.gs.cities[other]);
	}
}

/// A picker's id, of its governor's class.
fn picker_id(cx: &UiCx<'_>, picker: PickerRef) -> i32 {
	match &cx.ui.windows.pickers[picker].class {
		PickerClass::GovernorPicker(p) => p.id,
		_ => unreachable!("a governor's picker"),
	}
}

fn set_picker_id(cx: &mut UiCx<'_>, picker: PickerRef, id: i32) {
	match &mut cx.ui.windows.pickers[picker].class {
		PickerClass::GovernorPicker(p) => p.id = id,
		_ => unreachable!("a governor's picker"),
	}
}

impl GovernorPicker {
	/// Its constructor (0x0053e0a0): the picker's, then its vtable, and its
	/// id 0.
	pub fn construct(cx: &mut UiCx<'_>, picker: PickerRef) {
		Picker::construct(cx, picker);
		cx.ui.windows.pickers[picker].picker.vtable = civ3_base::vtable!(governor_picker_vtable);
		set_picker_id(cx, picker, 0);
	}

	/// Its destructor: its vtable, then the picker's.
	pub fn destruct(cx: &mut UiCx<'_>, picker: PickerRef) {
		cx.ui.windows.pickers[picker].picker.vtable = civ3_base::vtable!(governor_picker_vtable);
		Picker::destruct(cx, picker);
	}

	/// A picker opened (its slot 0): the one open before closed, its drop
	/// list's frame drawn; Picker::open_list's result.
	pub fn open_choices(cx: &mut UiCx<'_>, picker: PickerRef) -> u32 {
		let id = cx.ui.governor.id;
		if governor(cx, id).open_picker != -1 {
			Governor::close_picker(cx, id);
		}
		governor_mut(cx, id).open_picker = picker_id(cx, picker);
		let drop = cx.ui.windows.pickers[picker].picker.drop_list.id;
		draw_popup_frame(cx, SurfaceAt::Form(drop));
		Picker::open_list(cx, picker)
	}

	/// A picker's choice made (its slot 8): the setting it shows, the
	/// dialog refreshed and no picker open.
	pub fn choice_changed(cx: &mut UiCx<'_>, picker: PickerRef) {
		let id = cx.ui.governor.id;
		let picker_id = picker_id(cx, picker);
		let chosen = cx.ui.windows.pickers[picker].picker.chosen;
		// The ids follow the arrays: the General tab's 14, then the
		// Production tab's (whose index the original computes apart for
		// each column, to the same place).
		let g = governor_mut(cx, id);
		if picker_id < 2 * Governor::general_rows {
			g.general[picker_id as usize] = chosen;
		} else {
			g.production[(picker_id - 2 * Governor::general_rows) as usize] = chosen;
		}
		dispatch::refresh(cx, id);
		governor_mut(cx, id).open_picker = -1;
	}
}

/// Its vtables: its own and its surface's.
fn write_vtables(cx: &mut UiCx<'_>, id: WindowId) {
	cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(governor_vtable);
	cx.ui.windows.part_mut::<Form>(id).surface.surface_vtable = SurfaceClass {
		vtable: civ3_base::vtable!(governor_surface_vtable),
		owner_window: Some(id),
	};
}

/// Its pickers, the General tab's then the Production tab's, as they lie.
fn pickers(cx: &UiCx<'_>, id: WindowId) -> Vec<PickerRef> {
	let g = governor(cx, id);
	g.general_pickers
		.iter()
		.chain(&g.production_pickers)
		.map(|p| p.picker)
		.collect()
}

impl Governor {
	/// Its constructor (0x0053ab00): its form's, its check box's, its
	/// sprite's and its pickers'.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		write_vtables(cx, id);
		let defaults = governor(cx, id).defaults_box.id;
		CheckBox::construct(cx, defaults);
		governor_mut(cx, id).sprite_c08 = Sprite::new();
		for picker in pickers(cx, id) {
			GovernorPicker::construct(cx, picker);
		}
	}

	/// Its destructor (0x0053b6b0): its vtables, its pickers' destructors,
	/// the last first, its sprite's, its check box's, then its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		write_vtables(cx, id);
		for picker in pickers(cx, id).into_iter().rev() {
			GovernorPicker::destruct(cx, picker);
		}
		let es = &mut *cx.es;
		cx.ui
			.windows
			.part_mut::<Governor>(id)
			.sprite_c08
			.destruct(es);
		let defaults = governor(cx, id).defaults_box.id;
		CheckBox::destruct(cx, defaults);
		Form::destruct(cx, id);
	}

	/// The picker open closed (0x0053dff0), and none open; the callers call
	/// it only where one is (open_picker is not -1), the ids of the pickers
	/// being 0 to 43.
	pub fn close_picker(cx: &mut UiCx<'_>, id: WindowId) {
		// The ids follow the arrays, as GovernorPicker::choice_changed's do
		// (the original finds the column and row of each tab's and puts
		// them back together).
		let open = governor(cx, id).open_picker;
		let picker = if open < 2 * Governor::general_rows {
			governor(cx, id).general_pickers[open as usize].picker
		} else {
			governor(cx, id).production_pickers[(open - 2 * Governor::general_rows) as usize].picker
		};
		Picker::close(cx, picker);
		governor_mut(cx, id).open_picker = -1;
	}

	/// Its opening (0x0053b5c0): the dialog set up for its city, opened and
	/// run, the popups closed first.
	pub fn open_dialog(cx: &mut UiCx<'_>, id: WindowId) {
		Governor::setup(cx, id);
		window_open(cx, id, 0);
		crate::popup::popup_reset::close_popups(cx, false);
		dispatch::run(cx, id, 0, None, None);
	}

	/// Its set-up (0x0053abe0): the background read and let go, its window,
	/// its texts from labels.txt, its buttons' places, the city's settings,
	/// its pickers made, each showing its setting, and the check box.
	pub fn setup(cx: &mut UiCx<'_>, id: WindowId) {
		// The text reader and the surface the background is read into,
		// where the original's frame has them. The surface is made first and
		// ends last.
		let mut surface = Surface::new(cx);
		let mut reader = TextReader::new();
		governor_mut(cx, id).open_picker = -1;
		// The background, read and let go at once: nothing draws it.
		let background =
			Scenario::resolve(&mut cx.rules(), str_governor_background.get(), true).to_vec();
		surface.read_pcx(cx, &background, None, 0, 0x100, 2);
		surface.release_surface(cx.es);
		Form::create(cx, id, 0xac, 0x53, 0x2a5, 0x26c, None, 0, None, None, None);
		let g = governor_mut(cx, id);
		g.tab = 0;
		g.hover_tab = Governor::no_tab;
		g.hover_tab_shown = Governor::no_tab;
		for line in &mut g.texts {
			line.data_mut()[0] = 0;
		}
		reader.init(0x104);
		let labels_file = cx.es.labels_file.get();
		let labels = Scenario::resolve(&mut cx.rules(), labels_file, true).to_vec();
		if !reader.open(cx.es, Some(&labels), Some(str_governor_win.get())) {
			for line in 0..Governor::text_count as usize {
				let text = cstr::view(reader.read_line().unwrap_or_default()).to_vec();
				governor_mut(cx, id).texts[line].assign_capped(&text, 0x104);
			}
		}
		let g = governor_mut(cx, id);
		g.ok_rect = UiRect {
			left: 0x26d,
			top: 0x24e,
			right: 0x281,
			bottom: 0x262,
		};
		g.close_rect = UiRect {
			left: 0x28b,
			top: 0x24e,
			right: 0x29b,
			bottom: 0x262,
		};
		Governor::read_city(cx, id);

		// A picker's choices (where it has none yet), each copied to
		// temp_str as it is added, with their index as the id.
		let add_choices = |cx: &mut UiCx<'_>, p: PickerRef, lines: &[u32]| {
			if drop_list_rows(cx, p) != 0 {
				return;
			}
			for (choice, &line) in lines.iter().enumerate() {
				let text = governor(cx, id).texts[line as usize].view().to_vec();
				let text = temp_text(cx, &text);
				Picker::add(cx, p, Some(&text), choice as i32);
			}
		};
		// Its fonts and colours: its field's and its drop list's.
		let style = |cx: &mut UiCx<'_>, p: PickerRef| {
			let (field, drop) = {
				let base = &cx.ui.windows.pickers[p].picker;
				(base.field.id, base.drop_list.id)
			};
			let field_font = font(cx, 0xe);
			set_font(cx, field, field_font);
			let drop_font = font(cx, 0xc);
			set_font(cx, drop, drop_font);
			black(cx, field);
			black(cx, drop);
		};
		for column in 0..2 {
			let x = if column != 0 { 0x1bd } else { 0xb9 };
			for row in 0..Governor::production_rows {
				let y = 0x5b + 0x1e * row;
				if row < Governor::general_rows {
					let at = 7 * column + row;
					let g = governor(cx, id).general_pickers[at as usize].picker;
					if column == 0 {
						add_choices(cx, g, &[Governor::no_text, Governor::yes_text]);
					} else {
						add_choices(
							cx,
							g,
							&[
								Governor::this_city_text,
								Governor::all_cities_text,
								Governor::continental_text,
							],
						);
					}
					Picker::create(cx, g, x, y, 200, 0x6e, Some(id), 0);
					set_picker_id(cx, g, at);
					Picker::reset(cx, g);
					let setting = governor(cx, id).general[at as usize];
					Picker::select(cx, g, setting);
					style(cx, g);
				}
				let at = Governor::production_rows * column + row;
				let p = governor(cx, id).production_pickers[at as usize].picker;
				if column == 0 {
					add_choices(
						cx,
						p,
						&[
							Governor::never_text,
							Governor::sometimes_text,
							Governor::often_text,
						],
					);
				} else {
					add_choices(
						cx,
						p,
						&[
							Governor::this_city_text,
							Governor::all_cities_text,
							Governor::continental_text,
						],
					);
				}
				Picker::create(cx, p, x, y, 200, 0x6e, Some(id), 0);
				set_picker_id(cx, p, 2 * Governor::general_rows + at);
				let setting = governor(cx, id).production[at as usize];
				Picker::select(cx, p, setting);
				style(cx, p);
			}
		}

		// The check box of the new game's defaults.
		let check = governor(cx, id).defaults_box.id;
		CheckBoxState::reset_control(cx, check);
		list_part_set_bounds(cx, check, 0x1e, 0x23a, 0x10, 0x10, 0);
		CheckBoxState::set_text(
			cx,
			check,
			Some(civ3_base::literals::source::str_none.get()),
			0,
			0,
		);
		dispatch::attach_to(cx, check, Some(id), 0x1e, 0x23a, 0x1000120);
		dispatch::open(cx, check, 0);
		dispatch::refresh(cx, check);
		reader.destruct();
		surface.destruct(cx);
	}

	/// The city's settings read into the pickers' (0x0053c1a0): its
	/// governor's bits, and for each kind of build Never, Often or
	/// Sometimes; the cities columns this city.
	pub fn read_city(cx: &mut UiCx<'_>, id: WindowId) {
		let city_id = governor(cx, id).city;
		let city = find_city(cx.gs, city_id).expect("the governor's city");
		let (bits, never, often) = {
			let c = &cx.gs.cities[city];
			(c.governor, c.build_never, c.build_often)
		};
		let g = governor_mut(cx, id);
		for k in 0..Governor::general_rows as u32 {
			g.general[k as usize] = (bits >> k & 1) as i32;
			g.general[(Governor::general_rows as u32 + k) as usize] = Governor::this_city;
		}
		for k in 0..Governor::production_rows as u32 {
			let bit = 1u32 << k;
			g.production[k as usize] = if never & bit == bit {
				Governor::never
			} else if often & bit == bit {
				Governor::often
			} else {
				Governor::sometimes
			};
			g.production[(Governor::production_rows as u32 + k) as usize] = Governor::this_city;
		}
		g.ok_sprite = 0;
		g.close_sprite = 0;
		g.hover_button = Governor::no_button;
	}

	/// The settings applied (0x0053c820) to the city `city_id` of `player`
	/// and to the cities their columns name, then to the new game's defaults
	/// where the check box is checked and the player is the person on the
	/// screen. `general` and `production` are the arrays the dialog's
	/// pickers show (the governor's; a network message's copy for a city of
	/// another person).
	pub fn apply(
		cx: &mut UiCx<'_>,
		id: WindowId,
		city_id: i32,
		player: i32,
		general: &[i32],
		production: &[i32],
	) {
		let Some(city) = find_city(cx.gs, city_id) else {
			return;
		};
		if i32::from(cx.gs.cities[city].owner) != player {
			return;
		}
		let landmass = landmass_of(cx, city);
		let setting = |k: i32| general[k as usize];
		let build = |k: i32| production[k as usize];

		// The governor's bits: the city's own first, then those of the
		// cities the row names (this city among them).
		for k in 0..Governor::general_rows {
			let bit = 1u32 << k;
			let on = setting(k) == 1;
			let change = |of: &mut City| {
				if on {
					of.governor |= bit;
				} else {
					of.governor &= !bit;
				}
			};
			change(&mut cx.gs.cities[city]);
			let scope = setting(Governor::general_rows + k);
			if scope == Governor::all_cities || scope == Governor::continental_cities {
				each_city(cx, player, scope, landmass, change);
			}
		}
		// The builds it never makes, then those it makes often: those of the
		// cities the row names, or the city's alone.
		let builds_of = |cx: &mut UiCx<'_>, field: fn(&mut City) -> &mut u32, wanted: i32| {
			for k in 0..Governor::production_rows {
				let bit = 1u32 << k;
				let on = build(k) == wanted;
				let change = |of: &mut City| {
					if on {
						*field(of) |= bit;
					} else {
						*field(of) &= !bit;
					}
				};
				let scope = build(Governor::production_rows + k);
				if scope == Governor::all_cities || scope == Governor::continental_cities {
					each_city(cx, player, scope, landmass, change);
				} else {
					change(&mut cx.gs.cities[city]);
				}
			}
		};
		builds_of(cx, |of| &mut of.build_never, Governor::never);
		builds_of(cx, |of| &mut of.build_often, Governor::often);

		// Each of the player's cities arranged anew.
		let mut other_id = 0;
		while other_id <= cx.gs.city_list.last {
			if let Some(other) = find_city(cx.gs, other_id)
				&& i32::from(cx.gs.cities[other].owner) == player
			{
				City::assign_citizens(cx.gs, other, 0);
			}
			other_id += 1;
		}
		let check = governor(cx, id).defaults_box.id;
		if cx.ui.windows.part::<ListBoxBase>(check).selected == 1 && player == screen_player(cx) {
			let (bits, never, often) = {
				let c = &cx.gs.cities[city];
				(c.governor, c.build_never, c.build_often)
			};
			let defaults = &mut cx.gs.new_game;
			defaults.governor = bits;
			defaults.governor_never = never;
			defaults.governor_often = often;
			civ3_game::prefs::write_setup(&mut cx.rules());
		}
	}

	/// The dialog drawn (slot 0x58): the frame, the title and tabs, the
	/// rows' names and the buttons, and its pickers shown.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		draw_popup_frame(cx, SurfaceAt::Form(id));
		Governor::draw_tabs(cx, id);
		black(cx, id);
		Governor::draw_labels(cx, id);
		let (ok, close) = {
			let g = governor(cx, id);
			(g.ok_sprite, g.close_sprite)
		};
		let ok_sprite = cx.ui.ok_button_sprites[ok as u32 as usize];
		draw_sprite(cx, ok_sprite, Some(SurfaceAt::Form(id)), 0x26d, 0x24e);
		let close_sprite = cx.ui.close_button_sprites[close as u32 as usize];
		draw_sprite(cx, close_sprite, Some(SurfaceAt::Form(id)), 0x28b, 0x24e);
		Governor::show_pickers(cx, id);
	}

	/// The title and the tabs' names drawn (0x0053b780), and the tabs'
	/// places kept for the pointer.
	pub fn draw_tabs(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		black(cx, id);
		let title_font = font(cx, 0x18);
		let title = governor(cx, id).texts[Governor::title as usize]
			.view()
			.to_vec();
		let title = temp_text(cx, &title);
		Surface::draw_text_area_with_font(
			cx,
			surface,
			title_font,
			&title,
			0,
			5,
			0x2a5,
			0x10,
			title.len() as i32,
		);
		// Two of the tabs' font, which the tab shown and the other each take
		// one of.
		let (font_a, font_b) = (font(cx, 0x10), font(cx, 0x10));
		set_font(cx, id, font_b);
		let general_shown = governor(cx, id).tab == 0;
		let general = governor(cx, id).texts[Governor::general_title as usize]
			.view()
			.to_vec();
		let general = temp_text(cx, &general);
		set_font(cx, id, font_a);
		if general_shown {
			tab_shown_colour(cx, id);
		} else if governor(cx, id).hover_tab == Governor::general_tab {
			tab_hovered_colour(cx, id);
		} else {
			black(cx, id);
		}
		let width = text_width(cx, id, &general);
		Surface::draw_wrapped_at(cx, surface, Some(&general), 5, 0x2c, width);
		let general_right = text_width(cx, id, &general) + 5;
		governor_mut(cx, id).general_tab_rect = UiRect {
			left: 5,
			top: 0x2c,
			right: general_right,
			bottom: 0x3a,
		};
		let x = text_width(cx, id, &general) + 0x19;
		let production = governor(cx, id).texts[Governor::production_title as usize]
			.view()
			.to_vec();
		let production = temp_text(cx, &production);
		set_font(cx, id, if general_shown { font_a } else { font_b });
		if !general_shown {
			tab_shown_colour(cx, id);
		} else if governor(cx, id).hover_tab == Governor::production_tab {
			tab_hovered_colour(cx, id);
		} else {
			black(cx, id);
		}
		let width = text_width(cx, id, &production);
		Surface::draw_wrapped_at(cx, surface, Some(&production), x, 0x2c, width);
		let width = text_width(cx, id, &production);
		governor_mut(cx, id).production_tab_rect = UiRect {
			left: x,
			top: 0x2c,
			right: x + width,
			bottom: 0x3a,
		};
	}

	/// The rows' names of the tab shown drawn (0x0053bf30), the check box
	/// refreshed and its text drawn.
	pub fn draw_labels(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let rows_font = font(cx, 0xe);
		set_font(cx, id, rows_font);
		let general = governor(cx, id).tab == 0;
		let first = if general {
			Governor::first_setting
		} else {
			Governor::first_kind
		};
		let rows = if general {
			Governor::general_rows
		} else {
			Governor::production_rows
		};
		for row in 0..rows as u32 {
			let y = 0x5e + 0x1e * row;
			let name = governor(cx, id).texts[(first + row) as usize]
				.view()
				.to_vec();
			let name = temp_text(cx, &name);
			Surface::draw_wrapped_at(cx, surface, Some(&name), 5, y as i32, 0xb4);
			let r#in = governor(cx, id).texts[Governor::in_text as usize]
				.view()
				.to_vec();
			let r#in = temp_text(cx, &r#in);
			Surface::draw_text(cx, surface, &r#in, 0x195, y, r#in.len() as i32);
		}
		let check = governor(cx, id).defaults_box.id;
		dispatch::refresh(cx, check);
		let label = labels_text(cx, labels::default_setting_for_new_cities).unwrap_or_default();
		let text = temp_text(cx, cstr::view(&label));
		Surface::draw_text(cx, surface, &text, 0x30, 0x23d, text.len() as i32);
	}

	/// The pickers of the tab shown (0x0053de60): every one's field closed,
	/// then those of the tab reset to their settings.
	pub fn show_pickers(cx: &mut UiCx<'_>, id: WindowId) {
		each_field(cx, id, Picker::close_field);
		for column in 0..2 {
			for row in 0..Governor::production_rows {
				let general = governor(cx, id).tab == 0;
				if general && row < Governor::general_rows {
					let at = (7 * column + row) as usize;
					let g = governor(cx, id).general_pickers[at].picker;
					Picker::reset(cx, g);
					let setting = governor(cx, id).general[at];
					Picker::select(cx, g, setting);
				}
				if governor(cx, id).tab != 0 {
					let at = (Governor::production_rows * column + row) as usize;
					let p = governor(cx, id).production_pickers[at].picker;
					Picker::reset(cx, p);
					let setting = governor(cx, id).production[at];
					Picker::select(cx, p, setting);
				}
			}
		}
	}

	/// The pointer moved (slot 0x6c): the tab and the button under it.
	pub fn on_move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let hover_tab = |cx: &mut UiCx<'_>, tab: i32| {
			governor_mut(cx, id).hover_tab = tab;
			if governor(cx, id).hover_tab_shown == tab {
				return;
			}
			dispatch::refresh(cx, id);
			let g = governor_mut(cx, id);
			g.hover_tab_shown = g.hover_tab;
		};
		let (general, production, ok_rect, close_rect) = {
			let g = governor(cx, id);
			(
				g.general_tab_rect,
				g.production_tab_rect,
				g.ok_rect,
				g.close_rect,
			)
		};
		if inside(&general, x, y) {
			hover_tab(cx, Governor::general_tab);
		} else if inside(&production, x, y) {
			hover_tab(cx, Governor::production_tab);
		} else {
			hover_tab(cx, Governor::no_tab);
		}
		let ok = inside(&ok_rect, x, y);
		let mut button = Governor::no_button;
		if ok || inside(&close_rect, x, y) {
			button = if ok {
				Governor::ok_button
			} else {
				Governor::close_button
			};
		}
		let g = governor_mut(cx, id);
		g.ok_sprite = i32::from(button == Governor::ok_button);
		g.close_sprite = i32::from(button == Governor::close_button);
		if g.hover_button == button {
			return;
		}
		g.hover_button = button;
		dispatch::refresh(cx, id);
	}

	/// The left button (slot 0x74): the open picker closed, a tab chosen,
	/// or OK or close pressed.
	pub fn on_left(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		if governor(cx, id).open_picker != -1 {
			Governor::close_picker(cx, id);
		}
		if inside(&governor(cx, id).general_tab_rect, x, y) {
			governor_mut(cx, id).tab = 0;
			dispatch::refresh(cx, id);
		}
		if inside(&governor(cx, id).production_tab_rect, x, y) {
			governor_mut(cx, id).tab = 1;
			dispatch::refresh(cx, id);
		}
		if inside(&governor(cx, id).ok_rect, x, y) {
			finish(cx, id, true);
		}
		if inside(&governor(cx, id).close_rect, x, y) {
			each_field(cx, id, Picker::refresh_field);
			dispatch::end_modal(cx, id);
			dispatch::close(cx, id);
			Form::reset_form(cx, id);
			let main = cx.ui.main_screen.id;
			cx.ui
				.windows
				.part_mut::<crate::main_screen::MainScreen>(main)
				.animator
				.map_redraw = 1;
		}
	}

	/// A key (slot 0x8c): RETURN applies the settings and closes, ESC
	/// closes.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, character: i32, key: i32) -> i32 {
		if key == 0x1b || key == 0xd {
			finish(cx, id, key == 0xd);
		}
		1
	}

	/// The deleting destructor (the vtable's slot 0).
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		Governor::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// The same from its surface's vtable (0x0066ce78, slot 0xc).
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		Governor::delete_instance(cx, id, flags);
	}
}

/// The static constructor of the global `governor` (in the C runtime's
/// table of initialisers), and its destructor registered.
pub fn governor_static_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.governor.id;
	Governor::construct(cx, id);
	at_exit(cx, ExitDestroyer::governor_static_destroy)
}

/// That destructor, which exit calls.
pub fn governor_static_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.governor.id;
	Governor::destruct(cx, id);
}
