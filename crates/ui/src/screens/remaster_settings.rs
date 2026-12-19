//! The Remaster Settings popup saves the player's choices to
//! eightyshields.ini, along with conquests.ini's WindowsFileBox, which
//! the game reads but has no control for. On iOS the popup omits window
//! controls and offers edge scrolling only with a mouse or trackpad.
//! Menu Music requires at least two installed tracks. Raising a starting
//! rate past the combined limit lowers the other, as on the domestic
//! advisor screen.

use civ3_base::literals::source::STR_WINDOWS_FILE_BOX;
use civ3_engine::drawing::FontRef;
use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::{Buffer, BufferOwner};
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;
use civ3_game::audio_policy::play_civ_sound;
use civ3_io::config::{EdgeScroll, MenuMusic, RemasterSettings};

use crate::art_loader::draw_sprite;
use crate::controls::FlatButton;
use crate::controls::list_box::list_part_set_fonts;
use crate::controls::picker::combo_top_bar_height;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_show;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::window::WindowFrameMetrics;
use crate::engine::window::window_skin::window_frame_set_defaults;
use crate::game::audio_policy::{available_menu_music, reload_menu_music};
use crate::list_box::{ListBox, ListBoxBase};
use crate::picker::{ComboBox, ComboBoxClass, ComboBoxRef};
use crate::popup::popup::{form_height, form_width};
use crate::state::UiCx;
use crate::windows::{ClassId, Embedded, WindowClass, Windows};

const CLIENT_W: i32 = 420;
const PAD_X: i32 = 24;
const PAD_TOP: i32 = 16;
const PAD_BOTTOM: i32 = 12;
const ROW_GAP: i32 = 12;
const NOTE_GAP: i32 = 4;
const BUTTONS_GAP: i32 = 20;
const LABEL_X: i32 = PAD_X + 24;
const PICKER_X: i32 = 196;
const PICKER_W: i32 = 200;
const OK_X: i32 = 350;
const CANCEL_X: i32 = 380;

const CMD_OK: i32 = 0;
const CMD_CANCEL: i32 = -1;

const COLOR_INK: u32 = 0x8000_0000;
const COLOR_MUTED: u32 = 0x8000_294a;
const NO_SHADOW: u32 = 0xffff_ffff;

const KEY_RETURN: u32 = 0x0d;
const KEY_ESCAPE: u32 = 0x1b;

const SOUND_ACCEPT: u32 = 0;
const SOUND_CANCEL: u32 = 1;
const SOUND_CHECKBOX: u32 = 0x0d;
const SOUND_POPUP_OPEN: u32 = 0x18;
const SOUND_PICK: u32 = 0x1b;

const FULLSCREEN_BOX: usize = 0;
const SKIP_INTRO_BOX: usize = 1;
const FILE_DIALOG_BOX: usize = 2;
const MUTE_ON_FOCUS_LOSS_BOX: usize = 3;
const SAVE_MESSAGES_BOX: usize = 4;
const BOX_COUNT: usize = 5;

pub(crate) const BOX_LABELS: [&[u8]; BOX_COUNT] = [
	b"Fullscreen (Alt+Enter)",
	b"Skip Intro Movie",
	b"Native Load/Save Dialog",
	b"Mute on focus loss",
	b"Show save messages",
];

// The starting rates' choices: 0% to 100%, a choice per tenth.
const RATE_CHOICES: i32 = 11;
const RATES_WHOLE: i32 = RATE_CHOICES - 1;

/// What a picker of the popup sets.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum PickerSetting {
	Scale,
	Science,
	Luxury,
	MenuMusic,
	EdgeScroll,
}

/// A choice of menu music: its setting value and its label.
#[derive(Clone, Copy, Debug)]
pub struct MenuMusicOption {
	pub value: MenuMusic,
	pub label: &'static [u8],
}

/// A choice of map edge scrolling: its setting value and its label.
#[derive(Clone, Copy, Debug)]
pub struct EdgeScrollOption {
	pub value: EdgeScroll,
	pub label: &'static [u8],
}

fn edge_scroll_options(
	fullscreen_only: bool,
	has_mouse: bool,
	current: EdgeScroll,
) -> Vec<EdgeScrollOption> {
	if fullscreen_only && !has_mouse {
		return Vec::new();
	}
	// In fullscreen, both enabled modes look the same. Keep the saved
	// one when the player just accepts the dialog.
	let always = EdgeScrollOption {
		value: if fullscreen_only && current == EdgeScroll::Fullscreen {
			current
		} else {
			EdgeScroll::Always
		},
		label: b"Always",
	};
	let off = EdgeScrollOption {
		value: EdgeScroll::Off,
		label: b"Off",
	};
	if fullscreen_only {
		vec![always, off]
	} else {
		vec![
			always,
			EdgeScrollOption {
				value: EdgeScroll::Fullscreen,
				label: b"Fullscreen only",
			},
			off,
		]
	}
}

/// A choice of the UI scale: its value (0 for automatic) and its label.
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

	/// Where text goes to sit centred as Buffer::draw_text_in_rect centres
	/// it, which is how the picker's field places its choice, so a label
	/// lines up with the text in the field beside it.
	fn text_y(self, cx: &UiCx<'_>, font: FontRef) -> i32 {
		self.centred(cx.es.fonts[font].baseline_height)
	}
}

/// `civ3::ui::RemasterSettingsDialog`: the popup's form, its pickers (the
/// starting rates' and the scale's) and its two buttons, the choices and the
/// rows they are laid out in. The rates' choices are in tenths.
#[derive(Clone, Debug)]
pub struct RemasterSettingsDialog {
	pub form: GraphicWindow,
	pub science_picker: ComboBoxRef,
	pub luxury_picker: ComboBoxRef,
	pub scale_picker: ComboBoxRef,
	pub menu_music_picker: ComboBoxRef,
	pub edge_scroll_picker: ComboBoxRef,
	pub ok_button: Embedded<FlatButton>,
	pub cancel_button: Embedded<FlatButton>,
	pub scale_options: Vec<ScaleOption>,
	pub menu_music_options: Vec<MenuMusicOption>,
	pub edge_scroll_options: Vec<EdgeScrollOption>,
	pub checked: [bool; BOX_COUNT],
	pub shown: [bool; BOX_COUNT],
	pub file_dialog_was: bool,
	pub scale_fixed: bool,
	pub game_display: bool,
	pub menu_music_shown: bool,
	pub science_choice: i32,
	pub luxury_choice: i32,
	pub scale_choice: i32,
	pub menu_music_choice: i32,
	pub edge_scroll_choice: i32,
	pub hovered_box: i32,
	pub accepted: bool,
	pub box_rows: [Row; BOX_COUNT],
	pub science_row: Row,
	pub luxury_row: Row,
	pub rates_note_y: i32,
	pub scale_row: Row,
	pub scale_note_y: i32,
	pub menu_music_row: Row,
	pub edge_scroll_row: Row,
	pub button_y: i32,
	pub client_h: i32,
}

/// `civ3::ui::RemasterComboBox`, the remaster's settings dialog's picker
/// (`crate::picker`): the dialog it tells of a choice, and the setting the
/// choice goes to.
#[derive(Clone, Debug, Default)]
pub struct RemasterComboBox {
	pub owner: Option<WindowId>,
	pub setting: Option<PickerSetting>,
}

fn dialog<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a RemasterSettingsDialog {
	cx.ui.windows.part::<RemasterSettingsDialog>(id)
}

fn dialog_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut RemasterSettingsDialog {
	cx.ui.windows.part_mut::<RemasterSettingsDialog>(id)
}

fn picker_fields<'a>(cx: &'a mut UiCx<'_>, picker: ComboBoxRef) -> &'a mut RemasterComboBox {
	match &mut cx.ui.windows.pickers[picker].class {
		ComboBoxClass::RemasterComboBox(own) => own,
		_ => panic!("{picker:?} is no remaster settings picker"),
	}
}

fn font(cx: &UiCx<'_>, size: i32) -> FontRef {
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

fn menu_music_drop_height(cx: &UiCx<'_>, id: WindowId) -> i32 {
	drop_height(cx, dialog(cx, id).menu_music_options.len() as i32)
}

fn edge_scroll_drop_height(cx: &UiCx<'_>, id: WindowId) -> i32 {
	drop_height(cx, dialog(cx, id).edge_scroll_options.len() as i32)
}

fn pickers(cx: &UiCx<'_>, id: WindowId) -> [ComboBoxRef; 5] {
	let dialog_data = dialog(cx, id);
	[
		dialog_data.science_picker,
		dialog_data.luxury_picker,
		dialog_data.scale_picker,
		dialog_data.menu_music_picker,
		dialog_data.edge_scroll_picker,
	]
}

fn box_at(cx: &UiCx<'_>, id: WindowId, x: i32, y: i32) -> i32 {
	if !(PAD_X - 2..=CLIENT_W - PAD_X).contains(&x) {
		return -1;
	}
	let dialog_data = dialog(cx, id);
	for i in 0..BOX_COUNT {
		if !dialog_data.shown[i] {
			continue;
		}
		let r = dialog_data.box_rows[i];
		if y >= r.y - ROW_GAP / 2 && y < r.y + r.h + ROW_GAP / 2 {
			return i as i32;
		}
	}
	-1
}

fn open_picker(cx: &UiCx<'_>, id: WindowId) -> Option<ComboBoxRef> {
	pickers(cx, id)
		.into_iter()
		.find(|&picker| cx.ui.windows.pickers[picker].picker.flags & ComboBox::OPEN != 0)
}

fn picker_open(cx: &UiCx<'_>, id: WindowId) -> bool {
	open_picker(cx, id).is_some()
}

fn close_picker(cx: &mut UiCx<'_>, id: WindowId) {
	if let Some(picker) = open_picker(cx, id) {
		ComboBox::hide_list_box(cx, picker);
	}
}

fn rate_label(tenths: i32) -> Vec<u8> {
	format!("{}%", tenths * 10).into_bytes()
}

impl RemasterSettingsDialog {
	fn edge_scroll_shown(&self) -> bool {
		!self.edge_scroll_options.is_empty()
	}

	/// The rows top to bottom with the same gap between each, each as tall
	/// as the box or field it shows (their labels' capitals are shorter),
	/// so the gaps look even whatever their heights.
	fn lay_out(cx: &mut UiCx<'_>, id: WindowId) {
		let box_h = cx.es.sprites[cx.ui.check_box_sprites[0]].height;
		let picker_h = combo_top_bar_height(cx);
		let note_line = cx.es.fonts[font(cx, 12)].line_height;
		let ok_h = cx.es.sprites[cx.ui.ok_button_sprites[0]].height;
		let scale_drop_h = scale_drop_height(cx, id);
		let menu_music_drop_h = menu_music_drop_height(cx, id);
		let edge_scroll_drop_h = edge_scroll_drop_height(cx, id);
		let rates_drop_h = drop_height(cx, RATE_CHOICES);
		let dialog = dialog_mut(cx, id);
		let mut y = PAD_TOP;
		let mut next = |h: i32| {
			let row = Row { y, h };
			y += h + ROW_GAP;
			row
		};
		dialog.science_row = next(picker_h);
		dialog.luxury_row = next(picker_h);
		dialog.rates_note_y = dialog.luxury_row.y + dialog.luxury_row.h + NOTE_GAP;
		y = dialog.rates_note_y + note_line + ROW_GAP;
		let mut next = |h: i32| {
			let row = Row { y, h };
			y += h + ROW_GAP;
			row
		};
		if dialog.shown[FULLSCREEN_BOX] {
			dialog.box_rows[FULLSCREEN_BOX] = next(box_h);
		}
		dialog.scale_row = next(picker_h);
		if dialog.scale_fixed {
			dialog.scale_note_y = dialog.scale_row.y + dialog.scale_row.h + NOTE_GAP;
			y = dialog.scale_note_y + note_line + ROW_GAP;
		}
		let mut next = |h: i32| {
			let row = Row { y, h };
			y += h + ROW_GAP;
			row
		};
		for i in [
			SKIP_INTRO_BOX,
			FILE_DIALOG_BOX,
			MUTE_ON_FOCUS_LOSS_BOX,
			SAVE_MESSAGES_BOX,
		] {
			if dialog.shown[i] {
				dialog.box_rows[i] = next(box_h);
			}
		}
		if dialog.menu_music_shown {
			dialog.menu_music_row = next(picker_h);
		}
		if dialog.edge_scroll_shown() {
			dialog.edge_scroll_row = next(picker_h);
		}
		dialog.button_y = y - ROW_GAP + BUTTONS_GAP;
		dialog.client_h = dialog.button_y + ok_h + PAD_BOTTOM;
		// The pickers' lists drop inside the popup, which clips them: the
		// popup grows to hold the lowest, its buttons kept at the bottom.
		let list_bottom = [
			(dialog.science_row, rates_drop_h),
			(dialog.luxury_row, rates_drop_h),
			(dialog.scale_row, scale_drop_h),
			(dialog.menu_music_row, menu_music_drop_h),
			(dialog.edge_scroll_row, edge_scroll_drop_h),
		]
		.into_iter()
		.filter(|(row, _)| row.h > 0)
		.map(|(row, drop_h)| row.centred(picker_h) + drop_h + PAD_BOTTOM)
		.fold(0, i32::max);
		if dialog.client_h < list_bottom {
			dialog.button_y += list_bottom - dialog.client_h;
			dialog.client_h = list_bottom;
		}
	}

	fn init_options(cx: &mut UiCx<'_>, id: WindowId) {
		let cfg = civ3_io::config::current();
		let file_dialog_was = civ3_game::prefs::peek_int(cx.gs, STR_WINDOWS_FILE_BOX, 0) != 0;
		let dialog = dialog_mut(cx, id);
		let fullscreen_only = civ3_window::display::fullscreen_only();
		dialog.shown[FULLSCREEN_BOX] = !fullscreen_only;
		dialog.shown[SKIP_INTRO_BOX] = true;
		dialog.shown[MUTE_ON_FOCUS_LOSS_BOX] = !fullscreen_only;
		dialog.shown[SAVE_MESSAGES_BOX] = true;
		dialog.shown[FILE_DIALOG_BOX] = civ3_window::dialog::has_file_box();
		dialog.checked[FULLSCREEN_BOX] = civ3_window::display::fullscreen();
		dialog.checked[SKIP_INTRO_BOX] = cfg.skip_intro;
		dialog.checked[MUTE_ON_FOCUS_LOSS_BOX] = cfg.mute_on_focus_loss;
		dialog.checked[SAVE_MESSAGES_BOX] = cfg.save_messages;
		dialog.file_dialog_was = file_dialog_was;
		dialog.checked[FILE_DIALOG_BOX] = dialog.file_dialog_was;
		dialog.science_choice = cfg.start_science / 10;
		dialog.luxury_choice = cfg.start_luxury / 10;
		dialog.game_display = civ3_io::config::game_chooses_display();
		dialog.scale_fixed = dialog.game_display || (cfg.game_width > 0 && cfg.game_height > 0);
		let auto_scale: &[u8] = if fullscreen_only {
			b"Auto"
		} else {
			b"Desktop (auto)"
		};
		dialog.scale_options = [
			(0.0, auto_scale),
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
		dialog.scale_choice = -1;
		for (i, option) in dialog.scale_options.iter().enumerate() {
			if (option.value - cfg.scale).abs() < 1e-4 {
				dialog.scale_choice = i as i32;
				break;
			}
		}
		if dialog.scale_choice < 0 {
			let label = format!("{}x", cfg.scale).into_bytes();
			dialog.scale_choice = dialog.scale_options.len() as i32;
			dialog.scale_options.push(ScaleOption {
				value: cfg.scale,
				label,
			});
		}
		dialog.menu_music_options = available_menu_music()
			.into_iter()
			.map(|(value, label)| MenuMusicOption { value, label })
			.collect();
		dialog.menu_music_shown = dialog.menu_music_options.len() > 1;
		dialog.menu_music_choice = dialog
			.menu_music_options
			.iter()
			.position(|option| option.value == cfg.menu_music)
			.unwrap_or(0) as i32;
		dialog.edge_scroll_options = edge_scroll_options(
			fullscreen_only,
			civ3_window::input::has_mouse(),
			cfg.edge_scroll,
		);
		dialog.edge_scroll_choice = dialog
			.edge_scroll_options
			.iter()
			.position(|option| option.value == cfg.edge_scroll)
			.unwrap_or(0) as i32;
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
			let dialog_data = dialog(cx, id);
			match setting {
				PickerSetting::Science => dialog_data.science_picker,
				PickerSetting::Luxury => dialog_data.luxury_picker,
				PickerSetting::Scale => dialog_data.scale_picker,
				PickerSetting::MenuMusic => dialog_data.menu_music_picker,
				PickerSetting::EdgeScroll => dialog_data.edge_scroll_picker,
			}
		};
		let own = picker_fields(cx, picker);
		own.owner = Some(id);
		own.setting = Some(setting);
		let drop = cx.ui.windows.pickers[picker].picker.list_box.id;
		let base = cx.ui.windows.part_mut::<ListBoxBase>(drop);
		base.rows.clear_names(cx.es);
		base.selected = 0;
		let list = cx.ui.windows.part_mut::<ListBox>(drop);
		list.top = 0;
		list.lines = 0;
		for (i, label) in labels.iter().enumerate() {
			ComboBox::add_item(cx, picker, Some(label), i as i32);
		}
		let drop_h = drop_height(cx, labels.len() as i32) as u32;
		let f = font_get(cx, 14, 0);
		cx.ui.windows.pickers[picker].picker.list_font = f;
		let y = row.centred(combo_top_bar_height(cx));
		ComboBox::init(cx, picker, PICKER_X, y, PICKER_W, drop_h, Some(id), 0);
		list_part_set_fonts(cx, drop, f, None, None);
		let field = cx.ui.windows.pickers[picker].picker.top_bar.id;
		let es = &*cx.es;
		let surface = &mut cx.ui.windows.part_mut::<GraphicWindow>(field).surface;
		surface.set_text_color(
			if enabled { COLOR_INK } else { COLOR_MUTED },
			NO_SHADOW,
			2,
			2,
		);
		surface.set_font(es, f, None, None, None);
		ComboBox::enable(cx, picker, u8::from(enabled));
		ComboBox::show(cx, picker);
	}

	fn setup_pickers(cx: &mut UiCx<'_>, id: WindowId) {
		let rates: Vec<Vec<u8>> = (0..RATE_CHOICES).map(rate_label).collect();
		let (science_row, luxury_row, scale_row, fixed) = {
			let dialog_data = dialog(cx, id);
			(
				dialog_data.science_row,
				dialog_data.luxury_row,
				dialog_data.scale_row,
				dialog_data.scale_fixed,
			)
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
		if dialog(cx, id).menu_music_shown {
			let menu_music_row = dialog(cx, id).menu_music_row;
			let tracks: Vec<Vec<u8>> = dialog(cx, id)
				.menu_music_options
				.iter()
				.map(|o| o.label.to_vec())
				.collect();
			let menu_music = PickerSetting::MenuMusic;
			RemasterSettingsDialog::setup_picker(cx, id, menu_music, &tracks, menu_music_row, true);
		}
		if dialog(cx, id).edge_scroll_shown() {
			let edge_scroll_row = dialog(cx, id).edge_scroll_row;
			let modes: Vec<Vec<u8>> = dialog(cx, id)
				.edge_scroll_options
				.iter()
				.map(|o| o.label.to_vec())
				.collect();
			RemasterSettingsDialog::setup_picker(
				cx,
				id,
				PickerSetting::EdgeScroll,
				&modes,
				edge_scroll_row,
				true,
			);
		}
	}

	/// A starting rate chosen, in tenths: the other lowered where the two
	/// would pass the whole, as the domestic advisor's sliders lower it, its
	/// picker showing it.
	fn choose_rate(cx: &mut UiCx<'_>, id: WindowId, science: bool, tenths: i32) {
		let dialog = dialog_mut(cx, id);
		let (chosen, other, other_picker) = if science {
			(
				&mut dialog.science_choice,
				&mut dialog.luxury_choice,
				dialog.luxury_picker,
			)
		} else {
			(
				&mut dialog.luxury_choice,
				&mut dialog.science_choice,
				dialog.science_picker,
			)
		};
		*chosen = tenths;
		if *other + tenths > RATES_WHOLE {
			*other = RATES_WHOLE - tenths;
			let other = *other;
			ComboBox::set_selected_id(cx, other_picker, other);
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
		FlatButton::create_button(cx, button, None, button_id, x, y, w, h, Some(id), 0);
		cx.ui.windows.part_mut::<FlatButton>(button).images = sprites.map(Some);
		FlatButton::set_bubble_text(cx, button, Some(tip));
		cx.ui
			.windows
			.part_mut::<FlatButton>(button)
			.tooltip_delay_ms = 0;
		dispatch::hide(cx, button);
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
		let window = cx.ui.windows.window(id);
		let metrics = WindowFrameMetrics {
			title_height: window.frame_width,
			border: window.frame_top,
			bottom_border: window.frame_bottom,
		};
		if window.frame_top == 0 {
			style &= !1;
		}
		const TITLE: &[u8] = b"Remaster Settings";
		let client_h = dialog(cx, id).client_h;
		if GraphicWindow::init(
			cx,
			id,
			0,
			0,
			CLIENT_W,
			client_h,
			Some(TITLE),
			style,
			None,
			None,
			Some(&metrics),
		) != 0
		{
			return;
		}
		Window::set_title(cx, id, Some(TITLE));
		let fw = form_width(cx, id);
		let fh = form_height(cx, id);
		let sx = (cx.gs.scenario.screen_width - fw) / 2;
		let sy = (cx.gs.scenario.screen_height - fh) / 2;
		Window::r#move(cx, id, sx as u32, sy as u32);

		RemasterSettingsDialog::setup_pickers(cx, id);
		let (ok, cancel) = (dialog(cx, id).ok_button.id, dialog(cx, id).cancel_button.id);
		let ok_sprites = cx.ui.ok_button_sprites;
		RemasterSettingsDialog::setup_icon_button(cx, id, ok, ok_sprites, CMD_OK, OK_X, b"OK");
		let close_sprites = cx.ui.close_button_sprites;
		RemasterSettingsDialog::setup_icon_button(
			cx,
			id,
			cancel,
			close_sprites,
			CMD_CANCEL,
			CANCEL_X,
			b"Cancel",
		);

		play_civ_sound(&mut cx.rules(), SOUND_POPUP_OPEN);
		window_show(cx, id, 0);
		let dialog_data = dialog(cx, id);
		let visible_pickers = [
			Some((dialog_data.science_picker, dialog_data.science_choice)),
			Some((dialog_data.luxury_picker, dialog_data.luxury_choice)),
			Some((dialog_data.scale_picker, dialog_data.scale_choice)),
			dialog_data
				.menu_music_shown
				.then_some((dialog_data.menu_music_picker, dialog_data.menu_music_choice)),
			dialog_data.edge_scroll_shown().then_some((
				dialog_data.edge_scroll_picker,
				dialog_data.edge_scroll_choice,
			)),
		];
		for (picker, choice) in visible_pickers.into_iter().flatten() {
			ComboBox::set_selected_id(cx, picker, choice);
		}
		dispatch::show(cx, ok, 0);
		dispatch::show(cx, cancel, 0);
		dispatch::set_modal(cx, id, 0, None, None);

		close_picker(cx, id);
		for (picker, _) in visible_pickers.into_iter().flatten() {
			ComboBox::hide(cx, picker);
		}
		dispatch::reset(cx, ok);
		dispatch::reset(cx, cancel);
		GraphicWindow::close(cx, id);

		let dialog_data = dialog(cx, id);
		if !dialog_data.accepted {
			return;
		}
		// Hidden controls keep what eightyshields.ini has.
		let current = civ3_io::config::current();
		let next = RemasterSettings {
			fullscreen: if dialog_data.shown[FULLSCREEN_BOX] {
				dialog_data.checked[FULLSCREEN_BOX]
			} else {
				current.fullscreen
			},
			scale: dialog_data.scale_options[dialog_data.scale_choice as usize].value,
			skip_intro: dialog_data.checked[SKIP_INTRO_BOX],
			mute_on_focus_loss: if dialog_data.shown[MUTE_ON_FOCUS_LOSS_BOX] {
				dialog_data.checked[MUTE_ON_FOCUS_LOSS_BOX]
			} else {
				current.mute_on_focus_loss
			},
			save_messages: dialog_data.checked[SAVE_MESSAGES_BOX],
			menu_music: if dialog_data.menu_music_shown {
				dialog_data.menu_music_options[dialog_data.menu_music_choice as usize].value
			} else {
				current.menu_music
			},
			edge_scroll: if dialog_data.edge_scroll_shown() {
				dialog_data.edge_scroll_options[dialog_data.edge_scroll_choice as usize].value
			} else {
				current.edge_scroll
			},
			start_science: dialog_data.science_choice * 10,
			start_luxury: dialog_data.luxury_choice * 10,
		};
		let (shown, checked, was) = (
			dialog_data.shown,
			dialog_data.checked,
			dialog_data.file_dialog_was,
		);
		civ3_io::config::save_remaster(next);
		civ3_window::apply_focus_mute();
		if next.menu_music != current.menu_music {
			reload_menu_music(cx);
		}
		if shown[FILE_DIALOG_BOX] && checked[FILE_DIALOG_BOX] != was {
			civ3_game::prefs::put_int(
				cx.gs,
				STR_WINDOWS_FILE_BOX,
				i32::from(checked[FILE_DIALOG_BOX]),
			);
		}
		if shown[FULLSCREEN_BOX] && next.fullscreen != civ3_window::display::fullscreen() {
			civ3_window::display::set_fullscreen(next.fullscreen);
		}
		civ3_window::display::apply_settings();
	}

	/// `uint32_t on_modal()`, slot 0x118: the network polled. 1.
	pub fn on_modal(cx: &mut UiCx<'_>) -> u32 {
		crate::net::poll::poll(cx);
		1
	}

	/// `void on_redraw()`, slot 0x58: the popup's background tiled, the
	/// starting rates' labels and their note, each box shown and its label,
	/// and the scale's label and its note where it is fixed.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let at = SurfaceAt::Form(id);
		let drawing = cx.ui.windows.part::<GraphicWindow>(id).surface.jgl_buffer;
		let (w, h) = match drawing {
			Some(jgl) => {
				let s = &cx.es.jgl_state.surfaces[jgl];
				(s.width(), s.height())
			}
			None => (CLIENT_W as u32, dialog(cx, id).client_h as u32),
		};
		let background = cx.ui.popup_background_surface;
		cx.with_surfaces(at, SurfaceAt::Engine(background), |calls, to, from| {
			to.tile(calls.es(), Some(from), 0, 0, 0, 0, w, h);
		});
		let body = font(cx, 14);
		let note = font(cx, 12);
		let draw_text = |cx: &mut UiCx<'_>, f: FontRef, col: u32, text: &[u8], x: i32, y: i32| {
			let es: &EngineState = cx.es;
			let surface = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
			surface.set_text_color(col, NO_SHADOW, 2, 2);
			surface.set_font(es, Some(f), None, None, None);
			Buffer::draw_text(cx, at, text, x as u32, y as u32, text.len() as i32);
		};
		for i in 0..BOX_COUNT {
			let dialog_data = dialog(cx, id);
			if !dialog_data.shown[i] {
				continue;
			}
			let state = if dialog_data.checked[i] {
				2
			} else {
				usize::from(dialog_data.hovered_box == i as i32)
			};
			let row = dialog_data.box_rows[i];
			let sprite = cx.ui.check_box_sprites[state];
			let box_h = cx.es.sprites[sprite].height;
			draw_sprite(
				cx,
				sprite,
				at,
				PAD_X as u32,
				row.centred(box_h) as u32,
				None,
			);
			let y = row.text_y(cx, body);
			draw_text(cx, body, COLOR_INK, BOX_LABELS[i], LABEL_X, y);
		}
		let dialog_data = dialog(cx, id);
		let (science_row, luxury_row, rates_note_y) = (
			dialog_data.science_row,
			dialog_data.luxury_row,
			dialog_data.rates_note_y,
		);
		for (row, label) in [
			(science_row, &b"Starting Science"[..]),
			(luxury_row, b"Starting Luxuries"),
		] {
			let y = row.text_y(cx, body);
			draw_text(cx, body, COLOR_INK, label, PAD_X, y);
		}
		draw_text(
			cx,
			note,
			COLOR_MUTED,
			b"Taxes take the rest; the starting government's limit applies.",
			PAD_X,
			rates_note_y,
		);
		let dialog_data = dialog(cx, id);
		let (fixed, game_display, scale_row, note_y) = (
			dialog_data.scale_fixed,
			dialog_data.game_display,
			dialog_data.scale_row,
			dialog_data.scale_note_y,
		);
		let y = scale_row.text_y(cx, body);
		draw_text(
			cx,
			body,
			if fixed { COLOR_MUTED } else { COLOR_INK },
			b"UI Scale",
			PAD_X,
			y,
		);
		if fixed {
			let reason: &[u8] = if game_display {
				b"Fixed by conquests.ini display mode."
			} else {
				b"Fixed by GameWidth / GameHeight."
			};
			draw_text(cx, note, COLOR_MUTED, reason, PAD_X, note_y);
		}
		let dialog_data = dialog(cx, id);
		for (row, label) in [
			(dialog_data.menu_music_row, &b"Menu Music"[..]),
			(dialog_data.edge_scroll_row, b"Edge Scroll"),
		] {
			if row.h > 0 {
				let y = row.text_y(cx, body);
				draw_text(cx, body, COLOR_INK, label, PAD_X, y);
			}
		}
	}

	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c: the box under the
	/// mouse lit, its sound as it comes onto one, while no picker's list is
	/// open.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		if picker_open(cx, id) {
			return;
		}
		let b = box_at(cx, id, x as i32, y as i32);
		if b == dialog(cx, id).hovered_box {
			return;
		}
		dialog_mut(cx, id).hovered_box = b;
		dispatch::redraw(cx, id);
	}

	/// `void on_mouse_leave(int32_t, int32_t)`, slot 0x70: no box lit.
	pub fn on_mouse_leave(cx: &mut UiCx<'_>, id: WindowId) {
		if dialog(cx, id).hovered_box != -1 {
			dialog_mut(cx, id).hovered_box = -1;
			dispatch::redraw(cx, id);
		}
	}

	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78: a
	/// picker's open list closed, or the box under the mouse checked or not.
	/// 0.
	pub fn on_left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		if picker_open(cx, id) {
			close_picker(cx, id);
			dispatch::redraw(cx, id);
			return;
		}
		let b = box_at(cx, id, x, y);
		if b != -1 {
			let dialog = dialog_mut(cx, id);
			dialog.checked[b as usize] = !dialog.checked[b as usize];
			play_civ_sound(&mut cx.rules(), SOUND_CHECKBOX);
			dispatch::redraw(cx, id);
		}
	}

	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4: OK or Cancel, the
	/// choices accepted or not, its sound, and the popup closed. 0.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button != CMD_OK && button != CMD_CANCEL {
			return;
		}
		let accepted = button == CMD_OK;
		dialog_mut(cx, id).accepted = accepted;
		play_civ_sound(
			&mut cx.rules(),
			if accepted { SOUND_ACCEPT } else { SOUND_CANCEL },
		);
		close_picker(cx, id);
		dispatch::hide(cx, id);
	}

	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c: Escape closes
	/// a picker's open list, else cancels; Return accepts. 1.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> u32 {
		if key as u32 == KEY_ESCAPE {
			if picker_open(cx, id) {
				close_picker(cx, id);
				dispatch::redraw(cx, id);
				return 1;
			}
			RemasterSettingsDialog::on_button_clicked(cx, id, CMD_CANCEL);
			return 1;
		}
		if key as u32 == KEY_RETURN {
			RemasterSettingsDialog::on_button_clicked(cx, id, CMD_OK);
			return 1;
		}
		1
	}

	/// Its constructor: its form's, then its members' (its pickers and its
	/// buttons) and their initial values.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		let (ok, cancel) = {
			let dialog_data = dialog(cx, id);
			(dialog_data.ok_button.id, dialog_data.cancel_button.id)
		};
		for picker in pickers(cx, id) {
			ComboBox::construct(cx, picker);
			*picker_fields(cx, picker) = RemasterComboBox::default();
		}
		FlatButton::construct(cx, ok);
		FlatButton::construct(cx, cancel);
		let dialog_data = dialog_mut(cx, id);
		dialog_data.scale_options = Vec::new();
		dialog_data.menu_music_options = Vec::new();
		dialog_data.edge_scroll_options = Vec::new();
		dialog_data.checked = [false; BOX_COUNT];
		dialog_data.shown = [false; BOX_COUNT];
		dialog_data.file_dialog_was = false;
		dialog_data.scale_fixed = false;
		dialog_data.game_display = false;
		dialog_data.menu_music_shown = false;
		dialog_data.science_choice = 0;
		dialog_data.luxury_choice = 0;
		dialog_data.scale_choice = 0;
		dialog_data.menu_music_choice = 0;
		dialog_data.edge_scroll_choice = 0;
		dialog_data.hovered_box = -1;
		dialog_data.accepted = false;
		dialog_data.box_rows = [Row::default(); BOX_COUNT];
		dialog_data.science_row = Row::default();
		dialog_data.luxury_row = Row::default();
		dialog_data.rates_note_y = 0;
		dialog_data.scale_row = Row::default();
		dialog_data.scale_note_y = 0;
		dialog_data.menu_music_row = Row::default();
		dialog_data.edge_scroll_row = Row::default();
		dialog_data.button_y = 0;
		dialog_data.client_h = 0;
	}

	/// Its destructor: its members', the last first, then its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		let (ok, cancel) = {
			let dialog_data = dialog(cx, id);
			(dialog_data.ok_button.id, dialog_data.cancel_button.id)
		};
		FlatButton::destruct(cx, cancel);
		FlatButton::destruct(cx, ok);
		for picker in pickers(cx, id).into_iter().rev() {
			ComboBox::destruct(cx, picker);
		}
		let dialog_data = dialog_mut(cx, id);
		dialog_data.scale_options = Vec::new();
		dialog_data.menu_music_options = Vec::new();
		dialog_data.edge_scroll_options = Vec::new();
		GraphicWindow::destruct(cx, id);
	}
}

impl WindowClass for RemasterSettingsDialog {
	const CLASS: ClassId = ClassId::RemasterSettingsDialog;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let form = GraphicWindow::zeroed(windows, es);
		let mut picker =
			|| windows.make_picker(es, ComboBoxClass::RemasterComboBox(Box::default()));
		let science_picker = picker();
		let luxury_picker = picker();
		let scale_picker = picker();
		let menu_music_picker = picker();
		let edge_scroll_picker = picker();
		let ok_button = windows.make::<FlatButton>(es);
		let cancel_button = windows.make::<FlatButton>(es);
		Self {
			form,
			science_picker,
			luxury_picker,
			scale_picker,
			menu_music_picker,
			edge_scroll_picker,
			ok_button,
			cancel_button,
			scale_options: Vec::new(),
			menu_music_options: Vec::new(),
			edge_scroll_options: Vec::new(),
			checked: [false; BOX_COUNT],
			shown: [false; BOX_COUNT],
			file_dialog_was: false,
			scale_fixed: false,
			game_display: false,
			menu_music_shown: false,
			science_choice: 0,
			luxury_choice: 0,
			scale_choice: 0,
			menu_music_choice: 0,
			edge_scroll_choice: 0,
			hovered_box: 0,
			accepted: false,
			box_rows: [Row::default(); BOX_COUNT],
			science_row: Row::default(),
			luxury_row: Row::default(),
			rates_note_y: 0,
			scale_row: Row::default(),
			scale_note_y: 0,
			menu_music_row: Row::default(),
			edge_scroll_row: Row::default(),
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

impl RemasterComboBox {
	/// Its open (slot 0): where it is enabled, the click's sound and its
	/// choices opened.
	pub fn open_choices(cx: &mut UiCx<'_>, picker: ComboBoxRef) -> u32 {
		if cx.ui.windows.pickers[picker].picker.enabled == 0 {
			return 0;
		}
		ComboBox::show_list_box_with_sound(cx, picker)
	}

	/// Its choice (slot 8): its setting's choice kept where one is chosen,
	/// the choice's sound, and the popup redrawn.
	pub fn choice_changed(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
		let chosen = cx.ui.windows.pickers[picker].picker.selected_id;
		let own = picker_fields(cx, picker).clone();
		if chosen >= 0
			&& let Some(setting) = own.setting
			&& let Some(owner) = own.owner
		{
			match setting {
				PickerSetting::Scale => dialog_mut(cx, owner).scale_choice = chosen,
				PickerSetting::MenuMusic => dialog_mut(cx, owner).menu_music_choice = chosen,
				PickerSetting::EdgeScroll => dialog_mut(cx, owner).edge_scroll_choice = chosen,
				PickerSetting::Science => {
					RemasterSettingsDialog::choose_rate(cx, owner, true, chosen)
				}
				PickerSetting::Luxury => {
					RemasterSettingsDialog::choose_rate(cx, owner, false, chosen)
				}
			}
		}
		play_civ_sound(&mut cx.rules(), SOUND_PICK);
		let owner = own
			.owner
			.expect("a remaster settings picker knows its dialog");
		dispatch::redraw(cx, owner);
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

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn edge_scroll_choices() {
		use EdgeScroll::{Always, Fullscreen, Off};

		let choices = |fullscreen_only, has_mouse, current| {
			edge_scroll_options(fullscreen_only, has_mouse, current)
				.into_iter()
				.map(|option| option.value)
				.collect::<Vec<_>>()
		};
		assert!(choices(true, false, Always).is_empty());
		assert_eq!(choices(true, true, Off), [Always, Off]);
		assert_eq!(choices(true, true, Fullscreen), [Fullscreen, Off]);
		assert_eq!(choices(false, false, Fullscreen), [Always, Fullscreen, Off]);
	}
}
