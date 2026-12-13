//! The preferences screen (`screens::preferences_screen`), the form that
//! the main screen's Preferences opens, and its animation speed picker.

use civ3_base::{F64, Fields};
use civ3_engine::flc::Sprite;
use civ3_engine::pcx::BufferClass;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::check_box::CheckBox;
use crate::controls::FlatButton;
use crate::engine::form::GraphicWindow;
use crate::picker::{ComboBoxClass, ComboBoxRef, HeldComboBox};
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// `PWComboBox` (vtable preferences_combo_box_vtable, 0x0066e798),
/// 0x34d8 bytes: the animation speed's picker. Its fields lie past the
/// picker's base.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct PreferencesComboBox {
	/// 0x34bc
	#[layout(offset = 0x34bc)]
	#[hash(skip)]
	pub owner: Option<WindowId>,
	/// 0x34c0
	pub count: u32,
	/// 0x34c4, skipped by both PLSComboBox and PWComboBox
	/// before the position and size.
	pub reserved: u32,
	/// 0x34c8
	pub x: i32,
	/// 0x34cc
	pub y: i32,
	/// 0x34d0
	pub width: i32,
	/// 0x34d4
	pub height: i32,
}

impl PreferencesComboBox {
	pub const SIZE: u32 = 0x34d8;

	/// The picker's class's fields.
	pub fn of<'a>(cx: &'a UiCx<'_>, picker: ComboBoxRef) -> &'a PreferencesComboBox {
		match &cx.ui.windows.pickers[picker].class {
			ComboBoxClass::PreferencesComboBox(own) => own,
			_ => panic!("{picker:?} is no preferences picker"),
		}
	}

	pub fn of_mut<'a>(cx: &'a mut UiCx<'_>, picker: ComboBoxRef) -> &'a mut PreferencesComboBox {
		match &mut cx.ui.windows.pickers[picker].class {
			ComboBoxClass::PreferencesComboBox(own) => own,
			_ => panic!("{picker:?} is no preferences picker"),
		}
	}
}

/// `PrefsWin` (vtables preferences_window_vtable, 0x0066e628, and
/// its surface's preferences_window_surface_vtable, 0x0066e614), 0x15cb0 bytes:
/// the global preferences_screen.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct PreferencesWindow {
	#[hash(skip)]
	pub form: GraphicWindow,
	/// 0x0574
	#[hash(skip)]
	pub background: Held<Sprite>,
	/// 0x05a0
	#[hash(skip)]
	pub ok_button: Embedded<FlatButton>,
	/// 0x0c74
	#[hash(skip)]
	pub cancel_button: Embedded<FlatButton>,
	/// 0x1348; the 30th is all of the sound's, the 31st the music's and
	/// the 32nd the effects' (0xd8a0, 0xdf34 and 0xe5c8)
	#[hash(skip)]
	pub boxes: [Embedded<CheckBox>; 33],
	/// 0xec5c
	pub all: u8,
	/// 0xec5d
	pub effects: u8,
	/// 0xec5e
	pub music: u8,
	/// 0xec5f
	pub old_effects: u8,
	/// 0xec60
	pub old_music: u8,
	/// 0xec61
	pub accepted: u8,
	pub pad1: [u8; 2],
	/// 0xec64
	#[hash(skip)]
	pub speed_picker: HeldComboBox<PreferencesComboBox>,
	/// 0x1213c
	#[hash(skip)]
	pub effects_slider: Embedded<ScrollBar>,
	/// 0x134fc
	#[hash(skip)]
	pub music_slider: Embedded<ScrollBar>,
	/// 0x148bc
	#[hash(skip)]
	pub main_slider: Embedded<ScrollBar>,
	/// 0x15c7c
	pub saved_effects_volume: i32,
	/// 0x15c80
	pub saved_music_volume: i32,
	/// 0x15c84
	pub saved_main_volume: i32,
	/// 0x15c88
	pub animation_speed: i32,
	pub pad2: [u8; 4],
	/// 0x15c90
	pub main_fraction: F64,
	/// 0x15c98
	pub main_volume: F64,
	/// 0x15ca0
	pub sound_volume: F64,
	/// 0x15ca8
	pub music_volume: F64,
}

impl PreferencesWindow {
	pub const SIZE: u32 = 0x15cb0;
	/// The boxes of all of the sound, of the music and of the effects.
	pub const ALL_BOX: usize = 30;
	pub const MUSIC_BOX: usize = 31;
	pub const EFFECTS_BOX: usize = 32;

	/// The screen's vtables, as its constructor and destructor write them.
	fn set_class(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(PREFERENCES_WINDOW_VTABLE);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.buffer_vtable = BufferClass {
			vtable: civ3_base::vtable!(PREFERENCES_WINDOW_SURFACE_VTABLE),
			owner_window: Some(id),
		};
	}

	/// Its constructor: its form's, its vtables, and its members' (its
	/// background, its buttons, its check boxes, its picker and its
	/// sliders).
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		PreferencesWindow::set_class(cx, id);
		let p = cx.ui.windows.part::<PreferencesWindow>(id);
		let (background, ok, cancel, boxes, picker, sliders) = (
			p.background,
			p.ok_button.id,
			p.cancel_button.id,
			p.boxes.map(|b| b.id),
			p.speed_picker.picker,
			[p.effects_slider.id, p.music_slider.id, p.main_slider.id],
		);
		cx.es.sprites[background.0] = Sprite::new();
		FlatButton::construct(cx, ok);
		FlatButton::construct(cx, cancel);
		for b in boxes {
			CheckBox::construct(cx, b);
		}
		PreferencesComboBox::construct(cx, picker);
		for slider in sliders {
			ScrollBar::construct(cx, slider);
		}
	}

	/// Its destructor: its members', the last first, and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		PreferencesWindow::set_class(cx, id);
		let p = cx.ui.windows.part::<PreferencesWindow>(id);
		let (background, ok, cancel, boxes, picker, sliders) = (
			p.background,
			p.ok_button.id,
			p.cancel_button.id,
			p.boxes.map(|b| b.id),
			p.speed_picker.picker,
			[p.effects_slider.id, p.music_slider.id, p.main_slider.id],
		);
		for slider in sliders.into_iter().rev() {
			ScrollBar::destruct(cx, slider);
		}
		PreferencesComboBox::destruct(cx, picker);
		for b in boxes.into_iter().rev() {
			CheckBox::destruct(cx, b);
		}
		FlatButton::destruct(cx, cancel);
		FlatButton::destruct(cx, ok);
		let mut lent = std::mem::take(&mut cx.es.sprites[background.0]);
		lent.destruct(cx.es);
		cx.es.sprites[background.0] = lent;
		GraphicWindow::destruct(cx, id);
	}
}

impl PreferencesComboBox {
	/// Its constructor: its picker's, then its vtable.
	pub fn construct(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
		crate::picker::ComboBox::construct(cx, picker);
		cx.ui.windows.pickers[picker].picker.vtable =
			civ3_base::vtable!(PREFERENCES_COMBO_BOX_VTABLE);
	}

	/// Its destructor: its vtable, then its picker's.
	pub fn destruct(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
		cx.ui.windows.pickers[picker].picker.vtable =
			civ3_base::vtable!(PREFERENCES_COMBO_BOX_VTABLE);
		crate::picker::ComboBox::destruct(cx, picker);
	}
}

impl WindowClass for PreferencesWindow {
	const CLASS: ClassId = ClassId::PreferencesWindow;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let form = GraphicWindow::zeroed(windows, es);
		let background = Held(es.sprites.insert(Sprite::default()));
		let ok_button = windows.make::<FlatButton>(es);
		let cancel_button = windows.make::<FlatButton>(es);
		let boxes = std::array::from_fn(|_| windows.make::<CheckBox>(es));
		let speed_picker = HeldComboBox::new(
			windows.make_picker(es, ComboBoxClass::PreferencesComboBox(Box::default())),
		);
		let effects_slider = windows.make::<ScrollBar>(es);
		let music_slider = windows.make::<ScrollBar>(es);
		let main_slider = windows.make::<ScrollBar>(es);
		Self {
			form,
			background,
			ok_button,
			cancel_button,
			boxes,
			all: 0,
			effects: 0,
			music: 0,
			old_effects: 0,
			old_music: 0,
			accepted: 0,
			pad1: [0; 2],
			speed_picker,
			effects_slider,
			music_slider,
			main_slider,
			saved_effects_volume: 0,
			saved_music_volume: 0,
			saved_main_volume: 0,
			animation_speed: 0,
			pad2: [0; 4],
			main_fraction: F64::new(0.0),
			main_volume: F64::new(0.0),
			sound_volume: F64::new(0.0),
			music_volume: F64::new(0.0),
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.extend([self.ok_button.id, self.cancel_button.id]);
		out.extend(self.boxes.iter().map(|b| b.id));
		out.extend([
			self.effects_slider.id,
			self.music_slider.id,
			self.main_slider.id,
		]);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		es.sprites.remove(self.background.0);
	}
}
