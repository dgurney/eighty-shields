#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Point {
	pub x: f32,
	pub y: f32,
}

impl Point {
	fn within(self, other: Self, radius: f32) -> bool {
		(self.x - other.x).hypot(self.y - other.y) <= radius
	}
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Button {
	Left,
	Right,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Kind {
	Move,
	Down,
	Up,
	Feedback,
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Action {
	pub kind: Kind,
	pub button: Button,
	pub point: Point,
}

#[derive(Clone, Copy)]
pub struct Params {
	pub slop: f32,
	pub long_press_us: u64,
	pub double_tap_us: u64,
	pub double_tap_slop: f32,
}

impl Default for Params {
	fn default() -> Self {
		Self {
			slop: 10.0,
			long_press_us: 500_000,
			double_tap_us: 500_000,
			double_tap_slop: 24.0,
		}
	}
}

#[derive(Clone, Copy, Default, PartialEq, Eq)]
#[repr(u8)]
pub enum State {
	#[default]
	Idle,
	Pending,
	Drag,
	Done,
}

#[derive(Default)]
pub struct Recognizer {
	pub params: Params,
	pub state: State,
	pub id: u64,
	pub start: u64,
	pub pen: bool,
	pub origin: Point,
	pub last: Point,
	pub tap: Option<(u64, Point)>,
}

impl Recognizer {
	fn actions(out: &mut Vec<Action>, button: Button, point: Point, kinds: &[Kind]) {
		out.extend(kinds.iter().map(|&kind| Action {
			kind,
			button,
			point,
		}));
	}

	pub fn down(&mut self, id: u64, point: Point, now: u64, pen: bool, out: &mut Vec<Action>) {
		if self.state != State::Idle && (id == self.id || (self.pen && !pen)) {
			return;
		}
		// A second contact can take over even if a drag's lift was lost.
		self.cancel(out);
		self.state = State::Pending;
		self.id = id;
		self.start = now;
		self.pen = pen;
		self.origin = point;
		self.last = point;
	}

	pub fn motion(&mut self, id: u64, point: Point, out: &mut Vec<Action>) {
		if self.state == State::Idle || id != self.id {
			return;
		}
		if self.state == State::Pending {
			if point.within(self.origin, self.params.slop) {
				return;
			}
			Self::actions(out, Button::Left, self.origin, &[Kind::Move, Kind::Down]);
			self.state = State::Drag;
		}
		if self.state == State::Drag {
			Self::actions(out, Button::Left, point, &[Kind::Move]);
		}
		self.last = point;
	}

	pub fn up(&mut self, id: u64, point: Point, now: u64, out: &mut Vec<Action>) {
		if id != self.id {
			return;
		}
		match self.state {
			State::Pending => {
				// Snap near taps to the first point, within the mouse's 2-pixel radius.
				let point = self
					.tap
					.filter(|&(time, point)| {
						now.wrapping_sub(time) <= self.params.double_tap_us
							&& point.within(self.origin, self.params.double_tap_slop)
					})
					.map_or(self.origin, |(_, point)| point);
				Self::actions(
					out,
					Button::Left,
					point,
					&[Kind::Move, Kind::Down, Kind::Up],
				);
				self.tap = Some((now, point));
			}
			State::Drag => {
				if point != self.last {
					Self::actions(out, Button::Left, point, &[Kind::Move]);
				}
				Self::actions(out, Button::Left, point, &[Kind::Up]);
			}
			_ => {}
		}
		self.state = State::Idle;
	}

	pub fn lost(&mut self, id: u64, out: &mut Vec<Action>) {
		if id == self.id {
			self.cancel(out);
		}
	}

	pub fn cancel(&mut self, out: &mut Vec<Action>) {
		if self.state == State::Drag {
			Self::actions(out, Button::Left, self.last, &[Kind::Up]);
		}
		self.state = State::Idle;
	}

	pub fn deadline(&self) -> Option<u64> {
		(self.state == State::Pending).then(|| self.start.wrapping_add(self.params.long_press_us))
	}

	pub fn tick(&mut self, now: u64, out: &mut Vec<Action>) {
		if self.deadline().is_some_and(|until| now >= until) {
			Self::actions(
				out,
				Button::Right,
				self.origin,
				&[Kind::Feedback, Kind::Move, Kind::Down, Kind::Up],
			);
			self.state = State::Done;
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn snaps_tap_starts_drags_at_contact_and_releases_on_palm_rejection() {
		let mut gesture = Recognizer::default();
		let start = Point { x: 20.0, y: 30.0 };
		let near = Point { x: 35.0, y: 30.0 };
		let mut actions = Vec::new();
		gesture.down(1, start, 0, false, &mut actions);
		gesture.up(1, start, 10, &mut actions);
		gesture.down(2, near, 20, false, &mut actions);
		gesture.up(2, near, 30, &mut actions);
		assert_eq!(actions.len(), 6);
		assert!(actions.iter().all(|a| a.point == start));
		actions.clear();

		gesture.down(3, start, 40, false, &mut actions);
		gesture.motion(3, near, &mut actions);
		gesture.lost(3, &mut actions);
		assert_eq!(
			actions[1],
			Action {
				kind: Kind::Down,
				button: Button::Left,
				point: start
			}
		);
		assert_eq!(
			actions[3],
			Action {
				kind: Kind::Up,
				button: Button::Left,
				point: near
			}
		);
		assert!(gesture.deadline().is_none());
	}

	#[test]
	fn a_pen_rejects_a_finger_and_long_press_fires_once() {
		let mut gesture = Recognizer::default();
		let start = Point { x: 20.0, y: 30.0 };
		let mut actions = Vec::new();
		gesture.down(1, start, 50, true, &mut actions);
		gesture.down(2, Point::default(), 100, false, &mut actions);
		gesture.tick(500_049, &mut actions);
		assert!(actions.is_empty());
		assert_eq!(gesture.deadline(), Some(500_050));
		gesture.tick(500_050, &mut actions);
		gesture.up(1, start, 500_051, &mut actions);
		assert_eq!(
			actions.iter().map(|a| a.kind).collect::<Vec<_>>(),
			[Kind::Feedback, Kind::Move, Kind::Down, Kind::Up]
		);
		assert!(
			actions
				.iter()
				.all(|a| a.button == Button::Right && a.point == start)
		);
	}
}
