use std::collections::VecDeque;

use crate::geometry::Rect;

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
#[repr(u8)]
pub enum Kind {
	#[default]
	KeyDown,
	KeyUp,
	Character,
	SystemCharacter,
	MouseMove,
	ButtonDown,
	ButtonUp,
	DoubleClick,
	Wheel,
	Paint,
	TimerTick,
	Scheduled,
	DisplayChange,
	Close,
	Size,
	Activate,
}

impl From<u8> for Kind {
	fn from(value: u8) -> Self {
		const KINDS: [Kind; 16] = [
			Kind::KeyDown,
			Kind::KeyUp,
			Kind::Character,
			Kind::SystemCharacter,
			Kind::MouseMove,
			Kind::ButtonDown,
			Kind::ButtonUp,
			Kind::DoubleClick,
			Kind::Wheel,
			Kind::Paint,
			Kind::TimerTick,
			Kind::Scheduled,
			Kind::DisplayChange,
			Kind::Close,
			Kind::Size,
			Kind::Activate,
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
				| Self::Close
		)
	}
}

#[derive(Clone, Copy)]
pub struct Filter(pub u32);

impl Filter {
	pub const ANY: Self = Self((1 << Kind::Size as u8) - 1);
	pub fn has(self, kind: Kind) -> bool {
		self.0 & (1 << kind as u8) != 0
	}
}

#[derive(Clone, Copy, Debug, Default)]
pub struct Event {
	pub kind: Kind,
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

#[derive(Clone, Copy, Debug, Default)]
pub struct Callback {
	pub tick: usize,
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
	pub fn push_input(&mut self, event: Event) {
		if event.kind == Kind::MouseMove
			&& let Some(last) = self.input.back_mut()
			&& last.kind == Kind::MouseMove
		{
			*last = event;
		} else {
			self.input.push_back(event);
		}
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
}
