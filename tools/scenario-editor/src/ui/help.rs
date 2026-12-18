mod articles;
use super::*;
use articles::ARTICLES;
use gpui::ScrollHandle;

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
enum Page {
	Start,
	Files,
	Import,
	World,
	Crop,
	Find,
	Paint,
	Rivers,
	Objects,
	Cities,
	Units,
	Players,
	Scenario,
	Alliances,
	Rules,
	Roster,
	Assets,
	View,
	Keyboard,
	About,
}

struct Article {
	page: Page,
	title: &'static str,
	steps: &'static [(&'static str, &'static str)],
}
struct ArticleMatch {
	article: &'static Article,
	score: u8,
	section: Option<usize>,
}
impl Article {
	fn find(&'static self, query: &str) -> Option<ArticleMatch> {
		let mut score = rank(self.title, query);
		let mut section = None;
		if !query.is_empty() {
			let mut text = self.title.to_lowercase();
			for (i, &(heading, detail)) in self.steps.iter().enumerate() {
				let heading = shortcut_label(heading);
				let paragraph = format!("{heading} {}", shortcut_label(detail)).to_lowercase();
				let relevance = if rank(&heading, query).is_some() {
					5
				} else if paragraph.contains(query) {
					6
				} else if query
					.split_whitespace()
					.all(|word| paragraph.contains(word))
				{
					7
				} else {
					text.push(' ');
					text.push_str(&paragraph);
					continue;
				};
				if score.is_none_or(|s| relevance < s) {
					score = Some(relevance);
					section = Some(i);
				}
			}
			if score.is_none() && query.split_whitespace().all(|word| text.contains(word)) {
				score = Some(8);
			}
		}
		Some(ArticleMatch {
			article: self,
			score: score?,
			section,
		})
	}
}

pub(crate) struct Guide {
	previous: Option<Popup>,
	inputs: Inputs,
	matches: Vec<ArticleMatch>,
	index: usize,
	list: ScrollHandle,
	body: ScrollHandle,
}
impl Guide {
	fn select(&mut self, index: usize) {
		self.index = index;
		self.list.scroll_to_item(index);
		self.body = ScrollHandle::new();
		if let Some(i) = self.matches.get(index).and_then(|m| m.section) {
			self.body.scroll_to_top_of_item(i);
		}
	}
	pub(crate) fn filter_changed(&mut self, query: &str) {
		self.matches = Self::matches(query);
		self.select(0);
	}
	fn matches(query: &str) -> Vec<ArticleMatch> {
		let query = query.trim().to_lowercase();
		let mut matches: Vec<_> = ARTICLES.iter().filter_map(|a| a.find(&query)).collect();
		matches.sort_by_key(|m| m.score);
		matches
	}
	fn change(change: Change) -> Page {
		match change {
			Change::ExpandRoster | Change::StandardRoster => Page::Roster,
			Change::CustomizePlayers | Change::ClearPlayers | Change::ResetPlayers => Page::Players,
			Change::CustomizeRules | Change::ClearRules | Change::RestoreRules => Page::Rules,
			Change::RemoveMap => Page::World,
		}
	}
	fn placement(placement: Placement) -> Page {
		match placement {
			Placement::City(_) => Page::Cities,
			Placement::Unit(_) => Page::Units,
			Placement::Structure(_) | Placement::Start => Page::Objects,
		}
	}
	fn target(target: Target) -> Page {
		match target {
			Target::One(Object { tag: b"CITY", .. }) => Page::Cities,
			Target::One(Object { tag: b"UNIT", .. }) | Target::Stack(_) => Page::Units,
			_ => Page::Objects,
		}
	}
	fn brush(kind: Kind) -> Page {
		if matches!(kind, Kind::Overlay(_)) {
			Page::Rivers
		} else {
			Page::Paint
		}
	}
	fn topic(topic: Topic) -> Page {
		match topic {
			Topic::Units(_) => Page::Units,
			Topic::Players => Page::Players,
			Topic::Alliances => Page::Alliances,
			Topic::Rule(b"RACE") => Page::Roster,
			Topic::Rule(_) => Page::Rules,
			Topic::Map(task) => match task {
				Task::Place(kind, ..) => Self::placement(kind),
				Task::Assign(target) => Self::target(target),
				Task::Active(_) => Page::Objects,
				Task::Overview(_) => Page::View,
				Task::Paint(brush) => Self::brush(brush.kind),
				Task::Tile(_) => Page::Paint,
				Task::Crop => Page::Crop,
				_ => Page::World,
			},
			_ => Page::Scenario,
		}
	}
}

impl Editor {
	fn selection_help(&self) -> Page {
		self.selected_object()
			.map_or(Page::Paint, |o| Guide::target(Target::One(o)))
	}
	fn menu_help(&self, menu: Menu, item: Option<usize>) -> Page {
		let action = item.and_then(|i| self.menu_items(menu).get(i).map(|e| e.2));
		match action {
			Some(Action::Settings(topic)) => Guide::topic(topic),
			Some(Action::Import) => Page::Import,
			Some(Action::Find | Action::Prev | Action::Next) => Page::Find,
			Some(Action::Change(change)) => Guide::change(change),
			Some(Action::CheckAssets) => Page::Assets,
			Some(Action::About) => Page::About,
			Some(Action::EditSelection) => self.selection_help(),
			Some(Action::Undo | Action::Redo | Action::OpenSubmenu(Submenu::Recent)) => Page::Files,
			Some(Action::OpenSubmenu(Submenu::Redistribute)) => Page::World,
			Some(Action::OpenSubmenu(Submenu::Place(..))) => Page::Objects,
			Some(Action::OpenSubmenu(Submenu::Stack(..))) => Page::Units,
			Some(Action::OpenSubmenu(Submenu::Remove(..))) => Page::Rivers,
			Some(Action::Tool(cmd)) => match cmd {
				ToolCommand::Paint(kind) => Guide::brush(kind),
				ToolCommand::Place(kind, _) => Guide::placement(kind),
				ToolCommand::Edit(o) => Guide::target(Target::One(o)),
				ToolCommand::Move(t) | ToolCommand::Delete(t) => Guide::target(t),
				ToolCommand::ChooseUnit | ToolCommand::CutStack | ToolCommand::CopyStack => {
					Page::Units
				}
				ToolCommand::Active => Page::Objects,
				ToolCommand::RemoveOverlay(_) | ToolCommand::Camp => Page::Rivers,
				ToolCommand::Select => Page::View,
				_ => Page::Paint,
			},
			Some(_) if matches!(menu, Menu::Context(_)) => Page::View,
			_ => match menu {
				Menu::Bar(0) | Menu::Submenu(Submenu::Recent) => Page::Files,
				Menu::Bar(1) | Menu::Brush(_) => Page::Paint,
				Menu::Bar(3) | Menu::Submenu(Submenu::Redistribute) => Page::World,
				Menu::Bar(4) => Page::Scenario,
				Menu::Bar(5) => Page::Rules,
				Menu::Bar(6) => Page::Start,
				Menu::Submenu(Submenu::Stack(..)) => Page::Units,
				Menu::Submenu(Submenu::Remove(..)) => Page::Rivers,
				Menu::Submenu(Submenu::Place(..)) => Page::Objects,
				Menu::Context(_) => self.selection_help(),
				_ => Page::View,
			},
		}
	}
	fn help_page(&self, from: Option<Popup>) -> Page {
		match from {
			Some(Popup::Book) => {
				let book = self.book.as_ref().unwrap();
				if book.choosing_artwork() {
					Page::Assets
				} else {
					Guide::topic(book.topic())
				}
			}
			Some(Popup::Properties(_)) => Page::Cities,
			Some(Popup::Import) => Page::Import,
			Some(Popup::Revert | Popup::Confirm | Popup::Unapplied(_) | Popup::Error) => {
				Page::Files
			}
			Some(Popup::Paint) => Page::Paint,
			Some(Popup::Options) => Page::View,
			Some(Popup::Assets) => Page::Assets,
			Some(Popup::Change(change)) => Guide::change(change),
			Some(Popup::Find) if self.finder.as_ref().unwrap().stack() => Page::Units,
			Some(Popup::Find) => Page::Find,
			Some(Popup::Menu(menu, item)) => self.menu_help(menu, item),
			_ if self.view.as_ref().is_none_or(|v| v.world.is_none()) => Page::Start,
			_ if self.tools.pane == Pane::Mini => Page::View,
			_ if self.tools.pane == Pane::Inspector => self.selection_help(),
			_ => match self.tools.mode {
				Mode::Paint(b) => Guide::brush(b.kind),
				Mode::Place(p) => Guide::placement(p),
				Mode::Move(t) => Guide::target(t),
				Mode::Select => Page::View,
			},
		}
	}
	pub(crate) fn show_help(&mut self, from: Option<Popup>, about: bool) {
		let page = if about {
			Page::About
		} else {
			self.help_page(from)
		};
		let index = ARTICLES.iter().position(|a| a.page == page).unwrap();
		let mut guide = Guide {
			previous: from.filter(|p| !matches!(p, Popup::Menu(..))),
			inputs: std::mem::take(&mut self.inputs),
			matches: Guide::matches(""),
			index,
			list: ScrollHandle::new(),
			body: ScrollHandle::new(),
		};
		guide.select(index);
		self.guide = Some(guide);
		self.popup = Some(Popup::Help);
	}
	pub(crate) fn hide_help(&mut self) {
		let guide = self.guide.take().unwrap();
		self.inputs = guide.inputs;
		self.popup = guide.previous;
	}
	pub(crate) fn help_key(
		&mut self,
		event: &KeyDownEvent,
		window: &mut Window,
		cx: &mut Context<Self>,
	) {
		let guide = self.guide.as_mut().unwrap();
		let key = event.keystroke.key.as_str();
		let active = self.inputs.active;
		let mods = event.keystroke.modifiers;
		let n = guide.matches.len();
		match key {
			"escape" => self.act(Action::Dismiss, cx),
			"enter" | "space" if active == Field::Cancel => self.act(Action::Dismiss, cx),
			"tab" => {
				let stops: &[_] = if n > 0 {
					&[Field::Name, Field::List, Field::Article, Field::Cancel]
				} else {
					&[Field::Name, Field::Cancel]
				};
				self.inputs.focus(tab_target(stops, active, mods.shift));
				if self.inputs.active == Field::List {
					guide.list.scroll_to_item(guide.index);
				}
			}
			"f" if mods.secondary(cx) => self.inputs.focus(Field::Name),
			"enter" if n > 0 && active == Field::Name => self.inputs.focus(Field::List),
			"enter" if active == Field::List => self.inputs.focus(Field::Article),
			"pageup" | "pagedown" => scroll_page(&guide.body, key == "pageup"),
			"space" if active == Field::Article => scroll_page(&guide.body, mods.shift),
			"up" | "down" | "home" | "end" if active == Field::Article => {
				scroll_text(&guide.body, key)
			}
			"up" | "down" | "home" | "end"
				if active == Field::List
					|| active == Field::Name
						&& (!matches!(key, "home" | "end")
							|| self.inputs.field(Field::Name).text.is_empty()) =>
			{
				if let Some(i) = list_target(key, guide.index, n, 1)
					&& i != guide.index
				{
					guide.select(i);
				}
			}
			_ => self.input_key(event, window, cx),
		}
		cx.notify();
	}
	pub(super) fn help_window(&self, height: f32, keyboard: bool, cx: &mut Context<Self>) -> Div {
		let guide = self.guide.as_ref().unwrap();
		let current = guide.matches.get(guide.index);
		let focused = |field| keyboard && self.inputs.active == field;
		let mut list = col()
			.id("help-topics")
			.flex_none()
			.w(px(250.))
			.h_full()
			.px(px(9.))
			.pr(px(14.))
			.gap(px(2.))
			.track_scroll(&guide.list)
			.overflow_y_scroll();
		for (i, hit) in guide.matches.iter().enumerate() {
			let a = hit.article;
			list = list.child(
				control(a.title)
					.relative()
					.justify_start()
					.flex_none()
					.focus_ring(i == guide.index && focused(Field::List), cx)
					.when(i == guide.index, |b| {
						b.bg(rgb(ACTIVE)).child(selection_marker(cx))
					})
					.on_click(cx.listener(move |editor, _, _, cx| {
						editor.inputs.focus(Field::List);
						editor.guide.as_mut().unwrap().select(i);
						cx.notify();
					}))
					.child(a.title),
			);
		}
		let mut body = col()
			.id("help-text")
			.h_full()
			.flex_1()
			.min_w_0()
			.px(px(18.))
			.pr(px(22.))
			.pb(px(16.))
			.gap(px(16.))
			.track_scroll(&guide.body)
			.overflow_y_scroll();
		let title = current.map_or("No topics found", |m| m.article.title);
		if let Some(hit) = current {
			for (i, &(heading, detail)) in hit.article.steps.iter().enumerate() {
				body = body.child(
					col()
						.flex_none()
						.gap(px(4.))
						.when(hit.section == Some(i), |b| {
							b.border_l_2().border_color(rgb(accent(cx))).pl(px(10.))
						})
						.child(
							header(shortcut_label(heading))
								.text_size(px(14.))
								.line_height(px(20.)),
						)
						.child(div().line_height(px(21.)).child(shortcut_label(detail))),
				);
			}
		}
		col()
			.w(px(928.))
			.max_w(gpui::relative(0.96))
			.h(px((height - 48.).min(780.)))
			.rounded(px(9.))
			.bg(rgb(BG))
			.shadow_lg()
			.border_1()
			.border_color(rgb(LINE))
			.overflow_hidden()
			.child(
				row()
					.gap(px(12.))
					.p(px(14.))
					.flex_none()
					.child(dialog_title("Scenario editor help"))
					.child(div().flex_1())
					.child(muted("Search topics"))
					.child(div().w(px(260.)).child(self.input_field(Field::Name, cx)))
					.child(self.command(cx, "cross", Action::Dismiss)),
			)
			.child(rule())
			.child(
				row()
					.flex_1()
					.min_h_0()
					.child(
						div()
							.relative()
							.flex_none()
							.h_full()
							.py(px(9.))
							.bg(rgb(BAR))
							.child(list)
							.child(scrollbar("topics-track", &guide.list)),
					)
					.child(
						col()
							.relative()
							.flex_1()
							.min_w_0()
							.h_full()
							.focus_ring(focused(Field::Article), cx)
							.when(current.is_some(), |b| {
								b.on_mouse_down(
									MouseButton::Left,
									cx.listener(|v, _, _, cx| {
										v.inputs.focus(Field::Article);
										cx.notify();
									}),
								)
							})
							.child(
								dialog_title(title)
									.text_size(px(20.))
									.line_height(px(25.))
									.px(px(18.))
									.py(px(14.))
									.flex_none(),
							)
							.child(
								col()
									.relative()
									.flex_1()
									.min_h_0()
									.child(body)
									.child(scrollbar("help-track", &guide.body)),
							),
					),
			)
			.child(rule())
			.child(
				row()
					.px(px(15.))
					.py(px(9.))
					.flex_none()
					.justify_end()
					.child(
						dialog_button(cx, "close", Action::Dismiss, true)
							.focus_ring(focused(Field::Cancel), cx)
							.child("Close"),
					),
			)
	}
}

#[test]
fn help_search_finds_actions_and_their_context() {
	assert_eq!(Guide::matches("").len(), ARTICLES.len());
	for (text, page) in [
		("Palace", Page::Cities),
		("63 Civilization", Page::Roster),
		("shift river", Page::Rivers),
		("Unassigned", Page::Players),
	] {
		assert!(Guide::matches(text).iter().any(|m| m.article.page == page));
	}
}

#[test]
fn help_opens_the_matching_section_and_uses_platform_shortcuts() {
	for (query, page) in [
		("Palace", Page::Cities),
		("Ctrl+F", Page::Find),
		("Ctrl+L", Page::Units),
		("F12", Page::Crop),
		("Redistribute", Page::World),
		("yields", Page::View),
	] {
		let results = Guide::matches(&shortcut_label(query));
		assert_eq!(results[0].article.page, page, "{query}");
		assert!(results[0].section.is_some(), "{query}");
	}
	assert!(Guide::matches("no-such-topic").is_empty());
}

#[test]
fn help_covers_settings_and_conversion_prompts() {
	for &(topic, _) in crate::forms::SETUP.iter().chain(crate::forms::RULES) {
		assert!(ARTICLES.iter().any(|a| a.page == Guide::topic(topic)));
	}
	assert_eq!(Guide::topic(Topic::Map(Task::Crop)), Page::Crop);
	assert_eq!(
		Guide::topic(Topic::Map(Task::Assign(Target::Stack(0)))),
		Page::Units
	);
	assert_eq!(Guide::change(Change::StandardRoster), Page::Roster);
	assert_eq!(Guide::change(Change::ClearPlayers), Page::Players);
}
