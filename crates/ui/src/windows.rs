//! The interface's windows: the arena that holds every window object, the
//! closed set of window classes, and the parts of a window's data that its
//! base classes see.
//!
//! The original's windows are objects of a class tree rooted at `Window`
//! (with `GraphicWindow`, `Window` + `Buffer`, under nearly every class). Here a
//! window is an entry of `InterfaceState::windows`: its `Window` base, and
//! its `Class`, one variant per original class, whose struct holds the
//! class's data past the base: its primary base's part as its first field
//! (`form`, `list_box`, `popup`,...), its other bases' parts, then its own
//! fields, at their original offsets. A pointer to a window is its
//! `WindowId`, the engine's window handle, which this arena issues; a
//! window held by value in another's data (a screen's buttons, the static
//! screens of `InterfaceState`) is an entry of its own, made with its
//! holder, and the holder's field is its `Embedded<T>`.
//!
//! The class decides dispatch (`crate::dispatch`): a virtual slot's function
//! matches the window's `ClassId` and calls the most-derived definition.

use civ3_base::Handle;
use civ3_base::arena::Arena;
use civ3_base::layout::{Layout, OriginalLayout};
use civ3_engine::regions::{WindowId, WindowObject};
use civ3_engine::state::EngineState;
use std::marker::PhantomData;
use std::ops::{Index, IndexMut};

use crate::engine::form::Window;
use crate::picker::{ComboBox, ComboBoxClass, ComboBoxEntry, ComboBoxRef, ComboBoxes};

pub use crate::classes::{Class, ClassId};

/// A window: its `Window` base and its class's data.
#[derive(Clone, Debug)]
pub struct Object {
	pub window: Window,
	pub class: Class,
}

/// What a class's data gives the window arena: its class, its zero-filled
/// state as the original's storage is before its constructor runs, and the
/// windows and engine objects it holds by value.
pub trait WindowClass: Part {
	const CLASS: ClassId;

	/// The data zero-filled, as the original's static or heap storage is
	/// before the constructor: the windows it holds by value made first
	/// (`Windows::make`), and the engine objects it holds by value made in
	/// the engine's arenas (`Held`).
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self;

	/// The windows held by value in the data, which end with it.
	fn embedded(&self, out: &mut Vec<WindowId>);

	/// The engine objects held by value in the data, taken out of the
	/// engine's arenas as the window's storage goes.
	fn dropped(&self, es: &mut EngineState);
}

/// A base class's part of the data of every class derived from it: what a
/// pointer to the base sees of the object.
pub trait Part: Sized {
	fn of(class: &Class) -> Option<&Self>;
	fn of_mut(class: &mut Class) -> Option<&mut Self>;
	/// The class's data as a window's class.
	fn boxed(self) -> Class;
}

/// A window held by value in another's data (or in `InterfaceState`): its
/// handle, with the original layout of the whole object.
pub struct Embedded<T> {
	pub id: WindowId,
	class: PhantomData<fn() -> T>,
}

impl<T> Embedded<T> {
	pub const fn new(id: WindowId) -> Self {
		Self {
			id,
			class: PhantomData,
		}
	}
}

impl<T> Clone for Embedded<T> {
	fn clone(&self) -> Self {
		*self
	}
}
impl<T> Copy for Embedded<T> {}
impl<T> PartialEq for Embedded<T> {
	fn eq(&self, other: &Self) -> bool {
		self.id == other.id
	}
}
impl<T> Eq for Embedded<T> {}
impl<T> std::fmt::Debug for Embedded<T> {
	fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
		write!(f, "Embedded({:?})", self.id)
	}
}

/// A class's struct lays out its data from the `Window` base's end, so its
/// layout's size is the whole object's; a plain `Window`'s is the base's.
const fn whole(layout: Layout) -> Layout {
	Layout {
		align: if layout.align < 4 { 4 } else { layout.align },
		..layout
	}
}

impl<T: OriginalLayout> OriginalLayout for Embedded<T> {
	const LAYOUT: Layout = whole(T::LAYOUT);
}

/// An engine object that the interface holds by value (a sprite, a surface,
/// a font, a frame) and that something keeps a pointer to: an entry of the
/// engine's arena of its kind, made with its holder, and its handle, with
/// the original layout of the object.
pub struct Held<T>(pub Handle<T>);

impl<T> Clone for Held<T> {
	fn clone(&self) -> Self {
		*self
	}
}
impl<T> Copy for Held<T> {}
impl<T> PartialEq for Held<T> {
	fn eq(&self, other: &Self) -> bool {
		self.0 == other.0
	}
}
impl<T> Eq for Held<T> {}
impl<T> std::fmt::Debug for Held<T> {
	fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
		write!(f, "Held({:?})", self.0)
	}
}
impl<T: OriginalLayout> OriginalLayout for Held<T> {
	const LAYOUT: Layout = T::LAYOUT;
}

/// The window arena. Its handles are the engine's window handles, so the
/// engine and the rules keep them where the original keeps a `Window*`.
#[derive(Debug, Default)]
pub struct Windows {
	arena: Arena<Object>,
	/// The windows whose destructor has run and whose storage is still
	/// there (a static's, a frame's until its scope ends). A window's
	/// destructor resets its children, but as in the original it skips every
	/// other one as they take themselves out of its list, so a child can
	/// outlive its parent and still name it. The original's reset of that
	/// child later calls the ended parent's `remove_child`, which finds no
	/// child there (the parent's reset left its count 0) and at most shrinks
	/// the parent's array, which nothing reads again; `Window::reset_window`
	/// skips reaching into an ended parent.
	ended: std::collections::HashSet<WindowId>,
	/// The pickers (`crate::picker`), whose windows are this arena's: a
	/// window class that holds pickers by value makes them in its `zeroed`
	/// (`make_picker`), as it makes the windows it holds.
	pub pickers: ComboBoxes,
	/// The pickers that each window holds by value, made by its class's
	/// `zeroed`, which are freed with it.
	held_pickers: std::collections::HashMap<WindowId, Vec<ComboBoxRef>>,
	/// The pickers made by the `zeroed`s now running, the innermost last.
	making: Vec<Vec<ComboBoxRef>>,
}

impl Windows {
	pub fn new() -> Self {
		Self::default()
	}

	pub fn len(&self) -> usize {
		self.arena.len()
	}
	pub fn is_empty(&self) -> bool {
		self.arena.is_empty()
	}

	/// A window object put in the arena.
	pub fn insert(&mut self, object: Object) -> WindowId {
		self.arena.insert(object).cast::<WindowObject>()
	}

	/// A window of class `T` made in zero-filled storage, as the original's
	/// static storage, heap block (`make_owned_window`) or frame slot
	/// (`ZeroFilled`) is before its constructor runs: the windows it holds
	/// by value first, then the window.
	pub fn make<T: WindowClass>(&mut self, es: &mut EngineState) -> Embedded<T> {
		self.making.push(Vec::new());
		let part = T::zeroed(self, es);
		let pickers = self.making.pop().unwrap_or_default();
		let id = self.insert(Object {
			window: Window::default(),
			class: part.boxed(),
		});
		if !pickers.is_empty() {
			self.held_pickers.insert(id, pickers);
		}
		Embedded::new(id)
	}

	/// A picker of `class` made in zero-filled storage, as its holder's is
	/// before the picker's constructor runs: its windows first, then the
	/// picker. One made by a window class's `zeroed` is that window's, and
	/// is freed with it; any other is its maker's to free (`free_picker`).
	pub fn make_picker(&mut self, es: &mut EngineState, class: ComboBoxClass) -> ComboBoxRef {
		let picker = ComboBox::zeroed(self, es);
		let made = self.pickers.insert(ComboBoxEntry { picker, class });
		if let Some(holder) = self.making.last_mut() {
			holder.push(made);
		}
		made
	}

	/// The picker's storage freed, with the windows it holds by value, after
	/// its destructor ran.
	pub fn free_picker(&mut self, es: &mut EngineState, picker: ComboBoxRef) {
		let entry = self.pickers.remove(picker);
		let mut embedded = Vec::new();
		entry.picker.embedded(&mut embedded);
		for window in embedded {
			self.free(es, window);
		}
	}

	/// A plain window made zero-filled.
	pub fn make_window(&mut self) -> WindowId {
		self.insert(Object {
			window: Window::default(),
			class: Class::Window,
		})
	}

	/// The window's storage freed, with the windows it holds by value and
	/// the engine objects its data holds: the original's operator delete,
	/// or a frame's window going out of scope, after its destructor ran.
	pub fn free(&mut self, es: &mut EngineState, id: WindowId) {
		let object = self
			.arena
			.remove(id.cast())
			.unwrap_or_else(|| panic!("{id:?} freed twice"));
		// A freed window has ended by its absence.
		self.ended.remove(&id);
		object.class.dropped(es);
		let mut embedded = Vec::new();
		object.class.embedded(&mut embedded);
		for child in embedded {
			self.free(es, child);
		}
		for picker in self.held_pickers.remove(&id).unwrap_or_default() {
			self.free_picker(es, picker);
		}
	}

	pub fn contains(&self, id: WindowId) -> bool {
		self.arena.contains(id.cast())
	}

	/// The window's constructor has run on its storage.
	pub fn begin(&mut self, id: WindowId) {
		self.ended.remove(&id);
	}

	/// The window's destructor has run on its storage.
	pub fn end(&mut self, id: WindowId) {
		self.ended.insert(id);
	}

	/// Whether the window has ended: its destructor has run, or its storage
	/// is freed.
	pub fn has_ended(&self, id: WindowId) -> bool {
		self.ended.contains(&id) || !self.contains(id)
	}
	pub fn get(&self, id: WindowId) -> Option<&Object> {
		self.arena.get(id.cast())
	}
	pub fn get_mut(&mut self, id: WindowId) -> Option<&mut Object> {
		self.arena.get_mut(id.cast())
	}

	/// The window's class, which dispatch matches.
	#[track_caller]
	pub fn class(&self, id: WindowId) -> ClassId {
		self[id].class.id()
	}

	/// The window's `Window` base.
	#[track_caller]
	pub fn window(&self, id: WindowId) -> &Window {
		&self[id].window
	}
	#[track_caller]
	pub fn window_mut(&mut self, id: WindowId) -> &mut Window {
		&mut self[id].window
	}

	/// The window's `T` part, where its class derives from `T`, as the
	/// original casts a window's pointer to a base it has.
	#[track_caller]
	pub fn part<T: Part>(&self, id: WindowId) -> &T {
		let object = &self[id];
		T::of(&object.class)
			.unwrap_or_else(|| not_derived(object.class.id(), std::any::type_name::<T>()))
	}
	#[track_caller]
	pub fn part_mut<T: Part>(&mut self, id: WindowId) -> &mut T {
		let object = &mut self[id];
		let class = object.class.id();
		T::of_mut(&mut object.class)
			.unwrap_or_else(|| not_derived(class, std::any::type_name::<T>()))
	}

	/// The window's base and its `T` part at once.
	#[track_caller]
	pub fn window_and_part_mut<T: Part>(&mut self, id: WindowId) -> (&mut Window, &mut T) {
		let object = &mut self[id];
		let class = object.class.id();
		match T::of_mut(&mut object.class) {
			Some(part) => (&mut object.window, part),
			None => not_derived(class, std::any::type_name::<T>()),
		}
	}

	/// Two different windows at once.
	#[track_caller]
	pub fn pair_mut(&mut self, a: WindowId, b: WindowId) -> (&mut Object, &mut Object) {
		self.arena
			.get_pair_mut(a.cast(), b.cast())
			.unwrap_or_else(|| panic!("stale window {a:?} or {b:?}"))
	}

	/// The windows with their handles, in slot order.
	pub fn iter(&self) -> impl Iterator<Item = (WindowId, &Object)> {
		self.arena
			.iter()
			.map(|(handle, object)| (handle.cast(), object))
	}
}

impl Index<WindowId> for Windows {
	type Output = Object;
	#[track_caller]
	fn index(&self, id: WindowId) -> &Object {
		&self.arena[id.cast()]
	}
}

impl IndexMut<WindowId> for Windows {
	#[track_caller]
	fn index_mut(&mut self, id: WindowId) -> &mut Object {
		&mut self.arena[id.cast()]
	}
}

/// A window reached as a class it does not derive from: the original's
/// static types made that impossible.
#[track_caller]
pub fn not_derived(class: ClassId, base: &str) -> ! {
	panic!("a {class:?} is not a {base}")
}

impl Default for Class {
	fn default() -> Self {
		Class::Window
	}
}

#[cfg(test)]
mod tests;
