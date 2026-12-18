use super::*;
use crate::{
	biq::{Biq, Tag},
	forms::RULES,
	transfer::{self, Change, Import},
};
use gpui::ScrollHandle;

struct Review {
	expands: bool,
	conflicts: Vec<String>,
	scroll: ScrollHandle,
}
impl Review {
	fn choices(&self) -> Vec<(&'static str, Action)> {
		if self.conflicts.is_empty() {
			vec![
				("Convert and import", Action::ConfirmImport(false)),
				("Cancel", Action::BackToImport),
			]
		} else {
			vec![
				("Keep current", Action::ConfirmImport(false)),
				("Use imported", Action::ConfirmImport(true)),
				("Cancel", Action::BackToImport),
			]
		}
	}
}

#[derive(Clone, Copy, PartialEq, Eq)]
enum Focus {
	Categories,
	Positions,
	SelectAll,
	ClearAll,
	Cancel,
	Import,
}

struct Category {
	label: &'static str,
	tags: Vec<Tag>,
	group: bool,
}

pub(crate) struct ImportDialog {
	review: Option<Review>,
	name: String,
	data: Biq,
	items: Vec<Category>,
	focus: Focus,
	selected: Vec<Tag>,
	active: usize,
	positions: bool,
	scroll: ScrollHandle,
	details: ScrollHandle,
	message: String,
}
impl ImportDialog {
	pub(crate) fn close_action(&self) -> Action {
		if self.review.is_some() {
			Action::BackToImport
		} else {
			Action::Dismiss
		}
	}
	fn new(name: String, data: Biq) -> Self {
		let mut items = Vec::new();
		let mut group = |name, choices: Vec<(Tag, &'static str)>| {
			let available: Vec<_> = choices
				.into_iter()
				.filter(|(tag, _)| data.has(tag))
				.collect();
			if !available.is_empty() {
				items.push(Category {
					label: name,
					tags: available.iter().map(|p| p.0).collect(),
					group: true,
				});
				items.extend(available.into_iter().map(|(tag, label)| Category {
					label,
					tags: vec![tag],
					group: false,
				}));
			}
		};
		group(
			"Map",
			vec![
				(b"WMAP", "World map"),
				(b"CITY", "Cities"),
				(b"CLNY", "Colonies and installations"),
				(b"SLOC", "Starting locations"),
				(b"UNIT", "Units on map"),
			],
		);
		group(
			"Scenario and players",
			vec![(b"GAME", "Scenario data"), (b"LEAD", "Player data")],
		);
		group(
			"Rules",
			RULES
				.iter()
				.map(|&(topic, label)| {
					let Topic::Rule(tag) = topic else {
						unreachable!()
					};
					(tag, label)
				})
				.collect(),
		);
		Self {
			review: None,
			name,
			data,
			items,
			selected: Vec::new(),
			focus: Focus::Categories,
			active: 0,
			positions: false,
			scroll: ScrollHandle::new(),
			details: ScrollHandle::new(),
			message: String::new(),
		}
	}
	fn plan(&self) -> Import<'_> {
		Import {
			source: &self.data,
			selected: &self.selected,
			positions: self.positions,
		}
	}
	fn select_all(&mut self, select: bool) {
		self.message.clear();
		self.selected.clear();
		if select {
			self.selected.extend(
				self.items
					.iter()
					.filter(|item| item.group)
					.flat_map(|item| item.tags.iter().copied()),
			);
		} else if self.focus == Focus::Import {
			self.focus = Focus::Categories;
		}
	}
	fn tab(&mut self, back: bool) {
		let mut stops = vec![
			Focus::Categories,
			Focus::Positions,
			Focus::SelectAll,
			Focus::ClearAll,
			Focus::Cancel,
		];
		if !self.selected.is_empty() {
			stops.push(Focus::Import);
		}
		self.focus = tab_target(&stops, self.focus, back);
		match self.focus {
			Focus::Categories => self.scroll.scroll_to_item(self.active),
			Focus::Positions => self.details.scroll_to_item(3),
			_ => {}
		}
	}
	fn toggle(&mut self, i: usize) {
		self.message.clear();
		self.active = i;
		self.focus = Focus::Categories;
		let tags = &self.items[i].tags;
		let remove = tags.iter().all(|t| self.selected.contains(t));
		for tag in tags {
			self.selected.retain(|t| t != tag);
			if !remove {
				self.selected.push(tag);
			}
		}
	}
}

impl Editor {
	pub(crate) fn import_file(&mut self, path: &Path) {
		match Document::read_source(&self.root, path) {
			Ok(doc) => {
				self.import = Some(ImportDialog::new(title(path), doc.data().clone()));
				self.popup = Some(Popup::Import);
			}
			Err(e) => self.show_error(format!("{e:#}")),
		}
	}
	pub(crate) fn import_command(&mut self, action: Action) {
		let pane = self.import.as_mut().unwrap();
		self.popup = Some(Popup::Import);
		match action {
			Action::SelectImport(i) => pane.toggle(i),
			Action::MatchPositions => {
				pane.focus = Focus::Positions;
				pane.positions = !pane.positions;
				pane.message.clear();
			}
			Action::ImportAll(select) => pane.select_all(select),
			Action::BackToImport => {
				pane.review = None;
			}
			Action::ApplyImport | Action::ConfirmImport(_) => {
				let view = self.view.as_mut().unwrap();
				let target = view.document.data();
				let choice = if let Action::ConfirmImport(use_incoming) = action {
					pane.review = None;
					Some(use_incoming)
				} else {
					let plan = pane.plan();
					let expands = plan.expands(target);
					let conflicts = plan
						.artwork(target, false)
						.map(|a| a.conflicts)
						.unwrap_or_default();
					if expands || !conflicts.is_empty() {
						let review = Review {
							expands,
							conflicts,
							scroll: ScrollHandle::new(),
						};
						self.confirm_choice = review.choices().len() - 1;
						pane.review = Some(review);
						return;
					}
					None
				};
				let plan = pane.plan();
				let draft = std::panic::catch_unwind(|| {
					plan.apply_with_artwork(target, &view.defaults, choice)
				})
				.unwrap_or_else(|_| {
					Err(anyhow::anyhow!(
						"This scenario uses an unsupported record format."
					))
				});
				if let Err(e) = draft.and_then(|data| view.apply(&self.root, data)) {
					pane.message = format!("{e:#}");
					return;
				}
				let replaced = pane.selected.contains(&b"WMAP");
				self.import = None;
				self.popup = None;
				self.tools = Tools::default();
				self.changed_world(replaced);
			}
			_ => unreachable!(),
		}
	}
	pub(crate) fn import_key(&mut self, event: &KeyDownEvent, cx: &mut Context<Self>) {
		let key = event.keystroke.key.as_str();
		let mods = event.keystroke.modifiers;
		let pane = self.import.as_mut().unwrap();
		if let Some(review) = &pane.review {
			if matches!(key, "pageup" | "pagedown") {
				scroll_page(&review.scroll, key == "pageup");
				cx.notify();
			} else if key == "escape" {
				self.act(Action::BackToImport, cx);
			} else {
				let choices = review.choices();
				self.choice_key(key, mods.shift, &choices, cx);
			}
			return;
		}
		let a = match key {
			"escape" => Action::Dismiss,
			"a" if mods.secondary(cx) => Action::ImportAll(!mods.shift),
			"p" if mods.alt => Action::MatchPositions,
			"tab" => {
				pane.tab(mods.shift);
				cx.notify();
				return;
			}
			"enter" if mods.secondary(cx) && !pane.selected.is_empty() => Action::ApplyImport,
			"enter" | "space" => match pane.focus {
				Focus::SelectAll => Action::ImportAll(true),
				Focus::ClearAll => Action::ImportAll(false),
				Focus::Cancel => Action::Dismiss,
				Focus::Positions if key == "space" => Action::MatchPositions,
				Focus::Categories if key == "space" && !pane.items.is_empty() => {
					Action::SelectImport(pane.active)
				}
				_ if key == "enter" && !pane.selected.is_empty() || pane.focus == Focus::Import => {
					Action::ApplyImport
				}
				_ => return,
			},
			"pageup" | "pagedown" if mods.shift || pane.focus == Focus::Positions => {
				scroll_page(&pane.details, key == "pageup");
				cx.notify();
				return;
			}
			_ if pane.focus == Focus::Categories => {
				let page = (f32::from(pane.scroll.bounds().size.height) / 34.)
					.floor()
					.max(1.) as usize;
				if let Some(i) = list_target(key, pane.active, pane.items.len(), page) {
					pane.active = i;
					pane.scroll.scroll_to_item(i);
					cx.notify();
				}
				return;
			}
			_ => return,
		};
		self.act(a, cx);
	}
	pub(crate) fn change_dialog(&mut self, mut change: Change) {
		let data = self.view.as_ref().unwrap().document.data();
		if change == Change::ExpandRoster && data.has(b"XCIV") {
			change = Change::StandardRoster;
		}
		if change == Change::CustomizeRules && !transfer::inherited(data) {
			change = Change::ClearRules;
		}
		if change == Change::CustomizePlayers && data.has(b"LEAD") {
			change = Change::ClearPlayers;
		}
		self.popup = Some(Popup::Change(change));
		self.confirm_choice = usize::from(!matches!(
			change,
			Change::CustomizeRules | Change::CustomizePlayers
		));
	}
	pub(crate) fn apply_change(&mut self, change: Change) {
		let view = self.view.as_mut().unwrap();
		let before = view.document.data().clone();
		let result = change
			.apply(&before, &view.defaults)
			.and_then(|draft| view.apply(&self.root, draft));
		match result {
			Err(e) => self.show_error(format!("{e:#}")),
			Ok(()) => {
				self.tools.reconcile(&before, &view.catalog());
				self.changed_world(false);
				if change == Change::CustomizePlayers {
					self.edit_settings(Topic::Players);
				}
				if change == Change::CustomizeRules {
					self.edit_settings(Topic::Rule(b"RULE"));
				}
			}
		}
	}
	pub(super) fn change_window(&self, change: Change, cx: &mut Context<Self>) -> Div {
		let extra = change == Change::ExpandRoster
			&& roster::needs_expansion(self.view.as_ref().unwrap().document.data());
		dialog_panel(480.)
			.child(dialog_title(change.title()))
			.when(extra, |b| {
				b.child("The original editor saved an extra civilization that the game skips in this format. Conversion keeps its unit access separate from the barbarians.")
			})
			.child(change.prompt())
			.child(self.choice_buttons(&self.responses(Popup::Change(change)), cx))
	}
	pub(super) fn import_window(&self, height: f32, cx: &mut Context<Self>) -> Div {
		let pane = self.import.as_ref().unwrap();
		if let Some(review) = &pane.review {
			let title = if review.expands {
				"Convert and import?"
			} else {
				"Which artwork should the scenario use?"
			};
			let n = review.conflicts.len();
			return dialog_panel(530.)
				.child(dialog_title(title))
				.when(review.expands, |b| {
					b.child("Importing these civilizations converts this scenario to BIQ 13.00. The original game and editor cannot read it. Save will suggest a separate file.")
				})
				.when(n > 0, |b| {
					b.child(if n == 1 { "One entry has different artwork paths in these files.".to_string() } else { format!("{n} entries have different artwork paths in these files.") })
						.child(div().relative()
							.child(div().max_h(px(144.)).id("artwork-conflicts")
								.pr(px(12.)).track_scroll(&review.scroll).overflow_y_scroll()
								.child(muted(review.conflicts.join(", "))))
							.child(scrollbar("conflicts-track", &review.scroll)))
						.child("This choice only affects those entries. The scenario keeps the other artwork from both files.")
				})
				.child(self.choice_buttons(&review.choices(), cx));
		}
		let target = self.view.as_ref().unwrap().document.data();
		let expands = pane.plan().expands(target);
		let mut list = col()
			.gap(px(2.))
			.id("selection")
			.track_scroll(&pane.scroll)
			.overflow_y_scroll()
			.min_h_0()
			.flex_1();
		for (i, category) in pane.items.iter().enumerate() {
			let Category { label, tags, group } = category;
			let group = *group;
			let n = tags.iter().filter(|t| pane.selected.contains(t)).count();
			list = list.child(
				button(cx, format!("include-{i}"), Action::SelectImport(i))
					.h(px(32.))
					.w_full()
					.flex_none()
					.gap(px(9.))
					.justify_start()
					.when(group, |b| b.font_weight(FontWeight::SEMIBOLD))
					.when(!group, |b| b.pl(px(30.)))
					.focus_ring(pane.focus == Focus::Categories && i == pane.active, cx)
					.when(pane.focus == Focus::Categories && i == pane.active, |b| {
						b.bg(rgb(ACTIVE))
					})
					.child(if n > 0 && n < tags.len() {
						properties::mark(cx, false)
							.bg(rgb(accent(cx)))
							.border_color(rgb(accent(cx)))
							.child(icon("minus", 12., BAR))
					} else {
						properties::mark(cx, n == tags.len())
					})
					.child(*label)
					.when(group, |b| {
						b.child(div().flex_1())
							.child(muted(format!("{n} / {}", tags.len())))
					}),
			);
		}
		let selected = match pane.selected.len() {
			1 => "1 category selected".to_string(),
			n => format!("{n} categories selected"),
		};
		let mut info = col()
			.gap(px(14.))
			.flex_1()
			.min_w_0()
			.child(header(selected))
			.child("Import replaces these categories in the current scenario.")
			.child(muted("The editor matches entries by name and Civilopedia entry. Include related categories if the rules differ."))
			.child(
				button(cx, "positions", Action::MatchPositions)
					.gap(px(8.))
					.justify_start()
					.child(properties::mark(cx, pane.positions))
					.child("Match by position instead")
					.tooltip(tip("Match by position (Alt+P)"))
					.focus_ring(pane.focus == Focus::Positions, cx),
			);
		if pane.positions {
			info = info.child(
				div().text_color(rgb(TEXT)).child("Use only when both lists have the same order. Renamed entries will be treated as the same thing."),
			);
		}
		if transfer::inherited(target)
			&& crate::forms::rule_tags().any(|tag| pane.selected.contains(&tag))
		{
			info = info.child(muted(
				"Importing any rules creates a full custom set. Unselected categories use the installed rules.",
			));
		}
		if expands {
			info = info.child(
				"These civilizations require BIQ 13.00. The original game and editor cannot read that format.",
			);
		}
		dialog_panel(750.)
			.h(px((height - 48.).min(760.)))
			.child(
				row()
					.flex_none()
					.gap(px(9.))
					.child(
						div()
							.truncate()
							.flex_1()
							.child(dialog_title(format!("Import from {}", pane.name)).truncate()),
					)
					.child(help_button(cx))
					.child(self.command(cx, "cross", Action::Dismiss)),
			)
			.child(rule())
			.child(
				row()
					.flex_1()
					.items_start()
					.min_h_0()
					.gap(px(20.))
					.child(
						col()
							.relative()
							.w(px(347.))
							.pr(px(10.))
							.h_full()
							.child(list)
							.child(scrollbar("import-track", &pane.scroll)),
					)
					.child(
						col()
							.relative()
							.flex_1()
							.min_w_0()
							.h_full()
							.child(
								info.id("import-details")
									.pr(px(10.))
									.h_full()
									.track_scroll(&pane.details)
									.overflow_y_scroll(),
							)
							.child(scrollbar("import-details-track", &pane.details)),
					),
			)
			.when(!pane.message.is_empty(), |b| {
				b.child(div().text_color(rgb(TEXT)).child(pane.message.clone()))
			})
			.child(rule())
			.child(
				row()
					.gap(px(7.))
					.flex_none()
					.child(
						dialog_button(cx, "all", Action::ImportAll(true), true)
							.focus_ring(pane.focus == Focus::SelectAll, cx)
							.tooltip(tip("Select all (Ctrl+A)"))
							.child("Select all"),
					)
					.child(
						dialog_button(cx, "none", Action::ImportAll(false), true)
							.focus_ring(pane.focus == Focus::ClearAll, cx)
							.tooltip(tip("Clear all (Ctrl+Shift+A)"))
							.child("Clear all"),
					)
					.child(div().flex_1())
					.child(
						dialog_button(cx, "cancel", Action::Dismiss, true)
							.focus_ring(pane.focus == Focus::Cancel, cx)
							.child("Cancel"),
					)
					.child(
						if pane.selected.is_empty() {
							dialog_button(cx, "import", Action::ApplyImport, false)
						} else {
							primary(cx, "import", Action::ApplyImport)
								.primary_focus(pane.focus == Focus::Import)
								.tooltip(tip("Import (Ctrl+Enter)"))
						}
						.child(if expands {
							"Convert and import"
						} else {
							"Import"
						}),
					),
			)
	}
}

#[test]
#[ignore = "requires Conquests rules"]
fn toggling_a_partial_group_completes_it_and_select_all_has_no_duplicates() {
	let view = ScenarioView::fresh(&crate::tests::install(), true).unwrap();
	let mut dialog = ImportDialog::new(String::new(), view.defaults);
	let dialog_data = dialog
		.items
		.iter()
		.position(|c| c.group && c.tags.len() > 1)
		.unwrap();
	dialog.toggle(dialog_data + 1);
	assert_eq!(dialog.selected.len(), 1);
	dialog.toggle(dialog_data);
	assert_eq!(dialog.selected, dialog.items[dialog_data].tags);
	dialog.toggle(dialog_data);
	assert!(dialog.selected.is_empty());
	dialog.select_all(true);
	dialog.select_all(true);
	assert_eq!(
		dialog.selected.len(),
		dialog.items.iter().filter(|c| !c.group).count()
	);
	for c in dialog.items.iter().filter(|c| !c.group) {
		assert!(dialog.selected.contains(&c.tags[0]));
	}
	dialog.tab(true);
	assert!(dialog.focus == Focus::Import);
	dialog.select_all(false);
	assert!(dialog.focus == Focus::Categories);
	dialog.tab(true);
	assert!(dialog.focus == Focus::Cancel);
	dialog.review = Some(Review {
		expands: true,
		conflicts: Vec::new(),
		scroll: ScrollHandle::new(),
	});
	assert!(matches!(dialog.close_action(), Action::BackToImport));
}
