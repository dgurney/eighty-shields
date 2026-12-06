//! The trade advisor's screen: its making, its paint of the player's goods,
//! of its cities on and off the trade network and of the civilizations it
//! trades with or may, its tips and Civilopedia links, its scrolling, its
//! words' tests and its constructor and destructor.

use civ3_base::FixedString;
use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::literals::source::str_two_texts;
use civ3_engine::feedback::{feedback_on, feedback_play};
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::pcx::{Surface, SurfaceClass};
use civ3_engine::regions::{RegionMap, UiRect, WindowId};
use civ3_engine::text::text_helpers::text_spread;
use civ3_engine::ui::map::regions::region_map_add;
use civ3_game::city::{City, CityRef};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Player;
use civ3_game::state::{player, player_mut, scenario};
use civ3_game::trade_net::TradeNet;

use crate::advisor_base::Advisor;
use crate::advisor_trade::TradeAdvisor;
use crate::advisors_form::AdvisorsForm;
use crate::civilopedia::Civilopedia;
use crate::civilopedia::civilopedia_goods::resource_pedia_section;
use crate::controls::Button;
use crate::controls::scroll_bar::scroll_bar_defaults_small;
use crate::controls::ui_styles::font_get;
use crate::diplomacy_form::DiplomacyForm;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::window_helpers::{surface_height, surface_width};
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::main::main_gui::clear_colour;
use crate::map::map_renderer::with_resource_sprite;
use crate::scroll_bar::ScrollBar;
use crate::source_literals::{
	str_four_texts, str_gcon_trade, str_mouseoverdoubleclick, str_mouseoverright,
};
use crate::state::UiCx;

mod source_literals {
	civ3_base::string!(pub str_good_and_civ = b"%s %s (%s)");
	civ3_base::string!(pub str_three_texts = b"%s %s %s");
	civ3_base::string!(pub str_two_texts_exclaimed = b"%s %s!");
}
use source_literals::*;

/// The labels of #TRADE_ADVISOR, by their lines.
#[derive(Clone, Copy)]
enum TradeLabel {
	heading = 0,
	line_list = 1,
	received = 2,
	spare = 3,
	unused = 4,
	connected = 5,
	unconnected = 8,
	trading = 11,
	no_route_heading = 12,
	no_partners = 13,
	same_landmass = 14,
	different_landmass = 15,
	no_route_tip = 16,
	location_separator = 17,
	received_city_tip = 18,
	resource_and_civ_tip = 19,
	war_tip = 20,
	our_embargo_tip = 21,
	their_embargo_tip = 22,
}

fn trade<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a TradeAdvisor {
	cx.ui.windows.part::<TradeAdvisor>(id)
}

fn trade_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut TradeAdvisor {
	cx.ui.windows.part_mut::<TradeAdvisor>(id)
}

fn label(cx: &UiCx<'_>, id: WindowId, label: TradeLabel) -> FixedString<0x104> {
	trade(cx, id).labels[label as usize]
}

fn inside(b: &UiRect, x: i32, y: i32) -> bool {
	x >= b.left && x <= b.right && y <= b.bottom && y >= b.top
}

fn me(cx: &UiCx<'_>) -> i32 {
	cx.ui.screen_player()
}

fn clear_temp(cx: &mut UiCx<'_>) {
	cx.es.temp_str.data_mut()[0] = 0;
}

fn append(cx: &mut UiCx<'_>, text: &[u8]) {
	cx.es.temp_str.append(text);
}

fn temp(cx: &UiCx<'_>) -> Vec<u8> {
	cx.es.temp_str.view().to_vec()
}

fn surface(id: WindowId) -> SurfaceAt {
	SurfaceAt::Form(id)
}

fn set_font(cx: &mut UiCx<'_>, id: WindowId, font: Option<civ3_engine::drawing::DrawingFontRef>) {
	let surface = &mut cx.ui.windows.part_mut::<Form>(id).surface;
	surface.set_font(cx.es, font, None, None, None);
}

fn set_style(cx: &mut UiCx<'_>, id: WindowId, colour: u32) {
	let surface = &mut cx.ui.windows.part_mut::<Form>(id).surface;
	surface.set_style0(colour, !0, 2, 2);
}

// The advisor's colours are RGB555's: the originals ask jgl's IsRGB565
// (slot 0xb4) for each, even for black, which answers 0 (jgl's surface
// format).

/// A font of the size, on the surface, its text black.
fn small_font(cx: &mut UiCx<'_>, id: WindowId, size: i32) {
	let font = font_get(cx, size, 0);
	set_font(cx, id, font);
	set_style(cx, id, 0x80000000);
}

/// The lists' headings' colour.
fn red_text(cx: &mut UiCx<'_>, id: WindowId) {
	set_style(cx, id, 0x80007464);
}

fn draw_temp(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
	let text = temp(cx);
	Surface::draw_text(
		cx,
		surface(id),
		&text,
		x as u32,
		y as u32,
		text.len() as i32,
	);
}

fn text_width(cx: &mut UiCx<'_>, id: WindowId, text: &[u8]) -> i32 {
	Surface::text_width(cx, surface(id), Some(text)) as i32
}

/// The temporary text cut until it is no wider than `room`, four
/// characters at a time for "...".
fn fit(cx: &mut UiCx<'_>, id: WindowId, room: i32) {
	let mut wide = text_width(cx, id, &temp(cx));
	while wide > room {
		let size = cx.es.temp_str.view().len();
		cx.es.temp_str.data_mut()[size - 4] = 0;
		append(cx, b"...");
		wide = text_width(cx, id, &temp(cx));
	}
}

/// How far apart `count` icons go in `width`: a 36 pixels' icon, squeezed.
fn icon_step(count: i32, width: i32, inset: i32) -> i32 {
	if count < 2 || count * 0x24 <= width - inset {
		return 0x24;
	}
	let step = (width - inset - 0x24) / (count - 1);
	step.clamp(1, 0x24)
}

/// A good's icon drawn shadowed: its shadow's sprite through the goods'
/// shade table. A good without a picture draws nothing, as the map's do.
fn draw_shadow(cx: &mut UiCx<'_>, id: WindowId, good: i32, x: i32, y: i32) {
	let icon = scenario::resource(cx.gs, good).icon;
	let shade = cx.es.resource_shade.clone().unwrap_or_default();
	with_resource_sprite(cx, icon, true, |cx, sprite| {
		cx.with_surface(surface(id), |calls, s| {
			sprite.draw_shaded(
				civ3_engine::pcx::SurfaceOwner::es(calls),
				Some(s),
				x as u32,
				y as u32,
				&shade,
				None,
			)
		});
	});
}

/// A good's icon drawn.
fn draw_icon(cx: &mut UiCx<'_>, id: WindowId, good: i32, x: i32, y: i32) {
	let icon = scenario::resource(cx.gs, good).icon;
	with_resource_sprite(cx, icon, false, |cx, sprite| {
		cx.with_surface(surface(id), |calls, s| {
			sprite.draw(calls, Some(s), x as u32, y as u32, None)
		});
	});
}

/// A city of the list at `k`, or none.
fn city_at(cx: &UiCx<'_>, k: i32) -> Option<CityRef> {
	cx.gs.city_list.object(k)
}

fn reaches(cx: &UiCx<'_>, city: CityRef) -> bool {
	City::reaches_capital(cx.gs, city)
}

fn mine(cx: &UiCx<'_>, city: CityRef) -> bool {
	i32::from(cx.gs.cities[city].owner) == me(cx)
}

/// The screen's player's cities that do or don't reach its capital.
fn count_cities(cx: &UiCx<'_>, connected: bool) -> i32 {
	let mut count = 0;
	for k in 0..=cx.gs.city_list.last {
		if let Some(city) = city_at(cx, k)
			&& mine(cx, city)
			&& reaches(cx, city) == connected
		{
			count += 1;
		}
	}
	count
}

fn in_game(cx: &UiCx<'_>, p: i32) -> bool {
	cx.gs.game.player_bits & (1u32 << (player(cx.gs, p as u32).id & 31)) != 0
}

/// The players, from 1, in the game and not the screen's.
fn others(cx: &UiCx<'_>) -> Vec<i32> {
	(1..32).filter(|&p| p != me(cx) && in_game(cx, p)).collect()
}

fn trades(cx: &mut UiCx<'_>, p: i32) -> bool {
	Player::trades_resource_with(cx.gs, me(cx), p)
}

fn routed(cx: &mut UiCx<'_>, p: i32) -> bool {
	Player::trade_route_to(cx.gs, me(cx), p, true)
}

/// A civilization the screen may list: one the player has met, or any
/// where the debug bits' 4 is set outside a network game.
fn listed(cx: &UiCx<'_>, p: i32) -> bool {
	if player(cx.gs, me(cx) as u32).contact[p as usize] & 1 != 0 {
		return true;
	}
	!is_multiplayer(cx.gs) && cx.gs.game.debug_bits & 4 == 4
}

/// The civilizations listed that trade no resource with the player, with a
/// route to them (or without).
fn count_untraded(cx: &mut UiCx<'_>, with_route: bool) -> i32 {
	let mut n = 0;
	for p in others(cx) {
		if listed(cx, p) && !trades(cx, p) && routed(cx, p) == with_route {
			n += 1;
		}
	}
	n
}

fn count_trades(cx: &mut UiCx<'_>) -> i32 {
	let mut count = 0;
	for p in others(cx) {
		count += i32::from(trades(cx, p));
	}
	count
}

fn show_scroll(cx: &mut UiCx<'_>, bar: WindowId, over: i32, position: i32) {
	ScrollBar::set_range(cx, bar, 0, over);
	ScrollBar::set_position(cx, bar, position);
	dispatch::open(cx, bar, 0);
}

/// The advisors' form's surface, the background the screen copies.
fn background(cx: &UiCx<'_>) -> SurfaceAt {
	SurfaceAt::Form(cx.ui.advisors.id)
}

/// `width` by `height` of the background at (x, y) copied onto the screen.
fn copy_background(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32, width: u32, height: u32) {
	let back = background(cx);
	cx.with_surfaces(back, surface(id), |calls, from, onto| {
		from.copy_same_area(
			civ3_engine::pcx::SurfaceOwner::es(calls),
			Some(onto),
			x,
			y,
			width,
			height,
		)
	});
}

/// A player's tile index's place on the map (its x, y).
fn tile_place(cx: &UiCx<'_>, i: u32) -> (u32, u32) {
	let half = cx.gs.scenario.map.width >> 1;
	let index = (i & 0xffff) as i32;
	let ty = (index / half) as u32 & 0xffff;
	let tx = (((index / half) & 1) as u32).wrapping_add((index % half) as u32 * 2) & 0xffff;
	(tx, ty)
}

/// The landmass of a city's tile.
fn landmass_of(cx: &UiCx<'_>, city: CityRef) -> i16 {
	let at = &cx.gs.cities[city];
	let (tx, ty) = (at.x as u16 as u32, at.y as u16 as u32);
	let map = &cx.gs.scenario.map;
	let index = ((map.width >> 1) as u32)
		.wrapping_mul(ty)
		.wrapping_add(tx >> 1)
		& 0xffff;
	let t = map.tile(cx.gs, index as i32);
	cx.gs.tiles[t].get_landmass()
}

/// Whether a city is on the landmass of the screen player's capital. A
/// player without a capital has none, where the original reads the null
/// capital.
fn shares_capital_landmass(cx: &UiCx<'_>, city: CityRef) -> bool {
	let Some(capital) = city_at(cx, player(cx.gs, me(cx) as u32).capital) else {
		return false;
	};
	landmass_of(cx, capital) == landmass_of(cx, city)
}

/// The Civilopedia opened at a resource's entry, the tip hidden first.
fn open_resource(cx: &mut UiCx<'_>, good: i32) {
	tooltip_hide(cx);
	let section = resource_pedia_section(cx, good);
	let civilopedia = cx.ui.civilopedia.id;
	let link = Civilopedia::linked_entry(cx.ui, civilopedia, good, section) as u32;
	Civilopedia::show_entry(cx, civilopedia, link as i32, 1);
}

/// The tip of the item under the pointer at (x, y), its rectangle
/// invalidated, then the text `text` makes, its row kept in `hover[kept]`.
fn show_tip(
	cx: &mut UiCx<'_>,
	id: WindowId,
	kept: usize,
	row: i32,
	x: i32,
	y: i32,
	text: impl FnOnce(&mut UiCx<'_>) -> Vec<u8>,
) {
	let mut rect = UiRect {
		left: x - 0x14,
		top: y,
		right: x,
		bottom: y + 10,
	};
	Window::invalidate(cx, id, &mut rect);
	trade_mut(cx, id).tip_rect = rect;
	let made = text(cx);
	let tip = &mut trade_mut(cx, id).tip_text;
	tip.data_mut()[0] = 0;
	tip.assign(&made);
	let tip = trade(cx, id).tip_text;
	Window::show_tip(cx, id, Some(tip.view()), Some(&rect));
	trade_mut(cx, id).hover[kept] = row;
}

/// The city cursor, where the preferences' 0x80000 has it, once.
fn city_cursor(cx: &mut UiCx<'_>, id: WindowId) {
	if cx.gs.game.preferences & 0x80000 == 0 || trade(cx, id).cursor_set != 0 {
		return;
	}
	let (sprite, x, y) = (
		cx.ui.cursor_sprites[13],
		cx.ui.cursor_hot_x[13],
		cx.ui.cursor_hot_y[13],
	);
	Window::set_cursor_image(cx, id, Some(sprite), x, y);
	trade_mut(cx, id).cursor_set = 1;
}

/// The pointer's sound over an item.
fn pointer_sound(cx: &UiCx<'_>) {
	if feedback_on(cx.es) != 0 {
		feedback_play(str_mouseoverright.get());
	}
}

/// A deal list's items, each the three dwords of its node, in order.
fn deal_items(cx: &UiCx<'_>, of: i32, with: i32) -> Vec<[i32; 3]> {
	let list = &player(cx.gs, of as u32).lists[with as usize];
	let mut items = Vec::new();
	let mut node = list.head;
	while let Some(n) = node {
		items.push(list.nodes[n].item);
		node = list.nodes[n].next;
	}
	items
}

/// Each area under the point told of it, with `pressed`; what the last
/// says.
fn explain(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, pressed: u32) -> bool {
	let mut said = false;
	let pressed = pressed != 0;
	if inside(&trade(cx, id).received_box, x, y) {
		said = TradeAdvisor::explain_received(cx, id, x, y, pressed);
	}
	if inside(&trade(cx, id).spare_box, x, y) {
		said = TradeAdvisor::explain_spare(cx, id, x, y, pressed);
	}
	if inside(&trade(cx, id).unused_box, x, y) {
		said = TradeAdvisor::explain_unused(cx, id, x, y, pressed);
	}
	for k in 0..8 {
		if inside(&trade(cx, id).city_boxes[k], x, y) {
			said = TradeAdvisor::explain_city(cx, id, x, y, pressed);
		}
	}
	for k in 0..8 {
		if inside(&trade(cx, id).civ_boxes[k], x, y) {
			said = TradeAdvisor::explain_civ(cx, id, x, y, pressed);
		}
	}
	said
}

/// The sum of a count of each good.
fn sum_goods(cx: &mut UiCx<'_>, mut of: impl FnMut(&mut UiCx<'_>, i32) -> i32) -> i32 {
	let mut total = 0;
	for g in 0..cx.gs.scenario.resource_count {
		total += of(cx, g);
	}
	total
}

/// The goods a count of which an icon row shows, the shadows first and the
/// icons over them.
fn goods(cx: &UiCx<'_>) -> i32 {
	cx.gs.scenario.resource_count
}

impl TradeAdvisor {
	/// `void advisor_screen_made()`, slot 0x184: its texts emptied and its
	/// fade reset; its boxes, its regions of the cities' and the
	/// civilizations' rows, its font, its lists' places, its three scroll
	/// bars and its close button made, the bars and the button hidden.
	pub fn advisor_screen_made(cx: &mut UiCx<'_>, id: WindowId) {
		let t = trade_mut(cx, id);
		t.tip_text.data_mut()[0] = 0;
		t.cursor_set = 0;
		t.busy = 0;
		t.advisor.said_at = 0;
		t.advisor.faded_at = 0;
		t.advisor.fade = 0;
		t.advisor.fading = 0;
		for label in t.labels.iter_mut() {
			label.data_mut()[0] = 0;
		}
		t.hover[0] = -1;
		let place = |l, t, r, b| UiRect {
			left: l,
			top: t,
			right: r,
			bottom: b,
		};
		t.received_box = place(0x54, 0x6c, 0x315, 0xac);
		t.spare_box = place(0x54, 0xac, 0x315, 0xec);
		t.unused_box = place(0x54, 0xec, 0x315, 300);
		let mut y = 0x16b;
		for k in 0..7 {
			let t = cx.ui.windows.part_mut::<TradeAdvisor>(id);
			t.city_boxes[k] = place(0x10e, y, 0x214, y + 0x2c);
			region_map_add(
				cx.es,
				&mut t.regions,
				k as i32,
				0,
				0x10e,
				y,
				0x106,
				0x2c,
				None,
			);
			y += 0x2c;
		}
		let mut y = 0x13f;
		for k in 0..8 {
			let t = cx.ui.windows.part_mut::<TradeAdvisor>(id);
			t.civ_boxes[k] = place(0x243, y, 0x3b7, y + 0x2c);
			region_map_add(
				cx.es,
				&mut t.regions,
				k as i32 + 7,
				0,
				0x243,
				y,
				0x174,
				0x2c,
				None,
			);
			y += 0x2c;
		}
		let font = font_get(cx, 0xc, 0);
		let t = trade_mut(cx, id);
		t.label_font = font;
		t.offset_unconnected = 0;
		t.offset_connected = 0;
		t.unknown_22e0 = 0;
		t.civ_ids = [-1; 35];
		scroll_bar_defaults_small(cx);
		let (civs, cities, connected, close) = {
			let t = trade(cx, id);
			(
				t.scroll_civs.id,
				t.scroll_cities.id,
				t.scroll_connected.id,
				t.close.id,
			)
		};
		for (bar, x, bar_id) in [(civs, 0x3c0, 0), (cities, 0x216, 1), (connected, 0xf4, 2)] {
			ScrollBar::create(cx, bar, x, 0x157, 10, 0x142, Some(id), bar_id, 0);
			dispatch::close(cx, bar);
		}
		Button::create_button(cx, close, None, 10, 0x3b8, 0x2ce, 0x48, 0x30, Some(id), 0);
		let pictures = cx.ui.advisor_close_sprites;
		for k in 0..3 {
			cx.ui.windows.part_mut::<Button>(close).images[k] = Some(pictures[k]);
		}
		dispatch::close(cx, close);
	}

	/// Its button: its close (10) passed to its parent's button 0.
	pub fn button(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button == 10 {
			let parent = cx
				.ui
				.windows
				.window(id)
				.parent
				.expect("the trade advisor is the advisors' form's");
			dispatch::invoke_button(cx, parent, 0);
		}
	}

	/// (0x005ad4c0) The civilizations listed that trade no resource with
	/// the player, with a route to them.
	pub fn count_routed(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		let _ = id;
		count_untraded(cx, true)
	}

	/// (0x005ad5b0) Those without.
	pub fn count_no_route(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		let _ = id;
		count_untraded(cx, false)
	}

	/// (0x005ab680) Its scroll bars shown where their lists are longer than
	/// their boxes.
	pub fn arrange(cx: &mut UiCx<'_>, id: WindowId) {
		let partners = count_trades(cx);
		let routes = TradeAdvisor::count_routed(cx, id);
		let none = TradeAdvisor::count_no_route(cx, id);
		let lines = (if routes > 0 { 1 } else { routes }) + partners + none + routes;
		let (civs, cities, connected) = {
			let t = trade(cx, id);
			(t.scroll_civs.id, t.scroll_cities.id, t.scroll_connected.id)
		};
		if lines < 8 {
			dispatch::close(cx, civs);
		} else {
			let at = trade(cx, id).offset_civs;
			show_scroll(cx, civs, lines - 7, at);
		}
		let n = count_cities(cx, false);
		if n > 7 {
			let at = trade(cx, id).offset_unconnected;
			show_scroll(cx, cities, n - 7, at);
		} else {
			dispatch::close(cx, cities);
		}
		let n = count_cities(cx, true);
		if n > 0x13 {
			let at = trade(cx, id).offset_connected;
			show_scroll(cx, connected, n - 0x13, at);
		} else {
			dispatch::close(cx, connected);
		}
	}

	/// `void paint()`, slot 0x58: cleared, the advisors' background copied
	/// past the tabs, its heading, the player's goods, its cities on and off
	/// the network and the civilizations; its scroll bars arranged, then the
	/// advisor's word box.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		let colour = clear_colour(cx, surface(id));
		Form::clear(cx, id, colour);
		let back = background(cx);
		let h = surface_height(cx, back);
		let w = surface_width(cx, back);
		copy_background(cx, id, 0x42, 0, w.wrapping_sub(0x42), h);
		TradeAdvisor::draw_heading(cx, id);
		TradeAdvisor::draw_resources(cx, id);
		TradeAdvisor::draw_connected(cx, id);
		TradeAdvisor::draw_unconnected(cx, id);
		TradeAdvisor::draw_civs(cx, id);
		TradeAdvisor::arrange(cx, id);
		Advisor::paint(cx, id);
	}

	/// Its heading, spread out and centred on the background's band.
	pub fn draw_heading(cx: &mut UiCx<'_>, id: WindowId) {
		let font = font_get(cx, 0x18, 0);
		set_font(cx, id, font);
		set_style(cx, id, 0x80000000);
		clear_temp(cx);
		let heading = label(cx, id, TradeLabel::heading);
		append(cx, heading.view());
		let mut rect = UiRect {
			left: 0xf7,
			top: 0x15,
			right: 0x309,
			bottom: 0x2f,
		};
		text_spread(cx.es.temp_str.data_mut(), 0x104, 0x20, 2);
		let back = background(cx);
		let w = surface_width(cx, back);
		copy_background(cx, id, 0, 0x15, w, 0x1a);
		let text = temp(cx);
		Surface::draw_text_in_rect(cx, surface(id), &text, &mut rect, text.len() as i32);
	}

	/// The player's goods: their title and their three rows.
	pub fn draw_resources(cx: &mut UiCx<'_>, id: WindowId) {
		small_font(cx, id, 0xc);
		clear_temp(cx);
		let me = me(cx);
		let name = Player::civ_formal_name(&mut cx.rules(), me);
		append(cx, &name);
		append(cx, b" - ");
		let list = label(cx, id, TradeLabel::line_list);
		append(cx, list.view());
		let b = trade(cx, id).received_box;
		draw_temp(cx, id, b.left + 0xf, b.top - 0xf);
		clear_temp(cx);
		TradeAdvisor::draw_received(cx, id);
		TradeAdvisor::draw_spare(cx, id);
		TradeAdvisor::draw_unused(cx, id);
	}

	/// The player's cities on the network, past those scrolled by, nineteen
	/// at most.
	pub fn draw_connected(cx: &mut UiCx<'_>, id: WindowId) {
		let font = font_get(cx, 0xc, 0);
		set_font(cx, id, font);
		set_style(cx, id, 0x80000de5);
		clear_temp(cx);
		let heading = label(cx, id, TradeLabel::connected);
		append(cx, heading.view());
		draw_temp(cx, id, 0x60, 0x151);
		clear_temp(cx);
		let mut skip = trade(cx, id).offset_connected;
		let (mut y, mut shown) = (0x16f, 0);
		for k in 0..=cx.gs.city_list.last {
			let Some(city) = city_at(cx, k) else {
				continue;
			};
			if !mine(cx, city) || !reaches(cx, city) {
				continue;
			}
			if skip != 0 {
				skip -= 1;
				continue;
			}
			if shown > 0x12 {
				return;
			}
			let name = cx.gs.cities[city].name;
			append(cx, name.view());
			fit(cx, id, 0xa0);
			draw_temp(cx, id, 0x60, y);
			y += 0x10;
			shown += 1;
			clear_temp(cx);
		}
	}

	/// The player's cities off the network, past those scrolled by, seven
	/// at most, each with its goods.
	pub fn draw_unconnected(cx: &mut UiCx<'_>, id: WindowId) {
		let mut skip = trade(cx, id).offset_unconnected;
		small_font(cx, id, 0xc);
		clear_temp(cx);
		red_text(cx, id);
		append(cx, b" ");
		let heading = label(cx, id, TradeLabel::unconnected);
		append(cx, heading.view());
		draw_temp(cx, id, 0x123, 0x151);
		text_width(cx, id, &temp(cx));
		clear_temp(cx);
		let mut shown = 0;
		for k in 0..=cx.gs.city_list.last {
			let Some(city) = city_at(cx, k) else {
				continue;
			};
			if !mine(cx, city) || reaches(cx, city) {
				continue;
			}
			if skip != 0 {
				skip -= 1;
				continue;
			}
			if shown < 7 {
				let b = trade(cx, id).city_boxes[shown as usize];
				let name = cx.gs.cities[city].name;
				append(cx, name.view());
				fit(cx, id, 0x50);
				draw_temp(cx, id, b.left + 0xf, b.top + 0x11);
				clear_temp(cx);
				TradeAdvisor::draw_city_goods(cx, id, &b, Some(city));
			}
			shown += 1;
		}
	}

	/// The civilizations, past those scrolled by, eight boxes at most:
	/// those it trades with, those it has a route to, and those without one
	/// under their heading.
	pub fn draw_civs(cx: &mut UiCx<'_>, id: WindowId) {
		let mut skip = trade(cx, id).offset_civs;
		trade_mut(cx, id).civ_ids = [-1; 35];
		small_font(cx, id, 0xc);
		clear_temp(cx);
		let partners = count_trades(cx);
		let routes = TradeAdvisor::count_routed(cx, id);
		let none = TradeAdvisor::count_no_route(cx, id);
		let label_at = |cx: &mut UiCx<'_>, text: TradeLabel, n: usize| {
			let b = trade(cx, id).civ_boxes[n];
			let line = label(cx, id, text);
			append(cx, line.view());
			draw_temp(cx, id, b.left + 10, b.top + 0x11);
		};
		if partners == 0 && routes == 0 && none == 0 {
			label_at(cx, TradeLabel::no_partners, 0);
			clear_temp(cx);
		}
		let mut n = 0usize;
		if partners > 0 || routes > 0 {
			if skip == 0 {
				red_text(cx, id);
				label_at(cx, TradeLabel::trading, 0);
				n = 1;
				set_style(cx, id, 0x80000000);
			} else {
				skip -= 1;
			}
		}
		// A civilization listed: one the player has met, or any in debug mode.
		#[derive(Clone, Copy)]
		enum Pass {
			Trades,
			Routed,
			Unrouted,
		}
		let pass = |cx: &mut UiCx<'_>, which: Pass, n: &mut usize, skip: &mut i32| {
			for p in others(cx) {
				if !listed(cx, p) {
					continue;
				}
				if *n >= 8 {
					continue;
				}
				let wanted = match which {
					Pass::Trades => trades(cx, p),
					Pass::Routed => routed(cx, p) && !trades(cx, p),
					Pass::Unrouted => !routed(cx, p),
				};
				if !wanted {
					continue;
				}
				if *skip != 0 {
					*skip -= 1;
					continue;
				}
				let b = trade(cx, id).civ_boxes[*n];
				TradeAdvisor::draw_civ(cx, id, &b, p);
				trade_mut(cx, id).civ_ids[*n] = p;
				*n += 1;
			}
		};
		pass(cx, Pass::Trades, &mut n, &mut skip);
		pass(cx, Pass::Routed, &mut n, &mut skip);
		if n < 8 && none > 0 {
			red_text(cx, id);
			label_at(cx, TradeLabel::no_route_heading, n);
			n += 1;
			set_style(cx, id, 0x80000000);
		}
		pass(cx, Pass::Unrouted, &mut n, &mut skip);
	}

	/// The goods it receives: a tip of the city whose tile gives each, or
	/// the good's Civilopedia entry where `pressed` (0x005adb20).
	pub fn explain_received(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: i32,
		y: i32,
		pressed: bool,
	) -> bool {
		let me = me(cx);
		let mut used = vec![0u8; goods(cx).max(0) as usize];
		let capital = city_at(cx, player(cx.gs, me as u32).capital);
		let b = trade(cx, id).received_box;
		let left = b.left;
		let (mut row, mut total) = (left + 0x46, 0);
		for g in 0..goods(cx) {
			if !player_mut(cx.gs, me as u32).uses_received_resource(g) {
				continue;
			}
			used[g as usize] = 1;
			let spare = spare_count(cx, me, g);
			total += 1 + spare;
		}
		let step = icon_step(total, b.right - left, 0x46);
		// The distance of the city nearest the tile, kept from one tile to the
		// next until a row passes.
		let mut nearest = 0x5f5e0ff;
		for g in 0..goods(cx) {
			if used[g as usize] == 0 {
				continue;
			}
			let mut offers = Player::count_resource_offers(cx.gs, me, g);
			// The player's tiles of the good on the trade network: each past
			// those it offers away is a row of the city nearest it.
			let tile_count = u32::from(cx.gs.scenario.map.tile_count);
			for i in 0..tile_count {
				let t = cx.gs.scenario.map.tile(cx.gs, i as i32);
				let tile = &cx.gs.tiles[t];
				let owner = if tile.has_colony() {
					tile.building_owner(cx.gs) as u32
				} else {
					u32::from(tile.get_territory()) & 0xff
				};
				if owner == 0 || owner != me as u32 || tile.connected_city[owner as usize] == -1 {
					continue;
				}
				let good = tile.resource_visible_to(cx.gs, owner as i32);
				if good == -1
					|| good >= goods(cx)
					|| !scenario::resource(cx.gs, good).is_tradable()
					|| good != g
				{
					continue;
				}
				let (tx, ty) = tile_place(cx, i);
				// A player without a capital has no tile connected to it,
				// where the original reads the null capital.
				let Some(capital) = capital else {
					continue;
				};
				if !TradeNet::tile_connected(cx.gs, capital, tx as i32, ty as i32) {
					continue;
				}
				if offers != 0 {
					offers -= 1;
					continue;
				}
				let mut city = None;
				for k in 0..=cx.gs.city_list.last {
					let Some(at) = city_at(cx, k) else {
						continue;
					};
					if !mine(cx, at) {
						continue;
					}
					let c = &cx.gs.cities[at];
					let dx = tx as i32 - i32::from(c.x);
					let dy = ty as i32 - i32::from(c.y);
					if dy * dy + dx * dx < nearest {
						city = Some(at);
						nearest = dy * dy + dx * dx;
					}
				}
				if let Some(city) = city
					&& x > row
					&& x < row + step - 5
				{
					if pressed {
						open_resource(cx, g);
						return true;
					}
					if trade(cx, id).hover[1] != row {
						show_tip(cx, id, 1, row, x, y, |cx| {
							let tip = label(cx, id, TradeLabel::received_city_tip);
							let name = cx.gs.cities[city].name;
							sprintf(
								str_two_texts.get(),
								&[Arg::Text(Some(tip.view())), Arg::Text(Some(name.view()))],
							)
						});
						city_cursor(cx, id);
						pointer_sound(cx);
					}
					return true;
				}
				row += step;
				nearest = 0x98967f;
			}
		}
		false
	}

	/// The goods it has to spare: a tip of the civilization that buys each
	/// copy, or the good's Civilopedia entry where `pressed` (0x005ae060).
	pub fn explain_spare(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, pressed: bool) -> bool {
		let me = me(cx);
		let count = |cx: &UiCx<'_>, g: i32| Player::count_resource_spare(cx.gs, me, g);
		let mut spare = vec![0u8; goods(cx).max(0) as usize];
		let b = trade(cx, id).spare_box;
		let left = b.left;
		let (mut row, mut total) = (left + 0x46, 0);
		for g in 0..goods(cx) {
			if count(cx, g) == 0 {
				continue;
			}
			spare[g as usize] = 1;
			total += count(cx, g);
		}
		let step = icon_step(total, b.right - left, 0x46);
		for g in 0..goods(cx) {
			if spare[g as usize] == 0 {
				continue;
			}
			// Each copy to spare a row; over one, the first other in the game
			// that buys the good of the player (a deal's item of kind 5 or 6)
			// and not yet passed in the row.
			let mut passed = [false; 32];
			let mut k = 0;
			while k < count(cx, g) {
				for q in 1..32 {
					if !in_game(cx, q) || q == me {
						continue;
					}
					if !Player::trades_resource_with(cx.gs, q, me) {
						continue;
					}
					for item in deal_items(cx, q, me) {
						let kind = item[0];
						if (kind != 5 && kind != 6) || item[1] != g {
							continue;
						}
						if !passed[q as usize] && x > row && x < row + step - 5 {
							if pressed {
								open_resource(cx, g);
							}
							if trade(cx, id).hover[2] != row {
								show_tip(cx, id, 2, row, x, y, |cx| {
									let tip = label(cx, id, TradeLabel::resource_and_civ_tip);
									let good = scenario::resource(cx.gs, g).name;
									let name = Player::civ_formal_name(&mut cx.rules(), q);
									sprintf(
										str_good_and_civ.get(),
										&[
											Arg::Text(Some(tip.view())),
											Arg::Text(Some(good.view())),
											Arg::Text(Some(&name)),
										],
									)
								});
								pointer_sound(cx);
							}
							city_cursor(cx, id);
							return true;
						}
						passed[q as usize] = true;
					}
				}
				row += step;
				k += 1;
			}
		}
		false
	}

	/// The goods it offers away: a tip of the civilization it sells each
	/// to, or the good's Civilopedia entry where `pressed` (0x005ae460).
	pub fn explain_unused(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, pressed: bool) -> bool {
		let me = me(cx);
		let count = |cx: &UiCx<'_>, g: i32| Player::count_resource_offers(cx.gs, me, g);
		let mut offered = vec![0u8; goods(cx).max(0) as usize];
		let b = trade(cx, id).unused_box;
		let left = b.left;
		let (mut row, mut total) = (left + 0x46, 0);
		for g in 0..goods(cx) {
			if count(cx, g) == 0 {
				continue;
			}
			offered[g as usize] = 1;
			total += count(cx, g);
		}
		let step = icon_step(total, b.right - left, 0x46);
		for g in 0..goods(cx) {
			if offered[g as usize] == 0 {
				continue;
			}
			// Each offer a row; over one, the first other in the game that the
			// player sells the good to (its deal's item of kind 5 or 6) not
			// yet passed, where as many as the row's number are passed in
			// turn.
			let mut passed = [false; 32];
			let mut k = 0;
			while k < count(cx, g) {
				k += 1;
				let mut left_to_pass = k;
				for q in 1..32 {
					if !in_game(cx, q) || q == me {
						continue;
					}
					if !Player::trades_resource_with(cx.gs, me, q) {
						continue;
					}
					for item in deal_items(cx, me, q) {
						let kind = item[0];
						if (kind != 5 && kind != 6) || item[1] != g {
							continue;
						}
						if !passed[q as usize] && x > row && x < row + step - 5 {
							if pressed {
								open_resource(cx, g);
							}
							if trade(cx, id).hover[3] != row {
								show_tip(cx, id, 3, row, x, y, |cx| {
									let good = scenario::resource(cx.gs, g).name;
									let separator = label(cx, id, TradeLabel::location_separator);
									let name = Player::civ_formal_name(&mut cx.rules(), q);
									sprintf(
										str_three_texts.get(),
										&[
											Arg::Text(Some(good.view())),
											Arg::Text(Some(separator.view())),
											Arg::Text(Some(&name)),
										],
									)
								});
								pointer_sound(cx);
							}
							city_cursor(cx, id);
							return true;
						}
						if left_to_pass != 0 {
							left_to_pass -= 1;
							passed[q as usize] = true;
						}
					}
				}
				row += step;
			}
		}
		false
	}

	/// A city off the network: why, by the landmasses, or the trade's
	/// Civilopedia entry where `pressed` (0x005ae8a0).
	pub fn explain_city(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, pressed: bool) -> bool {
		// The rows of the player's cities off the network, past those
		// scrolled by, 0x2c apart: a row's top and its line's bottom.
		let mut skip = trade(cx, id).offset_unconnected;
		let first = trade(cx, id).city_boxes[0];
		let (mut top, mut bottom) = (first.top + 5, first.top + 0x25);
		for k in 0..=cx.gs.city_list.last {
			let Some(city) = city_at(cx, k) else {
				continue;
			};
			if !mine(cx, city) || reaches(cx, city) {
				continue;
			}
			if skip != 0 {
				skip -= 1;
				continue;
			}
			if y <= bottom - 0x16 || y >= bottom {
				top += 0x2c;
				bottom += 0x2c;
				continue;
			}
			// Whether it is on its capital's landmass.
			let shared = shares_capital_landmass(cx, city);
			if pressed {
				tooltip_hide(cx);
				let civilopedia = cx.ui.civilopedia.id;
				Civilopedia::open_entry(cx, civilopedia, str_gcon_trade.get(), 1);
				return true;
			}
			let text = {
				let tip = label(cx, id, TradeLabel::no_route_tip);
				let landmass = label(
					cx,
					id,
					if shared {
						TradeLabel::same_landmass
					} else {
						TradeLabel::different_landmass
					},
				);
				let separator = label(cx, id, TradeLabel::location_separator);
				let name = cx.gs.cities[city].name;
				sprintf(
					str_four_texts.get(),
					&[
						Arg::Text(Some(tip.view())),
						Arg::Text(Some(landmass.view())),
						Arg::Text(Some(separator.view())),
						Arg::Text(Some(name.view())),
					],
				)
			};
			if trade(cx, id).hover[4] != top {
				show_tip(cx, id, 4, top, x, y, |_| text);
				pointer_sound(cx);
			}
			city_cursor(cx, id);
			return true;
		}
		false
	}

	/// A civilization's box: why there is no route to it, or the goods it
	/// can sell the player, each a tip or its Civilopedia entry where
	/// `pressed` (0x005aeb80).
	pub fn explain_civ(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, pressed: bool) -> bool {
		let me = me(cx);
		// The box under the pointer of the eight, or -1, and who it shows
		// (from the list's first, or past those scrolled by).
		let k = (0..8)
			.find(|&k| inside(&trade(cx, id).civ_boxes[k], x, y))
			.map_or(-1, |k| k as i32);
		let civ = |cx: &UiCx<'_>, k: i32| trade(cx, id).civ_ids[k as usize];
		let over = if k == -1 { -1 } else { civ(cx, k) };
		if over != trade(cx, id).hover[0] {
			trade_mut(cx, id).hover[0] = over;
			if over != -1 && feedback_on(cx.es) != 0 {
				feedback_play(str_mouseoverdoubleclick.get());
			}
		}
		if k != -1 && over > 0 && !routed(cx, over) {
			// Why there is no route: a war, an embargo either way, or the two
			// capitals' landmasses.
			let Some(theirs) = city_at(cx, player(cx.gs, over as u32).capital) else {
				return true;
			};
			let arrow = |cx: &mut UiCx<'_>| {
				Window::set_cursor(cx, id, 0x7f00);
				trade_mut(cx, id).cursor_set = 0;
			};
			let text = if player(cx.gs, me as u32).at_war[over as usize] != 0 {
				let tip = label(cx, id, TradeLabel::war_tip);
				let noun = Player::civ_noun(&mut cx.rules(), over);
				let text = sprintf(
					str_two_texts_exclaimed.get(),
					&[Arg::Text(Some(tip.view())), Arg::Text(Some(&noun))],
				);
				arrow(cx);
				text
			} else if player(cx.gs, me as u32).embargoes[over as usize] != 0 {
				let tip = label(cx, id, TradeLabel::our_embargo_tip);
				let noun = Player::civ_noun(&mut cx.rules(), over);
				let text = sprintf(
					str_two_texts.get(),
					&[Arg::Text(Some(tip.view())), Arg::Text(Some(&noun))],
				);
				arrow(cx);
				text
			} else if player(cx.gs, over as u32).embargoes[me as usize] != 0 {
				let noun = Player::civ_noun(&mut cx.rules(), over);
				let tip = label(cx, id, TradeLabel::their_embargo_tip);
				let text = sprintf(
					str_two_texts.get(),
					&[Arg::Text(Some(&noun)), Arg::Text(Some(tip.view()))],
				);
				arrow(cx);
				text
			} else {
				let shared = shares_capital_landmass(cx, theirs);
				if pressed {
					tooltip_hide(cx);
					let civilopedia = cx.ui.civilopedia.id;
					Civilopedia::open_entry(cx, civilopedia, str_gcon_trade.get(), 1);
					return true;
				}
				let tip = label(cx, id, TradeLabel::no_route_tip);
				let landmass = label(
					cx,
					id,
					if shared {
						TradeLabel::same_landmass
					} else {
						TradeLabel::different_landmass
					},
				);
				let separator = label(cx, id, TradeLabel::location_separator);
				let name = cx.gs.cities[theirs].name;
				let text = sprintf(
					str_four_texts.get(),
					&[
						Arg::Text(Some(tip.view())),
						Arg::Text(Some(landmass.view())),
						Arg::Text(Some(separator.view())),
						Arg::Text(Some(name.view())),
					],
				);
				city_cursor(cx, id);
				text
			};
			if trade(cx, id).hover[6] == over || pressed {
				return true;
			}
			show_tip(cx, id, 6, over, x, y, |_| text);
			return true;
		}
		// One with a route: the goods it can sell the player, an icon's step
		// along.
		if k == -1 {
			return false;
		}
		let other = civ(cx, k + trade(cx, id).offset_civs);
		if other == -1 || !routed(cx, other) {
			return false;
		}
		let sells = |cx: &UiCx<'_>, g: i32| Player::can_export(cx.gs, other, me, g, true, 1, true);
		let first = trade(cx, id).civ_boxes[0];
		let left = first.left;
		let mut total = 0;
		for g in 0..goods(cx) {
			total += i32::from(sells(cx, g));
		}
		let step = icon_step(total, first.right - left, 0x5a);
		let mut row = left + 0x5a;
		for g in 0..goods(cx) {
			if !sells(cx, g) {
				continue;
			}
			if x > row && x < row + step && trade(cx, id).hover[5] != row {
				if pressed {
					open_resource(cx, g);
					return true;
				}
				let tip = label(cx, id, TradeLabel::resource_and_civ_tip);
				let good = scenario::resource(cx.gs, g).name;
				let name = Player::civ_formal_name(&mut cx.rules(), other);
				let text = sprintf(
					str_good_and_civ.get(),
					&[
						Arg::Text(Some(tip.view())),
						Arg::Text(Some(good.view())),
						Arg::Text(Some(&name)),
					],
				);
				show_tip(cx, id, 5, row, x, y, |_| text);
				city_cursor(cx, id);
			}
			row += step;
		}
		true
	}

	/// A left click: the word box's, then the areas under it explained.
	pub fn click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		Advisor::word_box_click(cx, id, x, y);
		explain(cx, id, x, y, 0);
	}

	/// A right click: the areas under it opened in the Civilopedia.
	pub fn right_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		explain(cx, id, x, y, 1);
	}

	/// The goods it receives: each copy's icon, shadowed and then over the
	/// shadows.
	pub fn draw_received(cx: &mut UiCx<'_>, id: WindowId) {
		let me = me(cx);
		let b = trade(cx, id).received_box;
		let left = b.left;
		let heading = label(cx, id, TradeLabel::received);
		append(cx, heading.view());
		draw_temp(cx, id, left + 0xf, b.top + 0x1d);
		clear_temp(cx);
		let top = b.top + 10;
		let used =
			|cx: &mut UiCx<'_>, g: i32| player_mut(cx.gs, me as u32).uses_received_resource(g);
		let total = sum_goods(cx, |cx, g| {
			if used(cx, g) {
				1 + spare_count(cx, me, g)
			} else {
				0
			}
		});
		let step = icon_step(total, b.right - left, 0x46);
		let mut x = left + 0x37;
		sum_goods(cx, |cx, g| {
			if used(cx, g) {
				for _ in 0..spare_count(cx, me, g) + 1 {
					draw_shadow(cx, id, g, x, top);
					x += step;
				}
			}
			0
		});
		x = left + 0x37;
		sum_goods(cx, |cx, g| {
			if used(cx, g) {
				for _ in 0..spare_count(cx, me, g) + 1 {
					draw_icon(cx, id, g, x, top);
					draw_shadow(cx, id, g, x, top);
					x += step;
				}
			}
			0
		});
	}

	/// The goods it has to spare.
	pub fn draw_spare(cx: &mut UiCx<'_>, id: WindowId) {
		let b = trade(cx, id).spare_box;
		draw_counted(
			cx,
			id,
			b,
			TradeLabel::spare,
			0x19,
			Player::count_resource_spare,
		);
	}

	/// The goods it offers away.
	pub fn draw_unused(cx: &mut UiCx<'_>, id: WindowId) {
		let b = trade(cx, id).unused_box;
		draw_counted(
			cx,
			id,
			b,
			TradeLabel::unused,
			0x14,
			Player::count_resource_offers,
		);
	}

	/// A city's goods in its box: each that it has, shadowed and then over
	/// the shadows.
	pub fn draw_city_goods(cx: &mut UiCx<'_>, id: WindowId, b: &UiRect, city: Option<CityRef>) {
		let Some(city) = city else {
			return;
		};
		let has = |cx: &mut UiCx<'_>, g: i32| City::has_resource(cx.gs, city, g);
		let (left, top) = (b.left, b.top - 4);
		let total = sum_goods(cx, |cx, g| i32::from(has(cx, g)));
		let step = icon_step(total, b.right - left, 0x5a);
		let mut x = left + 0x5a;
		sum_goods(cx, |cx, g| {
			if has(cx, g) {
				draw_shadow(cx, id, g, x, top);
				x += step;
			}
			0
		});
		x = left + 0x5a;
		sum_goods(cx, |cx, g| {
			if has(cx, g) {
				draw_icon(cx, id, g, x, top);
				x += step;
			}
			0
		});
	}

	/// A civilization's box: its name and the goods it can sell the player.
	pub fn draw_civ(cx: &mut UiCx<'_>, id: WindowId, b: &UiRect, other: i32) {
		let me = me(cx);
		let font = font_get(cx, 0xc, 0);
		set_style(cx, id, 0x80000000);
		clear_temp(cx);
		let name = Player::civ_formal_name(&mut cx.rules(), other);
		append(cx, &name);
		fit(cx, id, 0x50);
		let (left, up) = (b.left, b.top);
		let text = temp(cx);
		Surface::draw_text_at(
			cx,
			surface(id),
			font,
			&text,
			(left + 10) as u32,
			(up + 0x11) as u32,
			text.len() as i32,
		);
		clear_temp(cx);
		let sells = |cx: &UiCx<'_>, g: i32| Player::can_export(cx.gs, other, me, g, true, 1, true);
		let total = sum_goods(cx, |cx, g| i32::from(sells(cx, g)));
		let step = icon_step(total, b.right - left, 0x5a);
		let mut x = left + 0x5a;
		sum_goods(cx, |cx, g| {
			if sells(cx, g) {
				draw_shadow(cx, id, g, x, up - 7);
				x += step;
			}
			0
		});
		x = left + 0x5a;
		sum_goods(cx, |cx, g| {
			if sells(cx, g) {
				draw_icon(cx, id, g, x, up - 7);
				x += step;
			}
			0
		});
	}

	/// The mouse's move: the word box's, the areas under it explained (their
	/// rows forgotten where none says anything), the tabs lit; the tip hidden
	/// and the arrow back where neither.
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		Advisor::word_box_move(cx, id, x, y);
		let said = explain(cx, id, x, y, 0);
		if !said {
			trade_mut(cx, id).hover = [-1; 7];
		}
		let advisors = cx.ui.advisors.id;
		let taken = AdvisorsForm::hover_tabs(cx, advisors, x, y);
		if taken || said {
			return;
		}
		tooltip_hide(cx);
		if trade(cx, id).cursor_set == 0 {
			return;
		}
		Window::set_cursor(cx, id, 0x7f00);
		trade_mut(cx, id).cursor_set = 0;
	}

	/// A scroll bar moved: its list's place.
	pub fn scrolled(cx: &mut UiCx<'_>, id: WindowId, which: i32, position: i32) {
		let t = trade_mut(cx, id);
		match which {
			0 => t.offset_civs = position,
			1 => t.offset_unconnected = position,
			2 => t.offset_connected = position,
			_ => {}
		}
		dispatch::refresh(cx, id);
	}

	/// A double click on a civilization's box: the diplomacy screen with it,
	/// the advisors closed meanwhile.
	pub fn double_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let over = |cx: &UiCx<'_>, k: usize| inside(&trade(cx, id).civ_boxes[k], x, y);
		let first = |cx: &UiCx<'_>| {
			(0..8)
				.find(|&k| over(cx, k))
				.map_or(-1, |k| trade(cx, id).civ_ids[k])
		};
		for k in 0..8 {
			if !over(cx, k) {
				continue;
			}
			let diplomacy = cx.ui.diplomacy_form.id;
			if first(cx) == -1 || cx.ui.windows.part::<DiplomacyForm>(diplomacy).is_open != 0 {
				continue;
			}
			trade_mut(cx, id).busy = 1;
			let parent = cx
				.ui
				.windows
				.window(id)
				.parent
				.expect("the trade advisor is the advisors' form's");
			dispatch::close(cx, parent);
			let civ = first(cx);
			DiplomacyForm::do_diplomacy(cx, diplomacy, -1, 0, civ, 1, 0, 0, None, None);
			trade_mut(cx, id).busy = 0;
		}
	}

	/// The mouse's wheel over a list: the list scrolled a line, within it.
	pub fn wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) {
		tooltip_hide(cx);
		let d = match delta {
			d if d > 0 => -1,
			d if d < 0 => 1,
			_ => 0,
		};
		if y > 0x299 || y < 0x157 {
			return;
		}
		if (0..=0xf4).contains(&x) {
			let count = count_cities(cx, true);
			let to = trade(cx, id).offset_connected + d;
			if to < 0 || to > count - 0x13 {
				return;
			}
			trade_mut(cx, id).offset_connected = to;
			dispatch::refresh(cx, id);
		} else if (0x100..=0x216).contains(&x) {
			// The count is of the cities on the network here too, and the
			// limit tests where the list was.
			let count = count_cities(cx, true);
			let now = trade(cx, id).offset_unconnected;
			if now + d < 0 || now > count - 7 {
				return;
			}
			trade_mut(cx, id).offset_unconnected = now + d;
			dispatch::refresh(cx, id);
		} else if (0x22c..=0x3c0).contains(&x) {
			if trade(cx, id).offset_civs + d < 0 {
				return;
			}
			let routes = |cx: &mut UiCx<'_>| TradeAdvisor::count_routed(cx, id);
			let none = |cx: &mut UiCx<'_>| TradeAdvisor::count_no_route(cx, id);
			let a = if routes(cx) < 1 { routes(cx) } else { 1 };
			let b = if none(cx) < 1 { none(cx) } else { 1 };
			let partners = count_trades(cx);
			let to = trade(cx, id).offset_civs + d;
			let n = none(cx);
			let r = routes(cx);
			if to > b + a + n + partners + r - 7 {
				return;
			}
			trade_mut(cx, id).offset_civs = to;
			dispatch::refresh(cx, id);
		}
	}

	/// `uint32_t frame_extent()`, slot 0x174: whether it is opening
	/// diplomacy.
	pub fn frame_extent(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		u32::from(trade(cx, id).busy)
	}

	/// The screen's vtables, as its constructor and destructor write them.
	fn set_class(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(trade_advisor_vtable);
		cx.ui.windows.part_mut::<Form>(id).surface.surface_vtable = SurfaceClass {
			vtable: civ3_base::vtable!(trade_advisor_part_vtable),
			owner_window: Some(id),
		};
	}

	/// Its constructor: the advisors' base, a button (0x22e8), its regions'
	/// table (0x2b2c) and three scroll bars, and its vtables; the six dwords
	/// at 0x22c8 none.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Advisor::construct(cx, id);
		TradeAdvisor::set_class(cx, id);
		let (close, bars) = {
			let t = trade(cx, id);
			(
				t.close.id,
				[t.scroll_connected.id, t.scroll_civs.id, t.scroll_cities.id],
			)
		};
		Button::construct(cx, close);
		let graphics = cx.es.window_graphics();
		cx.engine(|calls, ui| {
			ui.windows.part_mut::<TradeAdvisor>(id).regions = RegionMap::new(graphics, calls);
		});
		for bar in bars {
			ScrollBar::construct(cx, bar);
		}
		for k in 1..7 {
			trade_mut(cx, id).hover[k] = -1;
		}
	}

	/// Its destructor, its members': its scroll bars, its regions' table and
	/// its button, then the advisors' base.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		TradeAdvisor::set_class(cx, id);
		let (close, bars) = {
			let t = trade(cx, id);
			(
				t.close.id,
				[t.scroll_connected.id, t.scroll_civs.id, t.scroll_cities.id],
			)
		};
		for &bar in bars.iter().rev() {
			ScrollBar::destruct(cx, bar);
		}
		let graphics = cx.es.window_graphics();
		cx.engine(|calls, ui| {
			ui.windows
				.part_mut::<TradeAdvisor>(id)
				.regions
				.destruct(graphics, calls);
		});
		Button::destruct(cx, close);
		Advisor::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: its destructor, and its
	/// storage freed for flag 1.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		TradeAdvisor::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same through its surface's
	/// vtable.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		TradeAdvisor::delete_instance(cx, id, flags);
	}

	// The trade advisor's words' parameters (AdvisorWords::trade_advice):
	// each counts what it speaks of, and of those names the one that rand
	// picks (among the count's low 16 bits). Their `this` is the trade
	// advisor, which they do not read.

	/// TRADEADVICEMORE's good (0x005af690): one the screen player has
	/// (players::imports_resource) and none of to spare. Whether there is
	/// one.
	pub fn more_advice(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		let _ = id;
		let goods = goods(cx);
		let wanted = |cx: &mut UiCx<'_>, g: i32| {
			let me = me(cx);
			Player::imports_resource(cx.gs, me, g) && spare_count(cx, me, g) == 0
		};
		let mut count = 0u32;
		for g in 0..goods {
			if wanted(cx, g) {
				count += 1;
			}
		}
		if count == 0 {
			return false;
		}
		let mut k = pick(cx, count);
		for g in 0..goods {
			if !wanted(cx, g) {
				continue;
			}
			if k == 0 {
				let name = scenario::resource(cx.gs, g).name;
				text_param_string(cx.es, 0, name.view(), -1, -1);
				return true;
			}
			k -= 1;
		}
		true
	}

	/// TRADEADVICEROUTE's civilization (0x005af7b0): one played by a person,
	/// in the game and in contact, that the screen player has no trade route
	/// to. The pick walks the players from 1, the count from 0, as the
	/// original's two loops do. Whether there is one.
	pub fn route_advice(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		let _ = id;
		let candidate = |cx: &mut UiCx<'_>, j: i32| {
			let bit = 1u32 << (player(cx.gs, j as u32).id as u32 & 31);
			let me = me(cx);
			let game = &cx.gs.game;
			if game.human_players & bit == 0 || j == me || game.player_bits & bit == 0 {
				return false;
			}
			if player(cx.gs, me as u32).contact[j as usize] & Player::has_contact == 0 {
				return false;
			}
			!Player::trade_route_to(cx.gs, me, j, true)
		};
		let mut count = 0u32;
		for j in 0..32 {
			if candidate(cx, j) {
				count += 1;
			}
		}
		if count == 0 {
			return false;
		}
		let mut k = pick(cx, count);
		for j in 1..32 {
			if !candidate(cx, j) {
				continue;
			}
			if k == 0 {
				let noun = Player::civ_noun(&mut cx.rules(), j);
				text_param_string(cx.es, 0, &noun, -1, -1);
				return true;
			}
			k -= 1;
		}
		true
	}

	/// TRADEADVICEEMBARGO's two civilizations (0x005af920): one the screen
	/// player is at war with (its formal name the second parameter) and one
	/// it may sign an embargo with that one against
	/// (players::can_sign_embargo, its noun the first), both played by
	/// people and in the game. Whether there is such a pair.
	pub fn embargo_advice(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		let _ = id;
		let me = me(cx);
		let enemy = |cx: &UiCx<'_>, i: i32| {
			i != me && human_in_game(cx, i) && player(cx.gs, me as u32).at_war[i as usize] != 0
		};
		let partner = |cx: &UiCx<'_>, i: i32, j: i32| {
			i != j
				&& j != me
				&& human_in_game(cx, j)
				&& Player::can_sign_embargo(cx.gs, me, i, j, false)
		};
		let mut count = 0u32;
		for i in 0..32 {
			if enemy(cx, i) {
				for j in 0..32 {
					if partner(cx, i, j) {
						count += 1;
					}
				}
			}
		}
		if count == 0 {
			return false;
		}
		let mut k = pick(cx, count);
		for i in 0..32 {
			if !enemy(cx, i) {
				continue;
			}
			for j in 0..32 {
				if !partner(cx, i, j) {
					continue;
				}
				if k == 0 {
					let noun = Player::civ_noun(&mut cx.rules(), j);
					text_param_string(cx.es, 0, &noun, -1, -1);
					let name = Player::civ_formal_name(&mut cx.rules(), i);
					text_param_string(cx.es, 1, &name, -1, -1);
					return true;
				}
				k -= 1;
			}
		}
		true
	}

	/// TRADEADVICEWEHAVENOTHING's condition (0x005afb80): the screen player
	/// has none of the goods.
	pub fn has_nothing(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		let _ = id;
		let mut none = true;
		for g in 0..goods(cx) {
			let me = me(cx);
			if Player::imports_resource(cx.gs, me, g) {
				none = false;
			}
		}
		none
	}

	/// The copies of a good `from` has to spare for `to` (0x005afcd0): its
	/// spare count, where it has the good and may export it to the other.
	pub fn net_resource_amount(
		cx: &mut UiCx<'_>,
		id: WindowId,
		good: i32,
		from: i32,
		to: i32,
	) -> u32 {
		let _ = id;
		if !Player::imports_resource(cx.gs, from, good) {
			return 0;
		}
		if !Player::can_export(cx.gs, from, to, good, true, 1, true) {
			return 0;
		}
		spare_count(cx, from, good) as u32
	}
}

/// The spare and the unused goods' lists: the label, then a count of each,
/// the second pass from the received box's left, as the original has it.
fn draw_counted(
	cx: &mut UiCx<'_>,
	id: WindowId,
	b: UiRect,
	text: TradeLabel,
	label_y: i32,
	counter: fn(&civ3_game::state::GameState, i32, i32) -> i32,
) {
	let me = me(cx);
	let (left, up) = (b.left, b.top);
	let heading = label(cx, id, text);
	append(cx, heading.view());
	draw_temp(cx, id, left + 0xf, up + label_y);
	clear_temp(cx);
	let top = up + 5;
	let count = |cx: &mut UiCx<'_>, g: i32| counter(cx.gs, me, g);
	let total = sum_goods(cx, count);
	let step = icon_step(total, b.right - left, 0x46);
	let mut x = left + 0x37;
	sum_goods(cx, |cx, g| {
		let mut k = count(cx, g);
		while k > 0 {
			draw_shadow(cx, id, g, x, top);
			k -= 1;
			x += step;
		}
		0
	});
	x = trade(cx, id).received_box.left + 0x37;
	sum_goods(cx, |cx, g| {
		let mut k = count(cx, g);
		while k > 0 {
			draw_icon(cx, id, g, x, top);
			k -= 1;
			x += step;
		}
		0
	});
}

/// A player's spare copies of a good.
fn spare_count(cx: &UiCx<'_>, p: i32, good: i32) -> i32 {
	let spare = player(cx.gs, p as u32)
		.spare_resources
		.as_deref()
		.expect("a player's spare goods are made with the scenario's goods");
	i32::from(spare[good as usize])
}

/// Of `count` things, the one that rand picks (among the count's low 16
/// bits).
fn pick(cx: &mut UiCx<'_>, count: u32) -> u32 {
	let n = count & 0xffff;
	if n == 0 {
		return 0;
	}
	(cx.es.rand.rand() as i32 % n as i32) as u32 & 0xffff
}

/// Whether a player is in the game and played by a person.
fn human_in_game(cx: &UiCx<'_>, p: i32) -> bool {
	let game = &cx.gs.game;
	let bit = 1u32 << (player(cx.gs, p as u32).id as u32 & 31);
	game.player_bits & bit != 0 && game.human_players & bit != 0
}
