use super::*;
use gpui::{ScrollStrategy, UniformListScrollHandle, uniform_list};

pub(super) fn rank(name: &str, query: &str) -> Option<u8> {
	if query.is_empty() {
		return Some(0);
	}
	let label = name.to_lowercase();
	Some(if label == query {
		0
	} else if let Some(pos) = label.find(query) {
		if pos == 0 {
			1
		} else if !label[..pos].ends_with(char::is_alphanumeric) {
			2
		} else {
			3
		}
	} else if query.split_whitespace().all(|word| label.contains(word)) {
		4
	} else {
		return None;
	})
}

struct Entry {
	tile: usize,
	object: Option<Object>,
	name: String,
	detail: String,
}
#[derive(Default)]
pub(crate) struct Finder {
	stack: bool,
	entries: Vec<Rc<Entry>>,
	matches: Vec<Rc<Entry>>,
	current: usize,
	scroll: UniformListScrollHandle,
}

fn coordinates(query: &str) -> Option<(i32, i32)> {
	let (x, y) = query
		.split_once(',')
		.or_else(|| query.split_once(char::is_whitespace))?;
	Some((x.trim().parse().ok()?, y.trim().parse().ok()?))
}

impl Finder {
	fn new(view: &ScenarioView, stack: Option<usize>, current: Option<Object>) -> Self {
		let world = view.world.as_ref().unwrap();
		let catalog = view.catalog();
		let mut entries = Vec::new();
		let tiles = stack.map_or(0..world.cells.len(), |i| i..i + 1);
		for tile in tiles {
			let cell = &world.cells[tile];
			let mut add = |object, name, detail| {
				entries.push(Rc::new(Entry {
					tile,
					object: Some(object),
					name,
					detail,
				}))
			};
			if stack.is_none() {
				if let Some(c) = world.city(cell) {
					add(
						Object {
							tag: b"CITY",
							id: c.id.0,
						},
						view.document.city_label(c.id),
						format!("City · {}", c.owner),
					);
				}
				if let Some(start) = &cell.start {
					add(
						start.object,
						"Starting location".into(),
						start.owner.clone(),
					);
				}
				if let Some(o) = cell.structure {
					add(o, o.name(&catalog), o.owner(catalog.data).label(&catalog));
				}
			}
			for (i, u) in cell.units.iter().enumerate() {
				let name = if stack.is_some() {
					format!("{}. {}", i + 1, u.name)
				} else {
					u.name.clone()
				};
				let mut detail = format!("{} · {}", u.owner, u.experience);
				if stack.is_none() && cell.units.len() > 1 {
					detail.push_str(&format!(" · Unit {} of {}", i + 1, cell.units.len()));
				}
				add(
					Object {
						tag: b"UNIT",
						id: u.id,
					},
					name,
					detail,
				);
			}
		}
		let index = entries
			.iter()
			.position(|e| e.object == current)
			.unwrap_or_default();
		let mut finder = Self {
			stack: stack.is_some(),
			matches: entries.clone(),
			entries,
			..Default::default()
		};
		finder.select(index);
		finder
	}
	fn select(&mut self, index: usize) {
		self.current = index;
		if !self.matches.is_empty() {
			self.scroll.scroll_to_item(index, ScrollStrategy::Nearest);
		}
	}
	fn empty_message(&self, query: &str, world: &World) -> String {
		if !self.stack {
			if query.is_empty() {
				return "No objects on this map. Enter tile coordinates, such as 0, 0.".into();
			}
			if let Some((x, y)) = coordinates(query) {
				if !(0..world.width).contains(&x) || !(0..world.height).contains(&y) {
					return format!(
						"Outside the map. Columns run from 0 to {} and rows from 0 to {}.",
						world.width - 1,
						world.height - 1
					);
				}
				return "No tile here. Use two even numbers or two odd numbers.".into();
			}
		}
		"No matches".into()
	}
	fn filter(&mut self, query: &str, world: &World) {
		let query = query.trim().to_lowercase();
		let mut matches = Vec::new();
		if !self.stack
			&& let Some((x, y)) = coordinates(&query)
		{
			if let Some(tile) = world.index(x, y) {
				matches.push((
					0,
					Rc::new(Entry {
						tile,
						object: None,
						name: world.cells[tile].name.clone(),
						detail: "Tile".into(),
					}),
				));
				matches.extend(
					self.entries
						.iter()
						.filter(|e| e.tile == tile)
						.map(|e| (1, e.clone())),
				);
			}
		} else {
			for e in &self.entries {
				if let Some(rank) = rank(&format!("{} {}", e.name, e.detail), &query) {
					matches.push((rank, e.clone()));
				}
			}
			matches.sort_by_key(|r| r.0);
		}
		self.matches = matches.into_iter().map(|(_, e)| e).collect();
		self.select(0);
	}
	pub(super) fn stack(&self) -> bool {
		self.stack
	}
}

impl Editor {
	pub(crate) fn find_on_map(&mut self, stack: Option<usize>) {
		self.finder = Some(Finder::new(
			self.view.as_ref().unwrap(),
			stack,
			self.selected_object(),
		));
		self.inputs = Inputs::default();
		self.popup = Some(Popup::Find);
	}
	pub(crate) fn filter_map_results(&mut self) {
		let world = self.view.as_ref().unwrap().world.as_ref().unwrap();
		self.finder
			.as_mut()
			.unwrap()
			.filter(&self.inputs.field(Field::Name).text, world);
	}
	pub(crate) fn go_to_result(&mut self, cx: &mut Context<Self>) {
		let finder = self.finder.take().unwrap();
		let entry = &finder.matches[finder.current];
		if !finder.stack {
			let world = self.view.as_ref().unwrap().world.as_ref().unwrap();
			(self.camera.x, self.camera.y) = world.center(entry.tile);
		}
		self.tools.reset();
		let selection = Selection::exact(entry.object);
		self.select_tile(Some(entry.tile), selection);
		self.hover = None;
		self.inspect_object(0);
		if finder.stack {
			self.show_tile_menu(entry.tile, selection, None, cx);
		}
	}

	pub(crate) fn find_key(
		&mut self,
		event: &KeyDownEvent,
		window: &mut Window,
		cx: &mut Context<Self>,
	) {
		let mods = event.keystroke.modifiers;
		let key = event.keystroke.key.as_str();
		let finder = self.finder.as_mut().unwrap();
		let match_count = finder.matches.len();
		let active = self.inputs.active;
		match key {
			"escape" => self.act(Action::Dismiss, cx),
			"f" if mods.secondary(cx) => self.inputs.focus(Field::Name),
			"tab" => {
				let stops: &[_] = if match_count > 0 {
					&[Field::Name, Field::List, Field::Cancel, Field::Accept]
				} else {
					&[Field::Name, Field::Cancel]
				};
				self.inputs.focus(tab_target(stops, active, mods.shift));
			}
			"enter" | "space" if key == "enter" || active != Field::Name => {
				if active == Field::Cancel {
					self.act(Action::Dismiss, cx)
				} else if match_count > 0 {
					self.act(Action::GoToResult, cx)
				}
			}
			"up" | "down" | "pageup" | "pagedown" | "home" | "end"
				if active == Field::List
					|| active == Field::Name
						&& (!matches!(key, "home" | "end")
							|| self.inputs.field(Field::Name).text.is_empty()) =>
			{
				let height = finder.scroll.0.borrow().base_handle.bounds().size.height;
				if let Some(index) = list_target(
					key,
					finder.current,
					match_count,
					(f32::from(height) / 48.).floor().max(1.) as usize,
				) {
					finder.select(index);
				}
			}
			_ => self.input_key(event, window, cx),
		}
		cx.notify();
	}
	pub(super) fn find_window(&self, height: f32, cx: &mut Context<Self>) -> Div {
		let finder = self.finder.as_ref().unwrap();
		let match_count = finder.matches.len();
		let active = self.inputs.active;
		let list = uniform_list(
			"map-results",
			match_count,
			cx.processor(move |v, range: std::ops::Range<usize>, _, cx| {
				let finder = v.finder.as_ref().unwrap();
				let world = v.view.as_ref().unwrap().world.as_ref().unwrap();
				range
					.map(|i| {
						let entry = &finder.matches[i];
						let (x, y) = world.coords(entry.tile);
						let selected = finder.current == i;
						div().h(px(48.)).pb(px(2.)).child(
							control(format!("result-{i}"))
								.relative()
								.w_full()
								.h_full()
								.gap(px(12.))
								.focus_ring(selected && active == Field::List, cx)
								.when(selected, |b| b.bg(rgb(ACTIVE)).child(selection_marker(cx)))
								.child(
									col()
										.flex_1()
										.min_w_0()
										.gap(px(1.))
										.child(header(entry.name.clone()).truncate())
										.child(muted(entry.detail.clone()).truncate()),
								)
								.when(!finder.stack, |b| {
									b.child(muted(format!("{x}, {y}")).flex_none())
								})
								.on_click(cx.listener(move |v, e: &gpui::ClickEvent, _, cx| {
									v.inputs.focus(Field::List);
									v.finder.as_mut().unwrap().select(i);
									if e.click_count() >= 2 {
										v.act(Action::GoToResult, cx);
									}
									cx.notify();
								})),
						)
					})
					.collect()
			}),
		)
		.track_scroll(&finder.scroll)
		.h_full()
		.w_full();
		let base = &finder.scroll.0.borrow().base_handle;
		let rows = finder.entries.len().clamp(3, 10) as f32;
		dialog_panel(530.)
			.max_h(px(height - 42.))
			.p(px(16.))
			.gap(px(11.))
			.child(
				row()
					.gap(px(6.))
					.flex_none()
					.child(dialog_title(if finder.stack {
						"Choose unit in stack"
					} else {
						"Find on map"
					}))
					.child(div().flex_1())
					.child(help_button(cx))
					.child(self.command(cx, "cross", Action::Dismiss)),
			)
			.child(
				row()
					.gap(px(10.))
					.flex_none()
					.child(muted(if finder.stack {
						"Find unit"
					} else {
						"Name, owner, or coordinates"
					}))
					.child(
						div()
							.flex_1()
							.min_w_0()
							.child(self.input_field(Field::Name, cx)),
					),
			)
			.child(
				div()
					.relative()
					.h(px(rows * 48.))
					.min_h_0()
					.pr(px(14.))
					.when(match_count == 0, |b| {
						let query = self.inputs.field(Field::Name).text.trim();
						let world = self.view.as_ref().unwrap().world.as_ref().unwrap();
						b.child(muted(finder.empty_message(query, world)).p(px(8.)))
					})
					.when(match_count > 0, |b| {
						b.child(list).child(scrollbar("map-results-track", base))
					}),
			)
			.child(rule())
			.child(
				row()
					.flex_none()
					.gap(px(8.))
					.child(muted(if match_count == 1 {
						"1 result".into()
					} else {
						format!("{match_count} results")
					}))
					.child(div().flex_1())
					.child(
						dialog_button(cx, "cancel", Action::Dismiss, true)
							.focus_ring(active == Field::Cancel, cx)
							.child("Cancel"),
					)
					.child(
						if match_count > 0 {
							primary(cx, "go", Action::GoToResult)
								.primary_focus(active == Field::Accept)
						} else {
							dialog_button(cx, "go", Action::GoToResult, false)
						}
						.child(if finder.stack {
							"Actions…"
						} else {
							"Go to"
						}),
					),
			)
	}
}

#[test]
fn parses_grid_coordinates_without_interpreting_names_as_numbers() {
	assert_eq!(coordinates("33, 5"), Some((33, 5)));
	assert_eq!(coordinates("33 5"), Some((33, 5)));
	assert_eq!(coordinates("Player 5"), None);
	assert_eq!(coordinates("Unit 2 of 6"), None);
}

#[test]
#[ignore = "requires the Middle Ages scenario"]
fn map_results_distinguish_the_tile_from_every_object_on_it() {
	let root = crate::tests::install();
	let view =
		ScenarioView::load(&root, &root.join("Conquests/Conquests/4 Middle Ages.biq")).unwrap();
	let world = view.world.as_ref().unwrap();
	let tile = world.index(33, 5).unwrap();
	let mut finder = Finder::new(&view, None, None);
	finder.filter("110, 120", world);
	assert!(finder.matches.is_empty());
	assert!(finder.empty_message("110, 120", world).contains("0 to 109"));
	finder.filter("33, 4", world);
	assert!(finder.matches.is_empty());
	assert!(finder.empty_message("33, 4", world).contains("two odd"));
	finder.filter("33, 5", world);
	assert!(finder.matches.iter().all(|e| e.tile == tile));
	assert!(finder.matches[0].object.is_none());
	assert_eq!(finder.matches[1].name, "Trondheim");
	let units = &world.cells[tile].units;
	assert_eq!(finder.matches.len(), 2 + units.len());
	let last = Object {
		tag: b"UNIT",
		id: units.last().unwrap().id,
	};
	let mut stack = Finder::new(&view, Some(tile), Some(last));
	assert_eq!(stack.matches.len(), units.len());
	assert_eq!(stack.matches[stack.current].object, Some(last));
	stack.filter("norway worker", world);
	assert_eq!(stack.current, 0);
	assert!(stack.matches[0].name.contains("Worker"));
	finder.filter("norway trondheim", world);
	assert_eq!(finder.matches.len(), 1);
	assert_eq!(finder.matches[0].tile, tile);
}
