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
struct Params {
	slop: f32,
	long_press_us: u64,
	double_tap_us: u64,
	double_tap_slop: f32,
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
enum State {
	#[default]
	Idle,
	Pending,
	Drag,
	Done,
}

#[derive(Default)]
pub struct Recognizer {
	params: Params,
	state: State,
	id: u64,
	start: u64,
	pen: bool,
	origin: Point,
	last: Point,
	tap: Option<(u64, Point)>,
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

	const MS: u64 = 1000;
	const FINGER: bool = false;
	const PEN: bool = true;

	fn at(x: f32, y: f32) -> Point {
		Point { x, y }
	}

	// "m L 10 20" etc., one per action, so that a failure shows what came out.
	fn text(out: &mut Vec<Action>) -> String {
		let text = out
			.iter()
			.map(|a| {
				let kind = match a.kind {
					Kind::Move => "m",
					Kind::Down => "d",
					Kind::Up => "u",
					Kind::Feedback => "f",
				};
				let button = if a.button == Button::Left { "L" } else { "R" };
				format!("{kind} {button} {} {}", a.point.x, a.point.y)
			})
			.collect::<Vec<_>>()
			.join("; ");
		out.clear();
		text
	}

	#[test]
	fn a_tap_clicks_where_it_touched_once_it_lifts() {
		let (mut r, mut out) = (Recognizer::default(), Vec::new());
		r.down(1, at(100.0, 100.0), 0, FINGER, &mut out);
		r.motion(1, at(104.0, 103.0), &mut out);
		assert_eq!(text(&mut out), "");
		assert_eq!(r.deadline(), Some(500 * MS));
		r.up(1, at(104.0, 103.0), 100 * MS, &mut out);
		assert_eq!(text(&mut out), "m L 100 100; d L 100 100; u L 100 100");
		assert_eq!(r.deadline(), None);
	}

	#[test]
	fn a_drag_starts_where_it_touched_and_ends_where_it_lifts() {
		let (mut r, mut out) = (Recognizer::default(), Vec::new());
		r.down(1, at(100.0, 100.0), 0, FINGER, &mut out);
		r.motion(1, at(115.0, 100.0), &mut out);
		assert_eq!(text(&mut out), "m L 100 100; d L 100 100; m L 115 100");
		// No long press once it has moved.
		r.tick(2000 * MS, &mut out);
		r.motion(1, at(200.0, 150.0), &mut out);
		r.up(1, at(200.0, 150.0), 50 * MS, &mut out);
		assert_eq!(text(&mut out), "m L 200 150; u L 200 150");
	}

	#[test]
	fn a_long_press_right_clicks_and_the_rest_of_the_touch_does_nothing() {
		let (mut r, mut out) = (Recognizer::default(), Vec::new());
		r.down(1, at(50.0, 60.0), 0, FINGER, &mut out);
		r.tick(499 * MS, &mut out);
		assert_eq!(text(&mut out), "");
		r.tick(500 * MS, &mut out);
		assert_eq!(text(&mut out), "f R 50 60; m R 50 60; d R 50 60; u R 50 60");
		assert_eq!(r.deadline(), None);
		r.motion(1, at(90.0, 61.0), &mut out);
		r.up(1, at(90.0, 61.0), 700 * MS, &mut out);
		assert_eq!(text(&mut out), "");
	}

	#[test]
	fn a_new_contact_takes_the_place_of_the_last() {
		let (mut r, mut out) = (Recognizer::default(), Vec::new());
		r.down(1, at(100.0, 100.0), 0, FINGER, &mut out);
		r.down(2, at(300.0, 300.0), 400 * MS, FINGER, &mut out);
		// The first one's long press is gone with it.
		r.tick(600 * MS, &mut out);
		r.motion(1, at(150.0, 100.0), &mut out);
		r.up(1, at(150.0, 100.0), 650 * MS, &mut out);
		assert_eq!(text(&mut out), "");
		r.up(2, at(300.0, 300.0), 700 * MS, &mut out);
		assert_eq!(text(&mut out), "m L 300 300; d L 300 300; u L 300 300");

		// Even a drag gives way, its button coming up first.
		let (mut r, mut out) = (Recognizer::default(), Vec::new());
		r.down(1, at(100.0, 100.0), 0, FINGER, &mut out);
		r.motion(1, at(130.0, 100.0), &mut out);
		out.clear();
		r.down(2, at(300.0, 300.0), 20 * MS, FINGER, &mut out);
		assert_eq!(text(&mut out), "u L 130 100");
		r.up(2, at(300.0, 300.0), 40 * MS, &mut out);
		assert_eq!(text(&mut out), "m L 300 300; d L 300 300; u L 300 300");
	}

	#[test]
	fn the_pen_takes_over_from_a_resting_hand() {
		let (mut r, mut out) = (Recognizer::default(), Vec::new());
		r.down(1, at(600.0, 600.0), 0, FINGER, &mut out);
		r.down(9, at(100.0, 100.0), 300 * MS, PEN, &mut out);
		// A finger that comes while the pen is down is ignored.
		r.down(2, at(620.0, 640.0), 350 * MS, FINGER, &mut out);
		r.tick(800 * MS, &mut out);
		assert_eq!(
			text(&mut out),
			"f R 100 100; m R 100 100; d R 100 100; u R 100 100"
		);
		r.up(1, at(600.0, 600.0), 750 * MS, &mut out);
		r.up(2, at(620.0, 640.0), 750 * MS, &mut out);
		r.up(9, at(100.0, 100.0), 850 * MS, &mut out);
		assert_eq!(text(&mut out), "");
		r.down(9, at(200.0, 200.0), 900 * MS, PEN, &mut out);
		r.up(9, at(200.0, 200.0), 950 * MS, &mut out);
		assert_eq!(text(&mut out), "m L 200 200; d L 200 200; u L 200 200");
		// The pen is up: a finger works again.
		r.down(1, at(500.0, 500.0), 1000 * MS, FINGER, &mut out);
		r.up(1, at(500.0, 500.0), 1050 * MS, &mut out);
		assert_eq!(text(&mut out), "m L 500 500; d L 500 500; u L 500 500");
	}

	#[test]
	fn a_second_tap_nearby_lands_on_the_first_for_a_double_click() {
		let (mut r, mut out) = (Recognizer::default(), Vec::new());
		r.down(1, at(100.0, 100.0), 0, FINGER, &mut out);
		r.up(1, at(100.0, 100.0), 80 * MS, &mut out);
		out.clear();
		r.down(2, at(109.0, 106.0), 200 * MS, FINGER, &mut out);
		r.up(2, at(109.0, 106.0), 260 * MS, &mut out);
		assert_eq!(text(&mut out), "m L 100 100; d L 100 100; u L 100 100");
		// Too late to be a double click.
		r.down(3, at(109.0, 106.0), 2000 * MS, FINGER, &mut out);
		r.up(3, at(109.0, 106.0), 2050 * MS, &mut out);
		assert_eq!(text(&mut out), "m L 109 106; d L 109 106; u L 109 106");
	}

	#[test]
	fn cancel_releases_a_held_button_and_forgets_the_contact() {
		let (mut r, mut out) = (Recognizer::default(), Vec::new());
		r.down(1, at(10.0, 10.0), 0, FINGER, &mut out);
		r.motion(1, at(40.0, 10.0), &mut out);
		out.clear();
		r.cancel(&mut out);
		assert_eq!(text(&mut out), "u L 40 10");
		r.up(1, at(40.0, 10.0), 20 * MS, &mut out);
		assert_eq!(text(&mut out), "");
		r.down(2, at(10.0, 10.0), 0, FINGER, &mut out);
		r.cancel(&mut out);
		assert_eq!(text(&mut out), "");
		assert_eq!(r.deadline(), None);
		r.down(9, at(10.0, 10.0), 0, PEN, &mut out);
		// A palm taken back: the pen goes on.
		r.lost(1, &mut out);
		assert_eq!(r.deadline(), Some(500 * MS));
		r.lost(9, &mut out);
		assert_eq!(r.deadline(), None);
	}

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
