use super::*;

const SETTINGS: [(&str, &str); 3] = [
	(
		"Randomize bonus grassland",
		"Include bonus shields when painting grassland.",
	),
	(
		"Compress new scenarios",
		"Existing files keep their compression setting.",
	),
	(
		"Fast zoom",
		"Use lower-resolution terrain for faster panning and zooming.",
	),
];
const RESET: usize = SETTINGS.len();
const CANCEL: usize = RESET + 1;
const OK: usize = RESET + 2;
impl Editor {
	pub(crate) fn view_command(&mut self, action: Action) {
		let current = &mut self.preferences.options;
		match action {
			Action::Options => {
				self.options = *current;
				self.confirm_choice = 0;
				self.popup = Some(Popup::Options);
				return;
			}
			Action::Option(index) => {
				self.confirm_choice = index;
				match index {
					0 => self.options.random_grass = !self.options.random_grass,
					1 => self.options.compress_new = !self.options.compress_new,
					2 => self.options.toggle(FAST),
					RESET => self.options = Default::default(),
					OK => {
						if let Mode::Paint(ref mut brush) = self.tools.mode {
							brush.scatter = self.options.random_grass;
						}
						*current = self.options;
					}
					_ => return,
				}
				if index != OK {
					self.popup = Some(Popup::Options);
					return;
				}
			}
			Action::Overview(view) => {
				self.view.as_mut().unwrap().overview = view;
				current.minimap = true;
				current.panel = true;
			}
			Action::Toggle(bit) => current.toggle(bit),
			Action::Minimap => {
				current.minimap = !current.panel || !current.minimap;
				current.panel = true;
			}
			Action::Toolbar => current.toolbar = !current.toolbar,
			Action::Status => current.status = !current.status,
			Action::Sidebar => current.panel = !current.panel,
			_ => unreachable!(),
		}
		if !current.panel || (!current.minimap && self.tools.pane == Pane::Mini) {
			self.tools.pane = Pane::Map;
		}
		if current.panel
			&& matches!(
				action,
				Action::Minimap | Action::Overview(_) | Action::Option(OK)
			) {
			self.reveal_inspector();
		}
		if let Err(error) = self.preferences.save() {
			self.show_error(format!("Could not save your editor preferences. {error}"));
		}
	}
	pub(crate) fn options_key(
		&mut self,
		key: &str,
		shift: bool,
		ctrl: bool,
		cx: &mut Context<Self>,
	) {
		let i = self.confirm_choice;
		let action = match key {
			"up" | "left" => Some((i + OK) % (OK + 1)),
			"down" | "right" => Some((i + 1) % (OK + 1)),
			"tab" => Some((i + if shift { OK } else { 1 }) % (OK + 1)),
			"enter" if ctrl || i < RESET => {
				self.act(Action::Option(OK), cx);
				None
			}
			"space" | "enter" => {
				self.act(Action::Option(i), cx);
				None
			}
			_ => None,
		};
		if let Some(next) = action {
			self.confirm_choice = next;
			cx.notify();
		}
	}
	pub(super) fn options_dialog(&self, mut body: Div, cx: &Context<Self>) -> Div {
		let selected = self.confirm_choice;
		let options = self.options;
		let states = [
			options.random_grass,
			options.compress_new,
			options.layers & FAST != 0,
		];
		for (i, (label, hint)) in SETTINGS.iter().enumerate() {
			body = body.child(
				button(cx, format!("opt-{i}"), Action::Option(i))
					.h_auto()
					.p(px(8.))
					.gap(px(12.))
					.justify_start()
					.whitespace_normal()
					.focus_ring(selected == i, cx)
					.when(selected == i, |b| b.bg(rgb(ACTIVE)))
					.child(properties::mark(cx, states[i]))
					.child(
						col()
							.flex_1()
							.gap(px(3.))
							.child(header(*label))
							.child(muted(*hint)),
					),
			);
		}
		let buttons = row()
			.gap(px(8.))
			.child(
				dialog_button(cx, "restore", Action::Option(RESET), true)
					.focus_ring(selected == RESET, cx)
					.child("Restore defaults"),
			)
			.child(div().flex_1())
			.child(
				dialog_button(cx, "cancel", Action::Dismiss, true)
					.focus_ring(selected == CANCEL, cx)
					.child("Cancel"),
			)
			.child(
				primary(cx, "ok", Action::Option(OK))
					.primary_focus(selected == OK)
					.child("OK"),
			);
		body.child(rule())
			.child(muted(
				"Defaults also reset map layers, the toolbar, the sidebar, and the status bar.",
			))
			.child(buttons)
	}
}
