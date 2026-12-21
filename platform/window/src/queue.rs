use std::collections::VecDeque;

use crate::geometry::Rect;
use crate::gesture::Contact;

// The window's events, in the order of their bits in a Filter.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
#[repr(u8)]
pub enum Kind {
	// A key, `key` (a virtual-key code), from the host or post_key_down;
	// `system` where Alt is held without Control, or for F10.
	#[default]
	KeyDown,
	KeyUp,
	// The character a key down typed (translate's), `character`, of
	// Windows-1252; a system key's apart.
	Character,
	SystemCharacter,
	// The pointer at (`x`, `y`) in the window, and `button`'s; a press soon
	// after the last one at its place is a double click.
	MouseMove,
	ButtonDown,
	ButtonUp,
	DoubleClick,
	// The wheel turned by `wheel` (120 a notch, up positive), the pointer at
	// (`x`, `y`) on the screen.
	Wheel,
	// Smooth pixel-space map pan by (`x`, `y`) screen pixels added to scroll,
	// and pinch zoom (`wheel > 0` zoom in, `< 0` zoom out).
	MapPan,
	MapZoom,
	// `area` of the window to be painted, which no longer is; erased black
	// first where the window was shown or placed since. What is presented in
	// the window is clipped to it while it is handled.
	Paint,
	// post_timer_tick's `tick_object`.
	TimerTick,
	// A queued timer's tick, which dispatch gives the game's timer, `timer`,
	// with its id, `timer_id`.
	Scheduled,
	// The display's size changed (a pending pump is woken to take it), and
	// the close button or Alt+F4.
	DisplayChange,
	Close,
	// Given to the game's handler at once, never queued: the window's size,
	// `width` and `height`; and its activation, `active`.
	Size,
	Activate,
	// Direct phone gestures, in points.
	Touch,
}

impl From<u8> for Kind {
	fn from(value: u8) -> Self {
		const KINDS: [Kind; 19] = [
			Kind::KeyDown,
			Kind::KeyUp,
			Kind::Character,
			Kind::SystemCharacter,
			Kind::MouseMove,
			Kind::ButtonDown,
			Kind::ButtonUp,
			Kind::DoubleClick,
			Kind::Wheel,
			Kind::MapPan,
			Kind::MapZoom,
			Kind::Paint,
			Kind::TimerTick,
			Kind::Scheduled,
			Kind::DisplayChange,
			Kind::Close,
			Kind::Size,
			Kind::Activate,
			Kind::Touch,
		];
		KINDS[usize::from(value)]
	}
}

impl Kind {
	fn is_input(self) -> bool {
		matches!(
			self,
			Self::KeyDown
				| Self::KeyUp
				| Self::Character
				| Self::SystemCharacter
				| Self::MouseMove
				| Self::ButtonDown
				| Self::ButtonUp
				| Self::DoubleClick
				| Self::Wheel
				| Self::MapPan
				| Self::MapZoom
				| Self::Touch
				| Self::Close
		)
	}
}

// Which events a peek takes: a set of kinds. The named sets are the
// original pumps' message ranges: the keys' (0x100 to 0x108: the key downs
// and ups, system keys' among them, and the characters, a system key's among
// them), the characters' (0x102), the mouse's (0x200 to 0x20a), painting
// (0x0f), the engine timers' ticks (0x401), and every event (0, 0).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Filter(pub u32);

impl Filter {
	pub const ANY: Self = Self((1 << Kind::Size as u8) - 1).or(Self::only(Kind::Touch));
	pub const KEY: Self = Self::only(Kind::KeyDown)
		.or(Self::only(Kind::KeyUp))
		.or(Self::only(Kind::Character))
		.or(Self::only(Kind::SystemCharacter));
	pub const CHARACTER: Self = Self::only(Kind::Character);
	pub const MOUSE: Self = Self::only(Kind::MouseMove)
		.or(Self::only(Kind::ButtonDown))
		.or(Self::only(Kind::ButtonUp))
		.or(Self::only(Kind::DoubleClick))
		.or(Self::only(Kind::Wheel))
		.or(Self::only(Kind::MapPan))
		.or(Self::only(Kind::MapZoom))
		.or(Self::only(Kind::Touch));
	pub const PAINT: Self = Self::only(Kind::Paint);
	pub const TIMER_TICK: Self = Self::only(Kind::TimerTick);

	pub const fn only(kind: Kind) -> Self {
		Self(1 << kind as u8)
	}

	pub const fn or(self, other: Self) -> Self {
		Self(self.0 | other.0)
	}

	pub fn has(self, kind: Kind) -> bool {
		self.0 & (1 << kind as u8) != 0
	}
}

// An event of the window. Key and button values are the virtual-key codes
// that game data holds (`input`).
#[derive(Clone, Copy, Debug, Default)]
pub struct Event {
	pub kind: Kind,
	pub contact: Contact,
	pub key: u32,
	pub system: bool,
	pub character: u32,
	pub button: u32,
	pub x: i32,
	pub y: i32,
	pub wheel: i32,
	pub width: i32,
	pub height: i32,
	pub active: bool,
	pub area: Rect,
	pub tick_object: usize,
	pub timer: Callback,
	pub timer_id: u32,
	// A host key down's physical key and modifiers, from which translate
	// finds its character; 0 for a posted one, which falls back on the key.
	pub scancode: u32,
	pub modifiers: u32,
}

impl Event {
	pub fn new(kind: Kind) -> Self {
		Self {
			kind,
			..Self::default()
		}
	}
}

// A queued timer's target, which the game's timer() gets with each tick:
// the game's own token. A timer started again for the same `user` keeps
// its id.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Callback {
	pub user: usize,
}

#[derive(Clone, Copy)]
struct Timer {
	id: u32,
	period: u32,
	due: u64,
	callback: Callback,
}

#[derive(Default)]
pub struct Queue {
	pub posted: VecDeque<Event>,
	input: VecDeque<Event>,
	timers: Vec<Timer>,
	timer_ids: u32,
}

impl Queue {
	// A translated tap has just left the input queue. Its pointer
	// events take that same place, ahead of any later gestures. A
	// button down can open a modal loop that needs to find the up.
	pub fn prepend_click(&mut self, x: i32, y: i32, button: u32, double: bool) {
		let motion = Event {
			x,
			y,
			..Event::new(Kind::MouseMove)
		};
		let press = Event {
			kind: if double {
				Kind::DoubleClick
			} else {
				Kind::ButtonDown
			},
			button,
			..motion
		};
		self.input.push_front(Event {
			kind: Kind::ButtonUp,
			..press
		});
		self.input.push_front(press);
		self.input.push_front(motion);
	}

	pub fn push_input(&mut self, event: Event) {
		if let Some(last) = self.input.back_mut()
			&& last.kind == event.kind
		{
			// A drag gives the latest position. For a two-finger pan
			// keep the first midpoint too, so no distance is lost.
			match (event.kind, last.contact, event.contact) {
				(Kind::MouseMove, ..) | (Kind::Touch, Contact::Drag, Contact::Drag) => {
					*last = event;
					return;
				}
				(Kind::MapPan, ..) => {
					last.x = last.x.saturating_add(event.x);
					last.y = last.y.saturating_add(event.y);
					return;
				}
				(Kind::Touch, Contact::Pan { .. }, Contact::Pan { from_x, from_y })
					if (last.x, last.y) == (from_x, from_y) =>
				{
					(last.x, last.y) = (event.x, event.y);
					return;
				}
				_ => {}
			}
		}
		self.input.push_back(event);
	}

	pub fn post_once(&mut self, kind: Kind) -> bool {
		if self.posted.iter().any(|e| e.kind == kind) {
			return false;
		}
		self.posted.push_back(Event::new(kind));
		true
	}

	pub fn input_pending(&self) -> bool {
		!self.input.is_empty() || self.posted.iter().any(|e| e.kind.is_input())
	}

	pub fn find(
		&mut self,
		filter: Filter,
		remove: bool,
		paint: Option<Rect>,
		now: impl FnOnce() -> u64,
	) -> Option<(Event, bool)> {
		for (queue, input) in [(&mut self.posted, false), (&mut self.input, true)] {
			if let Some(index) = queue.iter().position(|event| filter.has(event.kind)) {
				let event = if remove {
					queue.remove(index).unwrap()
				} else {
					queue[index]
				};
				return Some((event, input && remove));
			}
		}
		if filter.has(Kind::Paint)
			&& let Some(area) = paint
		{
			return Some((
				Event {
					area,
					..Event::new(Kind::Paint)
				},
				false,
			));
		}
		if filter.has(Kind::Scheduled) {
			let now = now();
			if let Some(timer) = self.timers.iter_mut().find(|timer| timer.due <= now) {
				if remove {
					timer.due = now + u64::from(timer.period.max(10));
				}
				return Some((
					Event {
						timer: timer.callback,
						timer_id: timer.id,
						..Event::new(Kind::Scheduled)
					},
					false,
				));
			}
		}
		None
	}

	pub fn start_timer(&mut self, period: u32, callback: Callback, now: u64) -> (u32, bool) {
		let due = now + u64::from(period);
		if let Some(timer) = self
			.timers
			.iter_mut()
			.find(|timer| timer.callback.user == callback.user)
		{
			*timer = Timer {
				period,
				due,
				callback,
				..*timer
			};
			return (timer.id, false);
		}
		let id = 0x7000_u32.wrapping_add(self.timer_ids);
		self.timer_ids = self.timer_ids.wrapping_add(1);
		self.timers.push(Timer {
			id,
			period,
			due,
			callback,
		});
		(id, true)
	}

	pub fn cancel_timer(&mut self, id: u32) -> bool {
		let count = self.timers.len();
		self.timers.retain(|timer| timer.id != id);
		count != self.timers.len()
	}

	pub fn clear_timers(&mut self) {
		self.timers.clear();
	}
	pub fn next_due(&self) -> u64 {
		self.timers
			.iter()
			.map(|timer| timer.due)
			.min()
			.unwrap_or(u64::MAX)
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn filters_skip_without_consuming_other_events() {
		let mouse = Filter((1 << Kind::MouseMove as u8) | (1 << Kind::ButtonUp as u8));
		assert!(mouse.has(Kind::MouseMove));
		assert!(mouse.has(Kind::ButtonUp));
		assert!(!mouse.has(Kind::KeyDown));
		assert!(!Filter::ANY.has(Kind::Size));
		let mut queue = Queue::default();
		queue.posted.push_back(Event::new(Kind::KeyDown));
		queue.push_input(Event::new(Kind::ButtonUp));
		assert_eq!(
			queue.find(mouse, false, None, || 0).unwrap().0.kind,
			Kind::ButtonUp
		);
		assert!(queue.find(mouse, true, None, || 0).unwrap().1);
		assert_eq!(
			queue.find(Filter::ANY, true, None, || 0).unwrap().0.kind,
			Kind::KeyDown
		);
	}

	#[test]
	fn posted_input_paint_timers_and_adjacent_moves() {
		let mut queue = Queue::default();
		let motion = |x| Event {
			x,
			..Event::new(Kind::MouseMove)
		};
		queue.push_input(motion(10));
		queue.push_input(motion(20));
		queue.push_input(Event::new(Kind::ButtonDown));
		queue.push_input(motion(30));
		queue.posted.push_back(Event::new(Kind::DisplayChange));
		queue.start_timer(5, Callback::default(), 0);
		let paint = Rect::sized(10, 10, 4, 8);
		let next = |queue: &mut Queue, area| queue.find(Filter::ANY, true, area, || 5).unwrap().0;
		assert_eq!(next(&mut queue, Some(paint)).kind, Kind::DisplayChange);
		assert_eq!(next(&mut queue, Some(paint)).x, 20);
		assert_eq!(next(&mut queue, Some(paint)).kind, Kind::ButtonDown);
		assert_eq!(next(&mut queue, Some(paint)).x, 30);
		assert_eq!(next(&mut queue, Some(paint)).area, paint);
		assert_eq!(next(&mut queue, Some(paint)).kind, Kind::Paint);
		assert_eq!(next(&mut queue, None).kind, Kind::Scheduled);
		assert_eq!(queue.next_due(), 15);
	}

	#[test]
	fn a_translated_tap_keeps_its_place_in_the_input_queue() {
		let mut queue = Queue::default();
		queue.push_input(Event::new(Kind::Touch));
		queue.posted.push_back(Event::new(Kind::TimerTick));
		queue.prepend_click(713, 45, 1, true);
		let mut next = || queue.find(Filter::ANY, true, None, || 0).unwrap();
		assert_eq!(next().0.kind, Kind::TimerTick);
		for (kind, button) in [
			(Kind::MouseMove, 0),
			(Kind::DoubleClick, 1),
			(Kind::ButtonUp, 1),
		] {
			let (event, update_state) = next();
			assert!(update_state);
			assert_eq!(
				(event.kind, event.button, event.x, event.y),
				(kind, button, 713, 45)
			);
		}
		assert_eq!(next().0.kind, Kind::Touch);
	}

	#[test]
	fn phone_motion_keeps_the_endpoint_and_gesture_boundaries() {
		use Contact::{Cancel, Drag, End, Pan, Start, ZoomIn};
		let mut queue = Queue::default();
		let pan = |from_x, from_y| Pan { from_x, from_y };
		for (contact, x, y) in [
			(Start, 10, 0),
			(Drag, 30, 25),
			(Drag, 15, 5),
			(End, 15, 5),
			(Start, 20, 10),
			(Cancel, 20, 10),
			(pan(25, 20), 30, 40),
			(pan(30, 40), 45, 50),
			(pan(80, 90), 78, 89),
			(ZoomIn, 78, 89),
			(ZoomIn, 78, 89),
		] {
			queue.push_input(Event {
				contact,
				x,
				y,
				..Event::new(Kind::Touch)
			});
		}
		let contacts: Vec<_> = queue.input.iter().map(|e| (e.contact, e.x, e.y)).collect();
		assert_eq!(
			contacts,
			[
				(Start, 10, 0),
				(Drag, 15, 5),
				(End, 15, 5),
				(Start, 20, 10),
				(Cancel, 20, 10),
				(pan(25, 20), 45, 50),
				(pan(80, 90), 78, 89),
				(ZoomIn, 78, 89),
				(ZoomIn, 78, 89),
			]
		);
	}

	#[test]
	fn adjacent_map_pans_coalesce_by_summing() {
		let mut queue = Queue::default();
		queue.push_input(Event {
			x: 12,
			y: -5,
			..Event::new(Kind::MapPan)
		});
		queue.push_input(Event {
			x: -4,
			y: 9,
			..Event::new(Kind::MapPan)
		});
		let (event, removed) = queue.find(Filter::MOUSE, true, None, || 0).unwrap();
		assert!(removed);
		assert_eq!(event.kind, Kind::MapPan);
		assert_eq!((event.x, event.y), (8, 4));
		assert!(queue.find(Filter::ANY, true, None, || 0).is_none());
	}
}
