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

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum Contact {
	#[default]
	Start,
	Tap,
	Drag,
	End,
	Hold,
	Cancel,
	Pan {
		from_x: i32,
		from_y: i32,
	},
	ZoomIn,
	ZoomOut,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Kind {
	Direct(Contact),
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
	pan_slop: f32,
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
			pan_slop: 8.0,
			pinch_min_delta: 90.0,
			pinch_ratio: 1.45,
		}
	}
}

#[derive(Clone, Copy, PartialEq)]
enum TwoFingerMode {
	Undecided {
		start_first: Point,
		start_second: Point,
		start_center: Point,
		start_dist: f32,
	},
	Pan,
	Pinch {
		anchor_dist: f32,
	},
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
		mode: TwoFingerMode,
	},
	TwoFingerLift,
}

#[derive(Default)]
pub struct Recognizer {
	params: Params,
	direct: bool,
	state: State,
	id: u64,
	hold_at: Option<u64>,
	pen: bool,
	origin: Point,
	last: Point,
	tap: Option<(u64, Point)>,
}

impl Recognizer {
	pub fn direct(&mut self, direct: bool) {
		if direct != self.direct {
			self.direct = direct;
			self.params = Params::default();
			if direct {
				self.params.pinch_min_delta = 32.0;
				self.params.pinch_ratio = 1.28;
			}
		}
	}

	fn contact(out: &mut Vec<Action>, point: Point, contact: Contact) {
		Self::actions(out, Button::Left, point, &[Kind::Direct(contact)]);
	}

	fn pan(&self, from: Point, to: Point, out: &mut Vec<Action>) {
		if self.direct {
			// Two motion events often move the midpoint half a point
			// each. Rounding each delta would lose every slow pan.
			let (from_x, from_y) = (from.x as i32, from.y as i32);
			if (from_x, from_y) != (to.x as i32, to.y as i32) {
				Self::contact(out, to, Contact::Pan { from_x, from_y });
			}
		} else if from != to {
			let delta = Point {
				x: to.x - from.x,
				y: to.y - from.y,
			};
			Self::actions(out, Button::Left, delta, &[Kind::Pan]);
		}
	}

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
			if self.direct && matches!(self.state, State::Pending | State::Drag) {
				Self::contact(out, self.last, Contact::Cancel);
				self.state = State::Pending;
			}
			match self.state {
				State::Pending | State::TwoFingerLift => {
					self.state = State::TwoFinger {
						other_id: id,
						other: point,
						mode: TwoFingerMode::Undecided {
							start_first: self.last,
							start_second: point,
							start_center: self.last.midpoint(point),
							start_dist: self.last.distance(point),
						},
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
		self.hold_at = Some(now.wrapping_add(self.params.long_press_us));
		self.pen = pen;
		self.origin = point;
		self.last = point;
		if self.direct {
			Self::contact(out, point, Contact::Start);
		}
	}

	pub fn motion(&mut self, id: u64, point: Point, out: &mut Vec<Action>) {
		match self.state {
			State::Idle | State::Done => return,
			State::TwoFinger {
				other_id,
				mut other,
				mut mode,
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
				let dist = self.last.distance(other);
				match mode {
					TwoFingerMode::Pan => self.pan(old_center, new_center, out),
					TwoFingerMode::Pinch { mut anchor_dist } => {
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
						mode = TwoFingerMode::Pinch { anchor_dist };
					}
					TwoFingerMode::Undecided {
						start_first,
						start_second,
						start_center,
						start_dist,
					} => {
						let d1x = self.last.x - start_first.x;
						let d1y = self.last.y - start_first.y;
						let d2x = other.x - start_second.x;
						let d2y = other.y - start_second.y;
						let d1_len = d1x.hypot(d1y);
						let d2_len = d2x.hypot(d2y);
						let pan_dist = new_center.distance(start_center);
						let pinch_delta = (dist - start_dist).abs();
						let same_direction = d1_len >= self.params.pan_slop
							&& d2_len >= self.params.pan_slop
							&& (d1x * d2x + d1y * d2y) > 0.0;
						// Moving one finger by D changes distance by at most D and
						// centroid by D/2, so > 2*pan_dist requires opposing motion.
						// On the phone one thumb can stay planted. Wait for
						// a second sample to tell this from the first half
						// of a fast swipe along the axis of the fingers.
						let anchored = self.direct
							&& d1_len.min(d2_len) < self.params.pan_slop
							&& old_center.distance(start_center) > self.params.pan_slop / 2.0
							&& pinch_delta > pan_dist * 1.6;
						let pinch_dominant = anchored || pinch_delta > pan_dist * 2.0 + 1.0;
						if pinch_dominant
							&& dist >= start_dist * self.params.pinch_ratio
							&& dist - start_dist >= self.params.pinch_min_delta
						{
							out.push(Action {
								kind: Kind::ZoomIn,
								button: Button::Left,
								point: new_center,
							});
							mode = TwoFingerMode::Pinch { anchor_dist: dist };
						} else if pinch_dominant
							&& dist <= start_dist / self.params.pinch_ratio
							&& start_dist - dist >= self.params.pinch_min_delta
						{
							out.push(Action {
								kind: Kind::ZoomOut,
								button: Button::Left,
								point: new_center,
							});
							mode = TwoFingerMode::Pinch { anchor_dist: dist };
						} else if same_direction
							|| (pan_dist >= self.params.pan_slop && pan_dist > pinch_delta * 1.25)
						{
							self.pan(start_center, new_center, out);
							mode = TwoFingerMode::Pan;
						}
					}
				}
				self.state = State::TwoFinger {
					other_id,
					other,
					mode,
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
			if !self.direct {
				Self::actions(out, Button::Left, self.origin, &[Kind::Move, Kind::Down]);
			}
			self.state = State::Drag;
		}
		if self.state == State::Drag {
			if self.direct {
				Self::contact(out, point, Contact::Drag);
			} else {
				Self::actions(out, Button::Left, point, &[Kind::Move]);
			}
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
			State::Pending if self.direct => {
				if point.within(self.origin, self.params.slop) {
					Self::contact(out, self.origin, Contact::Tap);
				} else {
					Self::contact(out, point, Contact::Drag);
					Self::contact(out, point, Contact::End);
				}
			}
			State::Drag if self.direct => {
				if point != self.last {
					Self::contact(out, point, Contact::Drag);
				}
				Self::contact(out, point, Contact::End);
			}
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
		if self.direct && matches!(self.state, State::Pending | State::Drag) {
			Self::contact(out, self.last, Contact::Cancel);
		} else if self.state == State::Drag {
			Self::actions(out, Button::Left, self.last, &[Kind::Up]);
		}
		self.state = State::Idle;
	}

	pub fn deadline(&self) -> Option<u64> {
		self.hold_at.filter(|_| self.state == State::Pending)
	}

	pub fn tick(&mut self, now: u64, out: &mut Vec<Action>) {
		if self.deadline().is_some_and(|until| now >= until) {
			if self.direct {
				// Only some controls have a secondary action. The receiver
				// can consume the hold or keep tracking until release.
				self.hold_at = None;
				Self::contact(out, self.origin, Contact::Hold);
				return;
			}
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
					Kind::Direct(c) => return format!("{c:?} {} {}", a.point.x, a.point.y),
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
		let (mut recognizer, mut out) = (Recognizer::default(), Vec::new());
		recognizer.down(1, at(100.0, 100.0), 0, FINGER, &mut out);
		recognizer.motion(1, at(104.0, 103.0), &mut out);
		assert_eq!(text(&mut out), "");
		assert_eq!(recognizer.deadline(), Some(500 * MS));
		recognizer.up(1, at(104.0, 103.0), 100 * MS, &mut out);
		assert_eq!(text(&mut out), "m L 100 100; d L 100 100; u L 100 100");
		assert_eq!(recognizer.deadline(), None);
	}

	#[test]
	fn a_drag_starts_where_it_touched_and_ends_where_it_lifts() {
		let (mut recognizer, mut out) = (Recognizer::default(), Vec::new());
		recognizer.down(1, at(100.0, 100.0), 0, FINGER, &mut out);
		recognizer.motion(1, at(115.0, 100.0), &mut out);
		assert_eq!(text(&mut out), "m L 100 100; d L 100 100; m L 115 100");
		// No long press once it has moved.
		recognizer.tick(2000 * MS, &mut out);
		recognizer.motion(1, at(200.0, 150.0), &mut out);
		recognizer.up(1, at(200.0, 150.0), 50 * MS, &mut out);
		assert_eq!(text(&mut out), "m L 200 150; u L 200 150");
	}

	#[test]
	fn a_long_press_right_clicks_and_the_rest_of_the_touch_does_nothing() {
		let (mut recognizer, mut out) = (Recognizer::default(), Vec::new());
		recognizer.down(1, at(50.0, 60.0), 0, FINGER, &mut out);
		recognizer.tick(499 * MS, &mut out);
		assert_eq!(text(&mut out), "");
		recognizer.tick(500 * MS, &mut out);
		assert_eq!(text(&mut out), "f R 50 60; m R 50 60; d R 50 60; u R 50 60");
		assert_eq!(recognizer.deadline(), None);
		recognizer.motion(1, at(90.0, 61.0), &mut out);
		recognizer.up(1, at(90.0, 61.0), 700 * MS, &mut out);
		assert_eq!(text(&mut out), "");
	}

	#[test]
	fn two_fingers_pan_and_pinch_without_stray_clicks() {
		let (mut recognizer, mut out) = (Recognizer::default(), Vec::new());
		recognizer.down(1, at(100.0, 200.0), 0, FINGER, &mut out);
		recognizer.down(2, at(300.0, 200.0), 50 * MS, FINGER, &mut out);
		// Long press is cancelled once a second finger lands.
		assert_eq!(recognizer.deadline(), None);
		recognizer.tick(600 * MS, &mut out);
		assert_eq!(text(&mut out), "");
		// Fast swipe along the finger axis: first finger moves +120 before second
		// arrives — must not falsely trigger pinch zoom.
		recognizer.motion(2, at(420.0, 200.0), &mut out);
		assert_eq!(text(&mut out), "");
		recognizer.motion(1, at(220.0, 200.0), &mut out);
		assert_eq!(text(&mut out), "p L 120 0");
		// Once locked into pan, drifting finger spacing never triggers pinch.
		recognizer.motion(2, at(580.0, 200.0), &mut out);
		assert_eq!(text(&mut out), "p L 80 0");
		recognizer.motion(2, at(250.0, 200.0), &mut out);
		assert_eq!(text(&mut out), "p L -165 0");
		// Lifting one finger then the other emits no stray click.
		recognizer.up(1, at(220.0, 200.0), 700 * MS, &mut out);
		recognizer.motion(2, at(270.0, 200.0), &mut out);
		recognizer.up(2, at(270.0, 200.0), 750 * MS, &mut out);
		assert_eq!(text(&mut out), "");

		// Deliberate opposing pinch-out triggers ZoomIn without pan jitter,
		// and pinching back in triggers ZoomOut.
		recognizer.down(3, at(200.0, 200.0), 800 * MS, FINGER, &mut out);
		recognizer.down(4, at(400.0, 200.0), 810 * MS, FINGER, &mut out);
		recognizer.motion(3, at(140.0, 200.0), &mut out);
		recognizer.motion(4, at(460.0, 200.0), &mut out);
		assert_eq!(text(&mut out), "zi L 300 200");
		recognizer.motion(3, at(210.0, 200.0), &mut out);
		recognizer.motion(4, at(390.0, 200.0), &mut out);
		assert_eq!(text(&mut out), "zo L 300 200");
		recognizer.up(3, at(210.0, 200.0), 850 * MS, &mut out);
		recognizer.up(4, at(390.0, 200.0), 860 * MS, &mut out);
		assert_eq!(text(&mut out), "");

		// Placing a second finger back down before the first lifts resumes panning.
		recognizer.down(5, at(100.0, 100.0), 900 * MS, FINGER, &mut out);
		recognizer.down(6, at(200.0, 100.0), 920 * MS, FINGER, &mut out);
		recognizer.up(6, at(200.0, 100.0), 940 * MS, &mut out);
		recognizer.down(7, at(200.0, 100.0), 960 * MS, FINGER, &mut out);
		recognizer.motion(5, at(120.0, 100.0), &mut out);
		recognizer.motion(7, at(220.0, 100.0), &mut out);
		assert_eq!(text(&mut out), "p L 20 0");
		recognizer.up(5, at(120.0, 100.0), 980 * MS, &mut out);
		recognizer.up(7, at(220.0, 100.0), 1000 * MS, &mut out);
		assert_eq!(text(&mut out), "");
	}

	#[test]
	fn a_new_contact_takes_over_an_interrupted_drag() {
		let (mut recognizer, mut out) = (Recognizer::default(), Vec::new());
		recognizer.down(1, at(100.0, 100.0), 0, FINGER, &mut out);
		recognizer.motion(1, at(130.0, 100.0), &mut out);
		out.clear();
		recognizer.down(2, at(300.0, 300.0), 20 * MS, FINGER, &mut out);
		assert_eq!(text(&mut out), "u L 130 100");
		recognizer.up(2, at(300.0, 300.0), 40 * MS, &mut out);
		assert_eq!(text(&mut out), "m L 300 300; d L 300 300; u L 300 300");
	}

	#[test]
	fn the_pen_takes_over_from_a_resting_hand() {
		let (mut recognizer, mut out) = (Recognizer::default(), Vec::new());
		recognizer.down(1, at(600.0, 600.0), 0, FINGER, &mut out);
		recognizer.down(9, at(100.0, 100.0), 300 * MS, PEN, &mut out);
		// A finger that comes while the pen is down is ignored.
		recognizer.down(2, at(620.0, 640.0), 350 * MS, FINGER, &mut out);
		recognizer.tick(800 * MS, &mut out);
		assert_eq!(
			text(&mut out),
			"f R 100 100; m R 100 100; d R 100 100; u R 100 100"
		);
		recognizer.up(1, at(600.0, 600.0), 750 * MS, &mut out);
		recognizer.up(2, at(620.0, 640.0), 750 * MS, &mut out);
		recognizer.up(9, at(100.0, 100.0), 850 * MS, &mut out);
		assert_eq!(text(&mut out), "");
		recognizer.down(9, at(200.0, 200.0), 900 * MS, PEN, &mut out);
		recognizer.up(9, at(200.0, 200.0), 950 * MS, &mut out);
		assert_eq!(text(&mut out), "m L 200 200; d L 200 200; u L 200 200");
		// The pen is up: a finger works again.
		recognizer.down(1, at(500.0, 500.0), 1000 * MS, FINGER, &mut out);
		recognizer.up(1, at(500.0, 500.0), 1050 * MS, &mut out);
		assert_eq!(text(&mut out), "m L 500 500; d L 500 500; u L 500 500");
	}

	#[test]
	fn a_second_tap_nearby_lands_on_the_first_for_a_double_click() {
		let (mut recognizer, mut out) = (Recognizer::default(), Vec::new());
		recognizer.down(1, at(100.0, 100.0), 0, FINGER, &mut out);
		recognizer.up(1, at(100.0, 100.0), 80 * MS, &mut out);
		out.clear();
		recognizer.down(2, at(109.0, 106.0), 200 * MS, FINGER, &mut out);
		recognizer.up(2, at(109.0, 106.0), 260 * MS, &mut out);
		assert_eq!(text(&mut out), "m L 100 100; d L 100 100; u L 100 100");
		// Too late to be a double click.
		recognizer.down(3, at(109.0, 106.0), 2000 * MS, FINGER, &mut out);
		recognizer.up(3, at(109.0, 106.0), 2050 * MS, &mut out);
		assert_eq!(text(&mut out), "m L 109 106; d L 109 106; u L 109 106");
	}

	#[test]
	fn cancel_releases_a_held_button_and_forgets_the_contact() {
		let (mut recognizer, mut out) = (Recognizer::default(), Vec::new());
		recognizer.down(1, at(10.0, 10.0), 0, FINGER, &mut out);
		recognizer.motion(1, at(40.0, 10.0), &mut out);
		out.clear();
		recognizer.cancel(&mut out);
		assert_eq!(text(&mut out), "u L 40 10");
		recognizer.up(1, at(40.0, 10.0), 20 * MS, &mut out);
		assert_eq!(text(&mut out), "");
		recognizer.down(2, at(10.0, 10.0), 0, FINGER, &mut out);
		recognizer.cancel(&mut out);
		assert_eq!(text(&mut out), "");
		assert_eq!(recognizer.deadline(), None);
		recognizer.down(9, at(10.0, 10.0), 0, PEN, &mut out);
		// A palm taken back: the pen goes on.
		recognizer.lost(1, &mut out);
		assert_eq!(recognizer.deadline(), Some(500 * MS));
		recognizer.lost(9, &mut out);
		assert_eq!(recognizer.deadline(), None);
	}

	#[test]
	fn phone_taps_holds_and_lost_contacts_do_not_send_mouse_clicks() {
		let (mut g, mut out) = (Recognizer::default(), Vec::new());
		g.direct(true);
		g.down(1, at(100., 50.), 0, FINGER, &mut out);
		g.up(1, at(103., 53.), 45 * MS, &mut out);
		assert_eq!(text(&mut out), "Start 100 50; Tap 100 50");
		g.down(1, at(102., 54.), 90 * MS, FINGER, &mut out);
		g.tick(600 * MS, &mut out);
		assert_eq!(g.deadline(), None);
		g.tick(620 * MS, &mut out);
		g.up(1, at(103., 53.), 650 * MS, &mut out);
		assert_eq!(text(&mut out), "Start 102 54; Hold 102 54; Tap 102 54");
		g.down(2, at(101., 49.), 660 * MS, FINGER, &mut out);
		g.motion(2, at(200., 126.), &mut out);
		g.lost(2, &mut out);
		g.up(2, at(210., 126.), 800 * MS, &mut out);
		assert_eq!(text(&mut out), "Start 101 49; Drag 200 126; Cancel 200 126");
	}

	#[test]
	fn phone_pinch_cancels_pending_order_and_accepts_a_stationary_thumb() {
		let (mut g, mut out) = (Recognizer::default(), Vec::new());
		g.direct(true);
		g.down(1, at(200., 100.), 0, FINGER, &mut out);
		g.down(2, at(300., 100.), 10 * MS, FINGER, &mut out);
		g.motion(2, at(320., 100.), &mut out);
		g.motion(2, at(340., 100.), &mut out);
		g.motion(2, at(300., 100.), &mut out);
		g.up(1, at(200., 100.), 100 * MS, &mut out);
		g.up(2, at(300., 100.), 130 * MS, &mut out);
		assert_eq!(
			text(&mut out),
			"Start 200 100; Cancel 200 100; zi L 270 100; zo L 250 100"
		);
	}

	#[test]
	fn phone_pan_preserves_subpoint_motion_and_lifting_does_not_select() {
		let (mut g, mut out) = (Recognizer::default(), Vec::new());
		g.direct(true);
		g.down(1, at(200., 100.), 0, FINGER, &mut out);
		g.down(2, at(300., 100.), 10 * MS, FINGER, &mut out);
		out.clear();
		for i in [20., 21., 22.] {
			g.motion(1, at(200. + i, 100.), &mut out);
			g.motion(2, at(300. + i, 100.), &mut out);
		}
		g.up(1, at(222., 100.), 150 * MS, &mut out);
		g.up(2, at(322., 100.), 175 * MS, &mut out);
		let mut total = 0;
		for action in out {
			let Kind::Direct(Contact::Pan { from_x, from_y }) = action.kind else {
				panic!("{action:?}");
			};
			assert_eq!(from_y, 100);
			total += action.point.x as i32 - from_x;
		}
		assert_eq!(total, 22);
	}
}
