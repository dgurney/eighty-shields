#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Point {
	pub x: f32,
	pub y: f32,
}

impl Point {
	fn distance(self, other: Self) -> f32 {
		(self.x - other.x).hypot(self.y - other.y)
	}

	fn within(self, other: Self, radius: f32) -> bool {
		self.distance(other) <= radius
	}

	fn midpoint(self, other: Self) -> Self {
		Self {
			x: (self.x + other.x) * 0.5,
			y: (self.y + other.y) * 0.5,
		}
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
	Pan,
	ZoomIn,
	ZoomOut,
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
	pinch_min_delta: f32,
	pinch_ratio: f32,
}

impl Default for Params {
	fn default() -> Self {
		Self {
			slop: 10.0,
			long_press_us: 500_000,
			double_tap_us: 500_000,
			double_tap_slop: 24.0,
			pinch_min_delta: 60.0,
			pinch_ratio: 1.35,
		}
	}
}

#[derive(Clone, Copy, Default, PartialEq)]
enum State {
	#[default]
	Idle,
	Pending,
	Drag,
	Done,
	TwoFinger {
		other_id: u64,
		other: Point,
		anchor_dist: f32,
	},
	TwoFingerLift,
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
		if !pen {
			match self.state {
				State::Pending | State::TwoFingerLift => {
					self.state = State::TwoFinger {
						other_id: id,
						other: point,
						anchor_dist: self.last.distance(point),
					};
					return;
				}
				State::TwoFinger { .. } => return,
				State::Idle | State::Drag | State::Done => {}
			}
		}
		// A pen or a new contact after a drag/long press takes over cleanly.
		self.cancel(out);
		self.state = State::Pending;
		self.id = id;
		self.start = now;
		self.pen = pen;
		self.origin = point;
		self.last = point;
	}

	pub fn motion(&mut self, id: u64, point: Point, out: &mut Vec<Action>) {
		match self.state {
			State::Idle | State::Done => return,
			State::TwoFinger {
				other_id,
				mut other,
				mut anchor_dist,
			} => {
				if id != self.id && id != other_id {
					return;
				}
				let old_center = self.last.midpoint(other);
				if id == self.id {
					self.last = point;
				} else {
					other = point;
				}
				let new_center = self.last.midpoint(other);
				let dx = new_center.x - old_center.x;
				let dy = new_center.y - old_center.y;
				if dx != 0.0 || dy != 0.0 {
					out.push(Action {
						kind: Kind::Pan,
						button: Button::Left,
						point: Point { x: dx, y: dy },
					});
				}
				let dist = self.last.distance(other);
				if dist >= anchor_dist * self.params.pinch_ratio
					&& dist - anchor_dist >= self.params.pinch_min_delta
				{
					out.push(Action {
						kind: Kind::ZoomIn,
						button: Button::Left,
						point: new_center,
					});
					anchor_dist = dist;
				} else if dist <= anchor_dist / self.params.pinch_ratio
					&& anchor_dist - dist >= self.params.pinch_min_delta
				{
					out.push(Action {
						kind: Kind::ZoomOut,
						button: Button::Left,
						point: new_center,
					});
					anchor_dist = dist;
				}
				self.state = State::TwoFinger {
					other_id,
					other,
					anchor_dist,
				};
				return;
			}
			State::TwoFingerLift => {
				if id == self.id {
					self.last = point;
				}
				return;
			}
			State::Pending | State::Drag => {}
		}
		if id != self.id {
			return;
		}
		if self.state == State::Pending {
			self.last = point;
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
		match self.state {
			State::TwoFinger {
				other_id, other, ..
			} => {
				if id == self.id {
					self.id = other_id;
					self.last = other;
					self.state = State::TwoFingerLift;
				} else if id == other_id {
					self.state = State::TwoFingerLift;
				}
				return;
			}
			State::TwoFingerLift => {
				if id == self.id {
					self.state = State::Idle;
				}
				return;
			}
			_ => {}
		}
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
		match self.state {
			State::TwoFinger {
				other_id, other, ..
			} => {
				if id == self.id {
					self.id = other_id;
					self.last = other;
					self.state = State::TwoFingerLift;
				} else if id == other_id {
					self.state = State::TwoFingerLift;
				}
			}
			State::TwoFingerLift => {
				if id == self.id {
					self.state = State::Idle;
				}
			}
			_ if id == self.id => self.cancel(out),
			_ => {}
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
					Kind::Pan => "p",
					Kind::ZoomIn => "zi",
					Kind::ZoomOut => "zo",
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
	fn two_fingers_pan_and_pinch_without_stray_clicks() {
		let (mut r, mut out) = (Recognizer::default(), Vec::new());
		r.down(1, at(100.0, 200.0), 0, FINGER, &mut out);
		r.down(2, at(300.0, 200.0), 50 * MS, FINGER, &mut out);
		// Long press is cancelled once a second finger lands.
		assert_eq!(r.deadline(), None);
		r.tick(600 * MS, &mut out);
		assert_eq!(text(&mut out), "");
		// Both fingers move right 40 and down 20: centroid moves (+40, +20).
		r.motion(1, at(140.0, 220.0), &mut out);
		r.motion(2, at(340.0, 220.0), &mut out);
		assert_eq!(text(&mut out), "p L 20 10; p L 20 10");
		// Small spacing jitter does not trigger pinch zoom.
		r.motion(2, at(360.0, 220.0), &mut out);
		assert_eq!(text(&mut out), "p L 10 0");
		// Spread past 1.35x and >= 60 pts triggers ZoomIn.
		r.motion(2, at(430.0, 220.0), &mut out);
		assert_eq!(text(&mut out), "p L 35 0; zi L 285 220");
		// Pinch inward past threshold triggers ZoomOut.
		r.motion(2, at(220.0, 220.0), &mut out);
		assert_eq!(text(&mut out), "p L -105 0; zo L 180 220");
		// Lifting one finger then the other emits no stray click.
		r.up(1, at(140.0, 220.0), 700 * MS, &mut out);
		r.motion(2, at(240.0, 220.0), &mut out);
		r.up(2, at(240.0, 220.0), 750 * MS, &mut out);
		assert_eq!(text(&mut out), "");
		// Placing a second finger back down before the first lifts resumes panning.
		r.down(3, at(100.0, 100.0), 800 * MS, FINGER, &mut out);
		r.down(4, at(200.0, 100.0), 820 * MS, FINGER, &mut out);
		r.up(4, at(200.0, 100.0), 840 * MS, &mut out);
		r.down(5, at(200.0, 100.0), 860 * MS, FINGER, &mut out);
		r.motion(5, at(220.0, 100.0), &mut out);
		assert_eq!(text(&mut out), "p L 10 0");
		r.up(3, at(100.0, 100.0), 880 * MS, &mut out);
		r.up(5, at(220.0, 100.0), 900 * MS, &mut out);
		assert_eq!(text(&mut out), "");
	}

	#[test]
	fn a_new_contact_takes_over_an_interrupted_drag() {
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
}
