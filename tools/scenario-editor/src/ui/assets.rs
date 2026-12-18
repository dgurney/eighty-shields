use super::*;
use crate::gallery::check::Finding;
use gpui::ScrollHandle;

pub(crate) struct Report {
	findings: Vec<Finding>,
	index: usize,
	scroll: ScrollHandle,
}

impl Report {
	pub(crate) fn select(&mut self, index: usize) {
		self.index = index;
		self.scroll.scroll_to_item(index);
	}
	fn matches(&self, inputs: &Inputs) -> Vec<usize> {
		let query = inputs.field(Field::Name).text.trim().to_lowercase();
		if query.is_empty() {
			return (0..self.findings.len()).collect();
		}
		let mut matches: Vec<_> = self
			.findings
			.iter()
			.enumerate()
			.filter_map(|(i, f)| {
				let label = format!("{} {} {}", Topic::Rule(f.tag).title(), f.name, f.message);
				rank(&label, &query).map(|score| (score, i))
			})
			.collect();
		matches.sort_by_key(|r| r.0);
		matches.into_iter().map(|(_, i)| i).collect()
	}
}

impl Editor {
	pub(crate) fn check_assets(&mut self) {
		let view = self.view.as_mut().unwrap();
		match view.check_assets(&self.root) {
			Ok(findings) => {
				if self.assets.is_none() {
					self.inputs = Inputs::default();
				}
				self.inputs.active = if findings.is_empty() {
					Field::Cancel
				} else {
					Field::Name
				};
				self.assets = Some(Report {
					findings,
					index: 0,
					scroll: ScrollHandle::new(),
				});
				self.popup = Some(Popup::Assets);
			}
			Err(e) => {
				self.assets = None;
				self.show_error(format!("Could not check the scenario assets. {e:#}"));
			}
		}
	}
	pub(crate) fn show_asset(&mut self, index: usize) {
		let finding = self.assets.take().unwrap().findings.swap_remove(index);
		self.edit_asset_rule(finding);
	}
	pub(crate) fn assets_key(
		&mut self,
		event: &KeyDownEvent,
		window: &mut Window,
		cx: &mut Context<Self>,
	) {
		let report = self.assets.as_mut().unwrap();
		let mods = event.keystroke.modifiers;
		let key = event.keystroke.key.as_str();
		let matches = report.matches(&self.inputs);
		let n = matches.len();
		let active = self.inputs.active;
		match key {
			"escape" => self.act(Action::Dismiss, cx),
			"f8" => self.act(Action::CheckAssets, cx),
			"enter" | "space" if key == "enter" || active != Field::Name => match active {
				Field::Cancel => self.act(Action::Dismiss, cx),
				Field::Recheck => self.act(Action::CheckAssets, cx),
				_ => {
					if let Some(&i) = matches.get(report.index) {
						self.act(Action::ShowAsset(i), cx);
					}
				}
			},
			_ if report.findings.is_empty() => return,
			"tab" => {
				let stops: &[_] = if n > 0 {
					&[
						Field::Name,
						Field::List,
						Field::Recheck,
						Field::Cancel,
						Field::Accept,
					]
				} else {
					&[Field::Name, Field::Recheck, Field::Cancel]
				};
				self.inputs.focus(tab_target(stops, active, mods.shift));
				if self.inputs.active == Field::List {
					report.scroll.scroll_to_item(report.index);
				}
			}
			"f" if mods.secondary(cx) => self.inputs.focus(Field::Name),
			"up" | "down" | "pageup" | "pagedown" | "home" | "end"
				if active == Field::List
					|| active == Field::Name
						&& (!matches!(key, "home" | "end")
							|| self.inputs.field(Field::Name).text.is_empty()) =>
			{
				let page = (f32::from(report.scroll.bounds().size.height) / 66.)
					.floor()
					.max(1.) as usize;
				if let Some(i) = list_target(key, report.index, n, page) {
					report.select(i);
				}
			}
			_ => self.input_key(event, window, cx),
		}
		cx.notify();
	}
	pub(super) fn assets_window(&self, height: f32, cx: &Context<Self>) -> Div {
		let report = self.assets.as_ref().unwrap();
		let matches = report.matches(&self.inputs);
		let active = self.inputs.active;
		let mut body = dialog_panel(708.)
			.gap(px(12.))
			.child(
				row()
					.flex_none()
					.gap(px(6.))
					.child(dialog_title("Check assets"))
					.child(div().flex_1())
					.child(help_button(cx))
					.child(self.command(cx, "cross", Action::Dismiss)),
			)
			.child(rule());
		let scope = "Checked pictures, icons, leader and unit animations, unit palettes, and sound effects.";
		if report.findings.is_empty() {
			return body
				.child(header("No asset issues found."))
				.child(muted(scope))
				.child(
					row()
						.justify_end()
						.child(primary(cx, "ok", Action::Dismiss).w(px(85.)).child("OK")),
				);
		}
		let mut list = col()
			.id("assets-list")
			.gap(px(5.))
			.min_h_0()
			.flex_1()
			.pr(px(10.))
			.overflow_y_scroll()
			.track_scroll(&report.scroll);
		for (selection, &i) in matches.iter().enumerate() {
			let f = &report.findings[i];
			list = list.child(
				control(format!("asset-{i}"))
					.relative()
					.on_click(cx.listener(move |v, e: &gpui::ClickEvent, _, cx| {
						v.inputs.focus(Field::List);
						v.assets.as_mut().unwrap().select(selection);
						if e.click_count() == 2 {
							v.act(Action::ShowAsset(i), cx);
						}
						cx.notify();
					}))
					.h_auto()
					.p(px(10.))
					.whitespace_normal()
					.flex_none()
					.justify_start()
					.gap(px(12.))
					.focus_ring(active == Field::List && report.index == selection, cx)
					.when(report.index == selection, |b| {
						b.bg(rgb(ACTIVE)).child(selection_marker(cx))
					})
					.child(
						col()
							.flex_1()
							.min_w_0()
							.gap(px(4.))
							.child(header(format!(
								"{}  ·  {}",
								Topic::Rule(f.tag).title(),
								f.name
							)))
							.child(muted(f.message.clone())),
					),
			);
		}
		if matches.is_empty() {
			list = list.child(muted("No matching entries."));
		}
		body = body
			.h(px((height - 56.)
				.min(690.)
				.min(220. + 76. * report.findings.len() as f32)))
			.child(muted(scope))
			.child(
				row()
					.flex_none()
					.gap(px(12.))
					.child(header(match (matches.len(), report.findings.len()) {
						(1, 1) => "1 issue".to_string(),
						(n, total) if n == total => format!("{n} issues"),
						(n, total) => format!("{n} of {total} issues"),
					}))
					.child(div().flex_1())
					.child(muted("Find"))
					.child(div().w(px(285.)).child(self.input_field(Field::Name, cx))),
			)
			.child(
				col()
					.relative()
					.flex_1()
					.min_h_0()
					.child(list)
					.child(scrollbar("assets-track", &report.scroll)),
			)
			.child(rule())
			.child(
				row()
					.gap(px(8.))
					.flex_none()
					.child(
						dialog_button(cx, "recheck", Action::CheckAssets, true)
							.focus_ring(active == Field::Recheck, cx)
							.tooltip(tip("Check again (F8)"))
							.child("Check again"),
					)
					.child(div().flex_1())
					.child(
						dialog_button(cx, "close", Action::Dismiss, true)
							.focus_ring(active == Field::Cancel, cx)
							.child("Close"),
					)
					.child(
						if let Some(&i) = matches.get(report.index) {
							primary(cx, "edit", Action::ShowAsset(i))
								.primary_focus(active == Field::Accept)
						} else {
							dialog_button(cx, "edit", Action::Dismiss, false)
						}
						.child("Edit rule…"),
					),
			);
		body
	}
}

#[test]
fn search_can_combine_a_rule_name_with_the_missing_image_size() {
	let findings = ["Small", "Large"].map(|size| Finding {
		tag: b"TECH",
		id: 0,
		name: "Bronze Working".to_owned(),
		field: crate::forms::Preview::Pedia,
		message: format!("{size} advance icon missing"),
	});
	let report = Report {
		findings: findings.into(),
		index: 0,
		scroll: ScrollHandle::new(),
	};
	let mut inputs = Inputs::default();
	assert_eq!(report.matches(&inputs), [0, 1]);
	inputs.set_value(Field::Name, "bronze large");
	assert_eq!(report.matches(&inputs), [1]);
}
