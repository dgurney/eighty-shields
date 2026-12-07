//! The Remaster Settings popup (`crate::remaster_settings`). New code
//! with no original address: it lets the player adjust the remaster
//! settings (a new game's starting science and luxuries, Fullscreen, UI
//! Scale, Skip Intro Movie) from a Civ3-styled popup and saves them to
//! civ3remaster.ini, along with conquests.ini's WindowsFileBox, which the
//! game reads but has no control for. A host that is only ever fullscreen,
//! or has no file dialogs (iOS), leaves out the box it can't honour. The
//! starting rates keep within the whole as the domestic advisor's sliders
//! do: one raised past it lowers the other.

use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::literals::source::{str_mouseoverleft, str_windows_file_box};
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::feedback::{feedback_on, feedback_play};
use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::{Surface, SurfaceOwner};
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;
use civ3_game::audio_policy::play_sound_effect;
use civ3_io::config::RemasterSettings;

use crate::art_loader::draw_sprite;
use crate::controls::Button;
use crate::controls::list_box::list_part_set_fonts;
use crate::controls::picker::picker_field_height;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_open;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::window::WindowFrameMetrics;
use crate::engine::window::window_skin::window_frame_set_defaults;
use crate::list_box::{ListBox, ListBoxBase};
use crate::picker::{Picker, PickerClass, PickerRef};
use crate::popup::popup::{form_height, form_width};
use crate::state::UiCx;
use crate::windows::{ClassId, Embedded, WindowClass, Windows};

const client_w: i32 = 420;
const pad_x: i32 = 24;
const pad_top: i32 = 16;
const pad_bottom: i32 = 12;
const row_gap: i32 = 12;
const note_gap: i32 = 4;
const buttons_gap: i32 = 20;
const label_x: i32 = pad_x + 24;
const picker_x: i32 = 196;
const picker_w: i32 = 200;
const ok_x: i32 = 350;
const cancel_x: i32 = 380;

const cmd_ok: i32 = 0;
const cmd_cancel: i32 = -1;

const color_ink: u32 = 0x8000_0000;
const color_muted: u32 = 0x8000_294a;
const no_shadow: u32 = 0xffff_ffff;

const key_return: u32 = 0x0d;
const key_escape: u32 = 0x1b;

const sound_accept: u32 = 0;
const sound_cancel: u32 = 1;
const sound_checkbox: u32 = 0x0d;
const sound_popup_open: u32 = 0x18;
const sound_pick: u32 = 0x1b;

// The boxes: Fullscreen, Skip Intro Movie and the native load and save
// dialog.
const fullscreen_box: usize = 0;
const skip_intro_box: usize = 1;
const file_dialog_box: usize = 2;
const box_count: usize = 3;

const box_labels: [&[u8]; box_count] = [
	b"Fullscreen (Alt+Enter)",
	b"Skip Intro Movie",
	b"Native Load/Save Dialog",
];

// The starting rates' choices: 0% to 100%, a choice per tenth.
const rate_choices: i32 = 11;
const rates_whole: i32 = rate_choices - 1;

/// What a picker of the popup sets.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum PickerSetting {
	Scale,
	Science,
	Luxury,
}

/// A choice of the UI scale: its value (0 for the desktop's) and its label.
#[derive(Clone, Debug, Default)]
pub struct ScaleOption {
	pub value: f64,
	pub label: Vec<u8>,
}

/// A row of the popup: its top and its height, which every item in it is
/// centred on.
#[derive(Clone, Copy, Debug, Default)]
pub struct Row {
	pub y: i32,
	pub h: i32,
}

impl Row {
	fn centred(self, item_h: i32) -> i32 {
		self.y + (self.h - item_h) / 2
	}

	/// Where text goes to sit centred as Surface::draw_text_in_rect centres
	/// it, which is how the picker's field places its choice, so a label
	/// lines up with the text in the field beside it.
	fn text_y(self, cx: &UiCx<'_>, font: DrawingFontRef) -> i32 {
		self.centred(cx.es.fonts[font].baseline_height)
	}
}

/// `civ3::ui::RemasterSettingsDialog`: the popup's form, its pickers (the
/// starting rates' and the scale's) and its two buttons, the choices and the
/// rows they are laid out in. The rates' choices are in tenths.
#[derive(Clone, Debug)]
pub struct RemasterSettingsDialog {
	pub form: Form,
	pub science_picker: PickerRef,
	pub luxury_picker: PickerRef,
	pub scale_picker: PickerRef,
	pub ok_button: Embedded<Button>,
	pub cancel_button: Embedded<Button>,
	pub scale_options: Vec<ScaleOption>,
	pub checked: [bool; box_count],
	pub shown: [bool; box_count],
	pub file_dialog_was: bool,
	pub scale_fixed: bool,
	pub game_display: bool,
	pub science_choice: i32,
	pub luxury_choice: i32,
	pub scale_choice: i32,
	pub hovered_box: i32,
	pub accepted: bool,
	pub box_rows: [Row; box_count],
	pub science_row: Row,
	pub luxury_row: Row,
	pub rates_note_y: i32,
	pub scale_row: Row,
	pub scale_note_y: i32,
	pub button_y: i32,
	pub client_h: i32,
}

/// `civ3::ui::RemasterPicker`, the remaster's settings dialog's picker
/// (`crate::picker`): the dialog it tells of a choice, and the setting the
/// choice goes to.
#[derive(Clone, Debug, Default)]
pub struct RemasterPicker {
	pub owner: Option<WindowId>,
	pub setting: Option<PickerSetting>,
}

fn dialog<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a RemasterSettingsDialog {
	cx.ui.windows.part::<RemasterSettingsDialog>(id)
}

fn dialog_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut RemasterSettingsDialog {
	cx.ui.windows.part_mut::<RemasterSettingsDialog>(id)
}

fn picker_fields<'a>(cx: &'a mut UiCx<'_>, picker: PickerRef) -> &'a mut RemasterPicker {
	match &mut cx.ui.windows.pickers[picker].class {
		PickerClass::RemasterPicker(own) => own,
		_ => panic!("{picker:?} is no remaster settings picker"),
	}
}

fn font(cx: &UiCx<'_>, size: i32) -> DrawingFontRef {
	font_get(cx, size, 0).expect("the interface's fonts are made")
}

/// A picker's height with its list dropped: its field's, a row of the
/// list's font per choice, and the list's margins.
fn drop_height(cx: &UiCx<'_>, choices: i32) -> i32 {
	26 + cx.es.fonts[font(cx, 14)].line_height * choices
}

fn scale_drop_height(cx: &UiCx<'_>, id: WindowId) -> i32 {
	drop_height(cx, dialog(cx, id).scale_options.len() as i32)
}

fn pickers(cx: &UiCx<'_>, id: WindowId) -> [PickerRef; 3] {
	let d = dialog(cx, id);
	[d.science_picker, d.luxury_picker, d.scale_picker]
}

fn box_at(cx: &UiCx<'_>, id: WindowId, x: i32, y: i32) -> i32 {
	if x < pad_x - 2 || x > client_w - pad_x {
		return -1;
	}
	let d = dialog(cx, id);
	for i in 0..box_count {
		if !d.shown[i] {
			continue;
		}
		let r = d.box_rows[i];
		if y >= r.y - row_gap / 2 && y < r.y + r.h + row_gap / 2 {
			return i as i32;
		}
	}
	-1
}

fn open_picker(cx: &UiCx<'_>, id: WindowId) -> Option<PickerRef> {
	pickers(cx, id)
		.into_iter()
		.find(|&picker| cx.ui.windows.pickers[picker].picker.flags & Picker::open != 0)
}

fn picker_open(cx: &UiCx<'_>, id: WindowId) -> bool {
	open_picker(cx, id).is_some()
}

fn close_picker(cx: &mut UiCx<'_>, id: WindowId) {
	if let Some(picker) = open_picker(cx, id) {
		Picker::close(cx, picker);
	}
}

fn rate_label(tenths: i32) -> Vec<u8> {
	format!("{}%", tenths * 10).into_bytes()
}

impl RemasterSettingsDialog {
	/// The rows top to bottom with the same gap between each, each as tall
	/// as the box or field it shows (their labels' capitals are shorter),
	/// so the gaps look even whatever their heights.
	fn lay_out(cx: &mut UiCx<'_>, id: WindowId) {
		let box_h = cx.es.sprites[cx.ui.check_box_sprites[0]].height;
		let picker_h = picker_field_height(cx);
		let note_line = cx.es.fonts[font(cx, 12)].line_height;
		let ok_h = cx.es.sprites[cx.ui.ok_button_sprites[0]].height;
		let scale_drop_h = scale_drop_height(cx, id);
		let rates_drop_h = drop_height(cx, rate_choices);
		let d = dialog_mut(cx, id);
		let mut y = pad_top;
		let mut next = |h: i32| {
			let row = Row { y, h };
			y += h + row_gap;
			row
		};
		d.science_row = next(picker_h);
		d.luxury_row = next(picker_h);
		d.rates_note_y = d.luxury_row.y + d.luxury_row.h + note_gap;
		y = d.rates_note_y + note_line + row_gap;
		let mut next = |h: i32| {
			let row = Row { y, h };
			y += h + row_gap;
			row
		};
		if d.shown[fullscreen_box] {
			d.box_rows[fullscreen_box] = next(box_h);
		}
		d.scale_row = next(picker_h);
		if d.scale_fixed {
			d.scale_note_y = d.scale_row.y + d.scale_row.h + note_gap;
			y = d.scale_note_y + note_line + row_gap;
		}
		let mut next = |h: i32| {
			let row = Row { y, h };
			y += h + row_gap;
			row
		};
		d.box_rows[skip_intro_box] = next(box_h);
		if d.shown[file_dialog_box] {
			d.box_rows[file_dialog_box] = next(box_h);
		}
		d.button_y = y - row_gap + buttons_gap;
		d.client_h = d.button_y + ok_h + pad_bottom;
		// The pickers' lists drop inside the popup, which clips them: the
		// popup grows to hold the lowest, its buttons kept at the bottom.
		let list_bottom = [
			(d.science_row, rates_drop_h),
			(d.luxury_row, rates_drop_h),
			(d.scale_row, scale_drop_h),
		]
		.into_iter()
		.map(|(row, drop_h)| row.centred(picker_h) + drop_h + pad_bottom)
		.fold(0, i32::max);
		if d.client_h < list_bottom {
			d.button_y += list_bottom - d.client_h;
			d.client_h = list_bottom;
		}
	}

	fn init_options(cx: &mut UiCx<'_>, id: WindowId) {
		let cfg = civ3_io::config::current();
		let file_dialog_was = civ3_game::prefs::peek_int(cx.gs, str_windows_file_box.get(), 0) != 0;
		let d = dialog_mut(cx, id);
		d.shown[fullscreen_box] = !civ3_window::display::fullscreen_only();
		d.shown[skip_intro_box] = true;
		d.shown[file_dialog_box] = civ3_window::dialog::has_file_box();
		d.checked[fullscreen_box] = civ3_window::display::fullscreen();
		d.checked[skip_intro_box] = cfg.skip_intro;
		d.file_dialog_was = file_dialog_was;
		d.checked[file_dialog_box] = d.file_dialog_was;
		d.science_choice = cfg.start_science / 10;
		d.luxury_choice = cfg.start_luxury / 10;
		d.game_display = civ3_io::config::game_chooses_display();
		d.scale_fixed = d.game_display || (cfg.game_width > 0 && cfg.game_height > 0);
		d.scale_options = [
			(0.0, &b"Desktop (auto)"[..]),
			(1.0, b"1x"),
			(1.25, b"1.25x"),
			(1.5, b"1.5x"),
			(2.0, b"2x"),
		]
		.into_iter()
		.map(|(value, label)| ScaleOption {
			value,
			label: label.to_vec(),
		})
		.collect();
		d.scale_choice = -1;
		for (i, option) in d.scale_options.iter().enumerate() {
			if (option.value - cfg.scale).abs() < 1e-4 {
				d.scale_choice = i as i32;
				break;
			}
		}
		if d.scale_choice < 0 {
			let label = sprintf(b"%gx", &[Arg::Double(cfg.scale)]);
			d.scale_choice = d.scale_options.len() as i32;
			d.scale_options.push(ScaleOption {
				value: cfg.scale,
				label,
			});
		}
	}

	/// A picker made at its row, beside its label, with its choices, given
	/// the setting it sets; muted and disabled where `enabled` is not.
	fn setup_picker(
		cx: &mut UiCx<'_>,
		id: WindowId,
		setting: PickerSetting,
		labels: &[Vec<u8>],
		row: Row,
		enabled: bool,
	) {
		let picker = {
			let d = dialog(cx, id);
			match setting {
				PickerSetting::Science => d.science_picker,
				PickerSetting::Luxury => d.luxury_picker,
				PickerSetting::Scale => d.scale_picker,
			}
		};
		let own = picker_fields(cx, picker);
		own.owner = Some(id);
		own.setting = Some(setting);
		let drop = cx.ui.windows.pickers[picker].picker.drop_list.id;
		let base = cx.ui.windows.part_mut::<ListBoxBase>(drop);
		base.rows.clear_names(cx.es);
		base.selected = 0;
		let list = cx.ui.windows.part_mut::<ListBox>(drop);
		list.top = 0;
		list.lines = 0;
		for (i, label) in labels.iter().enumerate() {
			Picker::add(cx, picker, Some(label), i as i32);
		}
		let drop_h = drop_height(cx, labels.len() as i32) as u32;
		let f = font_get(cx, 14, 0);
		cx.ui.windows.pickers[picker].picker.list_font = f;
		let y = row.centred(picker_field_height(cx));
		Picker::create(cx, picker, picker_x, y, picker_w, drop_h, Some(id), 0);
		list_part_set_fonts(cx, drop, f, None, None);
		let field = cx.ui.windows.pickers[picker].picker.field.id;
		let es = &*cx.es;
		let surface = &mut cx.ui.windows.part_mut::<Form>(field).surface;
		surface.set_style0(
			if enabled { color_ink } else { color_muted },
			no_shadow,
			2,
			2,
		);
		surface.set_font(es, f, None, None, None);
		Picker::enable(cx, picker, u8::from(enabled));
		Picker::reset(cx, picker);
	}

	fn setup_pickers(cx: &mut UiCx<'_>, id: WindowId) {
		let rates: Vec<Vec<u8>> = (0..rate_choices).map(rate_label).collect();
		let (science_row, luxury_row, scale_row, fixed) = {
			let d = dialog(cx, id);
			(d.science_row, d.luxury_row, d.scale_row, d.scale_fixed)
		};
		let scales: Vec<Vec<u8>> = dialog(cx, id)
			.scale_options
			.iter()
			.map(|o| o.label.clone())
			.collect();
		let science = PickerSetting::Science;
		RemasterSettingsDialog::setup_picker(cx, id, science, &rates, science_row, true);
		let luxury = PickerSetting::Luxury;
		RemasterSettingsDialog::setup_picker(cx, id, luxury, &rates, luxury_row, true);
		let scale = PickerSetting::Scale;
		RemasterSettingsDialog::setup_picker(cx, id, scale, &scales, scale_row, !fixed);
	}

	/// A starting rate chosen, in tenths: the other lowered where the two
	/// would pass the whole, as the domestic advisor's sliders lower it, its
	/// picker showing it.
	fn choose_rate(cx: &mut UiCx<'_>, id: WindowId, science: bool, tenths: i32) {
		let d = dialog_mut(cx, id);
		let (chosen, other, other_picker) = if science {
			(&mut d.science_choice, &mut d.luxury_choice, d.luxury_picker)
		} else {
			(
				&mut d.luxury_choice,
				&mut d.science_choice,
				d.science_picker,
			)
		};
		*chosen = tenths;
		if *other + tenths > rates_whole {
			*other = rates_whole - tenths;
			let other = *other;
			Picker::select(cx, other_picker, other);
		}
	}

	fn setup_icon_button(
		cx: &mut UiCx<'_>,
		id: WindowId,
		button: WindowId,
		sprites: [SpriteRef; 3],
		button_id: i32,
		x: i32,
		tip: &[u8],
	) {
		let (w, h) = {
			let img = &cx.es.sprites[sprites[0]];
			(img.width, img.height)
		};
		let y = dialog(cx, id).button_y;
		Button::create_button(cx, button, None, button_id, x, y, w, h, Some(id), 0);
		cx.ui.windows.part_mut::<Button>(button).images = sprites.map(Some);
		Button::set_tooltip(cx, button, Some(tip));
		cx.ui.windows.part_mut::<Button>(button).unknown_630 = 0;
		dispatch::close(cx, button);
	}

	fn run_dialog(cx: &mut UiCx<'_>, id: WindowId) {
		RemasterSettingsDialog::init_options(cx, id);
		RemasterSettingsDialog::lay_out(cx, id);
		let initial = cx.ui.window_frame_initial;
		window_frame_set_defaults(cx, Some(&initial));
		// Framed, a popup.
		let mut style = 1u32 | 0x800;
		if cx.ui.window_frame_defaults[0].is_some() {
			style |= 0x1000_0000;
		}
		let w = cx.ui.windows.window(id);
		let metrics = WindowFrameMetrics {
			title_height: w.frame_width,
			border: w.frame_top,
			bottom_border: w.frame_bottom,
		};
		if w.frame_top == 0 {
			style &= !1;
		}
		const title: &[u8] = b"Remaster Settings";
		let client_h = dialog(cx, id).client_h;
		if Form::create(
			cx,
			id,
			0,
			0,
			client_w,
			client_h,
			Some(title),
			style,
			None,
			None,
			Some(&metrics),
		) != 0
		{
			return;
		}
		Window::set_title(cx, id, Some(title));
		let fw = form_width(cx, id);
		let fh = form_height(cx, id);
		let sx = (cx.gs.scenario.screen_width - fw) / 2;
		let sy = (cx.gs.scenario.screen_height - fh) / 2;
		Window::r#move(cx, id, sx as u32, sy as u32);

		RemasterSettingsDialog::setup_pickers(cx, id);
		let (ok, cancel) = (dialog(cx, id).ok_button.id, dialog(cx, id).cancel_button.id);
		let ok_sprites = cx.ui.ok_button_sprites;
		RemasterSettingsDialog::setup_icon_button(cx, id, ok, ok_sprites, cmd_ok, ok_x, b"OK");
		let close_sprites = cx.ui.close_button_sprites;
		RemasterSettingsDialog::setup_icon_button(
			cx,
			id,
			cancel,
			close_sprites,
			cmd_cancel,
			cancel_x,
			b"Cancel",
		);

		play_sound_effect(&mut cx.rules(), sound_popup_open);
		window_open(cx, id, 0);
		let chosen = {
			let d = dialog(cx, id);
			[d.science_choice, d.luxury_choice, d.scale_choice]
		};
		for (picker, choice) in pickers(cx, id).into_iter().zip(chosen) {
			Picker::select(cx, picker, choice);
		}
		dispatch::open(cx, ok, 0);
		dispatch::open(cx, cancel, 0);
		dispatch::run(cx, id, 0, None, None);

		close_picker(cx, id);
		for picker in pickers(cx, id) {
			Picker::close_field(cx, picker);
		}
		dispatch::reset(cx, ok);
		dispatch::reset(cx, cancel);
		Form::reset_form(cx, id);

		let d = dialog(cx, id);
		if !d.accepted {
			return;
		}
		// A hidden Fullscreen keeps what civ3remaster.ini has.
		let next = RemasterSettings {
			fullscreen: if d.shown[fullscreen_box] {
				d.checked[fullscreen_box]
			} else {
				civ3_io::config::current().fullscreen
			},
			scale: d.scale_options[d.scale_choice as usize].value,
			skip_intro: d.checked[skip_intro_box],
			start_science: d.science_choice * 10,
			start_luxury: d.luxury_choice * 10,
		};
		let (shown, checked, was) = (d.shown, d.checked, d.file_dialog_was);
		civ3_io::config::save_remaster(next);
		if shown[file_dialog_box] && checked[file_dialog_box] != was {
			civ3_game::prefs::put_int(
				cx.gs,
				str_windows_file_box.get(),
				i32::from(checked[file_dialog_box]),
			);
		}
		if shown[fullscreen_box] && next.fullscreen != civ3_window::display::fullscreen() {
			civ3_window::display::set_fullscreen(next.fullscreen);
		}
		civ3_window::display::apply_settings();
	}

	/// `uint32_t is_running_modal()`, slot 0x118: the network polled. 1.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::net::poll::poll(cx);
		1
	}

	/// `void paint()`, slot 0x58: the popup's background tiled, the
	/// starting rates' labels and their note, each box shown and its label,
	/// and the scale's label and its note where it is fixed.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		let at = SurfaceAt::Form(id);
		let drawing = cx.ui.windows.part::<Form>(id).surface.jgl_surface;
		let (w, h) = match drawing {
			Some(jgl) => {
				let s = &cx.es.jgl_state.surfaces[jgl];
				(s.get_width(), s.get_height())
			}
			None => (client_w as u32, dialog(cx, id).client_h as u32),
		};
		let background = cx.ui.popup_background_surface;
		cx.with_surfaces(at, SurfaceAt::Engine(background), |calls, to, from| {
			to.tile(calls.es(), Some(from), 0, 0, 0, 0, w, h);
		});
		let body = font(cx, 14);
		let note = font(cx, 12);
		let draw_text =
			|cx: &mut UiCx<'_>, f: DrawingFontRef, col: u32, text: &[u8], x: i32, y: i32| {
				let es: &EngineState = cx.es;
				let surface = &mut cx.ui.windows.part_mut::<Form>(id).surface;
				surface.set_style0(col, no_shadow, 2, 2);
				surface.set_font(es, Some(f), None, None, None);
				Surface::draw_text(cx, at, text, x as u32, y as u32, text.len() as i32);
			};
		for i in 0..box_count {
			let d = dialog(cx, id);
			if !d.shown[i] {
				continue;
			}
			let state = if d.checked[i] {
				2
			} else if d.hovered_box == i as i32 {
				1
			} else {
				0
			};
			let row = d.box_rows[i];
			let sprite = cx.ui.check_box_sprites[state];
			let box_h = cx.es.sprites[sprite].height;
			draw_sprite(
				cx,
				sprite,
				at,
				pad_x as u32,
				row.centred(box_h) as u32,
				None,
			);
			let y = row.text_y(cx, body);
			draw_text(cx, body, color_ink, box_labels[i], label_x, y);
		}
		let d = dialog(cx, id);
		let (science_row, luxury_row, rates_note_y) = (d.science_row, d.luxury_row, d.rates_note_y);
		for (row, label) in [
			(science_row, &b"Starting Science"[..]),
			(luxury_row, b"Starting Luxuries"),
		] {
			let y = row.text_y(cx, body);
			draw_text(cx, body, color_ink, label, pad_x, y);
		}
		draw_text(
			cx,
			note,
			color_muted,
			b"Taxes take the rest; the starting government's limit applies.",
			pad_x,
			rates_note_y,
		);
		let d = dialog(cx, id);
		let (fixed, game_display, scale_row, note_y) =
			(d.scale_fixed, d.game_display, d.scale_row, d.scale_note_y);
		let y = scale_row.text_y(cx, body);
		draw_text(
			cx,
			body,
			if fixed { color_muted } else { color_ink },
			b"UI Scale",
			pad_x,
			y,
		);
		if fixed {
			let reason: &[u8] = if game_display {
				b"Fixed by conquests.ini display mode."
			} else {
				b"Fixed by GameWidth / GameHeight."
			};
			draw_text(cx, note, color_muted, reason, pad_x, note_y);
		}
	}

	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c: the box under the
	/// mouse lit, its sound as it comes onto one, while no picker's list is
	/// open.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		if picker_open(cx, id) {
			return;
		}
		let b = box_at(cx, id, x as i32, y as i32);
		if b == dialog(cx, id).hovered_box {
			return;
		}
		dialog_mut(cx, id).hovered_box = b;
		if b != -1 && feedback_on(cx.es) != 0 {
			feedback_play(str_mouseoverleft.get());
		}
		dispatch::refresh(cx, id);
	}

	/// `void input_leave(int32_t, int32_t)`, slot 0x70: no box lit.
	pub fn input_leave(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) {
		if dialog(cx, id).hovered_box != -1 {
			dialog_mut(cx, id).hovered_box = -1;
			dispatch::refresh(cx, id);
		}
	}

	/// `uint32_t left_button_down(int32_t, int32_t)`, slot 0x78: a
	/// picker's open list closed, or the box under the mouse checked or not.
	/// 0.
	pub fn left_button_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		if picker_open(cx, id) {
			close_picker(cx, id);
			dispatch::refresh(cx, id);
			return 0;
		}
		let b = box_at(cx, id, x, y);
		if b != -1 {
			let d = dialog_mut(cx, id);
			d.checked[b as usize] = !d.checked[b as usize];
			play_sound_effect(&mut cx.rules(), sound_checkbox);
			dispatch::refresh(cx, id);
		}
		0
	}

	/// `uint32_t invoke_button(int32_t)`, slot 0xd4: OK or Cancel, the
	/// choices accepted or not, its sound, and the popup closed. 0.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		if button != cmd_ok && button != cmd_cancel {
			return 0;
		}
		let accepted = button == cmd_ok;
		dialog_mut(cx, id).accepted = accepted;
		play_sound_effect(
			&mut cx.rules(),
			if accepted { sound_accept } else { sound_cancel },
		);
		close_picker(cx, id);
		dispatch::close(cx, id);
		0
	}

	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c: Escape closes
	/// a picker's open list, else cancels; Return accepts. 1.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, character: u32, key: i32) -> u32 {
		if key as u32 == key_escape {
			if picker_open(cx, id) {
				close_picker(cx, id);
				dispatch::refresh(cx, id);
				return 1;
			}
			RemasterSettingsDialog::invoke_button(cx, id, cmd_cancel);
			return 1;
		}
		if key as u32 == key_return {
			RemasterSettingsDialog::invoke_button(cx, id, cmd_ok);
			return 1;
		}
		1
	}

	/// Its constructor: its form's, then its members' (its pickers and its
	/// buttons) and their initial values.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		let (ok, cancel) = {
			let d = dialog(cx, id);
			(d.ok_button.id, d.cancel_button.id)
		};
		for picker in pickers(cx, id) {
			Picker::construct(cx, picker);
			*picker_fields(cx, picker) = RemasterPicker::default();
		}
		Button::construct(cx, ok);
		Button::construct(cx, cancel);
		let d = dialog_mut(cx, id);
		d.scale_options = Vec::new();
		d.checked = [false; box_count];
		d.shown = [false; box_count];
		d.file_dialog_was = false;
		d.scale_fixed = false;
		d.game_display = false;
		d.science_choice = 0;
		d.luxury_choice = 0;
		d.scale_choice = 0;
		d.hovered_box = -1;
		d.accepted = false;
		d.box_rows = [Row::default(); box_count];
		d.science_row = Row::default();
		d.luxury_row = Row::default();
		d.rates_note_y = 0;
		d.scale_row = Row::default();
		d.scale_note_y = 0;
		d.button_y = 0;
		d.client_h = 0;
	}

	/// Its destructor: its members', the last first, then its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		let (ok, cancel) = {
			let d = dialog(cx, id);
			(d.ok_button.id, d.cancel_button.id)
		};
		Button::destruct(cx, cancel);
		Button::destruct(cx, ok);
		for picker in pickers(cx, id).into_iter().rev() {
			Picker::destruct(cx, picker);
		}
		dialog_mut(cx, id).scale_options = Vec::new();
		Form::destruct(cx, id);
	}
}

impl WindowClass for RemasterSettingsDialog {
	const CLASS: ClassId = ClassId::RemasterSettingsDialog;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let form = Form::zeroed(windows, es);
		let mut picker = || windows.make_picker(es, PickerClass::RemasterPicker(Box::default()));
		let science_picker = picker();
		let luxury_picker = picker();
		let scale_picker = picker();
		let ok_button = windows.make::<Button>(es);
		let cancel_button = windows.make::<Button>(es);
		Self {
			form,
			science_picker,
			luxury_picker,
			scale_picker,
			ok_button,
			cancel_button,
			scale_options: Vec::new(),
			checked: [false; box_count],
			shown: [false; box_count],
			file_dialog_was: false,
			scale_fixed: false,
			game_display: false,
			science_choice: 0,
			luxury_choice: 0,
			scale_choice: 0,
			hovered_box: 0,
			accepted: false,
			box_rows: [Row::default(); box_count],
			science_row: Row::default(),
			luxury_row: Row::default(),
			rates_note_y: 0,
			scale_row: Row::default(),
			scale_note_y: 0,
			button_y: 0,
			client_h: 0,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.extend([self.ok_button.id, self.cancel_button.id]);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
	}
}

impl RemasterPicker {
	/// Its open (slot 0): where it is enabled, the click's sound and its
	/// choices opened.
	pub fn open_choices(cx: &mut UiCx<'_>, picker: PickerRef) -> u32 {
		if cx.ui.windows.pickers[picker].picker.enabled == 0 {
			return 0;
		}
		Picker::open_with_sound(cx, picker)
	}

	/// Its choice (slot 8): its setting's choice kept where one is chosen,
	/// the choice's sound, and the popup redrawn.
	pub fn choice_changed(cx: &mut UiCx<'_>, picker: PickerRef) {
		let chosen = cx.ui.windows.pickers[picker].picker.chosen;
		let own = picker_fields(cx, picker).clone();
		if chosen >= 0
			&& let Some(setting) = own.setting
			&& let Some(owner) = own.owner
		{
			match setting {
				PickerSetting::Scale => dialog_mut(cx, owner).scale_choice = chosen,
				PickerSetting::Science => {
					RemasterSettingsDialog::choose_rate(cx, owner, true, chosen)
				}
				PickerSetting::Luxury => {
					RemasterSettingsDialog::choose_rate(cx, owner, false, chosen)
				}
			}
		}
		play_sound_effect(&mut cx.rules(), sound_pick);
		let owner = own
			.owner
			.expect("a remaster settings picker knows its dialog");
		dispatch::refresh(cx, owner);
	}
}

/// The Remaster Settings popup shown and run, in a window of its own made
/// for it and ended after it.
pub fn remaster_settings_show(cx: &mut UiCx<'_>) {
	let id = cx.ui.windows.make::<RemasterSettingsDialog>(cx.es).id;
	RemasterSettingsDialog::construct(cx, id);
	RemasterSettingsDialog::run_dialog(cx, id);
	RemasterSettingsDialog::destruct(cx, id);
	cx.ui.windows.free(cx.es, id);
}
