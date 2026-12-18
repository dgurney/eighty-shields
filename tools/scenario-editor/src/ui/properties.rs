use super::*;
use crate::biq::Owner;

pub(super) fn mark(cx: &App, checked: bool) -> Div {
	row()
		.size(px(15.))
		.flex_none()
		.justify_center()
		.rounded(px(3.))
		.border_1()
		.border_color(rgb(if checked { accent(cx) } else { OUTLINE }))
		.bg(rgb(if checked { accent(cx) } else { BAR }))
		.when(checked, |b| b.child(icon("check", 12., BAR)))
}

use crate::city::{Button, List};
use Button::{
	Accept, Automatic, Cancel, Item as ListItem, KeepCapitals, Names, Owner as OwnerButton, Revert,
};
use Field::Button as B;

struct Item {
	label: String,
	data: Choice,
}
enum Choice {
	Name,
	Owner(Owner, u32),
	Building(i32),
}
impl Editor {
	pub(crate) fn city_step(&mut self, field: Field, amount: i32) {
		let limits = match field {
			Field::Population => 1..=255,
			Field::Culture => 0..=i32::MAX,
			_ => unreachable!(),
		};
		self.inputs.focus(field);
		if let Ok(n) = self.inputs.field(field).text.parse::<i32>() {
			self.inputs.set_number(
				n.saturating_add(amount)
					.clamp(*limits.start(), *limits.end()),
			);
		}
	}
	fn city_number(&self, cx: &Context<Self>, field: Field, label: &'static str) -> Div {
		col()
			.flex_1()
			.min_w_0()
			.gap(px(7.))
			.child(header(label))
			.child(
				row()
					.gap(px(5.))
					.child(div().flex_1().min_w_0().child(self.input_field(field, cx)))
					.child(spinner(cx, label, |step| Action::CityStep(field, step))),
			)
	}
	pub(super) fn city_properties(&self, id: CityId, cx: &mut Context<Self>) -> Div {
		let view = self.view.as_ref().unwrap();
		let rules = &view.world.as_ref().unwrap().rules;
		let form = self.form.as_ref().unwrap();
		let owner = rules.owner(form.value.owner);
		let properties = form.properties(&self.inputs, rules);
		let valid = properties.is_ok();
		let preview = properties.as_ref().unwrap_or(&form.value);
		let others = form.other_capitals(id, view);
		let keep = form.keeps_other_capitals(id, view);
		let notice = match (&properties, others.as_slice()) {
			(Err(e), _) => muted(e.to_string()),
			(_, []) => muted(""),
			_ if keep => muted("The game will choose one capital at setup."),
			(_, [other]) => muted(format!(
				"Moves the capital from {}.",
				crate::city::describe(view.document.data(), *other)
			)),
			_ => muted(format!(
				"Removes capital status from {} other cities.",
				others.len()
			)),
		}
		.text_color(rgb(TEXT));
		let fields = col()
			.w(px(332.))
			.gap(px(10.))
			.child(
				row()
					.child(header("Name"))
					.child(div().flex_1())
					.child(
						control("choose-name")
							.h(px(26.))
							.mr(px(8.))
							.focus_ring(self.inputs.active == B(Names), cx)
							.bg(rgb(if form.list == List::Names {
								ACTIVE
							} else {
								BUTTON
							}))
							.tooltip(tip("Choose an unused city name (Alt+N)"))
							.child(if form.list == List::Names {
								"Done"
							} else {
								"Choose…"
							})
							.on_click(cx.listener(|v, _, _, cx| v.city_button(Names, cx))),
					)
					.child(
						control("automatic")
							.h(px(26.))
							.px(px(6.))
							.focus_ring(self.inputs.active == B(Automatic), cx)
							.tooltip(tip("Assign a name at game start (Alt+A)"))
							.child(mark(cx, form.automatic))
							.child("Automatic")
							.on_click(cx.listener(|v, _, _, cx| v.city_button(Automatic, cx))),
					),
			)
			.child(if form.automatic {
				row()
					.h(px(38.))
					.px(px(10.))
					.bg(rgb(BAR))
					.rounded(px(4.))
					.child(muted("Assigned at game start"))
			} else {
				self.input_field(Field::Name, cx)
			})
			.child(header("Owner"))
			.child(
				row()
					.id("owner")
					.tooltip(tip(format!("{} (Alt+O)", owner.label)))
					.h(px(38.))
					.px(px(10.))
					.gap(px(8.))
					.rounded(px(4.))
					.border_1()
					.border_color(rgb(
						if matches!(form.list, List::Owners(_))
							|| self.inputs.active == B(OwnerButton)
						{
							accent(cx)
						} else {
							OUTLINE
						},
					))
					.bg(rgb(BAR))
					.hover(|b| b.bg(rgb(OVER)))
					.child(dot(owner.color, 10.))
					.child(div().flex_1().truncate().child(owner.label.clone()))
					.child(
						muted(if matches!(form.list, List::Owners(_)) {
							"Done"
						} else {
							"Change…"
						})
						.text_color(rgb(accent(cx))),
					)
					.on_click(cx.listener(|v, _, _, cx| v.city_button(OwnerButton, cx))),
			)
			.child(
				row()
					.gap(px(12.))
					.child(self.city_number(cx, Field::Population, "Population"))
					.child(self.city_number(cx, Field::Culture, "Culture")),
			)
			.child(rule())
			.child(
				row()
					.gap(px(10.))
					.child(
						img(rules.sprite(preview).img.clone())
							.w(px(144.))
							.h(px(82.))
							.object_fit(gpui::ObjectFit::Contain),
					)
					.child(
						col()
							.gap(px(3.))
							.child(header(
								rules.level_names[rules.level(preview.size) as usize].clone(),
							))
							.child(muted(format!(
								"Border level {}",
								rules.border(preview.culture)
							))),
					),
			);
		col()
			.gap(px(12.))
			.child(rule())
			.child(
				row()
					.items_start()
					.h(px(350.))
					.gap(px(18.))
					.child(fields)
					.child(div().h_full().w(px(1.)).bg(rgb(LINE)))
					.child(self.city_list(form, cx)),
			)
			.child(rule())
			.child(
				row()
					.gap(px(8.))
					.child(
						dialog_button(
							cx,
							"revert",
							Action::Properties,
							form.edited(id, &self.inputs, view),
						)
						.focus_ring(self.inputs.active == B(Revert), cx)
						.tooltip(tip("Revert city changes (Alt+R)"))
						.child("Revert"),
					)
					.child(
						col()
							.flex_1()
							.min_w_0()
							.gap(px(2.))
							.when(!others.is_empty(), |b| {
								b.child(
									row()
										.id("keep-capitals")
										.gap(px(6.))
										.h(px(25.))
										.px(px(4.))
										.rounded(px(3.))
										.focus_ring(self.inputs.active == B(KeepCapitals), cx)
										.tooltip(tip("Keep other possible capitals (Alt+K)"))
										.hover(|b| b.bg(rgb(OVER)))
										.child(mark(cx, keep))
										.child("Keep other possible capitals")
										.on_click(cx.listener(|v, _, _, cx| {
											v.city_button(KeepCapitals, cx)
										})),
								)
							})
							.child(notice),
					)
					.child(
						dialog_button(cx, "cancel", Action::Dismiss, true)
							.focus_ring(self.inputs.active == B(Cancel), cx)
							.child("Cancel"),
					)
					.child(
						if valid {
							primary(cx, "accept", Action::AcceptCity)
								.primary_focus(self.inputs.active == B(Accept))
								.tooltip(tip("OK (Ctrl+Enter)"))
						} else {
							dialog_button(cx, "accept", Action::AcceptCity, false)
						}
						.child("OK"),
					),
			)
	}

	fn city_items(&self) -> Vec<Item> {
		let form = self.form.as_ref().unwrap();
		let view = self.view.as_ref().unwrap();
		let rules = &view.world.as_ref().unwrap().rules;
		let query = self.inputs.field(Field::Search).text.trim().to_lowercase();
		let matches = |label: &str| query.is_empty() || label.to_lowercase().contains(&query);
		let mut items: Vec<_> = match form.list {
			List::Owners(kind) => rules
				.matching_owners(kind, &query)
				.into_iter()
				.map(|o| Item {
					label: o.label.clone(),
					data: Choice::Owner(o.value, o.color),
				})
				.collect(),
			List::Names => objects::available_city_names(&view.catalog(), form.value.owner)
				.into_iter()
				.filter(|name| matches(name))
				.map(|label| Item {
					label,
					data: Choice::Name,
				})
				.collect(),
			List::Buildings => rules
				.buildings
				.iter()
				.enumerate()
				.filter(|(_, name)| matches(name))
				.map(|(id, name)| Item {
					label: name.clone(),
					data: Choice::Building(id as i32),
				})
				.collect(),
		};
		if !query.is_empty() {
			items.sort_by_key(|i| {
				let label = i.label.to_lowercase();
				(label != query, !label.starts_with(&query))
			});
		}
		items
	}
	fn city_list(&self, form: &CityForm, cx: &mut Context<Self>) -> Div {
		let mut list = col()
			.id("city-options")
			.track_scroll(&form.scroll)
			.overflow_y_scroll()
			.min_h_0()
			.flex_1()
			.pr(px(14.))
			.gap(px(2.));
		let mut top = row().h(px(26.)).gap(px(6.));
		match form.list {
			List::Owners(kind) => {
				for (label, k) in [("Civilizations", 2), ("Player slots", 3)] {
					top = top.child(
						row()
							.id(label)
							.px(px(8.))
							.h_full()
							.rounded(px(4.))
							.relative()
							.when(k == kind, |b| {
								b.bg(rgb(ACTIVE))
									.text_color(rgb(accent(cx)))
									.child(selection_marker(cx))
							})
							.hover(|b| b.bg(rgb(OVER)))
							.child(label)
							.on_click(cx.listener(move |v, _, _, cx| {
								v.form
									.as_mut()
									.unwrap()
									.show_list(List::Owners(k), &mut v.inputs);
								cx.notify();
							})),
					);
				}
			}
			List::Names => top = top.child(header("Unused city names")),
			List::Buildings => {
				top = top
					.child(header("Buildings"))
					.child(muted(format!("({})", form.value.buildings.len())))
			}
		}
		let items = self.city_items();
		if items.is_empty() {
			let hint =
				if form.list == List::Names && self.inputs.field(Field::Search).text.is_empty() {
					"This owner has no unused city names."
				} else {
					"No matches"
				};
			list = list.child(muted(hint).p(px(8.)));
		}
		for (i, item) in items.into_iter().enumerate() {
			let selected = self.inputs.active == B(ListItem) && form.index == i
				|| self.inputs.active == Field::Search
					&& i == 0
					&& (!self.inputs.field(Field::Search).text.is_empty()
						|| form.list != List::Buildings);
			let mut row_data = row()
				.id(("city-choice", i))
				.relative()
				.h(px(30.))
				.flex_none()
				.gap(px(8.))
				.px(px(10.))
				.rounded(px(4.))
				.when(selected, |b| b.bg(rgb(ACTIVE)).child(selection_marker(cx)))
				.hover(|b| b.bg(rgb(OVER)));
			let mut current = false;
			match item.data {
				Choice::Name => {}
				Choice::Owner(owner, color) => {
					current = owner == form.value.owner;
					row_data = row_data.child(dot(color, 10.));
				}
				Choice::Building(id) => {
					row_data = row_data.child(mark(cx, form.value.buildings.contains(&id)))
				}
			}
			list = list.child(
				row_data
					.tooltip(tip(item.label.clone()))
					.child(div().flex_1().min_w_0().truncate().child(item.label))
					.when(current, |b| b.child(icon("check", 14., accent(cx))))
					.on_click(cx.listener(move |v, _, _, cx| {
						v.form.as_mut().unwrap().index = i;
						v.city_button(ListItem, cx);
					})),
			);
		}
		col()
			.flex_1()
			.h_full()
			.min_w_0()
			.gap(px(10.))
			.child(top)
			.child(
				row().gap(px(10.)).child(muted("Find")).child(
					div()
						.flex_1()
						.min_w_0()
						.child(self.input_field(Field::Search, cx)),
				),
			)
			.child(
				col()
					.relative()
					.flex_1()
					.min_h_0()
					.child(list)
					.child(scrollbar("city-track", &form.scroll)),
			)
	}

	fn city_button(&mut self, button: Button, cx: &mut Context<Self>) {
		let selected = if button == ListItem {
			self.city_items()
				.into_iter()
				.nth(self.form.as_ref().unwrap().index)
		} else {
			None
		};
		let id = self.selected_city().unwrap();
		let form = self.form.as_mut().unwrap();
		match button {
			Revert => {
				if form.edited(id, &self.inputs, self.view.as_ref().unwrap()) {
					self.act(Action::Properties, cx);
				}
			}
			KeepCapitals => {
				let view = self.view.as_ref().unwrap();
				if !form.other_capitals(id, view).is_empty() {
					form.keep_capitals = Some(!form.keeps_other_capitals(id, view));
					self.inputs.focus(B(KeepCapitals));
				}
			}
			Automatic => {
				form.automatic = !form.automatic;
				self.inputs.focus(if form.automatic {
					B(Automatic)
				} else {
					Field::Name
				});
			}
			Names => {
				let list = if form.list == List::Names {
					List::Buildings
				} else {
					List::Names
				};
				form.show_list(list, &mut self.inputs);
			}
			OwnerButton => {
				let list = if matches!(form.list, List::Owners(_)) {
					List::Buildings
				} else {
					List::Owners(if form.value.owner.kind == 3 { 3 } else { 2 })
				};
				form.show_list(list, &mut self.inputs);
			}
			ListItem => {
				let Some(item) = selected else { return };
				match item.data {
					Choice::Owner(owner, _) => {
						if form.value.owner != owner {
							form.keep_capitals = None;
						}
						form.value.owner = owner;
						form.show_list(List::Buildings, &mut self.inputs);
						self.inputs.focus(B(OwnerButton));
					}
					Choice::Name => {
						form.automatic = false;
						self.inputs.set_value(Field::Name, &item.label);
						form.show_list(List::Buildings, &mut self.inputs);
						self.inputs.focus(Field::Name);
					}
					Choice::Building(id) => {
						let rules = &self.view.as_ref().unwrap().world.as_ref().unwrap().rules;
						form.toggle_building(rules, id);
						self.inputs.focus(B(ListItem));
					}
				}
			}
			Cancel => self.act(Action::Dismiss, cx),
			Accept => self.act(Action::AcceptCity, cx),
		}
		cx.notify();
	}

	pub(crate) fn city_key(
		&mut self,
		id: CityId,
		event: &KeyDownEvent,
		window: &mut Window,
		cx: &mut Context<Self>,
	) {
		let key = event.keystroke.key.as_str();
		let mods = event.keystroke.modifiers;
		let ctrl = mods.secondary(cx);
		let active = self.inputs.active;
		let list = self.form.as_ref().unwrap().list;
		match key {
			"escape"
				if !self.inputs.field(Field::Search).text.is_empty()
					&& matches!(active, Field::Search | B(ListItem)) =>
			{
				self.form
					.as_mut()
					.unwrap()
					.show_list(list, &mut self.inputs);
			}
			"escape" if list != List::Buildings => {
				self.form
					.as_mut()
					.unwrap()
					.show_list(List::Buildings, &mut self.inputs);
				self.inputs.focus(if list == List::Names {
					B(Names)
				} else {
					B(OwnerButton)
				});
			}
			"escape" => self.act(Action::Dismiss, cx),
			"enter" if ctrl => self.act(Action::AcceptCity, cx),
			"f" if ctrl => self.inputs.focus(Field::Search),
			"n" if mods.alt => self.city_button(Names, cx),
			"a" if mods.alt => self.city_button(Automatic, cx),
			"k" if mods.alt => self.city_button(KeepCapitals, cx),
			"r" if mods.alt && !ctrl => self.city_button(Revert, cx),
			"o" if mods.alt => self.city_button(OwnerButton, cx),
			"down" | "f4"
				if (mods.alt && key == "down" || key == "f4" && !mods.alt)
					&& matches!(active, Field::Name | B(Names | OwnerButton)) =>
			{
				self.city_button(
					if active == B(OwnerButton) {
						OwnerButton
					} else {
						Names
					},
					cx,
				);
			}
			"tab" if mods.control && matches!(list, List::Owners(_)) => {
				let k = if list == List::Owners(2) { 3 } else { 2 };
				self.form
					.as_mut()
					.unwrap()
					.show_list(List::Owners(k), &mut self.inputs);
			}
			"tab" if !ctrl => {
				let empty = self.city_items().is_empty();
				let f = self.form.as_mut().unwrap();
				if active == Field::Search {
					f.index = 0;
				}
				f.tab(
					id,
					&mut self.inputs,
					self.view.as_ref().unwrap(),
					mods.shift,
				);
				if self.inputs.active == B(ListItem) {
					if empty {
						f.tab(
							id,
							&mut self.inputs,
							self.view.as_ref().unwrap(),
							mods.shift,
						);
					} else {
						f.scroll.scroll_to_item(f.index);
					}
				}
			}
			"up" | "down" | "pageup" | "pagedown" | "home" | "end"
				if active == B(ListItem)
					|| (active == Field::Search
						&& (!matches!(key, "home" | "end")
							|| self.inputs.field(Field::Search).text.is_empty())) =>
			{
				let n = self.city_items().len();
				if n == 0 {
					return;
				}
				let f = self.form.as_mut().unwrap();
				let no_selection = active == Field::Search
					&& list == List::Buildings
					&& self.inputs.field(Field::Search).text.is_empty();
				f.index = match key {
					"up" if no_selection => n - 1,
					"down" if no_selection => 0,
					_ => list_target(key, f.index, n, 8).unwrap(),
				};
				f.scroll.scroll_to_item(f.index);
				self.inputs.focus(B(ListItem));
			}
			"up" | "down" | "pageup" | "pagedown"
				if !ctrl && !mods.alt && matches!(active, Field::Culture | Field::Population) =>
			{
				let n = if mods.shift || key.starts_with("page") {
					10
				} else {
					1
				};
				self.city_step(
					active,
					if matches!(key, "up" | "pageup") {
						n
					} else {
						-n
					},
				);
			}
			"enter" | "space" if matches!(active, B(_)) => {
				if let B(button) = active {
					self.city_button(button, cx);
				}
			}
			"enter"
				if active == Field::Search
					&& (list != List::Buildings
						|| !self.inputs.field(Field::Search).text.is_empty()) =>
			{
				self.form.as_mut().unwrap().index = 0;
				self.city_button(ListItem, cx);
			}
			"enter" => self.act(Action::AcceptCity, cx),
			_ if !matches!(active, B(_)) => {
				self.input_key(event, window, cx);
			}
			_ => {}
		}
		if !matches!(self.inputs.active, B(_)) {
			window.notify_text_selection_changed(&self.focus);
		}
		cx.notify();
	}
}
