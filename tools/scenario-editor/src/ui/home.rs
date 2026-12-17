use super::*;
use crate::{catalog::string, scenario::playables};

type Entry = (&'static str, &'static str, Action);

const SETUP: &[Entry] = &[
	(
		"Scenario properties…",
		"Alt+Enter",
		Action::Settings(Topic::Scenario),
	),
	(
		"Generate map…",
		"",
		Action::Settings(Topic::Map(Task::Generate)),
	),
	(
		"Edit rules…",
		"Ctrl+R",
		Action::Settings(Topic::Rule(b"RULE")),
	),
	(
		"Create blank map…",
		"",
		Action::Settings(Topic::Map(Task::Blank)),
	),
	("Player properties…", "", Action::Settings(Topic::Players)),
	("Import…", "Ctrl+I", Action::Import),
];

const START: &[Entry] = &[
	("New scenario", "Ctrl+N", Action::New),
	("Open scenario…", "Ctrl+O", Action::Open),
	("Installed scenarios…", "", Action::Installed),
	("Scenario editor help", "F1", Action::Help),
];

// Keep two folder names, extending the path when two scenarios would look identical.
fn recent_folder<'a>(path: &'a Path, recent: &[PathBuf]) -> &'a Path {
	let short = path
		.ancestors()
		.skip(3)
		.map(|base| path.strip_prefix(base).unwrap())
		.find(|suffix| {
			!recent
				.iter()
				.any(|other| other != path && other.ends_with(suffix))
		})
		.unwrap_or(path);
	short.parent().unwrap_or(Path::new(""))
}

impl Editor {
	fn home_entries(&self) -> &'static [Entry] {
		if self.view.is_some() { SETUP } else { START }
	}

	pub(crate) fn home_key(&mut self, key: &str, shift: bool, cx: &mut Context<Self>) -> bool {
		let entries = self.home_entries();
		let buttons = entries.len();
		let n = buttons
			+ if self.view.is_none() {
				self.preferences.recent.len()
			} else {
				0
			};
		let action = self.home_focus.unwrap_or(0);
		self.home_focus = match key {
			"escape" => None,
			"enter" | "space" => {
				let Some(index) = self.home_focus else {
					return false;
				};
				let action = if index < buttons {
					entries[index].2
				} else {
					Action::OpenRecent(index - buttons)
				};
				self.act(action, cx);
				return true;
			}
			"home" => Some(0),
			"end" => Some(n - 1),
			"left" | "right" | "up" | "down" if self.home_focus.is_none() => Some(0),
			"left" => Some(action & !1),
			"right" => Some((action | 1).min(n - 1)),
			"up" => Some(if action >= 2 { action - 2 } else { action }),
			"down" if (action & !1) + 2 < n => Some((action + 2).min(n - 1)),
			"down" => Some(action),
			"tab" | "f6" if shift => Some((self.home_focus.unwrap_or(0) + n - 1) % n),
			"tab" | "f6" => Some(self.home_focus.map_or(0, |i| (i + 1) % n)),
			_ => return false,
		};
		cx.notify();
		true
	}

	fn home_button(&self, cx: &Context<Self>, index: usize, note: Option<String>) -> Stateful<Div> {
		let (label, shortcut, action) = self.home_entries()[index];
		col()
			.id(label)
			.flex_1()
			.min_w_0()
			.px(px(12.))
			.py(px(10.))
			.gap(px(4.))
			.bg(rgb(BUTTON))
			.border_1()
			.border_color(rgb(LINE))
			.rounded(px(4.))
			.hover(|b| b.bg(rgb(OVER)))
			.when(self.home_focus == Some(index), |b| {
				b.border_color(rgb(accent(cx)))
			})
			.child(
				row()
					.child(header(label))
					.child(div().flex_1())
					.child(muted(shortcut_label(shortcut))),
			)
			.when_some(note, |b, note| b.child(muted(note)))
			.on_click(cx.listener(move |v, _, _, cx| {
				v.home_focus = Some(index);
				v.act(action, cx);
			}))
	}

	fn recent_scenario(&self, cx: &Context<Self>, i: usize) -> Stateful<Div> {
		let path = &self.preferences.recent[i];
		let folder = recent_folder(path, &self.preferences.recent);
		let index = START.len() + i;
		col()
			.id(("home-recent", i))
			.flex_1()
			.min_w_0()
			.h(px(52.))
			.justify_center()
			.px(px(12.))
			.rounded(px(4.))
			.focus_ring(self.home_focus == Some(index), cx)
			.hover(|b| b.bg(rgb(OVER)))
			.tooltip(tip(path.display().to_string()))
			.child(
				header(recent_name(path))
					.text_size(px(14.))
					.truncate()
					.text_ellipsis_middle(),
			)
			.child(
				muted(folder.display().to_string())
					.truncate()
					.text_ellipsis_start(),
			)
			.on_click(cx.listener(move |v, _, _, cx| {
				v.home_focus = Some(index);
				v.act(Action::OpenRecent(i), cx);
			}))
	}

	fn recent_scenarios(&self, cx: &Context<Self>) -> Div {
		let mut list = col().pt(px(16.)).child(
			row()
				.gap(px(9.))
				.mb(px(8.))
				.child(
					header("Recent scenarios")
						.text_size(px(17.))
						.line_height(px(22.)),
				)
				.child(rule().flex_1().ml(px(5.))),
		);
		for i in (0..self.preferences.recent.len()).step_by(2) {
			let pair = row().gap(px(14.)).child(self.recent_scenario(cx, i));
			list = list.child(if i + 1 < self.preferences.recent.len() {
				pair.child(self.recent_scenario(cx, i + 1))
			} else {
				pair.child(div().flex_1())
			});
		}
		list
	}

	pub(super) fn home(&self, cx: &Context<Self>) -> Div {
		let mut body = col().w(px(724.)).gap(px(10.));
		let heading = |name| {
			header(name)
				.text_size(px(23.))
				.line_height(px(29.))
				.line_clamp(2)
				.text_ellipsis()
		};
		let options = |i, left, right| {
			row()
				.w_full()
				.gap(px(14.))
				.child(self.home_button(cx, i, left))
				.child(self.home_button(cx, i + 1, right))
		};
		if let Some(view) = &self.view {
			let data = view.document.data();
			let info = data.row(b"VER#", 0);
			let name = string(info, 656, 64);
			let description = string(info, 16, 640);
			let playable = data.rows(b"GAME").first().map_or(0, |g| playables(g).len());
			let eligibility = match playable {
				0 | 1 if view.civs == 1 => "One playable civilization".to_owned(),
				0 => format!("{} playable civilizations", view.civs),
				n if n == view.civs => format!("{n} playable civilizations"),
				n => format!("Playable civilizations · {n} of {}", view.civs),
			};
			let rules = if transfer::inherited(data) {
				"Uses the installed Conquests rules"
			} else if transfer::partial_rules(data) {
				"Review incomplete custom rules before saving"
			} else {
				"Uses custom rules"
			};
			let players = match data.rows(b"LEAD").len() {
				0 => "Players chosen at game setup".to_owned(),
				1 => "One custom player slot".to_owned(),
				n => format!("{n} custom player slots"),
			};
			let name = if name.trim().is_empty() {
				"Scenario setup".to_owned()
			} else {
				name
			};
			let game = if data.extended_format() {
				"Eighty Shields"
			} else {
				"Conquests"
			};
			let compression = if data.compressed {
				"Compressed"
			} else {
				"Uncompressed"
			};
			body = body
				.child(
					row()
						.gap(px(12.))
						.child(heading(name).min_w_0().flex_1())
						.child(
							muted(format!("{game} · BIQ {} · {compression}", view.version))
								.flex_none(),
						),
				)
				.when(!description.is_empty(), |b| {
					b.child(div().line_clamp(3).text_ellipsis().child(description))
				})
				.child(rule())
				.child(muted(
					"Without a fixed map, the game generates one at startup.",
				))
				.child(
					row()
						.gap(px(14.))
						.pt(px(6.))
						.child(header("Settings").flex_1())
						.child(header("Fixed map").flex_1()),
				)
				.child(options(
					0,
					Some(eligibility),
					Some("Random terrain from a seed".into()),
				))
				.child(options(
					2,
					Some(rules.into()),
					Some("One terrain type across the map".into()),
				))
				.child(options(
					4,
					Some(players),
					Some("Map, rules, or players from another scenario".into()),
				));
		} else {
			body = body
				.when(self.preferences.recent.is_empty(), |b| b.w(px(600.)))
				.child(heading("Eighty Shields Scenario Editor".to_owned()))
				.child(rule())
				.child(options(0, None, None))
				.child(options(2, None, None))
				.when(!self.preferences.recent.is_empty(), |b| {
					b.child(self.recent_scenarios(cx))
				});
		}
		col().flex_1().items_center().justify_center().child(body)
	}
}

#[test]
fn recent_folders_distinguish_matching_names() {
	let paths = [
		PathBuf::from("work/old/maps/europe/start.biq"),
		PathBuf::from("work/new/maps/europe/start.biq"),
		PathBuf::from("work/new/maps/europe/other.biq"),
	];
	assert_eq!(
		recent_folder(&paths[0], &paths),
		Path::new("old/maps/europe")
	);
	assert_eq!(
		recent_folder(&paths[1], &paths),
		Path::new("new/maps/europe")
	);
	assert_eq!(recent_folder(&paths[2], &paths), Path::new("maps/europe"));
}
