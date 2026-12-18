mod accent;
use super::*;
pub(crate) use accent::{accent, watch_accent};
pub(crate) mod assets;
pub(crate) mod book;
pub(crate) mod find;
use find::rank;
pub(crate) mod help;
mod home;
pub(crate) mod import;
pub(crate) mod menu;
mod options;
mod properties;
pub(crate) mod scrollbar;
use scrollbar::scrollbar;
mod text_menu;
pub(crate) mod tools;
use gpui::{MouseButton, Stateful, img, rgba};

pub const TEXT: u32 = 0xeff1f3;
const MUTED: u32 = 0xaebac6;
const DISABLED: u32 = 0x7f8e9d;
pub(super) const OUTLINE: u32 = 0x8190a0;
pub(super) const INPUT: u32 = 0x10171d;
pub(super) const SELECTION: u32 = 0x395981;
const BG: u32 = 0x1b222a;
const BAR: u32 = 0x141b22;
const LINE: u32 = 0x333e48;
const BUTTON: u32 = 0x293540;
const OVER: u32 = 0x354351;
const ACTIVE: u32 = 0x303e4d;
pub(super) const MENU_HEIGHT: f32 = if cfg!(target_os = "macos") { 0. } else { 40. };
const MENU_LEFT: f32 = 7.;
pub(super) const MENUS: [(&str, f32); 7] = [
	("File", 44.),
	("Edit", 46.),
	("View", 52.),
	("Map", 50.),
	("Scenario", 78.),
	("Rules", 55.),
	("Help", 52.),
];
const LAYERS: [(u16, &str); 6] = [
	(TOWNS, "Cities"),
	(UNITS, "Units"),
	(NAMES, "City names"),
	(WORKS, "Improvements"),
	(GOODS, "Resources"),
	(SIGNS, "Map markers"),
];

pub(super) fn next_enabled(
	len: usize,
	start: usize,
	back: bool,
	enabled: impl Fn(usize) -> bool,
) -> Option<usize> {
	(0..len)
		.map(|step| (start + if back { len - step } else { step }) % len)
		.find(|&i| enabled(i))
}

pub use accent::ink;
pub fn dot(c: u32, d: f32) -> Div {
	div()
		.size(px(d))
		.flex_none()
		.rounded_full()
		.bg(rgb(c))
		.border_1()
		.border_color(rgb(OUTLINE))
}
pub fn row() -> Div {
	div().flex().flex_row().items_center()
}
fn selection_marker(cx: &App) -> Div {
	div()
		.absolute()
		.left_0()
		.top(px(4.))
		.bottom(px(4.))
		.w(px(3.))
		.rounded_full()
		.bg(rgb(accent(cx)))
}
fn col() -> Div {
	div().flex().flex_col()
}
fn tab_target<T: Copy + PartialEq>(stops: &[T], active: T, back: bool) -> T {
	let n = stops.len();
	let index = match stops.iter().position(|&s| s == active) {
		Some(i) => (i + if back { n - 1 } else { 1 }) % n,
		None if back => n - 1,
		None => 0,
	};
	stops[index]
}
fn list_target(key: &str, active: usize, n: usize, page: usize) -> Option<usize> {
	let last = n.checked_sub(1)?;
	Some(
		match key {
			"up" => active.saturating_sub(1),
			"down" => active + 1,
			"pageup" => active.saturating_sub(page),
			"pagedown" => active + page,
			"home" => 0,
			"end" => last,
			_ => return None,
		}
		.min(last),
	)
}
trait FocusRing: Styled + Sized {
	fn primary_focus(self, focused: bool) -> Self {
		if !focused {
			return self.border_1().border_color(rgba(0));
		}
		self.border_1().border_color(rgb(BAR)).shadow(vec![
			gpui::BoxShadow::new(px(0.), px(0.), rgb(TEXT).into()).spread_radius(px(2.)),
		])
	}
	fn focus_ring(self, focused: bool, cx: &App) -> Self {
		self.border_1()
			.border_color(if focused { rgb(accent(cx)) } else { rgba(0) })
	}
}
impl<T: Styled> FocusRing for T {}
fn rule() -> Div {
	div().h(px(1.)).bg(rgb(LINE)).flex_none().w_full()
}
fn sep() -> Div {
	div()
		.flex_none()
		.w(px(1.))
		.h(px(19.))
		.mx(px(5.))
		.bg(rgb(LINE))
}
fn shortcut_label(label: &str) -> String {
	if cfg!(target_os = "macos") {
		label
			.replace("Ctrl+Y or Ctrl+Shift+Z", "Cmd+Shift+Z")
			.replace("Ctrl+Y", "Cmd+Shift+Z")
			.replace("Ctrl+Left", "Option+Left")
			.replace("Ctrl+Right", "Option+Right")
			.replace("Ctrl+", "Cmd+")
			.replace("Cmd+Tab", "Ctrl+Tab")
			.replace("Cmd+Shift+Tab", "Ctrl+Shift+Tab")
			.replace("Alt+", "Option+")
	} else {
		label.to_owned()
	}
}

struct Tooltip(String);

impl Render for Tooltip {
	fn render(&mut self, _: &mut Window, _: &mut Context<Self>) -> impl IntoElement {
		div()
			.max_w(px(360.))
			.px(px(9.))
			.py(px(5.))
			.text_size(px(12.))
			.line_height(px(18.))
			.rounded(px(4.))
			.shadow_md()
			.bg(rgb(BAR))
			.border_1()
			.border_color(rgb(OUTLINE))
			.text_color(rgb(TEXT))
			.child(self.0.clone())
	}
}

fn tip(text: impl Into<String>) -> impl Fn(&mut Window, &mut App) -> gpui::AnyView {
	let text = shortcut_label(&text.into());
	move |_, cx| cx.new(|_| Tooltip(text.clone())).into()
}
fn muted(s: impl Into<String>) -> Div {
	div()
		.text_color(rgb(MUTED))
		.text_size(px(12.))
		.child(s.into())
}
fn recent_name(path: &Path) -> String {
	path.file_name()
		.unwrap_or_default()
		.to_string_lossy()
		.into_owned()
}
fn header(name: impl Into<gpui::SharedString>) -> Div {
	div()
		.text_size(px(13.))
		.font_weight(FontWeight::SEMIBOLD)
		.child(name.into())
}
fn dialog_title(label: impl Into<gpui::SharedString>) -> Div {
	header(label).text_size(px(18.)).line_height(px(23.))
}

fn dialog_panel(width: f32) -> Div {
	col()
		.w(px(width))
		.p(px(18.))
		.gap(px(14.))
		.rounded(px(9.))
		.bg(rgb(BG))
		.shadow_lg()
		.border_1()
		.border_color(rgb(LINE))
}

fn button(cx: &Context<Editor>, id: impl Into<String>, action: Action) -> Stateful<Div> {
	control(id).on_click(cx.listener(move |v, _, _, cx| v.act(action, cx)))
}
fn spinner(cx: &Context<Editor>, id: impl Into<String>, step: impl Fn(i32) -> Action) -> Div {
	let id = id.into();
	col()
		.flex_none()
		.gap(px(2.))
		.children([("plus", 1), ("minus", -1)].map(|(name, amount)| {
			button(cx, format!("{id}-{name}"), step(amount))
				.w(px(28.))
				.h(px(18.))
				.px_0()
				.rounded(px(3.))
				.bg(rgb(BAR))
				.child(icon(name, 14., TEXT))
		}))
}
fn help_button(cx: &Context<Editor>) -> Stateful<Div> {
	button(cx, "help", Action::Help)
		.tooltip(tip("Help (F1)"))
		.child("Help")
}
fn dialog_button(
	cx: &Context<Editor>,
	id: &'static str,
	action: Action,
	enabled: bool,
) -> Stateful<Div> {
	if enabled {
		button(cx, id, action).bg(rgb(BUTTON))
	} else {
		button_frame(id).bg(rgb(BAR)).text_color(rgb(DISABLED))
	}
	.min_w(px(78.))
}
fn primary(cx: &Context<Editor>, id: impl Into<String>, action: Action) -> Stateful<Div> {
	let fill = rgb(accent(cx));
	button_frame(id)
		.min_w(px(78.))
		.on_click(cx.listener(move |v, _, _, cx| v.act(action, cx)))
		.bg(fill)
		.text_color(rgb(BAR))
		.hover(|b| b.bg(fill.blend(rgb(BAR).alpha(0.08))))
		.active(|b| b.bg(fill.blend(rgb(BAR).alpha(0.15))))
}

fn dropdown(cx: &Context<Editor>, id: &str, menu: fn(Point<Pixels>) -> Menu) -> Stateful<Div> {
	let origin = Rc::new(Cell::new(Point::default()));
	let at = origin.clone();
	control(id)
		.relative()
		.child(
			gpui::canvas(move |b, _, _| at.set(b.bottom_left()), |_, _, _, _| {})
				.absolute()
				.inset_0(),
		)
		.on_click(cx.listener(move |v, _, _, cx| {
			v.show_menu(menu(origin.get()), None, cx);
		}))
}
fn button_frame(id: impl Into<String>) -> Stateful<Div> {
	row()
		.id(id.into())
		.rounded(px(5.))
		.h(px(30.))
		.px(px(9.))
		.gap(px(6.))
		.justify_center()
		.text_color(rgb(TEXT))
		.whitespace_nowrap()
}
fn control(id: impl Into<String>) -> Stateful<Div> {
	button_frame(id)
		.hover(|b| b.bg(rgb(OVER)))
		.active(|b| b.bg(rgb(BAR)))
}
impl Editor {
	fn navigation_label(&self, action: Action) -> &'static str {
		let has_cities = self
			.view
			.as_ref()
			.and_then(|v| v.world.as_ref())
			.is_none_or(|m| !m.cities.is_empty());
		match (action, has_cities) {
			(Action::Prev, true) => "Previous city",
			(Action::Next, true) => "Next city",
			(Action::Prev, false) => "Previous start or unit",
			(Action::Next, false) => "Next start or unit",
			_ => unreachable!(),
		}
	}
	fn command(&self, cx: &Context<Editor>, id: &'static str, action: Action) -> Stateful<Div> {
		let label: String = match action {
			Action::ZoomIn => "Zoom in (+)".into(),
			Action::ZoomOut => "Zoom out (−)".into(),
			Action::Sidebar => "Show or hide sidebar (Ctrl+B)".into(),
			Action::Locate => "Center on selection".into(),
			Action::Prev => format!("{} (Page Up)", self.navigation_label(action)),
			Action::Next => format!("{} (Page Down)", self.navigation_label(action)),
			Action::Dismiss if matches!(self.popup, Some(Popup::Book | Popup::Properties(_))) => {
				"Close (Ctrl+W)".into()
			}
			Action::Dismiss => "Close (Esc)".into(),
			_ => unreachable!(),
		};
		if !self.enabled(action) {
			return button_frame(id)
				.w(px(30.))
				.px_0()
				.child(icon(id, 16., DISABLED));
		}
		if matches!(action, Action::Dismiss)
			&& matches!(self.popup, Some(Popup::Book | Popup::Properties(_)))
		{
			control(id)
				.on_click(cx.listener(|v, _, _, cx| v.request_close(Intent::CloseDialog, cx)))
		} else {
			button(cx, id, action)
		}
		.w(px(30.))
		.px_0()
		.tooltip(tip(label))
		.child(icon(id, 16., TEXT))
	}
}
pub(super) fn scroll_text(handle: &gpui::ScrollHandle, key: &str) {
	let mut p = handle.offset();
	let bottom = -handle.max_offset().y;
	p.y = match key {
		"home" => px(0.),
		"end" => bottom,
		"up" => (p.y + px(21.)).min(px(0.)),
		"down" => (p.y - px(21.)).max(bottom),
		_ => return scroll_page(handle, key == "pageup"),
	};
	handle.set_offset(p);
}
fn scroll_page(handle: &gpui::ScrollHandle, up: bool) {
	let mut p = handle.offset();
	let step = handle.bounds().size.height - px(36.);
	p.y += if up { step } else { -step };
	p.y = p.y.clamp(-handle.max_offset().y, px(0.));
	handle.set_offset(p);
}

impl Editor {
	fn footer(&self) -> f32 {
		if self.preferences.options.status {
			FOOT
		} else {
			0.
		}
	}
	pub fn show_layers(&self) -> bool {
		self.layers_expanded.unwrap_or(self.camera.height >= 610.)
	}
	pub(super) fn active_bar(&self) -> Option<usize> {
		match self.popup {
			Some(Popup::Menu(menu, _)) if let Menu::Bar(i) = menu.parent_menu() => Some(i),
			_ => None,
		}
	}
	fn roster_button(&self, row: Div, cx: &Context<Self>) -> Div {
		if self
			.view
			.as_ref()
			.is_some_and(|v| roster::needs_expansion(v.document.data()))
		{
			row.child(
				button(cx, "expand-roster", Action::Change(Change::ExpandRoster))
					.text_color(rgb(accent(cx)))
					.child("Expand roster…"),
			)
		} else {
			row
		}
	}
	fn menu_bar(&self, client: bool, cx: &mut Context<Self>) -> Div {
		let mut menu = row()
			.pl(px(MENU_LEFT))
			.pr(px(if client { 4. } else { 16. }))
			.h(px(MENU_HEIGHT))
			.flex_none()
			.bg(rgb(BAR))
			.border_b_1()
			.border_color(rgb(LINE));
		let open = self.active_bar();
		if matches!(self.popup, Some(Popup::Menu(..))) {
			menu = menu.on_any_mouse_down(cx.listener(|v, _, _, cx| v.act(Action::Dismiss, cx)));
		}
		for (i, &(name, width)) in MENUS.iter().enumerate() {
			let active = open == Some(i);
			menu = menu.child(
				row()
					.w(px(width))
					.h_full()
					.justify_center()
					.when(active, |b| b.bg(rgb(OVER)).text_color(rgb(accent(cx))))
					.when(open.is_none(), |b| b.hover(|h| h.bg(rgb(OVER))))
					.on_mouse_down(
						MouseButton::Left,
						cx.listener(move |v, _, _, cx| {
							cx.stop_propagation();
							if v.active_bar() == Some(i) {
								v.act(Action::Dismiss, cx);
							} else {
								v.show_menu(Menu::Bar(i), None, cx);
							}
						}),
					)
					.on_mouse_move(cx.listener(move |v, _, _, cx| {
						if v.active_bar().is_some() {
							v.show_menu(Menu::Bar(i), None, cx);
						}
					}))
					.child(name),
			);
		}
		let title_bar = div().flex_1().h_full().when(client, |b| {
			b.on_mouse_down(MouseButton::Left, |e, window, _| {
				if e.click_count == 2 {
					window.zoom_window();
				} else {
					window.start_window_move();
				}
			})
			.on_mouse_down(MouseButton::Right, |e, window, _| {
				window.show_window_menu(e.position)
			})
		});
		menu = menu.child(title_bar);
		menu = self.roster_button(menu, cx);
		if self.dirty() {
			menu = menu.child(muted("Unsaved changes").text_color(rgb(TEXT)));
		} else if self
			.view
			.as_ref()
			.is_some_and(|v| v.document.untitled() && v.document.path().is_absolute())
		{
			menu = menu.child(muted("Converted BIQ copy").text_color(rgb(TEXT)));
		}
		if client {
			menu = menu.child(sep().h(px(20.)).ml(px(16.)).mr(px(4.)));
			for id in ["minimize", "maximize", "cross"] {
				menu = menu.child(
					row()
						.id(format!("window-{id}"))
						.size(px(32.))
						.flex_none()
						.justify_center()
						.rounded(px(4.))
						.hover(|b| b.bg(rgb(OVER)))
						.child(icon(id, 16., TEXT))
						.on_click(cx.listener(move |v, _, window, cx| match id {
							"minimize" => window.minimize_window(),
							"maximize" => window.zoom_window(),
							_ => v.request_close(Intent::Quit, cx),
						})),
				);
			}
		}
		menu
	}
	fn top(&self, client: bool, cx: &mut Context<Self>) -> Div {
		let mut tools = row()
			.flex_none()
			.h(px(TOP - MENU_HEIGHT))
			.w_full()
			.px(px(16.))
			.gap(px(4.))
			.border_b_1()
			.border_color(rgb(LINE));
		if let Some(view) = &self.view {
			tools = tools.child(
				div()
					.id("scenario-title")
					.tooltip(tip(view.document.path().display().to_string()))
					.flex_1()
					.min_w_0()
					.truncate()
					.font_weight(FontWeight::SEMIBOLD)
					.text_size(px(15.))
					.child(title(view.document.path())),
			);
			#[cfg(target_os = "macos")]
			{
				tools = self.roster_button(tools, cx);
			}
			if view.world.is_some() {
				let active = self.tools.mode != Mode::Select;
				let label = self.tools.label(view);
				let owner = self.tools.owner.label(&view.catalog());
				tools = tools
					.child(
						dropdown(cx, "brush", Menu::Brush)
							.max_w(px(175.))
							.min_w_0()
							.tooltip(tip(format!("Map tool · {label}")))
							.when(active, |b| b.bg(rgb(ACTIVE)).text_color(rgb(accent(cx))))
							.child(div().truncate().child(label))
							.child(icon("down", 12., TEXT)),
					)
					.when(self.tools.can_fill(), |b| {
						b.child(
							primary(cx, "fill", Action::Tool(ToolCommand::Fill))
								.child(format!("Paint {}", self.tools.region.len())),
						)
					})
					.child(
						button(cx, "active-player", Action::Tool(ToolCommand::Active))
							.max_w(px(185.))
							.min_w_0()
							.tooltip(tip(format!("Active player · {owner} (Space)")))
							.child(div().truncate().child(format!("{owner}…"))),
					)
					.child(sep())
					.child(
						button(cx, "grid", Action::Toggle(GRID))
							.tooltip(tip("Show or hide grid (Ctrl+G)"))
							.when(self.preferences.options.layers & GRID != 0, |b| {
								b.bg(rgb(ACTIVE)).text_color(rgb(accent(cx)))
							})
							.child("Grid"),
					)
					.child(sep())
					.child(self.command(cx, "minus", Action::ZoomOut))
					.child(
						dropdown(cx, "zoom-level", Menu::Zoom)
							.w(px(72.))
							.flex_none()
							.tooltip(tip("Zoom level"))
							.child(format!("{:.0}%", self.camera.zoom * 100.))
							.child(icon("down", 12., TEXT)),
					)
					.child(self.command(cx, "plus", Action::ZoomIn))
					.child(
						button(cx, "fit", Action::Fit)
							.tooltip(tip("Fit map (0)"))
							.child("Fit"),
					)
					.child(sep())
					.child(self.command(cx, "panel", Action::Sidebar));
			}
		}
		col()
			.flex_none()
			.when(!cfg!(target_os = "macos"), |b| {
				b.child(self.menu_bar(client, cx))
			})
			.when(
				self.preferences.options.toolbar && self.view.is_some(),
				|b| b.child(tools),
			)
	}
	fn layers(&self, cx: &mut Context<Self>) -> Div {
		let mut layers = col().flex_none().gap(px(2.)).px(px(10.)).py(px(8.)).child(
			button(cx, "layers", Action::Layers)
				.px(px(6.))
				.h(px(25.))
				.child(header("Map layers"))
				.child(div().flex_1())
				.child(icon(
					if self.show_layers() { "down" } else { "right" },
					14.,
					MUTED,
				)),
		);
		if !self.show_layers() {
			return layers;
		}
		for (bit, label) in LAYERS {
			let active = self.preferences.options.layers & bit != 0;
			let color = if active { TEXT } else { MUTED };
			layers = layers.child(
				button(cx, label, Action::Toggle(bit))
					.w_full()
					.px(px(6.))
					.h(px(27.))
					.gap(px(10.))
					.child(div().text_color(rgb(color)).child(label))
					.child(div().flex_1())
					.child(icon(
						if active { "eye" } else { "hidden" },
						16.,
						if active { accent(cx) } else { color },
					)),
			);
		}
		layers
	}
	fn inspect(&self, world: &World, doc: &Document, cx: &mut Context<Self>) -> Div {
		let focused = self.tools.pane == Pane::Inspector;
		let target = self.selected_object();
		let body = col().flex_1().min_h_0().child(
			row()
				.flex_none()
				.pl(px(16.))
				.pr(px(9.))
				.py(px(7.))
				.gap(px(3.))
				.child(header("Inspector"))
				.child(div().flex_1())
				.when(self.selected.is_some(), |b| {
					b.child(
						button(cx, "edit-object", Action::EditSelection)
							.bg(rgb(BUTTON))
							.tooltip(tip("Edit selection (F2)"))
							.child("Edit…"),
					)
				})
				.child(sep())
				.child(self.command(cx, "left", Action::Prev))
				.child(self.command(cx, "target", Action::Locate))
				.child(self.command(cx, "right", Action::Next)),
		);
		let Some(i) = self.selected else {
			let summary = if self.tools.region.is_empty() {
				"No tile selected".into()
			} else {
				self.tools.selection_summary()
			};
			return body.child(muted(summary).px(px(16.)));
		};
		let cell = &world.cells[i];
		let (x, y) = world.coords(i);
		let mut list = col()
			.id(("inspector", i))
			.track_scroll(&self.inspector_scroll)
			.overflow_y_scroll()
			.min_h_0()
			.pl(px(9.))
			.pr(px(13.))
			.pb(px(10.))
			.gap(px(4.));
		let highlight = cell
			.selected_start_color(target)
			.unwrap_or_else(|| accent(cx));
		let entry = |id: gpui::ElementId, object| {
			let active = target == object;
			col()
				.id(id)
				.flex_none()
				.px(px(8.))
				.py(px(5.))
				.gap(px(4.))
				.rounded(px(4.))
				.border_1()
				.border_color(if active && focused {
					rgb(highlight)
				} else {
					rgba(0)
				})
				.when(active, |b| {
					b.bg(rgb(ACTIVE)).when(!focused, |b| {
						b.child(selection_marker(cx).bg(rgb(highlight)))
					})
				})
				.hover(|b| b.bg(rgb(OVER)))
				.on_click(cx.listener(move |v, e: &gpui::ClickEvent, _, cx| {
					v.tools.pane = Pane::Inspector;
					v.tools.deselect();
					v.tools.mode = Mode::Select;
					v.select_tile(Some(i), Selection::exact(object));
					if e.click_count() == 2 {
						v.act(Action::EditSelection, cx);
					}
					cx.notify();
				}))
				.on_mouse_up(
					MouseButton::Right,
					cx.listener(move |v, event: &MouseUpEvent, _, cx| {
						cx.stop_propagation();
						v.show_tile_menu(i, Selection::exact(object), Some(event.position), cx);
						v.tools.pane = Pane::Inspector;
					}),
				)
		};
		if let Some(c) = world.city(cell) {
			let city = doc.data().city(c.id);
			let object = Object {
				tag: b"CITY",
				id: c.id.0,
			};
			let name = doc.city_label(c.id);
			list = list.child(
				entry("city".into(), Some(object))
					.child(
						row()
							.gap(px(10.))
							.child(
								img(c.sprite.img.clone())
									.w(px(65.))
									.h(px(44.))
									.flex_none()
									.object_fit(gpui::ObjectFit::Contain),
							)
							.child(
								col()
									.flex_1()
									.min_w_0()
									.child(
										row()
											.gap(px(6.))
											.child(
												header(name.clone())
													.text_size(px(17.))
													.line_height(px(23.))
													.truncate()
													.min_w_0()
													.id("inspector-city-name")
													.tooltip(tip(name)),
											)
											.when(c.capital, |b| b.child(icon("star", 15., TEXT))),
									)
									.child(
										row()
											.gap(px(6.))
											.child(dot(c.color, 9.))
											.child(muted(c.owner.clone()).min_w_0()),
									),
							),
					)
					.child(muted(format!(
						"Population {}  ·  Culture {}",
						city.size, city.culture
					))),
			);
		}
		let mut tile = entry("tile".into(), None).child(
			row()
				.gap(px(8.))
				.child(div().flex_1().min_w_0().child(cell.name.clone()))
				.child(muted(format!("{x}, {y}")).flex_none()),
		);
		let owner = paint::territory_owner(doc.data().row(b"TILE", i));
		let catalog = self.view.as_ref().unwrap().catalog();
		if owner != biq::Owner::ANY {
			tile = tile.child(
				row()
					.gap(px(7.))
					.child(dot(world.territory.edges[i].1, 9.))
					.child(muted(format!("Territory · {}", owner.label(&catalog))).min_w_0()),
			);
		}
		let mut items = cell.items.clone();
		if let Some(r) = &cell.resource {
			items.insert(
				0,
				if cell.missing_icon {
					format!("{r} (missing icon)")
				} else {
					r.clone()
				},
			);
		}
		if cell.vp {
			items.push("Victory point".into())
		}
		if !items.is_empty() {
			tile = tile.child(muted(items.join("  ·  ")));
		}
		list = list.child(tile);
		if let Some(start) = &cell.start {
			list = list.child(
				entry("start".into(), Some(start.object)).child(format!("Start · {}", start.owner)),
			);
		}
		if let Some(o) = cell.structure {
			let owner = o.owner(doc.data()).label(&catalog);
			list = list.child(
				entry("structure".into(), Some(o)).child(format!("{} · {owner}", o.name(&catalog))),
			);
		}
		if !cell.units.is_empty() {
			list = list.child(rule()).child(
				row()
					.flex_none()
					.pl(px(7.))
					.min_h(px(26.))
					.child(
						muted(format!("Units ({})", cell.units.len()))
							.font_weight(FontWeight::SEMIBOLD),
					)
					.when(cell.units.len() > 1, |b| {
						b.child(div().flex_1()).child(
							button(cx, "find-unit", Action::Tool(ToolCommand::ChooseUnit))
								.h(px(26.))
								.text_size(px(12.))
								.bg(rgb(BUTTON))
								.tooltip(tip("Choose unit in stack (Ctrl+L)"))
								.child("Find unit…"),
						)
					}),
			);
			for (index, u) in cell.units.iter().enumerate() {
				let object = Object {
					tag: b"UNIT",
					id: u.id,
				};
				let mut art = row().w(px(40.)).h(px(38.)).justify_center().flex_none();
				if let Some(s) = &u.sprite {
					art = art.child(
						img(s.img.clone())
							.size(px(38.))
							.object_fit(gpui::ObjectFit::Contain),
					);
				}
				list = list.child(
					entry(("unit", u.id).into(), Some(object)).child(
						row().gap(px(8.)).child(art).child(
							col()
								.flex_1()
								.min_w_0()
								.child(if cell.units.len() > 1 {
									format!("{}. {}", index + 1, u.name)
								} else {
									u.name.clone()
								})
								.child(row().gap(px(5.)).child(dot(u.color, 8.)).child(
									muted(format!("{}  ·  {}", u.owner, u.experience)).min_w_0(),
								)),
						),
					),
				);
			}
		}
		if let Some(c) = world.city(cell)
			&& !c.buildings.is_empty()
		{
			list = list
				.child(rule())
				.child(
					muted(format!("Buildings ({})", c.buildings.len()))
						.flex_none()
						.px(px(7.)),
				)
				.child(div().flex_none().px(px(7.)).child(c.buildings.join(", ")));
		}
		body.child(
			col()
				.relative()
				.flex_1()
				.min_h_0()
				.mb(px(7.))
				.child(list)
				.child(scrollbar("inspector-track", &self.inspector_scroll)),
		)
	}
	fn panel(&self, world: &World, doc: &Document, cx: &mut Context<Self>) -> Div {
		col()
			.w(px(PANEL))
			.h_full()
			.flex_none()
			.border_l_1()
			.border_color(rgb(LINE))
			.when(self.preferences.options.minimap, |b| {
				let label = match self.view.as_ref().unwrap().overview {
					Overview::Terrain => "Terrain".to_string(),
					Overview::Territory => "Territory".to_string(),
					Overview::Owner(o) => o.label(&self.view.as_ref().unwrap().catalog()),
				};
				b.child(
					row()
						.flex_none()
						.pl(px(10.))
						.pr(px(16.))
						.gap(px(8.))
						.pt(px(6.))
						.child(
							dropdown(cx, "mini-view", Menu::Mini)
								.px(px(6.))
								.max_w(px(187.))
								.tooltip(tip(format!("Minimap view · {label}")))
								.child(div().truncate().child(label))
								.child(icon("down", 12., TEXT)),
						)
						.child(div().flex_1())
						.child(
							muted(format!("{} × {}", world.width, world.height))
								.when(self.tools.pane == Pane::Mini, |b| {
									b.text_color(rgb(accent(cx)))
								}),
						),
				)
				.child(self.minimap(world, cx))
				.child(rule())
			})
			.child(self.inspect(world, doc, cx))
			.child(rule())
			.child(self.layers(cx))
	}
	fn map_message(&self) -> &str {
		if self.tools.pane == Pane::Mini {
			"Minimap · Arrows pan · Enter selects the center tile"
		} else if !self.tools.message.is_empty() {
			&self.tools.message
		} else if matches!(self.tools.mode, Mode::Move(_)) {
			"Choose a destination. Escape cancels the move."
		} else {
			""
		}
	}

	fn message_overlay(&self) -> bool {
		let message = self.map_message();
		let width = self.camera.width
			+ if self.preferences.options.panel {
				PANEL
			} else {
				0.
			};
		!message.is_empty()
			&& (!self.preferences.options.status
				|| message.contains('\n')
				|| message.chars().count() as f32 * 7. > width - 210.)
	}

	fn status(&self, view: &ScenarioView, world: &World) -> Div {
		let mut status = row()
			.w_full()
			.h(px(FOOT))
			.flex_none()
			.px(px(14.))
			.gap(px(8.))
			.bg(rgb(BAR))
			.border_t_1()
			.border_color(rgb(LINE))
			.text_size(px(12.))
			.text_color(rgb(MUTED));
		if let Some(i) = self.hover.or(self.selected) {
			let (x, y) = world.coords(i);
			status = status
				.child(format!("{x}, {y}"))
				.child(sep())
				.child(world.cells[i].name.clone());
		}
		if !self.map_message().is_empty() && !self.message_overlay() {
			let message = self.map_message().to_owned();
			return status
				.when(self.hover.or(self.selected).is_some(), |b| b.child(sep()))
				.child(
					div()
						.flex_1()
						.truncate()
						.text_color(rgb(TEXT))
						.child(message),
				);
		}
		status
			.child(div().flex_1())
			.child(if view.civs == 1 {
				"1 civilization".into()
			} else {
				format!("{} civilizations", view.civs)
			})
			.child(sep())
			.child(if world.cities.len() == 1 {
				"1 city".into()
			} else {
				format!("{} cities", world.cities.len())
			})
			.child(sep())
			.child(if world.units == 1 {
				"1 unit".into()
			} else {
				format!("{} units", world.units)
			})
			.child(sep())
			.child(format!("BIQ {}", view.version))
	}
	pub(crate) fn responses(&self, popup: Popup) -> Vec<(&'static str, Action)> {
		use Action::*;
		match popup {
			Popup::Unapplied(_) => {
				let mut buttons = vec![("Keep editing", Dismiss), ("Discard edits", DiscardEdits)];
				if self.book.as_ref().is_none_or(book::Book::can_apply) {
					buttons.push(("Apply edits", ApplyEdits));
				}
				buttons
			}
			Popup::Paint => {
				let label = if self.tools.pending.as_ref().unwrap().paste {
					"Paste"
				} else {
					"Apply changes"
				};
				vec![
					(label, Tool(ToolCommand::ConfirmPaint)),
					("Cancel", Dismiss),
				]
			}
			Popup::Revert => vec![("Revert", ConfirmRevert), ("Cancel", Dismiss)],
			Popup::Change(c) => vec![(c.title(), ApplyChange(c)), ("Cancel", Dismiss)],
			Popup::Confirm => vec![
				(
					if self.needs_destination() {
						"Save as…"
					} else {
						"Save"
					},
					Save,
				),
				("Discard", Discard),
				("Cancel", Dismiss),
			],
			_ => unreachable!(),
		}
	}
	fn choice_buttons(&self, choices: &[(&'static str, Action)], cx: &Context<Self>) -> Div {
		let mut buttons = row().gap(px(8.)).justify_end();
		for i in (1..choices.len()).chain([0]) {
			let (label, action) = choices[i];
			buttons = buttons.child(
				if self.confirm_choice == i {
					primary(cx, label, action)
				} else {
					button(cx, label, action).bg(rgb(BUTTON))
				}
				.min_w(px(78.))
				.child(label),
			);
		}
		buttons
	}
	fn dialog(&self, popup: Popup, window: &Window, cx: &mut Context<Self>) -> Div {
		let height = window.viewport_size().height.into();
		if popup == Popup::Help {
			return self.help_window(height, window.last_input_was_keyboard(), cx);
		}
		if popup == Popup::Find {
			return self.find_window(height, cx);
		}
		if popup == Popup::Assets {
			return self.assets_window(height, cx);
		}
		if popup == Popup::Import {
			return self.import_window(height, cx);
		}
		if let Popup::Change(change) = popup {
			return self.change_window(change, cx);
		}
		if popup == Popup::Book {
			return self.book_window(height, cx);
		}
		let mut body = dialog_panel(500.).max_h(px(height - 72.)).gap(px(12.));
		if popup == Popup::Confirm {
			let view = self.view.as_ref().unwrap();
			let question = if view.document.untitled() {
				"Save this scenario?"
			} else if self.needs_destination() {
				"Save a copy of this scenario?"
			} else {
				"Save changes to this scenario?"
			};
			let path = view.document.path();
			return body
				.child(
					row()
						.gap(px(8.))
						.child(dialog_title(question).min_w_0().flex_1())
						.child(self.command(cx, "cross", Action::Dismiss)),
				)
				.when(path.is_absolute(), |b| {
					let file = path
						.file_name()
						.unwrap_or_default()
						.to_string_lossy()
						.into_owned();
					let folder = path.parent().unwrap().display().to_string();
					b.child(
						col().gap(px(3.)).child(header(file)).child(
							muted(folder.clone())
								.id("save-folder")
								.truncate()
								.text_ellipsis_start()
								.tooltip(tip(folder)),
						),
					)
				})
				.child(self.choice_buttons(&self.responses(popup), cx));
		}
		let label = match popup {
			Popup::Options if cfg!(target_os = "macos") => "Settings",
			Popup::Options => "Editor options",
			Popup::Paint if self.tools.pending.as_ref().unwrap().paste => {
				"Paste over existing map contents?"
			}
			Popup::Paint => "Remove map contents?",
			Popup::Revert => "Revert to saved scenario?",
			Popup::Unapplied(_) => "Unapplied changes",
			Popup::Error => "Scenario error",
			Popup::Properties(_) => "City properties",
			_ => unreachable!(),
		};
		body = body.child(
			row()
				.flex_none()
				.gap(px(6.))
				.child(dialog_title(label).flex_1())
				.when(
					matches!(popup, Popup::Properties(_) | Popup::Options),
					|b| b.child(help_button(cx)),
				)
				.child(self.command(cx, "cross", Action::Dismiss)),
		);
		match popup {
			Popup::Options => return self.options_dialog(body, cx),
			Popup::Paint | Popup::Revert | Popup::Unapplied(_) => {
				let message = match popup {
					Popup::Paint => {
						let edit = self.tools.pending.as_ref().unwrap();
						let action = if edit.paste { "Pasting" } else { "This change" };
						format!("{action} will {}.", edit.losses.summary())
					}
					Popup::Revert => "Reloading the file from disk will discard unsaved changes and clear the undo history.".into(),
					Popup::Unapplied(_) if self.book.as_ref().is_none_or(book::Book::can_apply) => {
						"Apply your changes to the scenario before closing?".into()
					}
					Popup::Unapplied(_) => "Closing will discard your changes in this dialog.".into(),
					_ => unreachable!(),
				};
				body = body
					.child(message)
					.child(self.choice_buttons(&self.responses(popup), cx));
			}
			Popup::Error => {
				body = body
					.child(
						col()
							.relative()
							.min_h_0()
							.child(
								div()
									.id("error-text")
									.min_h_0()
									.pr(px(14.))
									.line_height(px(21.))
									.track_scroll(&self.error_scroll)
									.overflow_y_scroll()
									.child(self.error.clone()),
							)
							.child(scrollbar("error-track", &self.error_scroll)),
					)
					.child(
						row()
							.flex_none()
							.justify_end()
							.child(primary(cx, "ok", Action::Dismiss).child("OK")),
					);
			}
			Popup::Properties(id) => {
				body = body.w(px(760.)).child(self.city_properties(id, cx));
			}
			_ => unreachable!(),
		}
		body
	}
}
impl Render for Editor {
	fn render(&mut self, window: &mut Window, cx: &mut Context<Self>) -> impl IntoElement {
		let name = self
			.view
			.as_ref()
			.map(|view| {
				let path = view.document.path();
				let file = path.file_name().unwrap_or_default().to_string_lossy();
				let marker = if view.document.dirty() {
					"*"
				} else if cfg!(target_os = "macos")
					&& view.document.untitled()
					&& path.is_absolute()
				{
					"Converted BIQ copy — "
				} else {
					""
				};
				format!("{marker}{file} — ")
			})
			.unwrap_or_default();
		let title = format!("{name}Eighty Shields — Scenario Editor");
		if title != self.window_title {
			window.set_window_title(&title);
			self.window_title = title;
		}
		let sz = window.viewport_size();
		let client = matches!(
			window.window_decorations(),
			gpui::Decorations::Client { .. }
		);
		let previous = self.camera;
		self.camera.width = f32::from(sz.width)
			- if self.preferences.options.panel {
				PANEL
			} else {
				0.
			};
		self.camera.top = if self.preferences.options.toolbar {
			TOP
		} else {
			MENU_HEIGHT
		};
		self.camera.height = f32::from(sz.height) - self.camera.top - self.footer();
		let mut root = col()
			.relative()
			.track_focus(&self.focus)
			.on_key_down(cx.listener(Self::key))
			.on_modifiers_changed(cx.listener(|v, _, _, cx| {
				if v.popup.is_none() && v.tools.mode != Mode::Select {
					cx.notify();
				}
			}))
			.size_full()
			.overflow_hidden()
			.bg(rgb(BG))
			.text_color(rgb(TEXT))
			.text_size(px(13.))
			.line_height(px(18.))
			.child(self.top(client, cx));
		#[cfg(target_os = "macos")]
		{
			self.native_menu.update(self);
			root = root
				.on_action(cx.listener(Self::native_command))
				.on_action(|_: &menu::macos::Minimize, w, _| w.minimize_window())
				.on_action(|_: &menu::macos::ZoomWindow, w, _| w.zoom_window());
		}
		if let Some(view) = &self.view
			&& let Some(m) = &view.world
		{
			if (previous.width > self.camera.width || previous.height > self.camera.height)
				&& let Some(i) = self.selected
				&& previous.visible(m.center(i)).is_some()
			{
				self.camera.reveal(m.center(i));
			}
			self.camera.constrain(m);
			let mut workspace =
				row()
					.w_full()
					.min_h_0()
					.flex_1()
					.child(self.map(m, &view.document, window, cx));
			if self.preferences.options.panel {
				if previous.height != self.camera.height || previous.width != self.camera.width {
					self.reveal_inspector();
				}
				workspace = workspace.child(self.panel(m, &view.document, cx));
			}
			root = root
				.child(workspace)
				.when(self.preferences.options.status, |b| {
					b.child(self.status(view, m))
				})
				.when(self.message_overlay() && self.popup.is_none(), |b| {
					b.child(
						div()
							.absolute()
							.left(px(12.))
							.bottom(px(12. + self.footer()))
							.max_w(px(self.camera.width - 24.))
							.rounded(px(6.))
							.shadow_md()
							.bg(rgba(0x12191df5))
							.text_color(rgb(TEXT))
							.text_size(px(12.))
							.px(px(12.))
							.py(px(8.))
							.child(self.map_message().to_owned()),
					)
				});
		} else {
			root = root.child(self.home(cx));
		}
		if client && !window.is_maximized() {
			use gpui::{CursorStyle::*, ResizeEdge::*};
			for (edge, cursor, area) in [
				(Left, ResizeLeftRight, div().left_0().h_full().w(px(4.))),
				(Right, ResizeLeftRight, div().right_0().h_full().w(px(4.))),
				(Top, ResizeUpDown, div().top_0().w_full().h(px(4.))),
				(Bottom, ResizeUpDown, div().bottom_0().w_full().h(px(4.))),
				(
					BottomRight,
					ResizeUpLeftDownRight,
					div().bottom_0().right_0().size(px(14.)),
				),
				(
					BottomLeft,
					ResizeUpRightDownLeft,
					div().bottom_0().left_0().size(px(14.)),
				),
				(
					TopRight,
					ResizeUpRightDownLeft,
					div().top_0().right_0().size(px(10.)),
				),
				(
					TopLeft,
					ResizeUpLeftDownRight,
					div().top_0().left_0().size(px(10.)),
				),
			] {
				root = root.child(
					area.absolute()
						.occlude()
						.cursor(cursor)
						.on_mouse_down(MouseButton::Left, move |_, w, _| {
							w.start_window_resize(edge)
						}),
				);
			}
		}
		if let Some(popup) = self.popup {
			let overlay = div()
				.absolute()
				.inset_0()
				.occlude()
				.on_any_mouse_down(cx.listener(|v, _, _, cx| v.act(Action::Dismiss, cx)));
			if popup == Popup::Picking {
				root = root.child(div().absolute().inset_0().occlude().bg(rgba(0x040a1055)));
			} else if let Popup::Menu(menu, selected) = popup {
				// Keep the entire menu bar interactive while blocking the map and toolbar.
				root = root
					.child(overlay.top(px(MENU_HEIGHT)).on_mouse_up(
						MouseButton::Left,
						cx.listener(|v, _, _, cx| v.act(Action::Dismiss, cx)),
					))
					.when_some(
						if let Menu::Submenu(sub) = menu {
							Some(sub)
						} else {
							None
						},
						|b, sub| b.child(self.menu(sub.parent(), Some(sub.row()), cx)),
					)
					.child(self.menu(menu, selected, cx));
			} else {
				root = root
					.child(div().absolute().inset_0().occlude().bg(rgba(0x040a1099)))
					.child(
						div()
							.absolute()
							.inset_0()
							.flex()
							.items_center()
							.justify_center()
							.child(self.dialog(popup, window, cx).occlude()),
					);
			}
		}
		if self.popup == Some(Popup::Book)
			&& let Some(bounds) = self.book.as_ref().unwrap().combo()
		{
			root = root.child(self.combo_overlay(bounds, sz.height.into(), cx));
		}
		if let Some(menu) = self.inputs.menu {
			root = root.child(self.text_menu(menu, cx));
		}
		root
	}
}

#[test]
fn list_navigation_stops_at_the_edges_even_after_filtering() {
	assert_eq!(list_target("down", 0, 0, 6), None);
	assert_eq!(list_target("up", 0, 4, 6), Some(0));
	assert_eq!(list_target("pagedown", 1, 4, 6), Some(3));
	assert_eq!(list_target("pageup", 2, 4, 6), Some(0));
	assert_eq!(list_target("down", 7, 1, 6), Some(0));
}
