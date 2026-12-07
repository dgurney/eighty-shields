//! The main menu over the title: its eleven items (the labels from
//! main_menu_items, "Play Last World" first, shown only where the new game
//! keeps a world seed), drawn on the title's buttons, and the pick of one.
//! game_start shows it (main_menu_choose, with main_menu_shown set, the
//! main screen's keys' and clicks' switch: Return picks the highlighted
//! line, Escape the last item, Up and Down move the line, a click the item
//! under the mouse) until a pick sets main_menu_choice.

use civ3_base::literals::source::STR_MOUSEOVERLEFT;
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::feedback::{feedback_on, feedback_play};
use civ3_engine::files::TextReader;
use civ3_engine::pcx::Surface;
use civ3_engine::state::EngineState;
use civ3_game::labels;
use civ3_game::state::GameState;

use crate::art_loader::draw_sprite;
use crate::engine::form::{Form, SurfaceAt};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::message_pump::pump_messages_idle;
use crate::main_screen::MainScreen;
use crate::screens::front_end::draw_version_line;
use crate::screens::screen_fit::screen_fit_at_menu;
use crate::state::{InterfaceState, UiCx};
use crate::windows::Part;

const ITEMS: i32 = 11;
const SPACING: i32 = 0x2a;
const NONE: u32 = 0xffffffff;
/// The sound a pick plays.
const PICK_SOUND: u32 = 0x1e;
/// The sound of a click that highlights an item.
const HIGHLIGHT_SOUND: u32 = 0x1b;

/// The items' column: its left and the first item's top, on a screen of
/// any size centred as on the title's 1024 by 768.
#[derive(Clone, Copy)]
struct Place {
	left: i32,
	top: i32,
}

fn place(gs: &GameState) -> Place {
	let s = &gs.scenario;
	Place {
		left: (s.screen_width - 0x400) / 2 + 0xbb,
		top: (s.screen_height - 0x300) / 2 + 0x118,
	}
}

fn shown(gs: &GameState, k: i32) -> bool {
	k != 0 || gs.new_game.seed != 0
}

/// Item `k`'s label, none where the labels have none.
fn item_text(gs: &GameState, es: &EngineState, k: i32) -> Option<Vec<u8>> {
	civ3_game::state::labels::get(gs, es, labels::MAIN_MENU_ITEMS + k as u32 * 4)
		.map(<[u8]>::to_vec)
}

/// A shown item as an agent's report gives it: its label, a point on its
/// button that a click there takes (`under_mouse`), and whether it is the
/// highlighted line, which a click picks.
pub struct ShownItem {
	pub label: Vec<u8>,
	pub x: i32,
	pub y: i32,
	pub highlighted: bool,
}

pub fn shown_items(gs: &GameState, es: &EngineState, ui: &InterfaceState) -> Vec<ShownItem> {
	let at = place(gs);
	let button = es
		.sprites
		.get(ui.title_button_sprites[0])
		.map_or(0, |sprite| sprite.height);
	let line = ui
		.windows
		.get(ui.main_screen.id)
		.and_then(|object| MainScreen::of(&object.class))
		.map_or(-1, |screen| screen.main_menu_line);
	(0..ITEMS)
		.filter(|&k| shown(gs, k))
		.filter_map(|k| {
			Some(ShownItem {
				label: item_text(gs, es, k)?,
				x: at.left + 0x20,
				y: at.top + k * SPACING + button / 2,
				highlighted: k == line,
			})
		})
		.collect()
}

fn screen_surface(cx: &UiCx<'_>) -> SurfaceAt {
	SurfaceAt::Form(cx.ui.main_screen.id)
}

/// Whether the mouse is on item `k`, whose text is `width` wide: its button
/// and its text, as high as the title's button.
fn under_mouse(cx: &UiCx<'_>, at: Place, k: i32, width: i32) -> bool {
	let screen = cx.ui.windows.part::<MainScreen>(cx.ui.main_screen.id);
	let (x, y) = (screen.mouse_x, screen.mouse_y);
	let top = (at.top as u32).wrapping_add((k as u32).wrapping_mul(SPACING as u32)) as i32;
	let button = cx.es.sprites[cx.ui.title_button_sprites[0]].height;
	x >= at.left
		&& x < (width as u32)
			.wrapping_add(0x40)
			.wrapping_add(at.left as u32) as i32
		&& y >= top
		&& y < (button as u32).wrapping_add(top as u32) as i32
}

// The menu's colours are RGB555's: the originals ask jgl's IsRGB565 (slot
// 0xb4) for each, even black, which answers 0.

/// The item under the mouse, or -1 for none: the first of the items shown.
fn item_under_mouse(cx: &mut UiCx<'_>, at: Place) -> i32 {
	for k in 0..ITEMS {
		if !shown(cx.gs, k) {
			continue;
		}
		let text = item_text(cx.gs, cx.es, k);
		let surface = screen_surface(cx);
		let width = Surface::text_width(cx, surface, text.as_deref()) as i32;
		if under_mouse(cx, at, k, width) {
			return k;
		}
	}
	-1
}

fn style(cx: &mut UiCx<'_>, colour: u32, shadow: u32, dx: u32, dy: u32) {
	screen_surface(cx)
		.get(cx)
		.set_style0(colour, shadow, dx, dy);
}

fn font(cx: &UiCx<'_>, size: u32, kind: u32) -> Option<DrawingFontRef> {
	cx.ui.font_table.get(size as i32, kind as i32)
}

fn sound(cx: &mut UiCx<'_>, effect: u32) -> u32 {
	civ3_game::audio_policy::play_sound_effect(&mut cx.rules(), effect)
}

/// A click while the menu is shown, wherever the mouse is: the item under
/// the mouse picked where it is the highlighted one, else highlighted, with
/// its sound, and the menu drawn again.
pub fn main_menu_click(cx: &mut UiCx<'_>, _x: i32, _y: i32) {
	let at = place(cx.gs);
	let item = item_under_mouse(cx, at);
	if item == -1 {
		return;
	}
	let screen = cx.ui.main_screen.id;
	if item == cx.ui.windows.part::<MainScreen>(screen).main_menu_line {
		main_menu_pick(cx, item);
		return;
	}
	cx.ui.windows.part_mut::<MainScreen>(screen).main_menu_line = item;
	sound(cx, HIGHLIGHT_SOUND);
	main_menu_draw(cx);
}

/// The menu shown until an item is picked (main_menu_choice, which the
/// pick's keys and clicks set): the items' style and font, the highlighted
/// line the menu last chose (the new game's top_menu), the menu drawn, then
/// drawn again with the sound of a new item each time the mouse comes onto
/// another, the messages pumped between.
pub fn main_menu_choose(cx: &mut UiCx<'_>) {
	main_menu_style(cx);
	let at = place(cx.gs);
	let mut hovered = item_under_mouse(cx, at);
	let screen = cx.ui.main_screen.id;
	cx.ui.windows.part_mut::<MainScreen>(screen).main_menu_line = cx.gs.new_game.top_menu;
	main_menu_draw(cx);
	loop {
		// A new resolution taken while the menu waits; the original keeps
		// place() from before the loop, which is the same while the
		// screen's size does not change.
		screen_fit_at_menu(cx);
		let at = place(cx.gs);
		let now = item_under_mouse(cx, at);
		if now != hovered {
			if feedback_on(cx.es) != 0 {
				feedback_play(STR_MOUSEOVERLEFT.get());
			}
			main_menu_draw(cx);
			hovered = now;
		}
		pump_messages_idle(cx);
		if cx.ui.main_menu_choice != -1 {
			break;
		}
	}
}

/// The items' text style and font set on the main screen's surface, as the
/// menu's choice starts with them.
pub fn main_menu_style(cx: &mut UiCx<'_>) {
	style(cx, 0x80007fff, NONE, 2, 2);
	let f = font(cx, 0x12, 0);
	let es: &civ3_engine::state::EngineState = cx.es;
	cx.ui
		.windows
		.part_mut::<Form>(cx.ui.main_screen.id)
		.surface
		.set_font(es, f, None, None, None);
}

/// The pick of item `item`, or with -1 of the one under the mouse (none,
/// -1, where it is on none): the menu drawn again and the pick's sound
/// played. It leaves the pick in main_menu_choice, -1 for none.
pub fn main_menu_pick(cx: &mut UiCx<'_>, item: i32) -> u32 {
	cx.ui.main_menu_choice = item;
	if item == -1 {
		let at = place(cx.gs);
		let mut hit = -1;
		let mut k = 0;
		while k < ITEMS && hit == -1 {
			if shown(cx.gs, k) {
				let text = item_text(cx.gs, cx.es, k);
				let surface = screen_surface(cx);
				let width = Surface::text_width(cx, surface, text.as_deref()) as i32;
				if under_mouse(cx, at, k, width) {
					hit = k;
					cx.ui.main_menu_choice = k;
				}
			}
			k += 1;
		}
		if hit == -1 {
			return NONE;
		}
	}
	main_menu_draw(cx);
	sound(cx, PICK_SOUND)
}

/// The title drawn again with the menu: the title's background, the
/// version and its remark at the bottom left, the copyright's four lines,
/// and each item on its button, the one under the mouse lit, the
/// highlighted line marked; then the screen presented. A text reader and a
/// surface that it makes and destroys again, unused, stay at the
/// original's places.
pub fn main_menu_draw(cx: &mut UiCx<'_>) -> u32 {
	let mut reader = TextReader::new();
	reader.init(0x104);
	let mut unused = Surface::new(cx);
	let at = place(cx.gs);
	let surface = screen_surface(cx);

	let title = cx.ui.title_background_sprite;
	let (width, height) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
	let (title_width, title_height) = (cx.es.sprites[title].width, cx.es.sprites[title].height);
	draw_sprite(
		cx,
		title,
		surface,
		((width - title_width) / 2) as u32,
		((height - title_height) / 2) as u32,
		None,
	);
	style(cx, 0x80007fff, NONE, 2, 2);

	// "<version> - <remark>", or the version alone, plus the remaster
	// suffix outside deterministic mode.
	draw_version_line(cx, surface);
	style(cx, 0x80007fff, NONE, 2, 2);

	// The original (0x0054f01c) takes a quarter of the screen's width,
	// which on its only title screen, 1024 wide, is a quarter of the
	// title's. On a wider screen that quarter falls left of the title's
	// and puts the lines, centred in 0x400, over the items, so here it is
	// the title's, centred as place() centres the items.
	let x = (cx.gs.scenario.screen_width - 0x400) / 2 + 0x400 / 4;
	let mut y = (cx.gs.scenario.screen_height - title_height) / 2 + 0x2c3;
	for line in [
		labels::COPYRIGHT_1,
		labels::COPYRIGHT_2,
		labels::COPYRIGHT_3,
		labels::COPYRIGHT_4,
	] {
		let f = font(cx, 0xa, 0);
		let text = civ3_game::state::labels::get(cx.gs, cx.es, line)
			.unwrap_or_default()
			.to_vec();
		y = Surface::draw_text_lines(cx, surface, f, &text, x, y, 0x400) as i32;
	}
	style(cx, 0x80000000, NONE, 2, 2);

	// The items: lit (the button's second state) under the mouse, marked
	// (its third) on the highlighted line.
	let line = cx
		.ui
		.windows
		.part::<MainScreen>(cx.ui.main_screen.id)
		.main_menu_line;
	for k in 0..ITEMS {
		if !shown(cx.gs, k) {
			continue;
		}
		let text = item_text(cx.gs, cx.es, k);
		let w = Surface::text_width(cx, surface, text.as_deref()) as i32;
		let top = (at.top as u32).wrapping_add((k as u32).wrapping_mul(SPACING as u32)) as i32;
		let state = if under_mouse(cx, at, k, w) {
			1
		} else if line == k {
			2
		} else {
			0
		};
		let button = cx.ui.title_button_sprites[state];
		draw_sprite(cx, button, surface, at.left as u32, top as u32, None);
		let shadow = 0x80001084;
		let colour = match state {
			1 => 0x80006b5a,
			2 => 0x80007fff,
			_ => 0x80005ad6,
		};
		style(cx, colour, shadow, 1, 4);
		let big = font(cx, 0x14, 1);
		if let Some(text) = text {
			Surface::draw_text_at(
				cx,
				surface,
				big,
				&text,
				(at.left + 0x2c) as u32,
				(top + 10) as u32,
				civ3_base::text::cstr::len(&text) as i32,
			);
		}
	}
	let screen = cx.ui.main_screen.id;
	Form::present_window(cx, screen, 0);
	unused.destruct(cx);
	// What the reader's release returns as its destructor ends it.
	reader.destruct();
	0
}
