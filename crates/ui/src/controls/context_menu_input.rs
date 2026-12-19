//! The menu's items drawn, its paint, and its input: the pointer's moves
//! over its rows, its presses and releases, and its keys (the arrows,
//! Enter, Escape and the items' mnemonic letters).

use civ3_engine::pcx::Buffer;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::ui::map::regions::rect_contains;
use civ3_jgl::graphsy::JglSystem;

use crate::context_menu::{MenuItem, PullDown, PullDownHook};
use crate::controls::button_input::draw_sprite;
use crate::controls::context_menu_items::scale;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::message_pump::game_prepare_screens;
use crate::engine::window::window_helpers::surface_bounds;
use crate::state::UiCx;

fn surface_of(id: WindowId) -> SurfaceAt {
	SurfaceAt::Form(id)
}

/// Its jgl surface's bounds, untouched (zero) without one.
fn surface_rect(cx: &mut UiCx<'_>, id: WindowId) -> UiRect {
	surface_bounds(cx, surface_of(id)).unwrap_or_default()
}

fn line_height(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
	<Buffer as SurfaceTextAlignment>::line_height(cx, surface_of(id)) as i32
}

/// A row's height: the menu's, or the line's where that is taller.
fn row_height(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
	let row = cx.ui.windows.part::<PullDown>(id).row_height;
	row.max(line_height(cx, id))
}

/// The item shown at `row`, or -1 for none or a separator. The count of
/// shown items starts at -1, so row -1 is a first item that is not shown.
fn item_at_row(menu: &PullDown, row: i32) -> i32 {
	let mut shown = -1;
	let at = menu.items[..menu.count as usize].iter().position(|item| {
		if item.flags & MenuItem::USED != 0 {
			shown += 1;
		}
		shown == row
	});
	match at {
		Some(k) if menu.items[k].flags & MenuItem::SEPARATOR == 0 => k as i32,
		_ => -1,
	}
}

/// The chosen item moved from `old` to `chosen`, both drawn again.
fn change_chosen(cx: &mut UiCx<'_>, id: WindowId, old: i32, chosen: i32) {
	PullDown::draw_item(cx, id, old, 1);
	if old == chosen {
		return;
	}
	PullDown::draw_item(cx, id, chosen, 1);
}

/// The item under the pointer at `y` chosen.
fn hover(cx: &mut UiCx<'_>, id: WindowId, y: i32) {
	let old = cx.ui.windows.part::<PullDown>(id).chosen;
	let y = y - cx.ui.menu_border;
	let row = y / row_height(cx, id);
	let menu = cx.ui.windows.part_mut::<PullDown>(id);
	menu.chosen = if row < 0 { -1 } else { item_at_row(menu, row) };
	let chosen = menu.chosen;
	change_chosen(cx, id, old, chosen);
}

/// The item's text style: the chosen one's, a disabled one's, a marked
/// one's, or the menu's.
fn set_item_style(cx: &mut UiCx<'_>, id: WindowId, marked: i32, chosen: bool, flags: u32) {
	let colors = &cx.ui.menu_look;
	let (color, shadow) = if chosen {
		if flags & MenuItem::DISABLED != 0 {
			(colors.background, -1)
		} else {
			(colors.chosen_text, colors.chosen_shadow)
		}
	} else if flags & MenuItem::DISABLED != 0 {
		(colors.disabled_text, colors.disabled_shadow)
	} else if marked & 1 != 0 {
		(cx.ui.menu_item_colors.text, cx.ui.menu_item_colors.shadow)
	} else {
		(cx.ui.menu_colors.text, colors.shadow)
	};
	let surface = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
	surface.set_text_color(color as u32, shadow as u32, 2, 2);
}

fn set_sprite_scale(cx: &mut UiCx<'_>, x: u32, y: u32, unit: u32) {
	if cx.es.jgl.is_some() {
		JglSystem::set_sprite_scale(&mut cx.es.jgl_state, x, y, unit);
	}
}

impl PullDown {
	/// The item at `index` drawn (0x0061b320) where it is shown, in its
	/// row, presented first where `blit` asks: its background, its check
	/// mark, its icon, its text with its mnemonic underlined, or a
	/// separator's two lines, and its shortcut at the right.
	pub fn draw_item(cx: &mut UiCx<'_>, id: WindowId, index: i32, blit: u32) {
		if index == -1 {
			return;
		}
		let menu = cx.ui.windows.part::<PullDown>(id);
		let item = menu.items[index as usize].clone();
		if item.flags & MenuItem::USED == 0 {
			return;
		}
		set_sprite_scale(cx, 1, 1, 1);
		let menu = cx.ui.windows.part::<PullDown>(id);
		let row = menu.items[..index as usize]
			.iter()
			.filter(|item| item.flags & MenuItem::USED != 0)
			.count() as i32;
		let chosen = index == menu.chosen;
		let flags = item.flags;
		let height = row_height(cx, id);
		let mut rect = surface_rect(cx, id);
		let border = cx.ui.menu_border;
		rect.left += 2 * border;
		rect.right -= 2 * border;
		let top = rect.top + border;
		rect.top = top + height * row;
		rect.bottom = top + height + height * row;
		if blit != 0 {
			GraphicWindow::blit_rect(cx, id, Some(&mut rect));
		}
		let (key, after, text) = (item.key, item.after_bar.clone(), item.text.clone());
		let colour = if chosen {
			cx.ui.menu_colors.background
		} else {
			cx.ui.menu_look.background
		};
		GraphicWindow::fill_area(cx, id, &mut rect, colour as u32);
		let surface = surface_of(id);
		if flags & MenuItem::CHECKED != 0 {
			let mark = cx.ui.check_box_images[2].expect("the check box's mark");
			let (mark_width, mark_height) = (cx.es.sprites[mark].width, cx.es.sprites[mark].height);
			let y = (rect.bottom - mark_height - rect.top) / 2 + rect.top;
			draw_sprite(cx, mark, surface, rect.left, y);
			rect.left += mark_width;
		}
		if flags & MenuItem::HAS_ICON != 0 {
			let menu = cx.ui.windows.part::<PullDown>(id);
			let (sx, sy, over) = (menu.icon_scale_x, menu.icon_scale_y, menu.icon_scale);
			set_sprite_scale(cx, sx as u32, sy as u32, over as u32);
			let icon = item.icon.expect("an item with an icon has one");
			let sprite = &cx.es.sprites[icon];
			let (trimmed_width, trimmed_height, origin_x, origin_y) = (
				sprite.trimmed_width,
				sprite.trimmed_height,
				sprite.origin_x,
				sprite.origin_y,
			);
			let h = scale(trimmed_height, sy, over);
			let centred = (rect.bottom - h - rect.top) / 2;
			let oy = scale(origin_y, sy, over);
			let y = centred - oy + rect.top;
			let ox = scale(origin_x, sx, over);
			draw_sprite(cx, icon, surface, rect.left - ox, y);
			rect.left += scale(trimmed_width, sx, over);
			set_sprite_scale(cx, 1, 1, 1);
		}
		set_item_style(cx, id, item.marked, chosen, flags);
		if let Some(font) = cx.ui.font_14 {
			let surface = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
			surface.set_font(cx.es, Some(font), None, None, None);
		}
		let margin = cx.ui.menu_margin;
		rect.left += margin;
		rect.right -= margin;
		if flags & MenuItem::SEPARATOR != 0 {
			let middle = height / 2;
			let (dark, light) = (cx.ui.menu_look.frame_dark, cx.ui.menu_look.frame_light);
			let form = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
			form.hline(
				cx.es,
				rect.left as u32,
				rect.right as u32,
				(middle + rect.top) as u32,
				dark as u32,
			);
			form.hline(
				cx.es,
				rect.left as u32,
				rect.right as u32,
				(middle + rect.top + 1) as u32,
				light as u32,
			);
			return;
		}
		if let Some(text) = &text {
			<Buffer as SurfaceTextAlignment>::draw_text_left_in_rect(
				cx,
				surface,
				text,
				&mut rect,
				text.len() as i32,
			);
		}
		if let Some(key) = key {
			let text = text.as_deref().expect("a mnemonic is in its item's text");
			let at = key.0 as usize;
			let inner = rect.bottom - rect.top;
			let color = cx.ui.windows.part::<GraphicWindow>(id).surface.text_colors[0] as u32;
			let font = cx.ui.font_14.expect("the menus' font");
			let internal_leading = cx.es.fonts[font].internal_leading;
			let key_width =
				<Buffer as SurfaceTextMarkup>::text_width_n(cx, surface, &text[at..], 1) as i32;
			let y = rect.bottom - (inner - height) / 2 - internal_leading;
			let before =
				<Buffer as SurfaceTextMarkup>::text_width_n(cx, surface, text, at as u32) as i32;
			let x = before + rect.left;
			let form = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
			form.hline(cx.es, x as u32, (x + key_width) as u32, y as u32, color);
		}
		if let Some(after) = &after {
			<Buffer as SurfaceTextAlignment>::draw_text_right_in_rect(
				cx,
				surface,
				after,
				&mut rect,
				after.len() as i32,
			);
		}
	}

	/// `void on_redraw()`, slot 0x58: in the menus' font (the default font
	/// where none is set), its background and frame of the menus' border,
	/// then its items.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		if cx.ui.font_14.is_none() {
			cx.ui.font_14 = cx.es.default_font;
		}
		let font = cx.ui.font_14;
		let surface = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
		if surface.set_font(cx.es, font, None, None, None) != 0 {
			return;
		}
		let mut rect = surface_rect(cx, id);
		let hooks = cx.ui.menu_hooks.clone();
		let menu = cx.ui.windows.part_mut::<PullDown>(id);
		menu.item_hook = hooks.item;
		menu.draw_hook = hooks.menu;
		let background = cx.ui.menu_look.background as u32;
		GraphicWindow::fill(cx, id, background);
		let (light, dark) = (cx.ui.menu_look.frame_light, cx.ui.menu_look.frame_dark);
		for _ in 0..cx.ui.menu_border {
			let surface = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
			surface.draw_box_rect(cx.es, Some(&rect), light as u32, dark as u32);
			rect.left += 1;
			rect.top += 1;
			rect.right -= 1;
			rect.bottom -= 1;
		}
		let count = cx.ui.windows.part::<PullDown>(id).count;
		for k in 0..count {
			PullDown::draw_item(cx, id, k, 0);
		}
	}

	/// (0x0061b230) The chosen item moved, both drawn again.
	pub fn update_selection(cx: &mut UiCx<'_>, id: WindowId, old: i32, chosen: i32) {
		change_chosen(cx, id, old, chosen);
	}

	/// (0x0061aa90) The item under the pointer at `y` chosen.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, y: i32) {
		hover(cx, id, y);
	}

	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c: over it, the item
	/// under the pointer chosen; off it, none chosen.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, raw_x: u32, raw_y: u32) {
		let (x, y) = (raw_x as i32, raw_y as i32);
		// A menu that takes the pointer is made, and has its surface.
		let area = surface_rect(cx, id);
		if rect_contains(x, y, &area) {
			hover(cx, id, y);
			return;
		}
		if cx.ui.windows.part::<PullDown>(id).chosen != -1 {
			cx.ui.windows.part_mut::<PullDown>(id).chosen = -1;
			dispatch::redraw(cx, id);
		}
	}

	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78: a press
	/// off the menu closes it with no choice.
	pub fn on_left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		let rect = surface_rect(cx, id);
		if rect_contains(x, y, &rect) {
			return 1;
		}
		dispatch::hide(cx, id);
		game_prepare_screens(cx);
		cx.ui.windows.part_mut::<PullDown>(id).chosen = -1;
		0
	}

	/// `uint32_t on_left_up(int32_t, int32_t)`: a release over an item
	/// chooses it and closes the menu, but where the menu's hook keeps it
	/// open for the "More" item (id -2).
	pub fn on_left_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		let rect = surface_rect(cx, id);
		if !rect_contains(x, y, &rect) {
			return 0;
		}
		let y = y - cx.ui.menu_border;
		let row = y / row_height(cx, id);
		let menu = cx.ui.windows.part::<PullDown>(id);
		let item = item_at_row(menu, row);
		Self::choose_item(cx, id, item)
	}

	pub(crate) fn choose_item(cx: &mut UiCx<'_>, id: WindowId, k: i32) -> u32 {
		let menu = cx.ui.windows.part_mut::<PullDown>(id);
		menu.chosen = k;
		if k == -1 {
			return dispatch::redraw(cx, id);
		}
		if (0..PullDown::CAPACITY).contains(&k)
			&& menu.items[k as usize].id == -2
			&& let Some(hook) = menu.hook
		{
			let kept = match hook {
				PullDownHook::PullDownMore => {
					crate::main::main_screen_slots::pulldown_special_callback(cx, -2, id)
				}
			};
			if kept != 0 {
				return dispatch::redraw(cx, id);
			}
		}
		dispatch::hide(cx, id)
	}

	/// `void on_right_down(uint32_t, uint32_t)`, slot 0x84: as the left
	/// button's.
	pub fn on_right_down(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		dispatch::on_left_down(cx, id, x as i32, y as i32);
	}

	/// `void on_right_up(uint32_t, uint32_t)`: as the left button's.
	pub fn on_right_up(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		dispatch::on_left_up(cx, id, x as i32, y as i32);
	}

	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c: Enter ends the
	/// menu with its choice, Escape with none, Up and Down move the choice
	/// over the items that can be chosen (round from either end), and an
	/// item's mnemonic letter chooses it; any other key goes to the parent.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, character: u32, raw_key: i32) -> u32 {
		let ch = character as i32;
		let key = raw_key as u32 & !0x40000;
		let old = cx.ui.windows.part::<PullDown>(id).chosen;
		let selectable = |menu: &PullDown, k: i32| {
			let flags = menu.items[k as usize].flags;
			flags & MenuItem::USED != 0 && flags & MenuItem::SEPARATOR == 0
		};
		match key {
			0x0d => {
				dispatch::release_modal(cx, id);
				return 1;
			}
			0x1b => {
				cx.ui.windows.part_mut::<PullDown>(id).chosen = -1;
				dispatch::release_modal(cx, id);
				return 1;
			}
			0x26 | 0x68 => {
				let menu = cx.ui.windows.part_mut::<PullDown>(id);
				let start = if old > 0 { old - 1 } else { menu.count - 1 };
				menu.chosen = (0..=start)
					.rev()
					.find(|&k| selectable(menu, k))
					.unwrap_or(-1);
				let chosen = menu.chosen;
				cx.ui.menu_keyboard = 1;
				change_chosen(cx, id, old, chosen);
				return 1;
			}
			0x28 | 0x62 => {
				let menu = cx.ui.windows.part_mut::<PullDown>(id);
				let count = menu.count;
				menu.chosen = if old == count - 1 { 0 } else { old + 1 };
				let mut k = menu.chosen;
				while k < count && !selectable(menu, k) {
					k += 1;
				}
				menu.chosen = if k == count { -1 } else { k };
				let chosen = menu.chosen;
				cx.ui.menu_keyboard = 1;
				change_chosen(cx, id, old, chosen);
				return 1;
			}
			_ => {}
		}
		// ASCII's case folding, as the C locale's toupper and tolower.
		let fold = |f: fn(&u8) -> u8| u8::try_from(ch).map_or(ch, |b| i32::from(f(&b)));
		let upper = fold(u8::to_ascii_uppercase);
		let lower = fold(u8::to_ascii_lowercase);
		let menu = cx.ui.windows.part::<PullDown>(id);
		for k in 0..menu.count {
			let item = &menu.items[k as usize];
			if item.flags & MenuItem::USED == 0 || item.flags & MenuItem::DISABLED != 0 {
				continue;
			}
			let (Some(at), Some(text)) = (item.key, &item.text) else {
				continue;
			};
			// The letter as the original's signed char.
			let letter = i32::from(text.get(at.0 as usize).copied().unwrap_or(0) as i8);
			if letter == upper || letter == lower {
				cx.ui.windows.part_mut::<PullDown>(id).chosen = k;
				dispatch::redraw(cx, id);
				dispatch::release_modal(cx, id);
				return 1;
			}
		}
		if let Some(parent) = cx.ui.windows.window(id).parent {
			dispatch::on_key_click(cx, parent, character, key as i32);
		}
		0
	}
}
