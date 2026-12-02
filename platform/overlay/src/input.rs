use std::collections::HashSet;

#[derive(Clone, Copy)]
pub(crate) enum Kind {
	Key { code: i32, pressed: bool },
	Text,
	Motion,
	Button { button: u8, pressed: bool },
	Wheel,
}

#[derive(Default)]
pub(crate) struct Capture {
	pub visible: bool,
	pub deterministic: bool,
	pub keyboard: bool,
	pub mouse: bool,
	pub hit: bool,
}

#[derive(Default)]
pub(crate) struct Routing {
	game_keys: HashSet<i32>,
	game_buttons: HashSet<(u32, u8)>,
	overlay_buttons: HashSet<(u32, u8)>,
}

impl Routing {
	pub fn route(
		&mut self,
		kind: Kind,
		device: u32,
		scripted: bool,
		touch: bool,
		capture: &Capture,
	) -> bool {
		if scripted {
			return false;
		}
		match kind {
			Kind::Key {
				code,
				pressed: false,
			} if self.game_keys.remove(&code) => return false,
			Kind::Button {
				button,
				pressed: false,
			} if self.game_buttons.remove(&(device, button)) => return false,
			Kind::Button {
				button,
				pressed: false,
			} if self.overlay_buttons.remove(&(device, button)) => return true,
			_ => {}
		}
		let take = capture.visible
			&& (capture.deterministic
				|| match kind {
					Kind::Key { .. } | Kind::Text => capture.keyboard,
					Kind::Motion if self.game_buttons.iter().any(|&(from, _)| from == device) => {
						false
					}
					Kind::Motion
						if self.overlay_buttons.iter().any(|&(from, _)| from == device) =>
					{
						true
					}
					Kind::Button { pressed: true, .. } => capture.hit,
					Kind::Motion if touch => capture.hit,
					Kind::Motion | Kind::Button { .. } | Kind::Wheel => capture.mouse,
				});
		match kind {
			Kind::Key {
				code,
				pressed: true,
			} if !take => {
				self.game_keys.insert(code);
			}
			Kind::Button {
				button,
				pressed: true,
			} => {
				let buttons = if take {
					&mut self.overlay_buttons
				} else {
					&mut self.game_buttons
				};
				buttons.insert((device, button));
			}
			_ => {}
		}
		take
	}

	pub fn lost_focus(&mut self) {
		self.game_keys.clear();
		self.game_buttons.clear();
		self.overlay_buttons.clear();
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn deterministic_input_and_game_releases() {
		let mut routing = Routing::default();
		let closed = Capture::default();
		let locked = Capture {
			visible: true,
			deterministic: true,
			..Capture::default()
		};
		let key = |code, pressed| Kind::Key { code, pressed };
		let button = |pressed| Kind::Button { button: 1, pressed };
		assert!(!routing.route(key(20, true), 0, false, false, &closed));
		assert!(!routing.route(button(true), 0, false, false, &closed));
		assert!(routing.route(Kind::Motion, 0, false, false, &locked));
		assert!(!routing.route(key(20, false), 0, false, false, &locked));
		assert!(!routing.route(button(false), 0, false, false, &locked));
		assert!(routing.route(key(21, true), 0, false, false, &locked));
		assert!(routing.route(Kind::Text, 0, false, false, &locked));
		assert!(routing.route(Kind::Wheel, 0, false, false, &locked));
		assert!(!routing.route(key(21, true), 2, true, false, &locked));
		assert!(!routing.route(button(true), 2, true, false, &locked));
		assert!(routing.route(button(false), 0, false, false, &locked));
	}

	#[test]
	fn touch_press_and_release_follow_the_window_under_the_press() {
		let mut routing = Routing::default();
		let over = Capture {
			visible: true,
			hit: true,
			..Capture::default()
		};
		let away = Capture {
			visible: true,
			mouse: true,
			..Capture::default()
		};
		let button = |pressed| Kind::Button { button: 1, pressed };
		assert!(routing.route(button(true), 1, false, true, &over));
		assert!(routing.route(Kind::Motion, 1, false, true, &away));
		assert!(routing.route(button(false), 1, false, true, &away));
		assert!(!routing.route(button(true), 1, false, true, &away));
		assert!(!routing.route(Kind::Motion, 1, false, true, &over));
		assert!(!routing.route(button(false), 1, false, true, &over));
		assert!(routing.route(button(true), 1, false, true, &over));
		assert!(routing.route(button(false), 1, false, true, &Capture::default()));
	}
}
