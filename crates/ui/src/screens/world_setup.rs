//! The world setup screen's life and drawing (`crate::front_end`). Its art,
//! its run and its input are `screens::front_end`'s.

use civ3_base::text::cstr;
use civ3_engine::drawing::FontRef;
use civ3_engine::flc::Sprite;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::WindowId;
use civ3_game::biq::world_size::WorldSize;
use civ3_game::state::scenario;

use crate::advisor_text::{set_font, style};
use crate::art_loader::draw_sprite;
use crate::controls::FlatButton;
use crate::controls::button_input::set_class;
use crate::controls::ui_styles::font_get;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::front_end::WorldSetup;
use crate::state::UiCx;
use crate::text_field::EditBox;
use crate::windows::Held;

/// The colours of a choice's text, chosen and under the mouse, RGB555's; a
/// plain one's is black. The original asks `JGLSys::screen_mask` (slot 0xb4) for
/// each, even black, which answers 0.
const CHOSEN_COLOUR: u32 = 0x800001d7;
const HOVERED_COLOUR: u32 = 0x80005960;
const PLAIN_COLOUR: u32 = 0x80000000;

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a WorldSetup {
	cx.ui.windows.part::<WorldSetup>(id)
}

/// The places of the screen's sprites in it, from its background, as the
/// pictures' and buttons' arrays follow each other: the background, the
/// landmass's nine pictures and 27 buttons, then the climate's, the
/// temperature's and the age's three pictures and nine buttons each.
const LANDMASS_PICTURES_AT: i32 = 1;
const LANDMASS_BUTTONS_AT: i32 = 10;
const CLIMATE_PICTURES_AT: i32 = 37;
const CLIMATE_BUTTONS_AT: i32 = 40;
const TEMPERATURE_PICTURES_AT: i32 = 49;
const TEMPERATURE_BUTTONS_AT: i32 = 52;
const AGE_PICTURES_AT: i32 = 61;
const AGE_BUTTONS_AT: i32 = 64;
const SPRITE_COUNT: i32 = 73;

/// The sprite `k` of the array at `at` among the screen's sprites, which
/// lie one after another in it, so that an index past its array is
/// another array's sprite as the original's read finds it; none past the
/// screen's sprites, whose read in the original reads its other members as
/// a sprite.
fn sprite_at(cx: &UiCx<'_>, id: WindowId, at: i32, k: i32) -> Option<Held<Sprite>> {
	let index = at.checked_add(k)?;
	if !(0..SPRITE_COUNT).contains(&index) {
		return None;
	}
	screen(cx, id).sprites().nth(index as usize)
}

/// A sprite drawn on the screen at (x, y), where there is one.
fn draw(cx: &mut UiCx<'_>, id: WindowId, sprite: Option<Held<Sprite>>, x: i32, y: i32) {
	if let Some(sprite) = sprite {
		draw_sprite(cx, sprite.0, SurfaceAt::Form(id), x as u32, y as u32, None);
	}
}

/// A spot of the hit map, its rectangle filled with its number.
fn spot(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, w: i32, h: i32, number: i32) {
	let hit = screen(cx, id).hit_map;
	cx.with_surface(SurfaceAt::Engine(hit.0), |calls, s| {
		s.fill(
			civ3_engine::pcx::BufferOwner::es(calls),
			x as u32,
			y as u32,
			w as u32,
			h as u32,
			number as u32,
		)
	});
}

/// A label's text, where it has one. An offset past the labels' table,
/// which the water's name takes from the new game's settings unchecked,
/// has none, where the original reads past the table.
fn label(cx: &UiCx<'_>, offset: u32) -> Option<Vec<u8>> {
	let table = cx.gs.text_labels.as_ref()?;
	if (offset / civ3_game::labels::ORIGINAL_POINTER_SIZE) as usize >= table.len() {
		return None;
	}
	civ3_game::state::labels::get(cx.gs, cx.es, offset).map(<[u8]>::to_vec)
}

/// The round buttons of the sizes', the barbarians' and the randoms'
/// choices, plain, under the mouse and chosen.
fn round_button(cx: &UiCx<'_>, state: u32) -> Option<Held<Sprite>> {
	Some(Held(cx.ui.round_button_sprites[state as usize]))
}

/// A button's state and its text's colour: chosen, else under the mouse,
/// else plain.
fn state_of(chosen: bool, hovered: bool) -> u32 {
	if chosen {
		WorldSetup::CHOSEN
	} else if hovered {
		WorldSetup::UNDER_MOUSE
	} else {
		WorldSetup::PLAIN
	}
}

fn colour_of(chosen: bool, hovered: bool) -> u32 {
	if chosen {
		CHOSEN_COLOUR
	} else if hovered {
		HOVERED_COLOUR
	} else {
		PLAIN_COLOUR
	}
}

fn baseline(cx: &UiCx<'_>, font: Option<FontRef>) -> i32 {
	cx.es.fonts[font.expect("the screen's font")].baseline_height
}

/// Each visible row has a hit-map spot and a choice ID. Scrolling
/// changes the choices without renumbering the rest of the screen.
#[allow(clippy::too_many_arguments)]
fn draw_list(
	cx: &mut UiCx<'_>,
	id: WindowId,
	spot_x: i32,
	button_x: i32,
	rows: impl ExactSizeIterator<Item = (i32, i32)>,
	chosen: i32,
	text_of: impl Fn(&UiCx<'_>, i32) -> Option<Vec<u8>>,
	draw_text: impl Fn(&mut UiCx<'_>, Option<&[u8]>, i32),
) {
	let at = SurfaceAt::Form(id);
	let font = screen(cx, id).choice_font;
	set_font(cx, at, font);
	let step = WorldSetup::ROW_HEIGHT;
	let mut y = if rows.len() > WorldSetup::VISIBLE_SIZES as usize {
		WorldSetup::EXTENDED_TOP
	} else {
		WorldSetup::LIST_TOP
	};
	for (hit, k) in rows {
		spot(cx, id, spot_x, y, 0xa6, step, hit);
		let is_chosen = chosen == k;
		let hovered = screen(cx, id).hovered == hit;
		let button = round_button(cx, state_of(is_chosen, hovered));
		draw(cx, id, button, button_x, y);
		style(cx, at, colour_of(is_chosen, hovered));
		let text_y = (0x14 - baseline(cx, screen(cx, id).choice_font)) / 2 + y;
		let text = text_of(cx, k);
		draw_text(cx, text.as_deref(), text_y);
		y += step;
	}
	style(cx, at, PLAIN_COLOUR);
}

/// A row of three pictures' buttons (the climate's, the temperature's, the
/// age's): each button, its spot from `first`, its label (from `label_at`)
/// and its text's colour, of the choice `is_chosen` of its three.
fn draw_row(
	cx: &mut UiCx<'_>,
	id: WindowId,
	buttons_at: i32,
	first_x: i32,
	first: i32,
	label_at: u32,
	is_chosen: impl Fn(&UiCx<'_>, i32) -> bool,
) {
	let at = SurfaceAt::Form(id);
	let mut x = first_x;
	for k in 0..3 {
		let chosen = is_chosen(cx, k);
		let state = state_of(chosen, screen(cx, id).hovered - first == k);
		let button = sprite_at(cx, id, buttons_at, (3 * state + k as u32) as i32);
		draw(cx, id, button, x, 0x254);
		spot(cx, id, x, 0x254, 0x4b, 0x32, k + first);
		style(cx, at, if chosen { CHOSEN_COLOUR } else { PLAIN_COLOUR });
		let text = label(cx, label_at + 4 * k as u32);
		let font = font_get(cx, 0xc, 0);
		if let Some(text) = text {
			Buffer::draw_text_centered_at_with_font(
				cx,
				at,
				font,
				&text,
				(x + 0x25) as u32,
				0x290,
				text.len() as i32,
			);
		}
		x += 0x51;
	}
}

/// A choice's large picture and heading. The new game's settings supply
/// the picture index unchecked.
fn draw_picture(
	cx: &mut UiCx<'_>,
	id: WindowId,
	pictures_at: i32,
	k: i32,
	x: i32,
	heading_label: u32,
) {
	let picture = sprite_at(cx, id, pictures_at, k);
	draw(cx, id, picture, x, 0x186);
	let at = SurfaceAt::Form(id);
	style(cx, at, PLAIN_COLOUR);
	if let Some(text) = label(cx, heading_label) {
		let font = screen(cx, id).heading_font;
		Buffer::draw_text_centered_in(
			cx,
			at,
			font,
			&text,
			x as u32,
			0x23d,
			0x12c,
			text.len() as i32,
		);
	}
}

/// The picture of a choice of three (the climate's and the age's), the
/// random's (3) its first.
fn picture_of(choice: i32) -> i32 {
	if choice == WorldSetup::RANDOM_CHOICE {
		0
	} else {
		choice
	}
}

impl WorldSetup {
	/// Its constructor: its form's and its members' (its sprites, its
	/// seed's field, its two buttons and its hit map).
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(WORLD_SETUP_VTABLE),
			civ3_base::vtable!(WORLD_SETUP_SURFACE_VTABLE),
		);
		let screen_data = screen(cx, id);
		let sprites: Vec<Held<Sprite>> = screen_data.sprites().collect();
		let (seed, ok, back, hit) = (
			screen_data.seed_field.id,
			screen_data.ok_button.id,
			screen_data.back_button.id,
			screen_data.hit_map,
		);
		for sprite in sprites {
			cx.es.sprites[sprite.0] = Sprite::new();
		}
		EditBox::construct(cx, seed);
		FlatButton::construct(cx, ok);
		FlatButton::construct(cx, back);
		let surface = Buffer::new(cx);
		cx.es.surfaces[hit.0] = surface;
	}

	/// Its destructor: its members', the last first, then its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(WORLD_SETUP_VTABLE),
			civ3_base::vtable!(WORLD_SETUP_SURFACE_VTABLE),
		);
		let screen_data = screen(cx, id);
		let sprites: Vec<Held<Sprite>> = screen_data.sprites().collect();
		let (seed, ok, back, hit) = (
			screen_data.seed_field.id,
			screen_data.ok_button.id,
			screen_data.back_button.id,
			screen_data.hit_map,
		);
		cx.with_surface(SurfaceAt::Engine(hit.0), |calls, s| s.destruct(calls));
		FlatButton::destruct(cx, back);
		FlatButton::destruct(cx, ok);
		EditBox::destruct(cx, seed);
		for sprite in sprites.into_iter().rev() {
			let mut lent = std::mem::take(&mut cx.es.sprites[sprite.0]);
			lent.destruct(cx.es);
			cx.es.sprites[sprite.0] = lent;
		}
		GraphicWindow::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: its deleting destructor.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		WorldSetup::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same from its surface's vtable's
	/// slot 3.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		WorldSetup::delete_instance(cx, id, free);
	}

	/// The release of its art as its run ends: its hit map and its sprites,
	/// the climate's and the temperature's buttons but their first state's
	/// three released three times each and the other states' not at all;
	/// its form reset.
	pub fn release_art(cx: &mut UiCx<'_>, id: WindowId) {
		let release = |cx: &mut UiCx<'_>, sprite: Held<Sprite>| {
			let mut lent = std::mem::take(&mut cx.es.sprites[sprite.0]);
			lent.close(cx.es);
			cx.es.sprites[sprite.0] = lent;
		};
		let screen_data = screen(cx, id).clone();
		cx.with_surface(
			SurfaceAt::Engine(screen_data.hit_map.0),
			|calls, surface| surface.close(civ3_engine::pcx::BufferOwner::es(calls)),
		);
		for k in 0..9 {
			release(cx, screen_data.landmass_pictures[k]);
			for state in 0..3 {
				release(cx, screen_data.landmass_buttons[9 * state + k]);
			}
		}
		// The climate's buttons (by 3 * state + choice, draw_row): the first
		// state's three released three times each, the other states' not at
		// all; the temperature's the same.
		for k in 0..3 {
			release(cx, screen_data.climate_pictures[k]);
			for _ in 0..3 {
				release(cx, screen_data.climate_buttons[k]);
			}
		}
		for k in 0..3 {
			release(cx, screen_data.temperature_pictures[k]);
			for _ in 0..3 {
				release(cx, screen_data.temperature_buttons[k]);
			}
		}
		for k in 0..3 {
			release(cx, screen_data.age_pictures[k]);
			for state in 0..3 {
				release(cx, screen_data.age_buttons[3 * state + k]);
			}
		}
		release(cx, screen_data.background);
		GraphicWindow::close(cx, id);
	}

	/// `void on_redraw()`, slot 0x58 (0x005dda80): its background and title, its choices
	/// (the landmass and water, the barbarians, the world sizes, the
	/// temperature, the climate and the age), the seed's heading and its
	/// field. Each choice draws its heading, its large picture where it has
	/// one, its buttons, each plain, under the mouse or chosen, with its
	/// text, and its spots on the hit map.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let at = SurfaceAt::Form(id);
		let background = Some(screen(cx, id).background);
		draw(cx, id, background, 0, 0);
		if let Some(text) = label(cx, 0x80c) {
			let font = screen(cx, id).title_font;
			Buffer::draw_text_right_with_font(cx, at, font, &text, 0x19e, 0x18, text.len() as i32);
		}
		WorldSetup::draw_land_water(cx, id);
		WorldSetup::draw_barbarians(cx, id);
		WorldSetup::draw_sizes(cx, id);
		WorldSetup::draw_temperature(cx, id);
		WorldSetup::draw_climate(cx, id);
		WorldSetup::draw_age(cx, id);
		if let Some(text) = label(cx, 0x808) {
			let font = screen(cx, id).heading_font;
			Buffer::draw_text_at(cx, at, font, &text, 0x262, 0x1d, text.len() as i32);
		}
		let seed = screen(cx, id).seed_field.id;
		dispatch::redraw(cx, seed);
	}

	/// The world's size list (0x005ddb70) keeps Random visible at the bottom.
	pub fn draw_sizes(cx: &mut UiCx<'_>, id: WindowId) {
		let at = SurfaceAt::Form(id);
		if let Some(text) = label(cx, 0x810) {
			let font = screen(cx, id).heading_font;
			let y = if cx.gs.scenario.size_choices() > WorldSize::LEGACY_COUNT {
				107 - Self::SIZE_PANEL_LIFT as u32
			} else {
				107
			};
			Buffer::draw_text_right_with_font(cx, at, font, &text, 0xeb, y, text.len() as i32);
		}
		let chosen = screen(cx, id).world_size;
		let count = cx.gs.scenario.size_choices();
		let first = screen(cx, id).first_size;
		let visible = count.min(Self::VISIBLE_SIZES);
		let rows = (0..visible + 1).map(|row| {
			if row == visible {
				let hit = if row == Self::VISIBLE_SIZES {
					Self::SPOT_SIZE_RANDOM
				} else {
					row
				};
				(hit, WorldSize::RANDOM)
			} else {
				(row, WorldSize::choice(first + row))
			}
		});
		draw_list(
			cx,
			id,
			0x70,
			0xdd,
			rows,
			chosen,
			|cx, k| {
				if let Some(index) = WorldSize::index(k) {
					let name = scenario::record(cx.gs.scenario.world_sizes.as_deref(), index).name;
					Some(cstr::view(name.data()).to_vec())
				} else {
					label(cx, 0x478)
				}
			},
			|cx, text, y| {
				Buffer::draw_wrapped_right(cx, at, text, 0xd8, y, 0xa6);
			},
		);
		if count <= visible {
			return;
		}
		// The arrow column stays inactive at the ends of the list.
		let top = Self::EXTENDED_TOP;
		let height = Self::ROW_HEIGHT * visible;
		spot(cx, id, 247, top, 31, height, 0xff);
		for (show, hit, y, sprite) in [
			(first > 0, Self::SPOT_SIZE_UP, top, 0),
			(
				first + visible < count,
				Self::SPOT_SIZE_DOWN,
				top + height - Self::ROW_HEIGHT,
				3,
			),
		] {
			if show {
				spot(cx, id, 247, y, 20, 20, hit);
				let hover = usize::from(screen(cx, id).hovered == hit);
				let arrow = cx.ui.scroll_arrow_sprites[sprite + hover];
				draw(cx, id, Some(Held(arrow)), 247, y);
			}
		}
	}

	/// The barbarians' activities' list (0x005ddd40), the sixth random.
	pub fn draw_barbarians(cx: &mut UiCx<'_>, id: WindowId) {
		let at = SurfaceAt::Form(id);
		if let Some(text) = label(cx, 0x814) {
			let font = screen(cx, id).heading_font;
			Buffer::draw_text_at(cx, at, font, &text, 0x30a, 0x6b, text.len() as i32);
		}
		let chosen = screen(cx, id).barbarian_activity;
		draw_list(
			cx,
			id,
			0x2e5,
			0x2f1,
			(0..6).map(|k| (Self::SPOT_BARBARIANS + k, k)),
			chosen,
			|cx, k| label(cx, if k == 5 { 0x884 } else { 0x818 + 4 * k as u32 }),
			|cx, text, y| {
				Buffer::draw_wrapped_at(cx, at, text, 0x30a, y, 0xa6);
			},
		);
	}

	/// The landmass and water (0x005ddf00): the picture shown, by water across and
	/// landmass down (the landmass's rows from 2 up, random's 3 where it
	/// is), the random (9) its first; the nine buttons, by water across
	/// (k % 3) and landmass down (k / 3), the one chosen the one whose
	/// landmass is the picture's water and whose water its landmass's row;
	/// the middle column's names of the landmass, the chosen one's with its
	/// water; and the random.
	pub fn draw_land_water(cx: &mut UiCx<'_>, id: WindowId) {
		let at = SurfaceAt::Form(id);
		let (landmass, ocean) = {
			let screen_data = screen(cx, id);
			(screen_data.landmass, screen_data.ocean_coverage)
		};
		let row = if landmass == WorldSetup::RANDOM_CHOICE {
			WorldSetup::RANDOM_CHOICE
		} else {
			2 - landmass
		};
		let shown = (ocean * 3 + row).min(9);
		let picture = sprite_at(
			cx,
			id,
			LANDMASS_PICTURES_AT,
			if shown == 9 { 0 } else { shown },
		);
		draw(cx, id, picture, 0x169, 0x54);
		if let Some(text) = label(cx, 0x82c) {
			let font = screen(cx, id).heading_font;
			Buffer::draw_text_centered_in(
				cx,
				at,
				font,
				&text,
				0x169,
				0x10b,
				0x12c,
				text.len() as i32,
			);
		}
		style(cx, at, PLAIN_COLOUR);
		let mut k = 0;
		let mut x = 0x96;
		while x < 0x36f {
			let (column, down) = (k % 3, k / 3);
			let state = if shown == down + 3 * column {
				WorldSetup::CHOSEN
			} else if screen(cx, id).hovered - WorldSetup::SPOT_LANDMASS == k {
				WorldSetup::UNDER_MOUSE
			} else {
				WorldSetup::PLAIN
			};
			let button = sprite_at(
				cx,
				id,
				LANDMASS_BUTTONS_AT,
				(9 * state + 3 * column as u32 + down as u32) as i32,
			);
			draw(cx, id, button, x, 0x122);
			spot(cx, id, x, 0x122, 0x4b, 0x32, k + WorldSetup::SPOT_LANDMASS);
			if column == 1 {
				// "<landmass> (<water>)" for the chosen one.
				cx.es.temp_str.data_mut()[0] = 0;
				let name = label(cx, 0x83c + 4 * down as u32).unwrap_or_default();
				cx.es.temp_str.assign(&name);
				if 2 - landmass == down {
					cx.es
						.temp_str
						.append(civ3_base::literals::source::STR_SPACE.get());
					cx.es
						.temp_str
						.append(civ3_base::literals::source::STR_OPEN_PAREN.get());
					let water = label(cx, 0x830 + 4 * ocean as u32).unwrap_or_default();
					cx.es.temp_str.append(&water);
					cx.es
						.temp_str
						.append(civ3_base::literals::source::STR_CLOSE_PAREN.get());
					style(cx, at, CHOSEN_COLOUR);
				} else {
					style(cx, at, PLAIN_COLOUR);
				}
				let font = font_get(cx, 0xc, 0);
				let text = cx.es.temp_str.view().to_vec();
				Buffer::draw_text_centered_at_with_font(
					cx,
					at,
					font,
					&text,
					(x + 0x25) as u32,
					0x15e,
					text.len() as i32,
				);
			}
			k += 1;
			x += 0x51;
		}
		// The random.
		spot(
			cx,
			id,
			0x95,
			0x16d,
			0x2d5,
			0x14,
			WorldSetup::SPOT_LANDMASS_RANDOM,
		);
		let chosen = shown == 9;
		let hovered = screen(cx, id).hovered - WorldSetup::SPOT_LANDMASS == 9;
		style(cx, at, colour_of(chosen, hovered));
		let button = round_button(cx, state_of(chosen, hovered));
		draw(cx, id, button, 0x1d6, 0x16d);
		let font = screen(cx, id).choice_font;
		let h = baseline(cx, font);
		if let Some(text) = label(cx, 0x884) {
			let y = 0x182 - (h + 0x14) / 2;
			Buffer::draw_text_at(cx, at, font, &text, 0x1ef, y as u32, text.len() as i32);
		}
		style(cx, at, PLAIN_COLOUR);
	}

	/// The climate (0x005de350): its picture, its three buttons, and the random of all
	/// three, chosen where all three are random.
	pub fn draw_climate(cx: &mut UiCx<'_>, id: WindowId) {
		let at = SurfaceAt::Form(id);
		let aridity = screen(cx, id).aridity;
		draw_picture(
			cx,
			id,
			CLIMATE_PICTURES_AT,
			picture_of(aridity),
			0x37,
			0x848,
		);
		draw_row(
			cx,
			id,
			CLIMATE_BUTTONS_AT,
			0x55,
			WorldSetup::SPOT_CLIMATE,
			0x84c,
			|cx, k| screen(cx, id).aridity == k,
		);
		let spot_random = WorldSetup::SPOT_CLIMATE + 3;
		spot(cx, id, 0x53, 0x2a1, 0x354, 0x14, spot_random);
		let all_random = |cx: &UiCx<'_>| {
			let screen_data = screen(cx, id);
			screen_data.age == WorldSetup::RANDOM_CHOICE
				&& screen_data.temperature == WorldSetup::RANDOM_CHOICE
				&& screen_data.aridity == WorldSetup::RANDOM_CHOICE
		};
		let hovered = screen(cx, id).hovered == spot_random;
		let colour = if all_random(cx) {
			CHOSEN_COLOUR
		} else if hovered {
			HOVERED_COLOUR
		} else {
			PLAIN_COLOUR
		};
		style(cx, at, colour);
		let button = round_button(cx, state_of(all_random(cx), hovered));
		draw(cx, id, button, 0x1d6, 0x2a1);
		let font = screen(cx, id).choice_font;
		let h = baseline(cx, font);
		if let Some(text) = label(cx, 0x884) {
			let y = 0x2aa - h / 2;
			Buffer::draw_text_at(cx, at, font, &text, 0x1ef, y as u32, text.len() as i32);
		}
		style(cx, at, PLAIN_COLOUR);
	}

	/// The temperature (0x005de6a0), whose pictures and buttons are in the order
	/// opposite its choices'.
	pub fn draw_temperature(cx: &mut UiCx<'_>, id: WindowId) {
		let temperature = screen(cx, id).temperature;
		let shown = if temperature == WorldSetup::RANDOM_CHOICE {
			0
		} else {
			2 - temperature
		};
		draw_picture(cx, id, TEMPERATURE_PICTURES_AT, shown, 0x169, 0x858);
		draw_row(
			cx,
			id,
			TEMPERATURE_BUTTONS_AT,
			0x187,
			WorldSetup::SPOT_TEMPERATURE,
			0x85c,
			|cx, k| 2 - screen(cx, id).temperature == k,
		);
		style(cx, SurfaceAt::Form(id), PLAIN_COLOUR);
	}

	/// The age (0x005de8d0).
	pub fn draw_age(cx: &mut UiCx<'_>, id: WindowId) {
		let age = screen(cx, id).age;
		draw_picture(cx, id, AGE_PICTURES_AT, picture_of(age), 0x29b, 0x868);
		draw_row(
			cx,
			id,
			AGE_BUTTONS_AT,
			0x2b9,
			WorldSetup::SPOT_AGE,
			0x86c,
			|cx, k| screen(cx, id).age == k,
		);
		style(cx, SurfaceAt::Form(id), PLAIN_COLOUR);
	}
}
