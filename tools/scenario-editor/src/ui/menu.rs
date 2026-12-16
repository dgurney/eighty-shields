use super::*;
#[cfg(target_os = "macos")]
pub(crate) mod macos;

const MENU_WIDTH: f32 = 306.;
const MENU_ROW: f32 = 30.;

fn bar_items(menu: Menu) -> &'static [(&'static str, &'static str, Action)] {
	use Action::*;
	use generation::Distribution;
	match menu {
		Menu::Context(_)
		| Menu::Submenu(
			Submenu::Recent | Submenu::Stack(..) | Submenu::Place(..) | Submenu::Remove(..),
		) => unreachable!(),
		Menu::Submenu(Submenu::Redistribute) => &[
			(
				"Starting locations…",
				"",
				Settings(Topic::Map(Task::Redistribute(Distribution::Starts))),
			),
			(
				"Resources…",
				"",
				Settings(Topic::Map(Task::Redistribute(Distribution::Resources))),
			),
			(
				"Goody huts…",
				"",
				Settings(Topic::Map(Task::Redistribute(Distribution::Huts))),
			),
			(
				"Bonus grassland…",
				"",
				Settings(Topic::Map(Task::Redistribute(Distribution::Grass))),
			),
		],
		Menu::Submenu(Submenu::Colors) => &[
			("Full color", "", Colors(MapColors::Full)),
			("Inverted", "", Colors(MapColors::Inverted)),
			("Grayscale", "", Colors(MapColors::Grayscale)),
			("Red", "", Colors(MapColors::Red)),
			("Green", "", Colors(MapColors::Green)),
			("Blue", "", Colors(MapColors::Blue)),
			("Yellow", "", Colors(MapColors::Yellow)),
			("Magenta", "", Colors(MapColors::Magenta)),
			("Cyan", "", Colors(MapColors::Cyan)),
		],
		Menu::Zoom(_) | Menu::Submenu(Submenu::Zoom) => &[
			("500%", "", Zoom(500)),
			("200%", "", Zoom(200)),
			("150%", "", Zoom(150)),
			("100%", "Ctrl+1", Zoom(100)),
			("75%", "", Zoom(75)),
			("50%", "", Zoom(50)),
			("25%", "", Zoom(25)),
			("Fit map", "0", Fit),
			("Fast zoom", "", Toggle(FAST)),
		],
		Menu::Mini(_) | Menu::Submenu(Submenu::Mini) => &[
			("Terrain", "", Overview(territory::Overview::Terrain)),
			("Territory", "", Overview(territory::Overview::Territory)),
			("Highlight owner…", "", OwnerFilter),
		],
		Menu::Bar(0) => &[
			("New scenario", "Ctrl+N", New),
			("Open scenario…", "Ctrl+O", Open),
			("Import…", "Ctrl+I", Import),
			("Open recent", "", OpenSubmenu(Submenu::Recent)),
			("Installed scenarios…", "", Installed),
			("Save", "Ctrl+S", Save),
			("Save as…", "Ctrl+Shift+S", SaveAs),
			("Compress on save", "", Compress),
			("Revert to saved…", "", Revert),
			("Close", "Ctrl+W", Close),
			("Quit", "Ctrl+Q", Quit),
		],
		Menu::Bar(1) => &[
			("Undo", "Ctrl+Z", Undo),
			("Redo", "Ctrl+Y", Redo),
			("Cut", "Ctrl+X", Tool(ToolCommand::Cut)),
			("Copy", "Ctrl+C", Tool(ToolCommand::Copy)),
			("Paste", "Ctrl+V", Tool(ToolCommand::Paste)),
			(
				"Cut unit stack",
				"Ctrl+Shift+X",
				Tool(ToolCommand::CutStack),
			),
			(
				"Copy unit stack",
				"Ctrl+Shift+C",
				Tool(ToolCommand::CopyStack),
			),
			(
				"Choose unit in stack…",
				"Ctrl+L",
				Tool(ToolCommand::ChooseUnit),
			),
			("Select all tiles", "Ctrl+A", Tool(ToolCommand::SelectAll)),
			("Find on map…", "Ctrl+F", Find),
			("Tile properties…", "P", Tool(ToolCommand::Tile)),
			("Clear tile contents…", "", Tool(ToolCommand::Clear)),
			("Edit selection…", "F2", EditSelection),
		],
		Menu::Submenu(Submenu::Layers) => &[
			("Territory", "", Toggle(TERRITORY)),
			("Cities", "", Toggle(TOWNS)),
			("City names", "", Toggle(NAMES)),
			("Units", "", Toggle(UNITS)),
			("Unit counts", "", Toggle(COUNTS)),
			("Tile owners", "", Toggle(OWNERS)),
			("Improvements", "", Toggle(WORKS)),
			("Resources", "", Toggle(GOODS)),
			("Map markers", "", Toggle(SIGNS)),
		],
		Menu::Bar(2) => &[
			("Zoom in", "+", ZoomIn),
			("Zoom out", "−", ZoomOut),
			("Zoom level", "", OpenSubmenu(Submenu::Zoom)),
			("Map colors", "", OpenSubmenu(Submenu::Colors)),
			("Fit map", "0", Fit),
			("Grid", "Ctrl+G", Toggle(GRID)),
			("Grid coordinates", "Ctrl+Shift+G", Toggle(COORDINATES)),
			("Food and shield icons", "Y", Toggle(YIELDS)),
			("Clean map", "Ctrl+Shift+M", Toggle(CLEAN)),
			("Map layers", "", OpenSubmenu(Submenu::Layers)),
			("Sidebar", "Ctrl+B", Sidebar),
			("Minimap", "M", Minimap),
			("Minimap view", "", OpenSubmenu(Submenu::Mini)),
			("Toolbar", "", Toolbar),
			("Status bar", "", Status),
			("Options…", "Ctrl+,", Options),
		],
		Menu::Bar(3) | Menu::Brush(_) => &[
			("Select and pan", "V", Tool(ToolCommand::Select)),
			("Set active player…", "Space", Tool(ToolCommand::Active)),
			(
				"Terrain brush…",
				"T",
				Tool(ToolCommand::Paint(Kind::Terrain(2))),
			),
			(
				"Resource brush…",
				"R",
				Tool(ToolCommand::Paint(Kind::Resource(0))),
			),
			(
				"Overlay brush…",
				"O",
				Tool(ToolCommand::Paint(Kind::Overlay(Overlay::River))),
			),
			("Fog of war…", "F", Tool(ToolCommand::Paint(Kind::Fog))),
			(
				"Tile ownership…",
				"W",
				Tool(ToolCommand::Paint(Kind::Ownership)),
			),
			(
				"City brush…",
				"C",
				Tool(ToolCommand::Place(tools::CITY, false)),
			),
			(
				"Unit brush…",
				"U",
				Tool(ToolCommand::Place(tools::UNIT, false)),
			),
			(
				"Starting location…",
				"S",
				Tool(ToolCommand::Place(Placement::Start, false)),
			),
			(
				"Colony or structure…",
				"",
				Tool(ToolCommand::Place(tools::STRUCTURE, false)),
			),
			("Generate map…", "", Settings(Topic::Map(Task::Generate))),
			("Create blank map…", "", Settings(Topic::Map(Task::Blank))),
			("Map settings…", "", Settings(Topic::Map(Task::Configure))),
			("Crop map…", "F12", Settings(Topic::Map(Task::Crop))),
			("Redistribute", "", OpenSubmenu(Submenu::Redistribute)),
			("Previous city", "PgUp", Prev),
			("Next city", "PgDn", Next),
			("Center on selection", "", Locate),
		],
		Menu::Bar(4) => &[
			(
				"Scenario properties…",
				"Alt+Enter",
				Settings(Topic::Scenario),
			),
			("Calendar and timers…", "", Settings(Topic::Calendar)),
			("Victory and scoring…", "", Settings(Topic::Victory)),
			("Locked alliances…", "", Settings(Topic::Alliances)),
			("Player properties…", "", Settings(Topic::Players)),
			("Disasters…", "", Settings(Topic::Disasters)),
			("Check assets…", "F8", CheckAssets),
			(
				"Custom player data…",
				"",
				Change(transfer::Change::CustomizePlayers),
			),
			(
				"Reset player data…",
				"",
				Change(transfer::Change::ResetPlayers),
			),
			("Create blank map…", "", Settings(Topic::Map(Task::Blank))),
			(
				"Remove custom map…",
				"",
				Change(transfer::Change::RemoveMap),
			),
			(
				"Custom rules…",
				"",
				Change(transfer::Change::CustomizeRules),
			),
			(
				"Expanded roster…",
				"",
				Change(transfer::Change::ExpandRoster),
			),
		],
		Menu::Bar(5) => &[
			(
				"General settings…",
				"Ctrl+R",
				Settings(Topic::Rule(b"RULE")),
			),
			("Citizens…", "", Settings(Topic::Rule(b"CTZN"))),
			("Civilizations…", "", Settings(Topic::Rule(b"RACE"))),
			("Civilization advances…", "", Settings(Topic::Rule(b"TECH"))),
			("Combat experience…", "", Settings(Topic::Rule(b"EXPR"))),
			("Culture…", "", Settings(Topic::Rule(b"CULT"))),
			("Difficulty levels…", "", Settings(Topic::Rule(b"DIFF"))),
			("Diplomats and spies…", "", Settings(Topic::Rule(b"ESPN"))),
			("Eras…", "", Settings(Topic::Rule(b"ERAS"))),
			("Flavors…", "", Settings(Topic::Rule(b"FLAV"))),
			("Governments…", "", Settings(Topic::Rule(b"GOVT"))),
			(
				"Improvements and wonders…",
				"",
				Settings(Topic::Rule(b"BLDG")),
			),
			("Natural resources…", "", Settings(Topic::Rule(b"GOOD"))),
			("Terrain…", "", Settings(Topic::Rule(b"TERR"))),
			("Units…", "", Settings(Topic::Rule(b"PRTO"))),
			("Worker jobs…", "", Settings(Topic::Rule(b"TFRM"))),
			("World sizes…", "", Settings(Topic::Rule(b"WSIZ"))),
			(
				"Clear custom rules…",
				"",
				Change(transfer::Change::ClearRules),
			),
			(
				"Restore default rules…",
				"",
				Change(transfer::Change::RestoreRules),
			),
		],
		Menu::Bar(_) => &[
			("Scenario editor help", "F1", Help),
			("About the editor", "", About),
		],
	}
}

fn menu_separator(menu: Menu, action: Action) -> bool {
	match menu {
		Menu::Bar(0) => matches!(action, Action::Save | Action::Close),
		Menu::Bar(1) => matches!(
			action,
			Action::Tool(ToolCommand::Cut | ToolCommand::CutStack | ToolCommand::SelectAll)
		),
		Menu::Bar(2) => matches!(
			action,
			Action::Toggle(GRID) | Action::Sidebar | Action::Options
		),
		Menu::Bar(3) => matches!(
			action,
			Action::Settings(Topic::Map(Task::Generate))
				| Action::OpenSubmenu(Submenu::Redistribute)
				| Action::Prev
		),
		Menu::Bar(4) => matches!(action, Action::Change(Change::CustomizePlayers)),
		Menu::Bar(5) => matches!(action, Action::Change(Change::ClearRules)),
		_ => matches!(action, Action::ClearRecent | Action::Toggle(FAST)),
	}
}

impl Submenu {
	pub(crate) fn parent(self) -> Menu {
		match self {
			Self::Stack(at, _) | Self::Place(at, _) | Self::Remove(at, _) => Menu::Context(at),
			Self::Redistribute => Menu::Bar(3),
			Self::Recent => Menu::Bar(0),
			Self::Zoom | Self::Colors | Self::Layers | Self::Mini => Menu::Bar(2),
		}
	}
	pub(crate) fn row(self) -> usize {
		if let Self::Stack(_, i) | Self::Place(_, i) | Self::Remove(_, i) = self {
			return i;
		}
		bar_items(self.parent())
			.iter()
			.position(|item| matches!(item.2, Action::OpenSubmenu(sub) if sub == self))
			.unwrap()
	}
}

impl Menu {
	pub(crate) fn parent_menu(self) -> Self {
		match self {
			Self::Submenu(sub) => sub.parent(),
			_ => self,
		}
	}
}

impl Editor {
	pub(crate) fn menu_items(&self, menu: Menu) -> Vec<tools::Item> {
		match menu {
			Menu::Context(at) => self.context_items(at),
			Menu::Submenu(Submenu::Stack(..)) => self.stack_items(),
			Menu::Submenu(Submenu::Place(..)) => self.place_items(),
			Menu::Submenu(Submenu::Remove(..)) => self.remove_items(),
			Menu::Submenu(Submenu::Recent) => (0..self.preferences.recent.len())
				.map(|i| ("", "", Action::OpenRecent(i)))
				.chain([("Clear recent list", "", Action::ClearRecent)])
				.collect(),
			Menu::Brush(_) => bar_items(menu)
				.iter()
				.copied()
				.take_while(|item| matches!(item.2, Action::Tool(_)))
				.collect(),
			_ => bar_items(menu).to_vec(),
		}
	}
	pub(crate) fn open_menu(&mut self, menu: Menu, cx: &mut Context<Self>) {
		let first = self
			.menu_items(menu)
			.iter()
			.position(|item| self.enabled(item.2));
		self.show_menu(menu, first, cx);
	}

	pub(crate) fn toggle_menu_bar(&mut self, cx: &mut Context<Self>) {
		match self.popup {
			None => self.open_menu(Menu::Bar(0), cx),
			Some(Popup::Menu(..)) => self.act(Action::Dismiss, cx),
			_ => {}
		}
	}

	fn menu_label(&self, menu: Menu, label: &str, action: Action) -> String {
		match action {
			Action::OpenRecent(index) => self.preferences.recent[index]
				.file_name()
				.unwrap_or_default()
				.to_string_lossy()
				.into_owned(),
			Action::Tool(ToolCommand::Place(placement, true))
				if matches!(menu, Menu::Submenu(_)) =>
			{
				match placement {
					Placement::City(_) => "City…",
					Placement::Unit(_) => "Units…",
					Placement::Structure(_) => "Structure…",
					Placement::Start => "Starting location…",
				}
				.to_string()
			}
			Action::Tool(ToolCommand::RemoveOverlay(None)) if matches!(menu, Menu::Submenu(_)) => {
				"All overlays".into()
			}
			Action::Tool(ToolCommand::Clear) if !self.tools.region.is_empty() => {
				"Clear selected tiles…".into()
			}
			Action::Prev | Action::Next => self.navigation_label(action).to_owned(),
			Action::Tool(ToolCommand::RemoveOverlay(Some(_)))
				if !matches!(menu, Menu::Submenu(_)) =>
			{
				format!("Remove {}", label.to_lowercase())
			}
			Action::Tool(ToolCommand::RemoveResource) => self
				.view
				.as_ref()
				.and_then(|v| v.world.as_ref())
				.and_then(|m| m.cells[self.selected?].resource.as_ref())
				.map_or_else(
					|| label.to_owned(),
					|resource| {
						if matches!(menu, Menu::Submenu(_)) {
							resource.clone()
						} else {
							format!("Remove {resource}")
						}
					},
				),
			_ => label.to_owned(),
		}
	}

	pub(crate) fn menu_key(
		&mut self,
		key: &str,
		menu: Menu,
		item: Option<usize>,
		cx: &mut Context<Self>,
	) {
		let items = self.menu_items(menu);
		let n = items.len();
		let last = n - 1;
		let current = item.map(|i| items[i].2);
		let (start, back) = match key {
			"left" if let Menu::Submenu(sub) = menu => {
				self.show_menu(sub.parent(), Some(sub.row()), cx);
				return;
			}
			"right" if matches!(menu, Menu::Submenu(_)) && item.is_none() => {
				self.open_menu(menu, cx);
				return;
			}
			"right" if let Some(Action::OpenSubmenu(sub)) = current => {
				self.act(Action::OpenSubmenu(sub), cx);
				return;
			}
			"left" | "right" => {
				if let Some(index) = self.active_bar() {
					let step = if key == "left" { MENUS.len() - 1 } else { 1 };
					self.open_menu(Menu::Bar((index + step) % MENUS.len()), cx);
				}
				return;
			}
			"enter" | "space" => {
				if let Some(action) = current {
					self.act(action, cx);
				}
				return;
			}
			"up" => (item.map_or(last, |i| (i + last) % n), true),
			"down" => (item.map_or(0, |i| (i + 1) % n), false),
			"home" => (0, false),
			"end" => (last, true),
			"pageup" => (item.unwrap_or(last).saturating_sub(10), true),
			"pagedown" => ((item.unwrap_or(0) + 10).min(last), false),
			_ if key.chars().count() == 1 => {
				let start = item.map_or(0, |i| (i + 1) % n);
				let found = next_enabled(n, start, false, |i| {
					let (label, _, action) = items[i];
					self.enabled(action)
						&& self
							.menu_label(menu, label, action)
							.to_lowercase()
							.starts_with(key)
				});
				let Some(i) = found else { return };
				(i, false)
			}
			_ => return,
		};
		let next = next_enabled(n, start, back, |i| self.enabled(items[i].2));
		self.show_menu(menu, next, cx);
		if !matches!(menu, Menu::Submenu(_))
			&& let Some(i) = next
		{
			self.menu_scroll.scroll_to_item(i);
		}
	}

	fn hover_menu_item(&mut self, menu: Menu, i: usize, action: Action, cx: &mut Context<Self>) {
		let enabled = self.enabled(action);
		let (target, row) = match action {
			Action::OpenSubmenu(sub) if enabled => (Menu::Submenu(sub), None),
			_ => (menu, enabled.then_some(i)),
		};
		if let Some(Popup::Menu(Menu::Submenu(open), _)) = self.popup
			&& menu == open.parent()
			&& i != open.row()
		{
			// A diagonal path into a submenu can cross other commands.
			if self
				.submenu_close
				.as_ref()
				.is_some_and(|(row, _)| *row == i)
			{
				return;
			}
			let task = cx.spawn(async move |this, cx| {
				cx.background_executor()
					.timer(std::time::Duration::from_millis(250))
					.await;
				let _ = this.update(cx, |v, cx| v.show_menu(target, row, cx));
			});
			self.submenu_close = Some((i, task));
		} else {
			self.show_menu(target, row, cx);
		}
	}
	fn separate(&self, menu: Menu, action: Action) -> bool {
		match menu {
			Menu::Context(_) => match action {
				Action::Tool(ToolCommand::ChooseUnit) | Action::Locate => true,
				Action::Tool(ToolCommand::Copy) => self.tools.region.is_empty(),
				Action::Tool(ToolCommand::Edit(o)) => {
					!self.tools.region.is_empty() && self.selected_object() == Some(o)
				}
				Action::Tool(ToolCommand::Tile) => {
					!self.tools.region.is_empty() && self.selected_object().is_none()
				}
				_ => false,
			},
			_ => menu_separator(menu, action),
		}
	}

	fn checked(&self, action: Action) -> bool {
		let prefs = self.preferences.options;
		match action {
			Action::Tool(ToolCommand::Select) => {
				self.enabled(action) && self.tools.mode == Mode::Select
			}
			Action::Tool(ToolCommand::Paint(kind)) => {
				matches!(self.tools.mode, Mode::Paint(b) if std::mem::discriminant(&b.kind) == std::mem::discriminant(&kind))
			}
			Action::Tool(ToolCommand::Place(kind, false)) => {
				matches!(self.tools.mode, Mode::Place(p) if std::mem::discriminant(&p) == std::mem::discriminant(&kind))
			}
			Action::Toggle(bit) => prefs.layers & bit != 0,
			Action::Toolbar => prefs.toolbar,
			Action::Status => prefs.status,
			Action::Sidebar => prefs.panel,
			Action::Minimap => prefs.panel && prefs.minimap,
			Action::Colors(colors) => self.camera.colors == colors,
			Action::Zoom(percent) => self.camera.zoom == percent as f32 / 100.,
			Action::Overview(mode) => self.view.as_ref().is_some_and(|v| v.overview == mode),
			Action::OwnerFilter => self
				.view
				.as_ref()
				.is_some_and(|v| matches!(v.overview, Overview::Owner(_))),
			Action::Compress => self
				.view
				.as_ref()
				.is_some_and(|v| v.document.data().compressed),
			Action::Change(Change::CustomizePlayers) => self
				.view
				.as_ref()
				.is_some_and(|v| v.document.data().has(b"LEAD")),
			Action::Change(Change::ExpandRoster) => self
				.view
				.as_ref()
				.is_some_and(|v| v.document.data().has(b"XCIV")),
			Action::Change(Change::CustomizeRules) => self
				.view
				.as_ref()
				.is_some_and(|v| !transfer::inherited(v.document.data())),
			_ => false,
		}
	}
	pub(super) fn menu(
		&self,
		menu: Menu,
		selected: Option<usize>,
		cx: &mut Context<Self>,
	) -> impl IntoElement {
		let position = match menu {
			Menu::Submenu(sub) => {
				let list = &self.menu_scroll;
				let y = list
					.bounds_for_item(sub.row())
					.map_or(px(MENU_HEIGHT), |row| row.top() + list.offset().y - px(6.));
				gpui::point(list.bounds().right() + px(5.), y.max(px(MENU_HEIGHT)))
			}
			Menu::Bar(i) => gpui::point(
				px(MENU_LEFT + MENUS[..i].iter().map(|(_, width)| width).sum::<f32>()),
				px(MENU_HEIGHT),
			),
			Menu::Context(position)
			| Menu::Zoom(position)
			| Menu::Brush(position)
			| Menu::Mini(position) => position,
		};
		let mut frame = col()
			.occlude()
			.relative()
			.w(px(match menu {
				Menu::Submenu(Submenu::Recent) => 500.,
				Menu::Submenu(Submenu::Stack(..) | Submenu::Place(..) | Submenu::Remove(..)) => {
					240.
				}
				Menu::Zoom(_) | Menu::Mini(_) | Menu::Submenu(_) => 222.,
				_ => MENU_WIDTH,
			}))
			.p(px(5.))
			.rounded(px(6.))
			.bg(rgb(BG))
			.shadow_lg()
			.border_1()
			.border_color(rgb(LINE));
		let items = self.menu_items(menu);
		let top = if matches!(menu.parent_menu(), Menu::Context(_)) {
			0.
		} else {
			MENU_HEIGHT
		};
		let mut room = self.camera.height + self.camera.top + self.footer() - top - 24.;
		if matches!(menu, Menu::Context(_))
			&& let Some((name, details)) = self.stack_selection()
		{
			room -= 49.;
			frame = frame
				.child(
					col()
						.h(px(48.))
						.px(px(12.))
						.justify_center()
						.child(header(name).truncate())
						.child(muted(details).truncate()),
				)
				.child(rule());
		}
		let separate = |action| self.separate(menu, action);
		let separators = items.iter().filter(|item| separate(item.2)).count() as f32 * 7.;
		let row_height = ((room - separators) / items.len() as f32)
			.floor()
			.clamp(24., MENU_ROW);
		let scrolls = row_height * items.len() as f32 + separators > room;
		let submenu = matches!(menu, Menu::Submenu(_));
		let mut list = col()
			.id(("menu-entries", usize::from(submenu)))
			.max_h(px(room))
			.when(scrolls, |b| b.pr(px(14.)))
			.when(!submenu, |b| {
				b.overflow_y_scroll().track_scroll(&self.menu_scroll)
			});
		for (i, &(label, key, action)) in items.iter().enumerate() {
			let enabled = self.enabled(action);
			let highlighted = enabled && selected == Some(i);
			let secondary = if highlighted {
				BAR
			} else if enabled {
				MUTED
			} else {
				DISABLED
			};
			let checked = self.checked(action);
			let label = self.menu_label(menu, label, action);
			let key = if matches!(action, Action::Tool(ToolCommand::Clear))
				&& (!self.tools.region.is_empty() || self.selected_object().is_none())
			{
				"Del"
			} else {
				key
			};
			let content = if let Action::OpenRecent(index) = action {
				let path = &self.preferences.recent[index];
				let directory = path.parent().unwrap_or(Path::new(""));
				row()
					.gap(px(14.))
					.child(
						div()
							.flex_none()
							.max_w(px(255.))
							.truncate()
							.text_ellipsis_middle()
							.child(label),
					)
					.child(
						muted(directory.display().to_string())
							.text_color(rgb(secondary))
							.flex_1()
							.min_w_0()
							.text_right()
							.truncate()
							.text_ellipsis_start(),
					)
			} else {
				row()
					.gap(px(10.))
					.child(div().flex_1().min_w_0().truncate().child(label))
					.when(matches!(action, Action::OpenSubmenu(_)), |b| {
						b.child(icon("right", 14., secondary))
					})
					.when(!key.is_empty(), |b| {
						b.child(
							muted(shortcut_label(key))
								.flex_none()
								.text_color(rgb(secondary)),
						)
					})
			};
			let item = row()
				.flex_none()
				.h(px(row_height))
				.px(px(9.))
				.rounded(px(4.))
				.when(!enabled, |b| b.text_color(rgb(DISABLED)))
				.when(highlighted, |b| b.bg(rgb(accent(cx))).text_color(rgb(BAR)))
				.on_mouse_move(
					cx.listener(move |v, _, _, cx| v.hover_menu_item(menu, i, action, cx)),
				)
				.on_mouse_exit(cx.listener(move |v, _, _, cx| {
					if v.popup == Some(Popup::Menu(menu, Some(i))) {
						v.show_menu(menu, None, cx);
					}
				}))
				.on_mouse_up(
					MouseButton::Left,
					cx.listener(move |v, _, _, cx| v.act(action, cx)),
				)
				.child(row().w(px(20.)).flex_none().when(checked, |b| {
					b.child(icon(
						"check",
						15.,
						if highlighted { BAR } else { accent(cx) },
					))
				}))
				.child(content.flex_1().min_w_0());
			list = list.child(
				col()
					.flex_none()
					.when(separate(action), |b| b.child(rule().my(px(3.))))
					.child(item),
			);
		}
		let anchor = match menu {
			Menu::Context(_) => gpui::anchored().attach(
				Bounds::new(position, Default::default()),
				gpui::Anchor::BottomRight,
			),
			Menu::Submenu(_) => {
				let origin = gpui::point(self.menu_scroll.bounds().left() - px(5.), position.y);
				gpui::anchored().attach(
					Bounds::from_corners(origin, position),
					gpui::Anchor::TopRight,
				)
			}
			_ => gpui::anchored().position(position),
		}
		.snap_to_window_with_margin(px(5.));
		anchor.child(frame.child(col().relative().child(list).when(scrolls, |b| {
			b.child(scrollbar("menu-track", &self.menu_scroll))
		})))
	}
}

#[test]
fn menu_shortcuts_are_unique_and_submenus_return_to_their_own_row() {
	let mut shortcuts = std::collections::HashSet::new();
	for index in 0..MENUS.len() {
		let menu = Menu::Bar(index);
		for (row, &(_, shortcut, action)) in bar_items(menu).iter().enumerate() {
			if !shortcut.is_empty() {
				assert!(shortcuts.insert(shortcut), "{shortcut} used twice");
			}
			match action {
				Action::OpenSubmenu(sub) => {
					assert!(sub.parent() == menu);
					assert_eq!(sub.row(), row);
				}
				Action::Find => assert_eq!(shortcut, "Ctrl+F"),
				Action::Toggle(YIELDS) => assert_eq!(shortcut, "Y"),
				_ => {}
			}
		}
	}
}
#[test]
fn menu_navigation_skips_disabled_commands_in_both_directions() {
	assert_eq!(next_enabled(4, 2, false, |i| i == 0), Some(0));
	assert_eq!(next_enabled(4, 1, true, |i| i == 3), Some(3));
	assert_eq!(next_enabled(4, 1, false, |_| false), None);
}
